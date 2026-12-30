package com.rfandango.haku_x.data

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.Locale
import java.util.zip.CRC32

/**
 * Patches for a game's XBE as people share them (IPS, BPS, Jay's Magic Patcher's .JMP), turned into
 * the lines of a mod's XBE patches (mods/README.md): the core then applies them to the disc as it is
 * read, checking each one's old bytes, and the disc image stays as it is.
 */

/** Why a patch can't be used. */
enum class PatchError {
  /** None of the formats, or damaged. */
  FORMAT,
  /** It says it is for another title. */
  OTHER_GAME,
  /** It is for another version of the XBE (or this one was changed already). */
  OTHER_VERSION,
  /** Nothing of what it looks for is in this disc's XBEs. */
  NO_MATCH,
  /** This disc has its changes already. */
  ALREADY,
  /** It makes the XBE longer or changes what no address reaches: a mod can't. */
  UNSUPPORTED,
}

class PatchException(val why: PatchError, detail: String = "") : Exception("$why $detail".trim())

sealed interface PatchOp {
  /** The bytes at an offset of the XBE's file. */
  class Write(val offset: Long, val bytes: ByteArray) : PatchOp
  /** The first place these bytes are at gets those. */
  class Replace(val find: ByteArray, val put: ByteArray) : PatchOp
  /** A BPS patch: the whole new file from the old one. */
  class Bps(val data: ByteArray) : PatchOp
}

/** A patch file read: what it says about itself, and what it does. */
class PatchFile(
  val title: String?,
  val author: String?,
  val notes: String?,
  /** The title IDs it names (8 hex digits, upper case); empty: it names none. */
  val titleIds: Set<String>,
  /** The CRC32s of the XBEs it was made for; empty: it names none. */
  val crcs: Set<String>,
  val ops: List<PatchOp>,
) {
  /** It can be tried on any XBE of the disc: it looks for what it changes. */
  val searches get() = ops.isNotEmpty() && ops.all { it is PatchOp.Replace }
}

/** An XBE's file, and where its bytes are in memory (as the core's xbe_offset, native/core/mods.c). */
class XbeImage(val bytes: ByteArray) {
  private class Section(val va: Long, val raw: Long, val size: Long)

  private val base: Long
  private val headerEnd: Long
  private val sections: List<Section>
  val titleId: String

  init {
    val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
    fun u32(at: Long): Long {
      if (at < 0 || at + 4 > bytes.size) throw PatchException(PatchError.FORMAT, "XBE header")
      return b.getInt(at.toInt()).toLong() and 0xFFFFFFFFL
    }
    if (bytes.size < 0x178 || u32(0) != 0x48454258L) throw PatchException(PatchError.FORMAT, "not an XBE")
    base = u32(0x104)
    val count = u32(0x11C)
    if (count !in 1..1024) throw PatchException(PatchError.FORMAT, "XBE sections")
    val table = u32(0x120) - base
    sections = (0 until count).map { i ->
      val s = table + i * 0x38
      Section(u32(s + 4), u32(s + 0xC), u32(s + 0x10))
    }
    headerEnd = maxOf(minOf(0x1000L, sections.minOf { it.raw }), u32(0x108))
    titleId = "%08X".format(Locale.ROOT, u32(u32(0x118) - base + 8))
  }

  val crc32: String by lazy { crcOf(bytes) }

  /** The address of the byte at an offset of the file, and how many follow it there; null: none. */
  fun addressOf(offset: Long): Pair<Long, Long>? {
    if (offset in 0 until headerEnd) return base + offset to headerEnd - offset
    val s = sections.firstOrNull { offset >= it.raw && offset < it.raw + it.size } ?: return null
    return s.va + (offset - s.raw) to s.raw + s.size - offset
  }

  companion object {
    fun crcOf(b: ByteArray): String = "%08X".format(Locale.ROOT, CRC32().apply { update(b) }.value)
  }
}

object PatchFormats {
  /** The longest run of bytes in one line: the core reads lines of up to 1023 characters. */
  private const val MAX_RUN = 48
  /** Unchanged bytes between two changes that still go in one line. */
  private const val MAX_GAP = 4

  /** A patch file read by what is in it; name (the file's) names it where it doesn't name itself. */
  fun parse(name: String, data: ByteArray): PatchFile {
    val stem = name.substringAfterLast('/').replace(Regex("\\.(ips|bps|jmp|txt)$", RegexOption.IGNORE_CASE), "").trim()
    return when {
      starts(data, "PATCH") -> PatchFile(stem, null, null, emptySet(), emptySet(), ips(data))
      starts(data, "BPS1") -> PatchFile(stem, null, null, emptySet(), emptySet(), listOf(PatchOp.Bps(data)))
      else -> jmp(stem, data)
    }
  }

  private fun starts(data: ByteArray, magic: String) =
    data.size >= magic.length && magic.indices.all { data[it] == magic[it].code.toByte() }

  private fun ips(d: ByteArray): List<PatchOp> {
    fun u(at: Int, n: Int): Int {
      if (at + n > d.size) throw PatchException(PatchError.FORMAT, "IPS cut short")
      return (0 until n).fold(0) { v, i -> v shl 8 or (d[at + i].toInt() and 0xFF) }
    }
    val out = mutableListOf<PatchOp>()
    var i = 5
    while (true) {
      val offset = u(i, 3)
      if (offset == 0x454F46 && i + 3 >= d.size - 3) break      /* "EOF" (a size to cut to may follow) */
      val n = u(i + 3, 2)
      i += 5
      if (n > 0) {
        u(i, n.coerceAtMost(1))
        if (i + n > d.size) throw PatchException(PatchError.FORMAT, "IPS cut short")
        out += PatchOp.Write(offset.toLong(), d.copyOfRange(i, i + n))
        i += n
      } else {
        val run = u(i, 2)
        val v = u(i + 2, 1).toByte()
        out += PatchOp.Write(offset.toLong(), ByteArray(run) { v })
        i += 3
      }
    }
    if (out.isEmpty()) throw PatchException(PatchError.FORMAT, "an empty IPS")
    return out
  }

  /**
   * Jay's Magic Patcher's text: "key=value" lines, then records after "#" comments: two lines of hex
   * (what to look for, what to put there), or "<offset>:<hex>".
   */
  private fun jmp(stem: String, data: ByteArray): PatchFile {
    if (data.size > 4 shl 20 || data.any { it.toInt() == 0 }) throw PatchException(PatchError.FORMAT)
    val head = mutableMapOf<String, String>()
    val ops = mutableListOf<PatchOp>()
    var find: ByteArray? = null
    for (raw in String(data, Charsets.UTF_8).removePrefix("\uFEFF").lineSequence()) {
      val line = raw.trim()
      if (line.isEmpty()) continue
      if (line.startsWith("#")) {
        if (find != null) throw PatchException(PatchError.FORMAT, "a record without its new bytes")
        continue
      }
      val kv = HEADER.matchEntire(line)
      if (kv != null && ops.isEmpty() && find == null) {
        head[kv.groupValues[1]] = kv.groupValues[2].trim()
        continue
      }
      if (line.startsWith("APPEND", ignoreCase = true)) throw PatchException(PatchError.UNSUPPORTED, "APPEND")
      val at = OFFSET.matchEntire(line)
      if (at != null) {
        ops += PatchOp.Write(at.groupValues[1].toLong(16), hex(at.groupValues[2]))
        continue
      }
      val bytes = hex(line)
      val f = find
      if (f == null) {
        find = bytes
      } else {
        if (f.size != bytes.size) throw PatchException(PatchError.UNSUPPORTED, "sizes differ")
        ops += PatchOp.Replace(f, bytes)
        find = null
      }
    }
    if (ops.isEmpty() || find != null) throw PatchException(PatchError.FORMAT)
    val version = head["version"].orEmpty()
    return PatchFile(
      title = stem,
      author = head["author"]?.ifBlank { null },
      notes = head["notes"]?.replace(Regex("<[^>]*>"), " ")?.trim()?.ifBlank { null },
      titleIds = Regex("\\b[0-9A-Fa-f]{8}\\b").findAll(version.replace(Regex("\\{[^}]*\\}"), " "))
        .map { it.value.uppercase(Locale.ROOT) }.toSet(),
      crcs = Regex("\\{([0-9A-Fa-f]{8})\\}").findAll(version).map { it.groupValues[1].uppercase(Locale.ROOT) }.toSet(),
      ops = ops,
    )
  }

  private val HEADER = Regex("([a-z][a-z-]*)=(.*)")
  private val OFFSET = Regex("(?:0[xX])?([0-9A-Fa-f]{1,8})\\s*:\\s*([0-9A-Fa-f ]+)")

  private fun hex(s: String): ByteArray {
    val h = s.filterNot { it == ' ' || it == '\t' }
    if (h.isEmpty() || h.length % 2 != 0) throw PatchException(PatchError.FORMAT, "hex")
    return ByteArray(h.length / 2) {
      val v = h.substring(it * 2, it * 2 + 2).toIntOrNull(16) ?: throw PatchException(PatchError.FORMAT, "hex")
      v.toByte()
    }
  }

  /** What a patch did to an XBE: its new bytes, and how many of its records found their place. */
  class Applied(val bytes: ByteArray, val used: Int, val total: Int)

  /**
   * The patch over the XBE's file. A patch that looks for its bytes may hold several versions' records:
   * those that fit are used. One that writes at offsets is trusted only on the XBEs it names, when it
   * names any.
   */
  fun apply(xbe: XbeImage, patch: PatchFile): Applied {
    if (patch.titleIds.isNotEmpty() && xbe.titleId !in patch.titleIds) {
      throw PatchException(PatchError.OTHER_GAME, "for ${patch.titleIds}, not ${xbe.titleId}")
    }
    if (patch.crcs.isNotEmpty() && xbe.crc32 !in patch.crcs && patch.ops.any { it is PatchOp.Write }) {
      throw PatchException(PatchError.OTHER_VERSION, "for ${patch.crcs}, not ${xbe.crc32}")
    }
    var out = xbe.bytes.copyOf()
    var used = 0
    var there = 0
    for (op in patch.ops) {
      when (op) {
        is PatchOp.Write -> {
          if (op.offset + op.bytes.size > out.size) throw PatchException(PatchError.UNSUPPORTED, "past the XBE's end")
          op.bytes.copyInto(out, op.offset.toInt())
          used++
        }
        is PatchOp.Replace -> {
          val at = indexOf(out, op.find)
          if (at >= 0) {
            op.put.copyInto(out, at)
            used++
          } else if (indexOf(out, op.put) >= 0) {
            there++
          }
        }
        is PatchOp.Bps -> {
          out = bps(out, op.data)
          used++
        }
      }
    }
    if (used == 0) throw PatchException(if (there > 0) PatchError.ALREADY else PatchError.NO_MATCH)
    if (out.contentEquals(xbe.bytes)) throw PatchException(PatchError.ALREADY)
    return Applied(out, used, patch.ops.size)
  }

  internal fun indexOf(data: ByteArray, what: ByteArray): Int {
    if (what.isEmpty()) return -1
    val first = what[0]
    var i = 0
    val last = data.size - what.size
    while (i <= last) {
      if (data[i] == first) {
        var k = 1
        while (k < what.size && data[i + k] == what[k]) k++
        if (k == what.size) return i
      }
      i++
    }
    return -1
  }

  /** A BPS patch (byuu's format): its source and result are checked by their CRC32s. */
  private fun bps(source: ByteArray, d: ByteArray): ByteArray {
    fun bad(): Nothing = throw PatchException(PatchError.FORMAT, "BPS")
    if (d.size < 19) bad()
    val tail = d.size - 12
    fun crcAt(at: Int) = "%08X".format(Locale.ROOT, (0 until 4).fold(0L) { v, i -> v or ((d[at + i].toLong() and 0xFF) shl (8 * i)) })
    var p = 4
    fun num(): Int {
      var v = 0L
      var shift = 1L
      while (true) {
        if (p >= tail) bad()
        val x = d[p++].toInt() and 0xFF
        v += (x and 0x7F) * shift
        if (x and 0x80 != 0) break
        shift = shift shl 7
        v += shift
        if (shift > 1L shl 42) bad()
      }
      if (v > Int.MAX_VALUE) bad()
      return v.toInt()
    }
    val from = num()
    val to = num()
    val metadata = num()
    p += metadata
    if (from != to) throw PatchException(PatchError.UNSUPPORTED, "BPS sizes")
    if (from != source.size || XbeImage.crcOf(source) != crcAt(tail)) throw PatchException(PatchError.OTHER_VERSION, "BPS source")
    val out = ByteArray(to)
    var o = 0
    var src = 0
    var dst = 0
    while (p < tail) {
      val v = num()
      val n = (v shr 2) + 1
      if (o + n > to) bad()
      when (v and 3) {
        0 -> source.copyInto(out, o, o, o + n)
        1 -> {
          if (p + n > tail) bad()
          d.copyInto(out, o, p, p + n)
          p += n
        }
        else -> {
          val r = num()
          val by = if (r and 1 != 0) -(r shr 1) else r shr 1
          if (v and 3 == 2) {
            src += by
            if (src < 0 || src + n > source.size) bad()
            source.copyInto(out, o, src, src + n)
            src += n
          } else {
            dst += by
            if (dst < 0 || dst >= o) bad()
            for (k in 0 until n) out[o + k] = out[dst + k]      /* may overlap: byte by byte */
            dst += n
          }
        }
      }
      o += n
    }
    if (o != to || XbeImage.crcOf(out) != crcAt(tail + 4)) bad()
    return out
  }

  /** The changes from the XBE to its patched bytes as a mod's lines: "0x00012345: 74 05 -> EB 05". */
  fun lines(xbe: XbeImage, patched: ByteArray): List<String> {
    val old = xbe.bytes
    if (patched.size != old.size) throw PatchException(PatchError.UNSUPPORTED, "the size changes")
    val out = mutableListOf<String>()
    var i = 0
    while (i < old.size) {
      if (old[i] == patched[i]) {
        i++
        continue
      }
      val (va, room) = xbe.addressOf(i.toLong()) ?: throw PatchException(PatchError.UNSUPPORTED, "offset %x".format(i))
      val limit = minOf(old.size.toLong(), i + minOf(room, MAX_RUN.toLong())).toInt()
      var end = i + 1
      var j = i + 1
      while (j < limit && j - end < MAX_GAP) {
        if (old[j] != patched[j]) end = j + 1
        j++
      }
      out += "0x%08X: %s -> %s".format(Locale.ROOT, va, hexOf(old, i, end), hexOf(patched, i, end))
      i = end
    }
    return out
  }

  private fun hexOf(b: ByteArray, from: Int, to: Int) =
    (from until to).joinToString(" ") { "%02X".format(Locale.ROOT, b[it].toInt() and 0xFF) }
}

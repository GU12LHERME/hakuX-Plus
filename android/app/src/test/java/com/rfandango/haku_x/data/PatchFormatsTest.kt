package com.rfandango.haku_x.data

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.zip.CRC32

class PatchFormatsTest {
  /** An XBE with .text at 0x11000 (file 0x1000) and .data at 0x20000 (file 0x3000), title 41560035. */
  private fun xbe(): ByteArray {
    val b = ByteBuffer.allocate(0x5000).order(ByteOrder.LITTLE_ENDIAN)
    b.putInt(0, 0x48454258).putInt(0x104, 0x10000).putInt(0x108, 0xA00).putInt(0x118, 0x10178)
    b.putInt(0x11C, 2).putInt(0x120, 0x10400).putInt(0x180, 0x41560035)
    for ((i, s) in listOf(intArrayOf(0x11000, 0x1000, 0x1800), intArrayOf(0x20000, 0x3000, 0x2000)).withIndex()) {
      val at = 0x400 + i * 0x38
      b.putInt(at + 4, s[0]).putInt(at + 8, s[2]).putInt(at + 0xC, s[1]).putInt(at + 0x10, s[2])
    }
    val a = b.array()
    byteArrayOf(0x74, 0x05, 0x11, 0x22).copyInto(a, 0x1E72)
    byteArrayOf(0x02, 0x00, 0x33).copyInto(a, 0x3010)
    return a
  }

  private fun lines(name: String, patch: ByteArray, on: ByteArray = xbe()): List<String> {
    val x = XbeImage(on)
    return PatchFormats.lines(x, PatchFormats.apply(x, PatchFormats.parse(name, patch)).bytes)
  }

  private fun fails(why: PatchError, block: () -> Unit) =
    assertEquals(why, assertThrows(PatchException::class.java) { block() }.why)

  private fun ips(vararg records: ByteArray) =
    "PATCH".toByteArray() + records.fold(ByteArray(0)) { a, r -> a + r } + "EOF".toByteArray()

  private fun jmp(records: String, version: String = "41560035 (AV-053)") =
    "#Jay's Magic Patcher\nsystem=Xbox\ngame-title=X\nregion=All\nversion=$version\nauthor=me\nnotes=60 FPS<br>x\n$records".toByteArray()

  @Test
  fun ipsBecomesAddresses() {
    val p = ips(byteArrayOf(0, 0x1E, 0x72, 0, 2, 0x90.toByte(), 0x90.toByte()), byteArrayOf(0, 0x30, 0x10, 0, 0, 0, 3, 1))
    assertEquals(listOf("0x00011E72: 74 05 -> 90 90", "0x00020010: 02 00 33 -> 01 01 01"), lines("a.ips", p))
  }

  @Test
  fun jmpSearchesAndSkipsOtherVersions() {
    val p = PatchFormats.parse("G {Misc} [me].JMP", jmp("#a\n74051122\nEB051122\n#other version\nAABBCCDDEE\n0011223344\n"))
    assertEquals("me", p.author)
    assertEquals("60 FPS x", p.notes)
    assertTrue(p.searches)
    val x = XbeImage(xbe())
    val r = PatchFormats.apply(x, p)
    assertEquals(1, r.used)
    assertEquals(2, r.total)
    assertEquals(listOf("0x00011E72: 74 -> EB"), PatchFormats.lines(x, r.bytes))
    fails(PatchError.ALREADY) { PatchFormats.apply(XbeImage(r.bytes), p) }
  }

  @Test
  fun jmpOffsets() {
    for (at in listOf("0x1e72", "1E72", "00001e72")) {
      assertEquals(listOf("0x00011E72: 74 05 -> 90 90"), lines("a.jmp", jmp("#a\n$at:9090\n")))
    }
    // the headers are patched where they are
    assertEquals(listOf("0x00010B00: 00 -> 7F"), lines("a.jmp", jmp("#a\n0xB00:7F\n")))
  }

  @Test
  fun wrongOnesAreRefused() {
    fails(PatchError.OTHER_GAME) { lines("a.jmp", jmp("#a\n0x1e72:9090\n", "4156005C (AV-092)")) }
    fails(PatchError.OTHER_VERSION) { lines("a.jmp", jmp("#a\n0x1e72:9090\n", "41560035 (AV-053) {4C062E00}")) }
    fails(PatchError.NO_MATCH) { lines("a.jmp", jmp("#a\nAABBCCDDEE\n0011223344\n")) }
    fails(PatchError.UNSUPPORTED) { lines("a.jmp", jmp("#a\nAPPEND:0011\n")) }
    fails(PatchError.UNSUPPORTED) { lines("a.ips", ips(byteArrayOf(0, 0x50, 0, 0, 1, 1))) }
    fails(PatchError.UNSUPPORTED) { lines("a.ips", ips(byteArrayOf(0, 0x29, 0, 0, 1, 1))) }   // between two sections
    fails(PatchError.FORMAT) { PatchFormats.parse("a.txt", "hello there".toByteArray()) }
    fails(PatchError.FORMAT) { PatchFormats.parse("a.ips", "PATCH\u0000\u0001".toByteArray()) }
    fails(PatchError.FORMAT) { PatchFormats.parse("a.png", byteArrayOf(1, 0, 2)) }
  }

  @Test
  fun crcLetsOffsetsThrough() {
    val crc = XbeImage(xbe()).crc32
    assertEquals(1, lines("a.jmp", jmp("#a\n0x1e72:9090\n", "41560035 (AV-053) {$crc}")).size)
  }

  @Test
  fun longRunsAreCutToTheCoresLines() {
    val x = XbeImage(xbe())
    val new = x.bytes.copyOf().also { for (i in 0x3100 until 0x3400) it[i] = 0x55 }
    val l = PatchFormats.lines(x, new)
    assertTrue(l.all { it.length < 400 })
    assertArrayEquals(new, applied(x.bytes, l))
  }

  /** What the core does with the lines, by the test's own sections. */
  private fun applied(old: ByteArray, lines: List<String>): ByteArray {
    val out = old.copyOf()
    for (line in lines) {
      val (at, rest) = line.split(": ")
      val (was, now) = rest.split(" -> ").map { h -> h.split(" ").map { it.toInt(16).toByte() } }
      val va = at.removePrefix("0x").toInt(16)
      val off = if (va >= 0x20000) va - 0x20000 + 0x3000 else if (va >= 0x11000) va - 0x11000 + 0x1000 else va - 0x10000
      was.forEachIndexed { i, b -> assertEquals(b, out[off + i]) }
      now.forEachIndexed { i, b -> out[off + i] = b }
    }
    return out
  }

  @Test
  fun bpsIsReadAndChecked() {
    val old = xbe()
    val new = old.copyOf().also { it[0x1E72] = 0x90.toByte(); it[0x1E73] = 0x90.toByte() }
    fun num(o: ByteArrayOutputStream, n: Int) {
      var v = n
      while (true) {
        val x = v and 0x7F
        v = v shr 7
        if (v == 0) { o.write(0x80 or x); break }
        o.write(x)
        v--
      }
    }
    fun crc(b: ByteArray) = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(CRC32().apply { update(b) }.value.toInt()).array()
    val o = ByteArrayOutputStream()
    o.write("BPS1".toByteArray())
    num(o, old.size); num(o, new.size); num(o, 0)
    num(o, (0x1E72 - 1) shl 2)                                  // as the source
    num(o, (1 shl 2) or 1); o.write(0x90); o.write(0x90)        // two new bytes
    num(o, ((0x100 - 1) shl 2) or 2); num(o, 0x1E74 shl 1)      // copied from the source
    num(o, (old.size - 0x1F74 - 1) shl 2)
    o.write(crc(old)); o.write(crc(new)); o.write(crc(o.toByteArray()))
    assertEquals(listOf("0x00011E72: 74 05 -> 90 90"), lines("a.bps", o.toByteArray()))
    fails(PatchError.OTHER_VERSION) { lines("a.bps", o.toByteArray(), new) }
  }
}

package com.rfandango.haku_x.data

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URL
import java.security.MessageDigest
import java.util.Locale
import java.util.zip.ZipInputStream

/**
 * The mods the user added: a folder per game key (as assets/mods has them) and a folder per mod with
 * its mod.txt (and files/), in the app's storage. A patch (data/PatchFormats.kt) becomes one: its
 * changes to this disc's XBEs, as mod.txt's lines.
 */
object UserMods {
  private const val ROOT = "user_mods"
  /** A user's mod's id starts so: none of the app's does. */
  private const val PREFIX = "user-"
  private const val MAX_PATCH = 32 shl 20
  private const val MAX_ZIP = 1L shl 30
  private const val TIMEOUT_MS = 15_000

  fun isUser(id: String) = id.startsWith(PREFIX)

  fun dir(context: Context, gameKey: String) = File(context.filesDir, "$ROOT/${gameKey.uppercase(Locale.ROOT)}")

  /** The ids of the game's mods the user added. */
  fun ids(context: Context, gameKey: String): List<String> =
    dir(context, gameKey).listFiles().orEmpty().filter { File(it, "mod.txt").isFile }.map { it.name }.sorted()

  fun delete(context: Context, gameKey: String, id: String) {
    if (!isUser(id) || '/' in id) return
    File(dir(context, gameKey), id).deleteRecursively()
    ModChoices(context, gameKey).setMod(id, false)
  }

  /** What an import made: the mod's id and name, and how many of the patch's records fit this disc. */
  class Added(val id: String, val name: String, val used: Int, val total: Int)

  /** What a patch is called and shown as, where the patch doesn't say (the catalog's entry). */
  class About(
    val name: String? = null,
    val description: String? = null,
    val author: String? = null,
    /** The picture's shape it needs (mod.txt's aspect). */
    val aspect: String? = null,
    /** The XBE it is for ("*": each one it fits); null: as "*" when it searches, else default.xbe. */
    val xbe: String? = null,
  )

  /** A patch or a mod (a mod.txt, or a zip of its folder) the user picked, turned on. Blocking. */
  fun import(context: Context, gameKey: String, disc: Uri, picked: Uri): Added {
    val name = displayName(context, picked)
    val open = { context.contentResolver.openInputStream(picked) ?: throw IOException("can't open it") }
    val head = open().use { it.readUpTo(4) }
    if (head.size == 4 && head[0] == 'P'.code.toByte() && head[1] == 'K'.code.toByte()) {
      return open().use { importZip(context, gameKey, name, it) }
    }
    val data = open().use { it.readUpTo(MAX_PATCH + 1) }
    if (data.size > MAX_PATCH) throw PatchException(PatchError.FORMAT, "too large")
    if (isModText(data)) {
      return keep(context, gameKey, name) { dir -> File(dir, "mod.txt").writeBytes(data) }
    }
    return addPatch(context, gameKey, disc, name, data, About(aspect = aspectOf(name)))
  }

  /** A catalog's patch, downloaded and checked, as a mod, turned on. Blocking. */
  fun download(context: Context, gameKey: String, disc: Uri, patch: CatalogPatch, about: About): Added {
    val conn = (URL(patch.url).openConnection() as HttpURLConnection).apply {
      connectTimeout = TIMEOUT_MS
      readTimeout = TIMEOUT_MS
    }
    val data = try {
      if (conn.responseCode != HttpURLConnection.HTTP_OK) throw IOException("HTTP ${conn.responseCode}")
      conn.inputStream.use { it.readUpTo(MAX_PATCH) }
    } finally {
      conn.disconnect()
    }
    val sha = MessageDigest.getInstance("SHA-256").digest(data).joinToString("") { "%02x".format(it) }
    if (sha != patch.sha256) throw IOException("the download isn't the file listed")
    return addPatch(context, gameKey, disc, patch.fileName, data, about, patch.modId)
  }

  private fun addPatch(
    context: Context,
    gameKey: String,
    disc: Uri,
    fileName: String,
    data: ByteArray,
    about: About,
    id: String? = null,
  ): Added {
    val patch = PatchFormats.parse(fileName, data)
    var used = 0
    var why = PatchException(PatchError.NO_MATCH, "no XBE")
    val sections = StringBuilder()
    XboxDisc.open(context, disc) { d ->
      val named = about.xbe?.takeIf { it != "*" }
      val targets = when {
        named != null -> d.xbes.filter { it.equals(named, ignoreCase = true) }
        patch.searches || about.xbe == "*" -> d.xbes
        else -> d.xbes.take(1)
      }
      for (xbe in targets) {
        try {
          val image = XbeImage(d.rootFile(xbe) ?: continue)
          val r = PatchFormats.apply(image, patch)
          sections.append("\n[").append(xbe).append("]\n")
          PatchFormats.lines(image, r.bytes).forEach { sections.append(it).append('\n') }
          used = maxOf(used, r.used)
        } catch (e: PatchException) {
          // "already there" says more than "not found", and that more than nothing
          if (why.why == PatchError.NO_MATCH || e.why == PatchError.ALREADY) why = e
        }
      }
    } ?: throw IOException("the disc can't be read")
    if (used == 0) throw why
    val name = about.name ?: patch.title ?: fileName
    val description = (about.description ?: patch.notes)?.takeUnless { it.trim().equals(name.trim(), ignoreCase = true) }
    val text = buildString {
      append("name: ").append(oneLine(name)).append('\n')
      if (!description.isNullOrBlank()) append("description: ").append(oneLine(description)).append('\n')
      (about.author ?: patch.author)?.let { append("author: ").append(oneLine(it)).append('\n') }
      about.aspect?.let { append("aspect: ").append(it).append('\n') }
      append(sections)
    }
    return keep(context, gameKey, name, id) { File(it, "mod.txt").writeText(text) }
      .let { Added(it.id, it.name, used, patch.ops.size) }
  }

  /** A zip of a mod's folder: its mod.txt, at the top or in one folder, and the files/ beside it. */
  private fun importZip(context: Context, gameKey: String, name: String, input: InputStream): Added {
    val tmp = File(context.cacheDir, "mod_import").apply { deleteRecursively(); mkdirs() }
    try {
      var left = MAX_ZIP
      ZipInputStream(input.buffered()).use { zip ->
        while (true) {
          val e = zip.nextEntry ?: break
          val parts = e.name.replace('\\', '/').split('/').filter { it.isNotEmpty() && it != "." }
          if (e.isDirectory || parts.isEmpty()) continue
          if (parts.any { it == ".." }) throw PatchException(PatchError.FORMAT, "zip path")
          val out = parts.fold(tmp) { d, p -> File(d, p) }
          out.parentFile?.mkdirs()
          out.outputStream().use { o ->
            val buf = ByteArray(1 shl 16)
            while (true) {
              val n = zip.read(buf)
              if (n < 0) break
              left -= n
              if (left < 0) throw PatchException(PatchError.UNSUPPORTED, "zip too large")
              o.write(buf, 0, n)
            }
          }
        }
      }
      val mod = tmp.walkTopDown().maxDepth(3).firstOrNull { it.isFile && it.name.equals("mod.txt", ignoreCase = true) }
        ?: throw PatchException(PatchError.FORMAT, "no mod.txt in the zip")
      return keep(context, gameKey, name) { dir ->
        mod.copyTo(File(dir, "mod.txt"), overwrite = true)
        File(mod.parentFile, "files").takeIf { it.isDirectory }?.copyRecursively(File(dir, "files"), overwrite = true)
      }
    } finally {
      tmp.deleteRecursively()
    }
  }

  /** A mod's folder made by fill (in place of the one with its id), and the mod turned on. */
  private fun keep(context: Context, gameKey: String, name: String, id: String? = null, fill: (File) -> Unit): Added {
    val root = dir(context, gameKey).apply { mkdirs() }
    val stem = name.substringBeforeLast('.').ifEmpty { name }
    val own = id ?: (PREFIX + stem.lowercase(Locale.ROOT).map { if (it in 'a'..'z' || it in '0'..'9') it else '-' }
      .joinToString("").replace(Regex("-+"), "-").trim('-').take(48).ifEmpty { "mod" })
    val tmp = File(root, ".new").apply { deleteRecursively(); mkdirs() }
    try {
      fill(tmp)
      val dst = File(root, own).apply { deleteRecursively() }
      if (!tmp.renameTo(dst)) throw IOException("can't keep the mod")
    } finally {
      tmp.deleteRecursively()
    }
    ModChoices(context, gameKey).setMod(own, true)
    val shown = ModCatalog.load(context, gameKey).mods.firstOrNull { it.id == own }?.name ?: name
    return Added(own, shown, 1, 1)
  }

  /** Text with a section of XBE patches ("[default.xbe]") or a mod's own fields. */
  private fun isModText(data: ByteArray): Boolean {
    if (data.size > 4 shl 20 || data.any { it.toInt() == 0 }) return false
    return String(data, Charsets.UTF_8).lineSequence().map { it.trim() }
      .any { it.startsWith("[") && it.endsWith(".xbe]", ignoreCase = true) }
  }

  /** The picture's shape a widescreen patch's name says it needs. */
  private fun aspectOf(name: String): String? = when {
    Regex("21[-:x]9", RegexOption.IGNORE_CASE).containsMatchIn(name) -> "stretch"
    Regex("wide ?screen|16[-:x]9", RegexOption.IGNORE_CASE).containsMatchIn(name) -> "16:9"
    else -> null
  }

  private fun oneLine(s: String) = s.replace(Regex("\\s+"), " ").trim()

  private fun displayName(context: Context, uri: Uri): String =
    runCatching {
      context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
        if (c.moveToFirst()) c.getString(0) else null
      }
    }.getOrNull() ?: uri.lastPathSegment?.substringAfterLast('/') ?: "patch"

  private fun InputStream.readUpTo(max: Int): ByteArray {
    val out = ByteArrayOutputStream()
    val buf = ByteArray(1 shl 16)
    while (out.size() < max) {
      val n = read(buf, 0, minOf(buf.size, max - out.size()))
      if (n < 0) break
      out.write(buf, 0, n)
    }
    return out.toByteArray()
  }
}

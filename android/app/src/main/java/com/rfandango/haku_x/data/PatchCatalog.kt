package com.rfandango.haku_x.data

import android.content.Context
import java.net.URLDecoder
import java.util.Locale

/** What a listed patch does. */
enum class PatchKind(val key: String) {
  FPS60("60fps"),
  WIDE("wide"),
  ULTRAWIDE("ultrawide"),
  OTHER("other"),
}

/** One patch of the public collections (assets/patch_catalog.tsv, tools/mods/patch_catalog.py). */
class CatalogPatch(
  val kind: PatchKind,
  val author: String,
  val region: String,
  /** The XBE it is for; "*": each one of the disc it fits. */
  val xbe: String,
  val notes: String,
  val sha256: String,
  val url: String,
) {
  /** The file's own name, as its author has it. */
  val fileName: String get() = URLDecoder.decode(url.substringAfterLast('/').replace("+", "%2B"), "UTF-8")
  /** The id of the mod it becomes: the same patch again takes the same place. */
  val modId: String get() = "user-online-${kind.key}-${sha256.take(10)}"
}

/**
 * The patches others have published for original Xbox games, by title ID. The app holds the list only:
 * a patch the user picks is downloaded from its collection (UserMods.download).
 */
object PatchCatalog {
  private const val FILE = "patch_catalog.tsv"

  /** The patches listed for a game's title ID (a game key: 41560035.1). Blocking. */
  fun of(context: Context, gameKey: String): List<CatalogPatch> {
    val id = gameKey.substringBefore('.').uppercase(Locale.ROOT)
    if (id.length != 8) return emptyList()
    return runCatching {
      context.assets.open(FILE).bufferedReader().useLines { lines ->
        lines.filter { it.startsWith(id) }.mapNotNull(::parse).toList()
      }
    }.getOrDefault(emptyList())
  }

  /** A line of the list; null: not one this app reads. */
  internal fun parse(line: String): CatalogPatch? {
    val c = line.split('\t')
    if (c.size < 10) return null
    return CatalogPatch(
      kind = PatchKind.entries.firstOrNull { it.key == c[1] } ?: return null,
      author = c[2],
      region = c[3],
      xbe = c[4],
      notes = c[6],
      sha256 = c[7],
      url = c[9],
    )
  }
}

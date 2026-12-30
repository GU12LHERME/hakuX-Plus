package com.rfandango.haku_x.data

import android.content.Context
import org.json.JSONObject
import java.io.File

/** One game's history: when it was last played (ms, 0: never), for how long in all, and whether it's a favourite. */
data class PlayRecord(val last: Long = 0, val played: Long = 0, val favorite: Boolean = false)

/**
 * The games' history, by game key (GameOverrides.gameKey), for the library's order. One JSON file both
 * processes read afresh and write whole, renamed into place, as ModChoices': the game's process counts
 * the time it runs, the library's marks the favourites.
 */
object PlayLog {
  private const val FILE = "play_log.json"
  private val lock = Any()

  fun all(context: Context): Map<String, PlayRecord> {
    val o = read(context)
    val out = HashMap<String, PlayRecord>()
    for (key in o.keys()) {
      val r = o.optJSONObject(key) ?: continue
      out[key] = PlayRecord(r.optLong("last"), r.optLong("played"), r.optBoolean("favorite"))
    }
    return out
  }

  /** The game ran for ms more, until now. */
  fun add(context: Context, key: String, ms: Long, now: Long = System.currentTimeMillis()) = change(context, key) {
    put("last", now)
    put("played", optLong("played") + ms)
  }

  fun setFavorite(context: Context, key: String, on: Boolean) = change(context, key) { put("favorite", on) }

  private fun change(context: Context, key: String, what: JSONObject.() -> Unit) = synchronized(lock) {
    val o = read(context)
    val r = o.optJSONObject(key) ?: JSONObject().also { o.put(key, it) }
    r.what()
    val file = File(context.filesDir, FILE)
    val tmp = File(context.filesDir, "$FILE.${android.os.Process.myPid()}")
    runCatching {
      tmp.writeText(o.toString())
      if (!tmp.renameTo(file)) tmp.delete()
    }
    Unit
  }

  private fun read(context: Context): JSONObject =
    runCatching { JSONObject(File(context.filesDir, FILE).readText()) }.getOrDefault(JSONObject())
}

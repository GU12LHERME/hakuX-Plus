package com.rfandango.haku_x

import android.content.ContentValues
import android.content.Context
import android.graphics.Bitmap
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import java.io.File
import java.io.IOException
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** The game's frames kept as pictures: Pictures/hakuX Plus, where the phone's gallery finds them. */
object Screenshots {
  private const val FOLDER = "hakuX Plus"

  /** Saves the frame as a PNG named by the game and the time; where it went, for the user. Blocking. */
  fun save(context: Context, frame: Bitmap, game: String): String {
    val time = SimpleDateFormat("yyyy-MM-dd HH.mm.ss", Locale.ROOT).format(Date())
    val name = game.replace(Regex("[\\\\/:*?\"<>|\\p{Cntrl}]"), " ").trim().take(80).ifEmpty { "Xbox" } + " " + time + ".png"
    if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
      // Android 9 asks a permission for the shared folders: the app's own, there
      val dir = File(context.getExternalFilesDir(Environment.DIRECTORY_PICTURES) ?: throw IOException("no storage"), FOLDER)
      dir.mkdirs()
      File(dir, name).outputStream().use { frame.compress(Bitmap.CompressFormat.PNG, 100, it) }
      return dir.path
    }
    val where = Environment.DIRECTORY_PICTURES + "/" + FOLDER
    val resolver = context.contentResolver
    val values = ContentValues().apply {
      put(MediaStore.Images.Media.DISPLAY_NAME, name)
      put(MediaStore.Images.Media.MIME_TYPE, "image/png")
      put(MediaStore.Images.Media.RELATIVE_PATH, where)
      put(MediaStore.Images.Media.IS_PENDING, 1)
    }
    val uri = resolver.insert(MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY), values)
      ?: throw IOException("the gallery refused it")
    try {
      val out = resolver.openOutputStream(uri) ?: throw IOException("can't write it")
      if (!out.use { frame.compress(Bitmap.CompressFormat.PNG, 100, it) }) throw IOException("can't compress it")
      resolver.update(uri, ContentValues().apply { put(MediaStore.Images.Media.IS_PENDING, 0) }, null, null)
    } catch (e: Exception) {
      resolver.delete(uri, null, null)
      throw e
    }
    return where
  }
}

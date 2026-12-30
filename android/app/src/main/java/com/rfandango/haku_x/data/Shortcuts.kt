package com.rfandango.haku_x.data

import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Rect
import androidx.core.content.pm.ShortcutInfoCompat
import androidx.core.content.pm.ShortcutManagerCompat
import androidx.core.graphics.drawable.IconCompat
import com.rfandango.haku_x.LauncherActivity
import com.rfandango.haku_x.R

/** Games on the phone's home screen: a shortcut starts its game right away, and closing it goes back there. */
object Shortcuts {
  fun supported(context: Context) = ShortcutManagerCompat.isRequestPinShortcutSupported(context)

  /** Asks the home screen to take the game's shortcut (it asks the user). False: it can't. */
  fun pin(context: Context, key: String, game: Game, icon: Bitmap?): Boolean {
    val start = Intent(Intent.ACTION_VIEW, game.uri, context, LauncherActivity::class.java)
      .putExtra(LauncherActivity.EXTRA_PATH, game.relativePath)
      .putExtra(LauncherActivity.EXTRA_TITLE, game.title)
      .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK)
    val info = ShortcutInfoCompat.Builder(context, "game:$key")
      .setShortLabel(game.title)
      .setLongLabel(game.title)
      .setIcon(icon?.let { IconCompat.createWithAdaptiveBitmap(adaptive(it)) }
        ?: IconCompat.createWithResource(context, R.mipmap.ic_launcher))
      .setIntent(start)
      .build()
    return runCatching { ShortcutManagerCompat.requestPinShortcut(context, info, null) }.getOrDefault(false)
  }

  /** The disc's square icon in an adaptive icon's safe middle (72 of 108), on black. */
  private fun adaptive(icon: Bitmap): Bitmap {
    val size = 324
    val out = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
    val inset = size / 6
    Canvas(out).apply {
      drawColor(Color.BLACK)
      drawBitmap(icon, null, Rect(inset, inset, size - inset, size - inset), Paint(Paint.FILTER_BITMAP_FLAG))
    }
    return out
  }
}

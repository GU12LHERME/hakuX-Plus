package com.rfandango.haku_x

import android.app.AlertDialog
import android.content.Intent
import android.graphics.Color
import android.graphics.drawable.ColorDrawable
import android.net.Uri
import android.os.Bundle
import android.util.Log
import android.view.KeyEvent
import android.view.MotionEvent
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.SideEffect
import com.rfandango.haku_x.data.AppPrefs
import com.rfandango.haku_x.data.Game
import com.rfandango.haku_x.data.GameOverrides
import com.rfandango.haku_x.data.PlayLog
import com.rfandango.haku_x.data.PreviousVersion
import com.rfandango.haku_x.data.SaveStateStore
import com.rfandango.haku_x.data.Storage
import com.rfandango.haku_x.data.XboxDisc
import com.rfandango.haku_x.data.hdd.Dashboard
import com.rfandango.haku_x.data.hdd.HddStore
import com.rfandango.haku_x.input.InputCapture
import com.rfandango.haku_x.ui.HakuXApp
import com.rfandango.haku_x.ui.theme.AppTheme
import com.rfandango.haku_x.ui.theme.HakuXTheme
import com.rfandango.haku_x.ui.theme.appInDarkTheme
import java.io.File

/**
 * The app's one screen host (Compose: setup, library, settings), and the
 * entry for frontends that launch a game directly (a VIEW intent with the
 * image, or a rom_path extra): those go straight to the core.
 */
class LauncherActivity : ComponentActivity() {
  override fun onCreate(savedInstanceState: Bundle?) {
    super.onCreate(savedInstanceState)
    val prefs = AppPrefs(this)

    val usableFolders = prefs.gamesFolders.filter { Storage.hasReadPermission(this, it) }
    val folderReady = usableFolders.isNotEmpty()
    val lastGame = prefs.lastGameUri
    val lastGameUsable = prefs.lastGamePath?.let { File(it).isFile } == true ||
      (lastGame != null && (Storage.hasReadPermission(this, lastGame) || folderReady))
    prefs.dropStale(lastGameUsable, usableFolders)
    Thread { HddStore(this).deleteLeftovers() }.start()
    // the first start after the update from the xemu-based release: its data comes over first
    val needsMigration = !prefs.previousMigrated && PreviousVersion(this).find() != null

    if (folderReady && launchExternal()) {
      return
    }

    // Insignia's setup started the Setup Assistant or the dashboard, now closed: it opens again
    val openInsignia = prefs.insigniaWizardResume.also { if (it) prefs.insigniaWizardResume = false }

    AppTheme.load(this)
    var windowDark = AppTheme.isDark(this)
    windowTheme(windowDark)
    setContent {
      val dark = appInDarkTheme()
      if (dark != windowDark) {
        SideEffect {
          windowDark = dark
          windowTheme(dark)
        }
      }
      HakuXTheme(dark) {
        HakuXApp(
          needsMigration = needsMigration,
          needsSetup = !folderReady,
          onLaunchGame = { game: Game ->
            Log.i(TAG, "launch: path=${game.relativePath} uri=${game.uri} size=${game.sizeBytes}")
            Storage.persistPermission(this, game.uri)
            startCore(game.uri, game.relativePath, game.title, launchedExternally = false)
          },
          onLaunchState = { game: Game, store: SaveStateStore, slot: Int ->
            Log.i(TAG, "launch: path=${game.relativePath} into savestate slot $slot")
            Storage.persistPermission(this, game.uri)
            holdFrame(store, slot)
            startCore(game.uri, game.relativePath, game.title, launchedExternally = false,
                      state = store.state(slot).absolutePath)
          },
          onLaunchDashboard = {
            Log.i(TAG, "launch: the dashboard")
            /* not remembered as the last game: no disc */
            startActivity(Intent(this, NativeCoreActivity::class.java)
              .putExtra(NativeCoreActivity.EXTRA_DVD_URI, Dashboard.URI))
            finish()
          },
          onLaunchSetup = { uri: Uri ->
            Log.i(TAG, "launch: $uri (Insignia's setup)")
            /* not a library game: not remembered as the last one */
            startActivity(Intent(this, NativeCoreActivity::class.java)
              .putExtra(NativeCoreActivity.EXTRA_DVD_URI, uri.toString()))
            finish()
          },
          openInsignia = openInsignia,
        )
      }
    }
  }

  /** The system bars' icons and the window behind Compose, light or dark as the app's theme is. */
  private fun windowTheme(dark: Boolean) {
    val bars = if (dark) SystemBarStyle.dark(Color.TRANSPARENT) else SystemBarStyle.light(Color.TRANSPARENT, Color.TRANSPARENT)
    enableEdgeToEdge(statusBarStyle = bars, navigationBarStyle = bars)
    window.setBackgroundDrawable(ColorDrawable(if (dark) DARK_WINDOW else Color.WHITE))
  }

  /** The core runs in its own process; this one is done until the next launch. */
  private fun startCore(
    uri: Uri,
    relativePath: String?,
    title: String?,
    launchedExternally: Boolean,
    state: String? = null,
  ) {
    AppPrefs(this).rememberLaunch(uri, relativePath, title)
    startActivity(Intent(this, NativeCoreActivity::class.java).apply {
      putExtra(NativeCoreActivity.EXTRA_DVD_URI, uri.toString())
      putExtra(EXTRA_LAUNCHED_EXTERNALLY, launchedExternally)
      if (state != null) putExtra(NativeCoreActivity.EXTRA_LOADSTATE, state)
      /* a frontend's: the game alone in the app's task (a library left in it
       * goes), so that what's under it when it closes is the frontend */
      if (launchedExternally) addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK)
    })
    finish()
  }

  /* A frontend's launch while the library is open (singleTop). */
  override fun onNewIntent(intent: Intent) {
    super.onNewIntent(intent)
    setIntent(intent)
    if (AppPrefs(this).gamesFolders.any { Storage.hasReadPermission(this, it) }) {
      launchExternal()
    }
  }

  /** The game a frontend asked for, straight to the core; false: none asked. */
  private fun launchExternal(): Boolean {
    val external = externalGame() ?: return false
    Storage.persistPermission(this, external, write = false)
    /* a home screen shortcut (Shortcuts) names the game as the library does, and asks as it does
     * where the game was left with Save and exit */
    val path = intent.getStringExtra(EXTRA_PATH)
    val title = intent.getStringExtra(EXTRA_TITLE)
    val left = if (title != null) leftStates(external, path) else null
    if (left == null) {
      startCore(external, path, title, launchedExternally = true)
      return true
    }
    AlertDialog.Builder(this)
      .setTitle(title)
      .setMessage(R.string.library_left_text)
      .setPositiveButton(R.string.library_left_continue) { _, _ ->
        holdFrame(left, SaveStateStore.EXIT_SLOT)
        startCore(external, path, title, launchedExternally = true, state = left.state(SaveStateStore.EXIT_SLOT).absolutePath)
      }
      .setNegativeButton(R.string.library_left_start) { _, _ -> startCore(external, path, title, launchedExternally = true) }
      .setOnCancelListener { finish() }
      .show()
    return true
  }

  /** The game's states when it was left with Save and exit and not played since. */
  private fun leftStates(uri: Uri, path: String?): SaveStateStore? {
    val (id, version) = XboxDisc.open(this, uri) { it.titleId to it.version } ?: (0L to 0L)
    val key = GameOverrides.gameKey(id, version, path)
    return SaveStateStore(this, key, uri.toString()).takeIf { it.leftAt(PlayLog.all(this)[key]?.last ?: 0L) }
  }

  /** The state's frame on screen while the core starts (NativeCoreActivity holds it). */
  private fun holdFrame(store: SaveStateStore, slot: Int) {
    val held = RelaunchActivity.heldFrame(this)
    runCatching { store.thumb(slot).copyTo(held, overwrite = true) }.onFailure { held.delete() }
  }

  private fun externalGame(): Uri? {
    intent?.data?.let { return it }
    val path = intent?.getStringExtra("rom_path") ?: return null
    val file = File(path)
    return if (file.isFile) Uri.fromFile(file) else null
  }

  /* Controllers' events to the controller settings first (InputCapture). */
  override fun dispatchKeyEvent(event: KeyEvent): Boolean =
    InputCapture.dispatch(event) || super.dispatchKeyEvent(event)

  override fun dispatchGenericMotionEvent(event: MotionEvent): Boolean =
    InputCapture.dispatch(event) || super.dispatchGenericMotionEvent(event)

  companion object {
    private const val TAG = "hakuX-library"
    /** The dark theme's background (ui/theme Theme.kt), behind Compose. */
    private const val DARK_WINDOW = 0xFF121212.toInt()
    /** Set when a frontend launched the game (no library to go back to). */
    const val EXTRA_LAUNCHED_EXTERNALLY = "launched_externally"
    /** A home screen shortcut's game: its path in the games folder and its title. */
    const val EXTRA_PATH = "game_path"
    const val EXTRA_TITLE = "game_title"
  }
}

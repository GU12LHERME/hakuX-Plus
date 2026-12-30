package com.rfandango.haku_x.ui.mods

import android.content.Context
import android.net.Uri
import android.util.Log
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Share
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ListItem
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import com.rfandango.haku_x.R
import com.rfandango.haku_x.data.CatalogPatch
import com.rfandango.haku_x.data.ModCatalog
import com.rfandango.haku_x.data.ModChoices
import com.rfandango.haku_x.data.ModInfo
import com.rfandango.haku_x.data.PatchCatalog
import com.rfandango.haku_x.data.PatchError
import com.rfandango.haku_x.data.PatchException
import com.rfandango.haku_x.data.PatchKind
import com.rfandango.haku_x.data.UserMods
import com.rfandango.haku_x.data.XboxDisc
import com.rfandango.haku_x.ui.common.ActionItem
import com.rfandango.haku_x.ui.common.ConfirmDialog
import com.rfandango.haku_x.ui.common.DeleteButton
import com.rfandango.haku_x.ui.common.EmptyText
import com.rfandango.haku_x.ui.common.Hint
import com.rfandango.haku_x.ui.common.Section
import com.rfandango.haku_x.ui.common.SubScreen
import com.rfandango.haku_x.ui.common.SwitchItem
import com.rfandango.haku_x.ui.common.notify
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.IOException
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

private const val TAG = "hakuX-mods"

/**
 * One disc's mods and cheats (the repository's mods/ folder, and the user's: patches imported or
 * downloaded, UserMods): each on or off. Mods take the next start; cheats also turn on and off in the
 * game's menu while it runs.
 */
@Composable
fun ModsScreen(gameKey: String, title: String, disc: Uri?, onBack: () -> Unit) {
  val context = LocalContext.current
  val scope = rememberCoroutineScope()
  val snackbar = remember { SnackbarHostState() }
  var version by remember { mutableIntStateOf(0) }                 /* the mods read again after one is added or deleted */
  var busy by remember { mutableStateOf<String?>(null) }           /* what is being added: a listed patch's id, or "" */
  var deleting by remember { mutableStateOf<ModInfo?>(null) }
  val game = remember(gameKey, version) { ModCatalog.load(context, gameKey) }
  val choices = remember(gameKey) { ModChoices(context, gameKey) }
  val mods = remember(gameKey, version) {
    mutableStateMapOf<String, Boolean>().apply { game.mods.forEach { put(it.id, choices.mod(it.id)) } }
  }
  val cheats = remember(gameKey) {
    mutableStateMapOf<String, Boolean>().apply { game.cheats.forEach { put(it.name, choices.cheat(it.name)) } }
  }
  val listed by produceState(emptyList<CatalogPatch>(), gameKey) {
    value = withContext(Dispatchers.IO) { PatchCatalog.of(context, gameKey) }
  }

  /** Adds a mod off the main thread (what: busy meanwhile), then says how it went. */
  fun add(what: String, job: () -> UserMods.Added) {
    if (busy != null) return
    busy = what
    scope.launch {
      val said = try {
        val a = withContext(Dispatchers.IO) { job() }
        version++
        if (a.used < a.total) {
          context.getString(R.string.mods_added_part, a.name, a.used, a.total)
        } else {
          context.getString(R.string.mods_added, a.name)
        }
      } catch (e: CancellationException) {
        throw e
      } catch (e: Exception) {
        Log.w(TAG, "$gameKey: not added: ${e.message}")
        whyNot(context, e)
      } finally {
        busy = null
      }
      snackbar.notify(scope, said)
    }
  }

  val pick = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
    if (uri != null && disc != null) add("") { UserMods.import(context, gameKey, disc, uri) }
  }
  val export = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/zip")) { uri: Uri? ->
    if (uri != null && disc != null) scope.launch {
      val ok = withContext(Dispatchers.IO) { runCatching { exportXbes(context, disc, uri) }.isSuccess }
      snackbar.notify(scope, context.getString(if (ok) R.string.mods_export_done else R.string.mods_export_failed))
    }
  }

  SubScreen(title = stringResource(R.string.mods_title), subtitle = title, onBack = onBack, snackbar = snackbar) { padding ->
    Column(Modifier.padding(padding).fillMaxSize().verticalScroll(rememberScrollState())) {
      if (game.isEmpty) {
        EmptyText(stringResource(R.string.mods_none))
      }
      if (game.mods.isNotEmpty()) {
        Section(stringResource(R.string.mods_section_mods))
        Hint(stringResource(R.string.mods_mods_desc))
        for (mod in game.mods) {
          val by = if (mod.author.isNotEmpty()) stringResource(R.string.mods_by, mod.author) else ""
          ModRow(
            name = mod.name,
            summary = listOf(mod.description, by).filter { it.isNotEmpty() }.joinToString("\n").ifEmpty { null },
            checked = mods[mod.id] == true,
            onChange = { v ->
              choices.setMod(mod.id, v)
              mods[mod.id] = v
            },
            onDelete = if (UserMods.isUser(mod.id)) ({ deleting = mod }) else null,
          )
        }
      }
      if (game.cheats.isNotEmpty()) {
        Section(stringResource(R.string.mods_section_cheats))
        Hint(stringResource(R.string.mods_cheats_desc))
        for (cheat in game.cheats) {
          SwitchItem(
            title = cheat.name,
            summary = cheat.note.ifEmpty { null },
            checked = cheats[cheat.name] == true,
            onChange = { v ->
              choices.setCheat(cheat.name, v)
              cheats[cheat.name] = v
            },
          )
        }
      }
      if (disc != null) {
        val added = game.mods.map { it.id }.toSet()
        // a kind the app's own mods cover isn't offered again: two patches of one place undo each other
        val covered = added.mapNotNull {
          when (it) {
            "60fps" -> PatchKind.FPS60
            "widescreen" -> PatchKind.WIDE
            else -> null
          }
        }
        val offered = listed.filter { it.modId !in added && it.kind !in covered }
        if (offered.isNotEmpty()) {
          Section(stringResource(R.string.mods_section_online))
          Hint(stringResource(R.string.mods_online_desc))
          for (p in offered) {
            val kind = kindLabel(p.kind)
            ListItem(
              headlineContent = { Text(kind) },
              supportingContent = {
                Text(
                  listOf(p.notes.takeUnless { it.equals(kind, ignoreCase = true) }.orEmpty(), listOf(stringResource(R.string.mods_by, p.author), p.region).filter { it.isNotEmpty() }.joinToString(" · "))
                    .filter { it.isNotEmpty() }.joinToString("\n")
                )
              },
              trailingContent = {
                if (busy == p.modId) {
                  CircularProgressIndicator(Modifier.size(24.dp), strokeWidth = 2.dp)
                } else {
                  TextButton(
                    enabled = busy == null,
                    onClick = {
                      add(p.modId) {
                        val about = UserMods.About(
                          name = kind,
                          description = p.notes.ifEmpty { null },
                          author = p.author,
                          aspect = when (p.kind) {
                            PatchKind.WIDE -> "16:9"
                            PatchKind.ULTRAWIDE -> "stretch"
                            else -> null
                          },
                          xbe = p.xbe,
                        )
                        UserMods.download(context, gameKey, disc, p, about)
                      }
                    },
                  ) { Text(stringResource(R.string.mods_online_add)) }
                }
              },
            )
          }
        }
        Section(stringResource(R.string.mods_section_import))
        ActionItem(
          title = stringResource(R.string.mods_import),
          summary = stringResource(R.string.mods_import_desc),
          icon = Icons.Filled.Add,
          enabled = busy == null,
        ) { pick.launch(arrayOf("*/*")) }
        ActionItem(
          title = stringResource(R.string.mods_export),
          summary = stringResource(R.string.mods_export_desc),
          icon = Icons.Filled.Share,
          enabled = busy == null,
        ) { export.launch("$gameKey-xbe.zip") }
      }
    }
  }

  deleting?.let { mod ->
    ConfirmDialog(
      title = stringResource(R.string.mods_delete),
      text = stringResource(R.string.mods_delete_text, mod.name),
      confirm = stringResource(R.string.common_delete),
      onConfirm = {
        deleting = null
        UserMods.delete(context, gameKey, mod.id)
        version++
      },
      onDismiss = { deleting = null },
    )
  }
}

/** A mod's row: the whole of it switches the mod, but for its delete button (the user's mods). */
@Composable
private fun ModRow(
  name: String,
  summary: String?,
  checked: Boolean,
  onChange: (Boolean) -> Unit,
  onDelete: (() -> Unit)?,
) {
  ListItem(
    headlineContent = { Text(name) },
    supportingContent = summary?.let { { Text(it) } },
    trailingContent = {
      Row(verticalAlignment = Alignment.CenterVertically) {
        if (onDelete != null) DeleteButton(onClick = onDelete)
        Switch(checked = checked, onCheckedChange = null)
      }
    },
    modifier = Modifier.toggleable(value = checked, role = Role.Switch, onValueChange = onChange),
  )
}

@Composable
private fun kindLabel(kind: PatchKind) = stringResource(
  when (kind) {
    PatchKind.FPS60 -> R.string.mods_kind_60fps
    PatchKind.WIDE -> R.string.mods_kind_wide
    PatchKind.ULTRAWIDE -> R.string.mods_kind_ultrawide
    PatchKind.OTHER -> R.string.mods_kind_other
  }
)

/** Why a patch wasn't added, for the user. */
private fun whyNot(context: Context, e: Exception): String = when (e) {
  is PatchException -> context.getString(
    when (e.why) {
      PatchError.FORMAT -> R.string.mods_err_format
      PatchError.OTHER_GAME -> R.string.mods_err_other_game
      PatchError.OTHER_VERSION -> R.string.mods_err_other_version
      PatchError.NO_MATCH -> R.string.mods_err_no_match
      PatchError.ALREADY -> R.string.mods_err_already
      PatchError.UNSUPPORTED -> R.string.mods_err_unsupported
    }
  )
  else -> context.getString(R.string.mods_err_other, e.message ?: e.javaClass.simpleName)
}

/** The disc's XBEs in a zip: what someone making a patch for it needs. */
private fun exportXbes(context: Context, disc: Uri, to: Uri) {
  val out = context.contentResolver.openOutputStream(to, "wt") ?: throw IOException("can't write it")
  ZipOutputStream(out.buffered()).use { zip ->
    val n = XboxDisc.open(context, disc) { d ->
      d.xbes.count { name ->
        val bytes = d.rootFile(name) ?: return@count false
        zip.putNextEntry(ZipEntry(name))
        zip.write(bytes)
        zip.closeEntry()
        true
      }
    } ?: 0
    if (n == 0) throw IOException("no XBE")
  }
}

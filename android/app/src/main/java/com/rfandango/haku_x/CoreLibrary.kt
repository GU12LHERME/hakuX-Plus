package com.rfandango.haku_x

import android.content.Context
import android.util.Log
import java.io.File

/**
 * The core is packed twice (native/cmake/fex.cmake): for any 64-bit phone, and for the CPUs with the
 * extensions of 2018 on (atomics, half floats, dot products, weaker loads), whose build does in one
 * instruction what the other calls a function for. Which one this phone runs.
 */
object CoreLibrary {
  const val GENERIC = "hakuxcore"
  const val V82 = "hakuxcore82"
  private val NEEDS = setOf("atomics", "fphp", "asimdhp", "asimddp", "lrcpc")

  fun name(context: Context): String {
    // files/core_library names one: comparing the two on a device
    val forced = runCatching { File(context.filesDir, "core_library").readText().trim() }.getOrNull()
    val name = if (forced == GENERIC || forced == V82) forced
    else runCatching { choose(File("/proc/cpuinfo").readText()) }.getOrDefault(GENERIC)
    Log.i("hakuX-app", "core library: $name")
    return name
  }

  /** Every core listed must have all of them: a phone's small and big cores may differ. */
  internal fun choose(cpuinfo: String): String {
    val cores = cpuinfo.lines().filter { it.startsWith("Features") }
      .map { it.substringAfter(':').trim().split(' ').toSet() }
    return if (cores.isNotEmpty() && cores.all { it.containsAll(NEEDS) }) V82 else GENERIC
  }
}

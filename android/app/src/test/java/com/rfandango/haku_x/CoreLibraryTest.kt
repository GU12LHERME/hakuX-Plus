package com.rfandango.haku_x

import org.junit.Assert.assertEquals
import org.junit.Test

class CoreLibraryTest {
  private val a76 = "Features\t: fp asimd evtstrm aes pmull sha1 sha2 crc32 atomics fphp asimdhp cpuid asimdrdm lrcpc dcpop asimddp"
  private val a53 = "Features\t: fp asimd evtstrm aes pmull sha1 sha2 crc32 cpuid"

  @Test fun modernPhonesTakeTheirBuild() = assertEquals(CoreLibrary.V82, CoreLibrary.choose("processor\t: 0\n$a76\nprocessor\t: 1\n$a76\n"))
  @Test fun anOldPhoneTakesTheGenericOne() = assertEquals(CoreLibrary.GENERIC, CoreLibrary.choose("processor\t: 0\n$a53\n"))
  @Test fun mixedCoresTakeTheGenericOne() = assertEquals(CoreLibrary.GENERIC, CoreLibrary.choose("$a76\n$a53\n"))
  @Test fun nothingKnownTakesTheGenericOne() = assertEquals(CoreLibrary.GENERIC, CoreLibrary.choose(""))
}

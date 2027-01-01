OUTPUT_FORMAT(elf32-i386)
SECTIONS {
  .c1 0x2FA060 : SUBALIGN(1) { *(.text.draw .text.streak .text.rnd .text.close_) }
  .c2 0x363770 : SUBALIGN(1) { *(.text.*) }
  .c3 0x35BD00 : SUBALIGN(1) { *thunks.o(.text) *thunks.o(.rodata) *(.rodata.cst4) }
  .c4 0x332DA0 : SUBALIGN(4) { *(.rodata.cst16) *(.rodata.opts .rodata.*) *(.rodata.str*) }
  .data 0x900000 : { *(.data*) *(.bss*) }
  /DISCARD/ : { *(.note* .comment .eh_frame) }
}
ASSERT(SIZEOF(.c1) <= 2944, "c1") ASSERT(SIZEOF(.c2) <= 2816, "c2") ASSERT(SIZEOF(.c3) <= 1120, "c3") ASSERT(SIZEOF(.c4) <= 672, "c4") ASSERT(SIZEOF(.data) == 0, "data")
PAGE = st + 0x5C; CITY_ = st + 0x5D; HUD_ = st + 0x5E;

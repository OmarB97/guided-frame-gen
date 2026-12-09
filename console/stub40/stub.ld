/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
/* The code lies in four places in the unused bytes at the end of the game's code. Two stretches in between are
 * another project's and are never written.
 *
 *   0x8f69310 to 0x8f69500   496 bytes    image_scatter_create, md_set_output
 *   0x8f69500 to 0x8f69570                NOT OURS: the public fps unlocker, up to its v1.32, puts the 111 bytes of
 *                                         its 120 Hz hook here.
 *   0x8f69570 to 0x8f69610   160 bytes    md_crc32, crc8n
 *   0x8f69610 to 0x8f6a800   4592 bytes   the entry (md_hook; the hook byte fixes this address), setup40,
 *                                         setup_fail, s2_unlzma, s2_lz_fill
 *   0x8f6a800 to 0x8f6a9c0                NOT OURS: the same unlocker from v2.0.0 on (ViceTuner) puts up to five
 *                                         pieces of code at 0x8f6a800 to 0x8f6a9b7, its 120 Hz hook among them.
 *   0x8f6a9c0 to 0x8f6c000   5696 bytes   everything else
 *
 * All of it is compiled to position-independent code; calls between the places are plain relative calls. If a place
 * overflows, the link fails with its message below: move functions between the places by their sizes
 * (llvm-nm --print-size --size-sort out/code.elf). A new function goes to the last place.
 * build.py checks the linked file again: the four places, nothing between them, no byte on the two stretches that
 * are not ours, the entry at 0x8f69610. */
ENTRY(md_hook)
SECTIONS {
  . = 0x8f69310;
  .text.low : { *(.text.image_scatter_create) *(.text.md_set_output) }
  ASSERT(. <= 0x8f69500, "the first place below the entry is over its 496 bytes")
  . = 0x8f69570;
  .text.mid : { *(.text.md_crc32) *(.text.crc8n) }
  ASSERT(. <= 0x8f69610, "the second place below the entry is over its 160 bytes")
  . = 0x8f69610;
  .text : { *(.text.entry) *(.text.setup40) *(.text.setup_fail) *(.text.s2_unlzma) *(.text.s2_lz_fill) }
  ASSERT(. <= 0x8f6a800, "the place at the entry is over its 4592 bytes")
  . = 0x8f6a9c0;
  .text.high : { *(.text) *(.text.*) }
  ASSERT(. <= 0x8f6c000, "the last place is over its 5696 bytes")
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }
}

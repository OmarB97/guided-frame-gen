/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
/* The code lies in five places in the unused bytes at the end of the game's code. Three stretches in between are
 * another project's and are never written.
 *
 *   0x8f69310 to 0x8f69500   496 bytes    image_scatter_create, md_set_output
 *   0x8f69500 to 0x8f69570                NOT OURS: the public fps unlocker, up to its v1.32, puts the 111 bytes of
 *                                         its 120 Hz hook here.
 *   0x8f69570 to 0x8f69610   160 bytes    md_crc32, crc8n
 *   0x8f69610 to 0x8f6a800   4592 bytes   the entry (md_hook; the hook byte fixes this address), setup40,
 *                                         setup_fail, the unpacker (s2_unlzma and its helpers), flips_waiting,
 *                                         restore_relative
 *   0x8f6a800 to 0x8f6a9c0                NOT OURS: the same unlocker from v2.0.0 to v2.1.1 (ViceTuner) puts up to
 *                                         five pieces of code at 0x8f6a800 to 0x8f6a9b7, its 120 Hz hook among them.
 *   0x8f6a9c0 to 0x8f6b400   2624 bytes   tick40 (the 30 fps builds: and available_dwords, which build.py adds
 *                                         to this place for them)
 *   0x8f6b400 to 0x8f6b630                NOT OURS: ViceTuner v2.2.0 puts up to seven pieces of code at 0x8f6b400
 *                                         to 0x8f6b62f instead.
 *   0x8f6b630 to 0x8f6c000   2512 bytes   everything else. It ends below 0x8f6bfa8, where another patch set for
 *                                         the game (VI-Patch, its FOV option) has 80 bytes by its own map: the two
 *                                         small functions above are in the other places for that.
 *
 * All of it is compiled to position-independent code; calls between the places are plain relative calls. If a place
 * overflows, the link fails with its message below: move functions between the places by their sizes
 * (llvm-nm --print-size --size-sort out/code.elf). A new function goes to the last place. A function cannot be
 * split: none may grow past the place it is in (tick40 shares 2624 bytes, setup40 4592). flip_refused is kept
 * out of tick40 for that (entry.c).
 * build.py checks the linked file again: the five places, nothing between them, no byte on the three stretches that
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
  .text : { *(.text.entry) *(.text.setup40) *(.text.setup_fail) *(.text.s2_unlzma) *(.text.s2_lz_fill)
            *(.text.s2_lz_bit) *(.text.s2_lz_length) *(.text.s2_lz_tree) *(.text.flips_waiting)
            *(.text.restore_relative) }
  ASSERT(. <= 0x8f6a800, "the place at the entry is over its 4592 bytes")
  . = 0x8f6a9c0;
  .text.tick : { *(.text.tick40) }
  ASSERT(. <= 0x8f6b400, "the place of tick40 is over its 2624 bytes")
  . = 0x8f6b630;
  .text.high : { *(.text) *(.text.*) }
  ASSERT(. <= 0x8f6c000, "the last place is over its 2512 bytes")
  ASSERT(. <= 0x8f6bfa8, "the last place reaches the 80 bytes VI-Patch's FOV option uses at 0x8f6bfa8 (its own map of 9 Dec 2026; not ours to keep free, but v2.0.2 left them free: move a small function to another place, or take this line out if the room is needed)")
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }
}

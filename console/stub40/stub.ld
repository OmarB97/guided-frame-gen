/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
/* Three functions sit in the unused bytes below the entry, so the
 * room from the entry up holds less.
 *
 *   0x8f69310 to 0x8f69500   496 bytes   image_scatter_create, md_crc32
 *   0x8f69500 to 0x8f69570               NOT OURS: the public fps unlocker puts 111 bytes of code here. Never written.
 *   0x8f69570 to 0x8f69610   160 bytes   md_append_no_flip
 *   0x8f69610 to 0x8f6c000   10736 bytes the entry (md_hook; the hook byte fixes this address) and everything else
 *
 * The three functions come from the shared sources in ../stub and are compiled to position-independent code as all
 * of it is; calls between the places are plain relative calls. If one of them grows, the link fails with the
 * message below: pick other functions by their sizes (llvm-nm --print-size --size-sort out/code.elf).
 * build.py checks the linked file again: the three places, nothing between them, the entry at 0x8f69610. */
ENTRY(md_hook)
SECTIONS {
  . = 0x8f69310;
  .text.low : { *(.text.image_scatter_create) *(.text.md_crc32) }
  ASSERT(. <= 0x8f69500, "the first place below the entry is over its 496 bytes")
  . = 0x8f69570;
  .text.mid : { *(.text.md_append_no_flip) }
  ASSERT(. <= 0x8f69610, "the second place below the entry is over its 160 bytes")
  . = 0x8f69610;
  .text : { *(.text.entry) *(.text) *(.text.*) }
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }
}

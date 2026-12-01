/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
ENTRY(md_hook)
SECTIONS {
  . = 0x8f69610;
  .text : { *(.text.entry) *(.text) *(.text.*) }
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }
}

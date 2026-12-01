<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# The program header

The console's graphics library creates a shader from the program bytes plus a 304-byte header that describes its
registers, user data and size. That header format is the game's, and a filled-in header only exists inside the game.
**This repo ships none.** The stub starts with an empty header field and fills it on the console:

1. During setup it reads the header of the game's own small copy shader from the running game (read only).
2. The running game has rewritten a few fields of that header in place (offsets turned into addresses, a pointer to
   the program). The stub puts those fields of its copy back to their starting form.
3. It checks the copy with a CRC. If it is not the expected header (another game version, another patch in the way),
   it stops with status 16 and switches nothing on.
4. It edits the fields that must describe our program instead:

| Field | Value |
|---|---|
| Code size at +0x44 (u32) | the packer's size: `0x348` |
| Program resource word 1 at +0xb4: vector and scalar register counts | from the assembled program: `ceil(vector registers / 4) - 1` and `ceil(scalar registers / 8) - 1`, where using VCC counts as two scalar registers: `0x014f` |
| Program resource word 2: user data register count | 2 |
| User data count bytes at +0x76 and +0x10a | 2 |

The copy shader has the same 8x8x1 group shape and two user data registers as the packer, which is why it is the one
borrowed from.

| Program | Bytes | Highest vector register | Highest scalar register plus VCC | Resource word 1, low 16 bits |
|---|---:|---:|---:|---:|
| `packer_cs.s` (reference) | 372 (`0x174`) | v31 (32 registers) | s31 + VCC (34) | `0x0107` |
| `packer_cs_v2.s` (loaded) | 840 (`0x348`) | v62 (63 registers) | s39 + VCC (42) | `0x014f` |

Changing the program's size or register use changes these values; the header cannot be reused unchanged.
The build scripts never open a game executable.

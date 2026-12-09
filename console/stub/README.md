<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# Console stub

The code that runs inside GTA VI 01.002.001. Freestanding C and a few lines of assembly; no SDK headers.

| File | What it is |
|---|---|
| `hook.S` | Entry from the game's per-frame flip call. Forwards the game's arguments and returns to it. |
| `entry.c` | The per-frame logic: switches, phases, guards, the data flip, the flip-rate value, stop and teardown. Includes the three files below. |
| `setup.c` | Memory for the data pictures, the descriptor table and the packer program; the program header (see `../packer/HEADER.md`). |
| `bind.c` | Fills the descriptor table and the dispatch packets for one frame. |
| `dcb.c` | Appends the packets to the game's command buffer the way the game itself does. |
| `profile.h` | The profile block: every number that depends on output size, rhythm and data format. It is data in the state, not code. |
| `layout.c` | Prints the offsets of the state block's fields (used by the build and for reading status). |
| `host_test.c` | Runs the per-frame logic against mocks on your own machine. |
| `stub.ld` | Places the code at its address in the game. |
| `dispatch_template.py` | The 148-byte GPU packet sequence for the packer's dispatch. Two of its words are zero and are filled in from the game's memory at setup. |
| `build.py` | Builds the packer programs and the stub, writes one starting state per profile, runs the host test, compares with the published hashes. |

The profile numbers are written by `../profiles/profile_data.py`.

```
python3 build.py
```

Needs `clang`, `ld.lld`, `objdump` and `llvm-mc`, taken from your PATH. To use other copies, set `CLANG`, `LD_LLD`,
`OBJDUMP` and `LLVM_MC` to their paths, for example with Homebrew's LLVM on a Mac:

```
CLANG=/opt/homebrew/opt/llvm/bin/clang LD_LLD=$(which ld.lld) LLVM_MC=/opt/homebrew/opt/llvm/bin/llvm-mc python3 build.py
```

The build needs Python 3 only; numpy is needed by the packer simulators, not by the build. No game file is read.

## Published build

**Ran on a PS5 Pro on 1 Dec 2026 with the `1080p60` file**, about five minutes of play; the `standard-v2` file has not
run. Built on 1 Dec 2026:

| | Bytes | SHA-256 |
|---|---:|---|
| Code (60 Hz family) | 7,514 of 10,736 | `497abbb2e911627372dc2a73527b4d5552baf350779a8e5651d5e35e91530a35` |
| Starting state, standard-v2 | 8,848 | `eabd286e472ccfe4f66208d4ab814af8f4951a4c729862b5e1b71c4ee9bc1387` |
| Cheat file, standard-v2 (`../cheat-file`) | 45,137 | `fcb24afbfc1a20632a6daa88ddecf036b14ee88fe54fa70aaa3e14916f172855` |
| With the label 01.002.002 (no close fix) | 45,040 | `8ec7640b60d29f91902f366b89e55c2badd305b9d92997304633302436dda29e` |
| Cheat file, 1080p60 | 45,133 | `ff9b9656069d4618332c23e418bef2120ae5bde2fde6e8b7fe6c06162fa89ff4` |

These bytes come from LLVM 23.1.2: clang 23.1.2, ld.lld 23.1.2 and llvm-mc 23.1.2 (checked with Homebrew's builds on
macOS). Other compiler versions give different code bytes from the same source. Such builds pass the host test but
are not the published bytes. `build.py` stops when the hashes differ; `python3 build.py --any` keeps such a build.

### The build before it, which ran

An earlier build of this stub has been in use on a PS5 Pro since 28 Nov 2026 (profile standard-v2). This build differs from it in four ways:

- **The code starts at 0x8f69610 instead of 0x8f69310**, and the hook byte is 0x74 instead of 0x71. The public fps
  unlocker v1.20 writes 111 bytes at 0x8f69500, inside the old range. With both loaded, either this stub was refused
  or the game crashed at start.
- **The two shader checksum words of the dispatch packet are zero in the state.** At setup the stub copies them from
  its checked copy of the game's program header (offsets 0xa4 and 0xac), so the GPU gets the same words as before
  and the files carry nothing taken from the game.
- **The data picture is queued before the game's own flip, not after it** (`MD_DATA_FIRST`), and the header's lead
  field is 1 instead of 2: a data picture belongs to the game picture that follows it. In the old order the stub
  could write into a data picture that was still waiting to be shown; at 60 Hz that showed as a stale data picture
  about once in 3,600. The PC side must read the lead field for this build.
- **Six table blocks instead of two** (`MD_TABLE_RING`). The stub writes a frame's table block (the two game
  descriptors and the frame counter) when the game records the frame; the GPU reads it when it runs the frame's
  pass, which can be two frames later. With one block per data picture the stub could overwrite a block before the
  GPU had read it, and that data picture carried the counter of a later frame. Each data picture now has three
  blocks, used in turn. A block is 256 bytes of memory the stub already had. Found by reading the code; the fault itself was
  never identified in a capture.

`out/manifest.json` lists the build ID, addresses, state field offsets, profile numbers and phase values.

## Code families

The sources hold two code families. This folder's build is the 60 Hz family (`MD_BUILD_FAMILY=60`), which serves
every profile with 60 Hz output. The 120 Hz family (`MD_BUILD_FAMILY=120`) is for 30 fps at 120 Hz and is not built
as such in this release. The 40 fps sender in `../stub40` compiles `setup.c`, `bind.c`, `dcb.c`, `profile.h` and
`hook.S` from here with the 120 Hz family's settings, so a change to those files changes both builds.

## Status values

The stub reports a status in its state (0 = fine). On any of these nothing is switched on:

| Value | Meaning |
|---|---|
| 16 | The program header in the running game is not the one expected (another game version or another patch in the way). |
| 17 | The profile is missing or damaged. |
| 18 | A profile number is out of range. |
| 19 | The output mode is not the profile's. Only checked for profiles that list output modes; the 60 Hz profiles list none, so the stub cannot see the console's output resolution. |
| 20 | The level form (HDR or SDR), the output descriptor and the loaded program do not agree. |
| 24 | The profile belongs to the other code family. |

All addresses are relative to the game executable's load base.

<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# Capture profiles

The [2.1 test builds](../../docs/setup-2.1.md) add three 30 fps options. Build them with `python3 build.py --group=3` for 1080p60, `--group=4` for 1440p60 or `--group=2` for 1080p120. Each writes to its own `out-pieces-N` folder. The 60 Hz modes send one data picture, then one scene picture. At 120 Hz the second scene picture repeats once, keeping four refreshes per game frame. The default build still checks the published 40 fps hashes.

## 40 fps sender

The code that runs inside GTA VI 01.002.001 when the game runs at 40 fps on a 120 Hz output. For every game picture it
sends two pictures of its own in the two refreshes the game leaves free, before the game picture they belong to. With
the switch byte at 0 these are two data pictures, a base picture and a detail picture; the other values are described
below.

It does not make the game run at 40 fps and does not switch the console to 120 Hz; the public fps unlocker does
(`../../docs/setup.md`). The sender carries nothing of the unlocker and looks only at the result.

| File | What it is |
|---|---|
| `entry.c` | The whole sender: checks, setup, the flip-interval value, the GPU passes and the two flips queued before each game flip, the switch byte, the slow-frame watch, stop. Includes `setup.c`, `bind.c` and `dcb.c` from `../stub` and the unpacker `../packer/slot2_unlzma.h`. |
| `layout.c` | Prints the offsets of the state's fields (used by the build and for reading status). |
| `host_test.c` | Runs the sender's logic against mocks on your own machine. |
| `stub.ld` | Places the code at its five places in the game. |
| `build.py` | Builds the GPU programs (`../packer`), the code and the starting state, runs the host test, compares with the hashes below. |

The hook is `../stub/hook.S`, the profile block is `../stub/profile.h`, and the numbers of the profile come from
`../profiles/profile_data.py` (`1080p120-40fps`).

```
python3 build.py
```

Needs `clang`, `ld.lld`, `objdump` and `llvm-mc` on your PATH, or `CLANG`, `LD_LLD`, `OBJDUMP` and `LLVM_MC` set to
their paths. No game file is read.

## The switch byte

While data is on, the byte at 0xE7C7FFD says what a group is. It can change while the game runs.

- **0**: the base data picture, the detail data picture, then the game's own picture. Seven GPU passes.
- **1 to 6**: the same two data pictures, and one more pass (`../packer/pieces_pick2_cs.s`) that writes a 1920x1080
  picture from the game's 3840x2160 screen picture, each pixel mixed from the 2x2 block under it with one of three
  tables of weights. The game's flip shows that picture in place of the game's own, with the game's own mode and
  argument. 4 to 6 use the tables of 1 to 3 with colour form 1.
- **7 and 8**: two pick pictures for each game frame. A group is then one data picture (header version 5; the base
  samples travel inside its packet, `../../docs/data-format.md`), pick picture A, and pick picture B on the game's
  own flip. Pick position inside the 2x2 block (x + 2y) for the header's frame counter `c`: A = {0, 1, 3, 2}[c & 3],
  B = 3 - A; 8 asks for colour form 1. Seven passes: no base pass, and one pieces pass that reads the game's picture
  once and writes both pictures.
- **9 and 10**: the group of 7 and 8 with the game's HUD picture as one more input of the encode pass, whose packet
  then carries HUD records.
- **11 to 14**: the group of 9 and 10 with another pieces pass (`../packer/slot2_pick.cl`), which also reads the
  game's picture without the HUD and counts the pixels that the PC could not bring back to the game's own (more than
  4 codes off). With 11 and 12 the pick pictures are made from the picture without the HUD wherever the HUD covers a
  pixel; with 13 and 14 they keep the HUD. 12 and 14 ask for colour form 1.
- **15 to 18**: 11 to 14 with colour form 2. Each group of 2x2 pixels of a pick picture has the mean colour of one
  of its four blocks: B the block at its pick position, A the opposite one. 15 and 16 give the same pictures, 17 and
  18 too.
- **19 and up**: refused.

Any frame without a data group, and any frame on which the game's values are not the expected ones (flip index 0 or
1, screen size 3840x2160, a buffer address on a 64 KiB boundary), shows the game's own picture untouched. A refused
switch value, and a change of value between the flips of one frame, give the group of two data pictures. If the flip
of picture A is refused, the game's own flip shows A, so a picture on screen is always the one its place in the group
says. With 9 and up, a HUD picture that is missing or not of the expected kind gives the group of 7 and 8, and the
packet says that no HUD is known. With 11 and up, a picture without the HUD that is missing or not of the expected
kind leaves the pick pictures as 13 and 14 make them.

With 12 or more flips waiting in the video output's queue, no data group is sent on that frame and the game's own
picture is shown; the hook does not wait.

What the sender holds:

- Six pictures of its own: two banks of two data pictures, and two pictures (indices 6 and 7) for what the game's
  flip shows. Pick picture A is written into the picture that holds the base data with the values 0 to 6.
- Its function table, pool records, setup diary (520 bytes) and its copy of the game's program header live in the
  block it takes from the game's heap (2,248 bytes), because the state has no room for them. A failed setup keeps
  the block. The pass packets lie in the code pool.
- The profile's number ranges are checked when the state is built (`build.py` and the host test), not on the
  console. A short check stays there: the mark, the size, the family, 120 Hz, no six-bit form, a picture size in
  range. The state's sum still covers every byte of the profile.
- The program bundle is packed as a raw LZMA stream (`../packer/build_slot2_blob.py`: 9,085 bytes for 18,248) and
  unpacked at setup by `../packer/slot2_unlzma.h`. The unpacker's tables (9,838 bytes) lie in the code pool from
  offset 0xa000, behind the pass packets, and are cleared after use. A bundle that does not unpack, or unpacks to
  other bytes than its CRC says, ends the setup with status 21.
- The code lies in five places in the unused bytes at the end of the game's code (`stub.ld`): 496 bytes at 0x8f69310
  and 160 at 0x8f69570 below the entry, 4,592 from the entry at 0x8f69610, 2,624 at 0x8f6a9c0 and 2,512 at 0x8f6b630.
  The three stretches in between are the public fps unlocker's and are never written (`../../docs/known-limits.md`):
  0x8f69500 to 0x8f69570, where it puts the 111 bytes of its 120 Hz hook up to its v1.32; 0x8f6a800 to 0x8f6a9c0, where
  it puts up to five pieces of code from v2.0.0 to v2.1.1 (as ViceTuner); and 0x8f6b400 to 0x8f6b630, where ViceTuner
  v2.2.0 puts up to seven pieces instead (each with its own frame generation and LFC off).
  `build.py` and the cheat file's maker refuse a build with a byte on any of the three. `code.bin` starts at
  0x8f69310 and the manifest's `ranges` name the five places; the cheat file writes each place in pieces of its own.

## When it sets itself up

Only when all of this holds on a hooked frame; until then it writes nothing and takes no memory:

- the setup switch is on (the helper sets it once the cheat file's checks have held: motion and depth buffers at
  2560x1440, two screens, HDR format, frame time 25,000 microseconds);
- the console's video library reports the 120 Hz output mode for the game's screen (asked every frame);
- the game's own flip interval is 3 refreshes (2 is accepted as well);
- the state passes its CRC and the game's program header passes its own.

If the output mode stops being 120 Hz later, data stops and the game's interval is put back.

If only the game's frame time changes, another patch is changing the frame rate: ViceTuner v2.1.1 sets 8,333 microseconds
in the pause menu and on the map. Data then waits, and the game's interval is put back if the byte still reads as the
sender's. Data comes back when the frame time is 25,000 or 33,333 microseconds again.

## The build

| | Bytes | SHA-256 |
|---|---:|---|
| Code | 10,229 of 10,384 | `74388411000862edb89464c69692acd876ebef2aa46c01797b7ba370ce6fb7e9` |
| Starting state | 10,032 of 11,032 | `e3921c3f87efc36c6ebdd87b78feef342afdc29fa6315a11dc367d18ff179683` |
| Cheat file (`../cheat-file`) | 95,658 | `806120de1a0cf7d49218daae760d09259281e9b3195b4874f0fc8ed973549646` |
| The same with the label 01.002.002 | 95,658 | `12b5302b809d3a1363b25ced092c5cd5a25a01bd9870fe2c5e0d3e958ff9b3ab` |

The code's bytes and room are those of the five places together. `code.bin` (11,371 bytes) runs from 0x8f69310 to the
last byte used and holds zeros between the places; its hash is the one above.

These bytes come from LLVM 23.1.2 (clang, ld.lld and llvm-mc 23.1.2). The packed bytes of the bundle come from the
LZMA library of the Python that builds (liblzma 5.8.4 for these numbers); another version may pack to other bytes,
and the build then has other hashes, with the same programs inside. `build.py` stops when the hashes differ;
`python3 build.py --any` keeps such a build.

To fit the five places the code is built with four compiler settings that few projects use (`build.py`,
`compile_code`, says what each does), and one function that runs only when a flip is refused is kept out of the
largest one, tick40, which cannot be split and has 2,573 bytes of the 2,624 between two of the unlocker's stretches.
The last place ends at 0x8f6bf7b, below 80 bytes that VI-Patch's FOV option uses by its own map (`stub.ld`). Two
checks were made on this build because of the settings, both on a Mac. The host test, built for x86-64 with the same settings
(`clang -target x86_64-apple-macos13` and the settings of `compile_code`, `host_test.c`), passes under Intel
emulation. And in the linked code, every register a function really changes, in its own instructions or in a function
it calls, is one the compiler tells that function's callers it changes (`-mllvm -print-regusage` against
`llvm-objdump -d out/code.elf`), and each of rbx, rbp and r12 to r15 that a function writes is pushed and popped by
it.

The build of release v1.0.2 sent the two data pictures only (code `44d4633a...`, state `053470ab...`). It ran on a
PS5 Pro on 1 Dec 2026, in play for more than four hours, with the public fps unlocker v1.21. This tree no longer
builds it.

### Design points

- **Data pictures first.** The two data pictures are queued before the game's own picture. At a steady 40 fps the
  console keeps several flips queued; in this order the sender never writes into a data picture that is still
  waiting to be shown.
- The two shader checksum words of each dispatch packet are copied from the game's program header at setup; the
  state holds zeros in their place (as in `../stub`).
- The slow-frame watch (below).
- The data pictures are handed back to the video output 8 hooked frames after data stops: at a steady 40 fps up to
  five flips can still be queued.
- Six table pages (`M40_TABLES`), three for each set of data pictures, used in turn. The stub writes a group's table
  page (the two game descriptors and the frame counter) when the game records the frame; the GPU reads it when it
  runs the group's passes, which can be two frames later. With one page per set, the stub could overwrite a page
  before the GPU had read it. The extra pages cost about 4 KiB.
- `setup40` and `tick40` are kept out of line. Built in one piece, the same source is about 1,000 bytes larger.

## Slow-frame watch

If another patch fixes the video output's flip rate, each picture stays up for three refreshes, data pictures
included, and the game runs at about 13 frames a second while data is on. Code inside the game cannot read the game's
code to look for such a patch, so the sender times its own groups with the counter it already uses for the
output-mode read.

- A trip: 16 groups in a row, each more than 60 ms after the one before. One long frame or a pause is one gap.
- At a trip data goes off for 400 hooked flips (10 s at 40 fps), then it is tried again.
- The third trip ends data until the game restarts: status 25.
- 1,200 groups without a trip (30 s) set the trip count back to zero.

## Status values

Phase: 0 not set up, 1 ready, 3 stopped, 4 failed. Status 0 is fine. Field offsets are in `out/manifest.json`.

| Status | Meaning |
|---|---|
| 1, 5, 7, 8 | Memory for the runtime block, the table and program pools, the extra pictures or the work buffers was refused. |
| 10 | The video output refused the four data pictures. |
| 11 | The video output refused to release them when setup was switched off. |
| 12 | A dispatch packet or the output table could not be bound. |
| 13 | A data flip was refused. |
| 16 | The program header in the running game is not the one expected (another game version, or another patch in the way). |
| 17 | The state or its profile is damaged or belongs to another build. |
| 21 | The GPU programs did not unpack to their CRC, or the game refused one. |
| 22 | The game's command buffer had no room for a group. |
| 23 | The game's flip interval held a value that neither the game nor the sender puts there. |
| 25 | The slow-frame watch tripped three times: another patch is holding the frame rate. |

13, 22, 23 and 25 stop the data until the game restarts; the others mean nothing was switched on.

All addresses are relative to the game executable's load base.

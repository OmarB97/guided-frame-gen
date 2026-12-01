<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# 40 fps sender

The code that runs inside GTA VI 01.002.001 when the game runs at 40 fps on a 120 Hz output. For every game picture it
sends two data pictures, a base picture and a detail picture, in the two refreshes the game leaves free. The order
on the cable is: the two data pictures first, then the game picture they belong to.

It does not make the game run at 40 fps and does not switch the console to 120 Hz; the public fps unlocker does
(`../../docs/setup.md`). The sender carries nothing of the unlocker and looks only at the result.

| File | What it is |
|---|---|
| `entry.c` | The whole sender: checks, setup, the flip-interval value, the seven GPU passes and two data flips queued before each game flip, the slow-frame watch, stop. Includes `setup.c`, `bind.c` and `dcb.c` from `../stub`. |
| `layout.c` | Prints the offsets of the state's fields (used by the build and for reading status). |
| `host_test.c` | Runs the sender's logic against mocks on your own machine. |
| `stub.ld` | Places the code at its address in the game. |
| `build.py` | Builds the GPU programs (`../packer`), the code and the starting state, runs the host test, compares with the published hashes. |

The hook is `../stub/hook.S`, the profile block is `../stub/profile.h`, and the numbers of the profile come from
`../profiles/profile_data.py` (`1080p120-40fps`).

```
python3 build.py
```

Needs `clang`, `ld.lld`, `objdump` and `llvm-mc` on your PATH, or `CLANG`, `LD_LLD`, `OBJDUMP` and `LLVM_MC` set to
their paths. No game file is read.

## When it sets itself up

Only when all of this holds on a hooked frame; until then it writes nothing and takes no memory:

- the setup switch is on (the helper sets it once the cheat file's checks have held: motion and depth buffers at
  2560x1440, two screens, HDR format, frame time 25,000 microseconds);
- the console's video library reports the 120 Hz output mode for the game's screen (asked every frame);
- the game's own flip interval is 3 refreshes (2 is accepted as well);
- the state passes its CRC and the game's program header passes its own.

If the output mode stops being 120 Hz later, data stops and the game's interval is put back.

## Published build

**Ran on a PS5 Pro on 1 Dec 2026** (in play for more than four hours, with the public fps unlocker v1.21). Built on 1 Dec 2026:

| | Bytes | SHA-256 |
|---|---:|---|
| Code | 9,195 of 10,736 | `44d4633aa92ee72994956b5490e10ec1619fe85bb2e611f31b1303d4acda6617` |
| Starting state | 10,976 of 11,032 | `053470abd604e2e4e50be9301a9a97ebb3223b9a61bfdeebf94b3d7ef3757c43` |
| Cheat file (`../cheat-file`) | 91,545 | `907f509603c1d16e1f2cf68863649484c51ff1350611a643669f48a738d0ba63` |
| The same with the label 01.002.002 | 91,545 | `8d3984f1976f8acb46b6c994aa01631c9b5bbc269aaf9add5fc6f6e55a0762df` |

These bytes come from LLVM 23.1.2 (clang, ld.lld and llvm-mc 23.1.2). `build.py` stops when the hashes differ;
`python3 build.py --any` keeps such a build.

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

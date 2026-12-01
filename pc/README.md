<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# PC side: Veyra with the game's motion data

[Veyra](https://github.com/Likely7/Veyra-NRVideo) shows the console's picture on the PC and makes the in-between
pictures with NVIDIA frame generation. Stock Veyra has to guess how things move from the pictures alone. With the
patch in this folder it reads the game's own motion and depth from the data pictures the console sends, hides those
pictures, and hands the data to frame generation for each game picture.

| Folder | What it holds |
| --- | --- |
| `veyra-patches/` | One patch on Veyra `v2.2.2` (commit `52481824`). Applied, it gives exactly the source of the installed build described under "What ran". |
| `settings/` | The two small settings files the patched program reads, one set per profile family. |
| `reference/` | The codec of the 40 fps detail picture as a single C++ header, the same file the patch adds to Veyra. |
| `tests/` | Sixteen test programs and five recorded traces, with one script that builds and runs them. |
| `tools/` | A program that replays your own raw capture through the reader and says what every game picture got. |

## Build

You need what Veyra v2.2.2 itself needs on Windows (Visual Studio 2022 build tools, CMake, Ninja, Qt, an NVIDIA RTX
card). Follow Veyra's own build instructions, with the patch applied first:

```sh
git clone https://github.com/Likely7/Veyra-NRVideo veyra
cd veyra
git checkout v2.2.2
git apply --index <this tree>/pc/veyra-patches/0001-game-motion-data-for-frame-generation.patch
```

Build the target `veyra_qml_ui` in a Release configuration. If you want Veyra's 4K upscaler (NVIDIA Video Super
Resolution), give CMake the folder of the CUDA headers with `-DVEYRA_CUDA_DRIVER_INCLUDE_DIR=<folder with cuda.h>`;
without it the program builds and runs, but that upscaler is not offered.

Then run the tests against the patched source (they need Python 3 and a C++20 compiler, no capture card):

```sh
python pc/tests/run_receiver_tests.py <patched veyra folder>
```

## Settings

Copy two files next to `veyra_qml_ui.exe`. Veyra reads `extguide.ini` again about once a second, so you can change it
while it runs; `extguide-heartbeat.cfg` is read at start.

- `extguide.ini`: take `settings/40fps/extguide.ini` for the 40 fps profile, `settings/60hz/extguide.ini` for the
  60 Hz profiles. The line that matters is `refreshes=3` for 40 fps: it switches on the reader for two data pictures
  per game picture.
- `extguide-heartbeat.cfg`: put your console's address in the `host=` line. While Veyra is capturing it tells the
  helper on the console once a second that it is there. Without this file, or when Veyra closes, crashes or loses
  the capture, the console stops sending data pictures within three seconds. That covers the PC side only: a
  screen that shows the console's own output while Veyra is capturing still shows them
  (see [known limits](../docs/known-limits.md)).

In Veyra's capture dialog:

| Setting | 40 fps profile | 60 Hz profiles |
| --- | --- | --- |
| Capture size and rate | 1920 x 1080 at 119.88 Hz | 2560 x 1440 at 59.94 Hz |
| Pixel format | P010 | P010 |
| Input color (SDR / HDR) | **HDR · PQ** for an HDR profile | **HDR · PQ** for an HDR profile, **SDR · 709** for an SDR one |
| Frame generation | 3X | 2X |

Set the input color by hand and do not leave it on Auto. Veyra asks the capture card whether the signal is HDR only
once, when it connects. If the console shows a black picture or is changing its video mode at that moment, the whole
session stays SDR and looks washed out until you reconnect. A fixed choice does not depend on that moment. Reconnect
the capture after changing it.

## Which picture the data belongs to

Every data picture starts with a small header. Its `lead` field says which game picture the data describes:

- `lead` 1, sent by every profile this release builds: the data belongs to the game picture that **follows** it. At
  40 fps the order on the cable is base, detail, game picture; the reader checks that base and detail belong together
  and passes the game picture on at once with both attached. At 60 Hz it is data picture, then game picture.
- Any other value stands for another order, which no profile in this release sends. The reader has a rule for it
  all the same: at 60 Hz the data after game picture j goes to picture j + `offset` (`extguide.ini`, default 2); at
  40 fps the pair goes to the game picture before it, which is held for two refreshes until its data has arrived.

Data is only used when it passes its checks. A base and a detail that name different frames, or a detail that was
made from other base content than the one received, leave their game picture with no game data; frame generation
then uses Veyra's own motion estimate for that one picture. The reader never moves data to a neighbouring picture
to fill a gap.

As a second, independent check the reader compares the pictures themselves: motion that belongs to a picture moves
the previous picture onto it. `lag=auto` (the default) lets that measurement choose between the data sent with a
picture and the data sent one or two pictures earlier; it only ever moves on clear evidence and it only hands out
checked data. It guards against a sender whose data runs ahead of its pictures under load. With this release's
builds it reports "own" and stays at 0. `lag=0`, `1` or `2` fixes the choice.

## Reading the log

All lines are in Veyra's log file. While data flows, look at these:

| Tag | Once per | What it says |
| --- | --- | --- |
| `[extguide40-why]` | second | `pictures` released in that second and what they carried: `detail` (base and detail), `base` (base only), `none`. Then one count per reason for a picture without full detail: `counter` and `fingerprint` (base and detail contradict each other; their sum is `baseTorn`), `oversize`, `damaged`, `frame`, `adjacency`, `missing`, `nobase`. `late` counts pictures passed on more than two refreshes after they arrived. In normal play `detail` equals `pictures` and everything else is 0; now and then one picture has `nobase` 1 (the session under "What ran" shows how often). |
| `[extguide40-delivery]` | second | Totals since the capture connected. `baseFallback` is every picture without full detail. `maxHoldMs` is the longest a picture waited for its data: 0 with this release's order in normal play; the longest seen is one refresh (8.3 ms). |
| `[extguide40-align]` | second | `checked`: pictures with enough motion to compare. `clear`: those with a clear answer. `own`, `oneEarlier`, `twoEarlier`: which data fitted. `lag`: the choice in use. A still scene gives no clear answers, and that is fine. |
| `[extguide]` | two seconds | The 60 Hz reader's counters, and at 40 fps how many pictures were guided. |
| `[extguide-hb]` | change | The heartbeat: whether the helper answered and whether it reports the data on. |
| `[extguide] data pictures kept off the screen by their header` | two seconds, while it happens | Data pictures that arrived while their data was not in use (`enable=0`, or the moment it is switched on). They are dropped like any other data picture. |

With `dump=N` in `extguide.ini` Veyra writes the next N capture samples, game pictures and data pictures alike, as
raw files into `extguide-dump` next to the program. `tools/capture_trace.cpp` reads such a folder.

## What ran

The build made from exactly this source was installed on 1 Dec 2026 on one PC: Windows 11, an RTX 5090 and an
Elgato 4K X. No other graphics card and no other capture card has been tried. It passed its tests there and has
been played, with this tree's console builds:

- **40 fps profile, this build**, 18:22 to 20:15 UTC on 1 Dec (the session went on after these figures were
  read from the log): capture 1920 x 1080 at 119.88 Hz in P010, HDR, 3X frame generation. 248,969 game pictures in
  112 minutes, 99.3 % of them with full detail, none late. The game ran at 37 pictures a second in the middle (32
  to 40 for nine tenths of the time), and three times as many were shown. No data picture reached the screen. The
  pictures without full detail:
  - 1,407 (0.57 %) were refused as a torn base. They came on seven occasions, in bursts of up to nine seconds in
    which nearly every picture was refused. The PC used its own estimate for those pictures. The cause is not
    known yet.
  - 323 (0.13 %) arrived with no data before them, one at a time, often eight or seventeen seconds apart.
  - Three times the data stopped for a second or two and came back by itself.
- **`1080p60`, the build one commit before this one** (it differs from this source in comments only), 17:57 to
  18:02 UTC: capture 1920 x 1080 at 59.94 Hz in P010, 2X frame generation. 8,702 game pictures in 4 minutes 50
  seconds, 8,699 of them guided by the data, none lost after the first second, none stale, no data picture on
  screen, 60 pictures a second shown. The person playing saw nothing wrong.
- **40 fps profile, that same earlier build**, 17:39 to 17:44 UTC: 11,734 game pictures in 5 minutes 15 seconds,
  98.9 % of them with full detail, none late. In two of those minutes about one picture a second was refused as a
  torn base (113 in all).

Before that, an earlier build of the same day ran in play: capture 1920 x 1080 at 119.88 Hz in P010, HDR, 3X frame
generation, 4K HDR output, with a PS5 Pro sending the 40 fps profile in the order described above. The figures
here are its own log of one session of eight minutes (00:28 to 00:36 UTC on 1 Dec, with the console build before
the one in this tree, which sends in the same order): it released 18,471 game pictures, 99.9 % of them with full
detail, none late and none held. The longer play later that night, with this tree's console build, is described in
[known-limits.md](../docs/known-limits.md#40-fps-at-120-hz); its figures are the console's counters, not this log.
A capture of 96 samples from that session is the trace `tests/traces/physical-data-first.trace`: 31 game pictures,
29 with full detail (the first two came before the reader had learned the cable's levels), two repeated pictures
dropped.

That build differs from this source in one behaviour (the rest is comment wording). In this source a picture with
a data header never reaches the screen, whether or not its data is in use. The build that played let one or two
seconds of data pictures through as ordinary pictures when the data was switched off in `extguide.ini` while the
console was still sending. `tests/test_hidden_data.cpp` replays the headers of the same 96 samples
with the data off: 63 data pictures dropped, 33 game pictures shown.

The 60 Hz reader with `lead` 1 ran on hardware at 1920 x 1080 (above), not yet at 2560 x 1440. Its code is tested
on encoded pictures at both sizes (`run_receiver_tests.py --p010`).

## Not in this folder

- A helper that recommends capture-card settings, and a reader for a 30 fps profile with three data pictures per
  game picture at 120 Hz. Both exist as drafts. Neither is tested against the formats this release sends, so they
  are left out.

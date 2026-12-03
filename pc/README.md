<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# PC side: Veyra with the game's motion data

[Veyra](https://github.com/Likely7/Veyra-NRVideo) shows the console's picture on the PC and makes the in-between
pictures with NVIDIA frame generation. Stock Veyra has to guess how things move from the pictures alone. With the
patch in this folder it reads the game's own motion and depth from the data pictures the console sends, hides those
pictures, and hands the data to frame generation for each game picture.

| Folder | What it holds |
| --- | --- |
| `veyra-patches/` | One patch on Veyra `v2.2.2` (commit `52481824`). Applied, it gives the source of the installed build described under "What ran", apart from two comment lines. |
| `settings/` | The two small settings files the patched program reads, one set per profile family. |
| `reference/` | The codec of the 40 fps detail picture as a single C++ header, the same file the patch adds to Veyra. |
| `tests/` | Twenty-two test programs and six recorded traces, with one script that builds and runs them. |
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
  per game picture. The 40 fps file also has `uizero=1`, which keeps screen items still (`settings/README.md`).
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
| `[extguide]` | two seconds | The 60 Hz reader's counters, and at 40 fps how many pictures were guided. `static=` counts pictures treated as paused: with no motion at all, or with the depth of the picture before repeated exactly; `samedata=` counts the second kind. `uizero=` counts the pictures in which screen items were kept still. |
| `[extguide40-text]` | second | Screen text (`textmask`): `pictures` looked at, `marked` those with text found, `maxMicros` the longest search (on its own thread), `copyMicros` the longest copy of a picture for it, `late` and `skipped` pictures it was not ready for, `errors`, and `strict=` the marked pixels that keep screen items still (`uizero`). The settings line names `textmask=` and `uizero=`. |
| `[extguide-hb]` | change | The heartbeat: whether the helper answered and whether it reports the data on. |
| `[extguide] data pictures kept off the screen by their header` | two seconds, while it happens | Data pictures that arrived while their data was not in use (`enable=0`, or the moment it is switched on). They are dropped like any other data picture. |

With `dump=N` in `extguide.ini` Veyra writes the next N capture samples, game pictures and data pictures alike, as
raw files into `extguide-dump` next to the program. `tools/capture_trace.cpp` reads such a folder.

## What ran

This source (1.0.2) differs from 1.0.1 in the change listed in [CHANGES.md](../CHANGES.md): screen items anywhere on
the screen stand still. The build made from exactly this source was installed on 3 Dec 2026 at 01:04 UTC, passed its
tests there and was played; the person playing judged it working well. The 1.0.1 build was installed on 2 Dec 2026 at
19:48 UTC; it differs from the 1.0.1 source in two comment lines only (the same program). A build without its last two
changes (camera, thin objects) was installed at 17:20 UTC and played; a build with the first three changes was
installed at 14:59 UTC and played before that. All play so far was on that one PC: Windows 11, an RTX 5090 and an
Elgato 4K X. No other graphics card and no other capture card has been tried.

- **40 fps profile, this build (1.0.2)**, a short first stretch from the PC program's log: 01:08 to 01:11 UTC on
  3 Dec, 176 seconds, about 110 of them play and the rest a paused map screen. More play followed; these are the
  figures read so far. 6,686 game pictures: 3,957 with full data, 2,727 refused as not matching (all on the paused
  map screen), 2 without data in the first seconds after the game started; none late, missing or damaged.
  - Screen items were kept still on 2,570 pictures, every picture with data that was not a paused screen. No error
    in the log.
  - The screen-text search, now on its own thread, had every mask ready in time (none late, no errors). It takes
    7 ms in the middle and at most 18.1 ms per picture for the whole screen on this PC; the capture step now spends
    only 0.2 to 0.4 ms on it.
  - Once, at the first scene cut after the game started, preparing frame generation stalled for 84 ms; frame
    generation then started over, as after any freeze, and went about a second without in-between pictures. In
    90 minutes of play on 1.0.1 there was no such stall, so it is most likely the new step being set up at its first
    use.

Everything below ran on 1.0.1 or earlier builds:

- **40 fps profile, the 1.0.1 build**, 20:05 UTC on 2 Dec until the game was closed at 21:35 UTC, 90 minutes,
  from the PC program's log: 194,607 game pictures, 190,353 (97.8 %) of them with full data. The person playing
  judged it good.
  - 4,158 (2.1 %) were refused as not matching, on the paused 3D map screens; there the paused-depth rule (13,310
    pictures treated as paused) keeps them from changing what is shown.
  - 90 arrived with no data before them: 75 in the three seconds of the game closing, and 15 in play at four
    moments, all while the game ran below 40 pictures a second. None in a second at a full 40.
  - The game ran at a full 40 pictures a second for 1,503 seconds and below 38 for 3,587 (rain and city driving).
  - Frame generation started over 343 times after the game's picture froze and 46 times where the game's data came
    back.
  - The screen-text finder ran on every game picture and found text on 158,421. Its longest call in a second was
    2.0 ms in the middle and at most 4.6 ms; 2 capture samples were lost in play.
  - The camera fit moved all the time (exactly 0.00 only in paused stretches), with a median error of 0.36 pixels;
    once it refused a fit that put the scene behind the camera. Thin objects were on (`thin=20`) throughout.
  - No single change was checked on screen with a recording.
- **40 fps profile, the build without the last two changes**, 17:23 to 18:06 UTC on 2 Dec, 43 minutes, read from the
  PC program's log while the play went on: 96,533 game pictures, 91,949 of them with full detail, none late.
  - 5 arrived with no data before them: 2 in the first second and 3 single ones in seconds at 32 to 36 pictures a
    second; none in the 942 seconds at a full 40.
  - 4,579 were refused as a torn base, nearly all on his map screens. The paused-depth rule treats 15,854 pictures
    as paused (pause menus and maps), so what is shown there no longer depends on the game's data.
  - Frame generation started over 35 times where the game's data came back.
  - The screen-text finder ran on every game picture and found text on 61,986 of them. Its longest call in a second
    was 1.9 ms in the middle and never over 3.5 ms; no capture sample was lost to it.

- **40 fps profile, the build with the first three changes**, 15:32 to 16:01 UTC on 2 Dec, 28 minutes, from the PC
  program's own log: 63,328 game pictures, 98.4 % of them with full detail, none late, no data picture on screen.
  The game ran at 39 pictures a second in the middle (32 to 40 for nine tenths of the time).
  - 42 arrived with no data before them, all within eight seconds at the game's start, around one stall of the game
    and at its end; none in steady play. The 1.0 build had about one every 8 to 17 seconds.
  - 966 (1.5 %) were refused as a torn base, in 26 seconds between 15:46:59 and 15:53:03, nearly all in one minute.
    A capture of that minute shows the paused 3D map. The fourth change, which counts such pictures as paused, was
    not in this build.
  - A capture from the same play holds the case 1.0.1 fixes: a detail picture shown twice, and the game picture
    after it released with its detail.
  - Frame generation started over 6 times where the game's data came back. No play on these builds has been
    recorded, so whether the flashes are gone on screen is not known yet.

Everything below ran on the 1.0 build or before it, with this tree's console builds:

- **40 fps profile, the 1.0 build**, 18:22 to 20:15 UTC on 1 Dec (the session went on after these figures were
  read from the log): capture 1920 x 1080 at 119.88 Hz in P010, HDR, 3X frame generation. 248,969 game pictures in
  112 minutes, 99.3 % of them with full detail, none late. The game ran at 37 pictures a second in the middle (32
  to 40 for nine tenths of the time), and three times as many were shown. No data picture reached the screen. The
  pictures without full detail:
  - 1,407 (0.57 %) were refused as a torn base. They came on seven occasions, in bursts of up to nine seconds in
    which nearly every picture was refused. The PC used its own estimate for those pictures. One burst caught on the
    cable the next day was the paused 3D map (see `docs/known-limits.md`, "Paused world").
  - 323 (0.13 %) arrived with no data before them, one at a time, often eight or seventeen seconds apart. The one
    caught on the cable the next day followed a detail picture the console had shown twice; the spacing of the
    others matches it. 1.0.1 keeps the pair in that case; in the play of its first three changes none arrived in
    steady play (above).
  - Three times the data stopped for a second or two and came back by itself.
- **`1080p60`, the build one commit before 1.0** (it differs from 1.0 in comments only), 17:57 to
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

That build differs from 1.0 in one behaviour (the rest is comment wording). From 1.0 on a picture with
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

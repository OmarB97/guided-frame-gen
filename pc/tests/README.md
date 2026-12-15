<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# PC receiver tests

The standalone detail codec ships in this project. From this directory, `python run_receiver_tests.py --codec-only` builds and runs its round-trip tests with Python 3 and a C++20 compiler. The full suite builds against a Veyra source tree with the patch in [`../veyra-patches`](../veyra-patches) applied ([how to apply it](../README.md#build)). It also checks that the tree's detail codec is the reference copy byte for byte and that the encoder and packet headers shared with the console build carry the same code, allowing for checkout line endings and comment wording.

## Run the receiver regression tests

With Python 3 and a C++20 compiler, run the following from this directory. On Windows, use a Visual Studio developer shell.

```sh
python run_receiver_tests.py <patched-veyra-source>
```

The runner builds twenty programs in a temporary directory (twenty-five with `--p010`). It checks picture timing, header offsets, repeat handling, base and detail matching, camera alignment, the event recorder, freeze detection, and the rules for unreadable or scaled data pictures. Six small traces in `traces/` replay recorded capture sequences through the 40 fps delivery rules. A trace holds one line of numbers per capture sample (what kind of picture it was, its header counter and lead, what the reader made of it, a fingerprint of the base data) and no picture content. `../tools/capture_trace.cpp` writes one from a raw dump.

| Trace | Where it comes from | What it pins down |
| --- | --- | --- |
| `physical-data-first.trace` | 96 samples captured from a PS5 Pro on 1 Dec 2026, order base, detail, game picture | 31 game pictures passed on with no hold, 29 with full detail (two before the level table was built), two repeated pictures dropped |
| `reordered-real-pictures.trace` | captured samples that arrived game picture first, put into the order above offline | the same order with late game frames |
| `stale-base-burst.trace` | 96 captured samples in which base pictures were shown before they were completely written | a base that its detail contradicts is never attached, and its game picture is still released on time |
| `oversize-camera.trace`, `oversize-driving.trace` | captured samples, a camera turn and a drive, in which the sender withheld details that did not fit the picture | the base serves alone when the sender withheld the detail |
| `detail-shown-twice.trace` | 150 samples captured at a steady 40 fps with the in-game phone out, in which the console shows one detail picture for a second refresh | the game picture after the repeated detail still gets its pair (`test_forty_delivery.cpp` has the same case with one and two repeats) |

`traces/physical-data-first.headers` belongs to the first trace: one text line per sample with the first 96 pixels of its top row. A data picture's line is its header as captured; a game picture's line holds only black or white per pixel, as the header reader sees it, and no picture values. `test_hidden_data.cpp` uses it to show that with the data switched off every data picture is still kept off the screen (63 dropped, 33 shown).

The runner also compares three source files with the patched Veyra tree: the reference codec in `../reference` byte for byte, and the two headers the console build shares with it (`console/packer/ExtGuideSecondSlotEncodeCore.h` and `ExtGuideSecondSlotPacketCore.h`) for identical code; only their comments may differ.

For a pixel-level check of the 60 Hz reader, run the following with NumPy installed and about 1 GB of temporary space available.

```sh
python run_receiver_tests.py <patched-veyra-source> --p010
```

This generates P010 frames at both 60 Hz capture sizes, 2560 × 1440 and 1920 × 1080, with the data picture before its game picture, and checks the baseline decoder plus the path from the captured header to picture pairing at each size. It covers 18 picture slots, a lost data sample, counter wrap, repeated input, all four header lead values and all four configured offsets. It also checks that a changed lead bit with an unchanged checksum is rejected.

## Check the 2.1 profiles

Build all four [console profiles](../../console/cheat-file/README.md) first. From this directory on macOS with Clang and Python 3, run the following. The work folder must already exist. Each run keeps its own results.

```sh
python3 run_profiles.py <patched-veyra-source> ../../console <work-folder> --helper <patched-helper>/payload/include
sh kernel_emulator/run_carrier.sh
```

The first command sends the built headers through the PC reader, checks the four settings files, simulates the helper connection, and tests the SDR rules. The optional helper path adds a check of its value handling. The second command checks all four sample positions against the RGB reference on Apple silicon.

For a continuous older recording, build `replay_capture_guard.cpp` like the other reader tests and pass the folder of numbered 1080p P010 files, the first number, the count and the built `console/stub40` directory. It combines recorded picture rows with new sender headers. This tests the decision to pass each picture. Only a live run measures the display.

## 60 Hz decider

`decider_test.cpp` replays lists of captured frames through the data-picture decider and prints, per list, how many
data pictures would have been shown (must be 0), how many game pictures were held back, the longest stretch with
nothing shown, and what the app's leak counter would have logged. With `--drift` it also gives every frame a timestamp
from a clock that runs fast or slow, with jitter.

Build it against a Veyra tree that has the patch applied (MSVC):

```
cl /EHsc /O2 /std:c++20 /I <veyra>\include decider_test.cpp
```

Frames are raw 2560x1440 P010 files as the patched app writes them with `dump=N` in `extguide.ini`. No recorded game
frames are in this repo; record your own, or generate synthetic ones with `synth_static.py` (a static black-and-white
screen, the case that looks most like data without being data).

## Format v2 reader test

`v2_test.cpp` reads test streams through the format v2 reader and compares every decoded sample with the reference.
The streams come from `console/packer/pack2.py`:

```
python3 ../../console/packer/pack2.py mkstream streams/1080-120 1920 1080 PDDD 64 3
cl /EHsc /O2 /std:c++20 /I <veyra>\include v2_test.cpp
v2_test streams/1080-120 1920 1080
```

`PDDD` is the rhythm (picture, then the data picture for three refreshes: 120 Hz at 30 fps); the last number leaves one
data picture out. The streams use a capture path whose levels differ from the measured v1 table, so the test also
proves the level table built from the ramp. Checked at 1080p, 1440p and 4K, at 60 Hz and both 120 Hz rhythms.
It also runs the whole decision chain on each stream, the decider plus the header rule, the way the app does: no
data picture may be shown, and game pictures may be held only while the rhythm is being learned at the start.
The hardest case, a system overlay covering the data pictures at 120 Hz, was tested on real recordings of the PS control
centre over the game, re-timed to 120 Hz (each data picture three times): 330 covered data pictures, none shown; 150
game pictures, none held. Those recordings show the game and are not in this repo; `v2_test` reads such a stream when
you make one (truth lines `H` for a data picture with a header, `C` for a covered one).

`feat_dump.cpp` prints everything the PC side computes from 2560x1440 samples (frame features, thumbnail, decode). Built
against two versions of the header and run on the same recorded frames, it shows that a change left format v1 untouched.

## Size rule test

`sizerule_test.cpp` checks, without recorded frames, the rule for data pictures that the console or the capture card
has scaled (a wrong output resolution): no game picture is held in a colourful game, in a grey game scene, or in a
game that flickers between grey and colour; never two samples in a row; never more than 150 in a run; one million
random samples.

```
cl /EHsc /O2 /std:c++20 /I <veyra>\include sizerule_test.cpp
sizerule_test
```

`v2_test <dir> W H dataon` runs a stream with the rule armed, as when the console's helper reports the data on, and
prints one more line: the data pictures shown without one of the rule's two stated reasons (must be 0), how many the
rule held, and whether the heartbeat would stop. `mkscaled.py` makes the wrong-size streams from a generated 1440p
stream: `native1080` (the stream as a 1080p capture sees it) and `up1440` (the same after a card scales it back to
1440p).

```
python3 mkscaled.py streams/1440-60 streams/wrong-native1080 native1080
python3 mkscaled.py streams/1440-60 streams/wrong-up1440 up1440
v2_test streams/wrong-native1080 1920 1080 dataon
v2_test streams/wrong-up1440 2560 1440 dataon
```

Measured on those two streams (60 scaled data pictures each): 6 and 11 shown with the rule armed, every one of them
either the first data picture or one right after a fully grey game picture (the test scene holds 10 of those on
purpose); 22 and 60 shown without the rule. On 300 real game frames with the data off and the rule armed: nothing
held. The right-size stream with the rule armed: the rule never acts.

## Format v2 rules test

`v2rules_test.cpp` checks three rules on its own, without recorded frames: the header is read on a dimmed picture and
marked as dimmed; the frame-counter tracker tells a repeat, a stale picture, a missing one and a wrap apart and starts
again after two seconds without a header; and at 60 Hz a late game picture is shown at once while a covered data
picture is not, and one repeat does not switch the 120 Hz rules on.

```
cl /EHsc /O2 /std:c++20 /I <veyra>\\include v2rules_test.cpp
v2rules_test
```

## Event recorder test

When the app loses the picture / data rhythm, hits the hold limit or shows a frame that looks like data, it writes what it
saw in the 96 samples before: one line in the log (tag `[extguide-rec]`: per sample the slot, shown or held, the kind, the
decider's state and the three feature numbers) and one small image, `extguide-dump/event-<source frame>.pgm`, with a
40 x 24 thumbnail of each of those samples (12 across, oldest top left; a white line on the left edge marks a held
sample). At most one event every ten seconds; images for the first 40 events of a run. That is enough to tell an overlay
from a torn frame or a fade without recording video.

`rec_test.cpp` fills the recorder with synthetic samples and checks the report and the image:

```
cl /EHsc /O2 /std:c++20 /I <veyra>\include rec_test.cpp
rec_test
```

## Camera fit test

`camera_test.cpp` checks the solver that works the camera's move out of a data picture (`ExtGuideCamera.h`). It makes a
scene (ground, a wall, sky) seen by a camera that turns and shifts, with a field of view the solver is not told, cuts motion
and depth to what the cable carries, and lets one sample in eight move by itself. It passes when the field of view is
found, the fitted camera reproduces the true motion of the standing samples, a still camera gives a valid camera, a
picture of random motion is refused, and a fit that starts from a camera move which puts the scene behind the camera is
refused and the next picture is fitted afresh. It needs no Veyra build, only the header:

```
cl /EHsc /O2 /std:c++20 /I <veyra>\include camera_test.cpp
```

## Still picture test

`test_still_picture.cpp` (with `--p010`) decodes twelve 1920 x 1080 data pictures made with the reference packer: four
of a paused world (no motion at all), four of a live picture at rest (every sample moves by a fraction of a pixel) and
four with half the picture moving 3 pixels. Only the paused pictures may lose the game's data; the other eight keep it,
so a scene at rest does not switch between the game's data and the app's own estimate from one picture to the next.

## Repeated data test

`test_repeated_data.cpp` (with `--p010`) decodes eighteen 1920 x 1080 data pictures made with the reference packer: a
drive, a pause menu that repeats the drive's last data under new frame counters, the paused 3D map (the same depth with
scraps of changing motion), more of the drive, and open sky and open water with the camera turning (one depth
everywhere, or depth by row only). The drive, sky and water keep the game's data; the pause menu and the paused map,
from its second picture on, do not.

## Color form 2 test

`test_color_form2.cpp` (with `--p010`) runs the rule that makes one color per 2x2 block from the color samples of the
two pick pictures (`ExtGuidePiecesColorRule.h`) on ten game frames of 96 x 64 blocks, and compares every block with the
runner's own working of the same rule, without and with the guard (`piecescolorguard`). A block the game frame carries
is shown as sent. A standing picture is exact from the third game frame; with the guard that goes for every block whose
color lies within the colors of its four neighbors. A color that comes back every second game frame is one frame late
without the guard and on time with it. A single block that stands out from all four neighbors and matches its diagonal
neighbors gives the same samples as a flat area that changes color with every game frame, and the guard takes it for
the second.

## Screen text test

`test_ui_mask.cpp` runs the screen-text finder (`ExtGuideUiMask.h`) on made pictures, with no files: text over a moving
road is marked from the second picture, road away from the text is not, marks stay while the game sends no data and go
with the text, nothing is marked at rest, and on a road with no texture it measures the one known side effect (a copy
one motion step away).

## Screen text worker test

`test_ui_mask_worker.cpp` runs the screen-text search on its own thread (`ExtGuideUiMaskWorker.h`), as the app does,
with made pictures: each picture gets exactly the mask the plain search makes of the picture before it, or none when
that one is not finished; never an older mask, never one from before a reset; and a search that falls behind skips a
picture instead of making the capture wait.

## Screen items test

`test_ui_zero.cpp` runs the rule that keeps screen items still (`ExtGuideUiZero.h`, the CPU copy of the shader
`ExtGuideUiZero.hlsl`): samples within 2 pixels of a marked pixel get motion 0 and, with the depth bit, the nearest
depth; all others keep theirs; nothing changes without a mask.

## Thin objects test

`test_thin_objects.cpp` runs the thin-object rule (`ExtGuideThin.h`, the CPU copy of the rule in the shader that writes
the motion and depth for frame generation) on made pictures, with no files: a bar one sample wide on the sky or on a
far wall, solid blocks and slits. With the rule off nothing changes; a sky sample beside a moving bar takes its motion
within the reach and not beyond; a far wall beside a bar is never touched; and the measuring-only modes do what their
numbers say.

## Freeze timer test

`freeze_test.cpp` checks the freeze timer (`ExtGuideFreeze.h`), which measures how long the screen goes without a new game
picture while the picture is moving. It sends the same made pictures the way the capture sees them with the data on (a
game picture every second refresh) and with it off (every game picture twice, the repeat with cable dither), with the
same holds in both: one picture a single refresh late, holds of 9 and 20 refreshes, a still stretch and a pause. Both
streams must give the same counts. With a file of real thumbnails as its argument it prints the holds found in a recording.

```
cl /EHsc /O2 /std:c++20 /I <veyra>\include freeze_test.cpp
```

## Console kernels against the reference codec

From the repository root, run:

```sh
python3 pc/tests/kernel_emulator/run_kernel_emulator.py
```

Requires Python 3 and Clang with C++20 support on arm64 macOS. Other platforms
print an arm64-only skip message. Builds and generated files stay in a temporary
directory, which is removed after the run.

The test converts the current gather, encode, packet and wire kernels to C++ and
runs their threads cooperatively, including cross-thread exchanges and barriers.
It compares gathered values with an independent C++ gather, then compares tile
records and the complete packet byte for byte with the reference codec. It also
checks packet padding, the output image's header and calibration ramp, and decoded
detail. Synthetic input covers a smooth camera pan with a nearer crossing object
and still tiles, a still plane with no detail tiles, and noise that overflows the
packet budget and forces tile omission. Each case prints one result; any mismatch
makes the command fail. No recorded frames are read or generated.

This checks the kernels' calculations, not real console timing, GPU scheduling or
the capture path. Texture reads and image writes use host arrays; the emulator
does not model the console's memory system.

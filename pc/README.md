<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# PC side: Veyra with the game's motion data

[Veyra](https://github.com/Likely7/Veyra-NRVideo) shows the console's image on the PC and makes the frames in between with NVIDIA frame generation. Stock Veyra has to guess how things move. With the patch in this folder it reads the game's own motion and depth from the data frames the console sends, builds the 4K frame, and draws the HUD on top at the end.

If you just want to play, you don't need anything in this folder. [docs/setup.md](../docs/setup.md) has the ready-built add-on. This page is for building it yourself.

| Folder | What's in it |
| --- | --- |
| `veyra-patches/` | One patch against Veyra `v2.2.5` (commit `4be50a12a51dbb874a9f973ce7451ea610d8d710`). |
| `settings/` | The two settings files the patched program reads, and a page that says what every key does. |
| `reference/` | The codec for the motion detail as a single C++ header. It's the same file the patch adds to Veyra. |
| `tests/` | Test programs and recorded traces, with one script that builds and runs them. No capture card needed. |
| `tools/` | A program from v1.0.2 that replays a raw capture through the reader. I haven't run it against v2.0. |

## What the patch changes

The [2.1 profiles](../docs/setup-2.1.md) add capture selection for the original PS5 and PS5 Pro, 30 fps delivery to 60 or 120 Hz screens and SDR output. Keep the profiles and the app from the same build.

- Readers for the data frames, both the v2.0 layout and the older ones from v1.0.2.
- The step that builds the 4K frame from the two frames the console sends per game frame.
- 4K color (`piecesform=2`): one color for every 2x2 block of the 4K frame, built from the two frames of a game frame and the frame before.
- The frame in play put together without the upscaler (`piecesplain=1`). The pause menu, the map and cuts still go through it.
- The HUD as its own layer, drawn last on every output frame, with a blend for the generated frames.
- The game's camera, read from the last 4,096 bytes of the data picture when the console sends it, and with `hudmarkers=1` a correction of where isolated HUD icons (world markers) sit on generated frames. An icon the camera can't place is moved in a straight line between the two game frames it was seen in. It's on in the `120hz` profile (`hudmarkers=1`) and off in the others.
- A setting for the anti-flicker step so fast camera pans don't get brighter (`flickerreach`).
- The heartbeat that tells the console a PC is listening.
- A recorder for hunting glitches. It's off unless you set `catch` in `extguide.ini`.
- Full screen comes back after a display change (`qml/Veyra/Main.qml`).
- In full screen the window keeps itself above a Windows taskbar that stays over it, and gives way to any other window you open on that display. A file `taskbar-front-off.txt` next to the program switches that off.
- A sound output that comes back under a new id is found again by its name.
- With HDR and frame generation on, a finished frame is put together in a buffer of the program's own and copied to the screen's buffer in one step, and there are four screen buffers instead of three (`presentsafe`).

## Build

You need what Veyra v2.2.5 itself needs on Windows: Visual Studio 2022 build tools, CMake, Ninja, Qt and an NVIDIA RTX card. Follow Veyra's own build instructions, with the patch applied first.

```sh
git clone https://github.com/Likely7/Veyra-NRVideo veyra
cd veyra
git checkout v2.2.5
git apply --index <this repository>/pc/veyra-patches/0001-game-motion-data-for-frame-generation.patch
```

Build the target `veyra_qml_ui` in a Release configuration. For the 4K upscaler (RTX Video Super Resolution), give CMake the folder with the CUDA driver headers as `-DVEYRA_CUDA_DRIVER_INCLUDE_DIR=<folder with cuda.h>`. v2.0 needs that upscaler switched on, because the 4K frame is only built when it is. That holds with `piecesplain=1` too: the pause menu, the map and cuts still use it.

The build makes about 40 more compiled shaders than stock Veyra. They have to end up in the program's `shaders` folder, and the changed `qml/Veyra/Main.qml` has to be the one next to the program.

## Tests

They need Python 3 and a C++20 compiler.

```sh
python pc/tests/run_receiver_tests.py <patched veyra folder>
```

That builds and runs 20 programs and 6 traces, or 25 programs with `--p010` if your Python has NumPy. More in [tests/README.md](tests/README.md).

The patched Veyra folder has its own tests for the v2.0 and later parts in `tools/extguide/mac/`: `run_egs5.sh`, `run_hud.sh`, `run_hud_settings.sh`, `run_hud_stage.sh`, `run_color.sh`, `run_write_hold.sh`, `run_present_gap.sh`, `run_world_markers.sh` and `run_catch.sh`. They need a POSIX shell and clang++ or g++.

## Settings

Copy two files next to `veyra_qml_ui.exe`.

- `settings/120hz/extguide.ini`. Veyra reads it again about once a second. The lines that matter most are `refreshes=3`, `pieces=4` for the 4K frame and `hud=2` for the separate HUD.
- `settings/extguide-heartbeat.cfg`. Put your console's address in the `host=` line. While Veyra is capturing it tells the helper on the console once a second that it's there. Without this file, or when Veyra closes, the console stops sending data within three seconds.

[settings/README.md](settings/README.md) lists every key.

In Veyra itself:

| Option | Value |
| --- | --- |
| Capture size and rate | 1920 x 1080 at 119.88 Hz |
| Pixel format | P010 |
| Input color | HDR · PQ, set by hand |
| Frame generation | on, DLSS Frame Generation at 3X |
| Frame Generation Anti-Flicker | on (`flickerreach` does nothing without it) |
| AI Super Resolution | on, Target size 4K (3840 x 2160) |

## Reading the log

All of this is in Veyra's log file.

| Line | What it says |
| --- | --- |
| `[extguide]` | Every two seconds while data flows: how many data frames arrived and how many game frames used them. |
| `[extguide-hb]` | The heartbeat: whether the helper answered and whether it reports the data on. |
| `[capture-timing]` | `callbackToPresentReturnP95Ms` is how long a captured frame takes from arriving on the PC until its last output frame has been handed to the display. |
| `[display-latency]` | `presentToScanoutP50Ms` is the time from there until the screen refresh that shows it. |

The delay figure on the front page is those last two added together. The capture card's own delay isn't in it.

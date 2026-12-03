<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Settings files

Copy the two files of your profile family next to `veyra_qml_ui.exe` (see [the PC readme](../README.md)).

- `40fps/extguide.ini`: the 40 fps profile (console output 1080p at 120 Hz).
- `60hz/extguide.ini`: every 60 Hz profile.
- `extguide-heartbeat.cfg`: the same for both. Replace `CONSOLE-ADDRESS` with your console's address on your
  network. The port and path are those of the patched PS5Upload helper.

Keys of `extguide.ini` (one `key=value` per line; a missing key keeps its default):

| Key | Default | Meaning |
| --- | --- | --- |
| `enable` | 1 | 1: use the game's data. 0: do not use it. Data pictures are hidden either way. |
| `refreshes` | 0 | Capture refreshes per game picture. 3 selects the 40 fps reader (two data pictures per game picture). 2 is the 60 Hz rhythm; 0 lets the reader learn it. |
| `lag` | auto | 40 fps only. Which data a game picture uses: `auto` = the checked data that fits the picture, or a fixed 0, 1 or 2 pictures earlier. |
| `offset` | 2 | 60 Hz, and only for data whose header has a `lead` other than 1 or that has no header (no profile in this release sends either): the data after game picture j belongs to picture j + offset. Ignored for `lead` 1. |
| `camfit` | 1 | 1: work the camera's move out of each data picture and give it to frame generation. |
| `fzskip` | 1 | 1: after the game skipped a beat, do not generate pictures across the jump. |
| `uizero` | 0 | With `textmask` on, 1: screen items stand still. The finder looks at the whole picture, and wherever it has confirmed a standing screen item (a panel, a prompt, the minimap), the game's motion there becomes 0 and its depth the nearest, so frame generation does not drag the item along with the scene. The 40 fps settings file sets 1. 0: only the subtitle band is protected. Needs the shader `ExtGuideUiZero` that the build makes; without it the app says so once in its log and runs without this. |
| `thin` | 20 | Thin objects (wires, poles, fences) against the sky keep their motion: a sky sample within 2 pixels of an object takes that object's motion and depth. 0: off. Other values are for measuring only. |
| `textmask` | -1 | Screen text found with the game's motion, kept out of the in-between pictures (subtitle band at the bottom centre). -1: on in the 40 fps mode (`refreshes=3`), off otherwise. 1: on. 0: off. Needs `enable=1`. While it is on, the app's own "Game subtitle ghosting protection" works for this source with that mask; your saved setting is not changed. Not tried with the 60 Hz profiles. |
| `selfcheck` | 1 | 60 Hz: log which offset fits the pictures. |
| `flowfix` | 1 | 1: when a picture has no game data, give frame generation Veyra's own motion at the corrected scale on every such picture; 0: only while the game's data is static. |
| `zero` | 0 | 1: feed zero motion (a test that the data is really used). |
| `dump` | 0 | Set to N to write the next N capture samples as raw files into `extguide-dump`. |

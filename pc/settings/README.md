<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# Settings files

For the [2.1 modes](../../docs/setup-2.1.md), copy the folders `1080p60-30`, `1440p60-30`, `1080p120-30` and `120hz` into `profiles` beside the app. The capture dialog copies one profile to `extguide.ini`. Keep `extguide-heartbeat.cfg` beside the app too.

The files read next to `veyra_qml_ui.exe` are as follows.

- `120hz/extguide.ini`: the 120 Hz setup of v2.0 (console output 1080p at 120 Hz, game at 40 fps, one data picture
  and two pick pictures per game frame, the HUD as its own layer, and from v2.0.3 on 4K color and the picture in play
  put together without the upscaler).
- `extguide-heartbeat.cfg`: replace `CONSOLE-ADDRESS` with your console's address on your network. The port and
  path are those of the patched PS5Upload helper.

Veyra reads `extguide.ini` again about once a second. `hud` and `flickerreach` are read when Veyra sets up its
picture processing: set them before you start it. `presentsafe` and `extguide-heartbeat.cfg` are read at start.

`flickerreach` acts only while Veyra's own frame generation anti-flicker option is switched on.

Keys of `extguide.ini` (one `key=value` per line; a missing key keeps its default; a key the program does not know
is skipped):

| Key | Default | 120 Hz file | Meaning |
| --- | --- | --- | --- |
| `enable` | 1 | 1 | 1: use the game's data. 0: do not use it. Data pictures are hidden either way. |
| `capturegroup` | absent | 1 | Fixed when capture opens. 1 selects 1080p120 at 40 fps on Pro. For 30 fps use 2 for 1080p120, 3 for 1080p60 or 4 for 1440p60. Each requires the matching console file. Stop capture before switching. |
| `refreshes` | 0 | 3 | Capture refreshes per game picture. 3 selects the 40 fps reader. 2 is the 60 Hz rhythm; 0 lets the reader learn it. |
| `lag` | auto | auto | 40 fps only. Which data a game picture uses: `auto` = the checked data that fits the picture, or a fixed 0, 1 or 2 pictures earlier. |
| `camfit` | 1 | 1 | 1: work the camera's move out of each data picture and give it to frame generation. |
| `fzskip` | 1 | 1 | 1: after the game skipped a beat, do not generate pictures across the jump. |
| `dump` | 0 | 0 | Set to N to write the next N capture samples as raw files into `extguide-dump`. |
| `pieces` | picks | 4 | What the PC asks the console for while its stage for pick pictures is up. `4` requests the packed format. A 60 Hz profile carries one picture per game frame, with extra samples in the 1440p margins. A 120 Hz profile carries two. `picks` (or 2): one pick picture. `soft` (or 3): the soft form. 0: none, the console shows the game's own picture. |
| `piecesform` | 0 | 2 | The color form asked of the console. 2: 4K color. Every pick picture carries the color of one 2x2 block per group, and Veyra builds one color per block from two game frames. Needs a cheat file from v2.0.3 on. With an older one Veyra goes back to 1 by itself. 1: the color of the plain 2x2 mean with the mix's brightness. 0: the color of the mix. |
| `piecesplain` | 0 | 1 | `piecesform=2`. 1: a game frame in play is put together from the rebuilt brightness and the block colors without the upscaler, and the upscaler doesn't run for it. The pause menu, the map, a cut and any picture without block colors still go through the upscaler. 0: the upscaler for every picture. |
| `piecescolorguard` | 1 | (default) | `piecesform=2`. 1: three of the four blocks around a block must have changed before it gives up its color from the frame before, and a block whose old color doesn't fit between the colors around it is checked twice more. Less color trailing in fast motion. 0: the largest change next to it decides alone. |
| `piecescolorlow` | 4 | (default) | `piecesform=2`. A block that didn't come this game frame keeps its color from the frame before in full while the colors around it changed by this many 10-bit steps or fewer. |
| `piecescolorhigh` | 12 | (default) | `piecesform=2`. From this many steps on, the block takes the mean of the colors around it. In between it's a mix of the two. |
| `piecestopleft` | 0 | (default) | Pick pictures only. 1: when the capture card doesn't say where its color samples sit, take them as sitting on the top-left pixel of each 2x2 group, not halfway down its left side. |
| `piecesgrain` | 0 | 1 | 1: on the pause menu, whose background carries a moving grain, text and logo stand still. 0: off. 2: measure only. |
| `piecesrim` | 0 | 1 | 1: a smaller contrast allowance across the border between parts that move differently. |
| `piecesfill` | 1 | (default) | Two picks: moving parts the history cannot follow show the checkerboard itself (1) or the upscaler's picture of the mean of the two picks (0). |
| `piecesscroll` | 0 | 1 | 1: text that scrolls by itself while the game reports no motion there (the chat on the in-game phone) is shown from the current picture alone. Off while the camera moves fast. |
| `hud` | 0 | 2 | The HUD as its own layer. Needs `pieces=4` and a console build that sends HUD records. 0: off. 1: the layer is kept, the pictures still come with the HUD in (nothing on screen changes). 2: the console sends pick pictures without the HUD and the layer is laid over every output frame, last. |
| `hudchecklimit` | 6000 | 6000 | The console checks its own pictures without the HUD. A game frame with more pixels off than this limit sends the PC back to pictures with the HUD in. 0 to 8294400. |
| `hudcheckhold` | 240 | 80 | How many checked frames in a row must be at or under the limit before the PC returns to pictures without the HUD (240 = six seconds at 40 fps or eight at 30 fps; 80 = two seconds at 40 fps). 1 to 4000. The three 30 fps profiles keep 240. |
| `hudinterfacefg` | 1 | 1 | 1: pictures the console marks "all interface" (the map, the pause menu) go into frame generation like any picture with the HUD in. 0: they are shown as they are on every output frame. |
| `hudblend` | 1 | 1 | 1: a generated frame gets a blend of the HUD layer of the game picture before and of this one, so a turning mini-map moves as often as the scene. 0: every frame of a game picture gets that picture's layer. |
| `hudmarkers` | 0 | 1 | 1: isolated HUD icons are checked against the game's own camera when the console sends it, and a generated frame gets the icon where that camera says it is. Needs `hud=2`. 0: off. |
| `hudworld` | 1 | (default) | With `hudmarkers=1`: 1: a marker's place comes from the game's own camera when the console sends it. 0: never from the camera; only a sighting checked against the picture before moves an icon. |
| `hudmarkerwatch` | 0 | (default) | With `hudmarkers=1`: 1: measure and count only, move nothing. The log line `extguide-markers` shows the counts. |
| `flickerreach` | 0 | 6 | The fast-pan rule of Veyra's frame generation anti-flicker. 0: Veyra's own rule. 1 to 8: a generated tile is not lifted above the darkest real tile within that many 16-pixel tiles each way. |
| `presentsafe` | 3 | 11 | How a finished frame is handed to the screen with HDR10 output and frame generation on an NVIDIA card; a sum. 1: the frame is put together in a buffer of the program's own and copied to the screen's buffer once at the end (Veyra's own HDR frame generation compatibility option, switched on from here). 2: four screen buffers instead of three. 4: every new frame replaces one still waiting, as Veyra 2.2.4 did. 8: no frame is sent to the GPU for a screen buffer that is still on screen or waiting for its refresh; the write waits a bounded time (a file `present-hold-off.txt` next to the program switches this part off while it runs). 0: Veyra 2.2.5 as it is. |
| `presentgap` | 0 | (default) | 0: off. 1000 to 3000: the program never presents sooner than this many thousandths of one display refresh after its present before (1030 is 3 % more than one refresh). |
| `thin` | 20 | (default) | Thin objects (wires, poles, fences) against the sky keep their motion: a sky sample within 2 pixels of an object takes that object's motion and depth. 0: off. Other values are for measuring only. |
| `flowfix` | 1 | (default) | 1: when a picture has no game data, give frame generation Veyra's own motion at the corrected scale on every such picture. 0: only while the game's data is static. |
| `zero` | 0 | (default) | 1: feed zero motion (a test that the data is really used). |
| `offset` | 2 | (default) | 60 Hz only, and only for data whose header has a `lead` other than 1 or that has no header. |
| `selfcheck` | 1 | (default) | 60 Hz: log which offset fits the pictures. |

The older rules, made for a HUD that is inside the game picture. With `hud=2` the map, the pause menu and the
seconds after the console's check sent the PC back still come with the HUD in. The screen-text mask is not used on a
picture that gets the HUD layer laid over:

| Key | Default | 120 Hz file | Meaning |
| --- | --- | --- | --- |
| `textmask` | -1 | (default) | Screen text found with the game's motion, kept out of the in-between pictures. -1: on in the 40 fps mode (`refreshes=3`), off otherwise. 1: on. 0: off. Needs `enable=1`. |
| `uizero` | 0 | 1 | With `textmask` on, 1: confirmed standing screen items get motion 0 and the nearest depth. 0: only the subtitle band is protected. 2: as 1 without the body of a nearly solid panel. |
| `piecesfinder` | 1 | (default) | 1: the screen-text finder reads its own picture made from the raw pick pictures. 0: it reads the rebuilt picture. |
| `piecestext` | 0 | 1 | 1: pixels that stand still over a moving scene (screen text, the HUD) keep their own last pick. |
| `piecesfast` | 1 | (default) | Needs `piecestext=1`. 1: a new still line (a subtitle) goes crisp after one repeat of its pixels, about 0.16 s. 0: after two, about 0.26 s. |
| `piecesminimap` | 0 | 1 | 1: single stray bright points inside a confirmed mini-map outline are limited. Acts on pictures with one pick per game frame only. |
| `piecespauseedge` | 0 | 1 | 1: a display correction at the upper edge of a selected Map row. Acts on pictures with one pick per game frame only. |

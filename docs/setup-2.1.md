<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# Guided Frame Gen 2.1: the new modes

The modes on this page are new in v2.1. They are built and pass their tests on a Mac, and they have not run on a console or a real screen yet. The one setup that has run is the Pro at 40 fps into a 4K 120 Hz HDR screen, and [setup.md](setup.md) covers it. The v2.0 downloads can't read the new modes.

**Keep the console connected only to the capture card.** The data signal can flash rapidly and may trigger seizures. Connect the TV to the PC. Leave the capture card’s pass-through disconnected.

## Start with the original PS5

Use 1080p, 120 Hz Output Off and HDR On. Leave the game at 30 fps. A 60 Hz screen needs DLSS Frame Generation at 2X. No unlocker is needed for this setup. Check the console’s game version and video buffers before the first test. If the checks disagree, leave motion data off.

| Console and game | Capture | Console file ending | PC profile | Screen |
| --- | --- | --- | --- | --- |
| PS5 or Pro at 30 fps | 1080p 60 Hz | `1080p60hz-30fps` | `1080p60-30` | 60 Hz at 2X or 120 Hz at 4X |
| PS5 or Pro at 30 fps | 1440p 60 Hz | `1440p60hz-30fps` | `1440p60-30` | 60 Hz at 2X or 120 Hz at 4X |
| PS5 or Pro at 30 fps, if 120 Hz is available | 1080p 120 Hz | `1080p120hz-30fps` | `1080p120-30` | 60 Hz at 2X or 120 Hz at 4X |
| Pro at 40 fps | 1080p 120 Hz | `1080p120-40fps-pieces2-scene-value` | `120hz` | 120 Hz at 3X |

Use HDR PQ and 10-bit P010 from the console to the PC, even for an SDR screen. For SDR, turn Windows HDR off on that screen or select SDR preview. The PC converts the rebuilt picture and draws the HUD on every output frame. Eight-bit capture and SDR input are unsupported.

## Prepare the pair

1. Download Veyra 2.2.5 and copy the v2.1 add-on over it. The add-on has the four profile folders in `profiles` beside `veyra_qml_ui.exe`. Fill in the console address in `extguide-heartbeat.cfg`. To build the program yourself, see the [patched PC build](../pc/README.md#build) and copy the four folders from [settings](../pc/settings/) into `profiles`.
2. Choose the card, then **Guided Frame Gen** in the capture dialog. Select PS5 or PS5 Pro. Choose the capture size above or leave it on Automatic. Apply with capture stopped. The app backs up `extguide.ini` first. Check the selected P010 mode, limited range, 4K AI Super Resolution and DLSS multiplier. Use a fixed 60 or 120 Hz display mode. If 4X is unavailable, select 60 Hz and 2X for 30 fps.
3. Match the PS5 resolution to the capture size. For 120 Hz capture only, set 120 Hz Output to Automatic and use the unlocker at the listed game rate with its own frame generation and LFC off.
4. With the game closed, use the [ten-patch helper](../helper-patches/) based on PS5Upload v12.6.46. Keep only one motion file, named `PPSA38500_<version>_motiondata_<ending>.json`. The label must match 01.002.001 or 01.002.002 exactly. Keep a backup of the previous file and saved choices. Never substitute a stock helper.
5. Check the console file and settings before granting **Motion data for Veyra** permission. Leave the other entries alone. Start capture before the game. Confirm that the log reports data on and that the count of guided pictures increases during movement.

## If the picture stops

The app holds the last safe frame while it asks the helper to stop. An unanswered request can leave it there indefinitely. Check the helper. If it stays offline, **close GTA VI first**, then choose **Restore picture** and confirm that the game is closed. The app waits half a second before showing the console again. A local recovery record stays pending until the helper confirms a stop. Reconnect capture after correcting the settings.

## Going back to v2.0.3

Keep the v2.0.3 files, or download them again from the v2.0.3 release page.

1. Stop the capture. Check that the motion data is off, and close GTA VI.
2. Console: copy the v2.0.3 cheat file over the v2.1 one, and load the v2.0.3 `ps5upload.elf` in place of the v2.1 helper. Keep exactly one motion file on the console.
3. PC: copy the v2.0.3 add-on over the Veyra folder, `extguide.ini` included. The `profiles` folder can stay; v2.0.3 doesn't read it. If the capture dialog made a backup of `extguide.ini`, it is beside the program.
4. Put all three back together. A v2.1 cheat file with the v2.0.3 program, or the other way round, has not been run.

To switch off only the world-marker fix, set `hudmarkers=0` in `extguide.ini`. Nothing has to be copied for that.

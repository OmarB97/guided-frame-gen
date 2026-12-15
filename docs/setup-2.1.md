<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# Guided Frame Gen 2.1 setup for testing

This is a source preview. The new modes still need checks on the original PS5, PS5 Pro and a real display. The 2.0 download does not have the new reader.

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

1. Use the [patched PC build](../pc/README.md#build). Copy the four profile folders from [settings](../pc/settings/) into a folder named `profiles` beside `veyra_qml_ui.exe`. Put a copy of `extguide-heartbeat.cfg` beside the app and fill in the console address locally.
2. Choose the card, then **Guided Frame Gen** in the capture dialog. Select PS5 or PS5 Pro. Choose the capture size above or leave it on Automatic. Apply with capture stopped. The app backs up `extguide.ini` first. Check the selected P010 mode, limited range, 4K AI Super Resolution and DLSS multiplier. Use a fixed 60 or 120 Hz display mode. If 4X is unavailable, select 60 Hz and 2X for 30 fps.
3. Match the PS5 resolution to the capture size. For 120 Hz capture only, set 120 Hz Output to Automatic and use the unlocker at the listed game rate with its own frame generation and LFC off.
4. With the game closed, use the [ten-patch helper](../helper-patches/) based on PS5Upload v12.6.46. Keep only one motion file, named `PPSA38500_<version>_motiondata_<ending>.json`. The label must match 01.002.001 or 01.002.002 exactly. Keep a backup of the previous file and saved choices. Never substitute a stock helper.
5. Check the console file and settings before granting **Motion data for Veyra** permission. Leave the other entries alone. Start capture before the game. Confirm that the log reports data on and that the count of guided pictures increases during movement.

## If the picture stops

The app holds the last safe frame while it asks the helper to stop. An unanswered request can leave it there indefinitely. Check the helper. If it stays offline, **close GTA VI first**, then choose **Restore picture** and confirm that the game is closed. The app waits half a second before showing the console again. A local recovery record stays pending until the helper confirms a stop. Reconnect capture after correcting the settings.

To return to the previous setup, stop capture, confirm motion data is off and close the game. Restore the prior console file and PC settings together. Keep the previous app with its matching files.

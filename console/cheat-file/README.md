<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# Console files for testing

Build in a fresh copy with the [sender toolchain](../stub40/README.md). Run the following from this directory.

```sh
python3 ../stub40/build.py --group=3
python3 ../stub40/build.py --group=4
python3 ../stub40/build.py --group=2
python3 ../stub40/build.py --group=1
python3 build_cheat_file.py build
for file in out/*.json
do
    python3 build_cheat_file.py verify "$file" || exit 1
done
```

The [setup table](../../docs/setup-2.1.md) pairs the four builds with the PC profiles. Each has files for 01.002.001 and 01.002.002. Use just one matching file with the ten-patch helper. A stock helper ignores the safety keys.

All four keep twelve entries. The permission **Motion data for Veyra** stays at position 8, counting from zero. Saved switches can override the initial off setting. Check the permission before every change.

The 30 fps files combine the video and buffer checks at position 9. The picture request comes first at 10 because the helper reports the first value in its reply. Position 11 selects the capture format. Without the matching request, the sender stays off. The 40 fps file retains its original checks and picture request.

Only the 60 Hz files for 01.002.001 include the existing [close-game fix](../../CREDITS.md). Those modes run without the unlocker. The fix has no verified location for the other label. The game version, available memory and picture layout need separate checks on the original PS5.

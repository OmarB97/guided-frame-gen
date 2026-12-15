<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# Profiles

For the [2.1 modes](../../docs/setup-2.1.md), the original PS5 and Pro at 30 fps use one build per capture format. All three use the same 1920 × 1080 data window and a 960 × 540 motion grid. The 1440p format carries additional picture samples in the margins. The Pro at 40 fps keeps its existing file.

## Earlier profiles

A profile is the set of numbers that depend on the console's output: picture size, rhythm, data layout and level
form. `profile_data.py` writes them as a 176-byte block with a CRC-32; the build puts the block into the stub's
starting state, and the stub checks it before it sets anything up. One program and one code build serve every 60 Hz
profile; only the numbers differ. The 40 fps profile has its own code build (`../stub40`).

`profile_data.py` holds the numbers of every profile and the checks a profile block must pass.

Also defined in `profile_data.py` but not built in this release: `standard` (format v1, replaced by `standard-v2` on
28 Nov 2026), and `1080p120-stage1`, `1080p120-stage2-once` and
`1080p120-stage2-twobank` (30 fps at 120 Hz output).

Every profile reads the game's motion and depth buffers at 2560x1440, the size the game renders them on a PS5 Pro.
The game runs at 30 fps in all of them except `1080p120-40fps`.

The ids without a size (`standard...`) are 1440p. A cheat file's title names its output size, rate and colour.

## 1080p120-40fps

The game at 40 fps on a 120 Hz output, with the public fps unlocker giving it both
([setup](../../docs/setup.md)). The PC generates two frames per game frame: 120 pictures a second.

The build of release v1.0.2, which sent two data pictures per game frame, ran in play on a PS5 Pro on 1 Dec 2026 for
more than four hours, with the public fps unlocker v1.21:
full detail on every picture in play, no error status (`docs/known-limits.md`). The build before it, which sends in
the same order (base, detail, then the game picture), had the data on its own game picture in 13 of 13 moving pairs
checked.

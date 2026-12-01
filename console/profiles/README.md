<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Profiles

A profile is the set of numbers that depend on the console's output: picture size, rhythm, data layout and level
form. `profile_data.py` writes them as a 176-byte block with a CRC-32; the build puts the block into the stub's
starting state, and the stub checks it before it sets anything up. One program and one code build serve every 60 Hz
profile; only the numbers differ. The 40 fps profile has its own code build (`../stub40`).

The table of all profiles, with what each needs from the capture card and what has run on a console, is
[`docs/profiles.md`](../../docs/profiles.md). It is written by `tools/make_profiles.py` from two files here:

| File | What it is |
|---|---|
| `profile_data.py` | The numbers of every profile, and the checks a profile block must pass. |
| `profile_status.json` | What has run on a console, per profile. Written by hand; change it when a console run changes the facts. |

Also defined in `profile_data.py` but not built in this release: `standard` (format v1, replaced by `standard-v2` on
28 Nov 2026; kept as the reference for the first packer program), and `1080p120-stage1`, `1080p120-stage2-once` and
`1080p120-stage2-twobank` (30 fps at 120 Hz output).

Every profile reads the game's motion and depth buffers at 2560x1440, the size the game renders them on a PS5 Pro.
The game runs at 30 fps in all of them except `1080p120-40fps`.

The ids without a size (`standard...`) are 1440p. A cheat file's title names its output size, rate and colour; what
has run on a console is in `docs/profiles.md`.

## 1080p120-40fps

The game at 40 fps on a 120 Hz output, with the public fps unlocker giving it both
([setup](../../docs/setup.md#40-fps-at-120-hz)). The PC generates two frames per game frame: 120 pictures a second.

The console build in this tree ran in play on a PS5 Pro on 1 Dec 2026 for more than four hours, with the public fps
unlocker v1.21:
full detail on every picture in play, no error status (`docs/known-limits.md`). The build before it, which sends in
the same order (base, detail, then the game picture), had the data on its own game picture in 13 of 13 moving pairs
checked.

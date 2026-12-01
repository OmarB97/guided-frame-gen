<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Not done yet

Console runs still owed for what is in this tree:

- The 1440p and SDR files of the 60 Hz build (`console/stub`). Its code ran on 1 Dec 2026 with the `1080p60` file
  only; an earlier build of `standard-v2` has been in use since 28 Nov 2026.
- A file labelled 01.002.002. Every address is for game version 01.002.001.

Not built yet:

- One switch between the 40 fps profile and a 60 Hz profile. Today it is four changes by hand
  (`docs/known-limits.md`).
- A profile picker page. The tables in `README.md` and `docs/profiles.md` do that job for now; a page can be
  generated from the same data (`docs/profiles.json`).
- Built cheat files as downloads. They will be offered only for builds that have run on a console.

Not measured or not known yet:

- Frame rate with the data on against the data off in the same scene (40 fps profile).
- The cause of the bursts in which the PC refuses base pictures as torn (40 fps profile; `docs/known-limits.md`).

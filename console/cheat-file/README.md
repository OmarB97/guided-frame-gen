<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Cheat files

`build_cheat_file.py` builds one PS5Upload cheat file per profile from the built code, and checks a file against it.
Use ONE file: they all write to the same places in the game. Which profile to use: `../profiles/README.md`.

```
python3 ../stub/build.py          # the 60 Hz profiles
python3 ../stub40/build.py        # the 40 fps profile
python3 build_cheat_file.py build                       # writes out/PPSA38500_<version>_motiondata_<profile>.json
python3 build_cheat_file.py verify <one of the files>
```

With the published compiler the files come out byte for byte as published; the hashes of the standard-v2 file and of
the 40 fps file are in `../stub/README.md` and `../stub40/README.md`. The built files are not kept in this repo.

Each profile is written twice: for game version 01.002.001, and labelled 01.002.002. The two files differ in one
character, the version the helper's lock compares with the installed game; code, state and addresses are the same,
and every address is for game version 01.002.001. Files labelled 01.002.002 have not run on a console.

**Only for a helper with the patches from `../../helper-patches`.** A stock helper ignores the safety keys and would
switch the data on at every game start.

**The files ship with the data switched off.** The cheat "Motion data for Veyra" is the permission: while it is off,
nothing is set up in the game at all. Switch it on in PS5Upload when your PC side is ready.

Every file holds the same twelve entries in the same order, whatever the profile. The helper remembers on and off
per game by entry number, and what it remembers wins over the file, so a switch you set stays on the right entry
when you change to another profile's file. Counted from 0: our code in three parts (0 to 2), our starting state with
the numbers of one profile in three parts (3 to 5), the hook (6), setup (7), "Motion data for Veyra" (8), and three read-only
checks (motion buffer, depth buffer, video setup). The parts marked "leave on" stay as the file sets them.

What a file carries: our code and state bytes, addresses in the game, the one hook byte and its original value, and
the values the checks expect, which are values the game itself keeps in memory (buffer sizes, screen count, HDR
format, frame time, flip interval). Bytes of the game's program in a file: the original value of the one hook byte,
and in three 60 Hz files (`standard-v2`, `1080p60`, `1080p60-sdr`, game version 01.002.001) the seven original bytes
at the close fix. They must be there: the helper compares them with the running game before it writes, and puts them
back when the entry is switched off. There is no checksum of game code. From another author there is one thing, the
close fix itself: seven bytes at 0x65742c0 that make the game skip a save-data probe on its way out, so that it
closes without hanging. Eizovoid found it and HSgod's fps unlocker applies it in the same form (`../../CREDITS.md`);
the 40 fps file does not carry it because the unlocker is loaded there. (The stub itself checks one block of game data, a
304-byte program header, by its CRC-32 before it uses its copy.)

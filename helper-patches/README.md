<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# Helper patches

Ten patches for [PS5Upload](https://github.com/phantomptr/ps5upload), on tag `v12.6.46` (commit `bc3ee2f0`). GPL-3.0-or-later, as PS5Upload.

You don't need these to play. The release page has `ps5upload.elf`, which is PS5Upload v12.6.46 built with these ten patches. They're here so you can see what's different and build it yourself.

| Patch | What it adds to a cheat file |
|---|---|
| 0001 | `"_silent": true` on a cheat: no on-screen notice when it is switched. |
| 0002 | `"_version_lock": true` on a file: nothing applies on another installed game version. Silent cheats also stay out of the launch and change notices. |
| 0003 | `"_requires": [names]` on a cheat: it is never switched on before the cheats it names, and none of those can be switched off while it is on. |
| 0004 | `"_heartbeat": "latch"` or `"hold"` on a cheat, a watchdog thread, and `POST /api/cheats/heartbeat`. A hold cheat is on only while its own switch is on (the permission) and heartbeats arrive (`"_heartbeat_ms"`, default 3000). A latch cheat goes on at the first heartbeat of a game session and stays, but only if the file's hold cheat is allowed; with the permission off nothing is latched. Neither is ever on at helper start. |
| 0005 | Read-only check locations: `"_ptr"` (a pointer path) and `"_mask"`. A latch cheat waits until the checks it requires have held on reads at least 2 s apart. Check locations are never written. |
| 0006 | A third heartbeat mode, `"value"`: the cheat's byte follows a number the PC sends in a named field of the heartbeat. This is how the PC tells the console which layout it wants. |
| 0007 | Self-tests for a value cheat with a maximum, and for reading the field out of a heartbeat request. No change to the helper's code. |
| 0008 | A value cheat writes nothing, 0 included, unless the game's code is loaded and the file's version lock passes. |
| 0009 | The same when a value cheat is switched off by hand. A value cheat in a file without `"_version_lock"` never goes on. |
| 0010 | In a file with `"_version_lock"`, switching a cheat off also writes nothing on another game version, or one the console can't read. That covers the watchdog or a heartbeat switching a hold cheat off, and any cheat switched off by hand: there the switch is saved and the game's bytes are left alone. |

```
git clone https://github.com/phantomptr/ps5upload && cd ps5upload
git checkout v12.6.46
git am /path/to/helper-patches/*.patch
```

Then build as PS5Upload's own documentation describes. The cheat self-tests run on your own machine:
`payload/tests/cheats_session_selftest.c` and `payload/tests/cheats_daily_selftest.c`.

The patches are generic: nothing they do depends on GTA VI. The heartbeat request has one field named after the game
that is only logged, and one comment shows the game's title id as an example.

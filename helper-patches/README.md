<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Helper patches

Five patches for [PS5Upload](https://github.com/phantomptr/ps5upload), on tag `v12.6.46` (commit `bc3ee2f0`). GPL-3.0-or-later, as PS5Upload.

| Patch | What it adds to a cheat file |
|---|---|
| 0001 | `"_silent": true` on a cheat: no on-screen notice when it is switched. |
| 0002 | `"_version_lock": true` on a file: nothing applies on another installed game version. Silent cheats also stay out of the launch and change notices. |
| 0003 | `"_requires": [names]` on a cheat: it is never switched on before the cheats it names, and none of those can be switched off while it is on. |
| 0004 | `"_heartbeat": "latch"` or `"hold"` on a cheat, a watchdog thread, and `POST /api/cheats/heartbeat`. A hold cheat is on only while its own switch is on (the permission) and heartbeats arrive (`"_heartbeat_ms"`, default 3000). A latch cheat goes on at the first heartbeat of a game session and stays, but only if the file's hold cheat is allowed; with the permission off nothing is latched. Neither is ever on at helper start. |
| 0005 | Read-only check locations: `"_ptr"` (a pointer path) and `"_mask"`. A latch cheat waits until the checks it requires have held on reads at least 2 s apart. Check locations are never written. |

```
git clone https://github.com/phantomptr/ps5upload && cd ps5upload
git checkout v12.6.46
git am /path/to/helper-patches/*.patch
```

Then build as PS5Upload's own documentation describes. The cheat self-tests run on your own machine:
`payload/tests/cheats_session_selftest.c` and `payload/tests/cheats_daily_selftest.c`.

The patches are generic: nothing they do depends on GTA VI. The heartbeat request has one field named after the game
that is only logged, and one comment shows the game's title id as an example.

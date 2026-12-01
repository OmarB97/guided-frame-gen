<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Unlocker trigger (optional, HyperHEN only)

A small payload that starts the public fps unlocker at the moment GTA VI is launched, and only when the console's
120 Hz Output setting is on. You do not need it: starting the unlocker by hand before the game, or letting HyperHEN
start it after every boot ([setup](../../docs/setup.md#40-fps-at-120-hz)), works without it. All code here is ours.

## What it does

HyperHEN starts the trigger after boot. It opens no port and touches no game until GTA VI is launched. It looks at
the process list every 50 ms. When a GTA VI process appears and no unlocker is running, it reads the console's
120 Hz Output setting (Settings > Screen and Video > Video Output):

- **On (Automatic):** it pauses the game, asks HyperHEN's own payload loader on the console's loopback address
  (127.0.0.1:9020) to start the unlocker from `/data/gtavi-unlockfps/unlocker.elf`, and the unlocker resumes the
  game. If the loader fails, the trigger resumes the game at once. For 30 seconds it also resumes the game if it
  stays paused for 3 seconds in a row, so the game is never left paused.
- **Off:** it does nothing. The game starts as it does without the unlocker, at the Resolution that is set, 60 Hz,
  with no motion data.
- **Cannot be read:** it does nothing.

So the console's 120 Hz Output setting is the on/off switch for the 40 fps profile. The trigger writes what it did
to `/data/gtavi-unlockfps/trigger.log`.

## Setup

1. Put the unlocker's `.elf` at `/data/gtavi-unlockfps/unlocker.elf`.
2. In `/data/gtavi-unlockfps/fps.txt` set `daemon=0`. With `daemon=1` an unlocker left running from an earlier
   launch patches later launches whatever the setting says.
3. Remove the unlocker's own auto-start marker from `/data/HyperHEN/payloads` if you had made one.
4. Put `gtavi-unlocker-trigger.elf` in `/data/HyperHEN/payloads` with an empty file named
   `gtavi-unlocker-trigger.elf.auto_start` next to it. Restart the console.

## Build

`make` with [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) (`PS5_PAYLOAD_SDK` set) gives
`gtavi-unlocker-trigger.elf`. With v0.43 of the SDK and LLVM 18 (clang-18, lld-18) this source gives 137,064 bytes,
sha256 `1948141092dd367ba8cb2cdd0892bf985df27aec3cd02d19acc09e386112d2f7`: the file that ran on the console. Other
LLVM versions give a working file with other bytes.

`make host-test` needs no SDK. It runs the decision rules (`trigger_core.c`) on a PC: 978 checks.

| File | What it is |
|---|---|
| `gtavi-unlocker-trigger.c` | The payload: process list, the setting, the loader request, the log. |
| `trigger_core.c`, `trigger_core.h` | The decision rules, free of system calls. |
| `host_test.c` | Tests of the rules. |

## What ran

On a PS5 Pro (system software 13.60, HyperHEN) on 1 Dec 2026, four launches of GTA VI in one boot, with the public
fps unlocker v1.21 as its author publishes it: setting on, on, off, on. With the setting on, the unlocker was started
85 to 108 ms after the launch and the game was running again about 0.47 s after the pause; 120 Hz and the motion
data came up as usual.
With the setting off, the trigger stayed out and the game ran without the unlocker.

## Not known yet

- **Remote Play.** In the boot where the trigger was tested, a new Remote Play session was refused while only the
  trigger had been started: no unlocker yet, no game. In boots of the same console with neither started, Remote Play
  worked. Whether any payload started at boot causes that, or something else in that boot did, is not known yet. If you need Remote Play, leave
  the trigger out until this is settled.
- Only HyperHEN was tried. The trigger depends on its payload loader.
- An unlocker you started by hand is recognised by its thread name (`gtavi_fps.elf`). If a build of the unlocker
  uses another name, the trigger starts a second copy, which exits by itself; the game still runs.

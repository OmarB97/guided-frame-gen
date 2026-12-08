<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
<h1 align="center"><img src="assets/logo.svg#gh-light-mode-only" alt="Guided Frame Gen" width="460"><img src="assets/logo-dark.svg#gh-dark-mode-only" alt="Guided Frame Gen" width="460"></h1>

GTA VI on a PS5 Pro draws 30 pictures a second, or 40 with the public fps unlocker. A PC can make the pictures in
between (frame generation), but it has to guess how things moved by comparing one picture with the next, and where
the guess is wrong the in-between pictures break up: around a character when the camera swings, along fences and
poles as you pass them. This project has the game send its own motion and depth to the PC with every picture, so
the PC does not have to guess. (Where the game sends nothing new, as behind a menu, the PC falls back to its own
estimate.) With the 40 fps profile the console draws up to 40 pictures a second and your screen shows three times as
many; with a 60 Hz profile it draws 30 and your screen shows twice as many.

[Watch how it works](https://youtu.be/pRElm3RgLtk): what the console really sends down the HDMI cable and what the PC does
with it, in under a minute, made only from real captures.

[Watch the comparison](https://youtu.be/dKTi7lh55Wo): the same recording rendered twice on the same PC, once with frame
generation guessing from the picture and once using the game's data. Every real game picture is identical on both
sides; only the pictures in between differ.

## How it works

At 40 fps on a 120 Hz output the console would send every game picture three times. We keep one and replace the
other two with **data pictures**: grey pictures full of numbers that say, for each part of the game picture, how far
it moved and how far away it is. A capture card passes everything to a PC. There a patched
[Veyra](https://github.com/Likely7/Veyra-NRVideo) takes the data pictures out, so you never see them, and gives
their numbers to NVIDIA frame generation, which makes two pictures between every two game pictures. The console
sends 1080p; Veyra keeps HDR and, if you build it with NVIDIA's upscaler ([pc/README.md](pc/README.md)), upscales to
4K.

<picture><source media="(prefers-color-scheme: dark)" srcset="https://github.com/user-attachments/assets/740518a4-2d84-45dd-8f9f-e2d8c51c957e"><img src="https://github.com/user-attachments/assets/409eeb5f-85f7-4e1b-be03-47464640c9e7" alt="The console sends each game picture with two data pictures before it: how each spot moved since the last game picture, and how far away it is. The PC takes the data pictures out and makes two new game pictures in their place."></picture>

The long version is in [docs/how-it-works.md](docs/how-it-works.md); every bit on the cable is in
[docs/data-format.md](docs/data-format.md).

## What you need

- A jailbroken PS5 Pro on which you already run [PS5Upload](https://github.com/phantomptr/ps5upload) and its cheats.
  Tested on system software 13.60. A base PS5 has not been tried.
- GTA VI version 01.002.001: every address is for that version. 01.002.002 is a newer version label of the game;
  our files with that label have not run on a console.
- A capture card that gives the PC the console's picture in 10-bit (P010), exactly as the console sends it: no
  scaling, no colour conversion, no dropped frames. Tested: Elgato 4K X.
- For 40 fps and 120 Hz: the public [fps unlocker](https://github.com/HSgod/ps5-fpsunlocker-gta6), v1.21 or newer (v1.21 is the one we ran).
- A Windows PC with an NVIDIA RTX card that supports DLSS frame generation, on which you can build Veyra from
  source.
- Your screen connected to the PC. The console's HDMI goes only to the capture card.

## Which setup is yours

<!-- profile table: written by tools/make_profiles.py -->
| Your capture card and screen do | You get | Profile | Has it run on a console |
|---|---|---|---|
| 1080p at 120 Hz | up to 40 fps from the console, up to 120 pictures a second on screen | `1080p120-40fps` | Yes: this tree's console build, played for more than four hours on a PS5 Pro on 1 Dec 2026 |
| 1080p at 60 Hz | 30 fps from the console, 60 pictures a second on screen | `1080p60` | Yes: about five minutes of play before the close-game fix was added to the file, and one short check with it (a launch, a minute of play, a clean close), on a PS5 Pro on 1 Dec 2026 |
| 1440p at 60 Hz | 30 fps from the console, 60 pictures a second on screen | `standard-v2` | An earlier console build, in use since 28 Nov 2026; this tree's file has not run, its code has (with `1080p60`) |
<!-- end of profile table -->

A 60 Hz screen and a 60 Hz capture card are enough for the second and third row, and they need no fps unlocker.
Both also exist without HDR. 4K at 60 Hz and capture cards that only do 8-bit are in the full list,
[docs/profiles.md](docs/profiles.md); none of those has run on a console.

The rest of this page describes the first row. The steps for the 60 Hz rows are in [docs/setup.md](docs/setup.md).

## Setup in short

This is a source drop, not an installer. You build three things and copy a few files.

1. **Helper.** Build PS5Upload v12.6.46 with the five patches in [`helper-patches`](helper-patches) and load it as
   usual. The patches add the safety rules our file relies on.
2. **Unlocker.** Put the public fps unlocker on the console and write its settings file (40 fps, 120 Hz, render size
   left alone, and whether it stays loaded).
3. **Our file.** Build one cheat file from this tree and copy it to the console. Switch "Motion data for Veyra" on
   once; it ships switched off.
4. **PC.** Build Veyra v2.2.2 with the one patch in [`pc/veyra-patches`](pc/veyra-patches) and put two small settings
   files next to it.
5. **Each time you play:** start the unlocker on the console, start Veyra (capture 1080p 119.88 Hz P010, HDR set by
   hand, frame generation 3X, full screen), then start the game. The data comes on by itself a few seconds in.

Every step with its exact commands and settings: [docs/setup.md](docs/setup.md).

## What has run and what has not

- **40 fps to 120, 1080p HDR:** the console build in this tree ran in play on a PS5 Pro on 1 Dec 2026, with the
  unlocker v1.21 unchanged: a sitting of 15 minutes, then one session of 4 hours 16 minutes. In the first sitting
  32,369 game pictures arrived, and every one in play carried its full detail data; the exceptions were pictures at
  start-up, pictures the game repeated, and 181 pictures in the five seconds while the game was closing. The person
  playing found nothing wrong in play. The PC program in those sessions was built earlier that day. The PC program
  built from the 1.0 patch then played this profile for 112 minutes (18:22 to 20:15 UTC) with this console build:
  248,969 game pictures, 99.3 % of them with full detail, none late, no data picture on screen. The game ran at about
  37 pictures a second in that session. 1,407 pictures (0.57 %) were refused as a torn base, in seven bursts of up to
  nine seconds, and 323 (0.13 %) arrived with no data before them; for those the PC used its own estimate. Three times
  the data stopped for a second or two and came back by itself. One burst, caught on the cable the next day, was the
  paused 3D map; 1.0.1 treats such pictures as paused. One no-data picture, caught on the cable the same day, followed
  a detail picture the console had shown twice, and the spacing of the others matches it; in a 90-minute play of 1.0.1
  none did while the game held a full 40 pictures a second. 1.0.2 was played on 3 Dec 2026 and judged working well; in
  its first 3 minutes screen items were kept still on every picture with data, without errors.
- **30 fps to 60, 1080p HDR:** this tree's console build ran on a PS5 Pro on 1 Dec 2026 for 4 minutes 50 seconds,
  with 120 Hz Output off and no fps unlocker: 8,699 of 8,702 game pictures guided by the data, none lost after the
  first second, no data picture on screen. The person playing saw nothing wrong in play; closing the game was slow
  and ended with an error message. After that run the close-game fix was added to this file. The file with the fix
  had one short check on 1 Dec 2026: a launch, about a minute of play with data on, and a close within a few seconds
  without a message. That check is its only run. The SDR file has not run.
- **30 fps to 60, 1440p HDR:** an earlier build has been in use on a PS5 Pro since 28 Nov 2026. This tree's file
  has not run; its 60 Hz code ran on 1 Dec 2026 with the 1080p file.
- **Not tried at all:** a base PS5, other system software versions, other capture cards, other game versions.
- Nine more profiles (SDR, 4K, 8-bit capture) are built. 1440p SDR had one four-minute trial with an earlier
  build; the rest are simulated only. The full list is in [docs/profiles.md](docs/profiles.md).

## Known limits

- **The game does not respond faster.** It still runs at 40 fps, and frame generation adds its usual delay.
- **Text on screen.** Subtitles at the bottom centre are kept out of the made pictures, and standing screen items
  elsewhere are kept still once they have been seen for a few pictures. An item that has just appeared, or one the
  search does not confirm, can still show some ghosting while the picture moves.
- **Frame rate in heavy scenes.** With the motion data on, the game can drop below 40 fps in heavy scenes. In 15
  minutes of play on 1 Dec it averaged 36. The same scenes with the data off were not measured, so how much of that
  is ours is not known yet.
- **Short bursts without game data.** In a 112-minute session, on seven occasions the PC refused nearly every data
  picture for up to nine seconds (0.57 % of all pictures) and used its own estimate meanwhile. The cause is not
  known yet.
- **Closing the game.** This game version hangs on "Close Game" and ends with an error message unless something
  applies the close-game fix. Three 60 Hz files (`standard-v2`, `1080p60`, `1080p60-sdr`) carry it; the other 60 Hz
  files do not. At 40 fps the fps unlocker applies it.
- **Remote Play.** On our test console, new Remote Play sessions were refused for the rest of a boot once the
  unlocker, or our own optional trigger alone, had been started. The cause was not found; it may lie in how such
  programs are started and not in either of them.
- **Game version.** Every address is for game version 01.002.001. 01.002.002 is a newer version label of the game;
  our files with that label have not run on a console.
- **Never connect a TV straight to the console while data is on.** It would show the data pictures as grey flashes
  30 or 40 times a second. **Photosensitivity warning:** flashing like this can trigger seizures in people with
  photosensitive epilepsy. Do not watch the console's raw output while the data is on. The data stays off until you
  switch it on, and stops within three seconds when the PC stops listening.
- **HDCP must be off** for the capture card, and some console apps refuse to run that way.

Everything else that can go wrong, and how each claim here was checked: [docs/known-limits.md](docs/known-limits.md).

## What is in the tree

| Folder | What it is |
|---|---|
| `console/stub40` | The code that runs inside the game at 40 fps on a 120 Hz output: two data pictures per game picture. |
| `console/stub` | The same for 60 Hz output: one data picture per game picture. |
| `console/unlocker-trigger` | Optional extra: starts the public fps unlocker when GTA VI is launched and 120 Hz Output is on. Its page says what it needs. |
| `console/packer` | The GPU programs that pack motion and depth into data pictures, with references and simulators. |
| `console/profiles` | The numbers of each profile (output size, rhythm, data layout) and what has run on a console. |
| `console/cheat-file` | Builds the PS5Upload cheat file that installs the code, one file per profile. |
| `helper-patches` | Five patches for PS5Upload v12.6.46: the safety rules the cheat files rely on. |
| `pc` | The Veyra patch, its settings, its tests, and a tool that replays your own capture through the reader. |
| `tools` | Data picture viewer and profile tables. |
| `docs` | Setup, profiles, how it works, data format, known limits. |

Nothing is installed in the console's system software. You copy files to its data folder. Our code that reads the
game runs inside the game's process and is gone when the game closes; the patched helper, and the optional trigger
if you use it, are separate programs that run until the console is restarted. No game files are in this tree.

Every change against PS5Upload and Veyra and every file of ours is listed in [CHANGES.md](CHANGES.md).
Credits and licence: [CREDITS.md](CREDITS.md), [LICENSE](LICENSE).

This project is free. Tips are optional: [tip jar](https://ko-fi.com/yolomar).

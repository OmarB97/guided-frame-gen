<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Setup

This is a source drop, not an installer. You build three things: the PS5Upload helper with five patches, one cheat
file, and Veyra with one patch. Read [known-limits.md](known-limits.md) first.

Pick the row that matches your capture card and screen. The helper, the Veyra patch and most steps are the same for
all three; what differs is the console's output setting, which cheat file you copy, and one settings file on the PC.

| Your capture card and screen do | Console output | Game | You see | Also needed | Go to |
|---|---|---|---|---|---|
| 1080p at 120 Hz | 1080p, 120 Hz | 40 fps | 120 pictures a second | the public fps unlocker | [40 fps at 120 Hz](#40-fps-at-120-hz) |
| 1080p at 60 Hz | 1080p, 60 Hz | 30 fps | 60 pictures a second | nothing more | steps 0 to 5, with profile `1080p60` |
| 1440p at 60 Hz | 1440p, 60 Hz | 30 fps | 60 pictures a second | nothing more | steps 0 to 5, with profile `standard-v2` |

The first two rows have run on a console with this tree's build, the third with an earlier build
([profiles.md](profiles.md) says what ran and when).
Steps 0 to 5 are written for 1440p. For 1080p at 60 Hz: the capture card must give the PC 1920x1080 at 59.94 Hz, the
console's Resolution is 1080p with 120 Hz Output off, and the cheat file is the `1080p60` one. The game's own motion
and depth buffers stay 2560x1440 in every profile.

## 0. What must be true before you start

- A jailbroken PS5 Pro on which you already run [PS5Upload](https://github.com/phantomptr/ps5upload) and its cheats.
- GTA VI installed, version **01.002.001**: every address is for that version. 01.002.002 is a newer version label of
  the game; our files with that label have not run on a console.
- A capture card that gives the PC **2560x1440, 59.94 Hz, P010 (10-bit)** exactly as the console sends it: no scaling,
  no colour conversion, no frame dropping. Tested: Elgato 4K X. That is for the 1440p profiles; the others are in
  [profiles.md](profiles.md).
- A Windows PC with an NVIDIA GPU that supports DLSS frame generation, able to build
  [Veyra](https://github.com/Likely7/Veyra-NRVideo) from source.
- Your TV or monitor is connected **to the PC**. The console's HDMI goes only to the capture card.

## 1. Console settings

- Video output resolution: **1440p** (or the size of your profile). HDR on for an HDR profile.
  For an `-sdr` profile, switch HDR off before the game starts, never while it runs.
- **HDCP off** (Settings > System > HDMI > Enable HDCP), or the capture card gets no picture. Some apps refuse to start with HDCP off;
  switch it back on when you need them.

## 2. Helper

1. Check out PS5Upload at tag `v12.6.46`.
2. Apply the five patches from [`helper-patches`](../helper-patches) in order (`git am helper-patches/*.patch`).
3. Build and load the helper the way PS5Upload's own documentation describes.
4. The PC must be able to reach the helper on the network (port 9180), so allow network access to the helper's interface
   in PS5Upload. While it captures, the PC app sends a heartbeat to `<console>:9180/api/cheats/heartbeat` once a
   second, and that heartbeat is what turns the data on.

**Do this before step 3.** A stock helper does not know the safety keys in the cheat file. It would switch every part on
at game start, heartbeat or not.

## 3. Cheat file

Build the cheat files from source. One file is made per profile; for 1440p with HDR use `..._standard-v2.json` (data
format v2 with header, frame counter and level ramp). The other profiles are listed in [profiles.md](profiles.md).

```
cd console/stub        && python3 build.py                    # needs clang, ld.lld, objdump, llvm-mc
cd ../cheat-file       && python3 build_cheat_file.py build   # writes one file per profile to out/
```

`build.py` prints whether your build matches the published one byte for byte. It does with LLVM 23.1.2; another clang
version gives different code bytes, and then your files differ from the published ones. The published hashes are in
`console/stub/README.md`.

Copy ONE file to the console, over FTP, as `/data/ps5upload/cheats/json/PPSA38500_01.002.001_motiondata.json`.
Never two: they write to the same places in the game. The game must be closed while you change the file; the helper
reads it when the game starts. The helper takes every `.json` in that folder whose name starts with the title id
followed by `_` or `.` (`PPSA38500_...`); the rest of the name is free, and the game version is checked from inside
the file, not from its name. All our runs had exactly one `.json` for GTA VI in that folder.

Other cheat or patch files for GTA VI can stay, with one exception: nothing else may write into the code area this
stub uses (see known limits). The public fps unlocker does not: the stub sits beside the place it uses. Leave the
parts marked "leave on" as the file sets them.

**Switch "Motion data for Veyra" on once.** It is one switch among the game's cheat entries in PS5Upload. The file
ships it off, so nothing is sent until you say so. The helper remembers the switch in
`/data/ps5upload/cheats/state/PPSA38500.json`; in our runs it survived restarts of the console. Every profile's file
has the same entries in the same order, so the switch stays right when you change to another profile's file. With
it on, data flows whenever the PC app is capturing, and only then.

## 4. Veyra

Apply the patch in `pc/veyra-patches/` to Veyra's release tag `v2.2.2` (commit `52481824`) and build
`veyra_qml_ui`. Copy the two settings files for your profile from `pc/settings/` next to the program
(`extguide.ini` from `60hz/` or `40fps/`, and `extguide-heartbeat.cfg` with the console's address filled in). For
an HDR profile set "Input color (SDR / HDR)" to "HDR · PQ" by hand: Veyra asks the capture card only once, when it
connects. Build steps and every setting: [pc/README.md](../pc/README.md). Without the heartbeat file the program
sends no heartbeat, and the console never sends data.

## 5. Run it

1. Start Veyra, select the capture card at the profile's size in P010 (2560x1440 59.94 for standard-v2), switch frame
   generation on and go to full screen. For an HDR profile set the capture's input colour to HDR (PQ) by hand: Veyra
   otherwise decides once, when the capture connects, and stays in SDR if the console's picture was black at that
   moment. 2X gives 60 fps. On a
   120 Hz screen with a GPU that can generate three frames per real one, 4X gives 120 fps from the same 30 fps game;
   the game's motion data is used for every generated frame. Veyra goes back to its preset's multiplier when it is
   restarted, so save the multiplier in your preset.
2. Start GTA VI.
3. With "Motion data for Veyra" switched on, the helper switches `setup` on a few seconds into the game's start screens.
   From then on data flows whenever Veyra is capturing. With the switch off, nothing is set up.

In Veyra's log, a line tagged `[extguide]` appears every two seconds while data is flowing. The ones to look at:

| Field | Healthy value |
|---|---|
| `beat=true` | the decider knows which frames are data |
| `decoded=` and `guided=` | rising together |
| `shownDataish=` | 0. This counts data pictures that reached the screen. |
| `held=` | small and almost still |

## Switching it off

- Close Veyra, or stop its capture: data stops within three seconds.
- Switch "Motion data for Veyra" off in PS5Upload: data stops and stays off until you switch it back on.
- To remove everything: close the game and delete the cheat file. The helper's own record of your switches,
  `/data/ps5upload/cheats/state/PPSA38500.json`, stays until you delete it too. Nothing stays in the game or in the
  console's system software.

## Do not change the console's output resolution while the data is on

A data picture is only exact at the output size it was made for. The stub in this version cannot see an output
resolution change, so it would keep sending data pictures of the profile's size, the console would rescale them, and
they would reach
your screen as grey flicker. Switch "Motion data for Veyra" off first, or close Veyra.

## If the screen flickers grey

That is a data picture being shown. Look away and close Veyra; the console stops sending data within three seconds.
**Photosensitivity warning:** flashing like this can trigger seizures in people with photosensitive epilepsy. Do not
watch the console's raw output while the data is on. The raw output is what a screen wired straight to the console,
or Remote Play, shows. Then check that
the capture really is the profile's size in P010 (2560x1440 for the 1440p profiles) and that nothing between the
console and the card rescales or converts the picture.

## 40 fps at 120 Hz

Profile `1080p120-40fps`. The game runs at 40 fps, the console sends 1080p at 120 Hz, and two of every three
refreshes carry data. Status: this tree's console build ran in play on a PS5 Pro on 1 Dec 2026 for more than four hours
([known-limits.md](known-limits.md#40-fps-at-120-hz)).

The console's 120 Hz Output setting decides whether this profile is active. With it off, the console outputs 1080p at
60 Hz, no data is sent and the game runs as it does without this project. To use a 60 Hz profile instead, change four
things: 120 Hz Output, Resolution, the cheat file, and the settings file on the PC.

Two things are different from the 60 Hz steps above.

**You also need the public fps unlocker**, [HSgod/ps5-fpsunlocker-gta6](https://github.com/HSgod/ps5-fpsunlocker-gta6),
**v1.21 or newer**, as its author publishes it. It makes the game run at 40 fps and switches the console's output to
120 Hz. We ship no part of it and change nothing in it; our file works beside it. (v1.20 gave the console's video
library too little time on our test console and stayed at 60 Hz; v1.21 does not have that problem.)

**The capture card must give the PC 1920x1080 at 119.88 Hz in P010**, untouched. Tested: Elgato 4K X.

### Install once

1. Console settings: Resolution **1080p**, 120 Hz Output **Automatic**, HDR on, HDCP off. Resolution and 120 Hz
   Output are under Settings > Screen and Video > Video Output.
2. Helper: as in step 2 above.
3. Unlocker: download the release `.elf` from its page and put it where your jailbreak looks for payloads
   (or keep it on the PC, if you send payloads from there).
4. Unlocker settings. Write the unlocker's settings file, `/data/gtavi-unlockfps/fps.txt`, over FTP before its
   first start. Ours has 15 lines, one key each, with these values and every other key 0:

   ```
   fps=40
   res_pct=0
   refresh_hz=120
   output_res=0
   motion_blur=1
   close_fix=1
   daemon=1
   ```

   Not tried by us: letting the unlocker write the file at its first start and editing it afterwards.

   `res_pct=0` leaves the game's render size alone. That matters: our sender reads the game's motion and depth
   buffers at 2560x1440, and with the unlocker's default (`res_pct=50`) they have another size, so the checks keep
   the data off. `daemon=1` keeps the unlocker loaded, so one start covers every launch of the game until the
   console is restarted. Its `SETUP.md` explains every line. If the unlocker was already started in this boot,
   restart the console after editing the file, so the next start reads it from the beginning.
5. **Switch off every other frame-rate or 120 Hz patch for the game**: 40 FPS and 60 FPS lines in patch files (for
   example "Locked 40 FPS (120 Hz)"), and PS Patch System's 120 Hz output setting. The unlocker replaces them. If a
   line that fixes the flip rate stays on, the game drops to about 13 frames a second whenever data comes on; the
   sender then switches data off by itself (see "If the game slows to about 13 fps" below).
6. Cheat file: build as in step 3 above, plus the sender, and copy the ONE file
   `PPSA38500_01.002.001_motiondata_1080p120-40fps.json` to the console under the name given there. Then switch
   "Motion data for Veyra" on once, as described there.

   ```
   cd console/stub40      && python3 build.py                    # needs clang, ld.lld, objdump, llvm-mc
   cd ../cheat-file       && python3 build_cheat_file.py build
   ```
7. On the PC, in Veyra: capture **1920x1080 at 119.88 Hz in P010**, frame generation at **3X**, and set the capture's
   input colour to **HDR (PQ)** by hand (next section, step 3, says why).

### Each time you play

The order matters. After every start of the console:

1. Jailbreak and helper as usual. Then start the unlocker **before** the game, the way your jailbreak starts any
   payload (from its payload menu, or sent from a PC). Its log
   (`/data/gtavi-unlockfps/gtavi-unlockfps.log`) says `ready (Res stock, 120Hz, daemon). Waiting for GTAVI.`
   Once per start of the console is enough.
2. Close Remote Play if you used it to get this far, and do not start it again: see
   [known-limits.md](known-limits.md).
3. On the PC, start Veyra, connect the capture card and go to full screen. Check that the capture's input colour
   still says HDR (PQ). Veyra otherwise decides between HDR and SDR once, at the moment the capture connects, and
   if the console's picture was black or still switching then, it stays in SDR and the picture looks washed out
   until you reconnect.
4. Start GTA VI. The unlocker's log then says `HDMI 120 Hz active` and `FPS Unlocked, 120Hz`, and a few seconds into
   the game's start screens the data comes on by itself.

If you start the game without the unlocker loaded, it runs at 30 fps and 60 Hz, our sender stays off, and the PC,
which is set for 120 Hz capture, shows a poor picture. Close the game, start the unlocker, start the game again.

**Letting the unlocker start by itself.** If your jailbreak can start payloads when the console starts, let it
start the unlocker: it then waits for GTA VI on its own. On our test console this meant no Remote Play at all: new
Remote Play sessions were refused for the rest of a boot once the unlocker had been started
([known-limits.md](known-limits.md)). Leave it out if you use Remote Play for anything.

**Optional extra.** [`console/unlocker-trigger`](../console/unlocker-trigger/README.md) is a small payload of ours that
starts the unlocker only when GTA VI is launched, and only while the console's 120 Hz Output setting is on. You do not
need it. Its page says what it needs and how it was tested.

**If the game slows to about 13 fps when data comes on**, another patch is holding the flip rate (step 5 above). The
sender notices within about a second and a half, switches data off for ten seconds and tries again; after the third
try it leaves data off until the game is restarted. The game is back at 40 fps as soon as data is off. Remove the
other patch and restart the game.

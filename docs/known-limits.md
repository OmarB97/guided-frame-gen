<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Known limits

## What it was tested on

| | Tested | Other |
|---|---|---|
| Console | PS5 Pro | **Base PS5: untested.** Same game executable and the same technique; whether it works there has not been tried. The stub expects the game's motion and depth buffers at 2560x1440, which is what the Pro mode renders. If the base console uses another size, the readiness checks keep everything off (nothing breaks) and a build for that size is needed. |
| System software | 13.60 | **Other versions: untested.** Nothing in the patch is knowingly tied to 13.60. |
| Game | GTA VI 01.002.001 | Every address is for game version 01.002.001, and each cheat file is locked to one version label. 01.002.002 is a newer version label of the game; **our files with that label have not run on a console.** A game update with new game code needs new addresses. |
| Capture | Elgato 4K X, 1440p 59.94 HDR P010 (also SDR on P010, one trial); 1080p 119.88 HDR P010 for the 40 fps profile | Any card that delivers that format untouched is expected to work; only this one was tried. A card or setting that scales, converts colour or drops frames will not. Other sizes need a card that carries them untouched in 10-bit (`console/profiles/README.md`). |
| PC | NVIDIA GPU with DLSS frame generation | Veyra's other frame-generation paths do not use the game data. |

## What it does and does not do

- The game still renders 30 pictures a second, or 40 with the fps unlocker. Motion looks smoother; the game does not respond faster, and frame
  generation adds its usual delay. That holds at 4X too: 120 pictures a second on the screen, three of four generated.
- The measured gain is on movement past near things in front of far things (fences, railings, trunks) and on camera
  turns. On one recorded camera turn, wrong pixels in generated frames were 5.9 % with Veyra's fixed optical flow, 4.6 %
  with the game's motion and depth, and 4.2 % with the camera also worked out from them. Leaves and other fine detail
  that moves by itself gain least.
- The picture you see has still been upscaled and finished by the console. This sends motion and depth, not a cleaner
  picture.
- Motion is sent at 1280x720 samples per frame at 1440p (960x540 at 1080p, 1920x1080 at 4K), with 6 bits of precision per vector component and 4 bits per depth
  value. That was enough in every test; it is a limit of the channel, not of the game's data.

## Things to know

- **Never connect a TV straight to the console while the data is on.** It would show every data picture: four grey panels of bands and outlines, flashing against the game 30 times a second (40 with the 40 fps profile).
  **Photosensitivity warning:** flashing like this can trigger seizures in people with photosensitive epilepsy. Do not
  watch the console's raw output while the data is on. Taking the data pictures out is what the capture card and
  the PC are for.
  The heartbeat exists to stop this by default; it cannot protect a second screen you connect yourself. The same goes
  for Remote Play and anything else that shows the console's raw output.
- **The console's output resolution must match the profile**, and must not change while the data is on. The game
  does not tell the stub which output size the console is in (measured), so the stub cannot see a mismatch; the
  console (or a capture card set to another size) then scales the data pictures, and their header can no longer be
  read. The PC app notices this within about a third of a second: it stops its heartbeat, so the console turns the
  data off three seconds later, holds the scaled data pictures back meanwhile, and says so once in its log ("The
  console's motion data cannot be read here: most likely the console's output resolution does not match the
  profile..."). Motion data then stays off until you set the right resolution and restart the PC app. What you may
  still see: one grey flash at the start, and a few more in a scene that is fully black and white. That is on
  purpose: this rule never holds two pictures in a row and never holds a picture that follows a grey one, so it
  cannot freeze the game's picture. Nothing wrong is ever decoded.
- **HDCP must be off** for capture, and some apps on the console refuse to run that way.
- **Code area conflict.** The stub lives in a stretch of unused space in the game's executable, from 0x8f69610 (relative
  to the executable's base) to at most 0x8f6bfff. Any other patch that writes into the same space cannot be used with
  it. Known cases: two entries in the "GTA VI PS5 patches" file by Eizovoid (see [CREDITS.md](../CREDITS.md)). The public fps
  unlocker (v1.20 and v1.21) puts 111 bytes at 0x8f69500, just before the stub, and the two do not touch. If something else already sits at 0x8f69500, v1.21 looks for another free place between
  0x8f68000 and 0x8f6a000, which reaches into the stub's range; so keep 0x8f69500 free for it.
- **Memory.** The stub keeps about 30 MiB of the game's own heap for the session. No problem was seen in play; heavy
  scenes have not been stress-tested for it.
- **If the capture picture is lost while data is on** (for example the console goes to rest), the screen keeps the last
  game picture until the picture returns.
- **System overlays** (control centre, notifications) cover data pictures as well as game pictures. The PC side keeps
  working through them; while one is up, frame generation runs without game data. With format v2 a data picture under
  the control centre is still identified by its header and never shown. The game itself holds its picture while the
  system menu is up (measured with the data on and off), so the background behind the menu stands still; that is the
  game, not this patch. In one 44-minute session this failed
  once: the rhythm was lost for a second while the data pictures were partly covered, and four of them reached the
  screen (a grey flash of about a fifteenth of a second). The cause is not known yet. The app now records such moments
  (the event recorder, see `pc/tests/README.md`), so a report with its log line and image is useful.
- **Screen text.** Since 1.0.1 the 40 fps mode keeps text in the subtitle band at the bottom centre out of the
  in-between pictures. A new line of text is fully covered from the fourth game picture after it appears. Behind the
  text, where the scene has no texture at all, an in-between picture can show a faint copy of the letters one motion
  step away. Measured in an offline replay of four captured pieces of a drive with subtitles (1,090 in-between
  pictures): text pixels more than 60 of 1023 away from the game picture, 31,569 before, 10,431 with Veyra's own
  protection alone, 1,947 with this; in-between pictures with 100 or more of them 58, 12 and 0. The 90-minute play of
  2 Dec 2026 on 1.0.1 was judged good; no recording of it was checked.
- **Screen items elsewhere.** Since 1.0.2, with the shipped 40 fps settings (`uizero=1`), standing screen items
  anywhere on the screen (panels, prompts, the minimap) are kept still in the in-between pictures. An item counts only
  after 5 game pictures, so one that has just appeared can still ghost for those pictures, and an item the search does
  not confirm is not covered. The case reported in play, the prompt list at the bottom right while you hold up on the
  D-pad, has not been checked in footage. In 1.0.1 and with `uizero=0` only the subtitle band is protected: button
  prompts and other items elsewhere can show occasional ghosting under or beside them while the picture moves.
- **One short hitch at the start (1.0.2).** The first time the step that keeps screen items still runs after the app
  starts, there can be one short hitch (under a tenth of a second, followed by about a second without in-between
  pictures). Seen once, at the first scene cut of a session on 3 Dec 2026.
- **The whole-screen search needs a fast processor (1.0.2).** On the test PC it takes 7 to 18 ms of the 25 ms between
  game pictures, on a thread of its own. If the app log's `[extguide40-text]` lines show `late=` above 0 again and
  again, set `uizero=0` in `extguide.ini`: the subtitle band stays protected with the much lighter search of 1.0.1.
- **Thin objects.** Since 1.0.1 wires, poles and fences against the sky keep the motion of the object, so they stay
  whole in the in-between pictures. A wire or fence in front of another object, not the sky, can still break up.
  Measured in an offline replay of captured drives (poles, wires, a pylon, a ferris wheel, a chain-link fence, with a
  dusk drive and an indoor scene as controls): against the sky they stay whole, loose specks drop by a quarter, and
  scenery without sky is unchanged. No recording of it checked yet; the 90-minute play of 2 Dec 2026 was judged good.
- **Paused world.** Behind the map and the pause menu the game's data stops changing. The PC side notices and uses its
  own optical flow there. Up to 1.0 it also took a picture at rest (camera still, phone out, a wardrobe menu) for a
  paused world on some pictures and not on others, which showed as flicker; since 1.0.1 only a picture with no motion
  at all counts as paused. Since 1.0.1 a picture also counts as paused when its depth repeats that of the picture
  before exactly and little of its motion changed. That covers two paused screens that send motion: a pause menu
  opened while driving repeats the last motion (text then got ghost copies), and the paused 3D map carries other,
  changing content in part of its motion.
- **Closing the game.** This game version hangs on "Close Game" and ends with the console's message that there was
  a problem closing the game, unless something applies the close-game fix; the game still closes. Three 60 Hz files
  carry that fix (`standard-v2`, `1080p60`, `1080p60-sdr`, game version 01.002.001; see
  `console/cheat-file/README.md` and [CREDITS.md](../CREDITS.md)). Before the fix was in the file, the 1080p 60 Hz
  profile showed the hang twice on 1 Dec 2026. With the fix, the 1080p 60 Hz file closed within a few seconds and
  without a message on a PS5 Pro on 1 Dec 2026: one check, a launch, about a minute of play and a close. The other
  60 Hz files (4K and 8-bit capture) and the files labelled 01.002.002 do not carry the fix. The 40 fps profile does
  not hang either: the public fps unlocker applies the same fix there (`close_fix` in its settings file).
- **Not a one-click install.** You build the helper and Veyra from source.

## What was proven how

- Stub code and state, 60 Hz: an earlier build has been in use on our PS5 Pro since 28 Nov 2026 (profile
  standard-v2). Checked when it was installed: a launch with the
  data off, one minute with the data on (PC decoding, no data picture on screen, no visual fault), and a normal
  launch. The build in this tree differs from it in four ways: the code sits 0x300
  bytes higher, out of the fps unlocker's way; two words of the GPU dispatch packet are copied from the game's
  memory at setup instead of being stored in the file; and the data picture is queued before the game picture
  instead of after it (lead field 1 in the header); and each frame takes its table block from a ring of six, so a
  later frame cannot overwrite a block the GPU has not read yet. **This tree's build ran on a PS5 Pro on 1 Dec 2026
  with the `1080p60` file only** (4 minutes 50 seconds, no error status; figures in [profiles.md](profiles.md)). Its
  `standard-v2` file has not run; the other 60 Hz profiles have not run on a console with either build, except one
  trial of `standard-v2-sdr` with the earlier one (`console/profiles/README.md`).
- 40 fps sender: see "40 fps at 120 Hz" below.
- Packer: both programs and the SDR variant are simulated instruction by instruction against the references over
  whole frames (1440p, 1080p, 4K, 6-bit layout, SDR), and the new program's Standard output equals the first
  program's.
- Cable: data pictures arrive bit-exact on the tested capture path (format v1: 0 errors in 1.41 billion bytes). Format
  v2 on the same path: every header read over a 75-second live run, the counter in steps of one, the level ramp within
  0.27 codes of the v1 table, and a data picture decoded with the ramp-built table equal to the v1 decode in every byte.
- Decider: replayed offline over recorded sessions, including the cases that used to freeze or flicker (system overlay,
  flat white screens, grey cutscenes, clock drift).
- Helper patches: applied to the public v12.6.46 source; their self-tests and PS5Upload's own payload tests pass and
  the full helper builds. A v12.6.46 helper built with these five patches has run a cheat file that uses all five keys
  on a PS5 Pro, in use since 28 Nov 2026. That helper also carries one unrelated diagnostic change of ours, so the exact binary these five patches alone produce has not itself been run on a console.

## 40 fps at 120 Hz

Profile `1080p120-40fps`. Everything above applies; this is what is different or not yet known.

- **What ran.** The console build in this tree (code `44d4633a...`), on 1 Dec 2026 on a PS5 Pro (system software 13.60),
  with the public fps unlocker v1.21 unchanged, in the wire order described in [how-it-works.md](how-it-works.md)
  (base, detail, game picture): a sitting of 15 minutes (01:43 to 01:58 UTC), then one launch of 4 hours 16 minutes
  (02:51 to 07:07 UTC) on the same console build. In the first sitting 32,369 game pictures arrived. Every one in
  play carried its full detail data; the exceptions were pictures at start-up, pictures the game repeated, and 181
  pictures in the five seconds while the game was closing. In the long launch the counters were read at 02:52, 05:02
  and 06:56 UTC and showed the same each time. Two data flips and seven passes per game frame throughout, no error
  status, the slow-frame watch never tripped. The person playing found nothing wrong in play. The PC program in those
  sessions was built earlier that day (two builds, the second from 03:01 UTC). Later that day, 17:39 to 17:44 UTC,
  a PC build one comments-only commit before the 1.0 patch played 5 minutes 15 seconds with this console build:
  98.9 % of 11,734 game pictures with full detail, none late, 113 refused as a torn base. The eight minutes on
  [pc/README.md](../pc/README.md) are that page's own log sample from an earlier session of the same night, with
  the console build before this one.
- **The longest session on the PC program built from the 1.0 patch**: 18:22 to 20:15 UTC on 1 Dec 2026, 112
  minutes, this console build, read from the PC program's log while the session was still running. 248,969 game
  pictures, 99.3 % of them (247,218) with full detail, none late, no data picture on screen. The game ran at 37
  pictures a second in the middle, between 32 and 40 for nine tenths of the time, and three times as many were
  shown.
- **Bursts of refused data.** In that session 1,407 pictures (0.57 %) were refused as a torn base. They came on seven
  occasions, in bursts of up to nine seconds in which nearly every picture was refused; the PC used its own estimate
  for them, as it does without this project. One burst was caught on the cable (2 Dec 2026): it was the paused 3D map,
  whose motion data holds changing content that the two reads on the console see differently; every burst came while
  the game was paused or in a menu, none in play. Pictures from such a stretch that passed the check gave frame
  generation wrong motion; since 1.0.1 they count as paused ("Paused world" above). Another 323 pictures (0.13 %)
  arrived with no data before them, one at a time. One such picture was caught on the cable (2 Dec 2026): at a steady
  40 fps the console had shown a detail picture for one more refresh, and the 1.0 PC program then released the next
  game picture without data. The others were not captured; they come at multiples of 8.34 seconds, the same beat. The
  PC program of 1.0.1 keeps the pair in that case. In a 90-minute play of 1.0.1 (2 Dec 2026) 15 did in play, at four
  moments, all while the game ran below 40 pictures a second, and 75 in the three seconds of the game closing; none in
  a second at a full 40. Three times the data stopped for a second or two and came back by itself; the cause is not
  known.
- **Which picture the data belongs to** was measured on the build before this one, which sends in the same order: in
  a 96-frame capture the data belonged to its own game picture in 13 of 13 moving pairs, with no torn data picture
  and no torn game picture. That capture was not repeated with this build.
- **The 120 Hz Output setting decides.** With the console's 120 Hz Output off, this profile sends no data: the
  console outputs the Resolution that is set (1080p here) at 60 Hz and the game runs as it does without this
  project. Going from this profile to a 60 Hz profile is four changes by hand: 120 Hz Output, Resolution, the cheat
  file, and the settings file on the PC. There is no single switch yet.
- **Frame rate in heavy scenes.** With the motion data on, the game can drop below 40 fps in heavy scenes: once the
  GPU is the limit, the seven passes cost about 3 ms of every frame. In 884 seconds of play on 1 Dec with the data
  on, the game averaged 36.0 fps (median 36; 32 or lower in a tenth of the seconds). The same scenes with the data
  off were not measured, so the share of that drop that is ours is not known yet.
- **Other frame-rate patches.** A patch line that fixes the flip rate cannot run together with this profile. The
  sender cannot see such a line (code inside the game cannot read the game's code), so it watches the result instead:
  [setup.md](setup.md#40-fps-at-120-hz), "If the game slows to about 13 fps". A real stall below 16 frames a second
  for sixteen frames in a row looks the same to it: data then pauses for ten seconds, and stops for the session only
  if that happens three times with less than 30 s of normal data in between.
- **Remote Play.** On the test console, every new Remote Play session was refused for the rest of a boot once the
  unlocker had been started; a session that was already running went on. The same happened in the one boot where only
  our own optional trigger (`console/unlocker-trigger`) had been started, so the cause may lie in how such programs
  are started and not in either of them. It was not found. So an
  unlocker that loads by itself at every start of the console means no Remote Play at all. Remote Play would show
  the data pictures anyway.
- **The game's render size must stay at its default** (`res_pct=0` in the unlocker). Other sizes need a sender built
  for them; the checks keep the data off meanwhile.
- **Memory.** The sender keeps about 81 MiB of the game's own memory for the session: four 1080p pictures (two
  sets of base and detail, 9 MiB each) and 45 MiB of work buffers for the detail encoder. How much the game has
  left after that was not measured. No problem was seen in the play session above; heavy scenes have not been stress-tested for it.
- **Not built:** 40 fps with SDR output, and 40 fps shown on a 60 Hz screen.
- Host tests (`console/stub40/host_test.c`, run by its `build.py` with the address and undefined-behaviour
  sanitizers): setup refused without 120 Hz or with another flip interval, the checked cache packets, seven dispatches
  and two data flips queued before the game's flip, the header fields, the interval changes, the wait before the
  pictures are handed back, and the slow-frame watch (no trip at 25, 30 or 40 fps or on one long
  frame; a 2 s stall recovers; a held flip rate ends data at the third trip).

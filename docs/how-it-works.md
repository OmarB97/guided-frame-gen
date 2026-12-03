<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# How it works

## The idea

GTA VI renders 30 pictures a second. The console's HDMI output runs at 60 Hz, so each picture is sent twice. The second
copy carries nothing new. This project replaces it with a **data picture**: the motion and depth of a frame, packed into
grey levels.

```
 stock game, 60 Hz:    P5   P5   P6   P6   P7   P7   ...
 with the patch:       D5   P5   D6   P6   D7   P7   ...     P = game picture, D = data picture
```

A capture card on a PC receives all 60 frames a second. The patched Veyra sorts them: game pictures go on to the
screen, data pictures are decoded and handed to DLSS frame generation as the motion vectors and depth it would
otherwise have to guess.

## On the console

The code that reads the game and sends the data runs inside the game's own process and is gone when the game closes.
The patched helper that puts it there, and the optional trigger, are separate programs that run until the console is
restarted. Nothing is installed in the console's system software.

**The hook.** The game calls one function to show each finished frame. One byte of that call's target is changed so the
call enters our stub first. The stub does its work and then lets the game's call go ahead exactly as before.

**Setup, once per game session.** The stub asks the game's own memory allocator for two buffers the size of one output
picture (15 MiB at 1440p), checks that they are memory the GPU can read and write, loads the packer program, and
registers the two buffers with the video output as two extra screen buffers next to the game's own two.

**Every frame**, before the game's own flip call goes ahead:
1. A GPU compute pass (the packer) reads the game's motion buffer and depth buffer for the frame being worked on and
   writes the data picture into one of the two buffers.
2. The stub waits for that pass to finish inside the same command stream.
3. It asks the video output to show the data picture. The game's own flip follows, so each data picture is on screen
   for one refresh right before the game picture it belongs to, in the refresh the stock game would have filled with
   a repeat.

The data picture goes first for a reason. The game draws a new frame into one of its two screen buffers only after
the picture that last used it has left the screen. A data picture queued ahead of that picture left the screen
earlier still, so the stub never writes into a data picture that is still waiting or being shown. With the game
picture first, that could happen (it did, rarely at 60 Hz and often at 40 fps), and the data picture then arrived
torn or belonged to another frame.

While this runs, the game's flip rate value is changed from "every second refresh" to "every refresh". That is the only
game value the stub ever writes, and it is put back when the stub stops.

**What the stub never does:** it does not change game code other than the one hook byte, it does not write to the
game's own buffers, and it does not flip a data picture that was not written in that same frame.

## The data picture

The numbers below are for the 1440p profiles; other output sizes scale the same layout ([data-format.md](data-format.md)).

- 2560x1440, pure grey (red = green = blue), so the bytes travel in the brightness channel, which a capture card
  delivers at full resolution.
- Four quadrants of 1280x720. Each quadrant holds one byte of every sample, so one sample is four bytes: 12 bits of
  horizontal motion, 12 bits of vertical motion, 8 bits of depth.
- One sample for every second pixel of the game's 2560x1440 buffers in each direction: 1280x720 motion vectors a frame.
- Each byte is sent as one of 256 brightness levels: four codes apart in the console's 10-bit picture, three to four
  apart once it is on the cable, so a flicker of one code changes nothing. Measured on the tested capture path: 0 byte
  errors in 1.41 billion bytes.

Exact layout and the measured conventions: [data-format.md](data-format.md).

## 40 fps at 120 Hz

With the game at 40 fps on a 120 Hz output, each game frame has three refreshes instead of two. The 40 fps sender
(`console/stub40`) fills the two spare ones:

```
 40 fps game, 120 Hz:  P7   P7   P7   P8   P8   P8   ...
 with the sender:      B7   D7   P7   B8   D8   P8   ...     B = base data picture, D = detail data picture
```

The base picture is a normal data picture at 1920x1080: 960x540 motion vectors and depths. The detail picture carries,
compressed, what is missing to get one motion vector for every 1.33 pixels of the game's buffers (four times as many)
and finer motion steps. The PC uses the detail only when it can prove that it belongs to the base picture just before
it; otherwise it uses the base alone for that frame. Both belong to the game picture that follows them. Format:
[data-format.md](data-format.md).

The sender does not make the game run at 40 fps and does not switch the console to 120 Hz. The public
[fps unlocker](https://github.com/HSgod/ps5-fpsunlocker-gta6) does both. The sender only looks at the result: it asks
the console's video library for the output mode on every frame, and sets itself up only when that says 120 Hz and the
game's own flip interval is three refreshes. It carries no code of the unlocker and checks none of its bytes.

**Every game frame**, before the game's own flip call goes ahead:
1. Seven GPU compute passes are added to the game's command stream: the base packer, then gather, encode, scan, copy,
   header CRC and wire, which build the detail picture. Their programs travel compressed in the sender's state and are
   unpacked and CRC-checked once at setup.
2. Two flips are queued: the base picture, then the detail picture. The game's own flip follows them.

While data is on, the game's flip interval value is 1 instead of 3 (each picture stays up for one refresh); it is put
back to 3 when data goes off. As in the 60 Hz stub, that is the only game value written.

**Slow-frame watch.** If another patch holds the video output's flip rate fixed, every picture stays up for three
refreshes, data pictures included, and the game falls to about 13 frames a second while data is on. The sender times
its own groups. Sixteen in a row, each more than 60 ms after the one before, and it switches data off for about ten
seconds, then tries again. After the third such trip in a row it leaves data off until the game is restarted and
reports status 25. A single long frame, a pause or a stall of a second or two does not end the data.

## On the PC

The Veyra patch is in `pc/veyra-patches/` ([pc/README.md](../pc/README.md)). This is what it does.

The Veyra patch adds a **decider** in front of Veyra's frame pipeline. For every captured frame it answers one
question: is this a data picture or a game picture?

- A data picture has neutral colour, a wide spread of brightness, and nearly all of its brightness samples sitting on
  the 256 data levels (98 to 100 %). No game picture measured so far comes close (the highest was 87 %), including flat
  white screens, grey cutscenes and black-and-white screens.
- The stream alternates strictly, so once the decider has learned which half of the rhythm carries data, it keeps that
  slot. That is what makes it survive a system overlay covering the data pictures: the covered frames no longer look
  like data, but they are still on the data slot and are still not shown.
- A frame that does not look like data is never held back for more than a quarter of a second. Whatever the decider
  gets wrong, it cannot hold the screen on an old picture for longer than that. (If the capture itself stops
  delivering pictures, the screen keeps the last one until they return.)
- A picture whose data header can be read never reaches the screen, whether or not its data is in use. `enable=0`
  in the settings file only stops the use of the data. A data picture whose header cannot be read (partly covered by
  a system overlay, or scaled because the console's output resolution is wrong) is recognised only by its look and
  by the rhythm; the rare grey flashes listed in [known-limits.md](known-limits.md) are such pictures.
- At 60 Hz the reader takes format v2 at 1920x1080, 2560x1440 and 3840x2160. It is tested on encoded pictures at
  the first two sizes; no 60 Hz build in the current order has run on hardware yet.
- Slots are numbered on a grid that follows the capture timestamps. The console's clock and the capture clock differ
  by about 24 parts per million; counting slots from a fixed period made the rhythm flip once every 11.5 minutes.

Decoded data goes to DLSS frame generation as motion vectors and depth for the matching game picture. When there is no
fresh data (the patch is off, or the world is paused behind a menu and the data repeats), Veyra's own optical flow is
used as before.

DLSS frame generation also asks for the camera: its projection and how it moved since the previous picture. A capture
has no camera, so Veyra gives it a made-up one that never moves. With the game's motion and depth the camera can be
worked out: for everything that stands still in the world, how far a pixel moved depends only on its depth and on the
camera's turn and shift. The patch fits that move to about 1,600 samples of each data picture (and tracks the field of
view the same way), and hands the result to frame generation. When the fit is poor, too few samples explained, that
frame keeps the made-up camera as before. `camfit=0` in `extguide.ini` turns the fit off.

The patch also changes the scale Veyra applies to its own optical-flow vectors before it hands them to DLSS frame
generation. That change applies to every source, not only this game.

A freeze timer in the log (`[extguide-fz]`) measures how long the screen goes without a new game picture while the
picture is moving. It uses the pictures themselves, so it reads the same with the data on and off, and a game hitch
can be told from something this project causes. When the game's next picture comes two or more refreshes late, frame
generation makes no in-between pictures across that jump (they would smear); `fzskip=0` turns that off. From 1.0.1 the
pair at which the game's data comes back after pictures without it is treated the same way, and frame generation starts
over from it; the line counts those as `returns=`.

Thin objects such as wires, poles and fences are thinner than the game's motion samples: up to a quarter of the
samples along a wire one pixel wide miss it and carry the sky's motion instead, and frame generation leaves those
pieces of the wire behind. From 1.0.1, a sky sample within 2 pixels of an object takes that object's motion and depth
(`thin` in `extguide.ini`), so wires and lattices against the sky stay whole.

Screen text, such as subtitles, does not move with the scene behind it. Frame generation still moves it with the
scene and leaves torn copies of the letters in the in-between pictures. From 1.0.1, in the 40 fps mode, the PC looks for
text in the subtitle band at the bottom centre: a pixel that stays the same while the game says the scene under it
moved by a few pixels is text standing over the scene. Those pixels are taken out of the picture frame generation
works on, and the real ones are put back on the in-between pictures, through Veyra's own subtitle protection. A pixel
stays marked for 20 game pictures after it was last seen as text; a pause keeps the marks.

From 1.0.2 the same search covers the whole picture, on a thread of its own, and keeps screen items still
(`uizero=1`, set in the 40 fps settings file). Outside the subtitle band a pixel counts as a screen item only after it
was seen as one in 5 game pictures, and only on an edge or a flat spot of the picture, so plain road that barely moves
is not taken for one. Where an item is confirmed, the game's motion is set to 0 and its depth to the nearest before
frame generation reads them, so the item is not dragged along with the scene.

The heartbeat that lets the console send data runs only while this program can actually read the data pictures (the
capture format is the 10-bit one the reader knows). With any other capture format the console keeps the data off.

It also stops, for the rest of the run, when the console says the data is on but the data pictures cannot be read.
That is what a wrong output resolution looks like: the console or the capture card has scaled them. The rule that
notices it (`V2Gate` in `ExtGuideV2.h`) looks only at pictures that are colour neutral and textured and that come
exactly every second sample with a different picture in between. It holds such a picture back, never two samples in
a row and never more than 150 in a run, and after eight of them the heartbeat stops and the log says why. The count is
`sizeheld` in the `[extguide] beat=` line; it is 0 in normal use.

## Safety design

The risk this design is built around: a data picture is not something to look at. It is four grey panels in which you
can make out the scene as bands and outlines (the depth panel looks like a ghost of the picture). If the console sends data pictures to something
that shows every frame (a TV on the console's own cable, Remote Play, a second viewer), the screen flickers between the
game and those grey panels 30 times a second. So the data must only be on when something that understands it is listening.

- **Two switches.** `setup` prepares the buffers. `run` sends data. Both are single bytes that only the helper writes.
- **Heartbeat.** While the PC app is capturing, it sends the console's helper a heartbeat once a second. `run` is on
  only while heartbeats arrive. The helper switches it off three seconds after the last one, and at every helper start
  until a fresh heartbeat arrives. A crash, a hang, a closed app, a PC restart or a pulled network cable all end the
  same way: data off within three seconds.
- **Your own switch.** The `run` cheat appears in PS5Upload as "Motion data for Veyra". The cheat file ships it off;
  you switch it on once and it is remembered. Switching it off is a hard off; no heartbeat can switch it back on.
  While it is off at game start the stub sets nothing up at all: the hook runs and does nothing, and no memory is taken.
- **Order rules.** The hook can never be switched on before the code and state it jumps into are in place, and those
  cannot be removed while the hook is on.
- **Readiness checks.** Three read-only checks must hold for two seconds before `setup` goes on: the motion buffer and
  the depth buffer are 2560x1440 buffers of the expected kind, and the game's video setup has the expected values. If
  the game is in any other state, nothing is switched on.
- **Version lock.** A cheat file applies only to the game version it names, 01.002.001 or the label 01.002.002. The
  helper compares it with the version the console shows for the installed game.
- **Silent.** None of these switches shows an on-screen notice, because a notice would cover data pictures.
- **Clean stop.** Switching `setup` off unregisters and frees the buffers after a short drain. If any step of that
  fails, the stub frees nothing and reports a status code instead. In normal use `setup` simply stays on until the game
  closes; only `run` goes on and off.

On the PC side, a counter in the log watches for the one thing that must not happen: a data picture reaching the
screen. In normal play it stays at zero.

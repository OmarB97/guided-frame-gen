# How it works

## The idea

Frame generation makes extra frames between the ones a game renders. On a capture it has to work out how things moved from the finished frames alone. The game already knows the motion and the depth of everything it draws, so this project takes those out of GTA VI on the console, sends them to a PC through the HDMI cable, and a patched [Veyra](https://github.com/Likely7/Veyra-NRVideo) hands them to DLSS frame generation.

v2.0 uses the same cable for two more things. It sends the console's 4K frame instead of a 1080p one, and it sends the HUD separately from the scene.

## What goes down the cable

<p align="center"><img src="../assets/how-it-works-light.png#gh-light-mode-only" alt="For every game frame the console sends three 1080p frames: one with the game's motion, depth and the HUD, and two that carry the 4K frame without the HUD. The PC builds the 4K frame, makes the frames in between and draws the HUD last."><img src="../assets/how-it-works-dark.png#gh-dark-mode-only" alt="For every game frame the console sends three 1080p frames: one with the game's motion, depth and the HUD, and two that carry the 4K frame without the HUD. The PC builds the 4K frame, makes the frames in between and draws the HUD last."></p>

One real game frame, recorded off my capture card. The bottom row is put together from those three frames by a script, it isn't a screenshot of the PC app.

In v2.0 the game runs at 40 fps and the console outputs 1080p at 120 Hz, so every game frame gets three refreshes. Without this project the console would show the same frame three times.

```
 game alone:   F7   F7   F7   F8   F8   F8   ...
 v1.0.2:       M7   M7   F7   M8   M8   F8   ...     M = motion and depth, in two parts (its 40 fps profile)
 v2.0:         D7   A7   B7   D8   A8   B8   ...     D = data, A and B = the 4K frame
```

D is a gray 1080p frame that carries the motion, the depth and the HUD as bytes. A and B are 1080p frames that each hold one pixel out of every 2x2 block of the console's 3840x2160 frame. The two pixels sit on a diagonal, and the next game frame carries the other diagonal. So each game frame brings half of the 4K pixels and two game frames in a row bring all of them.

The exact layout is in [data-format.md](data-format.md).

## On the console

The code that reads the game and sends the data is called the sender on these pages. It runs inside the game's own process and is gone when the game closes. The helper that puts it there is the part of PS5Upload that runs on the console, with a few patches. It's a separate program and runs until the console restarts. Nothing is installed in the console's system software.

The game calls one function to show each finished frame. One byte of that call's target is changed so the call goes through the sender first.

The sender doesn't make the game run at 40 fps and doesn't switch the console to 120 Hz. The public [fps unlocker](https://github.com/HSgod/ps5-fpsunlocker-gta6) does both. The sender asks the console's video library for the output mode and sets itself up only when that says 120 Hz and the game holds each frame for three refreshes (its flip interval is 3). It carries no code of the unlocker.

For every game frame the sender adds seven GPU passes to the game's own command stream. They read what the game already has in memory.

- the motion buffer and the depth buffer, both 2560x1440
- the finished 3840x2160 frame
- the HUD as its own 3840x2160 image with transparency
- the finished scene without the HUD

From those the passes write D, A and B. Motion and depth are sampled on a 960x540 grid and packed without loss. A finer layer on top, one motion sample for every 1.33 pixels of the game's buffers, is added as far as it fits. Where the HUD covers the scene, A and B get the scene pixel from the frame without the HUD, and the HUD pixel goes into D.

While the data is on, the game's flip interval is 1 instead of 3, so each of the three frames stays up for one refresh. That's the only game value the sender writes, and it's put back when the data goes off.

## On the PC

Veyra captures the console at 1080p 119.88 Hz in 10-bit. The patch adds a few steps to its pipeline.

### Sorting the frames

D starts with a small header in its top row, so the PC knows what it is and never shows it. A header with mode 3 says the next two frames are A and B of one game frame. The PC holds A until B has arrived and then passes both on as one game frame, together with the data from D.

### Building the 4K frame

The two pixels of each 2x2 block that arrived in A and B are shown as they arrived. The other two come from the frame before. The PC tries them left in place and moved by the game's motion, keeps whichever fits the new pixels better, and corrects for how the brightness around them changed. Where something stands still, the block ends up with all four real pixels from the last two game frames.

Where the frame before can't be trusted, for example something that just came into view, the two missing pixels are filled from the four received pixels next to them, along the edge.

Color is built at 4K too, from v2.0.3 on. A and B each carry the color of one 2x2 block of the 4K frame for every group of four blocks, so half of the blocks get their color with each game frame. The other half keep the color they got one frame earlier where the image stands still, and take the mean of the colors next to them where it moves. That's one color for every 2x2 block, which is the color detail a 4K film has. The capture card only hands over one for every 4x4.

In play the 4K frame is put together from the rebuilt brightness and those colors, and Veyra's upscaler doesn't run. The pause menu, the map, the first frame after a cut and any frame that came without block colors still go through the upscaler. There the rebuilt brightness goes into the 4K frame the upscaler made, and only where the rebuild is trusted. Neither way can hold a frame back.

### Frame generation

DLSS frame generation runs at 3X, so it makes two frames between every two game frames. It gets the game's motion and depth for each game frame instead of Veyra's own motion estimate.

DLSS also asks for the camera and how it moved. A capture has no camera, so stock Veyra gives it a made-up one that never moves. With the game's motion and depth the camera can be worked out. For anything that stands still in the world, how far its pixel moved depends only on its depth and on how the camera turned and moved. The patch fits that to about 1,600 samples of every game frame and hands the result to frame generation. When the fit is poor, that frame keeps the made-up camera.

Wires, poles and fences are thinner than the motion samples, so some samples along them carry the sky's motion. A sky sample within 2 pixels of an object takes that object's motion and depth, which keeps thin things against the sky in one piece in the generated frames.

### The HUD goes on last

The PC keeps the HUD as one 3840x2160 layer and updates it from every D. The 4K rebuild, the upscaler and frame generation all work on the scene without the HUD. The layer is drawn over every output frame at the very end, with a blend rule made to match the game's own.

A generated frame gets a mix of the HUD layer from the game frame before and the current one, weighted by where the generated frame sits between them (1/3 and 2/3 at 3X). That way a turning mini-map moves as often as the scene does.

v1.0.1 and v1.0.2 had rules that looked for text and HUD items in the frame and kept frame generation from dragging them along. Those rules are off while the HUD comes as its own layer.

## Menus, the map and the pause screen

A full-screen interface is too big to send as a separate HUD next to the motion data. The console then sends no HUD data, marks the frame as "all interface" and leaves the interface in A and B. The pause menu and the full-screen map always go this way.

The PC treats those frames the way v1.0.2 treated every frame. They go through frame generation with the interface in them, and the older text and HUD rules are back on for them.

For every game frame the console counts the HUD pixels where the PC's blend would land more than 4 steps of the 10-bit scale away from the game's own finished pixel, and sends the count along. If the count for a game frame goes over the limit, or a frame is marked "all interface", the PC asks the console for frames with the HUD left in. It goes back to the HUD layer after a run of game frames at or under the limit. The settings file sets both numbers. The defaults are 6,000 pixels and 240 game frames, which is six seconds.

Behind the map and the pause menu the game's motion and depth stop changing. The PC notices and uses Veyra's own motion estimate there.

## When data is missing

Data is only used when it passes its checks. D is split into tiles, small squares of the frame, and every tile's data has its own check. The motion samples as a whole have a fingerprint too.

- If B doesn't arrive, the game frame goes on with A alone.
- If D can't be read, A and B still make one game frame, and frame generation uses Veyra's own motion estimate for it.
- If one tile's fine motion fails its check or didn't fit, that tile uses the coarser motion.
- If one tile's HUD fails its check, that tile keeps its last good HUD.

When the game's next frame comes two or more refreshes late, frame generation makes no frames across that jump.

## What keeps the data off when nobody is reading it

On a screen that shows every frame the console sends, D shows up as a flash once for every game frame. So the data is only on while something that understands it is listening.

- There are two switches, `setup` and `run`. Both are single bytes that only the helper writes.
- While the PC app is capturing and can read the data, it sends the console's helper a short message once a second, the heartbeat. `run` is on only while heartbeats arrive. The helper switches it off three seconds after the last one. A crash, a closed app, a PC restart or a pulled network cable all end with the data off within three seconds.
- The heartbeat also says which layout the PC wants. The console sends the v2.0 layout only while the PC asks for it.
- The `run` switch shows up in PS5Upload as "Motion data for Veyra". The cheat file ships it off. You switch it on once and it's remembered. Switching it off is a hard off that no heartbeat can undo.
- The hook can't be switched on before the code it jumps into is in place, and that code can't be removed while the hook is on.
- Three read-only checks must hold for two seconds before `setup` goes on. The motion buffer and the depth buffer have to be 2560x1440 buffers of the expected kind, and the game's video setup has to have the expected values. In any other state nothing is switched on.
- A cheat file only applies to the game version it names. The helper compares that with the version the console shows for the installed game.
- None of the switches shows an on-screen notice, because a notice would cover the data.

The sender also times its own frames. If another patch holds the flip rate fixed, every frame stays up for three refreshes and the game falls to about 13 fps while the data is on. Sixteen game frames in a row that each come more than 60 ms after the one before switch the data off for about ten seconds. After the third time in a row the data stays off until the game is restarted.

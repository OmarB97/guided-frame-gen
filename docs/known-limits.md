# Known limits

## What I've run it on

| | |
|---|---|
| Console | PS5 Pro, firmware 13.60 |
| Game | GTA VI 01.002.002 |
| fps unlocker | v1.21 |
| Capture card | Elgato 4K X on a 10 Gbit USB port |
| PC | Windows 11, RTX 5090 |
| Screen | 4K 120 Hz TV on the PC, in HDR |

That's the only setup it has run on.

## If your setup is different

- The base PS5, 60 Hz TVs and capture cards, a Pro at a 30 fps base and SDR screens are in v2.1, but none of them has run on a console or a screen yet. [setup-2.1.md](setup-2.1.md) has them. v1.0.2 still does 30 to 60 on a Pro.
- I haven't looked at a base PS5 at all. The console side only switches on when the game's motion and depth buffers are 2560x1440, which is what they are on my Pro.
- Game version 01.002.002 works, it's the one I play on. There's a cheat file for 01.002.001 too, but that one hasn't run on a console yet. On any other version nothing switches on and the game runs as normal. A game update with new code needs new addresses from me.
- Other firmware should be fine if PS5Upload's cheats run on it. Nothing here is knowingly tied to 13.60, I just haven't tried.
- A different capture card has to give Windows 1080p 120 Hz in P010 without touching the image. [capture-cards.md](capture-cards.md) says which cards should and shouldn't work and how to check yours in a minute.
- The graphics card has to offer frame generation at 3X in Veyra. Veyra's other frame generation modes don't use the game's data.
- It runs in HDR from the console to the TV, and HDR has to be on on the console. v2.1 can show the result on an SDR screen. That has not run on a screen yet.
- I run the fps unlocker v1.21. Newer ones, up to ViceTuner v2.2.0, should be fine with their own frame generation and LFC off: going by their source, the cheat file keeps clear of every spot they write. ViceTuner v2.1.1 changes the game's frame timing in the pause menu and on the map. The data waits while one of them is open and comes back by itself. ViceTuner v2.2.0 adds a controller shortcut that drops the game to 30 fps (L1 + R1 + D-Pad Down). Don't use it with this: going by its source, the data can switch itself off until you restart the game. I haven't run ViceTuner with this yet.

## What it costs

- It adds some input delay. The game still runs at its own frame rate underneath. The PC part, from a frame arriving at the PC to it being on screen with frame gen included, is about 38 to 45 ms, depending on how well the game holds its frame rate. The capture card adds its own delay on top of that, which I can't measure.
- The game doesn't always hold 40 fps. While driving on my setup it ran between the low 30s and 40. Sending the data costs the console a little GPU time every frame, but I haven't measured a frame rate difference from it. [setup.md](setup.md) says how to read the game's real frame rate from Veyra's log.
- Only half of the 4K pixels are new in each game frame. The other half comes from the frame before, left in place or moved along with the game's motion. Things that just came into view have no frame before, so there the missing pixels are filled in from the pixels next to them.

## Things to know

- Don't plug a TV straight into the console while the data is on. The data shows up as fast flashing, which is a seizure risk for anyone with photosensitive epilepsy. The same goes for Remote Play and anything else that shows the console's raw output. The data is off until you turn it on, and it stops within three seconds if the PC isn't listening.
- The console's Resolution has to be 1080p and has to stay there while the data is on. At any other size the PC can't read the data. Set the resolution back and restart Veyra.
- HDCP has to be off for the capture card, and some apps on the console won't run like that.
- The game's render size has to stay at its default, which is `res_pct=0` in the unlocker's settings. At another size the data stays off.
- The pause menu and the full-screen map don't use the separate HUD. They're too big to send next to the motion data, so those screens go through frame generation with the interface in the frame, like everything did in v1.0.2.
- Behind the map and the pause menu the game's motion data stops changing. The PC uses Veyra's own motion estimate there.
- World markers: in one hour of play with the final build, the icon was moved to its place in 313 of the 403 pictures that had one (78 %). An icon that isn't placed doubles or flickers on generated frames, as it did before v2.1. Placing starts again after the map or the pause menu. It is on in the 40 fps profile (`120hz`) only.
- If the capture image is lost while the data is on, for example because the console goes to rest mode, the screen keeps the last frame until the image is back.
- Don't install a Veyra update over the add-on. Veyra looks for one at every start and tells you when there is one. An update puts stock Veyra back, and stock Veyra never asks the console for the data.
- The add-on is unofficial. Veyra's author has nothing to do with it, so don't take problems with it to him.
- If the PS5Upload app says the helper is out of date, don't press "Update helper". That swaps it for the stock helper, which this project doesn't work with.
- This game version hangs on "Close Game" and ends with the console's message that there was a problem closing the game. The game still closes. `close_fix=1` in the unlocker's settings fixes that, and the settings in [setup.md](setup.md) have it on.
- On my console, new Remote Play sessions were refused for the rest of a boot once the unlocker had been started. I saw that with v1.0.2 and haven't looked at it again with v2.0.

## Other patches for the game

Other frame-rate patches can't run next to this. That means the 40 FPS and 60 FPS lines in VI-Patch and similar patch files, and PS Patch System's 120 Hz output setting. If a patch holds the game's frame timing, the game drops to about 13 fps when the data comes on. The console side sees that, switches the data off for about ten seconds and tries again, and after the third time it leaves the data off until the game is restarted. A real stall below 16 fps for sixteen frames in a row looks the same to it.

Don't run frame generation on the console itself (ps5-mvfg, LPZ-Framegen, the unlocker's own frame generation or LFC) at the same time. I haven't tried any of it next to this.

This project's code on the console sits in unused space in the game's executable, at 0x8f69310 to 0x8f694ff, 0x8f69570 to 0x8f6a7ff, 0x8f6a9c0 to 0x8f6b3ff and 0x8f6b630 to 0x8f6bfff (relative to the executable's base). A patch that writes there can't be used with it. If one already holds bytes there, the helper writes nothing, says "holds other bytes; nothing was written", and the data stays off. Two entries in the "GTA VI PS5 patches" file wrote into that space when I checked for v1.0.2, "No clothing" and "Mandy replaces Lucia". Their code goes to 0x8f69700 to 0x8f69b80, so leave those two off.

The three gaps are the fps unlocker's. Up to v1.32 it puts the 111 bytes of its 120 Hz switch at 0x8f69500. From v2.0.0 to v2.1.1, as ViceTuner, it puts up to five pieces of code at 0x8f6a800 to 0x8f6a9b7, the 120 Hz switch among them. In v2.2.0 it puts up to seven pieces at 0x8f6b400 to 0x8f6b62f instead. Keep the gaps free for it. If something else sits in its spot, it may find no other place for the 120 Hz switch, and then the game stays at 60 Hz. With its own frame generation or LFC on, ViceTuner needs more room and may take it anywhere from 0x8f69300 to 0x8f6bfff, so leave those off. The cheat file that came with v2.0 had code at 0x8f6a800 too, so that one can't be used with ViceTuner. The ones that came with v2.0.1 and v2.0.2 have code at 0x8f6b400, so they can't be used with ViceTuner v2.2.0. Whichever of the two gets there first keeps the spot: either the helper says "holds other bytes; nothing was written" and the data stays off, or ViceTuner finds no room for its 120 Hz switch and the game stays at 60 Hz. All of this is read from the unlocker's source. I haven't run ViceTuner with this yet.

## Not tried

- A base PS5
- Any firmware other than 13.60
- The 01.002.001 cheat file on a console
- Any fps unlocker newer than v1.21
- Any capture card other than the Elgato 4K X
- Any graphics card other than the RTX 5090
- A screen that isn't 4K 120 Hz
- Letting the unlocker write its own settings file on first start

If you get it going on something from this list, open an issue and tell me how it went so I can add it.

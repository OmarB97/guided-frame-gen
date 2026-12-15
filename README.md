<h1 align="center"><img src="assets/logo.svg#gh-light-mode-only" alt="Guided Frame Gen" width="460"><img src="assets/logo-dark.svg#gh-dark-mode-only" alt="Guided Frame Gen" width="460"></h1>

This takes GTA VI on a PS5 Pro from 40 fps (with the fps unlocker) to 4K 120 on your TV.

The game sends its own motion and depth data to a PC through the HDMI cable, and a patched [Veyra](https://github.com/Likely7/Veyra-NRVideo) uses that to make the extra frames. So the frames in between come from what the game is really doing instead of the PC guessing.

<p align="center"><img src="assets/motion-clip.webp" alt="Three short scenes from the game, side by side in slow motion. On the left the PC guesses the motion, and a van, a road sign and a taxi break up as they move. On the right the game's own motion data is used and they stay whole." width="100%"></p>

Slowed down about 4x. Watch the edges of the van, the road sign and the taxi.

<p align="center"><img src="assets/how-it-works-light.png#gh-light-mode-only" alt="For every game frame the console sends three 1080p frames: one with the game's motion, depth and the HUD, and two that carry the 4K frame without the HUD. The PC builds the 4K frame, makes the frames in between and draws the HUD last."><img src="assets/how-it-works-dark.png#gh-dark-mode-only" alt="For every game frame the console sends three 1080p frames: one with the game's motion, depth and the HUD, and two that carry the 4K frame without the HUD. The PC builds the 4K frame, makes the frames in between and draws the HUD last."></p>

One real game frame, recorded off my capture card. The bottom row is put together from those three frames by a script, it isn't a screenshot of the PC app.

## What you need

- A jailbroken PS5 Pro with [PS5Upload](https://github.com/phantomptr/ps5upload) and cheats already working. I'm on 13.60. Other firmware should be fine if PS5Upload's cheats run on it, I just haven't tried.
- GTA VI 01.002.001 or 01.002.002. I play on 01.002.002.
- The fps unlocker. I run [v1.21](https://github.com/HSgod/ps5-fpsunlocker-gta6/releases/tag/v1.21). Newer ones are called ViceTuner. My cheat file keeps clear of the spots in the game's code where they put theirs, up to v2.2.0 with ViceTuner's own frame generation and LFC off. I haven't run ViceTuner with this yet.
- A capture card that does 1080p 120 Hz in 10-bit HDR. I use an Elgato 4K X, and the Elgato 4K Pro lists the same mode. Got a different one? [Here's how to tell in a minute](docs/capture-cards.md).
- A Windows PC with an RTX card that does DLSS frame gen at 3X
- A 4K 120 Hz TV or monitor plugged into the PC. The console only plugs into the capture card.

## Works with

| | I ran v2.0.3 with | Their newest | On paper, Dec 10 |
|---|---|---|---|
| Veyra | 2.2.5 | v2.2.5, Dec 7 | That's the one I run. My patch is made for it. |
| fps unlocker (ViceTuner since its v2.0) | v1.21 | v2.2.0, Dec 9 | With its own frame generation and LFC off, it doesn't write where my cheat file writes. For v2.2.0 you need the cheat file from v2.0.3. With either one on, it can pick the same spot. Not run. |
| PS5Upload (the helper is built from it) | v12.6.46 | v13.1.23, Dec 10 | The ten helper patches don't apply to it. Stay on v12.6.46 for the helper. |

"I ran" is what I played v2.0.3 on. "On paper" is a script reading the other project's source on my Mac, once a day. Nothing in that column was run on a console, so it can tell you what's going to break, not what works.

## What's new in v2.0

- It's real 4K now. v1.0 sent 1080p and upscaled it on the PC. In v2.0 each game frame brings half of the console's real 4K pixels, the next one brings the other half, and the PC builds the full 4K frame from this half and the one before.
- Since v2.0.3 the color is 4K too, with one color for every 2x2 pixels like a 4K film, and the frame you play on is built without Veyra's upscaler.
- The HUD is sent separately and drawn on top at the end, so the mini-map and text stay put instead of getting dragged around with the scene.
- Fast camera pans don't get brighter anymore.
- It stays full screen when another monitor disconnects or the TV drops out for a second.
- You don't have to build the PC side yourself. Download Veyra 2.2.5 and copy my add-on over it. It's unofficial and Veyra's author has nothing to do with it. The source is there as a patch if you'd rather build it.

Everything that changed is in [CHANGES.md](CHANGES.md).

## Setup

1. Grab the helper, `ps5upload.elf`, from the release page and load it in place of the stock PS5Upload one. It's PS5Upload v12.6.46 with ten small patches to its cheat engine, already built. A newer PS5Upload app will say the helper is out of date. Don't press "Update helper", that puts the stock one back. The patches are in [`helper-patches`](helper-patches) if you'd rather build it yourself.
2. Put the fps unlocker on the console, set to 40 fps and 120 Hz.
3. Grab the cheat file for your game version from the release page and copy it to the console. Turn on "Motion data for Veyra" once, it ships turned off.
4. Download Veyra 2.2.5 and copy the add-on over it. The settings files come with the add-on, and you put your console's address in `extguide-heartbeat.cfg`. If Veyra tells you there's an update, don't install it.
5. On the Elgato 4K X, set Input range to Limited.
6. Every time you play, start the unlocker, then Veyra (1080p 119.88 Hz P010, upscaled to 4K, frame gen 3X, full screen), then the game. The data kicks in a few seconds after the game starts.

The exact commands and settings are in [docs/setup.md](docs/setup.md).

## Before you try it

- Don't plug a TV straight into the console while the data is on. The data shows up as fast flashing, which is a seizure risk for anyone with photosensitive epilepsy. The data is off until you turn it on, and it stops within three seconds if the PC isn't listening.
- HDCP has to be off for the capture card, and some apps on the console won't run like that.
- It adds some input delay. The game still runs at its own frame rate underneath. The PC part, from a frame arriving at the PC to it being on screen with frame gen included, is about 38 to 45 ms, depending on how well the game holds its frame rate, and the capture card adds its own delay on top of that, which I can't measure. I don't notice it in GTA, but if you're sensitive to input lag you should know it's there.
- I've only run this on my own setup. If you get it going on a different capture card or firmware, open an issue and tell me how it went so I can add it to the list.

The rest is in [docs/known-limits.md](docs/known-limits.md).

## New in v2.1

- World markers, the icons that hover over a place in the world, stay in one piece on generated frames while the camera turns. The console sends the game's camera along, and the PC draws each icon where it belongs on every output frame. In one hour of play with the final build on the Pro setup, the icon was moved to its place in 313 of the 403 pictures that had one (78 %). An icon that isn't placed can still double or flicker as before.
- The helper writes nothing to a game version the cheat file isn't made for.
- New modes for the base PS5, a 30 fps game, 60 Hz screens and SDR screens. These are built and tested on a Mac only. They have not run on a console or a screen yet. The [2.1 setup page](docs/setup-2.1.md) has the table and the steps.

The setup that has run on hardware is still the one on this page: a PS5 Pro at 40 fps into a 4K 120 Hz HDR screen.

## About

I'm OmarB97. I built this for my own setup and had a lot of help from AI coding assistants. The cheat files rebuild byte for byte from the source here, so you can check what you're loading.

Thanks to the people behind PS5Upload, Veyra and the fps unlocker. Credits are in [CREDITS.md](CREDITS.md).

This project is free. Tips are optional: [tip jar](https://ko-fi.com/yolomar).

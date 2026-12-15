# Setup

This is the long version of the steps on the front page. You do the install part once and the last part every time you play. Have a look at [known-limits.md](known-limits.md) before you start.

## What you need

- A jailbroken PS5 Pro with [PS5Upload](https://github.com/phantomptr/ps5upload) and its cheats already working. I'm on firmware 13.60. Other firmware should be fine if PS5Upload's cheats run on it, I just haven't tried.
- GTA VI 01.002.001 or 01.002.002. There's a cheat file for each. I play on 01.002.002, and the 01.002.001 file hasn't run on a console yet.
- The fps unlocker, [v1.21](https://github.com/HSgod/ps5-fpsunlocker-gta6/releases/tag/v1.21). I run v1.21. If yours is newer, read step 3 first.
- A capture card that gives Windows 1920x1080 at 119.88 Hz in P010 and leaves the image alone. I use an Elgato 4K X. For other cards see [capture-cards.md](capture-cards.md).
- A Windows PC with an RTX card that offers frame generation at 3X in Veyra. Mine is an RTX 5090 on Windows 11, and that's the only PC this has run on.
- A 4K 120 Hz TV or monitor plugged into the PC. The console's HDMI cable goes to the capture card and nowhere else.
- A network connection between the PC and the console. The PC has to reach the helper on port 9180.

The base PS5, 60 Hz TVs and capture cards, a 30 fps base mode for the Pro and SDR screens are in v2.1 and have not run on hardware yet: see [setup-2.1.md](setup-2.1.md). If you're on 60 Hz right now, v1.0.2 still does 30 to 60 on a Pro.

## 1. Console settings

Under Settings > Screen and Video > Video Output:

- Resolution 1080p
- 120 Hz Output Automatic
- HDR on

Under Settings > System > HDMI, turn Enable HDCP off. The capture card gets no image with it on. Some apps won't start with HDCP off, so switch it back on when you need them.

Leave Resolution at 1080p while the data is on. The PC can't read the data at any other size.

It runs in HDR from the console to the PC. For an SDR screen see [setup-2.1.md](setup-2.1.md).

## 2. The helper

The helper is the part of PS5Upload that runs on the console. This project needs its own build of it.

1. Download `ps5upload.elf` from the release page. It's PS5Upload v12.6.46 with ten small patches to its cheat engine, already built.
2. Load it in place of the stock helper, the same way you load the stock one.
3. If the PS5Upload app shows a notice that the helper is out of date, don't press "Update helper". That button swaps this helper for the app's stock one, and this project doesn't work with the stock one. The notice shows up whenever the app is newer than v12.6.46, and the current app is. The app doesn't replace the helper by itself.
4. In PS5Upload, allow network access to the helper so the PC can reach it on port 9180.

Do this before you copy the cheat file. The stock helper doesn't know the cheat file's safety switches and would turn every part of it on when the game starts, whether a PC is listening or not.

If you'd rather build the helper yourself, check out PS5Upload v12.6.46, apply the ten patches in [`helper-patches`](../helper-patches) in order with `git am`, and build it the way PS5Upload's own documentation says. Your file won't have the same checksum as mine, because the build writes its folder and time into the file. Compare the patches, not the file.

## 3. The fps unlocker

The unlocker makes the game run at 40 fps and switches the console's output to 120 Hz. I don't ship any part of it and don't change anything in it.

I run v1.21, and these steps are for v1.21. Get it from [its own release page](https://github.com/HSgod/ps5-fpsunlocker-gta6/releases/tag/v1.21), not the newest one. Later releases (v1.30 and up, called ViceTuner since v2.0.0) have their own frame generation. Leave that off with this. The notes for ViceTuner are below the steps.

1. Download the release `.elf` from its page and put it where your jailbreak looks for payloads, or keep it on the PC if you send payloads from there.
2. Before its first start, write its settings file `/data/gtavi-unlockfps/fps.txt` over FTP. Mine has these values and every other key at 0.

   ```
   fps=40
   res_pct=0
   refresh_hz=120
   output_res=0
   motion_blur=1
   close_fix=1
   daemon=1
   ```

3. Switch off every other frame-rate or 120 Hz patch for the game. In [VI-Patch](https://github.com/ZiZc3/VI-Patch) and similar patch files that's the 40 FPS and 60 FPS lines, for example "Locked 40 FPS (120 Hz)". In PS Patch System it's the 120 Hz output setting. The unlocker replaces them.

`res_pct=0` leaves the game's render size alone. The console side reads the game's motion and depth buffers at 2560x1440. With the unlocker's default of `res_pct=50` they have another size and the data stays off.

`daemon=1` keeps the unlocker loaded, so one start covers every launch of the game until the console restarts.

If the unlocker already ran since the console started, restart the console after you edit the file.

ViceTuner v2.1.1 keeps its settings in `/data/vicetuner/config.txt` and its log in `/data/vicetuner/vicetuner.log`. Going by its source, the same values go there, plus `fg=0` and `lfc=0` so its own frame generation stays off. It doesn't use `daemon` anymore and always stays loaded. If it finds no `config.txt`, it takes over an old `/data/gtavi-unlockfps/fps.txt`. The cheat file keeps clear of the spots in the game's code where ViceTuner v2.0.0 to v2.2.0 put theirs. v2.1.1 changes the game's frame timing in the pause menu and on the map. The data waits there and comes back when you play again. v2.2.0 adds a controller shortcut that drops the game to 30 fps (L1 + R1 + D-Pad Down). Don't use it with this: going by its source, the data can switch itself off until you restart the game. I haven't run ViceTuner with this yet.

I ran VI-Patch's no vignette, skip intro logos, weather fix and no depth of field next to v1.0.2. I haven't checked its other options, and I haven't gone through any of them again with v2.0.

Don't run this together with other payloads that patch the game's frame output, like the frame generation ones that run on the console itself (ps5-mvfg, LPZ-Framegen). I haven't tried any of them next to this.

I haven't tried letting the unlocker write the settings file itself on its first start and editing it afterwards.

## 4. The cheat file

1. Close the game. The helper reads cheat files when the game starts.
2. Download the cheat file for your game version from the release page, `PPSA38500_01.002.001_motiondata_1080p120-40fps-pieces2-scene-value.json` or `PPSA38500_01.002.002_motiondata_1080p120-40fps-pieces2-scene-value.json`. A file only switches on for the version it names.
3. Copy it to the console over FTP, into `/data/ps5upload/cheats/json/`. The name has to start with `PPSA38500_`. The rest of the name doesn't matter.
4. Make sure it's the only file of this project in that folder. If you still have the v1.0.2 file there, delete it. Two of them write to the same places in the game.
5. In PS5Upload, open the game's cheats and switch "Motion data for Veyra" on. It ships off. You do this once and the helper remembers it.

Leave every entry marked "leave on" as it is.

Other cheat or patch files for GTA VI can stay, as long as none of them writes into the same code area ([known-limits.md](known-limits.md) has the addresses). The fps unlocker doesn't, up to ViceTuner v2.2.0 with its own frame generation and LFC off.

If you'd rather build the cheat file from source, the steps are in [`console/stub40/README.md`](../console/stub40/README.md) and [`console/cheat-file/README.md`](../console/cheat-file/README.md). You need clang, ld.lld, objdump and llvm-mc. The build compares your result with the published hashes, and it matches byte for byte with LLVM 23.1.2.

## 5a. The PC, ready-built

1. Download Veyra 2.2.5 (the NVIDIA build) from [its own release page](https://github.com/Likely7/Veyra-NRVideo/releases) and unpack it.
2. Download `guided-frame-gen-2.1-veyra-2.2.5-addon-unofficial.zip` from this project's release page and copy its contents over the Veyra folder. Say yes to replacing files. The two settings files, `extguide.ini` and `extguide-heartbeat.cfg`, come with it and end up next to `veyra_qml_ui.exe`. Don't leave out `extguide.ini`. The 4K frame, 4K color and the separate HUD are switched on in there. If you're updating from an older add-on, take the new `extguide.ini` too.
3. Open `extguide-heartbeat.cfg` and put your console's address in place of `CONSOLE-ADDRESS`. Without this file the PC never tells the console it's listening, and the console never sends data.

Veyra looks for a new version every time it starts, and there's no setting to stop that. If it tells you one is available, don't install it. An update puts stock Veyra back.

The add-on is my build of Veyra 2.2.5 with this project's patch. It's unofficial, and Veyra's author has nothing to do with it. The patch it was built from is in [`pc/veyra-patches`](../pc/veyra-patches).

## 5b. The PC, from source

Do this instead of 5a if you want to build it yourself.

1. Check out Veyra at tag `v2.2.5` (commit `4be50a12`).
2. Apply the patch in [`pc/veyra-patches`](../pc/veyra-patches).
3. Build `veyra_qml_ui` the way Veyra's own documentation says. You need Visual Studio 2022 build tools, CMake, Ninja and Qt. For the 4K upscaler, pass the folder with the CUDA driver headers as `-DVEYRA_CUDA_DRIVER_INCLUDE_DIR`.
4. Copy the two settings files, `120hz/extguide.ini` and `extguide-heartbeat.cfg`, from [`pc/settings`](../pc/settings) in this repository next to the program and fill in the console's address, as above.

[pc/README.md](../pc/README.md) has the build steps in full and says what every setting does.

## 6. Capture card and Veyra settings

In Veyra, pick Capture card and choose your card with these settings.

- 1920 x 1080 at 119.88 Hz
- P010
- Input color set to "HDR · PQ" by hand
- Frame generation on, DLSS Frame Generation at 3X
- Frame Generation Anti-Flicker on. It's off in stock Veyra, and the fix for fast camera pans only works with it on.
- AI Super Resolution on, with Target size set to 4K (3840 x 2160). The 4K frame is only built when Veyra's upscaler is set to exactly twice the capture size. From v2.0.3 on the frame in play doesn't go through the upscaler anymore, but the pause menu, the map and the first frame after a cut still do, so it has to stay on.

Set the input color by hand because Veyra otherwise decides once, at the moment the capture connects. If the console's image was black right then, it stays in SDR and everything looks washed out until you reconnect.

Veyra goes back to its preset's frame generation multiplier when it restarts, so save 3X in your preset.

On an Elgato 4K X, also set Input range to Limited in Elgato's own software, and plug the card into a 10 Gbit USB port.

If your PC has a second monitor that runs at a different refresh rate than the TV, set Power management mode to Prefer maximum performance for `veyra_qml_ui.exe` in the NVIDIA driver's program settings. I run it that way, with a second monitor at 165 Hz next to the TV at 120 Hz. It keeps the card at one speed while Veyra is open, and on my PC that keeps the picture on the TV steady. It uses a little more power.

## Each time you play

Do these in this order.

1. Start the console, do the jailbreak and load the helper as usual.
2. Start the fps unlocker, the way your jailbreak starts any payload. Once per start of the console is enough. Its log `/data/gtavi-unlockfps/gtavi-unlockfps.log` then says `ready (Res stock, 120Hz, daemon). Waiting for GTAVI.`
3. If you used Remote Play to get this far, close it. It shows the console's raw output, data included.
4. On the PC, start Veyra, connect the capture card and go to full screen. Check that the input color still says HDR · PQ.
5. Start GTA VI. The data comes on by itself a few seconds into the game's start screens.

If you start the game without the unlocker loaded, it runs at 30 fps and 60 Hz and the data stays off. Close the game, start the unlocker and start the game again.

## Check that it works

Veyra's log is in the `logs` folder inside the Veyra folder. It gets a line tagged `[extguide]` every two seconds while data is coming in.

| Field | What it should show |
|---|---|
| `beat=true` | Veyra knows which frames are data |
| `decoded=` and `guided=` | both going up together |
| `shownDataish=` | 0. It counts data that reached the screen. |
| `pictures=` | game frames since the start. See below. |

Two more lines come once a second. On `[extguide-pieces]`, `rebuilt=` above 0 means the 4K frame is being built. On `[extguide-hud]`, `laid over=` above 0 means the HUD is coming separately.

### The game's real frame rate

A frame counter on the PC counts the generated frames too, so it doesn't show what the game is doing. Take `pictures=` from two `[extguide]` lines in a row, subtract, and divide by two. That's the game's frame rate. At a steady 40 fps it goes up by about 80 per line.

## Turning it off

- Close Veyra or stop its capture. The data stops within three seconds and the console shows the game's own image again.
- Switch "Motion data for Veyra" off in PS5Upload. The data stops and stays off until you switch it back on.
- To remove everything, close the game and delete the cheat file. The helper's record of your switches, `/data/ps5upload/cheats/state/PPSA38500.json`, stays until you delete it too. Nothing stays in the game or in the console's system software.

## If something's wrong

### The screen flickers gray

That's the data being shown. Look away and close Veyra, and the console stops sending within three seconds. Flashing like this is a seizure risk for anyone with photosensitive epilepsy. Then check that the capture really is 1920x1080 in P010 and that nothing between the console and the card rescales or converts the image.

### Nothing happens and the game looks the same as without it

Check that "Motion data for Veyra" is on, that the unlocker was started before the game, that the console's address in `extguide-heartbeat.cfg` is right and that the helper allows network access. With the unlocker's `res_pct` at anything other than 0 the data stays off too.

### The game drops to about 13 fps when the data comes on

Another patch is holding the game's frame timing. The data switches itself off after about a second and a half and comes back ten seconds later. After the third try it stays off until the game is restarted. The game is back at 40 fps as soon as the data is off. Remove the other patch and restart the game.

### The helper says "holds other bytes; nothing was written"

Another patch already uses the memory this project needs. [known-limits.md](known-limits.md) has the addresses. If you run ViceTuner with the cheat file that came with v2.0, that's the reason: get the current cheat file. If you run ViceTuner v2.2.0 with a cheat file from before v2.0.3, that's the reason too.

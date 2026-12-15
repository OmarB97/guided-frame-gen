# Changes

## v2.1

v2.1 has three parts: world markers stay in place on generated frames, the console helper no longer writes to a game version the cheat file isn't made for, and there are new modes for the base PS5, a 30 fps game, 60 Hz screens and SDR screens.

Only one setup has run on hardware: a PS5 Pro with the game at 40 fps (01.002.002), captured at 1080p 120 Hz HDR, shown on a 4K 120 Hz HDR screen at 3X. Everything else in the list below was built and passes its tests on a Mac, and has not run on a console or a real screen yet. Each part says which it is.

### World markers (ran on the Pro setup)

- A world marker is an icon that hovers over a place in the game world, with a distance under it. On generated frames it used to double or flicker while the camera turned, because the HUD layer of two game frames was blended and the icon sits at a different spot in each.
- The console now sends the game's camera with every data picture. The PC finds the icon in the HUD layer, works out the place in the world it belongs to from a few game frames, and draws the icon once, at the right spot, on every output frame.
- An icon that follows no still point in the world, alone on screen and unchanged, is slid in a straight line between its places in two game frames.
- Measured in one hour of play with the final build on the Pro setup, without a fault: icons were on screen for about 23 seconds, in 403 pictures. In 313 of them (78 %) the icon was moved to its place, in 19 of those by the straight-line rule. The build before it moved the icon in 3,759 of 4,626 such pictures (81 %) in an earlier hour. With so few icons on screen in the final hour, the gain of the straight-line rule is not measured yet.
- An icon that isn't placed can still double or flicker as before. As far as it is known, that is the first few game frames after an icon appears, and an icon that follows no still point in the world while a second icon is on screen.
- It needs about an eighth of a second after an icon appears, and it starts again after the map or the pause menu.
- It is switched on in the `120hz` profile only (`hudmarkers=1`). Set `hudmarkers=0` in `extguide.ini` to switch it off; the program reads the file again within a second. `hudworld=0` keeps the icon finder but ignores the camera.
- The fixed parts of the HUD (mini-map, text, weapon wheel) are handled as before.

### The helper (shown on a Mac, not run on a console yet)

- On a game version the cheat file isn't made for, the helper could still change one byte in the game's memory. It checked the game version before it switched anything on, but not before it switched the motion data off. It only happened if the byte in that spot already held the value the switch uses for on.
- Now it checks there too. On a version the cheat file isn't made for, or when the console can't tell it the version, the helper writes nothing to the game. That goes for the helper switching the data off and for a cheat flipped off by hand in PS5Upload: the switch is saved, and the game is left alone.
- With a cheat file that matches the game version, nothing is different.
- The helper is a new file. It's still PS5Upload v12.6.46, with ten patches now. The tenth is this fix. This fix was prepared as v2.0.4, which was never released by itself.

### New modes (built and tested on a Mac, not run on a console or a screen yet)

- A 30 fps game on the base PS5 or the Pro, without the fps unlocker: capture at 1080p 60 Hz, 1440p 60 Hz or 1080p 120 Hz.
- 60 Hz screens (frame generation at 2X) as well as 120 Hz screens (4X for a 30 fps game).
- SDR screens: the console still sends HDR in 10 bit, and the PC converts the finished picture. 8-bit capture and SDR from the console are not supported.
- The capture dialog has a Guided Frame Gen page: choose PS5 or PS5 Pro and the capture size, and it copies the matching profile to `extguide.ini` after backing the old one up.
- If the picture stops, the program holds the last good frame while it asks the helper to stop the data, and a **Restore picture** button brings the console's own picture back once the game is closed.
- There are eight cheat files now, four for each game version. Use exactly one. `docs/setup-2.1.md` has the table.
- The world-marker fix is off in the three 30 fps profiles.

### Smaller changes

- The camera is 320 bytes that the sender copies from the game's own data and sends twice behind a `CAM1` mark in the last 4,096 bytes of the data picture. The packet's room is 4,096 bytes smaller: 2,069,152 bytes instead of 2,073,248. The layout is in `docs/data-format.md`, section "The camera".
- The PC keeps more than one frame pipeline and switches between them. A pipeline that was put aside and comes back now shows the complete, current HUD on its first frame. Before, it kept the HUD it had until the console sent the whole HUD again with the next packet.
- The `120hz` profile sets `hudcheckhold=80` instead of 240. When the console's own check sends the PC back to pictures with the HUD in, the separate HUD layer now returns after two seconds of clean frames, not six. Measured in one play session on the Pro setup, in two different stretches of play: the HUD layer was off for 5.4 % of the play time with 80, against 25.7 % with 240. The two were not compared by eye on the screen. The built-in default and the three 30 fps profiles stay at 240.

### What v2.1 doesn't have

- No run on a base PS5, at 30 fps, at 60 Hz, at 1440p or on an SDR screen. If one of these is your setup, you're the first to try it: read `docs/setup-2.1.md` first, and keep the console connected to the capture card only.
- No run of the ten-patch helper on a console. Its change was shown on a Mac, with the helper's own code.
- No run with ViceTuner. The cheat files keep clear of the spots it writes, going by its source.
- The 40 fps cheat file for 01.002.001 is the 01.002.002 file with the other version label. Only the 01.002.002 one has run.

### Updating from v2.0.3

You need all three new files. With the game closed, load the new `ps5upload.elf` in place of the old one and copy the new cheat file over the old one. Copy the new add-on over your Veyra 2.2.5 folder, `extguide.ini` included. If you'd rather keep your own `extguide.ini`, add `hudmarkers=1` and set `hudcheckhold=80`.

### Going back to v2.0.3

Keep your v2.0.3 files, or get them again from the [v2.0.3 release page](https://github.com/OmarB97/guided-frame-gen/releases/tag/v2.0.3). Stop the capture and close the game. Then put back all three together: the v2.0.3 cheat file on the console, the v2.0.3 `ps5upload.elf` as the helper, and the v2.0.3 add-on copied over the Veyra folder with its `extguide.ini`. To switch off only the world-marker fix, `hudmarkers=0` is enough and nothing has to be copied.

## v2.0.3

- Color is real 4K now too. Until now only the brightness was 4K, and the color had the detail of a 1080p video. Now there's one color for every 2x2 pixels of the 4K frame, the same as a 4K film.
- The frame you play on is put together without Veyra's upscaler. Brightness and color both come in at 4K now, so in play the upscaler has nothing left to add and doesn't run. The pause menu, the map and the first frame after a cut still go through it, so leave AI Super Resolution on.
- In full screen, the Windows taskbar doesn't stay over the picture anymore.
- The new cheat files make room for ViceTuner v2.2.0. That one moved its code in the game onto a spot where the older cheat files have theirs, so the two couldn't be used together. The new ones keep clear of every spot the unlocker writes, up to v2.2.0 with its own frame generation and LFC off. I read that from its source.
- With HDR and frame generation on, the PC program puts each finished frame together in a buffer of its own and copies it to the screen in one step, and it uses four screen buffers instead of three.
- New in step 6 of the setup page: if your PC has a second monitor at a different refresh rate than the TV, set Power management mode to Prefer maximum performance for Veyra in the NVIDIA driver.
- The helper is the same file as in v2.0.2.

To update from v2.0.2 you need both new files. Copy the new cheat file over the old one while the game is closed. Copy the new add-on over your Veyra folder, `extguide.ini` included: 4K color and the frame without the upscaler are switched on in there. If you'd rather keep your own `extguide.ini`, set `piecesform=2` and add `piecesplain=1` and `presentsafe=11`. With an older cheat file the new add-on goes back to the old color by itself.

ViceTuner v2.2.0 has a new controller shortcut that drops the game to 30 fps (L1 + R1 + D-Pad Down). Don't use it with this. Going by its source, the data can switch itself off until you restart the game.

I haven't copied the add-on over a fresh Veyra 2.2.5 download yet. I haven't run ViceTuner with this yet.

## v2.0.2

Nothing new to see in this one either. The PC side moved from Veyra 2.2.4 to Veyra 2.2.5. The patch is against Veyra `v2.2.5` now, and there's a new add-on for it on the release page.

Nothing else changed. The cheat files and the helper are the same files as in v2.0.1.

If you're staying on Veyra 2.2.4, the add-on from v2.0.1 still works there. It's on the [v2.0.1 release page](https://github.com/OmarB97/guided-frame-gen/releases/tag/v2.0.1).

I play on the program that's in the new add-on, but I haven't copied the add-on over a fresh Veyra 2.2.5 download yet.

## v2.0.1

Nothing new to see in this one. It's v2.0 made to work next to the newer fps unlocker, which is called ViceTuner now.

- There are new cheat files. v2.0's had code in the same spot in the game's code as ViceTuner (v2.0.0 to v2.1.1), so the two couldn't be used together. The new ones keep clear of every spot the unlocker writes, up to v2.1.1 with its own frame generation and LFC off. I read that from its source.
- ViceTuner v2.1.1 changes the game's frame timing in the pause menu and on the map. v2.0's cheat file would have turned the data off there until the game restarts. Now the data waits and comes back by itself when you play again.
- The helper and the PC add-on are the same files as in v2.0.

If you're on v2.0, copy the new cheat file over the old one while the game is closed. Everything else stays as it is.

I haven't run ViceTuner with this yet.

## v2.0

v2.0 only covers one setup, a PS5 Pro running the game at 40 fps into a 4K 120 Hz screen on the PC.

If you use v1.0.2 at 60 Hz, stay on it for now. 60 Hz screens and capture cards, the base PS5, a 30 fps base mode for the Pro and SDR are planned for v2.1.

### What you'll notice

- It's real 4K now. v1.0.2 sent a 1080p frame and upscaled it on the PC. v2.0 sends half of the console's 4K pixels with every game frame, and the PC builds the 4K frame from those and the frame before.
- The HUD is sent separately and drawn on top at the end, so the mini-map and text stay put instead of getting dragged around with the scene.
- On the frames in between, the HUD is a blend of the one before and the one after, so the mini-map updates as often as the scene instead of 40 times a second.
- Fast camera pans don't get brighter anymore.
- Veyra stays full screen when another monitor disconnects, and goes back to full screen by itself if the TV drops out for a moment.

### What changes in your setup if you're coming from v1.0.2

- You don't build the helper anymore. A ready-built one, `ps5upload.elf`, is on the release page. It's still PS5Upload v12.6.46, with nine patches now where v1.0.2 had five, so swap the old one out.
- You don't build Veyra anymore, unless you want to. Download Veyra 2.2.4 and copy the add-on from the release page over it. It's unofficial and Veyra's author has nothing to do with it. The source is one patch against Veyra `v2.2.4` (v1.0.2 was a patch against `v2.2.2`).
- There's a new cheat file. Delete the v1.0.2 one from the console before you copy the new one, because two of them write to the same places in the game. There are files for game versions 01.002.001 and 01.002.002.
- "Motion data for Veyra" is still the one switch, and it still ships off.
- The settings files on the PC are new. `extguide.ini` and `extguide-heartbeat.cfg` come with the v2.0 add-on, so put your console's address in again.
- On an Elgato 4K X, set Input range to Limited.
- If you ran the 40 fps profile, the fps unlocker and its settings stay as they are. I'm still on v1.21 and haven't run the newer releases with this. With v2.0's cheat file, stay on v1.21: ViceTuner (v2.0.0 to v2.1.1) puts its code in the same spot in the game's code as that file.

The steps are in [docs/setup.md](docs/setup.md).

### Under the hood

- For each game frame the cable used to carry two frames of motion data and the game's 1080p frame. Now it carries one frame of data and two frames that together hold half of the 4K frame.
- The data has a new format, header version 5 with packet `EGS5`. It packs the motion and depth without loss, adds finer motion where there's room, and carries the HUD. [docs/data-format.md](docs/data-format.md) has all of it.
- The console only sends the new layout while the PC asks for it. The PC now tells the console which layout it wants, and the four new helper patches are for that.
- For every game frame the console counts the pixels where the PC's HUD would come out different from the game's own frame, and sends the count along. Over a limit, the PC asks for frames with the HUD left in until the count is back down.
- The pause menu and the full-screen map are still sent with the interface in the frame, as in v1.0.2.

### What it ran on

It ran on a PS5 Pro on firmware 13.60, GTA VI 01.002.002, fps unlocker v1.21, an Elgato 4K X and an RTX 5090. What it costs and what hasn't been tried is in [docs/known-limits.md](docs/known-limits.md).

## v1.0 to v1.0.2

Generated from this tree. First what each version changed, then one line per change: each hunk of a
patch against an upstream project, and each new file of ours.

## Versions

- **v1.0.2** (3 Dec 2026). The PC program only; the console files are the same as in v1.0. Played on 3 Dec 2026 and
  judged working well by the person playing; the figures so far cover its first 3 minutes (`pc/README.md`).
  - Screen items stand still anywhere on the screen. The screen-text search now covers the whole picture, on a
    thread of its own, and where it has confirmed a standing item (seen in 5 game pictures, on an edge or a flat
    spot) the game's motion is set to 0 and the depth to the nearest, so frame generation no longer drags the
    item along with the scene. New setting `uizero` in `extguide.ini` (0 by default; the shipped 40 fps settings
    file sets 1). The subtitle band keeps its protection either way. Tests: `pc/tests/test_ui_mask_worker.cpp`,
    `pc/tests/test_ui_zero.cpp`, and new cases in `pc/tests/test_ui_mask.cpp`.
- **v1.0.1** (2 Dec 2026). The PC program only; the console files are the same as in v1.0. Played for 90 minutes
  on 2 Dec 2026 and judged good by the person playing; no single change was checked on screen with a recording.
  - Standing still is no longer taken for a paused game. With the camera at rest (the phone out, a wardrobe
    menu), frame generation could get the game's data for one picture and its own estimate for the next, which
    showed as flicker. Now only a picture with no motion at all counts as paused. Test:
    `pc/tests/test_still_picture.cpp`.
  - A detail picture shown twice keeps its pair. At a steady 40 fps the console sometimes shows the detail picture
    for one more refresh; in the one case caught on the cable, the game picture after it then went out without
    data. Such pictures came about every 8 or 17 seconds, a single flash each. Tests: new cases in
    `pc/tests/test_forty_delivery.cpp` and the recorded trace `pc/tests/traces/detail-shown-twice.trace`. In
    a 90-minute play of v1.0.1 there were none while the game held a full 40 pictures a second.
  - Frame generation starts over where the game's data comes back. When the data returns after pictures without
    it (leaving a menu or the map), both in-between pictures of that pair came out with the previous picture
    shrunk toward one point. That pair now gets no in-between pictures and frame generation starts over from it;
    the real picture is shown on time. Measured in a replay of a recording: exactly the pairs at such a return
    change, nothing else. In a 90-minute play it started over 46 times.
    This part of the program runs on the graphics card and has no test without it; the log line `[extguide-fz]`
    counts these restarts as `returns=`.
  - A paused game is told by its depth. When the depth repeats that of the picture before exactly and little of
    the motion changed, the game's motion is not used for that picture. A pause menu opened while driving repeats
    the last motion, and text got ghost copies; the paused 3D map carries other, changing content in part of its
    motion, which is also what the bursts of pictures refused as a torn base were. Test:
    `pc/tests/test_repeated_data.cpp`. Measured in a replay of a captured pause screen: still pixels that an
    in-between picture got wrong, about 11,100 per picture before, 12 after; on real samples 35 of 35 paused
    pictures caught and 0 of 257 live ones. The log line `[extguide]`
    counts these pictures as `samedata=`.
  - Subtitles are kept out of the in-between pictures (40 fps mode). A pixel in the subtitle band that stays the
    same while the game says the scene under it moved is screen text; those pixels are taken out of the picture
    frame generation works on and the real ones are put back, through Veyra's own subtitle protection. New
    setting `textmask` in `extguide.ini` (on by default in the 40 fps mode). Measured in an offline replay of
    four captured drives with subtitles: in-between pictures with 100 or more damaged text pixels 58 before, 0
    after. Only the subtitle band. Test: `pc/tests/test_ui_mask.cpp`.
  - The camera fit can no longer lock up. A fitted camera move that put the whole scene behind the camera counted
    as a perfect fit and was kept as the start for the next picture, so the camera given to frame generation could
    freeze for the rest of a session (seen once in a play log). Such a fit is now refused and the next picture is
    fitted afresh. Test: a new case in `pc/tests/camera_test.cpp`.
  - Wires, poles and fences against the sky stay whole. A sky sample within 2 pixels of an object now takes that
    object's motion and depth, so the parts of a thin object that the game's samples miss are no longer left
    behind. Only against the sky: a wire in front of another object can still break up. New setting `thin` in
    `extguide.ini` (20 by default, 0 = off). Measured in an offline replay of captured drives. Test:
    `pc/tests/test_thin_objects.cpp`.
- **v1.0** (1 Dec 2026). First release.

## Against PS5Upload v12.6.46 (`helper-patches/`)

| Patch | What it adds | File | Old lines | New lines | Added | Removed | In |
|---|---|---|---|---|---:|---:|---|
| 0001 | cheats: "_silent" flag, no on-screen notice when such a cheat is switched | `payload/src/cheats.c` | 653,6 | 653,7 | 1 | 0 | `typedef struct {` |
| 0001 | cheats: "_silent" flag, no on-screen notice when such a cheat is switched | `payload/src/cheats.c` | 834,6 | 835,10 | 4 | 0 | `static int parse_json_file(const char *json, size_t json_len,` |
| 0001 | cheats: "_silent" flag, no on-screen notice when such a cheat is switched | `payload/src/cheats.c` | 3662,7 | 3667,8 | 2 | 1 | `int cheats_toggle(const char *title_id, int mod_index, int turn_on,` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `Makefile` | 1367,6 | 1367,12 | 6 | 0 | `test-payload: payload` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/include/cheats_daily.h` | 0,0 | 1,35 | 35 | 0 |  |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/include/cheats_session.h` | 99,6 | 99,9 | 3 | 0 | `typedef struct {` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats.c` | 28,6 | 28,7 | 1 | 0 |  |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats.c` | 654,6 | 655,8 | 2 | 0 | `typedef struct {` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats.c` | 795,6 | 798,13 | 7 | 0 | `static int parse_json_file(const char *json, size_t json_len,` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats.c` | 839,6 | 849,7 | 1 | 0 | `static int parse_json_file(const char *json, size_t json_len,` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats.c` | 1623,6 | 1634,27 | 21 | 0 | `static void game_versions_of(pid_t pid, const char *title, game_ver_t *v) {` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats.c` | 2555,6 | 2587,7 | 1 | 0 | `static int sess_list(void *ctx, const char *title, cheats_item_t *items, int max` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats.c` | 2598,6 | 2631,12 | 6 | 0 | `static int sess_apply(void *vctx, cheats_session_t *s, const cheats_item_t *it,` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats.c` | 3620,6 | 3659,9 | 3 | 0 | `int cheats_toggle(const char *title_id, int mod_index, int turn_on,` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats_session.c` | 139,7 | 139,7 | 1 | 1 | `static int applied(cheats_session_t *s, cheats_entry_t *e, int reapply, uint64_t` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/src/cheats_session.c` | 311,10 | 311,12 | 6 | 4 | `int cheats_session_pass(cheats_session_t *s, int pid, const char *title, uint64_` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/tests/cheats_daily_selftest.c` | 0,0 | 1,51 | 51 | 0 |  |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/tests/cheats_session_selftest.c` | 29,6 | 29,7 | 1 | 0 | `typedef struct {` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/tests/cheats_session_selftest.c` | 62,6 | 63,7 | 1 | 0 | `static int f_list(void *ctx, const char *title, cheats_item_t *items, int max, c` |
| 0002 | cheats: "_version_lock" for a cheat file; silent cheats stay out of launch and change notices | `payload/tests/cheats_session_selftest.c` | 767,7 | 769,38 | 31 | 0 | `static void test_sched_idle(void) {` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/include/cheats_daily.h` | 8,6 | 8,10 | 4 | 0 |  |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/include/cheats_daily.h` | 32,4 | 36,51 | 47 | 0 | `static inline int cd_version_lock_ok(const char *want, const char *content, cons` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 648,6 | 648,14 | 8 | 0 | `typedef struct {` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 657,6 | 665,16 | 10 | 0 | `typedef struct {` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 703,6 | 721,9 | 3 | 0 | `static void cheat_mod_clear(cheat_mod_t *m) {` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 710,6 | 731,7 | 1 | 0 | `static int cheat_mod_copy(cheat_mod_t *dst, const cheat_mod_t *m) {` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 719,6 | 741,16 | 10 | 0 | `static int cheat_mod_copy(cheat_mod_t *dst, const cheat_mod_t *m) {` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 791,6 | 823,66 | 60 | 0 | `static int mem_add_piece(void *ctx, const char *offset, const char *on, const ch` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 850,6 | 942,14 | 8 | 0 | `static int parse_json_file(const char *json, size_t json_len,` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 920,6 | 1020,7 | 1 | 0 | `static int parse_json_file(const char *json, size_t json_len,` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 2271,6 | 2372,63 | 57 | 0 | `static int xml_reapply_locked(pid_t pid, cheat_mod_t *mod, apply_hook_t *hk, cha` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/src/cheats.c` | 2351,6 | 2509,17 | 11 | 0 | `static int apply_mod_locked(pid_t pid, intptr_t base, cheat_mod_t *mod, int turn` |
| 0003 | cheats: "_requires", order rules between cheats (never on before what it needs, never off under a dependent) | `payload/tests/cheats_daily_selftest.c` | 39,9 | 39,46 | 37 | 0 | `static void test_version_lock(void) {` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/include/cheats.h` | 44,6 | 44,14 | 8 | 0 | `int cheats_list_mods(const char *title_id, char *buf, size_t cap,` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/include/cheats_daily.h` | 12,10 | 12,20 | 10 | 0 |  |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/include/cheats_daily.h` | 83,4 | 93,41 | 37 | 0 | `static inline int cd_need_ok(int turning_on, int read_ok, int on, int n) {` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/cheats.c` | 29,6 | 29,7 | 1 | 0 |  |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/cheats.c` | 675,6 | 676,10 | 4 | 0 | `typedef struct {` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/cheats.c` | 950,6 | 955,16 | 10 | 0 | `static int parse_json_file(const char *json, size_t json_len,` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/cheats.c` | 2697,8 | 2712,9 | 3 | 2 | `static int slots_load(const char *title) {` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/cheats.c` | 3397,6 | 3413,249 | 243 | 0 | `static void ensure_dir(const char *path) {` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/cheats.c` | 3439,6 | 3698,13 | 7 | 0 | `void cheats_init(void) {` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/cheats.c` | 3828,10 | 4094,14 | 6 | 2 | `int cheats_toggle(const char *title_id, int mod_index, int turn_on,` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/cheats.c` | 3854,7 | 4124,7 | 1 | 1 | `int cheats_toggle(const char *title_id, int mod_index, int turn_on,` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/webui_api.c` | 45,6 | 45,7 | 1 | 0 |  |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/webui_api.c` | 2409,6 | 2410,31 | 25 | 0 | `static int need_title(int fd, const char *b, size_t n, char *out, size_t cap) {` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/src/webui_api.c` | 3457,6 | 3483,7 | 1 | 0 | `static const struct {` |
| 0004 | cheats: heartbeat cheats ("latch" and "hold"), dead-man watchdog, POST /api/cheats/heartbeat | `payload/tests/cheats_daily_selftest.c` | 74,11 | 74,35 | 24 | 0 | `static void test_need_ok(void) {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/include/cheats_daily.h` | 20,7 | 20,13 | 7 | 1 |  |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/include/cheats_daily.h` | 93,6 | 99,51 | 45 | 0 | `static inline int cd_need_ok(int turning_on, int read_ok, int on, int n) {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 647,6 | 647,8 | 2 | 0 | `typedef struct {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 655,6 | 657,7 | 1 | 0 | `typedef struct {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 680,6 | 683,7 | 1 | 0 | `typedef struct {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 810,6 | 814,8 | 2 | 0 | `typedef struct {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 824,6 | 830,8 | 2 | 0 | `static int mem_add_piece(void *ctx, const char *offset, const char *on, const ch` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 864,8 | 872,11 | 4 | 1 | `static void needs_resolve(cheat_file_t *cf) {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 873,6 | 884,7 | 1 | 0 | `static void needs_resolve(cheat_file_t *cf) {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 993,13 | 1005,15 | 3 | 1 | `static int parse_json_file(const char *json, size_t json_len,` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 1021,6 | 1035,8 | 2 | 0 | `static int parse_json_file(const char *json, size_t json_len,` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 1029,6 | 1045,12 | 6 | 0 | `static int parse_json_file(const char *json, size_t json_len,` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 1633,6 | 1655,10 | 4 | 0 | `static int resolve_mod_locs(pid_t pid, intptr_t base, const cheat_mod_t *mod, ch` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 2394,6 | 2420,46 | 40 | 0 | `static int locs_all(const cheat_loc_t *l, int n, int want) {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 2412,6 | 2478,15 | 9 | 0 | `static int needs_check(pid_t pid, intptr_t base, const cheat_mod_t *mod, int tur` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 3429,6 | 3504,7 | 1 | 0 | `static struct {` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/src/cheats.c` | 3547,6 | 3623,33 | 27 | 0 | `static const char *beat_pass_locked(pid_t pid, intptr_t base, const char *title,` |
| 0005 | cheats: read-only check locations ("_ptr", "_mask"); a latch waits until its checks have held for 2 s | `payload/tests/cheats_daily_selftest.c` | 97,12 | 97,40 | 28 | 0 | `static void test_heartbeat(void) {` |

66 changes.

## Against Veyra v2.2.2 (`pc/veyra-patches/`)

| Patch | What it adds | File | Old lines | New lines | Added | Removed | In |
|---|---|---|---|---|---:|---:|---|
| 0001 |  | `CMakeLists.txt` | 351,6 | 351,9 | 3 | 0 | `target_link_libraries(veyra_runtime_probe PRIVATE veyra_gfx)` |
| 0001 |  | `CMakeLists.txt` | 565,7 | 568,7 | 1 | 1 | `if(EXISTS "${VEYRA_CUDA_DRIVER_INCLUDE_DIR}/cuda.h")` |
| 0001 |  | `CMakeLists.txt` | 1383,6 | 1386,12 | 6 | 0 | `include_directories(${FFMPEG_INCLUDE_DIRS})` |
| 0001 |  | `include/veyra/ngx/DlssFgBackend.h` | 66,6 | 66,8 | 2 | 0 | `public:` |
| 0001 |  | `include/veyra/ngx/DlssFgBackend.h` | 74,6 | 76,10 | 4 | 0 | `public:` |
| 0001 |  | `include/veyra/ngx/DlssFgBackend.h` | 123,6 | 129,7 | 1 | 0 | `private:` |
| 0001 |  | `include/veyra/pipeline/CaptureUploadFrame.h` | 1,4 | 1,7 | 3 | 0 |  |
| 0001 |  | `include/veyra/pipeline/CaptureUploadFrame.h` | 70,6 | 73,24 | 18 | 0 | `struct CaptureUploadFrame {` |
| 0001 |  | `include/veyra/pipeline/EnhanceGraph.h` | 1,4 | 1,6 | 2 | 0 |  |
| 0001 |  | `include/veyra/pipeline/EnhanceGraph.h` | 175,6 | 177,16 | 10 | 0 | `struct EnhanceGraphDesc {` |
| 0001 |  | `include/veyra/pipeline/EnhanceGraph.h` | 606,6 | 618,20 | 14 | 0 | `struct EnhanceGraphDesc {` |
| 0001 |  | `include/veyra/pipeline/EnhanceGraph.h` | 684,6 | 710,31 | 25 | 0 | `public:` |
| 0001 |  | `include/veyra/pipeline/EnhanceGraph.h` | 951,6 | 1002,34 | 28 | 0 | `public:` |
| 0001 |  | `include/veyra/pipeline/EnhanceGraph.h` | 1294,6 | 1373,7 | 1 | 0 | `private:` |
| 0001 |  | `include/veyra/pipeline/ExtGuide40.h` | 0,0 | 1,115 | 115 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuide40Align.h` | 0,0 | 1,85 | 85 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuide40Delivery.h` | 0,0 | 1,157 | 157 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideCadence.h` | 0,0 | 1,41 | 41 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideCamera.h` | 0,0 | 1,149 | 149 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideDecider.h` | 0,0 | 1,446 | 446 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideFreeze.h` | 0,0 | 1,57 | 57 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideHeartbeat.h` | 0,0 | 1,95 | 95 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideSecondSlot.h` | 0,0 | 1,493 | 493 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideSecondSlotEncodeCore.h` | 0,0 | 1,321 | 321 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideSecondSlotPacketCore.h` | 0,0 | 1,78 | 78 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideSecondSlotUpload.h` | 0,0 | 1,83 | 83 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideThin.h` | 0,0 | 1,171 | 171 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideUiMask.h` | 0,0 | 1,255 | 255 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideUiMaskUpload.h` | 0,0 | 1,57 | 57 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideUiMaskWorker.h` | 0,0 | 1,179 | 179 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideUiZero.h` | 0,0 | 1,48 | 48 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideUpload.h` | 0,0 | 1,116 | 116 | 0 |  |
| 0001 |  | `include/veyra/pipeline/ExtGuideV2.h` | 0,0 | 1,233 | 233 | 0 |  |
| 0001 |  | `include/veyra/pipeline/SubtitleHold.h` | 18,6 | 18,20 | 14 | 0 | `public:` |
| 0001 |  | `include/veyra/pipeline/SubtitleHold.h` | 36,6 | 50,9 | 3 | 0 | `public:` |
| 0001 |  | `include/veyra/pipeline/SubtitleHold.h` | 56,5 | 73,8 | 3 | 0 | `private:` |
| 0001 |  | `include/veyra/pipeline/SubtitleHoldRule.h` | 28,9 | 28,11 | 5 | 3 |  |
| 0001 |  | `shaders/ExtGuideSecondSlotDecode.hlsl` | 0,0 | 1,199 | 199 | 0 |  |
| 0001 |  | `shaders/ExtGuideSecondSlotEncode.hlsl` | 0,0 | 1,63 | 63 | 0 |  |
| 0001 |  | `shaders/ExtGuideSecondSlotEncode2.hlsl` | 0,0 | 1,66 | 66 | 0 |  |
| 0001 |  | `shaders/ExtGuideSecondSlotFinalize.hlsl` | 0,0 | 1,148 | 148 | 0 |  |
| 0001 |  | `shaders/ExtGuideSecondSlotPacket.hlsl` | 0,0 | 1,24 | 24 | 0 |  |
| 0001 |  | `shaders/ExtGuideUiZero.hlsl` | 0,0 | 1,30 | 30 | 0 |  |
| 0001 |  | `shaders/PushOverlay.hlsl` | 7,7 | 7,10 | 4 | 1 |  |
| 0001 |  | `shaders/PushOverlay.hlsl` | 23,7 | 26,10 | 4 | 1 | `cbuffer Constants : register(b0) {` |
| 0001 |  | `shaders/PushOverlay.hlsl` | 155,26 | 161,35 | 26 | 17 | `void main(uint3 id : SV_DispatchThreadID) {` |
| 0001 |  | `src/engine/EngineController.cpp` | 42,6 | 42,9 | 3 | 0 |  |
| 0001 |  | `src/engine/EngineController.cpp` | 1332,6 | 1335,13 | 7 | 0 | `void EngineController::run(HWND window,std::wstring path,PlayerOptions options,s` |
| 0001 |  | `src/engine/EngineController.cpp` | 1574,6 | 1584,18 | 12 | 0 | `void EngineController::run(HWND window,std::wstring path,PlayerOptions options,s` |
| 0001 |  | `src/engine/EngineController.cpp` | 3267,7 | 3289,106 | 100 | 1 | `void EngineController::run(HWND window,std::wstring path,PlayerOptions options,s` |
| 0001 |  | `src/engine/EngineController.cpp` | 3309,7 | 3430,7 | 1 | 1 | `void EngineController::run(HWND window,std::wstring path,PlayerOptions options,s` |
| 0001 |  | `src/engine/EngineController.cpp` | 3822,6 | 3943,9 | 3 | 0 | `void EngineController::run(HWND window,std::wstring path,PlayerOptions options,s` |
| 0001 |  | `src/ngx/DlssFgBackend.cpp` | 254,10 | 254,13 | 5 | 2 | `bool DlssFgBackend::create(ID3D12GraphicsCommandList* cmdList,NVSDK_NGX_Paramete` |
| 0001 |  | `src/ngx/DlssFgBackend.cpp` | 358,6 | 361,12 | 6 | 0 | `bool DlssFgBackend::evaluate(ID3D12GraphicsCommandList* cmdList,` |
| 0001 |  | `src/ngx/DlssFgBackend.cpp` | 400,6 | 409,22 | 16 | 0 | `bool DlssFgBackend::evaluate(ID3D12GraphicsCommandList* cmdList,` |
| 0001 |  | `src/ngx/DlssFgBackend.cpp` | 409,12 | 434,14 | 5 | 3 | `bool DlssFgBackend::evaluate(ID3D12GraphicsCommandList* cmdList,` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 770,6 | 770,11 | 5 | 0 | `bool EnhanceGraph::dispatchSlotPasses(ID3D12GraphicsCommandList* list,const std:` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 804,8 | 809,20 | 13 | 1 | `bool EnhanceGraph::initialize(const EnhanceGraphDesc& desc, const std::atomic<bo` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 909,6 | 926,18 | 12 | 0 | `bool EnhanceGraph::initialize(const EnhanceGraphDesc& desc, const std::atomic<bo` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 1061,9 | 1090,46 | 39 | 2 | `bool EnhanceGraph::initialize(const EnhanceGraphDesc& desc, const std::atomic<bo` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 1884,6 | 1950,7 | 1 | 0 | `ID3D12Resource* EnhanceGraph::hudProtectionCounters(unsigned slot) const {` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 2327,6 | 2394,7 | 1 | 0 | `bool EnhanceGraph::initNgxFeatures(const std::atomic<bool>* rdna3StartupCancel)` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 2357,6 | 2425,7 | 1 | 0 | `bool EnhanceGraph::initNgxFeatures(const std::atomic<bool>* rdna3StartupCancel)` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 2669,6 | 2738,7 | 1 | 0 | `bool EnhanceGraph::createViews()` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 4842,7 | 4912,43 | 37 | 1 | `bool EnhanceGraph::process(const AVFrame* frame, double ptsMs, bool reset, Frame` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 4861,7 | 4967,19 | 13 | 1 | `bool EnhanceGraph::process(const AVFrame* frame, double ptsMs, bool reset, Frame` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 5045,7 | 5163,8 | 2 | 1 | `bool EnhanceGraph::process(const AVFrame* frame, double ptsMs, bool reset, Frame` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 5055,6 | 5174,30 | 24 | 0 | `bool EnhanceGraph::process(const AVFrame* frame, double ptsMs, bool reset, Frame` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 5268,7 | 5411,8 | 2 | 1 | `bool EnhanceGraph::applySettings(const engine::EnhancementSettings& s){` |
| 0001 |  | `src/pipeline/EnhanceGraph.cpp` | 5695,7 | 5839,11 | 5 | 1 | `void EnhanceGraph::shutdown()` |
| 0001 |  | `src/pipeline/SubtitleHold.cpp` | 27,8 | 27,20 | 14 | 2 | `constexpr D3D12_RESOURCE_STATES kWrite = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;` |
| 0001 |  | `src/pipeline/SubtitleHold.cpp` | 64,6 | 76,27 | 21 | 0 | `bool SubtitleHold::initialize(ID3D12Device* device, uint32_t width, uint32_t hei` |
| 0001 |  | `src/pipeline/SubtitleHold.cpp` | 72,15 | 105,28 | 15 | 2 | `void SubtitleHold::createViews(ID3D12Device* device, DescriptorStager& stager, I` |
| 0001 |  | `src/pipeline/SubtitleHold.cpp` | 114,15 | 160,18 | 5 | 2 | `void SubtitleHold::createViews(ID3D12Device* device, DescriptorStager& stager, I` |
| 0001 |  | `src/pipeline/SubtitleHold.cpp` | 186,6 | 235,34 | 28 | 0 | `bool SubtitleHold::update(ID3D12GraphicsCommandList* list, StateTracker& tracker` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 9,6 | 9,9 | 3 | 0 |  |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 23,6 | 26,7 | 1 | 0 |  |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 501,7 | 505,85 | 79 | 1 | `static void commitCaptureSample(const CaptureMediaLayout& layout,const uint8_t*` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 513,10 | 595,12 | 2 | 0 | `static bool writeCaptureFrame(const CaptureMediaLayout& layout,const uint8_t* da` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 541,6 | 625,56 | 50 | 0 | `struct CaptureCardSource::Impl:ISampleGrabberCB {` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 703,7 | 837,7 | 1 | 1 | `struct CaptureCardSource::Impl:ISampleGrabberCB {` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 748,7 | 882,10 | 4 | 1 | `struct CaptureCardSource::Impl:ISampleGrabberCB {` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 757,7 | 894,7 | 1 | 1 | `struct CaptureCardSource::Impl:ISampleGrabberCB {` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 902,7 | 1039,7 | 1 | 1 | `struct CaptureCardSource::Impl:ISampleGrabberCB {` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 967,6 | 1104,65 | 59 | 0 | `struct CaptureCardSource::Impl:ISampleGrabberCB {` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 985,7 | 1181,7 | 1 | 1 | `struct CaptureCardSource::Impl:ISampleGrabberCB {` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 997,6 | 1193,7 | 1 | 0 | `struct CaptureCardSource::Impl:ISampleGrabberCB {` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 1021,6 | 1218,31 | 25 | 0 | `struct CaptureCardSource::Impl:ISampleGrabberCB {` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 2668,7 | 2890,7 | 1 | 1 | `void CaptureCardSource::closeGraph(bool stopped)noexcept{` |
| 0001 |  | `src/source/CaptureCardSource.cpp` | 2677,7 | 2899,7 | 1 | 1 | `void CaptureCardSource::closeGraph(bool stopped)noexcept{` |
| 0001 |  | `tools/extguide/main.cpp` | 0,0 | 1,278 | 278 | 0 |  |

91 changes.

## New files

Every published file that is not a patch against another project and not the licence text.

| File | Lines | What it is |
|---|---:|---|
| `README.md` | 159 | Front page. |
| `PENDING.md` | 22 | What is not done yet. |
| `CHANGES.md` | generated | Generated from this tree. |
| `CREDITS.md` | 73 | Who built what this builds on; licences. |
| `docs/data-format.md` | 239 | Documentation. |
| `docs/how-it-works.md` | 206 | Documentation. |
| `docs/known-limits.md` | 198 | Documentation. |
| `docs/profiles.json` | 194 | Documentation. |
| `docs/profiles.md` | 75 | Documentation. |
| `docs/setup.md` | 232 | Documentation. |
| `console/stub/README.md` | 96 | Console stub: source and build script. |
| `console/stub/bind.c` | 87 | Fills the descriptor table and the dispatch packets for one frame. |
| `console/stub/build.py` | 245 | Builds the packer programs and the stub, writes one starting state per profile, runs the host test, compares with the published hashes. |
| `console/stub/dcb.c` | 69 | Appends the packets to the game's command buffer the way the game itself does. |
| `console/stub/dispatch_template.py` | 44 | The 148-byte GPU packet sequence for the packer's dispatch. |
| `console/stub/entry.c` | 945 | The per-frame logic: switches, phases, guards, the data flip, the flip-rate value, stop and teardown. |
| `console/stub/hook.S` | 26 | Entry from the game's per-frame flip call. |
| `console/stub/host_test.c` | 1312 | Runs the per-frame logic against mocks on your own machine. |
| `console/stub/layout.c` | 99 | Prints the offsets of the state block's fields (used by the build and for reading status). |
| `console/stub/profile.h` | 179 | The profile block: every number that depends on output size, rhythm and data format. |
| `console/stub/setup.c` | 470 | Memory for the data pictures, the descriptor table and the packer program; the program header (see `../packer/HEADER.md`). |
| `console/stub/stub.ld` | 8 | Places the code at its address in the game. |
| `console/stub40/README.md` | 104 | 40 fps sender: source and build script. |
| `console/stub40/build.py` | 169 | Builds the GPU programs (`../packer`), the code and the starting state, runs the host test, compares with the published hashes. |
| `console/stub40/entry.c` | 343 | The whole sender: checks, setup, the flip-interval value, the seven GPU passes and two data flips queued before each game flip, the slow-frame watch, stop. |
| `console/stub40/host_test.c` | 396 | Runs the sender's logic against mocks on your own machine. |
| `console/stub40/layout.c` | 18 | Prints the offsets of the state's fields (used by the build and for reading status). |
| `console/stub40/stub.ld` | 8 | Places the code at its address in the game. |
| `console/packer/ExtGuideSecondSlotEncodeCore.h` | 323 | The tile encoder in plain C, shared with the PC side, which compiles the same file as HLSL for its GPU tests. |
| `console/packer/ExtGuideSecondSlotPacketCore.h` | 80 | The packet assembly in plain C, shared with the PC side in the same way. |
| `console/packer/HEADER.md` | 32 | About the 304-byte program header, which is not in this repo. |
| `console/packer/README.md` | 56 | GPU packer programs, references and simulators. |
| `console/packer/build.py` | 134 | Assembles both programs with llvm-mc, checks their disassembly and hashes, and derives the SDR program from `packer_cs_v2.s`. |
| `console/packer/build_slot2_blob.py` | 54 | Puts `packer_cs_v2.bin` and the six entries into one compressed bundle for the 40 fps sender's state. |
| `console/packer/build_slot2_native.py` | 115 | Compiles the four `.cl` files for the console GPU and cuts out the six entries as flat code; checks that each stands alone. |
| `console/packer/lz4_optimal.py` | 71 | The compressor for that bundle (LZ4 block format, own code) and a Python copy of the sender's unpacker. |
| `console/packer/pack.py` | 84 | Bit-exact reference for format v1 packing and unpacking. |
| `console/packer/pack2.py` | 244 | Reference for format v2: any size, header, frame counter, level ramp, the 6-bit layout; also makes test streams for the PC side. |
| `console/packer/packer_cs.s` | 75 | The first program (372 bytes, 63 instructions): fixed 2560x1440, format v1. |
| `console/packer/packer_cs_v2.s` | 160 | The program the stub loads (840 bytes). |
| `console/packer/sim_packer_cs.py` | 518 | Runs the first program's assembled bytes, instruction by instruction, over four whole synthetic frames and compares with `pack.py`. |
| `console/packer/sim_packer_cs_v2.py` | 289 | The same for the new program and the SDR program against `pack2.py` (1440p v1 and v2, 1080p, 4K, the 6-bit layout, SDR), and checks that Standard equals the first program. |
| `console/packer/slot2_decompress.h` | 21 | The unpacker the sender runs at setup. |
| `console/packer/slot2_encode.cl` | 48 | Compresses one tile per thread group into its record (Rice codes, check word). |
| `console/packer/slot2_gather.cl` | 91 | 40 fps profile, detail picture: reads the game's motion and depth at four sites per base cell and writes each 8 x 8 cell tile's differences from the base picture. |
| `console/packer/slot2_packet.cl` | 20 | Three entries that assemble the packet: scan (lengths, and which tiles to leave out if they do not all fit), copy, header CRC. |
| `console/packer/slot2_sync64.h` | 42 | Sums, minimum and prefix sums across the 64 threads of a group. |
| `console/packer/slot2_wire.cl` | 17 | Writes the detail picture: header, level ramp and the packet, one byte per pixel. |
| `console/profiles/README.md` | 37 | Profile numbers. |
| `console/profiles/profile_data.py` | 300 | The numbers of every profile, and the checks a profile block must pass. |
| `console/profiles/profile_status.json` | 53 | What has run on a console, per profile. |
| `console/cheat-file/README.md` | 43 | Builder for the PS5Upload cheat files. |
| `console/cheat-file/build_cheat_file.py` | 279 | Builder for the PS5Upload cheat files. |
| `helper-patches/README.md` | 25 | Changes to PS5Upload (GPL-3.0-or-later), as patches on v12.6.46. |
| `pc/README.md` | 217 |  |
| `pc/reference/include/veyra/pipeline/ExtGuideSecondSlot.h` | 493 | Reference codec for the data pictures. |
| `pc/settings/40fps/extguide.ini` | 7 |  |
| `pc/settings/60hz/extguide.ini` | 7 |  |
| `pc/settings/README.md` | 28 |  |
| `pc/settings/extguide-heartbeat.cfg` | 4 |  |
| `pc/tests/README.md` | 228 | Offline tests for the PC side. |
| `pc/tests/camera_test.cpp` | 78 | Offline tests for the PC side. |
| `pc/tests/decider_test.cpp` | 77 | Offline tests for the PC side. |
| `pc/tests/feat_dump.cpp` | 25 | Offline tests for the PC side. |
| `pc/tests/freeze_test.cpp` | 60 | Offline tests for the PC side. |
| `pc/tests/kernel_emulator/cl_prelude.h` | 27 | Offline tests for the PC side. |
| `pc/tests/kernel_emulator/emu_main.cpp` | 159 | Offline tests for the PC side. |
| `pc/tests/kernel_emulator/emu_runtime.h` | 50 | Offline tests for the PC side. |
| `pc/tests/kernel_emulator/fiber_arm64.S` | 39 | Offline tests for the PC side. |
| `pc/tests/kernel_emulator/prep_kernels.py` | 37 | Offline tests for the PC side. |
| `pc/tests/kernel_emulator/run_kernel_emulator.py` | 60 | Offline tests for the PC side. |
| `pc/tests/mkscaled.py` | 41 | Offline tests for the PC side. |
| `pc/tests/rec_test.cpp` | 23 | Offline tests for the PC side. |
| `pc/tests/receiver_test_crt.h` | 12 | Offline tests for the PC side. |
| `pc/tests/run_receiver_tests.py` | 247 | Offline tests for the PC side. |
| `pc/tests/sizerule_test.cpp` | 54 | Offline tests for the PC side. |
| `pc/tests/synth_static.py` | 38 | Offline tests for the PC side. |
| `pc/tests/test_cadence.cpp` | 31 | Offline tests for the PC side. |
| `pc/tests/test_forty.cpp` | 79 | Offline tests for the PC side. |
| `pc/tests/test_forty_align.cpp` | 73 | Offline tests for the PC side. |
| `pc/tests/test_forty_delivery.cpp` | 142 | Offline tests for the PC side. |
| `pc/tests/test_forty_trace.cpp` | 115 | Offline tests for the PC side. |
| `pc/tests/test_hidden_data.cpp` | 104 | Offline tests for the PC side. |
| `pc/tests/test_repeated_data.cpp` | 108 | Offline tests for the PC side. |
| `pc/tests/test_second_slot.cpp` | 65 | Offline tests for the PC side. |
| `pc/tests/test_sixty_p010.cpp` | 130 | Offline tests for the PC side. |
| `pc/tests/test_sixty_pairing.cpp` | 57 | Offline tests for the PC side. |
| `pc/tests/test_still_picture.cpp` | 85 | Offline tests for the PC side. |
| `pc/tests/test_thin_objects.cpp` | 314 | Offline tests for the PC side. |
| `pc/tests/test_ui_mask.cpp` | 373 | Offline tests for the PC side. |
| `pc/tests/test_ui_mask_worker.cpp` | 283 | Offline tests for the PC side. |
| `pc/tests/test_ui_zero.cpp` | 134 | Offline tests for the PC side. |
| `pc/tests/test_zero_channels.cpp` | 11 | Offline tests for the PC side. |
| `pc/tests/traces/detail-shown-twice.trace` | 156 | Offline tests for the PC side. |
| `pc/tests/traces/oversize-camera.trace` | 244 | Offline tests for the PC side. |
| `pc/tests/traces/oversize-driving.trace` | 244 | Offline tests for the PC side. |
| `pc/tests/traces/physical-data-first.headers` | 96 | Offline tests for the PC side. |
| `pc/tests/traces/physical-data-first.trace` | 101 | Offline tests for the PC side. |
| `pc/tests/traces/reordered-real-pictures.trace` | 101 | Offline tests for the PC side. |
| `pc/tests/traces/stale-base-burst.trace` | 100 | Offline tests for the PC side. |
| `pc/tests/v2_test.cpp` | 61 | Offline tests for the PC side. |
| `pc/tests/v2rules_test.cpp` | 57 | Offline tests for the PC side. |
| `pc/tools/capture_trace.cpp` | 97 | PC-side tools. |
| `pc/tools/portable/intrin.h` | 5 | PC-side tools. |
| `tools/make_profiles.py` | 166 | Tools: data picture viewer and profile tables. |
| `tools/view_data_picture.py` | 144 | Tools: data picture viewer and profile tables. |
| `.gitignore` | 8 | Keeps build outputs out of git. |
| `.github/FUNDING.yml` | 3 | Sponsor button: the tip jar account. |
| `assets/logo-dark.svg` | 33 | The project logo, our own drawing. |
| `assets/logo.svg` | 30 | The project logo, our own drawing. |
| `console/unlocker-trigger/.gitignore` | 2 |  |
| `console/unlocker-trigger/Makefile` | 28 |  |
| `console/unlocker-trigger/README.md` | 66 |  |
| `console/unlocker-trigger/gtavi-unlocker-trigger.c` | 444 | The payload: process list, the setting, the loader request, the log. |
| `console/unlocker-trigger/host_test.c` | 248 | Tests of the rules. |
| `console/unlocker-trigger/trigger_core.c` | 124 |  |
| `console/unlocker-trigger/trigger_core.h` | 81 |  |

<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Credits

## Projects this builds on

| Project | Author | Used for | Licence | In this repo |
|---|---|---|---|---|
| [PS5Upload](https://github.com/phantomptr/ps5upload) | phantomptr | The helper on the console and its cheat engine, which installs and switches the stub. | GPL-3.0-or-later | Five patches on tag v12.6.46 in `helper-patches/`. No other PS5Upload code. |
| [Veyra](https://github.com/Likely7/Veyra-NRVideo) | Likely7 | Capture, DLSS frame generation and display on the PC. | GPL-3.0 (Veyra states no "or later") | One patch on release v2.2.2 (commit 52481824): `pc/veyra-patches/`. |
| [VI-Patch](https://github.com/ZiZc3/VI-Patch) | ZiZc3 | GTA VI patches we run alongside this one (no vignette, skip intro logos, weather fix, no depth of field). | No licence file found | Nothing. Get them from the author. |
| [GTA VI PS5 patches](https://github.com/Eizovoid/gta-vi-ps5-patches) | Eizovoid | The "Close Game error fix" we run alongside this one. | No licence file found | Nothing. Get it from the author. |
| Close-game fix | Found by Eizovoid; applied in this form by HSgod's fps unlocker | **Three of our 60 Hz cheat files carry it:** seven bytes of game code at one place are replaced so that the game skips a save-data probe on its way out and closes without hanging. The seven new bytes are the same as theirs; we worked them out again and checked them against game version 01.002.001. | No licence file found in either repository | The idea, the place and those seven bytes. No file or line of theirs. |
| Locked 60 and 40 FPS patch lines | Criminal | The frame-rate lines that ps5-mvfg and VI-Patch carry. The first 40 fps tests ran on the "Locked 40 FPS (120 Hz)" line; the 40 fps profile no longer uses it. | Unknown | Nothing. |
| [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) | Swordpdf | Source of the "Locked 40 FPS (120 Hz)" and "PSSR off" lines used in the first 40 fps tests; a frame generation project we compare against. | GPL-3.0-or-later | Nothing. |
| [PS Patch System](https://github.com/illusionyy/ps-patch-system) | illusionyy | 120 Hz video output (`apply_120hz_videoout`): how the first 40 fps tests got 120 Hz, and the method the fps unlocker's own 120 Hz switch is based on (its README says so). The 40 fps profile no longer needs it. | Has its own LICENSE file | Nothing. Get it from the author. |
| [ps5-fpsunlocker-gta6](https://github.com/HSgod/ps5-fpsunlocker-gta6) | HSgod | **The 40 fps profile runs on it:** it gives the game 40 fps and switches the console to 120 Hz. You run it as its author publishes it, next to our file (`docs/setup.md`). HSgod is also a co-author of frame-rate lines in VI-Patch. | GPL-3.0-only, as stated in its source | Nothing: no code, no patch bytes, and our files check none of its bytes. Get it from the author. |
| [kstuff-lite](https://github.com/EchoStretch/kstuff-lite) | EchoStretch and contributors | Part of the jailbreak on the test console. | | Nothing. |
| [HyperHEN](https://github.com/Michele-M-Media/HYPERHEN) | Michele-M-Media and contributors | The jailbreak on the test console. | | Nothing. |
| [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) | ps5-payload-dev | Builds the PS5Upload helper and the optional unlocker trigger. | | Nothing. |
| [LLVM](https://llvm.org) | LLVM project | clang, ld.lld and llvm-mc build the stub and the packer. | Apache-2.0 with LLVM exception | Nothing. |
| DLSS frame generation | NVIDIA | The frame generation itself, through Veyra. | NVIDIA SDK licences | Nothing. |

Where no licence was found, this repo only links to the work and copies none of it. Veyra's own dependencies (NVIDIA
DLSS, Optical Flow and RTX Video SDKs, Qt, FFmpeg) have their own terms and are listed in Veyra's
[third-party notices](https://github.com/Likely7/Veyra-NRVideo/blob/52481824847b6ad20c9872af1fa3575ff8b74141/THIRD_PARTY_NOTICES.md).
None of their files are in this repo; get them from their providers.

Thank you to all of them. If your work is used here and not named, tell us and we will fix it.

## How this was made

Built by one person with a lot of help from AI coding assistants (Claude and Codex). Everything this project lists as run was run on real hardware.

## Licence of this repo

| Part | Licence |
|---|---|
| Our own files (`console/`, `pc/` except the patch, `tools/`, `docs/`) | GPL-3.0-or-later. Copyright 2026 quietsilicon. Each file says so in its first lines. |
| `helper-patches/` (changes to PS5Upload) | GPL-3.0-or-later, as PS5Upload. |
| `pc/veyra-patches/` (changes to Veyra) and `pc/reference/` (one file of the patched Veyra) | GPL-3.0, as Veyra. Not "or later". |

The logo in `assets/` is our own drawing: Copyright 2026 quietsilicon, GPL-3.0-or-later like our other files.

The full licence text is in [LICENSE](LICENSE).

Grand Theft Auto VI, PlayStation, Veyra and NVIDIA are named to say what this works with. Game footage and publisher
assets belong to their owners.

## What this project adds

- Sending a game's own motion vectors and depth out of a console over HDMI in the refreshes a 30 fps game leaves
  unused, and the data picture format for it.
- The stub that does it inside GTA VI, and the GPU packer program.
- The same at 40 fps on a 120 Hz output with two data pictures per game frame: a base picture and a compressed
  detail picture, encoded on the console's GPU.
- The helper rules that keep it safe: heartbeat-held cheats with a dead-man timer, order rules between cheats,
  read-only readiness checks, version lock, silent cheats.
- On the PC (with the Veyra patch): telling data pictures from game pictures on a live capture, feeding external
  motion and depth to DLSS frame generation, and a change to the optical-flow scale.

## What is not here

No game files or assets, no system files, no keys, no jailbreak payloads, no game installation or dumping tools, no
NVIDIA or Qt files. No patch lines of other authors, with one exception that is credited above: the seven-byte
close-game fix in three 60 Hz cheat files has the same bytes as the fix found by Eizovoid and applied by HSgod's fps
unlocker. Game addresses, the values written to them and the values the
read-only checks expect are the game-specific content. The checks expect values the game keeps in memory (buffer
sizes, screen count, HDR format, frame time, flip interval), never code bytes. Bytes of the game's program that
the cheat files do hold: the original value of the one hook byte, and in those three files the seven original bytes
at the close fix. The helper compares them before it writes and puts them back when the entry is switched off. Two words of the GPU dispatch packet are copied from the running
game at setup; no file here holds them. One checksum of game data remains: the CRC-32 of the game's
304-byte shader header, which the stub compares before it uses its copy.

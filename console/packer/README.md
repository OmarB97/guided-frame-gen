<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 OmarB97 -->
# Packer

The GPU compute program that reads the game's motion and depth buffers and writes the data picture.

| File | What it is |
|---|---|
| `packer_cs_v2.s` | The program the stub loads (840 bytes). Sample scale, grid, layout and header come from the stub's profile, so one program serves every 60 Hz profile. |
| `pack.py` | Bit-exact reference for format v1 packing and unpacking. Run it for a round-trip check. |
| `pack2.py` | Reference for format v2: any size, header, frame counter, level ramp, the 6-bit layout; also makes test streams for the PC side. |
| `build.py` | Assembles `packer_cs_v2.s` and `pieces_pick2_cs.s` with llvm-mc, checks their disassembly and the published hash of the first, and derives two programs from `packer_cs_v2.s`: the SDR program and the one without the six-bit form. It reads no game file. |
| `sim_machine.py` | The machine model the simulators in this folder share. A simulator runs the disassembly of an assembled program, instruction by instruction, over every wave of a whole dispatch; an instruction the model does not know stops the run. It has no program of its own. Needs numpy. |
| `sim_packer_cs_v2.py` | Runs the assembled bytes of the loaded program and of the SDR program over whole synthetic frames and compares every output code with `pack2.py` (1440p v1 and v2, 1080p, 4K, the 6-bit layout, SDR). Needs numpy. |
| `HEADER.md` | About the 304-byte program header, which is not in this repo. |
| `slot2_gather.cl` | 40 fps profile, detail picture: reads the game's motion and depth at four sites per base cell and writes each 8 x 8 cell tile's differences from the base picture. |
| `slot2_encode.cl` | Compresses one tile per thread group into its record (Rice codes, check word). Uses `ExtGuideSecondSlotEncodeCore.h`. |
| `slot2_packet.cl` | Three entries that assemble the packet: scan (lengths, and which tiles to leave out if they do not all fit), copy, header CRC. Uses `ExtGuideSecondSlotPacketCore.h`. |
| `slot2_wire.cl` | Writes the detail picture: header, level ramp and the packet, one byte per pixel. |
| `slot2_sync64.h` | Sums, minimum and prefix sums across the 64 threads of a group. |
| `ExtGuideSecondSlotEncodeCore.h` | The tile encoder in plain C, shared with the PC side, which compiles the same file as HLSL for its GPU tests. |
| `ExtGuideSecondSlotPacketCore.h` | The packet assembly in plain C, shared with the PC side in the same way. |
| `build_slot2_native.py` | Compiles the five `.cl` files for the console GPU and cuts out the seven entries as flat code; checks that each stands alone. |
| `build_slot2_blob.py` | Puts nine programs into one compressed bundle for the 40 fps sender's state: the base data program (`packer_cs_v2_8bit.bin`), the six entries the data pictures need, `pieces_pick2_cs.bin` and, last, the entry of `slot2_pick.cl`. |
| `slot2_unlzma.h` | The unpacker the sender runs at setup, for the bundle packed as a raw LZMA stream (lc 0, lp 2, pb 2, dictionary 65,536; packed with Python's `lzma`, which also unpacks it again as a check). Own code. It reads nothing outside the bundle, writes nothing outside its output and the 4,919 16-bit words of tables the caller hands it, refuses a stream that does not start with a zero byte, a copy from before the start and a length past the end, and stops after as many steps as bytes asked for. `../stub40/host_test.c` runs it on the bundle cut short at every length, with one bit changed in every byte, and on 2,000 random streams. |
| `sim_packer_8bit.py` | The base data program the 40 fps sender loads, which is the full program without its six-bit form (`out/packer_cs_v2_8bit.bin`, made by `build.py` from `packer_cs_v2.s` by exact substitution; `python3 build.py --explain-8bit` lists every removed instruction with the reason nothing can see it) against the full program, whole data pictures bit for bit for the 40 fps profile, with two deliberate breakages that must be caught. Needs numpy. |
| `pieces_pick2_cs.s` | The pieces program: writes a 1920x1080 picture in which every pixel is a weighted mix of the 2x2 block of a 3840x2160 source picture under it (colour form 0), or the brightness of that mix with the colour of the plain mean of the four (colour form 1: `out = mean + Y(mix - mean)` with the BT.2020 weights 4304, 11108, 972 of 16384, in whole numbers, rounded once; a pixel for which that leaves 0..1023 gets the mix). The four source pixels are kept, so that the same pass can write a second picture with the four weights in the opposite order (a pick of pixel k becomes a pick of pixel 3 - k) to a second output; bit 1 of the form word asks for it. 468 bytes. `build.py` assembles it (its branches are resolved through an object file and checked); `build_slot2_blob.py` puts it into the bundle. |
| `sim_pick_model.py` | The machine model for that program (`sim_machine.py` with the instructions it adds) and its references in plain numpy: the mix formula (plain mean, picks, soft weights, extremes, rounding) and colour form 1 in whole numbers. `sim_pieces_pick2_cs.py` runs them. Needs numpy. |
| `sim_pieces_pick2_cs.py` | Runs that program's assembled bytes, instruction by instruction, branches included, on synthetic pictures. One picture (form word 0 and 1): texel for texel against the reference, and for colour form 1 against its conditions worked out in real numbers (brightness of what is sent within half a code of the mix's, colour within one code of the mean's wherever the candidate was in range, the mix itself elsewhere). Two pictures (2 and 3): against the references for the weights as given and in the opposite order. A second output that is read without being asked for stops the run; one deliberate fault must be caught. Needs numpy. |
| `slot2_pick.cl` | The pieces pass for the switch values 11 to 18, compiled from C: the arithmetic of `pieces_pick2_cs.s` for two pictures, with the pixels under the game's HUD taken from the game's picture without the HUD. With colour form 2 (15 to 18) the four threads of a group take one block's sum from the thread that holds it, with a permute and two waits and no memory. |
| `check_waits.py` | Reads a compiler listing and prints every place where the GPU needs a wait between a shared-memory instruction, a branch and a picture or memory instruction and has none. Run it over every listing after any change to a `.cl` file. |
| `hud_ref.py` | Reference for the HUD records in the packet, in plain Python; `python3 hud_ref.py test` runs its own checks. |

The SDR program (`out/packer_cs_v2_sdr.bin`) is made by `build.py` from `packer_cs_v2.s` by replacing the 16
instructions that turn a byte into an output level: an HDR profile writes each byte as the 10-bit code `4 * byte`, an
SDR profile as the 8-bit code `byte`. It has the same size, so it fits the same place in the stub's state.

```
python3 build.py
python3 sim_packer_cs_v2.py          # --smoke for a quick run on small frames
python3 pack.py
python3 pack2.py
```

`llvm-mc` is taken from your PATH; set `LLVM_MC` to use another one. The published program hashes:
`packer_cs_v2.bin` `077e2d50...`, `packer_cs_v2_sdr.bin` `cb92b784...`.

For the 40 fps profile (`../stub40/build.py` runs these for you; they also need `clang`, or `CLANG`):

```
python3 build_slot2_native.py        # the entries as flat GPU code
python3 build_slot2_blob.py          # bundle: 18,248 bytes, 9,085 compressed, CRC-32 0x817d1e7b
```

Those numbers are from LLVM 23.1.2. The detail-picture format is in `../../docs/data-format.md`.

What ran on a console: the new program with the format v1 numbers and with standard-v2 at 2560x1440 (standard-v2 is
the profile in use since 28 Nov 2026; format v1 is no longer built as a profile), the SDR program with standard-v2-sdr
in one trial, an earlier form of the six slot2 entries (without the coarse layer and the HUD records) with the 40 fps
sender on 30 Nov 2026, and the new program with the 1080p60 numbers at 1920x1080 on 1 Dec 2026. The simulator also
covers 1080p, 4K and the 6-bit layout; those prove the program's arithmetic on synthetic frames, not a console
profile.

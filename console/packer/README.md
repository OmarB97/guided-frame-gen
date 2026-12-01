<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Packer

The GPU compute program that reads the game's motion and depth buffers and writes the data picture.

| File | What it is |
|---|---|
| `packer_cs_v2.s` | The program the stub loads (840 bytes). Sample scale, grid, layout and header come from the stub's profile, so one program serves every 60 Hz profile. |
| `packer_cs.s` | The first program (372 bytes, 63 instructions): fixed 2560x1440, format v1. Kept as the regression reference: the new program must give the same picture for the Standard profile. |
| `pack.py` | Bit-exact reference for format v1 packing and unpacking. Run it for a round-trip check. |
| `pack2.py` | Reference for format v2: any size, header, frame counter, level ramp, the 6-bit layout; also makes test streams for the PC side. |
| `build.py` | Assembles both programs with llvm-mc, checks their disassembly and hashes, and derives the SDR program from `packer_cs_v2.s`. It reads no game file. |
| `sim_packer_cs.py` | Runs the first program's assembled bytes, instruction by instruction, over four whole synthetic frames and compares with `pack.py`. |
| `sim_packer_cs_v2.py` | The same for the new program and the SDR program against `pack2.py` (1440p v1 and v2, 1080p, 4K, the 6-bit layout, SDR), and checks that Standard equals the first program. Needs numpy. |
| `HEADER.md` | About the 304-byte program header, which is not in this repo. |
| `slot2_gather.cl` | 40 fps profile, detail picture: reads the game's motion and depth at four sites per base cell and writes each 8 x 8 cell tile's differences from the base picture. |
| `slot2_encode.cl` | Compresses one tile per thread group into its record (Rice codes, check word). Uses `ExtGuideSecondSlotEncodeCore.h`. |
| `slot2_packet.cl` | Three entries that assemble the packet: scan (lengths, and which tiles to leave out if they do not all fit), copy, header CRC. Uses `ExtGuideSecondSlotPacketCore.h`. |
| `slot2_wire.cl` | Writes the detail picture: header, level ramp and the packet, one byte per pixel. |
| `slot2_sync64.h` | Sums, minimum and prefix sums across the 64 threads of a group. |
| `ExtGuideSecondSlotEncodeCore.h` | The tile encoder in plain C, shared with the PC side, which compiles the same file as HLSL for its GPU tests. |
| `ExtGuideSecondSlotPacketCore.h` | The packet assembly in plain C, shared with the PC side in the same way. |
| `build_slot2_native.py` | Compiles the four `.cl` files for the console GPU and cuts out the six entries as flat code; checks that each stands alone. |
| `build_slot2_blob.py` | Puts `packer_cs_v2.bin` and the six entries into one compressed bundle for the 40 fps sender's state. |
| `lz4_optimal.py` | The compressor for that bundle (LZ4 block format, own code) and a Python copy of the sender's unpacker. |
| `slot2_decompress.h` | The unpacker the sender runs at setup. |

The SDR program (`out/packer_cs_v2_sdr.bin`) is made by `build.py` from `packer_cs_v2.s` by replacing the 16
instructions that turn a byte into an output level: an HDR profile writes each byte as the 10-bit code `4 * byte`, an
SDR profile as the 8-bit code `byte`. It has the same size, so it fits the same place in the stub's state.

```
python3 build.py
python3 sim_packer_cs.py
python3 sim_packer_cs_v2.py          # --smoke for a quick run on small frames
python3 pack.py
python3 pack2.py
```

`llvm-mc` is taken from your PATH; set `LLVM_MC` to use another one. The published program hashes:
`packer_cs.bin` `2dc8586f...`, `packer_cs_v2.bin` `077e2d50...`, `packer_cs_v2_sdr.bin` `cb92b784...`.

For the 40 fps profile (`../stub40/build.py` runs these for you; they also need `clang`, or `CLANG`):

```
python3 build_slot2_native.py        # six entries, 11,740 bytes of GPU code in all
python3 build_slot2_blob.py          # bundle: 13,636 bytes, 9,491 compressed, CRC-32 0x6bb9238a
```

Those numbers are from LLVM 23.1.2. The detail-picture format is in `../../docs/data-format.md`.

What ran on a console: the new program with the format v1 numbers and with standard-v2 at 2560x1440 (standard-v2 is the
profile in use since 28 Nov 2026; format v1 is no longer built as a profile), the SDR program with standard-v2-sdr in one trial, the six slot2 entries in this form with the 40 fps
sender on 30 Nov 2026, and the new program with the 1080p60 numbers at 1920x1080 on 1 Dec 2026. The simulator also covers 1080p, 4K and the 6-bit layout;
those prove the program's arithmetic on synthetic frames, not a console profile.

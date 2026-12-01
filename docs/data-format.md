<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- SPDX-FileCopyrightText: Copyright 2026 quietsilicon -->
# Data picture format

The reference implementation is [`console/packer/pack.py`](../console/packer/pack.py). The GPU packer and the PC decoder
are both checked against it bit for bit.

## Picture

| | |
|---|---|
| Size | 2560 x 1440 |
| Colour | red = green = blue = code; the picture is pure grey |
| Code | 10-bit, `code = 4 * byte` (0, 4, 8 ... 1020) |
| Layout | four quadrants of 1280 x 720; quadrant (qx, qy) holds byte `2*qy + qx` of every sample |

Sample (sx, sy), with sx in 0..1279 and sy in 0..719, is read from pixel (2*sx, 2*sy) of the game's 2560x1440 motion
and depth buffers. Its four bytes sit at (sx, sy), (sx+1280, sy), (sx, sy+720) and (sx+1280, sy+720).

## Sample: 32 bits

```
 bits 31..20   X12   horizontal motion: top 12 bits of the 16-bit float (sign, 5 exponent, 6 mantissa), rounded
 bits 19..8    Y12   vertical motion, same form
 bits  7..0    D8    depth: 4 exponent + 4 mantissa bits of the 16-bit float of a depth in (0, 1], rounded
 byte b0 = bits 31..24, b1 = 23..16, b2 = 15..8, b3 = 7..0
```

Decoding: `motion_x = half_float(X12 << 4)`, `motion_y = half_float(Y12 << 4)`, `depth = half_float(D8 << 6)`.
Worst relative error of the round trip: 0.8 % for motion, 3.1 % for depth.

## What the numbers mean (measured on GTA VI 01.002.001)

- **Motion** points from the current frame to the previous one, in pixels of the 2560x1440 picture. Positive x is
  right, positive y is down. Scale 1.0; no camera jitter is included.
- **Depth** is reversed: far is 0, near is large. Sky is exactly 0. Outdoor values are small because the near plane is
  very close.
- **Pairing.** A data picture belongs to the game picture that follows it on the cable: the console queues the data
  picture first and the game's own picture right after it. Format v2 says so in its header (the lead field, below).
  Format v1 has no header, so the PC cannot see the order; this release builds no v1 profile any more (format v2
  replaced it on 28 Nov 2026).

## On the cable

The console sends the picture as it sends any other. Captured as 10-bit limited-range video (P010), byte `b` arrives
near luma code `64 + b * 876 / 255`. The exact levels were measured on the tested path and sit up to 1.5 codes above that
formula (byte 0 arrives at 64.5, byte 1 at 68, byte 255 at 941), in steps of 3 to 4 codes. Because the steps are that
small, decode with the measured table, not the formula: it is `kRamp` in the Veyra patch and `RAMP` in
`tools/view_data_picture.py`. The decoder maps each luma sample to the nearest of those 256 levels.
Chroma is neutral (512) across the whole picture. Another capture path may have slightly different levels and needs its
own table.

Measured on the tested path (1440p 59.94 HDR, Elgato 4K X): 256 distinct levels, 0 byte errors in 1.41 billion bytes.

## Telling data pictures from game pictures

Three numbers per captured frame, computed on a coarse sample grid:

| Number | Data picture | Game pictures measured |
|---|---|---|
| Share of samples with neutral chroma | 1.000 | anything |
| Spread (standard deviation) of luma codes | at least 140, usually 170 to 270 | anything |
| Share of mid-range luma samples (codes 72 to 930) within one code of a data level | 0.980 to 1.000 | 0.871 at most |

The third number is what separates them. Black and white are left out of it on purpose: both are data levels
themselves, so a dark picture with black bars would otherwise score high. Any 8-bit greyscale picture sits exactly on
the data levels (the level formula is the same), so a static black-and-white screen with no game running also carries
the signature; the decider handles that case by also asking whether a data stream exists.

## Format v2 (profile standard-v2; in use on a PS5 Pro since 28 Nov 2026, at 2560x1440, 60 Hz)

Format v1 above has one size and no header. Format v2 adds a header, a frame counter and a level ramp, and is built for
other output resolutions and rhythms as well; of these one-picture profiles only 2560x1440 at 60 Hz has run on a
console so far, the other sizes are simulated. (The 40 fps profile, which has run at 1920x1080 and 120 Hz, uses the
two-picture format further down.) Its
reference is [`console/packer/pack2.py`](../console/packer/pack2.py); the PC-side reader is `ExtGuideV2.h` in the Veyra
patch (`pc/veyra-patches/`), tested against the reference with generated streams (`pc/tests/v2_test.cpp`).

- **Any size.** The data picture is the console's output mode (1920x1080, 2560x1440, 3840x2160). With 8 bits per pixel
  the grid is half the picture in each direction: 960x540, 1280x720, 1920x1080 samples. The samples are read from the
  game's buffers at `((sx * scale_x) >> 16, (sy * scale_y) >> 16)` with the 16.16 scale `ceil(in * 65536 / grid)`, which
  equals the exact quotient for every ratio a profile uses; motion stays in pixels of those buffers.
- **Header, top row, x = 0..95.** One bit per pixel, black or white, most significant bit first:
  magic 8 (0xD7), version 4 (2), bits per pixel 4, grid width 12, grid height 12, buffer width 13, buffer height 13,
  lead 2, reserved 4, CRC-8 8 (polynomial 0x07 over the 72 bits before it), frame counter 8, the counter inverted 8.
  **Lead** tells the PC which game picture the data belongs to. Lead 1: the data belongs to the game picture that
  follows it. Every profile this release builds sends 1. Any other value means another order, which no profile in
  this release sends: at 60 Hz the reader then takes the data after game picture `j` as belonging to `j + offset`
  (the `offset` key in `extguide.ini`, default 2), and at 40 fps it takes the pair as belonging to the game picture
  before it.
  Of the four reserved bits the lowest means "this data picture covers only part of the picture" (test builds only):
  the PC then knows it as data, never shows it and never uses it for guidance. The other three are zero.
  A picture whose own size does not match its header is not accepted, so a rescaled data picture is never read as data.
  The PC reads the 96 pixels against the header's own darkest and brightest pixel, not against a fixed level, so the
  header stays readable when a system overlay dims the whole picture (measured under the PS control centre: white
  arrives at about 488 instead of 942, and every header is still read). A data picture read that way is known to be
  data and is never shown, but it is not decoded: its levels are no longer the cable's.
- **Calibration ramp, top row, x = 96..351.** The byte values 0 to 255 in order. The PC builds its level table from it,
  averaged over frames, so a capture path with other levels than the ones measured for v1 needs no hand-made table.
- The samples under the header and the ramp (0..351 of the top row) are taken from the row below.
- **Frame counter.** Equal counters are repeats of one data picture (at 120 Hz a data picture stays on the cable for
  several refreshes); a gap is a lost one; a step backwards is a stale one (the console showed an older data picture
  again; seen once at each game start) and is not used. Pairing no longer depends on counting.
- **A late game frame at 60 Hz.** When the game delivers a picture one refresh late, the console repeats the data
  picture and the rhythm shifts by one. With format v2 the PC does not need to learn the rhythm again: a frame without
  a header that does not look like covered data is a game picture and is shown at once. (With format v1 each such
  hitch costs one picture.)
- **When the header cannot be read** (a system overlay over the picture): at 60 Hz the decider's two-slot rhythm keeps
  the data slot as with v1. At 120 Hz the PC keeps the three- or four-step rhythm it learned from the game pictures and
  treats a frame on a data place as covered data when it is at least 45 % grey with a luma spread of 150 or more.
- A layout with 6 bits per pixel for 8-bit capture paths is defined in the reference: six planes (3 x 2), a grid of a
  third of the picture width and half its height, 36 bits per sample (X12, Y12, D8 and 4 spare bits) as six 6-bit
  symbols, each sent as the byte `4 * symbol + 2`. It is not read on the PC side yet and has not been measured on a
  cable.

## SDR profiles (`-sdr`)

With HDR off when the game starts, the console's picture has 8 bits per channel instead of 10. An SDR profile loads
the SDR variant of the packer program, which writes each byte as the 8-bit code `byte` instead of the 10-bit code
`4 * byte`; layout, header and ramp are the same as format v2. On the tested capture path (10-bit P010 capture of the
console in SDR) the 256 levels arrived in steps of 3 or 4 codes, as with HDR, and every header was read (one 4-minute
trial, 28 Nov 2026). Switching HDR off while the game runs does not work: the console then converts the picture and
alters the data.

## Two data pictures per game frame (profile 1080p120-40fps)

At 40 fps on a 120 Hz output one game frame lasts three refreshes. The sender fills them like this:

```
 refresh:    1      2      3      4      5      6
             B7     D7     P7     B8     D8     P8  ...     P = game picture, B = base picture, D = detail picture
                                                            (7 and 8 are two game frames)
```

All three are 1920x1080. The base picture alone is a complete, coarser set of motion and depth. The detail picture
refines it to one sample per output pixel pair and is only usable together with its own base picture. Both belong to
the game picture that follows them.

The encoder runs on the console's GPU: `console/packer/slot2_gather.cl`, `slot2_encode.cl`, `slot2_packet.cl` and
`slot2_wire.cl`, with the shared cores `ExtGuideSecondSlotEncodeCore.h` and `ExtGuideSecondSlotPacketCore.h`. The
reference codec the PC decodes with is `pc/reference/include/veyra/pipeline/ExtGuideSecondSlot.h`, the same file
as in the Veyra patch.

### Base picture

A format v2 picture as described above: header version 2, grid 960x540, 8 bits per pixel, lead 1, one 32-bit sample
(X12, Y12, D8) for every 2.67 pixels of the game's 2560x1440 buffers in each direction. Its frame counter is the low
byte of the sender's frame number.

### Detail picture

One byte per pixel, sent as the level `4 * byte` like every other data picture.

- **Top row, x = 0..95: header.** The same 96 one-bit pixels as format v2, with these values: magic 0xD7, version
  **4**, bits per pixel 8, grid 960x540, buffers 2560x1440, lead field 2 (fixed in this header; the pair's lead is
  the base picture's), then four bits `1101` (layout 6, and the "covers
  only part of the picture" bit, so the PC never shows it and never reads it as a picture of samples), frame counter 8
  bits, place in the group 2 bits (2 = second data picture), data pictures per group 2 bits (2), four zero bits, and a
  CRC-8 (polynomial 0x07) over the 88 bits before it.
- **Top row, x = 96..351: calibration ramp**, the byte values 0 to 255, as in format v2.
- **Everything after pixel 351, row by row: the packet.** Packet byte `i` is at pixel `352 + i`. Room: 1920 x 1080 -
  352 = 2,073,248 bytes. Bytes past the packet's length are zero.

### Packet

All numbers little-endian.

| Offset | Size | Content |
|---:|---:|---|
| 0 | 4 | `EGS4` |
| 4 | 4 | 1, flags, 3, 2. Flags: bit 0 = the packet may carry interface (UI) records, never set by the console; bit 1 = the base fingerprint at offset 40 is valid, always set by the console |
| 8 | 8 | frame number, 64 bits. Its low byte equals the header's frame counter and the base picture's |
| 16 | 16 | eight 16-bit values: 2560, 1440, 1920, 1080, 120 (tile columns), 68 (tile rows), 8160 (tiles), 0 |
| 32 | 4 | packet length in bytes |
| 36 | 4 | CRC-32C of the first 32,708 bytes (this header and the directory, with this field as zero), started from the frame number and the tile number 0xFFFF |
| 40 | 8 | base fingerprint: a 64-bit hash of the 518,400 sample words of the base picture this detail belongs to |
| 48 | 16 | zero |
| 64 | 4 x 8161 | directory: where each tile's record starts; the last entry is the packet length. Record `i` is the bytes from entry `i` to entry `i + 1`. An empty record means the tile is absent |

A **tile** is 8 x 8 cells of the 960x540 base grid (120 x 68 tiles; the bottom row of tiles has 8 x 4 cells). A cell
has four **sites** on a 1920x1080 lattice: site 0 at the cell's own position, site 1 one step right and down, site 2
one step right, site 3 one step down. Site (X, Y) of that lattice reads the game's buffers at
`((X * 174763) >> 17, (Y * 174763) >> 17)`, which is every 1.33 pixels of 2560x1440.

What a tile carries, per cell:

- **Motion, sites 0 to 3, x and y.** The difference between the game's motion at that site and the cell's motion as
  the base picture carries it (the 12-bit value), in steps of `2^p / 8` pixel, rounded to nearest. `p` is the tile's
  step power, 0 to 5: `p = floor(log2(largest base motion in the tile, in pixels)) - 5`, held to that range, so the
  step is 1/8 pixel below 64 pixels per frame and never more than 1/256 of the tile's largest motion. Site 0's value
  corrects the rounding of the base picture itself.
- **Depth, sites 1 to 3.** The difference between the site's 8-bit depth code and the cell's, -255 to 255.

A tile whose values are all zero is absent. An absent tile, and a tile whose record fails its check, means "use the
base picture's motion and depth for these cells".

**Tile record.**

| Offset | Size | Content |
|---:|---:|---|
| 0 | 2 | tile number, 0 to 8159, row by row |
| 2 | 1 | flags: bit 1 = bottom-row tile (32 cells), bit 2 = site 0 is included, bit 3 = layout 2. The console sends 0x0C, or 0x0E in the bottom row. Bit 0 (interface record present) is never set |
| 3 | 1 | step power `p` |
| 4 | 3 | Rice parameter of the x, y and depth streams; 255 = every value of that stream is zero and it has no bytes |
| 7 | 1 | Rice parameter of the site 0 values: low four bits for x, high four for y; 15 = every site 0 value is zero and none is sent |
| 8 | 8 | byte lengths of the x, y and depth streams and of the interface record (0), 16 bits each |
| 16 | 4 | check |
| 20 | | the three streams |

A record is at most 4,096 bytes and a stream at most 1,088.

**Streams.** Bits are written from the low bit of each byte upwards; the last byte is padded with zeros. Cell by cell:
for motion, the cell's site 0 value (if sent), then sites 1, 2 and 3 each as its difference from site 0; for depth,
sites 1, 2 and 3. Each number is a signed Rice code: map `v` to `u = 2v` for `v >= 0` and `u = -2v - 1` otherwise,
take `q = u >> k`; if `q < 15`, write `q` one-bits, a zero-bit and the low `k` bits of `u`; otherwise write 15
one-bits, a zero-bit and `u` in full (16 bits for site 0, 17 for the motion differences, 9 for depth). The encoder
tries every `k` and keeps the smallest.

**Check.** A 32-bit sum over the record's 32-bit words (the check field counted as zero), each word mixed with its
position and with a seed made from the frame number, the tile number and the record length
(`tileHash` in the reference). A record from another frame, another tile or with a damaged byte fails it.

**When the records do not fit.** If header, directory and all records together exceed the room, whole tiles are left
out, lowest priority first, until they fit. Priority, high to low: a tile with a depth step inside it (an outline) is
dropped last; then tiles ordered by how much motion error the base picture alone would leave per byte saved; three
bits that change every frame decide between equals, so the cut does not stay on the same tiles. On two recorded play
captures (a camera turn and driving) no frame needed it.

### What the PC accepts

A detail picture is used only if all of this holds: its header reads with a valid CRC; it is the captured frame
directly after a base picture; both carry the same frame counter; its frame number is newer than the last one used;
the packet header and directory pass their CRC and their bounds; and the base fingerprint in the packet equals the
fingerprint the PC computes from the base picture it decoded. Otherwise the base picture is used alone for that game
frame. Inside an accepted packet each tile is checked separately.

Measured sizes on the two play captures: median 1.23 MB (camera turn) and 1.52 MB (driving) per detail picture.
Error against the game's own motion, over the tiles with a step above 1/8 pixel: 0.04 pixel on average, 0.5 pixel at
most.

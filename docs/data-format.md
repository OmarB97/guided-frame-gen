# Data format

This is what the console puts on the cable in v2.0 and what a receiver has to read to use it. It's header version 5 with the `EGS5` packet. The formats v1.0.2 used (header versions 2 and 4, the `EGS4` packet) are in the v1.0.2 copy of this page.

The reference codec is in `pc/reference/include/veyra/pipeline/ExtGuideSecondSlot.h` (`encodeHeaderV5`, `decodeHeaderV5`, `encodeFrame5`, `decodeFrame5`). The HUD records have a plain Python reference decoder, `console/packer/hud_ref.py`.

All numbers are little-endian unless I say otherwise.

## Three frames per game frame

The game runs at 40 fps on a 120 Hz output, so every game frame has three refreshes. The console fills them like this.

```
 refresh:    1      2      3      4      5      6
             D7     A7     B7     D8     A8     B8  ...     D = data, A and B = the game's 4K frame (7 and 8 are two game frames)
```

All three are 1920x1080, and the three frames of one game frame are called a group here. D carries the motion, the depth and the HUD for the game frame in A and B, which follow it. The console only sends this layout while the PC asks for it (see "What the PC asks for" below). When the PC stops asking, the console goes back to its own image.

## Frames A and B

A and B are made from the same 3840x2160 game frame. Each one takes one pixel out of every 2x2 block.

Number the positions in a block as `x + 2y`, so 0 is top left, 1 top right, 2 bottom left and 3 bottom right. With the header's frame counter `c`, A takes position `{0, 1, 3, 2}[c & 3]` and B takes `3 - A`.

| `c & 3` | A | B |
|---:|---|---|
| 0 | top left | bottom right |
| 1 | top right | bottom left |
| 2 | bottom right | top left |
| 3 | bottom left | top right |

So every game frame carries one diagonal of each block, which is half of the 4K pixels, and the next game frame carries the other diagonal.

When the HUD travels as its own layer (byte 48 bit 2 of the packet, below), the pixels of A and B under the HUD come from the game's frame without the HUD, encoded with the PQ curve at 10 bits. Every other pixel is the game's own finished pixel, bit for bit.

The request also has a color option. With 0, a pixel of A or B has the color of the 4K pixel it was taken from. With 1, it has that pixel's brightness and the mean color of its 2x2 block. With 2, new in v2.0.3, every 2x2 group of pixels in A or B has the mean color of one of its four blocks, and each pixel keeps its own brightness. B has the block at its own pick position and A the opposite one, so two game frames in a row bring the color of all four blocks. A capture card that hands over one color sample per 2x2 pixels then hands over one block's color exactly. D's header doesn't say which option is on. The receiver knows it from the answer to its own request. The settings file in this project asks for 2 (`piecesform=2`). The app's own default is 0.

## Frame D

One byte per pixel, pure gray (red = green = blue), so the bytes travel in the brightness channel. Byte `b` is sent as the 10-bit level `4 * b`.

Captured as 10-bit limited-range video (P010), byte `b` arrives near luma code `64 + b * 876 / 255`, in steps of 3 to 4 codes. Don't decode with that formula. Build the level table from the calibration ramp in the top row.

| Pixels | Content |
|---|---|
| top row, x = 0..95 | header, one bit per pixel |
| top row, x = 96..351 | calibration ramp, the byte values 0 to 255 in order |
| everything after pixel 351, row by row | the packet. Packet byte `i` is at pixel `352 + i`. Room is 1920 x 1080 - 352 - 4,096 = 2,069,152 bytes; the last 4,096 bytes of the picture are the camera (see [The camera](#the-camera)). Bytes past the end of the packet are zero. |

### Header, version 5

96 pixels, black or white, most significant bit first.

| Bits | Field | Value in v2.0 |
|---:|---|---|
| 8 | magic | 0xD7 |
| 4 | version | 5 |
| 4 | bits per pixel | 8 |
| 12 | grid width | 960 |
| 12 | grid height | 540 |
| 13 | buffer width | 2560 |
| 13 | buffer height | 1440 |
| 2 | lead | 1 (the data belongs to the frames that follow) |
| 4 | fixed bits | `1101` (a reader of older versions never takes this frame for a plain frame of samples) |
| 8 | frame counter | low byte of the sender's frame number |
| 2 | place in the group | 1 |
| 2 | D frames per group | 1 |
| 2 | mode | 3 |
| 2 | zero | 0 |
| 8 | CRC-8 | polynomial 0x07 over the 88 bits before it |

Mode says what follows D. 0 is the game's own frame, 1 and 2 are layouts with one image frame, 3 is A then B. The console only sends 3.

As three 32-bit words, for frame counter `c`, the header is `0xD7583C02`, `0x1C500168`, `0x1D000000 | c << 16 | 0x5C00 | crc`.

### The samples

The packet carries 960 x 540 = 518,400 samples, one for every 2.67 pixels of the game's 2560x1440 motion and depth buffers in each direction. A sample is 32 bits.

```
 bits 31..20   X12   horizontal motion: top 12 bits of the 16-bit float (sign, 5 exponent, 6 mantissa), rounded
 bits 19..8    Y12   vertical motion, same form
 bits  7..0    D8    depth: 4 exponent + 4 mantissa bits of the 16-bit float of a depth in (0, 1], rounded
```

Decoding is `motion_x = half_float(X12 << 4)`, `motion_y = half_float(Y12 << 4)`, `depth = half_float(D8 << 6)`. The worst relative error of the round trip is 0.8 % for motion and 3.1 % for depth.

Motion points from the current frame to the previous one, in pixels of the 2560x1440 buffers. Positive x is right, positive y is down. Depth is reversed. Far is 0, near is large, and sky is exactly 0.

## Packet `EGS5`

### Header and directory

| Offset | Size | Content |
|---:|---:|---|
| 0 | 4 | `EGS5`. Four zero bytes mean no packet was sent for this game frame. |
| 4 | 4 | 1, flags, 3, 2. Flags is 2, or 3 when the HUD fields at offsets 48 to 63 are valid. |
| 8 | 8 | frame number, 64 bits. Its low byte equals the header's frame counter. |
| 16 | 16 | eight 16-bit values: 2560, 1440, 1920, 1080, 120 (tile columns), 68 (tile rows), 8160 (tiles), 0 |
| 32 | 4 | packet length in bytes |
| 36 | 4 | CRC-32C of the first 32,708 bytes (this header and the directory, with this field as zero), started from the frame number and the tile number 0xFFFF |
| 40 | 8 | fingerprint, a 64-bit hash of the 518,400 sample words this packet carries |
| 48 | 16 | HUD fields (see "HUD fields in the packet header"), zero when flags is 2 |
| 64 | 4 x 8161 | directory, where each tile's record starts. The last entry is the packet length. Record `i` is the bytes from entry `i` to entry `i + 1`. |

A tile is 8 x 8 cells of the 960x540 grid. There are 120 x 68 tiles, and the bottom row of tiles has 8 x 4 cells. No tile record is empty.

A tile record is at most 4,096 bytes and holds up to three parts, in this order.

1. The coarse record. Always there.
2. The HUD record, if the tile has HUD in it.
3. The fine record, if the tile has one and the packet has room for it.

### Coarse record

The tile's sample words, row by row, lossless. Its length is a multiple of 4 bytes and at most 680.

| Offset | Size | Content |
|---:|---:|---|
| 0 | 1 | flags. 0x10 always, 0x02 = bottom-row tile (32 cells), 0x20 = the tile has a fine record, 0x40 = the tile has a HUD record |
| 1 | 1 | length of the coarse record, in units of 4 bytes |
| 2 | 3 | Rice parameter of the X, Y and D streams (X and Y 0 to 12, D 0 to 8). 255 means every difference of that stream is zero and the stream has no bytes. |
| 5 | 3 | byte lengths of the X, Y and D streams |
| 8 | 4 | the first cell's sample word as it is |
| 12 | 4 | check |
| 16 | | the X stream, the Y stream, the D stream, then zero bytes up to a multiple of 4 (at most 3) |

Each stream holds one number for every cell after the first, row by row. The number is the cell's value minus its prediction. The prediction only uses cells of the same tile. In the tile's top row it's the cell to the left. In its left column it's the cell above. Everywhere else, with `a` = left, `b` = above and `c` = above-left, it's `min(a, b)` if `c >= max(a, b)`, `max(a, b)` if `c <= min(a, b)`, and `a + b - c` otherwise.

The value of X and Y is the 12-bit code turned into a signed integer that keeps the order of the motion values. A code without the sign bit is itself (0 to 2047). A code with it is `-1 - (code & 0x7FF)`, so +0 is 0 and -0 is -1. The value of D is the 8-bit code.

The numbers are written as signed Rice codes. Bits go from the low bit of each byte upwards and the last byte is padded with zeros. Map `v` to `u = 2v` for `v >= 0` and `u = -2v - 1` otherwise, and take `q = u >> k`. If `q < 15`, write `q` one-bits, a zero-bit and the low `k` bits of `u`. Otherwise write 15 one-bits, a zero-bit and `u` in full (13 bits for X and Y, 9 bits for D).

The check is a 32-bit sum over the record's 32-bit words with the check field counted as zero. Each word is mixed with its position and with a seed made from the frame number, the tile number and the record length (`coarseHash` in the reference). The tile number isn't stored in the record, so a record from another tile or another frame fails the check.

### Fine record

The fine record refines the tile's coarse motion and depth to one sample for every 1.33 pixels of the game's buffers. It's the v1.0.2 tile record, byte for byte.

A cell has four sites on a 1920x1080 lattice. Site 0 is at the cell's own position, site 1 one step right and down, site 2 one step right, site 3 one step down. Site (X, Y) of that lattice reads the game's buffers at `((X * 174763) >> 17, (Y * 174763) >> 17)`.

Per cell the record carries the motion at sites 0 to 3 (x and y) as the difference from the cell's coarse motion, in steps of `2^p / 8` pixel, and the depth at sites 1 to 3 as the difference from the cell's 8-bit depth code. `p` is the tile's step power, 0 to 5. The step is 1/8 pixel below 64 pixels of motion per frame.

| Offset | Size | Content |
|---:|---:|---|
| 0 | 2 | tile number, 0 to 8159, row by row |
| 2 | 1 | flags. The console sends 0x0C, or 0x0E in the bottom row. |
| 3 | 1 | step power `p` |
| 4 | 3 | Rice parameter of the x, y and depth streams. 255 means every value of that stream is zero and it has no bytes. |
| 7 | 1 | Rice parameter of the site 0 values, low four bits for x, high four for y. 15 means every site 0 value is zero and none is sent. |
| 8 | 8 | byte lengths of the x, y and depth streams and one unused length (0), 16 bits each |
| 16 | 4 | check (`tileHash` in the reference) |
| 20 | | the three streams |

The streams go cell by cell. For motion it's the cell's site 0 value (if sent), then sites 1, 2 and 3 each as its difference from site 0. For depth it's sites 1, 2 and 3. They use the same Rice code as the coarse record, with the escape carrying 16 bits for site 0, 17 for the motion differences and 9 for depth. A stream is at most 1,088 bytes.

### HUD record

The console reads the game's HUD as a 3840x2160 image with 8 bits each of red, green, blue and alpha. Alpha 0 means there's no HUD at that pixel.

Half of the HUD pixels travel with each game frame, the same two pixels of every 2x2 block that A and B carry. With `f` the packet's frame number, the pixels (X, Y) where `X + Y + f` is even are sent, so a HUD that stands still is complete in 4K after two game frames.

HUD tiles are numbered like motion tiles, `t` = 0 to 8159 with 120 per row, but here a tile is 32 x 32 pixels of the 4K frame (32 x 16 in the bottom row). A tile has 64 cells of 4 x 4 pixels (32 cells in the bottom row). Each cell sends 8 pixels per frame, numbered `j = 2r + i` with `r` = 0 to 3 the row inside the cell and `i` = 0 or 1.

```
 X = 32 * (t mod 120) + 4 * (cell mod 8) + 2 * i + ((r + f) & 1)
 Y = 32 * (t div 120) + 4 * (cell div 8) + r
```

That's 512 pixels per tile per frame (256 in the bottom row). A tile only gets a HUD record when at least one of those pixels has alpha above 0.

| Offset | Size | Content |
|---:|---:|---|
| 0 | 1 | 0x40, or 0x42 in the bottom row |
| 1 | 1 | form, 1 |
| 2 | 2 | length of the record. 12 + 64 + 4m, or 12 + 32 + 4m in the bottom row |
| 4 | 2 | `m`, the number of pixels sent in full, 1 to 512 |
| 6 | 2 | zero |
| 8 | 4 | check |
| 12 | 64 | map, one byte per cell (32 bytes in the bottom row). Bit `j` set means pixel `j` of that cell is sent in full. |
| 76 | 4m | the pixels sent in full, 4 bytes each: R, G, B, A |

A pixel that isn't sent in full equals the pixel two to its left. At the tile's left edge it's 0, 0, 0, 0. So a tile in one color takes 204 bytes and a tile where nothing repeats takes 2,124, which is the most a HUD record can be. The length is always a multiple of 4.

The check is the same 32-bit sum as the other records, with the seed `mix(frame_low ^ mix(frame_high ^ (tile << 13) ^ length ^ 0x48550001))`.

### HUD fields in the packet header

Valid when the flags byte at offset 5 is 3.

| Offset | Size | Content |
|---:|---:|---|
| 48 | 1 | bit 0 = this packet has HUD records. Bit 1 = "all interface", the HUD didn't fit and is left in A and B. Bit 2 = A and B are without the HUD. |
| 49 | 1 | form of the HUD records, 1 |
| 50 | 1 | blend rule number. 0 = unknown, 1 = the rule below |
| 51 | 1 | zero |
| 52 | 2 | HUD white `W` in nits (260) |
| 54 | 2 | number of tiles with a HUD record, 0 to 8160 |
| 56 | 4 | the console's check count (see "The console's check"). 0xFFFFFFFF = not checked on this frame |
| 60 | 2 | exponent `e` in ten-thousandths (6600 = 0.66) |
| 62 | 2 | what the HUD records need, in units of 1,024 bytes |

### Blend rule 1

This is how the HUD goes back over the scene. For a HUD pixel with color `c` (0 to 255 per channel) and alpha `a`:

```
 k        = (a / 255) ^ e
 finished = PQ10( scene * (1 - k) + W * M709to2020 * (c / 255) ^ 2.2 + 0.00264 )
```

`scene` is the pixel of A or B decoded to nits, `M709to2020` is the standard matrix from Rec. 709 to Rec. 2020 colors, and `PQ10` encodes nits back to a 10-bit PQ code. The HUD color `c` is stored already multiplied by its alpha. `W` and `e` come from the packet header (260 and 0.66 today), and a receiver shouldn't hard-wire them. The power 2.2, the matrix and the floor of 0.00264 nits (PQ code 11) are fixed parts of rule 1.

### What gives way when it doesn't fit

The room is 2,069,152 bytes per game frame, and it's filled in this order.

1. The coarse records of all 8,160 tiles. Always sent.
2. All HUD records.
3. Fine records, in what's left.

When fine records don't fit, whole fine records are left out, lowest priority first. A tile with a depth step inside it (an outline) goes last. A tile whose fine record was left out keeps the flag 0x20 in its coarse record, so flag set and no fine record means "this tile had a refinement that didn't fit". The tile then reads as its coarse samples alone.

When the HUD records don't fit beside the coarse records, none of them is sent, no fine record is sent, and the packet is marked "all interface" (byte 48 bit 1). The HUD then stays in A and B. The pause menu and the full-screen map always end up here.

If the coarse records alone were over the room, no packet is sent for that game frame (the magic is zero).

Sizes, from eight game frames of two older captures repacked with the reference: the coarse records take 0.44 to 0.71 MB, and a whole packet without HUD takes 0.72 to 1.50 MB, which is 35 to 72 % of the room.

With a HUD on top, fast scenes lose a good part of their fine records. I only have test figures for that, from the same older captures with a made-up HUD (a mini-map, two subtitle lines, money, ammo, stars and a help box, 0.40 MB in 644 tiles). A camera turn at 57 pixels per frame lost up to 40 % of its fine records and driving lost 52 to 61 %. Those are upper figures, because the reference makes larger fine records than the console's own encoder does.

## The camera

The last 4,096 bytes of the data picture are not the packet's. They are the game's camera. In wire bytes, counted from the first byte behind the 352-pixel header part of the top row, they are at 2,069,152 to 2,073,247:

| Bytes | Content |
|---|---|
| 0..3 | `CAM1` (0x43 0x41 0x4D 0x31) |
| 4..323 | the camera, 320 bytes |
| 324..643 | the same 320 bytes a second time |
| 644..4,095 | zeros |

A reader that doesn't know about the camera is not affected: a packet's own length says where the packet ends. An older sender sends zeros here, so no `CAM1` means no camera. The camera has no checksum, so take it only when both copies are equal.

The 320 bytes are little-endian 32-bit floats, in 4 x 4 matrices of row vectors. A point is a row, `p_camera = p_world x view`, and the translation is in the fourth row.

| Offset | Content |
|---|---|
| +0x00 | world (identity) |
| +0x40 | view, world to camera |
| +0x80 | projection. The camera looks along minus z, clip w is minus camera z, and the near plane is 0.05. Terms [2][0] and [2][1] carry the renderer's sub-pixel shake, under half a pixel of the 2560 x 1440 picture. A reader that places HUD items should set them to zero. |
| +0xC0 | camera to world, the inverse of view. Its fourth row is the camera's position, and world z is up. |
| +0x100 | 64 more bytes (identity in every frame I have seen) |

The game refreshes its copy once per game frame, about 1 ms before the sender reads it. The camera a data picture carries may belong to that picture or to a neighbouring one, by a fixed number of frames. The receiver works that number out.

## The console's check

Whenever the console can find both the game's HUD image and its frame without the HUD, it counts the HUD pixels where blend rule 1 over the scene pixel lands more than 4 codes away from the game's own finished pixel in any color. It adds that count to a running 31-bit total and puts the total in bytes 56 to 59. The count for one game frame is the difference between two packets' totals.

The console never acts on the count. The PC does (see [how-it-works.md](how-it-works.md)).

## What the PC asks for

The PC app sends the console's helper a heartbeat once a second while it can read the capture. The heartbeat carries one number, and the console follows it.

| Value | What the console sends |
|---:|---|
| 0 | its own image, no data |
| 1 to 6 | earlier test layouts, not part of v2.0 and not described here |
| 7, 8 | D, A, B without HUD records (color option 0, 1) |
| 9, 10 | D, A, B with HUD records. The HUD is still in A and B. |
| 11, 12 | D, A, B with HUD records, and A and B without the HUD |
| 13, 14 | as 9 and 10, with the console's check running |
| 15, 16 | as 11 and 12, with color option 2 (the two give the same pictures) |
| 17, 18 | as 13 and 14, with color option 2 (the two give the same pictures) |

A console build that doesn't know a value refuses it and the helper answers with value 0. After two such answers the PC steps down, from 16 to 12 to 10 to 8. So a cheat file from before v2.0.3 still works with the new app. You just get color option 1.

## What a receiver should check

Use the data of a game frame only if all of this holds.

- The header reads with a valid CRC-8, version 5 and mode 3.
- The packet's header and directory pass their CRC-32C and their bounds, and every record is between 16 and 4,096 bytes.
- Every coarse record passes its check, has canonical lengths and padding, and has values in range.
- When all coarse records are read, the hash of the 518,400 sample words equals the fingerprint in the packet.
- Every fine record passes its own check. A fine record that fails means "use the coarse samples for this tile".
- Every HUD record passes its own check. If one fails, keep the tile's last good HUD and treat the tile's fine record as missing for that frame, because the fine record starts where the HUD record ends.

A tile whose coarse record fails has no data at all, because its other records can't be found without it. Keep its last good HUD too.

When a packet has HUD records and a tile's coarse record reads fine but has no 0x40 flag, the HUD has left that tile, and this frame's HUD pixels there become 0, 0, 0, 0.

The PC app in this project also does the following. It holds A and only passes the game frame on when B has arrived. If B doesn't arrive, the game frame goes on with A alone. If D can't be read, A and B still count as one game frame, but nothing from the data is used for it.

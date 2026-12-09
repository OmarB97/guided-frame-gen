#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Data picture format v2: reference for packing and unpacking at any output size (2560x1440 runs on a console; other sizes are simulated).

v1 (pack.py) is the proven 2560x1440 quadrant format with no header and stays as it is. v2 adds:
  - a 96-pixel header in the top row (one bit per pixel, black or white, so it survives any capture path):
      static part, 80 bits, the same every frame (so the stub only copies it):
        magic 8 (0xD7) | version 4 (2) | bits per pixel 4 | grid_w 12 | grid_h 12 | in_w 13 | in_h 13 | lead 2 | reserved 4 |
        crc8 8 (polynomial 0x07 over the 72 bits before it)
      per-frame part, 16 bits: frame counter 8 | the same counter inverted 8
      (most significant bit first)
  - free sizes: the picture is the console's output mode; the sample grid is derived from it
  - two body layouts:
      8 bits per pixel (10-bit capture): four planes (2 x 2), grid = out_w/2 x out_h/2, bytes as in v1
      6 bits per pixel (8-bit capture):  six planes (3 x 2), grid = out_w/3 x out_h/2, 36 bits per sample =
                                         X12 | Y12 | D8 | 4 spare, six 6-bit symbols, pixel byte = 4 * symbol + 2
  - sample (sx, sy) reads the game's buffers at ((sx * scale_x) >> 16, (sy * scale_y) >> 16), scale = ceil(in * 65536 / grid)
  - a calibration ramp: the 256 pixels after the header (x = 96..351 of the top row) carry the byte values 0..255 (with 6
    bits per pixel: the 64 symbols, four pixels each). The PC builds its level table from it, averaged over frames.
The header and the ramp overwrite one byte (or symbol) of samples (0..351, 0); the decoder replaces those samples by the row below.

  python3 pack2.py          self-test over every output size and both layouts, through a simulated capture path
  python3 pack2.py mkstream OUTDIR W H PATTERN FRAMES [DROP]
                            test stream of raw P010 frames for the PC-side tests: PATTERN is the rhythm, e.g. PD (60 Hz),
                            PDDD (120 Hz at 30 fps), PDD (120 Hz at 40 fps); DROP = index of one data picture to leave out
Needs numpy.
"""
import sys
import numpy as np

MAGIC, VERSION, HEADER_PIXELS, RAMP_PIXELS = 0xD7, 2, 96, 256
TOP = HEADER_PIXELS + RAMP_PIXELS            # samples (0..TOP-1, 0) lose one byte to the header and the ramp
FIELDS = (('magic', 8), ('version', 4), ('bpp', 4), ('grid_w', 12), ('grid_h', 12), ('in_w', 13), ('in_h', 13), ('lead', 2),
          ('reserved', 4))                         # 72 static bits, then crc8, then counter and inverted counter


def crc8(bits):
    c = 0
    for b in bits:
        c ^= (int(b) << 7)
        c = ((c << 1) ^ 0x07) & 0xFF if c & 0x80 else (c << 1) & 0xFF
    return c


def header_bits(bpp, grid, insize, lead, counter):
    vals = dict(magic=MAGIC, version=VERSION, bpp=bpp, grid_w=grid[0], grid_h=grid[1], in_w=insize[0], in_h=insize[1], lead=lead,
                reserved=0)
    bits = [(vals[n] >> (w - 1 - i)) & 1 for n, w in FIELDS for i in range(w)]
    byte = lambda v: [(v >> (7 - i)) & 1 for i in range(8)]
    c = counter & 0xFF
    return bits + byte(crc8(bits)) + byte(c) + byte(c ^ 0xFF)


def parse_header(row_bytes):
    """row_bytes: the first 96 decoded pixel bytes of the top row. Returns the field dict, or None if it is not a v2 header."""
    bits = [1 if int(b) >= 128 else 0 for b in row_bytes[:HEADER_PIXELS]]
    num = lambda a, b: int(''.join(map(str, bits[a:b])), 2)
    if crc8(bits[:72]) != num(72, 80) or (num(80, 88) ^ num(88, 96)) != 0xFF:
        return None
    out, p = {}, 0
    for n, w in FIELDS:
        out[n] = num(p, p + w); p += w
    out['counter'] = num(80, 88)
    return out if out['magic'] == MAGIC and out['version'] == VERSION else None


def grid_for(out_w, out_h, bpp):
    return (out_w // 2, out_h // 2) if bpp == 8 else (out_w // 3, out_h // 2)


def scale_for(insize, grid):
    """The 16.16 sample step, rounded UP. Sample s reads buffer position (s * scale) >> 16. This fixed-point rule is the
    format's definition (it is what the packer computes); rounding up makes it equal to floor(s * insize / grid) for
    every ratio a profile uses (checked in the self-test), where rounding to nearest falls one short at 4K (sample 3)."""
    return (insize * 65536 + grid - 1) // grid


def pack32(mx_bits, my_bits, z_bits):
    """v1's sample word, vectorised: X12 << 20 | Y12 << 8 | D8 from raw 16-bit float patterns."""
    x12 = ((mx_bits.astype(np.uint32) + 8) >> 4) & 0xFFF
    y12 = ((my_bits.astype(np.uint32) + 8) >> 4) & 0xFFF
    zb = z_bits.astype(np.uint32)
    d8 = np.where(zb & 0x4000, 0xFF, ((zb + 0x20) >> 6) & 0xFF)
    return (x12 << 20) | (y12 << 8) | d8


def encode(mx_bits, my_bits, z_bits, out_w, out_h, bpp, lead=2, counter=0):
    """Game buffers (in_h x in_w arrays of 16-bit float patterns) -> picture of pixel BYTES (out_h x out_w, uint8)."""
    in_h, in_w = mx_bits.shape
    gw, gh = grid_for(out_w, out_h, bpp)
    assert gw <= in_w and gh <= in_h, 'a grid is never larger than the game buffers'
    ys = (np.arange(gh) * scale_for(in_h, gh)) >> 16; xs = (np.arange(gw) * scale_for(in_w, gw)) >> 16   # the packer's own arithmetic
    p = pack32(mx_bits[np.ix_(ys, xs)], my_bits[np.ix_(ys, xs)], z_bits[np.ix_(ys, xs)])
    pic = np.zeros((out_h, out_w), np.uint8)
    if bpp == 8:
        for bi in range(4):
            qx, qy = bi % 2, bi // 2
            pic[qy * gh:(qy + 1) * gh, qx * gw:(qx + 1) * gw] = (p >> (8 * (3 - bi))) & 0xFF
    else:
        word = p.astype(np.uint64) << np.uint64(4)                      # 36 bits: X12 | Y12 | D8 | 4 spare
        for pi in range(6):
            px, py = pi % 3, pi // 3
            sym = ((word >> np.uint64(6 * (5 - pi))) & np.uint64(63)).astype(np.uint8)
            pic[py * gh:(py + 1) * gh, px * gw:(px + 1) * gw] = sym * 4 + 2
    pic[0, :HEADER_PIXELS] = np.array(header_bits(bpp, (gw, gh), (in_w, in_h), lead, counter), np.uint8) * 255
    r = np.arange(RAMP_PIXELS, dtype=np.uint8)
    pic[0, HEADER_PIXELS:TOP] = r if bpp == 8 else (r >> 2) * 4 + 2
    return pic, p


def decode(pic_bytes):
    """Picture of pixel byte estimates -> (header dict, sample words grid_h x grid_w), or (None, None) if it is not a v2 data picture."""
    h = parse_header(pic_bytes[0])
    if h is None:
        return None, None
    gw, gh, bpp = h['grid_w'], h['grid_h'], h['bpp']
    f = np.asarray(pic_bytes, np.float32)        # byte estimates, possibly fractional (straight from luma)
    if bpp == 8:
        b = np.clip(np.rint(f), 0, 255).astype(np.uint32)
        p = np.zeros((gh, gw), np.uint32)
        for bi in range(4):
            qx, qy = bi % 2, bi // 2
            p |= b[qy * gh:(qy + 1) * gh, qx * gw:(qx + 1) * gw] << (8 * (3 - bi))
    else:
        word = np.zeros((gh, gw), np.uint64)
        for pi in range(6):
            px, py = pi % 3, pi // 3
            # one rounding, from the luma estimate straight to the symbol: worst case 1.5 luma codes = 0.44 of a symbol step
            sym = np.clip(np.rint((f[py * gh:(py + 1) * gh, px * gw:(px + 1) * gw] - 2) / 4), 0, 63).astype(np.uint64)
            word |= sym << np.uint64(6 * (5 - pi))
        p = (word >> np.uint64(4)).astype(np.uint32)
    p[0, :TOP] = p[1, :TOP]                                             # header and ramp pixels cost one byte of these samples
    return h, p


def unpack32(p):
    half = lambda bits: bits.astype('<u2').view('<f2').astype(np.float32)
    return half(((p >> 20) & 0xFFF) << 4), half(((p >> 8) & 0xFFF) << 4), half((p & 0xFF) << 6)


# ---- capture path models (what the PC receives for a pixel byte, and the way back) ----
def to_luma10(pic_bytes, rng):      # 10-bit HDR path: code = 4 * byte on the console, limited-range luma on the cable, +-1 flicker
    y = np.rint(64 + pic_bytes.astype(np.float32) * 876 / 255).astype(np.int32)
    return y + rng.integers(-1, 2, y.shape)


def from_luma10(y):
    return (y - 64) * 255.0 / 876.0            # NOT rounded: the decoder rounds once, to a byte or to a symbol


def to_luma8(pic_bytes, rng):       # 8-bit SDR path: limited-range luma, +-1 flicker
    y = np.rint(16 + pic_bytes.astype(np.float32) * 219 / 255).astype(np.int32)
    return y + rng.integers(-1, 2, y.shape)


def from_luma8(y):
    return (y - 16) * 255.0 / 219.0


def selftest():
    rng = np.random.default_rng(7)
    cases = [(w, h, bpp, iw, ih) for (w, h) in ((1920, 1080), (2560, 1440), (3840, 2160)) for bpp in (8, 6) for (iw, ih) in ((2560, 1440),)]
    cases += [(1920, 1080, 8, 1536, 864), (1920, 1080, 6, 1280, 720)]
    for n, (ow, oh, bpp, iw, ih) in enumerate(cases):
        gw, gh = grid_for(ow, oh, bpp)
        if gw > iw or gh > ih:
            print('skip  %4dx%-4d %d bpp from %dx%d: grid %dx%d larger than the buffers' % (ow, oh, bpp, iw, ih, gw, gh)); continue
        mx = (rng.normal(0, 30, (ih, iw))).astype(np.float16).view('<u2')
        my = (rng.normal(0, 8, (ih, iw))).astype(np.float16).view('<u2')
        z = (10 ** rng.uniform(-4, -0.01, (ih, iw))).astype(np.float16).view('<u2')
        pic, want = encode(mx, my, z, ow, oh, bpp, lead=2, counter=200 + n)
        path = (to_luma10, from_luma10) if bpp == 8 else (to_luma8, from_luma8)
        got_h, got = decode(path[1](path[0](pic, rng)))
        assert got_h is not None, 'header not recognised'
        assert (got_h['grid_w'], got_h['grid_h'], got_h['in_w'], got_h['in_h'], got_h['bpp'], got_h['lead'], got_h['counter']) == (gw, gh, iw, ih, bpp, 2, (200 + n) & 0xFF)
        exp = want.copy(); exp[0, :TOP] = exp[1, :TOP]
        bad = int(np.count_nonzero(got != exp))
        assert bad == 0, '%d wrong samples' % bad
        dx, dy, dz = unpack32(got)
        print('PASS  %4dx%-4d %d bpp from %dx%d: grid %4dx%-4d = %7d samples, %.2f MB of %0.2f, exact through +-1 code flicker'
              % (ow, oh, bpp, iw, ih, gw, gh, gw * gh, gw * gh * (4 if bpp == 8 else 4.5) / 1e6, ow * oh * bpp / 8 / 1e6))
    for insize, grid in ((2560, 1280), (2560, 960), (2560, 1920), (2560, 640),
                        (1440, 720), (1440, 540), (1440, 1080), (1440, 360), (1536, 960), (864, 540),
                        (1280, 640), (720, 360), (1920, 960), (1080, 540)):
        s = np.arange(grid, dtype=np.int64); assert np.array_equal((s * scale_for(insize, grid)) >> 16, (s * insize) // grid), (insize, grid)
    print('PASS  the fixed-point sample step equals the exact quotient for every profile ratio')
    # a game picture or a v1 data picture must not parse as v2
    noise = rng.integers(0, 256, (1440, 2560)).astype(np.uint8)
    misses = sum(parse_header(rng.integers(0, 256, 96)) is not None for _ in range(20000))
    assert decode(noise)[0] is None and misses == 0, misses
    print('PASS  random rows never parse as a header (20,000 tries; the checks give 1 in 16.8 million by chance)')


def path_levels():
    """A capture path like the measured one: levels a little above the simple formula, steps of 3 to 4 codes, some at x.5."""
    b = np.arange(256, dtype=np.float32)
    return np.round((64.6 + b * 3.4375 + 0.4 * np.sin(b / 23.0)) * 2) / 2


def mkstream(out, w, h, pattern, frames, drop=-1):
    """Raw P010 frames <i>.raw (Y plane then UV plane, 16-bit words, code << 6), expected sample words <i>.exp for data
    pictures, and truth.txt: one line per frame 'i P' or 'i D counter'. Game buffers are 2560x1440."""
    import os
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(11); lv = path_levels(); iw, ih = 2560, 1440
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32); cy, cx = np.mgrid[0:h // 2, 0:w // 2].astype(np.float32)
    truth = open(os.path.join(out, 'truth.txt'), 'w'); counter = 0; ndata = 0; game = 0; lost = False
    for i in range(frames):
        kind = pattern[i % len(pattern)]
        if kind == 'P':
            game += 1
            y = 300 + 200 * np.sin((xx + 9 * game) / 97.0) + 120 * np.cos(yy / 61.0) + rng.normal(0, 12, (h, w))
            if game % 7 == 0: y = np.full((h, w), 940.0)                 # a flat white game picture now and then
            u = 512 + 90 * np.sin((cx + 5 * game) / 140.0); v = 512 + 70 * np.cos(cy / 90.0)
            if game % 5 == 0: u = np.full_like(u, 512.0); v = np.full_like(v, 512.0)   # a grey game picture now and then
            yq = np.clip(np.rint(y), 64, 940).astype(np.uint16); uv = np.empty((h // 2, w), np.uint16)
            uv[:, 0::2] = np.clip(np.rint(u), 64, 960); uv[:, 1::2] = np.clip(np.rint(v), 64, 960)
            truth.write('%d P\n' % i)
        else:
            new = pattern[(i - 1) % len(pattern)] == 'P'                  # first data slot after a picture: a new data picture
            if new:
                mx = rng.normal(0, 25, (ih, iw)).astype(np.float16).view('<u2'); my = rng.normal(0, 6, (ih, iw)).astype(np.float16).view('<u2')
                z = (10 ** rng.uniform(-4, -0.01, (ih, iw))).astype(np.float16).view('<u2')
                pic, want = encode(mx, my, z, w, h, 8, lead=2, counter=counter); want[0, :TOP] = want[1, :TOP]
                cur = (pic, want, counter); counter = (counter + 1) & 0xFF; ndata += 1
                lost = ndata - 1 == drop
                if lost: truth.write('%d X\n' % i); continue             # this data picture never reaches the PC ...
            elif lost:
                truth.write('%d x\n' % i); continue                      # ... and neither do its repeats
            pic, want, c = cur
            # the measured path: a level at x.5 shows as either neighbouring code; a whole-number level flickers by one code
            # now and then. The two never add up (0 byte errors in 1.41e9 measured bytes says the real path stays within one code).
            level = lv[pic]; flick = rng.random(pic.shape); whole = level == np.floor(level)
            yq = (np.floor(level + rng.random(pic.shape)) + whole * ((flick > 0.97).astype(np.float32) - (flick < 0.03))).astype(np.uint16)
            uv = np.full((h // 2, w), 512, np.uint16)
            want.astype('<u4').tofile(os.path.join(out, '%d.exp' % i)); truth.write('%d D %d\n' % (i, c))
        np.concatenate([(yq << 6).ravel(), (uv << 6).ravel()]).astype('<u2').tofile(os.path.join(out, '%d.raw' % i))
    truth.close(); print('stream', out, w, h, pattern, 'frames', frames, 'data pictures', ndata)


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == 'mkstream':
        mkstream(sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5], int(sys.argv[6]), int(sys.argv[7]) if len(sys.argv) > 7 else -1)
    else:
        selftest()

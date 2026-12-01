#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Decode one captured data picture and write what it carries as two images.

Input: a raw 2560x1440 P010 frame as the patched app writes it with dump=N in extguide.ini (Y plane, then the UV plane;
16-bit little-endian words with the 10-bit code in the top bits).
Output: <name>.motion.png (direction as colour, speed as brightness) and <name>.depth.png (near bright, far dark), both
1280x720, plus a line of numbers. Needs numpy.

  python3 view_data_picture.py FRAME.raw [--speed 32]     --speed: the speed in pixels per frame shown at full brightness
  python3 view_data_picture.py --selftest
"""
import os, struct, sys, zlib
import numpy as np

W, H, SW, SH = 2560, 1440, 1280, 720
RAMP = [  # measured luma code (10-bit) of each byte value on the tested capture path; the same table as kRamp in the Veyra patch
    64.5, 68, 71, 75, 78, 82, 85, 88.5, 92, 95, 99, 102.5, 106, 109, 113, 116,
    119.5, 123, 126, 130, 133, 136.5, 140, 143.5, 147, 150, 154, 157, 161, 164, 168, 171,
    174.5, 178, 181.5, 185, 188, 192, 195, 198.5, 202, 205.5, 209, 212, 216, 219, 223, 226,
    229.5, 233, 236.5, 240, 243, 247, 250, 253.5, 257, 260.5, 264, 267, 271, 274, 278, 281,
    284.5, 288, 291, 295, 298, 302, 305, 308.5, 312, 316, 319, 322, 326, 329, 333, 336,
    339.5, 343, 346, 350, 353, 357, 360, 363.5, 367, 370.5, 374, 377.5, 381, 384, 388, 391,
    394.5, 398, 401.5, 405, 408, 412, 415, 419, 422, 425.5, 429, 432.5, 436, 439, 443, 446,
    449.5, 453, 456.5, 460, 463.5, 467, 470, 474, 477, 480.5, 484, 487.5, 491, 494, 498, 501,
    504.5, 508, 511, 515, 518, 521.5, 525, 528.5, 532, 535, 539, 542, 546, 549, 552.5, 556,
    559.5, 563, 566.5, 570, 573, 577, 580, 584, 587, 590.5, 594, 597.5, 601, 604, 608, 611,
    614.5, 618, 621.5, 625, 628, 632, 635, 638.5, 642, 645.5, 649, 652, 656, 659, 662.5, 666,
    669.5, 673, 676, 680, 683, 687, 690, 693.5, 697, 700.5, 704, 707, 711, 714, 717.5, 721,
    724.5, 728, 731, 735, 738, 742, 745, 748.5, 752, 755.5, 759, 762, 766, 769, 772.5, 776,
    780, 783, 786.5, 790, 793.5, 797, 800, 804, 807, 810.5, 814, 817.5, 821, 824, 828, 831,
    834.5, 838, 841, 845, 848.5, 852, 855, 859, 862, 865.5, 869, 872, 876, 879, 883, 886,
    889.5, 893, 896.5, 900, 903, 907, 910, 914, 917, 920.5, 924, 927.5, 931, 934, 938, 941]


def read_luma(path):
    y = np.fromfile(path, dtype='<u2', count=W * H)
    if y.size != W * H:
        raise SystemExit('%s: not a 2560x1440 P010 frame' % path)
    return (y.reshape(H, W) >> 6).astype(np.int32)                      # 10-bit luma codes


def _tables():
    ramp = np.array(RAMP, np.float32); codes = np.arange(1024, dtype=np.float32)[:, None]
    dist = np.abs(codes - ramp[None, :])
    return dist.argmin(1).astype(np.uint32), dist.min(1) <= 1.0        # nearest byte of each code; is the code on a data level


BYTE_OF, ON_LEVEL = _tables()


def data_share(luma):
    """Share of mid-range samples within one code of a data level: 0.95 to 1.0 for a data picture, about 0.87 for anything else."""
    s = luma[4::8, 4::8].ravel(); s = s[(s >= 72) & (s <= 930)]
    return float(ON_LEVEL[s].mean()) if s.size else 0.0


def decode(luma):
    b = BYTE_OF[np.clip(luma, 0, 1023)]                                  # nearest measured data level -> byte
    b0, b1, b2, b3 = b[:SH, :SW], b[:SH, SW:], b[SH:, :SW], b[SH:, SW:]
    x12 = (b0 << 4) | (b1 >> 4)
    y12 = ((b1 & 0xF) << 8) | b2
    half = lambda bits: bits.astype('<u2').view('<f2').astype(np.float32)
    return half(x12 << 4), half(y12 << 4), half(b3 << 6)                 # motion x, motion y (pixels per frame), depth


def write_png(path, rgb):
    h, w, _ = rgb.shape
    raw = b''.join(b'\x00' + rgb[r].tobytes() for r in range(h))
    chunk = lambda tag, data: struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xFFFFFFFF)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


def motion_image(mx, my, speed):
    mag = np.hypot(mx, my)
    hue = (np.arctan2(my, mx) / (2 * np.pi)) % 1.0
    val = np.clip(mag / speed, 0, 1) ** 0.6
    i = np.floor(hue * 6).astype(int) % 6; f = hue * 6 - np.floor(hue * 6)
    p, q, t = np.zeros_like(val), val * (1 - f), val * f
    r = np.choose(i, [val, q, p, p, t, val]); g = np.choose(i, [t, val, val, q, p, p]); b = np.choose(i, [p, p, t, val, val, q])
    return (np.dstack([r, g, b]) * 255).astype(np.uint8)


def depth_image(z):
    top = np.percentile(z, 99.5) or 1.0
    v = (np.clip(z / top, 0, 1) ** 0.5 * 255).astype(np.uint8)
    return np.dstack([v, v, v])


def selftest():
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'console', 'packer'))
    import pack
    rng0 = np.random.default_rng(1)
    yy, xx = np.mgrid[0:SH, 0:SW]
    mx = ((xx - SW / 2) / 16.0).astype(np.float16); my = (10 * np.sin(yy / 40.0)).astype(np.float16)
    z = (0.0005 + 0.2 * yy / SH).astype(np.float16)
    xb, yb, zb = (a.view('<u2').astype(np.uint32) for a in (mx, my, z))
    x12 = ((xb + 8) >> 4) & 0xFFF; y12 = ((yb + 8) >> 4) & 0xFFF
    d8 = np.where(zb & 0x4000, 0xFF, ((zb + 0x20) >> 6) & 0xFF)
    p = (x12 << 20) | (y12 << 8) | d8
    for sy, sx in ((0, 0), (17, 900), (719, 1279)):                     # the vector form above against the reference, per sample
        assert int(p[sy, sx]) == pack.pack_pixel(int(xb[sy, sx]), int(yb[sy, sx]), int(zb[sy, sx]))
    byte = np.zeros((H, W), np.uint32)
    for bi, (qx, qy) in enumerate(((0, 0), (1, 0), (0, 1), (1, 1))):
        byte[qy * SH:(qy + 1) * SH, qx * SW:(qx + 1) * SW] = (p >> (8 * (3 - bi))) & 0xFF
    luma = np.floor(np.array(RAMP, np.float32)[byte] + rng0.random(byte.shape)).astype(np.int32)   # a level at x.5 shows as either neighbour
    flick = rng0.random(byte.shape); luma += (flick > 0.97).astype(np.int32) - (flick < 0.03).astype(np.int32)   # occasional one-code flicker
    dx, dy, dz = decode(luma)
    ex = (x12 << 4).astype('<u2').view('<f2').astype(np.float32)
    assert np.array_equal(dx, ex) and np.array_equal(dz, (d8 << 6).astype('<u2').view('<f2').astype(np.float32))
    ok = np.abs(mx.astype(np.float32)) > 0.5
    worst = float(np.max(np.abs(dx[ok] - mx.astype(np.float32)[ok]) / np.abs(mx.astype(np.float32)[ok])))
    assert worst < 0.01 and data_share(luma) > 0.93, (worst, data_share(luma))
    print('selftest PASS: bytes exact on the measured levels with flicker; worst motion error %.2f %%; data share %.3f' % (worst * 100, data_share(luma)))


def main():
    if '--selftest' in sys.argv:
        return selftest()
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    if not args:
        raise SystemExit(__doc__)
    speed = float(sys.argv[sys.argv.index('--speed') + 1]) if '--speed' in sys.argv else 32.0
    if '--speed' in sys.argv:
        args = [a for a in args if a != sys.argv[sys.argv.index('--speed') + 1]]
    for path in args:
        luma = read_luma(path)
        share = data_share(luma)
        if share < 0.93:
            print('%s: data share %.3f: NOT a data picture, nothing decoded' % (os.path.basename(path), share)); continue
        mx, my, z = decode(luma)
        base = os.path.splitext(path)[0]
        write_png(base + '.motion.png', motion_image(mx, my, speed))
        write_png(base + '.depth.png', depth_image(z))
        mag = np.hypot(mx, my)
        print('%s: data share %.3f; motion mean (%.2f, %.2f) px, 99th percentile speed %.1f px; depth 0 (far) on %.1f %% of samples'
              % (os.path.basename(path), share, float(mx.mean()), float(my.mean()),
                 float(np.percentile(mag, 99)), float((z == 0).mean() * 100)))


if __name__ == '__main__':
    main()

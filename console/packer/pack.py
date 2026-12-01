#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Bit-exact reference for the data picture: packing on the console and unpacking on the PC.

One source of truth for three places that must agree to the bit: the GPU packer program (packer_cs.s), the PC decoder,
and the simulator (sim_packer_cs.py).

Layout: QUADRANT. The 2560x1440 data picture is four 1280x720 quadrants; each holds one byte of every source sample.
A source sample is the game's motion (two 16-bit floats, pixels per frame) and depth (reversed, in (0,1]) at every second
pixel of its 2560x1440 buffers, read as raw bit patterns.
The packer writes into a 2_10_10_10 UINT view of the data picture, so each byte becomes an exact 10-bit code
(code = 4 * byte: 256 values, 4 codes apart, to survive a +-1 code flicker on the cable). R = G = B = code, so the picture is
pure grey and the bytes travel in luma.

32-bit pack per source sample:  [31:20]=X12  [19:8]=Y12  [7:0]=D8
  X12 = top 12 bits of motion-X fp16 (sign + 5 exponent + 6 mantissa bits), rounded
  Y12 = top 12 bits of motion-Y fp16, rounded
  D8  = depth as a 4-exponent + 4-mantissa minifloat = the middle byte of the fp16 depth (valid because reversed depth is in
        (0,1], so the fp16 sign is 0 and its top exponent bit is 0)
Quadrant (qx,qy) -> byte index bi = qy*2+qx -> byte b[bi] = (pack>>(8*(3-bi)))&0xFF.
"""
import struct

def half_to_float(h):
    return struct.unpack('<e', struct.pack('<H', h & 0xFFFF))[0]

def float_to_half_bits(x):
    return struct.unpack('<H', struct.pack('<e', max(min(x, 65504.0), -65504.0)))[0]

# ---- encode (what the packer program does), input = raw fp16 bit patterns ----
def enc_depth8(zbits):
    """4e4m minifloat of an fp16 depth in (0,1]; = middle byte, rounded, clamped."""
    if zbits & 0x4000:          # bit14 set => value >=2, not a valid depth: clamp near
        return 0xFF
    return ((zbits + 0x20) >> 6) & 0xFF   # round to nearest at the kept precision

def pack_pixel(mxbits, mybits, zbits):
    # ROUND the kept 6-mantissa-bit motion value (add half the dropped range, 8,
    # before the >>4). The +8 carries mantissa->exponent correctly inside the fp16
    # bit pattern. Rounding is ~0.75 px p95 vs ~1.4 px for truncation, and costs one
    # add in the shader; depth (enc_depth8) already rounds.
    X12 = ((mxbits + 8) >> 4) & 0xFFF
    Y12 = ((mybits + 8) >> 4) & 0xFFF
    D8  = enc_depth8(zbits)
    return ((X12 << 20) | (Y12 << 8) | D8) & 0xFFFFFFFF

def byte_of_quadrant(pack32, qx, qy):
    bi = qy * 2 + qx
    return (pack32 >> (8 * (3 - bi))) & 0xFF

def code_of_byte(b):
    return (b & 0xFF) << 2       # 0..1020 in a 10-bit UINT field, R=G=B=code

# ---- decode (what the PC side does), input = 4 bytes recovered from codes ----
def unpack_pixel(b0, b1, b2, b3):
    X12 = (b0 << 4) | (b1 >> 4)
    Y12 = ((b1 & 0xF) << 8) | b2
    mx = half_to_float((X12 << 4) & 0xFFFF)   # low 4 mantissa bits were dropped -> 0
    my = half_to_float((Y12 << 4) & 0xFFFF)
    z  = half_to_float((b3 << 6) & 0xFFFF)    # D8 back into exp4|mant4, low 6 bits 0
    return mx, my, z

def byte_of_code(code):
    return (code + 2) >> 2       # nearest; the decoder actually uses the ramp row

if __name__ == '__main__':
    import random
    rnd = random.Random(1)
    worst_m = worst_z = 0.0
    for _ in range(300000):
        mx = (10 ** rnd.uniform(-1.3, 2.6)) * rnd.choice([-1, 1])
        z  = 1.0 - 10 ** rnd.uniform(-5, -0.02)
        mxb, myb, zb = float_to_half_bits(mx), float_to_half_bits(mx*0.3), float_to_half_bits(z)
        p = pack_pixel(mxb, myb, zb)
        b = [byte_of_quadrant(p, qx, qy) for (qx, qy) in [(0,0),(1,0),(0,1),(1,1)]]
        # round-trip the codes through the exact-code path
        codes = [code_of_byte(x) for x in b]
        bb = [byte_of_code(c) for c in codes]
        assert bb == b, (b, bb)
        rmx, rmy, rz = unpack_pixel(*bb)
        worst_m = max(worst_m, abs(rmx - mx) / max(abs(mx), 1e-6))
        worst_z = max(worst_z, abs(rz - z) / max(z, 1e-6))
    print(f"exact-code round trip OK. worst motion rel {worst_m*100:.2f}%  worst depth rel {worst_z*100:.2f}%")

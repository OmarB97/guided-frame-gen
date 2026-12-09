#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""The base data program without its six-bit form (out/packer_cs_v2_8bit.bin, made by build.py) against the full
program (out/packer_cs_v2.bin): the whole data picture, bit for bit, for the 40 fps profile.

Both programs are run from their assembled bytes by the instruction-level model of sim_packer_cs_v2.py, over a
whole 1920x1080 data picture each time (motion and depth 2560x1440, grid 960x540, flag word 17: header on, six-bit
off, the only flag word the 40 fps sender accepts). Inputs are made up: there is no recording of the game's motion
and depth pictures (they exist only in GPU memory); random pictures and pictures that sit at the extremes. For every
input the two results must be equal in every colour of every pixel, with every pixel written exactly once by both.
The run prints what it exercised, and ends by removing one LIVE instruction from the shorter program: the
comparison must then fail, or the test proves nothing.

  /usr/bin/python3 sim_packer_8bit.py        # needs numpy and llvm-mc; exit 0 = PASS
"""
import struct
import sys
import time
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / 'profiles'))
import sim_packer_cs_v2 as sim  # noqa: E402
import profile_data  # noqa: E402

old = sim.old
U32 = np.uint32
OUT_W, OUT_H, IN_W, IN_H, GRID_W, GRID_H = 1920, 1080, 2560, 1440, 960, 540
FLAGS = profile_data.standard_values('1080p120-40fps')['flags']
assert FLAGS & 2 == 0 and FLAGS & 1, 'the 40 fps profile has the header and not the six-bit form'
GX, GY = (GRID_W + 7) // 8, (GRID_H + 7) // 8


def crc8(words, count):
    crc = 0
    for i in range(count):
        v = (words[i // 4] >> (24 - 8 * (i % 4))) & 255
        for bit in range(8):
            top = ((crc >> 7) ^ (v >> (7 - bit))) & 1
            crc = (crc << 1) & 255
            if top:
                crc ^= 7
    return crc


def table(counter, pieces_table=None):
    """The table as the 40 fps sender writes it: the profile's own three header words with the frame counter, and
    for pieces_table 0..2 the pieces bit and table number with the header check worked out again."""
    t, _ = sim.table_for(OUT_W, OUT_H, IN_W, IN_H, GRID_W, GRID_H, FLAGS, counter)
    t = bytearray(t)
    h0, h1, h2 = profile_data.standard_values('1080p120-40fps')['header_static']
    if pieces_table is None:
        top = h2 & 0xffff0000
    else:
        top = (h2 & 0xff000000) | 0x08000000 | (pieces_table << 25)
        top |= crc8((h0, h1, top), 9) << 16
    struct.pack_into('<3I', t, 0x74, h0, h1, top | ((counter & 255) << 8) | ((counter ^ 255) & 255))
    return bytes(t)


def textures(motion, depth_f16):
    depth = depth_f16.astype(np.float16).astype(np.float32).view(U32)
    return {sim.MOTION_BASE: {'fmt': 29, 'arr': old.no_nan16(motion)},
            sim.DEPTH_BASE: {'fmt': 22, 'arr': depth}}


def inputs():
    """(name, motion as raw 16-bit halves, depth) for the 40 fps profile."""
    shape = (IN_H, IN_W)
    rng = np.random.default_rng(20261203)
    for seed in (1, 2):
        _, _, tex = sim.synthetic_inputs(IN_W, IN_H, seed)
        yield 'random %d' % seed, tex
    zero = np.zeros(shape + (2,), np.uint16)
    yield 'all zero', textures(zero, np.zeros(shape, np.float16))
    yield 'largest motion, depth 1', textures(np.full(shape + (2,), 0x7bff, np.uint16), np.ones(shape, np.float16))
    yield 'largest negative motion, smallest depth', textures(np.full(shape + (2,), 0xfbff, np.uint16),
                                                              np.full(shape, 6e-8, np.float16))
    halves = rng.choice(np.array([0x0000, 0x8000, 0x0001, 0x03ff, 0x0400, 0x3c00, 0xbc00, 0x7bff, 0xfbff, 0x0008,
                                  0x0007, 0x000f, 0x7bf8, 0x7bf7], np.uint16), shape + (2,))
    depths = rng.choice(np.array([0.0, 1.0, 0.5, 2.0, 60000.0, 6e-8, 1.0 - 2 ** -11, 2.0 - 2 ** -10, 0.99951172],
                                 np.float16), shape)
    yield 'corner values mixed', textures(halves, depths)
    raw = rng.integers(0, 65536, shape + (2,)).astype(np.uint16)
    yield 'every half pattern, depth over the whole range', textures(
        raw, (10 ** rng.uniform(-7, 4.7, shape)).astype(np.float16))


def run(program, tab, tex):
    m = sim.run(program, GX, GY, tab, tex, OUT_W, OUT_H)
    return m.uav.copy(), m.count.copy(), m.oob


def planes(picture):
    """The four byte planes of a data picture (2 x 2 placement), as bytes."""
    code = picture[..., 0] >> U32(2)
    return [code[y:y + GRID_H, x:x + GRID_W] for y in (0, GRID_H) for x in (0, GRID_W)]


def main():
    full, full_sha = sim.load_program('packer_cs_v2.bin')
    short, short_sha = sim.load_program('packer_cs_v2_8bit.bin')
    print('full program %d instructions %s; without the six-bit form %d instructions %s' %
          (len(full), full_sha[:12], len(short), short_sha[:12]))
    start = time.time()
    zero_picture = None
    cases = 0
    for index, (name, tex) in enumerate(inputs()):
        for tab_name, tab in (('header as sent', table(193 + index)),
                              ('header with the pieces bit, table %d' % (index % 3), table(40 + index, index % 3))):
            a, a_count, a_oob = run(full, tab, tex)
            b, b_count, b_oob = run(short, tab, tex)
            same = bool(np.array_equal(a, b) and np.array_equal(a_count, b_count) and a_oob == b_oob == 0
                        and (b_count == 1).all())
            if name == 'all zero' and zero_picture is None:
                zero_picture = b.copy()
            p = planes(b)
            kinds = ', '.join('plane %d: %d of 256 values, %.1f %% at 0, %.1f %% at 255'
                              % (i, len(np.unique(q)), 100 * (q == 0).mean(), 100 * (q == 255).mean())
                              for i, q in enumerate(p))
            print('%s  %-46s %-36s %s' % ('PASS' if same else 'FAIL', name, tab_name, kinds), flush=True)
            if not same:
                where = np.argwhere(a != b)
                raise SystemExit('FAIL: the two programs differ, first at %s' % (where[0] if len(where) else 'counts'))
            cases += 1
            if index >= 2 and tab_name != 'header as sent':
                continue
    # how far the inputs moved the picture away from the all-zero one
    _, _, tex = sim.synthetic_inputs(IN_W, IN_H, 1)
    b, _, _ = run(short, table(193), tex)
    z, _, _ = run(short, table(193), next(t for n, t in inputs() if n == 'all zero'))
    bits = int(np.unpackbits((b[..., 0] ^ z[..., 0]).astype('>u4').view(np.uint8)).sum())
    print('a random input differs from the all-zero input in %d of %d output bits (10 a pixel)'
          % (bits, OUT_W * OUT_H * 10))
    # one deliberate breakage: a live instruction removed from the shorter program
    for victim in ('v_add_nc_u32_e32 v6, 8, v6', 'v_lshlrev_b32_e32 v62, 2, v60'):
        hit = [i for i, line in enumerate(short) if ' '.join(line.split()) == victim]
        if len(hit) != 1:
            raise SystemExit('FAIL: breakage line %r found %d times' % (victim, len(hit)))
        broken = short[:hit[0]] + short[hit[0] + 1:]
        a, _, _ = run(full, table(193), tex)
        c, _, _ = run(broken, table(193), tex)
        differ = int(np.count_nonzero(a != c))
        print('breakage, live instruction %r removed: %d values differ -> %s'
              % (victim, differ, 'caught' if differ else 'NOT CAUGHT'))
        if not differ:
            raise SystemExit('FAIL: the comparison did not notice a removed live instruction')
    print('PASS: %d whole data pictures equal bit for bit, both breakages caught (%.0f s)' % (cases, time.time() - start))


if __name__ == '__main__':
    main()

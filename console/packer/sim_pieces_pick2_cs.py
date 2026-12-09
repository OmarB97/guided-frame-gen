#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Run the disassembled pieces_pick2_cs program (one or two pictures from one pass) over whole synthetic pictures.

It uses the machine model and the references of sim_pick_model.py and adds what this program needs: a second
output picture, s_mov_b32, s_andn2_b32, s_bitcmp0_b32, and a branch back to an earlier instruction. A branch must
follow a bit test with no other scalar arithmetic between them (that would change the condition on the console).

Checked, on synthetic pictures:
  - form word 0 and 1 (one picture): the output equals the reference, texel for texel, every texel is written
    exactly once, and the second output descriptor is never read (the argument block ends before it; a read stops
    the run); with form word 1 the colour form's own conditions hold as well (brightness of the mix within half a
    code, colour of the plain mean within one code wherever that is in range, the mix sent where it is not);
  - form word 2 and 3 (two pictures): the first output is the reference for the weights as given, the second the
    reference for the four weights in the opposite order; a pick of pixel k gives pixel k and pixel 3 - k exactly;
    every texel of both pictures is written exactly once;
  - the output descriptor's registers are loaded for the second picture only after the wait for the first store
    (s_waitcnt_depctr; the model stops the run otherwise);
  - two deliberate faults (a weight not swapped for the second picture; that wait taken out) must be caught.

  sim_pieces_pick2_cs.py            # full run (one case at 1920x1080); exit 0 = PASS
  sim_pieces_pick2_cs.py --smoke    # small sizes only
"""
import struct
import sys
import time

import numpy as np

import sim_pick_model as one

old, v2, U32 = one.old, one.v2, np.uint32
UAV2_BASE = 0x2030000000
SCALAR_ARITHMETIC = ('s_and_b32', 's_lshr_b32', 's_bfe_u32', 's_andn2_b32')


class Machine(one.Machine):
    def step(self, op, a, mods):
        if op == 's_mov_b32':
            self.swrite(a[0], self.sread(a[1]))
        elif op == 's_andn2_b32':
            self.swrite(a[0], self.sread(a[1]) & ~self.sread(a[2]))
        elif op == 's_bitcmp0_b32':
            clear = ((self.sread(a[0]) >> (self.sread(a[1]) & U32(31))) & U32(1)) == 0
            if clear.any() != clear.all():
                old.die('s_bitcmp0_b32 differs between waves')
            self.scc = bool(clear.all())
            return True
        else:
            done = super().step(op, a, mods)
            if op in SCALAR_ARITHMETIC:
                self.scc = None
            return done
        if op in SCALAR_ARITHMETIC:
            self.scc = None      # the console's condition bit now holds this result, not the last test
        return True

    def s_load(self, op, a, mods):
        # a store's descriptor registers may only be loaded again after the wait for that store
        if self.stores and a[0][1] <= 19 and a[0][2] >= 12 and not self.waited:
            old.die('the output descriptor is loaded again without s_waitcnt_depctr after the store')
        return super().s_load(op, a, mods)

    def store(self, a, mods):
        desc = old.tdesc(self.scalar_uniform(a[2], 8))
        if desc['base'] != UAV2_BASE:
            self.stores.append(1)
            return super().store(a, mods)
        self.stores.append(2)
        keep = (old.UAV_BASE, self.uav, self.count)
        old.UAV_BASE, self.uav, self.count = UAV2_BASE, self.uav2, self.count2
        try:
            super().store(a, mods)
        finally:
            old.UAV_BASE, self.uav, self.count = keep


def run(code, src, weights, out_w, out_h, form):
    in_h, in_w = src.shape[:2]
    assert (in_w, in_h) == (2 * out_w, 2 * out_h)
    table = bytearray(0x80 if form & 2 else 0x48)   # without bit 1 the block ends before the second descriptor
    struct.pack_into('<8I', table, 0x00, *one.descriptor(one.SRC_BASE, in_w, in_h))
    struct.pack_into('<8I', table, 0x20, *one.descriptor(old.UAV_BASE, out_w, out_h))
    w0, w1, w2, w3 = weights
    struct.pack_into('<II', table, 0x40, w0 | w1 << 8 | w2 << 16 | w3 << 24, form)
    if form & 2:
        struct.pack_into('<8I', table, 0x60, *one.descriptor(UAV2_BASE, out_w, out_h))
    old.W, old.H = out_w, out_h
    m = Machine(out_w // 8, out_h // 8, bytes(table), {one.SRC_BASE: {'fmt': one.FMT, 'arr': src}}, 0, out_w,
                out_h, one.FMT)
    m.src_size, m.scc, m.stores, m.waited = (in_w, in_h), None, [], False
    m.uav2, m.count2 = np.zeros_like(m.uav), np.zeros_like(m.count)
    at = one.addresses(code)
    index, steps = 0, 0
    while True:
        if index >= len(code):
            old.die('no s_endpgm')
        steps += 1
        if steps > 4 * len(code):
            old.die('the program does not end')
        line = code[index]
        name = line.split()[0]
        if name in ('s_cbranch_scc1', 's_cbranch_scc0', 's_branch'):
            if name != 's_branch' and m.scc is None:
                old.die('branch without a fresh bit test before it')
            if name == 's_branch' or m.scc == (name == 's_cbranch_scc1'):
                distance = int(line.split()[1], 0) & 0xffff
                target = at[index] + 4 + 4 * (distance - 0x10000 if distance & 0x8000 else distance)
                if target not in at:
                    old.die('branch target %#x is not an instruction' % target)
                index = at.index(target)
            else:
                index += 1
            continue
        if name == 's_waitcnt_depctr':             # the base model's reader does not know its operand
            if line.split()[1:] != ['depctr_vm_vsrc(0)'] or m.stores != [1]:
                old.die('s_waitcnt_depctr in another form or place than after the first store')
            m.waited = True
            index += 1
            continue
        op, args, mods = old.parse(line)
        if not m.step(op, args, mods):
            if index != len(code) - 1:
                old.die('s_endpgm before program end')
            break
        index += 1
    return m


def expected(src, weights, colour):
    return one.colour_reference(src, weights)[0] if colour else one.reference(src, weights)


def check(name, code, src, weights, out_w, out_h, form, expect_fail=False):
    t0 = time.time()
    try:
        m = run(code, src, weights, out_w, out_h, form)
        first = int((m.uav != expected(src, weights, form & 1)).any(axis=-1).sum())
        ok = first == 0 and bool((m.count == 1).all()) and m.oob == 0
        msg = 'first picture: differing texels %d' % first
        if form & 2:
            second = int((m.uav2 != expected(src, weights[::-1], form & 1)).any(axis=-1).sum())
            ok = ok and second == 0 and bool((m.count2 == 1).all()) and m.stores == [1, 2]
            msg += '; second picture: differing texels %d' % second
            if sum(weights) == 16 and max(weights) == 16 and not form & 1:
                k = weights.index(16)
                exact = (np.array_equal(m.uav[..., :3], src[k >> 1::2, k & 1::2, :3]) and
                         np.array_equal(m.uav2[..., :3], src[(3 - k) >> 1::2, (3 - k) & 1::2, :3]))
                ok = ok and exact
                msg += '; pixel %d and pixel %d exactly: %s' % (k, 3 - k, exact)
        else:
            ok = ok and m.stores == [1] and not m.count2.any()
            if form & 1:
                lum, col, share, fb_ok, bounds, in_range = one.colour_properties(src, weights, m.uav)
                kept = (lum <= 0.5 + 1e-9 and col <= 1.0 + 1e-9 and fb_ok and bounds and
                        bool(np.array_equal(~in_range, one.colour_reference(src, weights)[1])))
                ok = ok and kept
                msg += ('; brightness against the mix at most %.3f code, colour against the mean at most %.3f, mix '
                        'sent instead on %.4f %% of pixels: %s' % (lum, col, share, kept))
    except SystemExit as e:
        ok, msg = False, 'stopped: %s' % e
    word = ('PASS' if ok else 'FAIL') if not expect_fail else ('caught' if not ok else 'NOT CAUGHT')
    print('%s  %s (%dx%d): %s [%.1fs]' % (word, name, out_w, out_h, msg, time.time() - t0), flush=True)
    return ok != expect_fail


def main():
    smoke = '--smoke' in sys.argv
    code, sha = v2.load_program('pieces_pick2_cs.bin')
    print('program: %d instructions, sha256 %s' % (len(code), sha))
    rng = np.random.default_rng(20261207)
    sw, sh = 256, 128
    big_w, big_h = (256, 128) if smoke else (1920, 1080)
    picks = [(16, 0, 0, 0), (0, 16, 0, 0), (0, 0, 16, 0), (0, 0, 0, 16)]
    soft = [(10, 2, 2, 2), (2, 2, 2, 10), (2, 10, 2, 2), (2, 2, 10, 2)]
    small = one.random_src(rng, 2 * sw, 2 * sh)
    near = one.random_src(rng, 2 * sw, 2 * sh)
    base = rng.integers(40, 980, (sh, sw, 3), dtype=np.uint32)
    for dy in (0, 1):
        for dx in (0, 1):
            near[dy::2, dx::2, :3] = (base + rng.integers(-40, 41, (sh, sw, 3))).astype(U32)
    results = []
    for form in (0, 1):
        for wts in [(4, 4, 4, 4)] + picks + soft + [(1, 3, 5, 7)]:
            for label, src in (('random codes', small), ('neighbours within 40 codes', near)):
                results.append(check('1 one picture, form %d, %s, %s' % (form, label, ','.join(map(str, wts))), code,
                                     src, wts, sw, sh, form))
    for form in (2, 3):
        for wts in picks + soft + [(1, 3, 5, 7)]:
            for label, src in (('random codes', small), ('neighbours within 40 codes', near)):
                results.append(check('2 two pictures, form %d, %s, %s' % (form, label, ','.join(map(str, wts))), code,
                                     src, wts, sw, sh, form))
    src = one.random_src(rng, 2 * big_w, 2 * big_h)
    results.append(check('3 two pictures, full size, form 2, pick 0,16,0,0', code, src, (0, 16, 0, 0), big_w, big_h, 2))
    results.append(check('3 two pictures, full size, form 3, pick 0,0,16,0', code, src, (0, 0, 16, 0), big_w, big_h, 3))
    del src
    hit = [i for i, line in enumerate(code) if line.split()[:3] == ['s_mov_b32', 's22,', 's25']]
    if len(hit) != 1:
        print('FAIL  breakage line not found exactly once')
        results.append(False)
    else:
        broken = list(code)
        broken[hit[0]] = 's_mov_b32 s22, s22'
        results.append(check('4 breakage: the first weight is not swapped for the second picture', broken, small,
                             (16, 0, 0, 0), sw, sh, 2, expect_fail=True))
    broken = [line for line in code if not line.startswith('s_waitcnt_depctr')]
    if len(broken) != len(code) - 1:
        print('FAIL  the wait after the first store was not found exactly once')
        results.append(False)
    else:
        results.append(check('5 breakage: the wait after the first store taken out', broken, small, (16, 0, 0, 0), sw,
                             sh, 2, expect_fail=True))
    ok = all(results)
    print('%s: %d of %d cases pass' % ('PASS' if ok else 'FAIL', sum(results), len(results)))
    return 0 if ok else 1


if __name__ == '__main__':
    with np.errstate(over='ignore', invalid='ignore'):
        sys.exit(main())

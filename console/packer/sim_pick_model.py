#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""The machine model and the references for the pieces program (pieces_pick2_cs.s); sim_pieces_pick2_cs.py runs them.

The model is the v2 machine model (sim_packer_cs_v2.py, itself sim_machine.py plus extras) with what the pieces
program needs: s_load_dwordx16 / s_load_dword from the argument block, s_and_b32, s_bfe_u32, s_lshr_b32,
v_mad_u32_u24, and image_load of a 2_10_10_10 UINT picture (dmask 0x7 returns three registers of raw codes).
Anything else not modelled stops the run. The model also checks:
  - every register read was written first (only s0-s3 and v0-v1 come from the hardware);
  - no scalar-load or texture result is read before the matching s_waitcnt;
  - a read outside the argument block stops the run;
  - the source descriptor is 2D, single-mip, format 54, the expected size and address; every load coordinate is
    inside the source;
  - no store falls outside the output; stored codes fit 10 bits and the 4th channel is 0.
References: plain numpy on the source array, independent of the machine model:
  out = (w0*p(2x,2y) + w1*p(2x+1,2y) + w2*p(2x,2y+1) + w3*p(2x+1,2y+1) + 8) >> 4
per colour channel, the 4th channel 0 (reference), and the colour form in whole numbers (colour_reference) with
its conditions worked out in real numbers (colour_properties). All pictures are synthetic.
"""
import os
import shutil
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
if 'LLVM_MC' not in os.environ and shutil.which('llvm-mc') is None:
    os.environ['LLVM_MC'] = '/opt/homebrew/opt/llvm/bin/llvm-mc'
import sim_machine as old  # noqa: E402
import sim_packer_cs_v2 as v2  # noqa: E402

U32 = np.uint32
SRC_BASE = 0x2010000000
ARG_SIZE = 0x48
KR, KG, KB = 4304, 11108, 972      # brightness weights of the colour form, out of 16384
FMT = 54


class Machine(v2.Machine):
    """The v2 ISA model plus the instructions the pieces picture needs."""

    # scalar helpers (scalar values are one per wave)
    def sread(self, o):
        if o[0] == 'imm':
            return np.full(self.nW, o[1], dtype=U32)
        if o[0] != 's' or o[1] != o[2]:
            old.die('scalar source %r not modelled' % (o,))
        if o[1] not in self.sdef:
            old.die('s%d read before written' % o[1])
        if o[1] in self.pend_s:
            old.die('s%d read before s_waitcnt lgkmcnt' % o[1])
        return self.S[o[1]]

    def swrite(self, o, val):
        if o[0] != 's' or o[1] != o[2]:
            old.die('scalar destination %r not modelled' % (o,))
        self.S[o[1]] = np.broadcast_to(np.asarray(val, dtype=U32), (self.nW,))
        self.sdef.add(o[1])

    def s_load(self, op, a, mods):
        n = {'s_load_dword': 1, 's_load_dwordx2': 2, 's_load_dwordx4': 4, 's_load_dwordx8': 8,
             's_load_dwordx16': 16}[op]
        dst, base, off = a
        if base != ('s', 0, 1) or dst[2] - dst[1] + 1 != n:
            old.die('%s operands %r' % (op, a))
        if 'glc' not in mods or 'dlc' not in mods:
            old.die('%s without glc dlc' % op)
        lo, hi = self.scalar_uniform(base, 2)
        offset = 0 if off[0] == 'null' else off[1]
        rel = ((hi << 32) | lo) + offset - old.TABLE_VA
        if rel < 0 or rel + 4 * n > len(self.table) or rel % 4:
            old.die('%s reads outside the argument block: +%#x' % (op, rel))
        for i, word in enumerate(struct.unpack_from('<%dI' % n, self.table, rel)):
            self.S[dst[1] + i] = word
            self.sdef.add(dst[1] + i)
            self.pend_s.add(dst[1] + i)

    def step(self, op, a, mods):
        if op in ('s_load_dword', 's_load_dwordx2', 's_load_dwordx4', 's_load_dwordx8', 's_load_dwordx16'):
            self.s_load(op, a, mods)
        elif op == 's_cmp_eq_u32':
            same = self.sread(a[0]) == self.sread(a[1])
            if same.any() != same.all():
                old.die('s_cmp_eq_u32 differs between waves: a branch on it is not modelled')
            self.scc = bool(same.all())
        elif op in ('v_mad_i32_i24', 'v_mul_i32_i24_e32'):
            def sext24(o):
                x = (np.asarray(self.rv(o), dtype=U32) & U32(0xffffff)).astype(np.int64)
                return (x ^ 0x800000) - 0x800000
            dst, x, y = a[0], sext24(a[1]), sext24(a[2])
            z = np.asarray(self.rv(a[3]), dtype=U32).astype(np.int64) if op == 'v_mad_i32_i24' else 0
            self.wv(dst, ((x * y + z) & 0xffffffff).astype(U32))
        elif op == 'v_add3_u32':
            self.wv(a[0], self.rv(a[1]) + self.rv(a[2]) + self.rv(a[3]))
        elif op == 'v_max3_u32':
            self.wv(a[0], np.maximum(np.maximum(self.rv(a[1]), self.rv(a[2])), self.rv(a[3])))
        elif op == 'v_cmp_gt_u32_e32':
            self.set_mask(a[0], (np.asarray(self.rv(a[1]), dtype=U32) > self.rv(a[2])) & self.exec)
        elif op == 'v_cndmask_b32_e32':
            return super().step('v_cndmask_b32_e64', a, mods)
        elif op == 's_and_b32':
            self.swrite(a[0], self.sread(a[1]) & self.sread(a[2]))
        elif op == 's_lshr_b32':
            self.swrite(a[0], self.sread(a[1]) >> (self.sread(a[2]) & U32(31)))
        elif op == 's_bfe_u32':
            field = self.sread(a[2])
            off, width = field & U32(31), (field >> U32(16)) & U32(0x7f)
            if (width > 31).any():
                old.die('s_bfe_u32 width > 31 not modelled')
            self.swrite(a[0], (self.sread(a[1]) >> off) & ((U32(1) << width) - U32(1)))
        elif op == 'v_mad_u32_u24':
            x = (self.rv(a[1]) & U32(0xffffff)).astype(np.uint64)
            y = (self.rv(a[2]) & U32(0xffffff)).astype(np.uint64)
            z = np.asarray(self.rv(a[3]), dtype=U32).astype(np.uint64)
            self.wv(a[0], ((x * y + z) & np.uint64(0xffffffff)).astype(U32))
        else:
            return super().step(op, a, mods)
        return True

    def load(self, a, mods):
        dst, addr, t = a
        if mods.get('dim') != 'SQ_RSRC_IMG_2D' or addr[2] - addr[1] != 1:
            old.die('load form')
        desc = old.tdesc(self.scalar_uniform(t, 8))
        if desc['type'] != 9 or desc['base_level'] != 0 or desc['last_level'] != 0:
            old.die('source T# %r is not a single-mip 2D texture' % (desc,))
        if desc['fmt'] != FMT or desc['dst'] != (4, 5, 6, 7) or desc['base'] != SRC_BASE:
            old.die('source T# %r is not the 2_10_10_10 UINT source picture' % (desc,))
        tex = self.tex.get(desc['base']) or old.die('no texture at %#x' % desc['base'])
        if tex['fmt'] != FMT or tex['arr'].shape[:2] != (desc['h'], desc['w']):
            old.die('texture / T# mismatch')
        if (desc['w'], desc['h']) != self.src_size:
            old.die('source T# size %dx%d is not the expected %dx%d' %
                    ((desc['w'], desc['h']) + tuple(self.src_size)))
        dmask = int(mods['dmask'], 16)
        if dmask != 0x7 or dst[2] - dst[1] + 1 != 3:
            old.die('load dmask / destination count')
        x = self.rv(('v', addr[1], addr[1]))
        y = self.rv(('v', addr[1] + 1, addr[1] + 1))
        if ((x >= desc['w']) | (y >= desc['h']))[self.exec].any():
            old.die('image_load coordinate outside the source')
        xs = np.where(self.exec, x, 0).astype(np.int64)
        ys = np.where(self.exec, y, 0).astype(np.int64)
        px = tex['arr'][ys, xs]
        for c in range(3):
            k = dst[1] + c
            self.wv(('v', k, k), px[..., c].astype(U32))
            self.pend_v.add(k)


def descriptor(base, w, h):
    """Descriptor words as the real sender builds them."""
    d = old.make_uav_tdesc(base, w, h, FMT)
    d[3] = 0x91B00FAC
    d[5] = 0x00700000
    t = old.tdesc(d)
    assert (t['base'], t['fmt'], t['w'], t['h'], t['dst'], t['type']) == \
        (base, FMT, w, h, (4, 5, 6, 7), 9)
    return d


def addresses(code):
    """Byte address of every instruction of the disassembly (for the two scalar branches of the program)."""
    import subprocess
    asm = subprocess.run([old.MC, *old.TRIPLE, '-show-encoding'], input='\n'.join(code) + '\n',
                         capture_output=True, text=True)
    if asm.returncode or 'error' in asm.stderr:
        old.die('re-assembly for instruction sizes: ' + asm.stderr.strip())
    import re
    sizes = [len(m.group(1).split(',')) for m in re.finditer(r'encoding: \[([^\]]*)\]', asm.stdout)]
    if len(sizes) != len(code):
        old.die('instruction count changed in re-assembly')
    at, out = 0, []
    for size in sizes:
        out.append(at)
        at += size
    return out


def reference(src, weights):
    p = src[..., :3].astype(np.int64)
    w0, w1, w2, w3 = weights
    s = (w0 * p[0::2, 0::2] + w1 * p[0::2, 1::2] +
         w2 * p[1::2, 0::2] + w3 * p[1::2, 1::2] + 8) >> 4
    out = np.zeros(src.shape[:2], np.int64)[::2, ::2][..., None].repeat(4, axis=-1)
    out[..., :3] = s
    out[..., 3] = 0
    return out.astype(U32)


def colour_reference(src, weights):
    """Colour form 1 in whole numbers, as the program's header comment states it. Returns (out, fell_back)."""
    p = src[..., :3].astype(np.int64)
    quad = (p[0::2, 0::2], p[0::2, 1::2], p[1::2, 0::2], p[1::2, 1::2])
    total = quad[0] + quad[1] + quad[2] + quad[3]
    m8 = sum(w * q for w, q in zip(weights, quad)) + 8
    e = m8 - 4 * total
    d = KR * e[..., 0] + KG * e[..., 1] + KB * e[..., 2]
    cand = (65536 * total + d[..., None]) >> 18
    bad = ((cand < 0) | (cand > 1023)).any(axis=-1)
    out = np.where(bad[..., None], m8 >> 4, cand)
    full = np.zeros(out.shape[:2] + (4,), np.int64)
    full[..., :3] = out
    return full.astype(U32), bad


def colour_properties(src, weights, got):
    """The ruling's own conditions, worked out in real numbers and not through the whole-number form above:
    brightness of what is sent against the brightness of the mix (the mix before any rounding), the colour of what
    is sent against the colour of the plain mean wherever the candidate was in range, and the range itself."""
    p = src[..., :3].astype(np.float64)
    quad = (p[0::2, 0::2], p[0::2, 1::2], p[1::2, 0::2], p[1::2, 1::2])
    mix = sum(w * q for w, q in zip(weights, quad)) / 16.0
    mean = (quad[0] + quad[1] + quad[2] + quad[3]) / 4.0
    k = np.array([KR, KG, KB], np.float64) / 16384.0
    lum = lambda x: (x * k).sum(axis=-1)
    cand = mean + (lum(mix) - lum(mean))[..., None]
    rounded = np.floor(cand + 0.5)
    in_range = ((rounded >= 0) & (rounded <= 1023)).all(axis=-1)
    out = got[..., :3].astype(np.float64)
    worst_lum = float(np.abs(lum(out) - lum(mix)).max())
    colour_gap = np.abs((out - lum(out)[..., None]) - (mean - lum(mean)[..., None]))
    worst_colour = float(colour_gap[in_range].max()) if in_range.any() else 0.0
    fallback_is_mix = bool(np.array_equal(out[~in_range], np.floor(mix[~in_range] + 0.5)))
    in_bounds = bool((got[..., :3] <= 1023).all() and not got[..., 3].any())
    return worst_lum, worst_colour, 100.0 * (~in_range).mean(), fallback_is_mix, in_bounds, in_range


def random_src(rng, w, h):
    s = rng.integers(0, 1024, (h, w, 4), dtype=np.uint32)
    s[..., 3] = rng.integers(0, 4, (h, w), dtype=np.uint32)
    return s

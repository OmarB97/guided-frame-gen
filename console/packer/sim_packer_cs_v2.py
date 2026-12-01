#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Run the disassembled v2 packer over whole synthetic frames.

Checks every output code against the independent pack2.py reference. The
Standard profile is also compared with the assembled v1 program. All texture
descriptors are synthetic; no bytes from a game executable are used.
"""
import gc
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
import time

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import sim_packer_cs as old  # noqa: E402

for path in (HERE / 'pack2.py', HERE.parents[1] / 'reference' / 'pack2.py',
             HERE.parents[2] / 'pack2.py'):
    if path.is_file():
        sys.path.insert(0, str(path.parent))
        break
else:
    raise SystemExit('sim_packer_cs_v2: pack2.py reference is missing')
import pack2  # noqa: E402

U32 = np.uint32
MOTION_BASE = 0x2010000000
DEPTH_BASE = 0x2020000000
OUTPUT_BASE = old.UAV_BASE


class Machine(old.Machine):
    """The v1 ISA model plus the v2 instructions and a 64-VGPR register file."""

    def __init__(self, gx, gy, table, tex, seed, out_w, out_h, out_fmt=54):
        self.nW = gx * gy
        self.V = np.empty((64, self.nW, 64), U32)
        self.S = np.empty((108, self.nW), U32)
        lane = np.arange(64, dtype=U32)
        self.V[0] = np.broadcast_to(lane % 8, (self.nW, 64))
        self.V[1] = np.broadcast_to(lane // 8, (self.nW, 64))
        wave = np.arange(self.nW, dtype=U32)
        self.S[0] = old.TABLE_VA & 0xffffffff
        self.S[1] = old.TABLE_VA >> 32
        self.S[2] = wave % gx
        self.S[3] = wave // gx
        self.vdef, self.sdef = {0, 1}, {0, 1, 2, 3}
        self.pend_s, self.pend_v = set(), set()
        self.masks = {}
        self.exec = np.ones((self.nW, 64), bool)
        self.table, self.tex, self.hi_policy = table, tex, 'keep'
        self.uav = np.zeros((out_h, out_w, 4), U32)
        self.count = np.zeros((out_h, out_w), np.uint8)
        self.oob = 0
        self.out_fmt = out_fmt

    def step(self, op, a, mods):
        if op == 'v_mul_lo_u32':
            self.wv(a[0], self.rv(a[1]) * self.rv(a[2]))
        elif op == 'v_xor_b32_e32':
            self.wv(a[0], self.rv(a[1]) ^ self.rv(a[2]))
        elif op in ('v_cmp_eq_u32_e32', 'v_cmp_eq_u32_e64'):
            self.set_mask(a[0], (self.rv(a[1]) == self.rv(a[2])) & self.exec)
        elif op == 'v_cmp_ne_u32_e64':
            self.set_mask(a[0], (self.rv(a[1]) != self.rv(a[2])) & self.exec)
        elif op == 's_mov_b64':
            if a[0] != ('exec',):
                old.die('s_mov_b64 destination is not exec')
            self.exec = self.mask(a[1]).copy()
        else:
            return super().step(op, a, mods)
        return True

    def store(self, a, mods):
        if self.out_fmt == 54:
            return super().store(a, mods)
        if self.out_fmt != 60 or mods.get('dim') != 'SQ_RSRC_IMG_2D' or \
                int(mods.get('dmask', '0'), 16) != 0xF:
            old.die('SDR store form')
        data, addr, t = a
        if data[2] - data[1] != 3 or addr[2] - addr[1] != 1:
            old.die('SDR store operands')
        desc = old.tdesc(self.scalar_uniform(t, 8))
        if (desc['fmt'], desc['type'], desc['dst'], desc['base']) != \
                (60, 9, (4, 5, 6, 7), old.UAV_BASE) or \
                (desc['w'], desc['h']) != (old.W, old.H):
            old.die('SDR UAV T# is not 8_8_8_8_UINT')
        x = self.rv(('v', addr[1], addr[1]))
        y = self.rv(('v', addr[1] + 1, addr[1] + 1))
        channels = [self.rv(('v', i, i)) for i in range(data[1], data[1] + 4)]
        in_bounds = (x < old.W) & (y < old.H)
        self.oob += int((self.exec & ~in_bounds).sum())
        mask = self.exec & in_bounds
        if any((channel[mask] > 255).any() for channel in channels):
            old.die('SDR store value exceeds one byte')
        xs, ys = x[mask].astype(np.int64), y[mask].astype(np.int64)
        self.uav[ys, xs] = np.stack([channel[mask] for channel in channels], axis=-1)
        np.add.at(self.count, (ys, xs), 1)


def load_program(name):
    code = (HERE / 'out' / name).read_bytes()
    import subprocess
    dis = subprocess.run([old.MC, '--disassemble', *old.TRIPLE],
                         input=' '.join('0x%02x' % b for b in code),
                         capture_output=True, text=True)
    if dis.returncode or dis.stderr.strip():
        old.die('disassembly: ' + dis.stderr.strip())
    lines = [line.strip() for line in dis.stdout.splitlines()
             if line.strip() and not line.strip().startswith('.')]
    return lines, hashlib.sha256(code).hexdigest()


def words_from_bits(bits):
    assert len(bits) == 96
    return [sum(int(bit) << (31 - j) for j, bit in enumerate(bits[i:i+32]))
            for i in (0, 32, 64)]


def table_for(out_w, out_h, in_w, in_h, grid_w, grid_h, flags, counter,
              out_fmt=54):
    t = bytearray(0x80)
    for offset, base, w, h, fmt in (
        (0, MOTION_BASE, in_w, in_h, 29),
        (0x20, DEPTH_BASE, in_w, in_h, 22),
        (0x40, OUTPUT_BASE, out_w, out_h, out_fmt)):
        struct.pack_into('<8I', t, offset, *old.make_uav_tdesc(base, w, h, fmt))
    scale_x = pack2.scale_for(in_w, grid_w)
    scale_y = pack2.scale_for(in_h, grid_h)
    bits = pack2.header_bits(6 if flags & 2 else 8, (grid_w, grid_h),
                             (in_w, in_h), 2, counter)
    hw = words_from_bits(bits)
    struct.pack_into('<8I', t, 0x60, scale_x, scale_y, grid_w, grid_h,
                     flags, *hw)
    return bytes(t), (scale_x, scale_y)


def synthetic_inputs(in_w, in_h, seed):
    rng = np.random.default_rng(seed)
    motion = old.no_nan16(rng.integers(0, 65536, (in_h, in_w, 2)))
    z = (10 ** rng.uniform(-5, -0.01, (in_h, in_w))).astype(np.float16)
    depth = z.astype(np.float32).view(U32)
    tex = {MOTION_BASE: {'fmt': 29, 'arr': motion},
           DEPTH_BASE: {'fmt': 22, 'arr': depth}}
    return motion, depth, tex


def run(code, gx, gy, table, tex, out_w, out_h, out_fmt=54):
    old.W, old.H = out_w, out_h
    machine = Machine(gx, gy, table, tex, 0, out_w, out_h, out_fmt)
    for index, line in enumerate(code):
        op, args, mods = old.parse(line)
        if not machine.step(op, args, mods):
            if index != len(code)-1:
                old.die('s_endpgm before program end')
            break
    else:
        old.die('no s_endpgm')
    return machine


def case(name, out_w, out_h, in_w, in_h, grid_w, grid_h, flags, seed,
         v2, out_fmt=54, golden_dir=None):
    start = time.time()
    counter = 193
    table, scale = table_for(out_w, out_h, in_w, in_h,
                             grid_w, grid_h, flags, counter, out_fmt)
    motion, depth, tex = synthetic_inputs(in_w, in_h, seed)
    gx, gy = (grid_w+7)//8, (grid_h+7)//8
    machine = run(v2, gx, gy, table, tex, out_w, out_h, out_fmt)
    picture, samples = pack2.encode(motion[..., 0], motion[..., 1],
                                    depth.view(np.float32).astype(np.float16).view('<u2'),
                                    out_w, out_h, 6 if flags & 2 else 8,
                                    counter=counter)
    if flags & 1 == 0:
        # The v1 format has neither header nor ramp: restore plane 0's bytes.
        top = min(pack2.TOP, grid_w)
        picture[0, :top] = ((samples[0, :top] >> 24) & 0xff).astype(np.uint8)
    level_shift = 2 if out_fmt == 54 else 0
    want = picture.astype(U32) << U32(level_shift)
    if flags & 1:
        ramp = np.arange(pack2.RAMP_PIXELS, dtype=U32)
        ramp_codes = (ramp << U32(level_shift)) if flags & 2 == 0 else \
            (((ramp >> U32(2)) * U32(4) + U32(2)) << U32(level_shift))
        assert np.array_equal(machine.uav[0, pack2.HEADER_PIXELS:pack2.TOP, 0],
                              ramp_codes), name + ': calibration ramp'
        header = pack2.parse_header(machine.uav[0, :pack2.HEADER_PIXELS, 0] >>
                                    U32(level_shift))
        assert header is not None and header['counter'] == counter and \
            header['grid_w'] == grid_w and header['grid_h'] == grid_h, \
            name + ': header CRC / counter'
        if out_fmt == 60 and not flags & 2:
            assert np.array_equal(ramp_codes, np.arange(256, dtype=U32)), \
                name + ': every SDR byte must have its own code'
    diff = int(np.count_nonzero(machine.uav[..., 0] != want))
    same_channels = bool(np.array_equal(machine.uav[..., 0], machine.uav[..., 1])
                         and np.array_equal(machine.uav[..., 0], machine.uav[..., 2])
                         and np.count_nonzero(machine.uav[..., 3]) == 0)
    once = bool((machine.count == 1).all())
    padded = bool(flags & 2 and out_w==2560 and grid_w*3==2559)
    defined = bool((machine.count[:, :-1] == 1).all() and
                   (machine.count[:, -1] == 0).all() and
                   (machine.uav[:, -1] == 0).all()) if padded else once
    print('%s: differing=%d rgb_equal=%s once=%s oob=%d scale=%s time=%.1fs' %
          (name, diff, same_channels, once, machine.oob, scale, time.time()-start),
          flush=True)
    if diff:
        yy, xx = np.argwhere(machine.uav[..., 0] != want)[0]
        print('first difference (%d,%d): got %d want %d' %
              (xx, yy, machine.uav[yy, xx, 0], want[yy, xx]))
    assert diff == 0 and same_channels and defined and machine.oob == 0
    result = {'case': name, 'out': [out_w, out_h], 'grid': [grid_w, grid_h],
              'flags': flags, 'out_fmt': out_fmt, 'scale': list(scale), 'diff': diff,
              'calibration_ramp': bool(flags & 1),
              'every_texel_once': once, 'every_pixel_defined': defined,
              'padding_zero': padded, 'out_of_bounds': machine.oob,
              'seconds': round(time.time()-start, 2)}
    if golden_dir is not None:
        golden_dir = Path(golden_dir)
        golden_dir.mkdir(parents=True, exist_ok=True)
        golden = golden_dir / (name + '.gray8')
        data = picture.tobytes(order='C')
        golden.write_bytes(data)
        result['golden'] = {'file': str(golden.name), 'bytes': len(data),
                            'sha256': hashlib.sha256(data).hexdigest()}
    if flags == 0 and out_fmt == 54 and out_w == 2560 and out_h == 1440:
        # Re-run the assembled v1 binary on the same synthetic frame.
        old_prog, old_sha = load_program('packer_cs.bin')
        v1_table = table[:0x60]
        reference = old.run_dispatch(old_prog, gx, gy, v1_table, tex, seed=1,
                                     hi_policy='keep')
        identity = bool(np.array_equal(machine.uav, reference.uav))
        print('Standard v2-code vs assembled v1: identical=%s old_sha=%s' %
              (identity, old_sha), flush=True)
        assert identity
        result['identical_to_assembled_v1'] = True
        del reference
    del machine, motion, depth, tex, picture, samples, want
    gc.collect()
    return result


def main():
    start = time.time()
    v2, sha = load_program('packer_cs_v2.bin')
    sdr, sdr_sha = load_program('packer_cs_v2_sdr.bin')
    cases = [
        ('standard-v1', 2560, 1440, 2560, 1440, 1280, 720, 0, 1),
        ('standard-v2', 2560, 1440, 2560, 1440, 1280, 720, 1, 2),
        ('1080p-v2', 1920, 1080, 2560, 1440, 960, 540, 1, 3),
        ('4k-v2', 3840, 2160, 2560, 1440, 1920, 1080, 1, 5),
        ('1080p-six-bit', 1920, 1080, 2560, 1440, 640, 540, 3, 4),
    ]
    if '--smoke' in sys.argv:
        cases = [
            ('smoke-v1', 768, 144, 768, 144, 384, 72, 0, 1),
            ('smoke-v2', 768, 144, 768, 144, 384, 72, 1, 2),
            ('smoke-six-bit', 1152, 144, 768, 144, 384, 72, 3, 3),
        ]
    results = [case(*args, v2=v2) for args in cases]
    # Bit 8 is the real SDR level-form flag in the numeric profile. The
    # packer reads bits 0/1 for wire layout and receives its exact-code
    # variant through the state program, so exercise the full flag word.
    sdr_cases = [
        ('sdr-v2', 2560, 1440, 2560, 1440, 1280, 720, 9, 7),
        ('sdr-six-bit', 1920, 1080, 2560, 1440, 640, 540, 11, 8),
    ]
    if '--smoke' in sys.argv:
        sdr_cases = [('sdr-smoke-v2', 768, 144, 768, 144, 384, 72, 9, 7),
                     ('sdr-smoke-six-bit', 1152, 144, 768, 144, 384, 72, 11, 8)]
    results.extend(case(*args, v2=sdr, out_fmt=60) for args in sdr_cases)
    report = {'v2_sha256': sha, 'sdr_sha256': sdr_sha,
              'cases': results, 'pass': True,
              'seconds': round(time.time()-start, 2)}
    (HERE / 'out' / 'sim_v2_report.json').write_text(json.dumps(report, indent=2)+'\n')
    print('PASS: published and SDR v2 shaders against pack2.py; Standard equals assembled v1')


if __name__ == '__main__':
    with np.errstate(over='ignore', invalid='ignore'):
        main()

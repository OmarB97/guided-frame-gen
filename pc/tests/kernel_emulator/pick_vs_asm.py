#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""The scene build's pieces pass, not bound, against the assembled pieces program of the switch values 7 to 10.

run_kernel_emulator.py calls this with the emulator it built from the scene build's kernels and a work folder.
For each case one picture is written to a file; the emulator runs slot2_pick.cl on it (mode word 15, so neither
the HUD picture nor the picture without the HUD may be read) and writes both pick pictures; the machine model of
console/packer/sim_pieces_pick2_cs.py runs the ASSEMBLED program console/packer/out/pieces_pick2_cs.bin (the
pieces program of the switch values 7 to 10, form words 2 and 3) on the same picture. Both pictures
must be the same texel for texel, and the same as the simulators' own references (reference, colour_reference).

Needs numpy, llvm-mc (LLVM_MC, as the simulators) and the assembled program (console/stub40/build.py builds it).
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
PACKER = HERE.parents[2] / 'console' / 'packer'
if 'LLVM_MC' not in os.environ and shutil.which('llvm-mc') is None:
    for candidate in ('/opt/homebrew/opt/llvm@23/bin/llvm-mc', '/opt/homebrew/opt/llvm/bin/llvm-mc'):
        if Path(candidate).exists():
            os.environ['LLVM_MC'] = candidate
            break
sys.path.insert(0, str(PACKER))
import sim_pieces_pick2_cs as two  # noqa: E402

one = two.one
WHAT = 'pick_scene, not bound, against the assembled pieces_pick2_cs program'


def main():
    program, work = sys.argv[1], Path(sys.argv[2])
    binary = PACKER / 'out' / 'pieces_pick2_cs.bin'
    if not binary.exists():
        print('FAIL %s: %s is not there (console/stub40/build.py builds it)' % (WHAT, binary))
        return 1
    code, sha = two.v2.load_program(binary.name)
    rng = np.random.default_rng(20261208)
    sw, sh = 256, 128
    random = one.random_src(rng, 2 * sw, 2 * sh)
    near = one.random_src(rng, 2 * sw, 2 * sh)
    base = rng.integers(40, 980, (sh, sw, 3), dtype=np.uint32)
    for dy in (0, 1):
        for dx in (0, 1):
            near[dy::2, dx::2, :3] = (base + rng.integers(-40, 41, (sh, sw, 3))).astype(np.uint32)
    picks = [(16, 0, 0, 0), (0, 16, 0, 0), (0, 0, 16, 0), (0, 0, 0, 16)]
    cases = ([('random codes', random, form, w) for form in (2, 3) for w in picks + [(10, 2, 2, 2), (1, 3, 5, 7)]] +
             [('neighbours within 40 codes', near, form, w) for form in (2, 3) for w in ((0, 16, 0, 0), (2, 2, 10, 2))])
    source, result = work / 'pick-in.bin', work / 'pick-out.bin'
    for label, src, form, weights in cases:
        src.astype('<u4').tofile(source)
        word = weights[0] | weights[1] << 8 | weights[2] << 16 | weights[3] << 24
        done = subprocess.run([program, 'pick-file', str(source), str(2 * sw), str(2 * sh), hex(word), str(form),
                               str(result)], capture_output=True, text=True)
        name = '%s, form %d, weights %s' % (label, form, ','.join(map(str, weights)))
        if done.returncode:
            print('FAIL %s: %s: the emulator stopped: %s' % (WHAT, name, ' '.join((done.stdout + done.stderr).split())))
            return 1
        got = np.fromfile(result, dtype='<u4').reshape(2, sh, sw, 4)
        try:
            m = two.run(code, src, weights, sw, sh, form)
        except SystemExit as e:
            print('FAIL %s: %s: the machine model stopped: %s' % (WHAT, name, e))
            return 1
        if m.stores != [1, 2] or not (m.count == 1).all() or not (m.count2 == 1).all() or m.oob:
            print('FAIL %s: %s: the assembled program did not store each texel of both pictures once' % (WHAT, name))
            return 1
        for which, mine, theirs, want in (('B (first output)', got[0], m.uav, two.expected(src, weights, form & 1)),
                                          ('A (second output)', got[1], m.uav2,
                                           two.expected(src, weights[::-1], form & 1))):
            if not np.array_equal(mine, theirs):
                yy, xx = np.argwhere((mine != theirs).any(axis=-1))[0]
                print('FAIL %s: %s: picture %s differs at (%d, %d): pick_scene %s, assembled program %s'
                      % (WHAT, name, which, xx, yy, mine[yy, xx].tolist(), theirs[yy, xx].tolist()))
                return 1
            if not np.array_equal(mine, want):
                print('FAIL %s: %s: picture %s is not the simulators\' reference' % (WHAT, name, which))
                return 1
    print('PASS %s (%d instructions, sha256 %s) in its machine model, and against the simulators\' references: '
          '%d runs of %d x %d, form words 2 and 3, the four pick positions and soft weights; both pictures the same '
          'texel for texel' % (WHAT, len(code), sha, len(cases), sw, sh))
    return 0


if __name__ == '__main__':
    with np.errstate(over='ignore', invalid='ignore'):
        sys.exit(main())

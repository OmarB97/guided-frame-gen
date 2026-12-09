#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""The gfx101x 'LDS, branch, picture/memory instruction' rule, checked over a compiler listing, with the inline
lines counted as what they are (the compiler cannot see them). Same bookkeeping as Mesa's aco_insert_NOPs.cpp
(LdsBranchVmemWARHazard): state joins at block entries, a branch moves 'seen' to 'seen before a branch',
s_waitcnt_vscnt null,0 clears everything. Prints every instruction that would need the wait and has none; exit 1 if there is one.

  python3 check_waits.py out/encode_tiles.entry.s out/pick_scene.entry.s ...

A hand-written line can hide such a place from the compiler, and no proof runs a compiled program: run this over
every listing of a bundle after any change to a .cl file."""
import re, sys
def kind(op):
    if op.startswith('ds_'): return 'DS'
    if op.startswith(('image_', 'buffer_', 'global_', 'scratch_', 'tbuffer_')): return 'VMEM'
    if op.startswith(('s_cbranch', 's_branch')): return 'BR'
    return None
def check(path):
    lines = open(path).read().splitlines()
    blocks, cur, order = {}, '_entry', ['_entry']; blocks[cur] = []
    for n, raw in enumerate(lines, 1):
        text = raw.split(';')[0].strip() if not raw.strip().startswith(';;') else ''
        m = re.match(r'^([.\w$]+):', raw.strip())
        if m and not raw.startswith('\t'):
            cur = m.group(1); blocks.setdefault(cur, []); order.append(cur); continue
        if not text or text.startswith('.'): continue
        blocks[cur].append((n, text))
    succ = {b: set() for b in order}
    for i, b in enumerate(order):
        fall = True
        for n, t in blocks[b]:
            op = t.split()[0]
            if op == 's_branch': fall = False
            elif op == 's_endpgm': fall = False
        # a branch in the middle of a listing block also falls through to the next instruction: handled linearly below
        if fall and i + 1 < len(order): succ[b].add(order[i + 1])
    zero = (False, False, False, False)   # has_VMEM, branch_after_VMEM, has_DS, branch_after_DS
    entry = {b: zero for b in order}; found = {}
    changed = True
    while changed:
        changed = False
        for b in order:
            v, bv, d, bd = entry[b]
            for n, t in blocks[b]:
                op = t.split()[0]; k = kind(op)
                if op == 's_waitcnt_vscnt' and 'null' in t and t.rstrip().endswith(('0x0', ' 0')): v = bv = d = bd = False
                elif k == 'VMEM':
                    if bd: found[n] = t
                    bv = bd = d = False; v = True
                elif k == 'DS':
                    if bv: found[n] = t
                    bv = bd = v = False; d = True
                elif k == 'BR':
                    bv |= v; bd |= d; v = d = False
                    tgt = t.split()[-1]
                    if tgt in entry:
                        new = tuple(a or b_ for a, b_ in zip(entry[tgt], (v, bv, d, bd)))
                        if new != entry[tgt]: entry[tgt] = new; changed = True
            for s in succ[b]:
                if s in entry:
                    new = tuple(a or b_ for a, b_ in zip(entry[s], (v, bv, d, bd)))
                    if new != entry[s]: entry[s] = new; changed = True
    return found
open_places = 0
for p in sys.argv[1:]:
    f = check(p)
    open_places += len(f)
    print('%s: %s' % (p.split('/')[-1], 'nothing' if not f else '%d place(s)' % len(f)))
    for n in sorted(f): print('   line %d: %s' % (n, f[n]))
if len(sys.argv) < 2:
    print(__doc__)
    sys.exit(2)
sys.exit(1 if open_places else 0)

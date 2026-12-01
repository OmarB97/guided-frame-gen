#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Synthetic frames for decider_test: a static 8-bit black-and-white screen.

Any 8-bit greyscale picture sits exactly on the data levels (luma 64 + b*876/255, neutral chroma), so such a screen
carries the data signature without being data. A capture card's own "no signal" picture is one example.
Writes low.raw (spread about 62) and wide.raw (spread about 261) into OUT_DIR, and two 600-frame lists next to them.
From a cold start the decider holds the first frame, then shows the remaining 599. The low-spread screen
adds no leaked-data counts, while the wide-spread screen counts the 599 shown pictures as data-looking. Needs numpy.

  python3 synth_static.py OUT_DIR
"""
import os, sys
import numpy as np

W, H = 2560, 1440
dst = sys.argv[1] if len(sys.argv) > 1 else sys.exit(__doc__)
os.makedirs(dst, exist_ok=True)
code = lambda b: int(round(64 + b * 876 / 255))


def frame(name, frac, bg=10, fg=200):
    y = np.full((H, W), code(bg), np.uint16)
    h, w = int(H * frac ** 0.5), int(W * frac ** 0.5)
    y[(H - h) // 2:(H - h) // 2 + h, (W - w) // 2:(W - w) // 2 + w] = code(fg)
    uv = np.full((H // 2, W), 512, np.uint16)
    np.concatenate([(y << 6).ravel(), (uv << 6).ravel()]).tofile(os.path.join(dst, name + '.raw'))
    print(name, 'spread', round(float(y.std()), 1))


frame('low', 0.00916)
frame('wide', 0.2)
for name in ('low', 'wide'):
    path = os.path.join(dst, name + '.raw').replace('\\', '/')
    with open(os.path.join(dst, 'static_%s.txt' % name), 'w', newline='\n') as f:
        f.write(''.join('%s P %d static\n' % (path, i) for i in range(600)))
    print('list', 'static_%s.txt' % name)

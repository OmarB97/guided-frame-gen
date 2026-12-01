# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
# mkscaled.py SRC DST MODE [REPEAT] : a wrong-size variant of a generated 2560x1440 format-v2 test stream (pack2.py mkstream):
#   MODE native1080 : every frame resized to 1920x1080 (a console sending a 1440p data picture at 1080p output, captured at 1080p)
#   MODE up1440     : resized to 1920x1080 and back up to 2560x1440 (the same, captured by a card that scales to its 1440p setting)
# Linear resize on the Y plane and on the interleaved UV plane, rounded to the 10-bit grid. truth.txt is kept (repeated REPEAT
# times with renumbered frames); the .exp files are dropped (no decode is expected from a resized data picture).
import sys, os
import numpy as np
src, dst, mode = sys.argv[1], sys.argv[2], sys.argv[3]; rep = int(sys.argv[4]) if len(sys.argv) > 4 else 5
W, H = 2560, 1440
def resize(a, h2, w2):
    h, w = a.shape[:2]
    ys = (np.arange(h2) + 0.5) * h / h2 - 0.5; xs = (np.arange(w2) + 0.5) * w / w2 - 0.5
    y0 = np.clip(np.floor(ys).astype(int), 0, h - 1); x0 = np.clip(np.floor(xs).astype(int), 0, w - 1)
    y1 = np.clip(y0 + 1, 0, h - 1); x1 = np.clip(x0 + 1, 0, w - 1); fy = np.clip(ys - y0, 0, 1); fx = np.clip(xs - x0, 0, 1)
    a = a.astype(np.float64)
    if a.ndim == 2: fy2, fx2 = fy[:, None], fx[None, :]
    else: fy2, fx2 = fy[:, None, None], fx[None, :, None]
    top = a[y0][:, x0] * (1 - fx2) + a[y0][:, x1] * fx2; bot = a[y1][:, x0] * (1 - fx2) + a[y1][:, x1] * fx2
    return top * (1 - fy2) + bot * fy2
def frame(path, w2, h2):
    x = np.fromfile(path, np.uint16); Y = (x[:W * H].reshape(H, W) >> 6).astype(np.float64)
    UV = (x[W * H:].reshape(H // 2, W // 2, 2) >> 6).astype(np.float64)
    Y2 = resize(Y, 1080, 1920); UV2 = resize(UV, 540, 960)
    if (w2, h2) != (1920, 1080): Y2 = resize(Y2, h2, w2); UV2 = resize(UV2, h2 // 2, w2 // 2)
    Y2 = (np.clip(np.rint(Y2), 0, 1023).astype(np.uint16) << 6); UV2 = (np.clip(np.rint(UV2), 0, 1023).astype(np.uint16) << 6)
    return np.concatenate([Y2.ravel(), UV2.ravel()])
w2, h2 = (1920, 1080) if mode == 'native1080' else (2560, 1440)
os.makedirs(dst, exist_ok=True)
truth = [l.split() for l in open(os.path.join(src, 'truth.txt')) if l.strip()]
n = len(truth); out = []
cache = {}
for r in range(rep):
    for t in truth:
        i = int(t[0]); j = r * n + i
        if i not in cache: cache[i] = frame(os.path.join(src, '%d.raw' % i), w2, h2)
        cache[i].tofile(os.path.join(dst, '%d.raw' % j))
        out.append(' '.join([str(j)] + t[1:2] + ([str(int(t[2]) + r * 1000)] if len(t) > 2 else [])))
open(os.path.join(dst, 'truth.txt'), 'w').write('\n'.join(out) + '\n')
print('%s: %d frames at %dx%d' % (dst, len(out), w2, h2))

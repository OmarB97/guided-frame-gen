#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Cut base + detail pairs out of a folder of captured frames, as input for test_egs5.

  python3 egs5_pairs.py FOLDER OUT [N]

FOLDER holds raw 1920x1080 P010 frames (NUMBER.raw: the Y plane, then the UV plane, 16-bit little-endian words with
the 10-bit code in the top bits) of a 40 fps stream in today's layout: base picture, detail picture, game picture.
For up to N game frames (default 6, spread over the folder) it writes

  OUT/NAME-NUMBER.base     the 518,400 sample words of the base picture (32 bits each, little-endian, row by row,
                           the samples under the header and the ramp replaced by the row below)
  OUT/NAME-NUMBER.detail   the EGS4 packet of the detail picture that follows it

Only pairs whose packet names this base (the 64-bit fingerprint at offset 40) are written. Needs numpy.
"""
import os
import sys
import numpy as np

W, H, GW, GH = 1920, 1080, 960, 540


def frame(path):
    """(bytes of a data picture as an H x W array, header version), or None for a game picture or an unreadable one."""
    if os.path.getsize(path) != W * H * 3:
        return None
    uv = np.fromfile(path, dtype='<u2', offset=W * H * 2)[::16] >> 6
    if int(uv.max()) - int(uv.min()) >= 8:
        return None
    y = (np.fromfile(path, dtype='<u2', count=W * H).reshape(H, W) >> 6).astype(np.int32)
    levels = y[0, 96:352].copy()                                         # the picture's own ramp: bytes 0..255
    if levels[-1] - levels[0] < 500 or (np.diff(levels) < 0).any():
        return None
    row = y[0, :96]
    bits = (row > (int(row.max()) + int(row.min())) / 2).astype(int)
    if int(''.join(map(str, bits[:8])), 2) != 0xd7:
        return None
    at = np.clip(np.searchsorted(levels, y), 0, 255)
    below = np.clip(at - 1, 0, 255)
    data = np.where((at > 0) & (np.abs(levels[below] - y) < np.abs(levels[at] - y)), at - 1, at).astype(np.uint32)
    return data, int(''.join(map(str, bits[8:12])), 2)


def words(data):
    b0, b1, b2, b3 = data[:GH, :GW].copy(), data[:GH, GW:].copy(), data[GH:, :GW].copy(), data[GH:, GW:].copy()
    for plane in (b0, b1, b2, b3):
        plane[0, :352] = plane[1, :352]
    return ((b0 << 24) | (b1 << 16) | (b2 << 8) | b3).astype(np.uint32).reshape(-1)


def mix(v):
    v = v ^ (v >> np.uint32(16)); v = v * np.uint32(0x7feb352d)
    v = v ^ (v >> np.uint32(15)); v = v * np.uint32(0x846ca68b)
    return v ^ (v >> np.uint32(16))


def fingerprint(w):
    """baseFingerprint of the reference codec."""
    i = np.arange(w.size, dtype=np.uint32)
    lo = np.bitwise_xor.reduce(mix(w ^ (i * np.uint32(0x9e3779b9))))
    turned = (w << np.uint32(13)) | (w >> np.uint32(19))
    hi = np.bitwise_xor.reduce(mix(turned ^ (i * np.uint32(0x85ebca6b)) ^ np.uint32(0xc2b2ae35)))
    return int(lo) | (int(hi) << 32)


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    folder, out = sys.argv[1], sys.argv[2]
    wanted = int(sys.argv[3]) if len(sys.argv) > 3 else 6
    name = os.path.basename(folder.rstrip('/'))
    files = sorted((f for f in os.listdir(folder) if f.endswith('.raw')), key=lambda f: int(f[:-4]))
    os.makedirs(out, exist_ok=True)
    np.seterr(over='ignore')
    pairs, base, seen = [], None, set()
    for f in files:
        got = frame(os.path.join(folder, f))
        if got is None:
            continue
        data, version = got
        if version == 2:
            base = words(data)
        elif version == 4 and base is not None:
            packet = data.reshape(-1)[352:].astype(np.uint8)
            length = int.from_bytes(packet[32:36].tobytes(), 'little')
            named = int.from_bytes(packet[40:48].tobytes(), 'little')
            if packet[:4].tobytes() == b'EGS4' and 64 < length <= W * H - 352 and named == fingerprint(base) \
                    and named not in seen:
                seen.add(named)
                pairs.append((f[:-4], base, packet[:length]))
            base = None
    if not pairs:
        raise SystemExit('%s: no base + detail pair read' % folder)
    step = max(1, len(pairs) // wanted)
    chosen = pairs[::step][:wanted]
    for number, base, packet in chosen:
        base.astype('<u4').tofile(os.path.join(out, '%s-%s.base' % (name, number)))
        packet.tofile(os.path.join(out, '%s-%s.detail' % (name, number)))
    print('%s: %d pairs read, %d written to %s' % (name, len(pairs), len(chosen), out))


if __name__ == '__main__':
    main()

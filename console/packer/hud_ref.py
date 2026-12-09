#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Reference for the HUD records of the two-picks layout (docs/data-format.md). Plain Python, no packages.

  python3 hud_ref.py test                 its own checks (records, packet walk, the layer rules)
  python3 hud_ref.py read PACKET [LAYER]  what an EGS5 packet says about the HUD; with LAYER (a file of
                                          3840 x 2160 x 4 bytes, R G B A, made if missing) the packet is laid into it
  python3 hud_ref.py made-up OUT.rgba     the made-up layer of the interface file's room table (needs Pillow and
                                          numpy), and what its records need for an even and an odd frame
  python3 hud_ref.py check LAYER PACKET.. packets written by pc/tests/test_hud (the C++ reference codec) from
                                          this layer: every HUD record is this file's, byte for byte, and reads back

A pick is a 32-bit number R | G << 8 | B << 16 | A << 24: the four 8-bit values of one pixel of the game's 3840 x 2160
HUD picture, as its own programs read them.
"""
import struct
import sys

W, H = 3840, 2160
COLS, ROWS, TILES = 120, 68, 8160
HEADER, DIRECTORY_END, ROOM = 64, 64 + 4 * (TILES + 1), 1920 * 1080 - 352
MAX_TILE_BYTES = 4096
COARSE, COARSE_FINE, COARSE_HUD, HUD = 0x10, 0x20, 0x40, 0x40
HUD_HEADER, FORM = 12, 1
HUD_RECORDS, HUD_ALL_INTERFACE, HUD_PICKS_WITHOUT = 1, 2, 4      # the bits of packet byte 48
CHECK_NOT_MADE = 0xffffffff
M32 = 0xffffffff


def tile_cells(tile):
    """Cells of a tile: 8 x 8, or 8 x 4 in the bottom row of tiles."""
    return 32 if tile // COLS == ROWS - 1 else 64


def pick_xy(tile, cell, j, frame):
    """The pixel of the 3840 x 2160 picture that pick j (0..7) of a cell (0..63, row by row) of a tile holds in the
    game frame with this frame number: the two pixels of each 2x2 block with (X + Y + frame) even."""
    r, i = j >> 1, j & 1
    x0, y0 = (tile % COLS) * 32 + (cell & 7) * 4, (tile // COLS) * 32 + (cell >> 3) * 4
    return x0 + 2 * i + ((r + frame) & 1), y0 + r


def mix(v):
    v &= M32
    v ^= v >> 16; v = v * 0x7feb352d & M32
    v ^= v >> 15; v = v * 0x846ca68b & M32
    return v ^ (v >> 16)


def record_hash(b, frame, tile, seed_word, check_word):
    """The check of a tile's record: fine (0x53320001, word 4), coarse (0x43350001, word 3), HUD (0x48550001, word 2)."""
    length = len(b)
    seed = mix((frame & M32) ^ mix(((frame >> 32) & M32) ^ (tile << 13) ^ length ^ seed_word))
    total = 0
    for i in range((length + 3) // 4):
        w = 0 if i == check_word else int.from_bytes(b[i * 4:i * 4 + 4], 'little')
        total = (total + mix(w ^ seed ^ (i * 0x9e3779b9 & M32))) & M32
    return mix(total ^ seed)


def hud_hash(b, frame, tile):
    return record_hash(b, frame, tile, 0x48550001, 2)


def coarse_hash(b, frame, tile):
    return record_hash(b, frame, tile, 0x43350001, 3)


def before(picks, cell, j):
    """The value a pick is compared with: the pick two pixels to its left in the same tile, or 0 at the tile's left edge."""
    if j & 1:
        return picks[cell * 8 + j - 1]
    return picks[(cell - 1) * 8 + j + 1] if cell & 7 else 0


def encode_record(picks, tile, frame):
    """picks: the tile's picks, cell by cell, eight a cell (pick_xy). b'' when no pick has a see-through value above 0."""
    cells = tile_cells(tile)
    assert len(picks) == cells * 8 and all(0 <= p <= M32 for p in picks)
    if not any(p >> 24 for p in picks):
        return b''
    marks, sent = bytearray(cells), []
    for cell in range(cells):
        for j in range(8):
            if picks[cell * 8 + j] != before(picks, cell, j):
                marks[cell] |= 1 << j
                sent.append(picks[cell * 8 + j])
    out = bytearray(struct.pack('<BBHHHI', HUD | (2 if cells == 32 else 0), FORM, HUD_HEADER + cells + 4 * len(sent),
                                len(sent), 0, 0)) + marks + b''.join(struct.pack('<I', p) for p in sent)
    out[8:12] = struct.pack('<I', hud_hash(out, frame, tile))
    return bytes(out)


def record_length(b):
    """Length a HUD record claims for itself (b: from its first byte), or 0 when its first bytes cannot be one."""
    if len(b) < HUD_HEADER or b[0] & ~2 != HUD or b[1] != FORM:
        return 0
    length = int.from_bytes(b[2:4], 'little')
    return length if HUD_HEADER < length <= len(b) and not length & 3 else 0


def decode_record(b, tile, frame):
    """The tile's picks (cells x 8), or None when the record is not a whole, canonical HUD record of this tile and
    frame. b is the record alone."""
    cells = tile_cells(tile)
    if record_length(b) != len(b) or b[0] != (HUD | (2 if cells == 32 else 0)) or b[6] or b[7]:
        return None
    sent = int.from_bytes(b[4:6], 'little')
    if len(b) != HUD_HEADER + cells + 4 * sent or not sent:
        return None
    if hud_hash(b, frame, tile) != int.from_bytes(b[8:12], 'little'):
        return None
    marks, at, picks, seen = b[HUD_HEADER:HUD_HEADER + cells], HUD_HEADER + cells, [0] * (cells * 8), 0
    if sum(bin(m).count('1') for m in marks) != sent:
        return None
    for cell in range(cells):
        for j in range(8):
            last = before(picks, cell, j)
            if marks[cell] >> j & 1:
                value = int.from_bytes(b[at:at + 4], 'little'); at += 4
                if value == last:
                    return None                       # canonical: a pick equal to the one before it is never sent
            else:
                value = last
            picks[cell * 8 + j] = value; seen |= value >> 24
    return picks if seen else None                    # canonical: a tile without any see-through value has no record


# ---- the packet -------------------------------------------------------------------------------------------------
def crc32c(data, crc):
    for v in data:
        crc ^= v
        for _ in range(8):
            crc = (crc >> 1) ^ (0x82f63b78 if crc & 1 else 0)
    return crc


def header_crc(packet, frame):
    """CRC-32C of header and directory (the field at 36 as zero), started from the frame number and 0xFFFF."""
    crc = crc32c(struct.pack('<QH', frame, 0xffff), M32)
    return ~crc32c(bytes(packet[:36]) + b'\0\0\0\0' + bytes(packet[40:DIRECTORY_END]), crc) & M32


def read_packet(packet):
    """None when header or directory fail. Else a dict: frame, the HUD fields, and per tile one of
       ('no coarse',)        the tile's coarse record failed: nothing of the tile is known
       ('none',)             the tile has no HUD at this frame's picks
       ('picks', [..], b)    its HUD record, read, and the record's bytes
       ('bad',)              it has a HUD record that failed its check
       ('left out',)         it has a HUD record that is not in the packet (only in an all-interface packet)"""
    b = bytes(packet)
    if len(b) < DIRECTORY_END or len(b) > ROOM or b[:5] != b'EGS5\x01' or b[5] not in (2, 3) or b[6:8] != b'\x03\x02':
        return None
    frame = int.from_bytes(b[8:16], 'little')
    if struct.unpack_from('<8H', b, 16) != (2560, 1440, 1920, 1080, COLS, ROWS, TILES, 0):
        return None
    if int.from_bytes(b[32:36], 'little') != len(b) or header_crc(b, frame) != int.from_bytes(b[36:40], 'little'):
        return None
    directory = struct.unpack_from('<%dI' % (TILES + 1), b, HEADER)
    if directory[0] != DIRECTORY_END or directory[TILES] != len(b):
        return None
    for i in range(TILES):
        if not 16 <= directory[i + 1] - directory[i] <= MAX_TILE_BYTES:
            return None
    known = b[5] == 3
    if not known and any(b[48:64]):
        return None
    bits, form, rule, zero, bright, wanted, check, exponent, kib = struct.unpack_from('<BBBBHHIHH', b, 48)
    if known and (bits & ~7 or bits & 3 == 3 or zero or (bits and form != FORM) or wanted > TILES):
        return None
    out = {'frame': frame, 'known': known, 'records': bool(bits & HUD_RECORDS), 'all_interface': bool(bits & HUD_ALL_INTERFACE),
           'picks_without_hud': bool(bits & HUD_PICKS_WITHOUT), 'form': form, 'rule': rule, 'brightness': bright,
           'exponent': exponent, 'tiles_wanted': wanted, 'check_count': None if check == CHECK_NOT_MADE else check, 'kib_wanted': kib,
           'tiles': []}
    for tile in range(TILES):
        record = b[directory[tile]:directory[tile + 1]]
        cells, length = tile_cells(tile), record[1] * 4
        if (length < 16 or length > len(record) or record[0] & ~(COARSE_FINE | COARSE_HUD) != (COARSE | (2 if cells == 32 else 0))
                or coarse_hash(record[:length], frame, tile) != int.from_bytes(record[12:16], 'little')):
            out['tiles'].append(('no coarse',)); continue
        rest = record[length:]
        if not record[0] & COARSE_HUD or not out['records'] and not out['all_interface']:
            out['tiles'].append(('none',)); continue
        if not rest or out['all_interface']:
            out['tiles'].append(('left out',)); continue
        n = record_length(rest)
        picks = decode_record(rest[:n], tile, frame) if n else None
        out['tiles'].append(('picks', picks, rest[:n]) if picks else ('bad',))
    return out


def lay(layer, info):
    """What the PC does with its layer (a bytearray of W*H*4, R G B A) for one packet read by read_packet. Returns
    (picks written, tiles cleared, tiles kept as they were)."""
    if info is None or not info['records']:
        return 0, 0, TILES                           # nothing believed: the layer stays (see the interface file)
    frame, written, cleared, kept = info['frame'], 0, 0, 0
    for tile, state in enumerate(info['tiles']):
        if state[0] in ('no coarse', 'bad', 'left out'):
            kept += 1; continue
        picks = state[1] if state[0] == 'picks' else None
        cleared += picks is None
        for cell in range(tile_cells(tile)):
            for j in range(8):
                x, y = pick_xy(tile, cell, j, frame)
                layer[(y * W + x) * 4:(y * W + x) * 4 + 4] = struct.pack('<I', picks[cell * 8 + j] if picks else 0)
                written += picks is not None
    return written, cleared, kept


def tile_picks(layer, tile, frame):
    out = []
    for cell in range(tile_cells(tile)):
        for j in range(8):
            x, y = pick_xy(tile, cell, j, frame)
            out.append(int.from_bytes(layer[(y * W + x) * 4:(y * W + x) * 4 + 4], 'little'))
    return out


def layer_records(layer, frame):
    """{tile: record} for the picks of this frame."""
    out = {}
    for tile in range(TILES):
        x0, y0, rows = (tile % COLS) * 32, (tile // COLS) * 32, tile_cells(tile) // 2
        if not any(any(layer[(y * W + x0) * 4 + 3:(y * W + x0 + 32) * 4:4]) for y in range(y0, y0 + rows)):
            continue
        record = encode_record(tile_picks(layer, tile, frame), tile, frame)
        if record:
            out[tile] = record
    return out


# ---- test -------------------------------------------------------------------------------------------------------
def bare_packet(frame, records, bits=HUD_RECORDS, rule=1, brightness=260, exponent=6600):
    """A packet with a smallest coarse record for every tile (flat words) and these HUD records: enough for the walk.
    Its coarse records are real ones: a flat tile, first word 0, every stream empty."""
    body, directory = bytearray(), []
    for tile in range(TILES):
        directory.append(DIRECTORY_END + len(body))
        cells = tile_cells(tile)
        c = bytearray(struct.pack('<BB3B3BII', COARSE | (2 if cells == 32 else 0) | (COARSE_HUD if tile in records else 0),
                                  4, 255, 255, 255, 0, 0, 0, 0, 0))
        c[12:16] = struct.pack('<I', coarse_hash(c, frame, tile))
        body += c
        if tile in records and bits & HUD_RECORDS:
            body += records[tile]
    directory.append(DIRECTORY_END + len(body))
    head = bytearray(b'EGS5\x01\x03\x03\x02' + struct.pack('<Q8HII', frame, 2560, 1440, 1920, 1080, COLS, ROWS, TILES, 0,
                                                             DIRECTORY_END + len(body), 0) + bytes(8))
    head += struct.pack('<BBBBHHIHH', bits, FORM, rule, 0, brightness, len(records), CHECK_NOT_MADE, exponent,
                        (sum(len(r) for r in records.values()) + 1023) // 1024)
    packet = head + struct.pack('<%dI' % (TILES + 1), *directory) + body
    packet[36:40] = struct.pack('<I', header_crc(packet, frame))
    return bytes(packet)


def test():
    import random
    rng = random.Random(5)
    # geometry: two frames in a row hold every pixel of a tile exactly once
    for tile in (0, 119, 4000, 8040, 8159):
        seen = {}
        for frame in (6, 7):
            for cell in range(tile_cells(tile)):
                for j in range(8):
                    xy = pick_xy(tile, cell, j, frame)
                    assert xy not in seen and (xy[0] + xy[1] + frame) % 2 == 0
                    seen[xy] = 1
        x0, y0 = (tile % COLS) * 32, (tile // COLS) * 32
        assert len(seen) == 32 * tile_cells(tile) // 2 and all(x0 <= x < x0 + 32 and y0 <= y < H for x, y in seen)
    # with A = {0, 1, 3, 2}[c & 3] and B = 3 - A, the frame's picks are pictures A and B's positions
    for c in range(8):
        a = (0, 1, 3, 2)[c & 3]
        assert {(p & 1, p >> 1) for p in (a, 3 - a)} == {(x & 1, y & 1) for x, y in (pick_xy(0, 0, j, c) for j in range(8))}
    # records: round trip, canonical, bound to tile and frame, every damaged byte refused
    cases = 0
    for tile in (0, 77, 8040, 8159):
        n = tile_cells(tile) * 8
        for kind in range(7):
            if kind == 0: picks = [0xff203040] * n                                        # flat, whole tile
            elif kind == 1: picks = [rng.getrandbits(32) | 0x01000000 for _ in range(n)]   # nothing repeats
            elif kind == 2: picks = [0] * n; picks[rng.randrange(n)] = 0x80ffffff          # one pick
            elif kind == 3: picks = [(0xc8101010 if (i // 8) % 3 else 0) for i in range(n)]
            elif kind == 4: picks = [rng.choice((0, 0, 0x7f0000ff, 0xff00ff00)) for _ in range(n)]
            elif kind == 5: picks = [0x00123456] * n; picks[5] = 0x01123456                # colour without see-through value kept
            else: picks = [0x00ffffff] * n                                                 # no see-through value: no record
            r = encode_record(picks, tile, 0x123456789a + kind)
            if kind == 6:
                assert r == b''; continue
            assert len(r) % 4 == 0 and len(r) <= 12 + 64 + 2048 and decode_record(r, tile, 0x123456789a + kind) == picks
            assert decode_record(r, tile, 0x123456789b + kind) is None and decode_record(r, tile ^ 1, 0x123456789a + kind) is None
            assert decode_record(r + bytes(4), tile, 0x123456789a + kind) is None and decode_record(r[:-4], tile, 0x123456789a + kind) is None
            for at in range(0, len(r), max(1, len(r) // 97)):
                bad = bytearray(r); bad[at] ^= 1 << rng.randrange(8)
                assert decode_record(bytes(bad), tile, 0x123456789a + kind) is None
            cases += 1
    assert len(encode_record([0xff203040] * 512, 0, 0)) == 12 + 64 + 32 * 4
    assert len(encode_record([rng.getrandbits(32) | 0x01000000 for _ in range(512)], 0, 0)) == 2124
    # a layer through two frames; a tile that goes away; a lost record; a damaged one; an all-interface packet
    layer, mine = bytearray(W * H * 4), bytearray(W * H * 4)
    for y in range(40, 200):
        for x in range(100, 420):
            layer[(y * W + x) * 4:(y * W + x) * 4 + 4] = bytes(((x * 3) & 255, (y // 9) & 255, 200, 255 if x > 120 else 90))
    first = layer_records(layer, 10)
    assert sorted(first) == [tx + ty * COLS for ty in range(1, 7) for tx in range(3, 14)]
    for frame in (10, 11):
        info = read_packet(bare_packet(frame, layer_records(layer, frame)))
        assert info and info['known'] and info['records'] and info['check_count'] is None and info['tiles_wanted'] == 66
        assert (info['rule'], info['brightness'], info['exponent']) == (1, 260, 6600)
        lay(mine, info)
    assert mine == layer                                                    # complete after two game frames
    for y in range(40, 200):                                                # part of it goes away
        for x in range(100, 260):
            layer[(y * W + x) * 4:(y * W + x) * 4 + 4] = bytes(4)
    packet = bytearray(bare_packet(12, layer_records(layer, 12)))
    assert lay(bytearray(mine), read_packet(packet))[1] == TILES - len(layer_records(layer, 12))
    at = DIRECTORY_END + 16 * (8 + COLS) + 16 + 40                          # inside the HUD record of tile 128
    hurt = bytearray(packet); hurt[at] ^= 8
    info = read_packet(hurt)
    assert info['tiles'][8 + COLS] == ('bad',) and info['tiles'][9 + COLS][0] == 'picks'
    kept = bytearray(mine); lay(kept, info)
    assert tile_picks(kept, 8 + COLS, 12) == tile_picks(mine, 8 + COLS, 12)   # a lost record: the last good HUD stays
    assert tile_picks(kept, 9 + COLS, 12) == tile_picks(layer, 9 + COLS, 12)
    hurt = bytearray(packet); hurt[70] ^= 1
    assert read_packet(hurt) is None and lay(bytearray(mine), None) == (0, 0, TILES)
    lay(mine, read_packet(packet)); lay(mine, read_packet(bare_packet(13, layer_records(layer, 13))))
    assert mine == layer
    whole = read_packet(bare_packet(14, layer_records(layer, 14), bits=HUD_ALL_INTERFACE))
    assert whole['all_interface'] and not whole['records'] and whole['tiles'][9 + COLS] == ('left out',)
    assert lay(mine, whole) == (0, 0, TILES) and mine == layer
    none = read_packet(bare_packet(15, {}, bits=0))
    assert none['known'] and not none['records'] and lay(mine, none) == (0, 0, TILES)
    old = bytearray(bare_packet(16, {}, bits=0)); old[5] = 2; old[48:64] = bytes(16); old[36:40] = struct.pack('<I', header_crc(old, 16))
    assert read_packet(old)['known'] is False
    print('hud_ref: PASS (%d record cases, the layer through 6 packets)' % cases)


def made_up(path):
    """The layer of the room table: a mini-map, two subtitle lines and the small items."""
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont, ImageFilter

    def font(size, bold=False):
        for name in (('Arial Bold.ttf' if bold else 'Arial.ttf'), 'Arial.ttf'):
            try:
                return ImageFont.truetype('/System/Library/Fonts/Supplemental/' + name, size)
            except OSError:
                pass
        return ImageFont.load_default(size)
    rng = np.random.default_rng(7)
    img = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    mx, my, ms, big = 110, 1600, 440, 2
    m = Image.new('RGBA', (ms * big, ms * big), (58, 64, 70, 215))
    d = ImageDraw.Draw(m)
    for _ in range(22):
        x, y = rng.integers(0, ms * big, 2); w, h = rng.integers(60, 260, 2)
        d.rectangle([x, y, x + w, y + h], fill=[(70, 78, 84, 215), (52, 58, 62, 215), (64, 82, 66, 215), (60, 70, 92, 215)][rng.integers(0, 4)])
    for _ in range(12):
        a = rng.uniform(0, np.pi); cx, cy = rng.uniform(0, ms * big, 2); L = ms * big * 1.5
        d.line([cx - np.cos(a) * L, cy - np.sin(a) * L, cx + np.cos(a) * L, cy + np.sin(a) * L], fill=(150, 152, 156, 235), width=int(rng.integers(10, 26)))
    d.line([0, ms * big * 0.7, ms * big, ms * big * 0.25], fill=(214, 176, 60, 255), width=18)
    for _ in range(8):
        x, y = rng.uniform(40, ms * big - 40, 2); r = rng.uniform(10, 22)
        d.ellipse([x - r, y - r, x + r, y + r], fill=[(230, 60, 60, 255), (80, 160, 240, 255), (240, 240, 240, 255), (90, 200, 110, 255)][rng.integers(0, 4)],
                  outline=(0, 0, 0, 255), width=3)
    arr = np.array(m.resize((ms, ms), Image.LANCZOS)).astype(np.float32)
    gy, gx = np.mgrid[0:ms, 0:ms]
    arr[..., :3] *= (0.86 + 0.14 * (gx + gy) / (2 * ms))[..., None]          # a light shading, so the map is not all flat
    mask = Image.new('L', (ms * big, ms * big), 0)
    ImageDraw.Draw(mask).rounded_rectangle([8, 8, ms * big - 8, ms * big - 8], radius=40 * big, fill=255)
    arr[..., 3] *= np.array(mask.resize((ms, ms), Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.2))) / 255.0
    img.paste(Image.fromarray(arr.round().clip(0, 255).astype(np.uint8)), (mx, my))
    d = ImageDraw.Draw(img)
    d.rectangle([mx, my + ms + 10, mx + 210, my + ms + 28], fill=(96, 160, 90, 235))
    d.rectangle([mx + 222, my + ms + 10, mx + 330, my + ms + 28], fill=(76, 130, 190, 235))
    d.rectangle([mx + 342, my + ms + 10, mx + ms, my + ms + 28], fill=(190, 180, 80, 235))

    def text(xy, s, size, fill, anchor='la', bold=False, shadow=1.0):
        nonlocal img
        t = Image.new('RGBA', (W, H), (0, 0, 0, 0))
        if shadow:
            ImageDraw.Draw(t).text((xy[0] + 2, xy[1] + 2), s, font=font(size, bold), fill=(0, 0, 0, 200), anchor=anchor)
            t = t.filter(ImageFilter.GaussianBlur(shadow))
        ImageDraw.Draw(t).text(xy, s, font=font(size, bold), fill=fill, anchor=anchor)
        img.alpha_composite(t)
    text((W // 2, 1930), 'You said the money would be here by midnight, and I am still waiting.', 54, (240, 240, 240, 255), 'ma')
    text((W // 2, 1998), 'Take the coast road north and do not stop for anybody on the way.', 54, (240, 240, 240, 255), 'ma')
    text((W - 110, 90), '$12,480,355', 64, (110, 200, 110, 255), 'ra', bold=True)
    text((W - 110, 170), '148 / 30', 54, (235, 235, 235, 255), 'ra', bold=True)
    d = ImageDraw.Draw(img)
    for i in range(5):
        cx, cy, r, pts = W - 144 - i * 76, 290, 30, []
        for k in range(10):
            a = -np.pi / 2 + k * np.pi / 5; rr = r if k % 2 == 0 else r * 0.42
            pts.append((cx + np.cos(a) * rr, cy + np.sin(a) * rr))
        d.polygon(pts, fill=(245, 245, 245, 255) if i < 2 else (0, 0, 0, 120), outline=(0, 0, 0, 220))
    box = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(box).rounded_rectangle([100, 90, 760, 230], radius=10, fill=(0, 0, 0, 150))
    img.alpha_composite(box)
    text((122, 104), 'Press the button to', 44, (235, 235, 235, 255), shadow=0)
    text((122, 162), 'open the map.', 44, (235, 235, 235, 255), shadow=0)
    data = np.array(img)
    open(path, 'wb').write(data.tobytes())
    covered = int((data[..., 3] > 0).sum())
    print('made-up layer: %d pixels with a see-through value above 0 = %d of the 1080p grid (%d of them opaque)' % (
        covered, covered // 4, int((data[..., 3] == 255).sum())))
    layer = bytearray(data.tobytes())
    for frame in (0, 1):
        records = layer_records(layer, frame)
        sent = sum(int.from_bytes(r[4:6], 'little') for r in records.values())
        picks = sum(1 for t in records for p in tile_picks(layer, t, frame) if p >> 24)
        print('frame %d: %d tiles, %d picks with a see-through value, %d sent in full; records %d bytes (plain bytes with a map: %d)' % (
            frame, len(records), picks, sent, sum(len(r) for r in records.values()),
            sum(12 + tile_cells(t) + 4 * sum(1 for p in tile_picks(layer, t, frame) if p >> 24) for t in records)))
        assert all(decode_record(r, t, frame) == tile_picks(layer, t, frame) for t, r in records.items())


def main():
    args = sys.argv[1:]
    if args[:1] == ['test']:
        test()
    elif args[:1] == ['made-up'] and len(args) == 2:
        made_up(args[1])
    elif args[:1] == ['check'] and len(args) >= 3:
        layer = open(args[1], 'rb').read()
        assert len(layer) == W * H * 4
        for path in args[2:]:
            info = read_packet(open(path, 'rb').read())
            assert info and info['known'] and info['records'] and info['check_count'] is None, path
            mine = layer_records(layer, info['frame'])
            assert info['tiles_wanted'] == len(mine) and info['kib_wanted'] == (sum(len(r) for r in mine.values()) + 1023) // 1024, path
            for tile, state in enumerate(info['tiles']):
                if tile in mine:
                    assert state[0] == 'picks' and state[2] == mine[tile] and state[1] == tile_picks(layer, tile, info['frame']), (path, tile)
                else:
                    assert state == ('none',), (path, tile)
            print('%s: frame %d, rule %d, white %d nits, exponent %d; %d HUD records, %d bytes: the same bytes as this file writes, and read back' % (
                path.rsplit('/', 1)[-1], info['frame'], info['rule'], info['brightness'], info['exponent'], len(mine), sum(len(r) for r in mine.values())))
        print('hud_ref check: PASS (%d packets)' % (len(args) - 2))
    elif args[:1] == ['read'] and len(args) in (2, 3):
        info = read_packet(open(args[1], 'rb').read())
        if info is None:
            raise SystemExit('header or directory not readable: the layer stays as it is')
        counts = {}
        for state in info['tiles']:
            counts[state[0]] = counts.get(state[0], 0) + 1
        print({k: v for k, v in info.items() if k != 'tiles'}, counts)
        if len(args) == 3:
            try:
                layer = bytearray(open(args[2], 'rb').read())
            except FileNotFoundError:
                layer = bytearray(W * H * 4)
            print('picks written %d, tiles cleared %d, tiles kept %d' % lay(layer, info))
            open(args[2], 'wb').write(layer)
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main()

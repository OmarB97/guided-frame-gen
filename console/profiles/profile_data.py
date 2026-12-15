#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Build and check the numeric profile blocks.

The ids in BUILT_IDS are built in this release: the 60 Hz code family except `standard`, and `1080p120-40fps` (the
40 fps sender, ../stub40). `standard` (format v1) and the three `1080p120-stage` ids (30 fps at 120 Hz) are
defined here and in the stub sources but not built. All offsets
come from the layout.c of the code that reads the block. The console code receives only the resulting numeric
block; the profile is not compiled into it.
"""
import struct
import zlib

PROFILE_IDS = ('standard', 'standard-v2', 'standard-v2-sdr',
               '1080p120-stage1', '1080p120-stage2-once',
               '1080p120-stage2-twobank', '1080p120-40fps',
               '1080p60', '1080p60-sdr', '2160p60', '2160p60-sdr',
               'standard-six-bit', '2160p60-six-bit',
               'standard-sdr-six-bit', '1080p60-sdr-six-bit',
               '2160p60-sdr-six-bit')
# What this release builds. `standard` (format v1: no header, so the PC cannot see which game picture a data
# picture belongs to) is defined here but not built: `standard-v2` takes its place. The three `1080p120-stage`
# ids are not built for release either.
NOT_BUILT = ('standard', '1080p120-stage1', '1080p120-stage2-once', '1080p120-stage2-twobank')
BUILT_IDS = tuple(p for p in PROFILE_IDS if p not in NOT_BUILT)
PROFILE_MAGIC = 0x3250444D
PROFILE_SIZE = 176
V2_HEADER, SIX_BIT, EXPERIMENTAL, EIGHT_BIT_LEVELS, RATE_120HZ = 1, 2, 4, 8, 16
FAMILY_TAG_60, FAMILY_TAG_120_STAGE1, FAMILY_TAG_120_STAGE2 = 1, 2, 3


def family_for(profile_id):
    if profile_id not in PROFILE_IDS:
        raise ValueError('unknown profile')
    if profile_id == '1080p120-stage1':
        return '120-stage1'
    if profile_id in ('1080p120-stage2-once', '1080p120-stage2-twobank'):
        return '120-stage2'
    if profile_id == '1080p120-40fps':
        return '40'
    return '60'


def family_tag(profile_id):
    return {'60': FAMILY_TAG_60, '120-stage1': FAMILY_TAG_120_STAGE1,
            '120-stage2': FAMILY_TAG_120_STAGE2,
            # the 40 fps sender reads its block with the stage 2 rules
            '40': FAMILY_TAG_120_STAGE2}[family_for(profile_id)]
STANDARD_OUT_DESC = (0, 0xC3600000, 0x0167C27F, 0x91B00FAC,
                     0, 0x00700000, 0, 0)
SDR_OUT_DESC = (0, 0xC3C00000, 0x0167C27F, 0x91B00FAC,
                0, 0x00700000, 0, 0)
SCALARS = {
    'magic': 'I', 'size': 'H', 'flags': 'H',
    'out_w': 'H', 'out_h': 'H', 'image_bytes': 'I',
    'video_format': 'Q', 'video_tiling': 'I',
    'in_w': 'H', 'in_h': 'H', 'in_d1_mask': 'I',
    'in_d1_value': 'I', 'in_d2_value': 'I',
    'grid_w': 'H', 'grid_h': 'H', 'scale_x': 'I', 'scale_y': 'I',
    'cadence_us': 'I', 'rate_game': 'B', 'rate_run': 'B',
    'format_byte': 'B', 'screen_count': 'B',
    'mode_w': 'H', 'mode_h': 'H',
    'lead': 'B', 'bits_per_pixel': 'B', 'reserved': 'H',
    'data_count': 'B', 'mode_count': 'B', 'mode_period': 'B',
    'group_limit': 'B', 'mode_table_reserved': 'I', 'crc32': 'I',
}


def crc8(bits):
    value = 0
    for bit in bits:
        value ^= int(bit) << 7
        value = ((value << 1) ^ 7) & 255 if value & 128 else (value << 1) & 255
    return value


def header_words(bpp, grid_w, grid_h, in_w, in_h, lead):
    """80 static bits in MSB-first numeric words; word 2's low 16 bits are zero."""
    fields = ((0xD7, 8), (2, 4), (bpp, 4), (grid_w, 12),
              (grid_h, 12), (in_w, 13), (in_h, 13), (lead, 2), (0, 4))
    bits = [(value >> (width - 1 - i)) & 1
            for value, width in fields for i in range(width)]
    assert len(bits) == 72
    checksum = crc8(bits)
    bits.extend((checksum >> (7 - i)) & 1 for i in range(8))
    bits.extend((0,) * 16)
    return tuple(sum(bit << (31 - i) for i, bit in enumerate(bits[start:start + 32]))
                 for start in (0, 32, 64))


def input_words(width, height):
    return (0xC0000000, ((width - 1) & 3) << 30,
            ((width - 1) >> 2) | ((height - 1) << 14))


def rounded_scale(input_size, grid_size):
    if grid_size <= 0:
        raise ValueError('zero grid size')
    return (input_size * 65536 + grid_size - 1) // grid_size


def standard_values(profile_id):
    if profile_id not in PROFILE_IDS:
        raise ValueError('unknown profile')
    stage1 = profile_id == '1080p120-stage1'
    forty = profile_id == '1080p120-40fps'
    stage2 = forty or profile_id in ('1080p120-stage2-once','1080p120-stage2-twobank')
    hz120 = stage1 or stage2
    if hz120 or profile_id.startswith('1080p60'):
        width, height, grid_w, grid_h = 1920, 1080, 960, 540
    elif profile_id.startswith('2160p60'):
        width, height, grid_w, grid_h = 3840, 2160, 1920, 1080
    else:
        width, height, grid_w, grid_h = 2560, 1440, 1280, 720
    sdr = '-sdr' in profile_id
    six = profile_id.endswith('-six-bit')
    flags = (V2_HEADER | RATE_120HZ) if hz120 else (
        (V2_HEADER | EIGHT_BIT_LEVELS) if sdr else
        (V2_HEADER if profile_id != 'standard' else 0))
    if six: flags=V2_HEADER|SIX_BIT|(EIGHT_BIT_LEVELS if sdr else 0)
    mask, d1, d2 = input_words(2560, 1440)
    return {
        'magic': PROFILE_MAGIC, 'size': PROFILE_SIZE, 'flags': flags,
        'out_w': width, 'out_h': height,
        # The video image is tiled: pitch rounds to 256 pixels and height to
        # 128 rows. A tight 1920x1080 allocation lost its depth plane below
        # row 1024 (the 1440p 15 MiB value already follows this rule).
        'image_bytes': ((width+255)//256*256)*((height+127)//128*128)*4,
        'video_format': (0x8000000022000000 if sdr else
                         0x8100070422000000), 'video_tiling': 0,
        'out_desc': (0, 0xC3C00000 if sdr else 0xC3600000,
                     input_words(width, height)[2],
                     0x91B00FAC, 0, 0x00700000, 0, 0),
        'in_w': 2560, 'in_h': 1440,
        'in_d1_mask': mask, 'in_d1_value': d1, 'in_d2_value': d2,
        'grid_w': width//3 if six else grid_w, 'grid_h': grid_h,
        'scale_x': rounded_scale(2560, width//3 if six else grid_w),
        'scale_y': rounded_scale(1440, grid_h),
        'cadence_us': 25000 if forty else 33333,
        'rate_game': 3 if forty else 4 if hz120 else 2,
        'rate_run': (1 if stage2 else 2) if hz120 else 1,
        'format_byte': 0x1c if sdr else 0x18, 'screen_count': 2,
        'mode_w': 0, 'mode_h': 0,
        'header_static': (header_words(6 if six else 8,
                                       width//3 if six else grid_w, grid_h,
                                       2560, 1440, 2 if hz120 and not forty else 1)
                          if flags & V2_HEADER else (0, 0, 0)),
        # lead: the data picture seen after game picture j belongs to picture j + lead. The built code
        # queues the data before the game's own flip, so it is 1. The 30 fps at 120 Hz ids, which are
        # not built, keep the older order and 2.
        'lead': 2 if hz120 and not forty else 1, 'bits_per_pixel': 6 if six else 8,
        'reserved': family_tag(profile_id),
        'data_count': 2 if forty else 3 if stage2 else (1 if stage1 else 2),
        'mode_count': 1 if hz120 else 0, 'mode_period': 1 if hz120 else 0,
        'group_limit': (2 if forty or profile_id=='1080p120-stage2-twobank' else
                        1 if stage2 else 0),
        'mode_words': (8, 0xffffffff, 0xd) + (0,) * 9 if hz120 else (0,) * 12,
        'mode_table_reserved': 0,
    }


def pack_profile(profile_id, offsets):
    return pack_values(standard_values(profile_id), offsets)


def pack_values(values, offsets):
    base = offsets['profile']
    assert offsets['profile_bytes'] == PROFILE_SIZE
    block = bytearray(PROFILE_SIZE)
    for name, kind in SCALARS.items():
        if name == 'crc32':
            continue
        struct.pack_into('<' + kind, block, offsets['profile_' + name] - base,
                         values[name])
    for name, count in (('out_desc', 8), ('header_static', 3), ('mode_words', 12)):
        struct.pack_into('<%dI' % count, block,
                         offsets['profile_' + name] - base, *values[name])
    crc_at = offsets['profile_crc32'] - base
    assert crc_at == 172
    struct.pack_into('<I', block, crc_at, zlib.crc32(block[:crc_at]))
    return bytes(block)


def unpack_profile(block, offsets):
    base = offsets['profile']
    if len(block) != PROFILE_SIZE or offsets['profile_bytes'] != PROFILE_SIZE:
        raise ValueError('profile size')
    values = {name: struct.unpack_from('<' + kind, block,
                                      offsets['profile_' + name] - base)[0]
              for name, kind in SCALARS.items()}
    for name, count in (('out_desc', 8), ('header_static', 3), ('mode_words', 12)):
        values[name] = struct.unpack_from('<%dI' % count, block,
                                          offsets['profile_' + name] - base)
    return values


def profile_errors(block, offsets):
    """Independent validation of the numeric block carried by a cheat."""
    try:
        p = unpack_profile(block, offsets)
    except (ValueError, KeyError, struct.error) as exc:
        return ['profile layout: %s' % exc]
    bad = []
    crc_at = offsets['profile_crc32'] - offsets['profile']
    if p['magic'] != PROFILE_MAGIC or p['size'] != PROFILE_SIZE or \
            p['crc32'] != zlib.crc32(block[:crc_at]):
        bad.append('magic / size / crc32')
    if (p['reserved'] == FAMILY_TAG_60 and p['flags'] & RATE_120HZ) or \
       (p['reserved'] in (FAMILY_TAG_120_STAGE1, FAMILY_TAG_120_STAGE2) and
        (not p['flags'] & RATE_120HZ or p['flags'] & SIX_BIT)) or \
       p['reserved'] not in (FAMILY_TAG_60, FAMILY_TAG_120_STAGE1,
                             FAMILY_TAG_120_STAGE2) or \
       (p['reserved'] == FAMILY_TAG_120_STAGE1 and p['data_count'] != 1) or \
       (p['reserved'] == FAMILY_TAG_120_STAGE2 and p['data_count'] not in (2,3)):
        bad.append('family tag / flags')
    if (p['out_w'], p['out_h']) not in ((1920, 1080), (2560, 1440), (3840, 2160)):
        bad.append('output size')
    if not 0 < p['image_bytes'] <= 32 * 1024 * 1024 or p['image_bytes'] % 65536:
        bad.append('image_bytes')
    tiled_bytes=((p['out_w']+255)//256*256)*((p['out_h']+127)//128*128)*4
    if p['image_bytes'] < tiled_bytes:
        bad.append('tiled image backing')
    if not (0 < p['grid_w'] <= min(1920, p['in_w']) and
            0 < p['grid_h'] <= min(1080, p['in_h'])):
        bad.append('grid / input size')
    elif (p['scale_x'] != rounded_scale(p['in_w'], p['grid_w']) or
          p['scale_y'] != rounded_scale(p['in_h'], p['grid_h'])):
        bad.append('scale')
    if p['rate_game'] == p['rate_run'] or \
            (p['reserved'] == FAMILY_TAG_60 and
             (p['rate_game'], p['rate_run']) != (2, 1)):
        bad.append('rate pair')
    if (p['reserved'] == FAMILY_TAG_120_STAGE1 and (p['rate_game'],p['rate_run']) != (4,2)) or (p['reserved'] == FAMILY_TAG_120_STAGE2 and (p['rate_game'],p['rate_run']) != (p['data_count']+1,1)):
        bad.append('120Hz group rate pair')
    if p['data_count'] not in (1, 2, 3) or (p['data_count'] == 1 and
                                       not p['flags'] & RATE_120HZ) or \
            (p['reserved'] == FAMILY_TAG_120_STAGE2 and
             (not p['flags'] & RATE_120HZ or p['group_limit'] not in (1,2) or
              (p['out_w'], p['out_h']) != (1920, 1080) or
              (p['grid_w'],p['grid_h'],p['in_w'],p['in_h']) !=
                  (960,540,2560,1440) or
              p['flags'] & (EIGHT_BIT_LEVELS | SIX_BIT) or
              p['format_byte'] != 0x18 or
              p['screen_count'] != 2)) or \
            (p['reserved'] != FAMILY_TAG_120_STAGE2 and p['group_limit']):
        bad.append('data count')
    if (p['mode_count'] > 4 or
        p['mode_table_reserved'] or
        (p['flags'] & RATE_120HZ and not 1 <= p['mode_period'] <= 30) or
        (not p['flags'] & RATE_120HZ and (p['mode_count'] or p['mode_period']))):
        bad.append('mode table header')
    for i in range(4):
        offset, mask, value = p['mode_words'][3*i:3*i+3]
        if i < p['mode_count']:
            if offset % 4 or offset > 44 or not mask or value & ~mask or \
               (p['flags'] & RATE_120HZ and
                (offset != 8 or mask != 0xffffffff or value not in (0xd, 0xe))):
                bad.append('mode word %d' % i)
        elif offset or mask or value:
            bad.append('unused mode word %d' % i)
    if p['flags'] & SIX_BIT:
        if p['flags'] not in (V2_HEADER | SIX_BIT,
                              V2_HEADER | SIX_BIT | EIGHT_BIT_LEVELS):
            bad.append('six-bit flags')
        if p['flags'] & EIGHT_BIT_LEVELS:
            if p['format_byte'] != 0x1c or \
                    p['video_format'] != 0x8000000022000000:
                bad.append('SDR six-bit video format')
        elif p['format_byte'] != 0x18 or \
                p['video_format'] != 0x8100070422000000:
            bad.append('HDR six-bit video format')
    if (p['in_d1_mask'], p['in_d1_value'], p['in_d2_value']) != input_words(p['in_w'], p['in_h']):
        bad.append('input descriptor words')
    _, out_d1, out_d2 = input_words(p['out_w'], p['out_h'])
    if (p['out_desc'][1] & 0xC0000000) != out_d1 or p['out_desc'][2] != out_d2:
        bad.append('output descriptor size words')
    planes_across = 3 if p['flags'] & SIX_BIT else 2
    expected_bpp = 6 if p['flags'] & SIX_BIT else 8
    if (p['bits_per_pixel'] != expected_bpp or
            (p['grid_w'] * planes_across != p['out_w'] and not
             (p['flags'] & SIX_BIT and p['out_w']==2560 and
              p['grid_w'] * planes_across==2559)) or
            p['grid_h'] * 2 != p['out_h']):
        bad.append('grid / pixel layout')
    want_header = (header_words(p['bits_per_pixel'], p['grid_w'], p['grid_h'],
                                p['in_w'], p['in_h'], p['lead'])
                   if p['flags'] & V2_HEADER else (0, 0, 0))
    if p['header_static'] != want_header:
        bad.append('header_static')
    if p['flags'] & ~(V2_HEADER | SIX_BIT | EXPERIMENTAL | EIGHT_BIT_LEVELS | RATE_120HZ):
        bad.append('flags')
    fmt = (p['out_desc'][1] >> 20) & 0x1ff
    eight = bool(p['flags'] & EIGHT_BIT_LEVELS)
    if (fmt != (60 if eight else 54) or
            (eight and not p['flags'] & V2_HEADER)):
        bad.append('level form / output descriptor format')
    if ((p['mode_w'] == 0) != (p['mode_h'] == 0) or
            (p['mode_w'] and
             (p['mode_w'], p['mode_h']) != (p['out_w'], p['out_h'])) or
            (p['flags'] & RATE_120HZ and not p['mode_count'])):
        bad.append('mode pair / output size')
    return bad


def pack_group(group, offsets):
    """EGS5 uses the same 960x540 grid in a 1920x1080 data window on both cables."""
    assert group in (2, 3, 4)
    values = standard_values('1080p120-40fps')
    surface = standard_values('standard-v2' if group == 4 else '1080p60')
    for key in ('out_w', 'out_h', 'out_desc', 'image_bytes'):
        values[key] = surface[key]
    values.update(cadence_us=33333, rate_game=4 if group == 2 else 2)
    # The encoder family tag identifies the packet codec. The mode word identifies the cable.
    values['mode_words'] = (8, 0xffffffff, 13 if group == 2 else 3) + (0,) * 9
    block = pack_values(values, offsets)
    decoded = unpack_profile(block, offsets)
    assert all(decoded[k] == v for k, v in values.items())
    assert zlib.crc32(block[:-4]) == decoded['crc32']
    assert decoded['image_bytes'] == (15728640 if group == 4 else 9437184)
    assert decoded['out_desc'][2] == input_words(decoded['out_w'], decoded['out_h'])[2]
    assert (decoded['grid_w'], decoded['grid_h'], decoded['lead']) == (960, 540, 1)
    return block

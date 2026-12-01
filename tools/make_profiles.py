#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Write the profile tables from the profile data, so that every table says the same thing.

  python3 tools/make_profiles.py            writes docs/profiles.md, docs/profiles.json and the table in README.md
  python3 tools/make_profiles.py --check    writes nothing; exit 1 if one of them is out of date

The numbers come from console/profiles/profile_data.py (what the console code is built with). What has run on a
console is not a number: it is written down by hand in console/profiles/profile_status.json, one entry per profile
that this release builds.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'console/profiles'))
import profile_data  # noqa: E402

BEGIN, END = '<!-- profile table: written by tools/make_profiles.py -->', '<!-- end of profile table -->'
RAN_ORDER = {'this': 0, 'before': 1, 'trial': 2, 'never': 3}
RAN_WORDS = {'this': 'This build ran on a PS5 Pro', 'before': 'Earlier build ran on a PS5 Pro', 'trial': 'One trial, earlier build', 'never': 'Not run'}


def rows():
    status = json.loads((ROOT / 'console/profiles/profile_status.json').read_text())
    built = list(profile_data.BUILT_IDS)
    assert sorted(status) == sorted(built), 'profile_status.json must name exactly the profiles this release builds'
    out = []
    for profile_id in built:
        p = profile_data.standard_values(profile_id)
        forty = profile_data.family_for(profile_id) == '40'
        six_bit = bool(p['flags'] & profile_data.SIX_BIT)
        sdr = p['format_byte'] == 0x1c
        output_hz = 120 if p['flags'] & profile_data.RATE_120HZ else 60
        game_fps = round(1000000 / p['cadence_us'])
        samples = '%dx%d' % (p['grid_w'], p['grid_h'])
        if forty:
            data = 'two data pictures per game frame: base (%s samples) and detail' % samples
        elif not p['flags'] & profile_data.V2_HEADER:
            data = 'one data picture, format v1, %s samples' % samples
        else:
            data = 'one data picture, format v2, %s samples%s' % (samples, ', 6 bits per pixel' if six_bit else '')
        out.append({
            'id': profile_id,
            'file': 'PPSA38500_01.002.001_motiondata_%s.json' % profile_id,
            'game_fps': game_fps,
            'output': '%dx%d' % (p['out_w'], p['out_h']),
            'output_hz': output_hz,
            'colour': 'SDR' if sdr else 'HDR',
            'capture': '%dx%d at %s Hz, %s' % (p['out_w'], p['out_h'], '119.88' if output_hz == 120 else '59.94',
                                              '8-bit' if six_bit else '10-bit (P010)'),
            'data': data,
            'pc_shows': output_hz if forty else 60,
            'pc_multiplier': (output_hz if forty else 60) // game_fps,
            'console_side': ('the public fps unlocker + helper + this one file' if forty
                             else 'helper + this one file'),
            'ran': status[profile_id]['ran'],
            'status': status[profile_id]['status'],
            'front': status[profile_id].get('front', ''),
        })
    return sorted(out, key=lambda r: (RAN_ORDER[r['ran']], r['output_hz'] != 60, r['id'] != 'standard-v2',
                                      profile_data.PROFILE_IDS.index(r['id'])))


def short_table(data):
    lines = ['| Your capture card must carry, untouched | Console output | Game | Screen shows | Profile | On a console |',
             '|---|---|---|---|---|---|']
    for r in data:
        lines.append('| %s | %s, %d Hz, %s | %d fps | %d pictures a second (%dX) | `%s` | %s |' % (
            r['capture'], r['output'], r['output_hz'], r['colour'], r['game_fps'], r['pc_shows'],
            r['pc_multiplier'], r['id'], RAN_WORDS[r['ran']]))
    return '\n'.join(lines)


FRONT_IDS = ('1080p120-40fps', '1080p60', 'standard-v2')


def front_table(data):
    """The three rows of the front page: one per kind of capture card and screen. The last cell is the 'front' text
    of console/profiles/profile_status.json."""
    by_id = {r['id']: r for r in data}
    lines = ['| Your capture card and screen do | You get | Profile | Has it run on a console |', '|---|---|---|---|']
    for profile_id in FRONT_IDS:
        r = by_id[profile_id]
        assert r['front'], 'profile_status.json: "front" text missing for ' + profile_id
        up_to = 'up to ' if r['game_fps'] == 40 else ''   # with the data on, the game does not always hold 40
        lines.append('| %sp at %d Hz | %s%d fps from the console, %s%d pictures a second on screen | `%s` | %s |' % (
            r['output'].split('x')[1], r['output_hz'], up_to, r['game_fps'], up_to, r['pc_shows'], r['id'], r['front']))
    return '\n'.join(lines)


CAPTURE_CARD = [
    '## What your capture card must carry', '',
    'The data is in the exact values of the pixels. The card must hand the PC the console\'s picture uncompressed',
    'and unscaled, in 10 bits (P010) for every profile whose first column says 10-bit. A compressed capture mode',
    '(MJPG and the like) cannot carry the data.', '',
    '| Profile | The card must capture, uncompressed | What that takes |', '|---|---|---|',
    '| `1080p120-40fps` | 1920x1080 at 120 Hz, 10-bit | An external USB card can do it on a 10 Gbit USB port. Tested: Elgato 4K X. |',
    '| `standard-v2` | 2560x1440 at 60 Hz, 10-bit | The same, also on a 10 Gbit USB port. Tested: Elgato 4K X. |',
    '| `1080p60` | 1920x1080 at 60 Hz, 10-bit | The same. According to the maker\'s published table the Elgato 4K X also does this on a 5 Gbit port; we have not tried that. |',
    '',
    'According to its maker\'s published table (read on 1 Dec 2026), the Elgato 4K X captures 10-bit uncompressed up',
    'to 3840x2160 at 30 Hz, 2560x1440 at 60 Hz and 1920x1080 at 120 Hz on a 10 Gbit USB port, and less on a 5 Gbit',
    'port (2560x1440 at 30 Hz, 1920x1080 at 60 Hz). So these three are the 10-bit profiles that one external card can carry.',
    '',
    '- **Your screen can be larger than the capture.** The PC scales the picture to the screen, so a 1440p or 4K',
    '  screen at 120 Hz is served by the 1080p 120 Hz profile.',
    '- **Not offered: 1440p at 120 Hz in 10 bits.** It needs a card that captures more in 10 bits than an external',
    '  USB card does (an internal card), and we had none to test.',
    '- **4K at 60 Hz in 10 bits** (`2160p60`) is built but simulated only, for the same reason.',
    '']


def profiles_md(data):
    lines = ['# Profiles', '',
             'Written by `tools/make_profiles.py` from `console/profiles/profile_data.py` and',
             '`console/profiles/profile_status.json`. Do not edit by hand.', '',
             'A profile is one way to run this: a console output mode, a game frame rate and a data layout. Each has',
             'one cheat file. Pick the row whose first column your capture card can deliver exactly as the console',
             'sends it: no scaling, no colour conversion, no dropped frames.', '',
             short_table(data), '',
             'All profiles are for a PS5 Pro and GTA VI 01.002.001 (each is also built with the label 01.002.002, see\n[known-limits.md](known-limits.md)), and read the game\'s motion and depth buffers at',
             '2560x1440. "Earlier build" means: that profile ran with an earlier build, and the file this tree builds',
             'for it has not run on a console yet. Nothing here has run on a base PS5.', '',
             *CAPTURE_CARD,
             '## Each profile', '',
             '| Profile | Cheat file | Data on the cable | Console side | Status |', '|---|---|---|---|---|']
    for r in data:
        lines.append('| `%s` | `%s` | %s | %s | %s |' % (r['id'], r['file'], r['data'], r['console_side'],
                                                        r['status']))
    lines += ['',
              'The 60 Hz profiles can also drive a 120 Hz screen at 4X (three generated pictures per game picture).',
              'That ran live on 28 Nov 2026 with `standard-v2`; in foliage it showed more faults than 2X.', '',
              'Format v1 (profile `standard`, no header) was replaced by format v2 (`standard-v2`) on 28 Nov 2026 and is',
              'no longer built. Also not built in this release: 30 fps at 120 Hz output (three data pictures per game frame), 40 fps with',
              'SDR output, 720p, and anything for a base PS5. More about each profile:',
              '[`console/profiles/README.md`](../console/profiles/README.md).', '']
    return '\n'.join(lines)


def with_table(text, table):
    start, end = text.index(BEGIN), text.index(END)
    return text[:start] + BEGIN + '\n' + table + '\n' + text[end:]


def main():
    data = rows()
    readme = ROOT / 'README.md'
    wanted = {ROOT / 'docs/profiles.md': profiles_md(data),
              ROOT / 'docs/profiles.json': json.dumps(data, indent=1) + '\n',
              readme: with_table(readme.read_text(), front_table(data))}
    stale = [path for path, text in wanted.items() if not path.exists() or path.read_text() != text]
    if '--check' in sys.argv[1:]:
        for path in stale:
            print('out of date: %s (run tools/make_profiles.py)' % path.relative_to(ROOT))
        return 1 if stale else 0
    for path in stale:
        path.write_text(wanted[path])
    print('profiles: %d rows; wrote %s' % (len(data), ', '.join(str(p.relative_to(ROOT)) for p in stale) or 'nothing'))
    return 0


if __name__ == '__main__':
    sys.exit(main())

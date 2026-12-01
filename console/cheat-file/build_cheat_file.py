#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Build and verify the cheat files for GTA VI, one per profile and version label.

  python3 build_cheat_file.py build                 after ../stub/build.py and ../stub40/build.py
  python3 build_cheat_file.py verify <a copy of one generated file>

A file carries our code, our starting state with the numbers of one profile, the one-byte hook, the setup and data
switches, and three read-only checks of values the game itself keeps (buffer sizes, screen count, HDR format, frame
time). Game code in a file: the original value of the one hook byte and, in three 60 Hz files, the seven original bytes
at the close fix (see CLOSE_FIX below); the helper needs them to check before it writes and to put them back.

Each profile is written once per version label in GAME_VERSIONS. The two files of a profile differ only in the
"version" string the helper's version lock compares with the installed game; code, state and addresses are the same.

Only a helper with the patches from ../../helper-patches understands the requirement, heartbeat, check and
version-lock keys used here.
"""
import hashlib
import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE / 'out'
sys.path.insert(0, str(HERE.parent / 'profiles'))
import profile_data  # noqa: E402

TITLE_ID, GAME_VERSIONS = 'PPSA38500', ('01.002.001', '01.002.002')
STATE_AT = 0xE7C54E8
SETUP_AT, RUN_AT = 'E7C7FFE', 'E7C7FFF'
PIECE = 120          # bytes per written location
GROUP = 32           # locations per cheat
NEED_MAX = 4         # names in one "_requires" list (the helper's limit)
ENTRY = {'hook': 6, 'setup': 7, 'run': 8, 'count': 12}   # entry numbers, the same in every file (counted from 0)
# The close fix. Without it, closing this game version hangs and ends with the console's error message when no other
# tool has applied the same fix (the public fps unlocker does, so the 40 fps file does not carry it). Seven bytes of
# game code at one place are replaced: the game skips a save-data probe on its way out and reports no error. The
# place was found by Eizovoid and the fix is applied in the same form by HSgod's fps unlocker (CREDITS.md); the seven
# new bytes are the same as theirs. The seven original bytes must be in the file too: the helper compares them before
# it writes and puts them back when the entry is switched off. For game version 01.002.001 only: the place is not
# known to be the same under any other label.
CLOSE_FIX = {'offset': '65742C0', 'on': '31DBE949040000', 'off': '488D9D54FEFFFF'}
CLOSE_FIX_PROFILES = ('standard-v2', '1080p60', '1080p60-sdr')
CLOSE_FIX_VERSION = '01.002.001'
TITLES = {   # the status of a profile is in docs/profiles.md, not here: a file's bytes do not change when it is tested
    'standard-v2': '1440p 60 Hz HDR',
    'standard-v2-sdr': '1440p 60 Hz SDR',
    '1080p60': '1080p 60 Hz HDR',
    '1080p60-sdr': '1080p 60 Hz SDR',
    '2160p60': '2160p 60 Hz HDR',
    '2160p60-sdr': '2160p 60 Hz SDR',
    'standard-six-bit': '1440p 60 Hz HDR six bit',
    '2160p60-six-bit': '2160p 60 Hz HDR six bit',
    'standard-sdr-six-bit': '1440p 60 Hz SDR six bit',
    '1080p60-sdr-six-bit': '1080p 60 Hz SDR six bit',
    '2160p60-sdr-six-bit': '2160p 60 Hz SDR six bit',
    '1080p120-40fps': '1080p 120 Hz HDR 40 fps',
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def load_builds():
    """What ../stub/build.py and ../stub40/build.py wrote, by profile id."""
    builds = {}
    path = HERE.parent / 'stub/out/manifest.json'
    if path.exists():
        m = json.loads(path.read_text())
        for profile_id, state in m['states'].items():
            code = m['code_families'][state['family']]
            assert state['build_id'] == code['build_id']
            builds[profile_id] = {'dir': path.parent, 'code': code, 'state': state, 'hook': m['hook'],
                                  'layout': m['state']['field_offsets']}
    path = HERE.parent / 'stub40/out/manifest.json'
    if path.exists():
        m = json.loads(path.read_text())
        builds[m['profile']] = {'dir': path.parent, 'code': m['code'], 'state': m['state'], 'hook': m['hook'],
                                'layout': m['state']['field_offsets']}
    if not builds:
        raise SystemExit('nothing built yet: run ../stub/build.py and ../stub40/build.py first')
    return {p: builds[p] for p in profile_data.PROFILE_IDS if p in builds}


def label(key):
    names = {'setup': 'Motion data: setup (leave on)',
             'hook': 'Motion data: hook (leave on)',
             # The one switch a person uses. Which profile a file is for is in its title and in the checked
             # numbers of its state, not in these labels.
             'run': 'Motion data for Veyra',
             'chk_motion': 'Motion data: motion buffer ready (check)',
             'chk_depth': 'Motion data: depth buffer ready (check)',
             'chk_video': 'Motion data: video setup ready (check)'}
    if key in names:
        return names[key]
    kind, number = key.rstrip('0123456789'), key[len(key.rstrip('0123456789')):]
    if kind == 'state' and number == '':
        return 'Motion data: state (leave on)'
    return 'Motion data: %s %s (leave on)' % (kind, number)


def checks(profile_id):
    """Read-only checks: the game's motion and depth buffers have the profile's size, and the game's own video
    values are the profile's (screen count, second output off, HDR or SDR format, frame time, and for the 60 Hz
    profiles the flip interval)."""
    p = profile_data.standard_values(profile_id)
    d1_mask, d1_value, d2_value = profile_data.input_words(p['in_w'], p['in_h'])
    desc_on = struct.pack('<III', 0, d1_value, d2_value).hex().upper()
    desc_mask = struct.pack('<III', 0, d1_mask, 0xffffffff).hex().upper()
    video = [('E7BBAC4', struct.pack('<I', p['screen_count']).hex().upper()),
             ('E7BBAAC', '00'),
             ('E7BBA94', '%02X' % p['format_byte']),
             ('E3BE220', struct.pack('<I', p['cadence_us']).hex().upper())]
    if not p['flags'] & profile_data.RATE_120HZ:
        video.append(('E7BBB08', '%02X' % p['rate_game']))
    return {
        'chk_motion': [{'offset': 'D6FABE0', '_ptr': 'D6FABE0,8,28,18,0',
                        'on': desc_on, 'off': desc_on, '_mask': desc_mask}],
        'chk_depth': [{'offset': 'BF1A428', '_ptr': 'BF1A428,8,28,18,0',
                       'on': desc_on, 'off': desc_on, '_mask': desc_mask}],
        'chk_video': [{'offset': at, 'on': value, 'off': value, '_mask': 'FF' * (len(value) // 2)}
                      for at, value in video],
    }


def credits(profile_id, build):
    return 'Motion data %s; build %s; code %s; state %s' % (
        profile_id, build['code']['build_id'], build['code']['sha256'][:8], build['state']['sha256'][:8])


def output_file(profile_id, version=GAME_VERSIONS[0]):
    return OUT / ('%s_%s_motiondata_%s.json' % (TITLE_ID, version, profile_id))


def pieces(data):
    return [(offset, data[offset:offset + PIECE]) for offset in range(0, len(data), PIECE)]


def locations(items, at):
    return [{'offset': '%X' % (at + offset), 'on': chunk.hex().upper(), 'off': '00' * len(chunk)}
            for offset, chunk in items]


def make_doc(profile_id, build, version=GAME_VERSIONS[0]):
    code = (build['dir'] / build['code']['file']).read_bytes()
    state = (build['dir'] / build['state']['file']).read_bytes()
    layout = build['layout']
    code_at = int(build['code']['at'], 16)
    assert sha(code) == build['code']['sha256'] and sha(state) == build['state']['sha256']
    assert state[layout['build_id']:layout['build_id'] + 4] == bytes.fromhex(build['code']['sha256'])[:4]
    block = state[layout['profile']:layout['profile'] + profile_data.PROFILE_SIZE]
    assert block == profile_data.pack_profile(profile_id, layout)
    assert not profile_data.profile_errors(block, layout)

    # Every file has the same twelve entries in the same order: code 1-3, state 1-3, hook, setup, the switch, three
    # checks. The helper saves on/off per game by entry number, and a saved switch wins over the file's own flag,
    # so a person who changes profile keeps their switches only if every number means the same in every file.
    # State: only the pieces that are not all zero. The stub's working memory starts as zeros and is never written
    # by the file, so the helper never puts it back. 32 pieces to an entry; a state that would fill fewer than
    # three entries that way is cut into three equal parts instead.
    code_pieces = pieces(code)
    span = (len(code_pieces) + 2) // 3
    code_groups = [code_pieces[i * span:(i + 1) * span] for i in range(3)]
    assert all(len(group) <= GROUP for group in code_groups)
    state_pieces = [piece for piece in pieces(state) if any(piece[1])]
    state_groups = [state_pieces[i:i + GROUP] for i in range(0, len(state_pieces), GROUP)]
    if len(state_groups) < 3:
        part = (len(state_pieces) + 2) // 3
        state_groups = [state_pieces[i * part:(i + 1) * part] for i in range(3)]
    assert len(state_groups) == 3 and all(group and len(group) <= GROUP for group in state_groups)
    code_keys = ['code1', 'code2', 'code3']
    state_keys = ['state1', 'state2', 'state3']

    requires = {'setup': ['hook', 'chk_motion', 'chk_depth', 'chk_video'], 'run': ['setup']}
    if len(code_keys) + len(state_keys) <= NEED_MAX:
        requires['hook'] = code_keys + state_keys
    else:
        requires[code_keys[-1]] = code_keys[:-1]
        requires[state_keys[-1]] = state_keys[:-1]
        requires['hook'] = [code_keys[-1], state_keys[-1]]
    if profile_data.family_for(profile_id) == '40':
        # Data may only be on while the game's video values are still the profile's.
        requires['run'] = ['setup', 'chk_video']
    assert all(len(needed) <= NEED_MAX for needed in requires.values())

    quiet = {'type': 'checkbox', '_silent': True}
    left_on = {**quiet, '_sonic_enabled': True}
    hook = build['hook']
    heartbeat = {'setup': {'_heartbeat': 'latch'}, 'run': {'_heartbeat': 'hold', '_heartbeat_ms': 3000}}
    memory = {'hook': [{'offset': '%X' % int(hook['at'], 16), 'on': hook['new'].upper(),
                        'off': hook['old'].upper()}],
              'setup': [{'offset': SETUP_AT, 'on': '01', 'off': '00'}],
              'run': [{'offset': RUN_AT, 'on': '01', 'off': '00'}],
              **checks(profile_id)}
    for key, group in zip(code_keys, code_groups):
        memory[key] = locations(group, code_at)
    if profile_id in CLOSE_FIX_PROFILES and version == CLOSE_FIX_VERSION:
        # one more location in the first code entry: the entry count and every entry number stay as they are
        memory[code_keys[0]].append(dict(CLOSE_FIX))
        assert len(memory[code_keys[0]]) <= GROUP
    for key, group in zip(state_keys, state_groups):
        memory[key] = locations(group, STATE_AT)
    order = [*code_keys, *state_keys, 'hook', 'setup', 'run', 'chk_motion', 'chk_depth', 'chk_video']
    assert order.index('hook') == ENTRY['hook'] and order.index('setup') == ENTRY['setup'] and \
        order.index('run') == ENTRY['run'] and len(order) == ENTRY['count']
    assert all(len(label(key)) <= 63 for key in order)
    mods = []
    for key in order:
        mod = {'name': label(key), **(quiet if key == 'run' or key.startswith('chk_') else left_on),
               **heartbeat.get(key, {})}
        if key in requires:
            mod['_requires'] = [label(k) for k in requires[key]]
        mod['memory'] = memory[key]
        mods.append(mod)
    return {
        'name': 'Grand Theft Auto VI motion data (%s)' % TITLES[profile_id], 'id': TITLE_ID,
        'version': version, '_version_lock': True, 'process': 'eboot.bin',
        'credits': credits(profile_id, build),
        'mods': mods,
    }


def encode(doc):
    return json.dumps(doc, indent=1).encode()


def build():
    OUT.mkdir(exist_ok=True)
    for version in GAME_VERSIONS:
        for profile_id, made in load_builds().items():
            data = encode(make_doc(profile_id, made, version))
            output_file(profile_id, version).write_bytes(data)
            print(json.dumps({'profile': profile_id, 'version': version, 'out': str(output_file(profile_id, version)),
                              'sha256': sha(data), 'bytes': len(data)}))


def verify(path):
    """The file must be exactly what this build writes for one profile."""
    data = Path(path).read_bytes()
    try:
        doc = json.loads(data)
    except ValueError:
        doc = None
    builds = load_builds()
    version = doc.get('version') if isinstance(doc, dict) and doc.get('version') in GAME_VERSIONS else GAME_VERSIONS[0]
    expected = {profile_id: make_doc(profile_id, made, version) for profile_id, made in builds.items()}
    found = [profile_id for profile_id, want in expected.items() if doc == want]
    bad = []
    if not found:
        named = [p for p, want in expected.items() if isinstance(doc, dict) and doc.get('name') == want['name']]
        if not named:
            bad.append('not a file of this build: title does not name a built profile')
        else:
            want, got = expected[named[0]], doc
            bad += ['file header: ' + key for key in want if key != 'mods' and got.get(key) != want[key]]
            have = got.get('mods') if isinstance(got.get('mods'), list) else []
            if len(have) != len(want['mods']):
                bad.append('cheat count')
            bad += ['cheat differs: ' + w['name'] for w, h in zip(want['mods'], have) if w != h]
    elif data != encode(expected[found[0]]):
        bad.append('same content, different file bytes')
    print(json.dumps({'file': str(path), 'profile': (found or [None])[0], 'version': version, 'sha256': sha(data),
                      'result': 'OK' if not bad else 'DIFFERENT', 'bad': bad}))
    if bad:
        raise SystemExit(2)


if __name__ == '__main__':
    if len(sys.argv) == 2 and sys.argv[1] == 'build':
        build()
    elif len(sys.argv) == 3 and sys.argv[1] == 'verify':
        verify(sys.argv[2])
    else:
        print(__doc__)
        raise SystemExit(1)

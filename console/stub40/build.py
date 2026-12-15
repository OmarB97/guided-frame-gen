#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Build one capture profile and its starting state. The default is 40 fps on a 120 Hz output.

Needs clang, ld.lld, objdump and llvm-mc. No game file is read. All game addresses are numbers relative to the
01.002.001 executable base.

  python3 build.py          builds into out/ and compares the result with the hashes below
  python3 build.py --any    builds without that comparison
  python3 build.py --group=N   1 Pro 40 fps, 2 1080p120 at 30 fps, 3 1080p60 at 30 fps, 4 1440p60 at 30 fps

Tools are taken from PATH. To use others, set CLANG, LD_LLD, OBJDUMP and LLVM_MC to their paths. The published
hashes come from LLVM 23.1.2 (clang, ld.lld and llvm-mc 23.1.2); other versions compile the same source to
different bytes.
"""
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent
OUT = ROOT / 'out'
O = OUT.name
STUB = ROOT.parent / 'stub'
PACKER = ROOT.parent / 'packer'
sys.path.insert(0, str(STUB))
sys.path.insert(0, str(ROOT.parent / 'profiles'))
import dispatch_template  # noqa: E402
import profile_data  # noqa: E402

CLANG = os.environ.get('CLANG', 'clang')
LD_LLD = os.environ.get('LD_LLD', 'ld.lld')
OBJDUMP = os.environ.get('OBJDUMP', 'objdump')
GAME_VERSION = '01.002.001'
PROFILE = '1080p120-40fps'
GROUP = int(sys.argv[1].split('=')[1]) if len(sys.argv) > 1 and sys.argv[1].startswith('--group=') else 1
if GROUP not in (1, 2, 3, 4):
    raise SystemExit('expected --group=1, 2, 3 or 4')
os.environ['GFG_GROUP'] = str(GROUP)
if GROUP != 1:
    OUT = ROOT / ('out-pieces-' + str(GROUP))
    O = OUT.name


def c_number(name):
    """A number entry.c fixes, by its name there: the one '#define NAME n' line or 'NAME=n' of an enum."""
    text = (ROOT / 'entry.c').read_text()
    found = re.findall(r'^#define %s (\w+)' % name, text, re.M) + re.findall(r'[{,]\s*%s=(\w+)' % name, text)
    assert len(found) == 1, '%s: %d definitions in entry.c' % (name, len(found))
    return int(found[0], 0)


CODE_AT, CODE_END = c_number('M40_CODE_AT'), 0x8F6C000
STATE_AT, STATE_ROOM = c_number('M40_STATE_OFF'), c_number('M40_STATE_ROOM')
HOOK_AT, HOOK_OLD, HOOK_NEW = 0x852213D, 0x70, 0x74
SETUP_AT, RUN_AT = c_number('M40_SETUP_OFF'), c_number('M40_RUN_OFF')
PIECES_AT = c_number('M40_PIECES_OFF')   # the pieces switch byte; the state must end below it
# The code lies in five places in the unused bytes at the end of the game's code: two below the entry, one from the
# entry up, two behind it (stub.ld names the functions of each). Each is (section, first byte, end).
PLACES = (('.text.low', 0x8F69310, 0x8F69500), ('.text.mid', 0x8F69570, CODE_AT),
          ('.text', CODE_AT, 0x8F6A800), ('.text.tick', 0x8F6A9C0, 0x8F6B400), ('.text.high', 0x8F6B630, CODE_END))
# Never ours, whatever stub.ld says: the bytes the public fps unlocker writes there when its own frame generation is
# off. Up to v1.32 that is the 111 bytes of its 120 Hz hook at 0x8F69500. From v2.0.0 to v2.1.1 (it is called
# ViceTuner since v2.0.0) it is up to five pieces of code at 0x8F6A800 to 0x8F6A9B7, the 120 Hz hook among them. In
# v2.2.0 it is up to seven pieces at 0x8F6B400 to 0x8F6B62F, which its own notes give as the whole of its code
# there. A layout that puts a byte on any of the three is refused below.
KEEP_OUT = ((0x8F69500, 0x8F69570, 'the fps unlocker up to v1.32'),
            (0x8F6A800, 0x8F6A9C0, 'ViceTuner v2.0.0 to v2.1.1'),
            (0x8F6B400, 0x8F6B630, 'ViceTuner v2.2.0'))
# The same for the state: ViceTuner from v2.1.0 on writes 12 bytes at 0xE7C7F00 when its weather fix is on,
# in the unused memory between the state's end and the three switch bytes. The state must end below them.
STATE_KEEP_OUT = (0xE7C7F00, 0xE7C7F0C, 'ViceTuner v2.1.0 to v2.2.0')
# The weights of the pieces pass, one table for each value of the switch byte (1 average, 2 picks,
# 3 soft; the header's table number is one less), one row for each value of the frame counter and 3. A row gives
# the weights of the 2x2 block's pixels in the order (0,0), (1,0), (0,1), (1,1) and adds up to 16. "picks" shows
# one pixel of the block on each frame: (0,0), (1,1), (1,0), (0,1), so four frames hold the whole 4K picture.
PIECES_TABLES = (
    ('average', ((4, 4, 4, 4),) * 4),
    ('picks', ((16, 0, 0, 0), (0, 0, 0, 16), (0, 16, 0, 0), (0, 0, 16, 0))),
    ('soft', ((10, 2, 2, 2), (2, 2, 2, 10), (2, 10, 2, 2), (2, 2, 10, 2))),
)
RATE_AT = 0xE7BBB08
FLIP_STUB = 0x8F69210   # the game's flip call goes here; the hook changes one byte of the call's distance
assert CODE_AT - FLIP_STUB == (HOOK_NEW - HOOK_OLD) << 8
STATE_MAGIC = c_number('M40_MAGIC')
FAMILY_FLAGS = ['-DMD_FLEX_IMAGE', '-DMD_BUILD_FAMILY=120', '-DMD_BUILD_STAGE=2', '-DGFG_GROUP=' + str(GROUP)]
# Numbers fixed in entry.c that the manifest names: our pictures of the game picture and the data pictures, each
# used in turn; the most flips that may wait in the queue; how long to wait for room in it (0: never).
PIECE_BANKS, DATA_BANKS, QUEUE_LIMIT, QUEUE_WAIT_MS = (
    c_number(name) for name in ('M40_PIECE_BANKS', 'M40_BANKS', 'M40_QUEUE_LIMIT', 'M40_QUEUE_WAIT_MS'))
# The build this source is known by, made with LLVM 23.1.2 and the LZMA library of Python 3.14: SHA-256 of the
# code file and of the state.
PUBLISHED = {'code': '74388411000862edb89464c69692acd876ebef2aa46c01797b7ba370ce6fb7e9',
             'state': 'e3921c3f87efc36c6ebdd87b78feef342afdc29fa6315a11dc367d18ff179683'}
# The GPU cache packets the sender puts before and after each program (the same words the game uses around its
# own compute passes). The sender checks them before it sets anything up.
PRE_PASS = struct.pack('<8I', 0xC0065800, 0, 0xFFFFFFFF, 0x00FFFFFF, 0, 0, 0x19, 0x0002C380)
POST_PASS = struct.pack('<2I', 0xC0004600, 0x407) + PRE_PASS


def run(*args, cwd=ROOT):
    return subprocess.check_output(args, cwd=cwd, text=True)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def compile_code():
    flags = ['-target', 'x86_64-unknown-freebsd', '-ffreestanding', '-ffunction-sections',
             '-fno-stack-protector', '-fPIC', '-Oz', '-mno-sse', '-mno-mmx', '-fno-vectorize',
             '-fno-slp-vectorize',
             # For size: no frame pointer in the C functions (hook.S keeps its own), the choice of instructions
             # tuned for the console's processor (still nothing an older x86-64 lacks), and only the very smallest
             # helpers put into their callers.
             '-fomit-frame-pointer', '-mtune=znver2', '-mllvm', '-inline-threshold=5',
             # For size again, about 600 bytes together. Without any one of them the code does not fit its five
             # places as stub.ld lays it out (tick40 cannot be split and must fit the place between two stretches
             # that are not ours; it does with flip_refused as a function of its own, entry.c).
             # They are compiler settings few projects use, so the host test was also built for x86-64
             # with them and run, and the linked code was checked against what the first of them assumes
             # (README.md, "The build", says how). In turn: a caller
             # knows which registers a function of this file really changes and keeps values in the others
             # across the call (enable-ipra); loops keep their plain index instead of a second running pointer
             # (disable-lsr); the blocks of a function stay in source order (disable-block-placement); no copies
             # of a test are made to shorten a jump chain (jump-threading-threshold=0).
             '-mllvm', '-enable-ipra', '-mllvm', '-disable-lsr', '-mllvm', '-disable-block-placement',
             '-mllvm', '-jump-threading-threshold=0',
             '-Wall', '-Wextra', '-Werror', *FAMILY_FLAGS,
             # Functions of the shared sources are left unused on purpose (the profile's range checks run in the
             # host test below, not on the console).
             '-Wno-unused-function']
    run(CLANG, *flags, '-c', 'entry.c', '-o', O + '/entry.o')
    run(CLANG, *flags, '-c', str(STUB / 'hook.S'), '-o', O + '/hook.o')
    # The 40 fps build (group 1) needs every byte of tick40's place for tick40, so stub.ld keeps available_dwords in the
    # last place. The 30 fps builds have room beside tick40 and none to spare in the last place: there it stays beside
    # tick40, as before the camera was sent.
    script = open('stub.ld').read()
    if GROUP != 1:
        plain = '.text.tick : { *(.text.tick40) }'
        assert script.count(plain) == 1
        script = script.replace(plain, '.text.tick : { *(.text.tick40) *(.text.available_dwords) }')
    open(O + '/stub.ld', 'w').write(script)
    for name, extra in ((O + '/code.elf', []), (O + '/code.bin', ['--oformat=binary'])):
        run(LD_LLD, '--gc-sections', '--no-undefined', '-T', O + '/stub.ld', *extra,
            '-o', name, O + '/hook.o', O + '/entry.o')
    code = (OUT / 'code.bin').read_bytes()
    # The game's code area can be executed but not read: the code block must hold no data.
    sections = run(OBJDUMP, '-h', O + '/code.elf')
    assert not any(name in sections for name in ('.rodata', '.data', '.got', '.bss'))
    assert 'RELOCATION RECORDS' not in run(OBJDUMP, '-r', O + '/code.elf')
    assert re.search(r'0*%x\s+g\s+F\s+\.text.*md_hook' % CODE_AT, run(OBJDUMP, '-t', O + '/code.elf'))
    # code.bin starts at the first place and runs to the end of the last; the bytes between the places are zeros
    # in it and are never written to the console. Every section of the linked file that is loaded must be one of
    # the five places, start at its address and end inside it, and none may hold a byte of a stretch that is
    # another project's.
    places = PLACES
    loaded = {name: (int(size, 16), int(at, 16)) for name, size, at in
              re.findall(r'^\s*\d+\s+(\S+)\s+([0-9a-f]{8})\s+([0-9a-f]{16})\s+(?:TEXT|DATA|BSS)', sections, re.M)}
    assert sorted(loaded) == sorted(name for name, _, _ in places), loaded
    file_at = places[0][1]
    ranges, covered = [], bytearray(len(code))
    for name, at, end in places:
        size, linked_at = loaded[name]
        assert linked_at == at and 0 < size <= end - at, '%s does not fit its place' % name
        for low, high, whose in KEEP_OUT:
            assert not (at < high and at + size > low), '%s touches the bytes of %s' % (name, whose)
        covered[at - file_at:at - file_at + size] = bytes([1]) * size
        ranges.append({'at': hex(at), 'bytes': size, 'room': end - at})
    assert len(covered) == len(code) == places[-1][1] - file_at + loaded[places[-1][0]][0]
    assert not any(byte for byte, ours in zip(code, covered) if not ours), 'bytes outside the five places'
    assert code[CODE_AT - file_at:][:4] == bytes.fromhex('554889e5')
    return code, {'file_at': hex(file_at), 'ranges': ranges}


def make_state(layout, bundle, programs, code_digest):
    state = bytearray(layout['size'])
    struct.pack_into('<I', state, layout['magic'], STATE_MAGIC)
    state[layout['build_id']:layout['build_id'] + 4] = code_digest[:4]
    for index, entry in enumerate(programs['entries']):
        struct.pack_into('<IIII', state, layout['programs'] + index * 16, entry['offset'], entry['bytes'],
                         int(entry['header_resource1_low16'], 16), entry.get('lds_bytes', 0))
    state[layout['packet']:layout['packet'] + 148] = dispatch_template.as_bytes()
    state[layout['pre']:layout['pre'] + 32] = PRE_PASS
    state[layout['post']:layout['post'] + 40] = POST_PASS
    state[layout['blob']:layout['blob'] + len(bundle)] = bundle
    if 'weights' in layout:
        for number, (_, rows) in enumerate(PIECES_TABLES):
            for row, weights in enumerate(rows):
                assert len(weights) == 4 and sum(weights) == 16 and min(weights) >= 0
                at = layout['weights'] + (number * 4 + row) * 4
                state[at:at + 4] = bytes(weights)
    profile = profile_data.pack_profile(PROFILE, layout)
    # The pieces bundle's base data program has no six-bit form: the profile must not ask for it (the sender's
    # setup check refuses it as well).
    assert not profile_data.standard_values(PROFILE)['flags'] & profile_data.SIX_BIT
    assert not profile_data.profile_errors(profile, layout)
    if GROUP != 1:
        # The wire window, grid, headers and dispatch scales stay at 1080p.
        # Only the registered surfaces and game clock vary.
        profile = profile_data.pack_group(GROUP, layout)
    state[layout['profile']:] = profile
    struct.pack_into('<I', state, layout['meta_crc'], zlib.crc32(state[layout['programs']:]))
    # Everything before `magic` is the sender's working memory. It must start as zeros, and it must not share a
    # 120-byte piece of the cheat file with the fixed part: the helper puts changed pieces back.
    assert state[:layout['magic']] == bytes(layout['magic']) and layout['magic'] % c_number('M40_WRITE_BYTES') == 0
    assert STATE_AT + len(state) <= PIECES_AT and RUN_AT < 0xE7C8000
    assert STATE_AT + len(state) <= STATE_KEEP_OUT[0] and STATE_KEEP_OUT[1] <= PIECES_AT, \
        'the state or a switch byte touches the bytes of %s' % STATE_KEEP_OUT[2]
    return bytes(state)


def main():
    OUT.mkdir(exist_ok=True)
    versions = {'clang': run(CLANG, '--version').splitlines()[0], 'ld.lld': run(LD_LLD, '--version').splitlines()[0]}
    run(sys.executable, 'build.py', cwd=PACKER)
    run(sys.executable, 'build_slot2_native.py', cwd=PACKER)
    print(run(sys.executable, 'build_slot2_blob.py', cwd=PACKER).strip().splitlines()[-1])
    code, places = compile_code()
    digest = hashlib.sha256(code).digest()
    code_bytes, code_room = (sum(place[key] for place in places['ranges']) for key in ('bytes', 'room'))
    run(CLANG, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', *FAMILY_FLAGS,
        'layout.c', '-o', O + '/layout')
    layout = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', run(O + '/layout'))}
    assert layout['size'] <= STATE_ROOM and layout['profile_bytes'] == profile_data.PROFILE_SIZE
    programs = json.loads((PACKER / 'out/slot2-blob-manifest.json').read_text())
    state = make_state(layout, (PACKER / 'out/slot2-programs.lzma').read_bytes(), programs, digest)
    (OUT / 'state.bin').write_bytes(state)

    run(CLANG, '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall',
        '-Wextra', '-Werror', '-Wno-unused-function', *FAMILY_FLAGS, '-DM40_STATE_FILE="' + O + '/state.bin"',
        'host_test.c' if GROUP == 1 else 'host_group.c', '-o', O + '/host_test')
    host = run(O + '/host_test').strip()
    assert host.endswith('PASS (host mocks)'), host

    matches = (sha(code), sha(state)) == (PUBLISHED['code'], PUBLISHED['state'])
    if GROUP != 1:
        trace = [line for line in host.splitlines() if line.startswith('wire ')]
        assert len(trace) == 320
        (OUT / 'wire.trace').write_text('\n'.join(trace) + '\n')
        host = host.splitlines()[-1]
    manifest = {
        'group': GROUP, 'game_version': GAME_VERSION,
        'addresses_are': 'relative to the game executable load base',
        'tools': versions,
        'matches_published': matches,
        'profile': PROFILE,
        # 'at' is the entry. 'bytes' and 'room' are those of the five places together; 'file' starts at
        # 'file_at', and 'ranges' lists the five places that are written (the bytes between them never are).
        'code': {'at': hex(CODE_AT), 'room': code_room, 'file': 'code.bin', 'bytes': code_bytes,
                 'sha256': sha(code), 'build_id': digest[:4].hex(), **places},
        'state': {'at': hex(STATE_AT), 'room': STATE_ROOM, 'file': 'state.bin', 'bytes': len(state),
                  'sha256': sha(state), 'working_bytes': layout['dynamic_size'], 'field_offsets': layout},
        'build_id': {'at': hex(STATE_AT + layout['build_id']), 'source': 'first four bytes of the code SHA-256'},
        'hook': {'at': hex(HOOK_AT), 'old': '%02x' % HOOK_OLD, 'new': '%02x' % HOOK_NEW},
        'switches': {'setup': hex(SETUP_AT), 'run': hex(RUN_AT), 'pieces': hex(PIECES_AT)},
        'pieces': {'level': 3, 'variant': 'scene',
                   'pictures': layout['pieces_pictures'],
                   'queue_limit': QUEUE_LIMIT, 'data_banks': DATA_BANKS, 'queue_wait_ms': QUEUE_WAIT_MS,
                   'piece_banks': PIECE_BANKS,
                   'first_index': layout['pieces_first_index'],
                   'tables': {name: [list(r) for r in rows] for name, rows in PIECES_TABLES},
                   'switch_values': {'0': "the game's own picture", '1': 'average', '2': 'picks', '3': 'soft',
                                     '4': 'average, colour of the mean', '5': 'picks, colour of the mean',
                                     '6': 'soft, colour of the mean', '7': 'two pick pictures per game frame',
                                     '8': 'two pick pictures per game frame, colour of the mean'},
                   'state_room_below_switch': PIECES_AT - STATE_AT},
        'flip_rate_byte': hex(RATE_AT),
        'phases': {'0': 'NEW', '1': 'READY', '3': 'STOPPED', '4': 'FAILED'},
        'programs': programs,
        'host_test': host,
    }
    if GROUP != 1:
        manifest['codec_profile'] = manifest.pop('profile')
        manifest['profile'] = {2: '1080p120hz', 3: '1080p60hz', 4: '1440p60hz'}[GROUP] + '-30fps'
        manifest['switches']['group'] = hex(PIECES_AT - 1)
        assert STATE_AT + len(state) <= PIECES_AT - 1 and STATE_KEEP_OUT[1] <= PIECES_AT - 1
        manifest['pieces'].update(
            pictures=2, first_index=6 if GROUP == 2 else 2,
            refreshes=['data', 'A', 'B', 'B'] if GROUP == 2 else ['data', 'A + margins' if GROUP == 4 else 'A'],
            tables={'A': [0, 1, 3, 2], 'B': [3, 2, 0, 1]},
            switch_values={'7..18': 'picks with the selected group', 'other': 'plain game'},
            state_room_below_switch=PIECES_AT - 1 - STATE_AT)
    (OUT / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print('compiler: %s; linker: %s' % (versions['clang'], versions['ld.lld']))
    print('%d fps sender code %d bytes of %d in five places, %s build %s' % (40 if GROUP == 1 else 30, code_bytes, code_room, sha(code),
                                                                              digest[:4].hex()))
    for place in places['ranges']:
        print('  %d bytes of %d at %s' % (place['bytes'], place['room'], place['at']))
    print('state %d bytes of %d, %s' % (len(state), STATE_ROOM, sha(state)))
    print(host)
    if GROUP != 1:
        print('30 fps group %d built and checked' % GROUP)
    elif matches:
        print('matches the published build')
    elif '--any' in sys.argv[1:]:
        print('differs from the published build (--any: not an error)')
    else:
        raise SystemExit('differs from the published build: code %s, state %s; with --any this is not an error'
                         % (sha(code), sha(state)))

if __name__ == '__main__':
    main()

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Build the 40 fps sender (120 Hz output, two data pictures per game frame) and its starting state.

Needs clang, ld.lld, objdump and llvm-mc. No game file is read. All game addresses are numbers relative to the
01.002.001 executable base.

  python3 build.py         build, run the host test, compare with the published hashes
  python3 build.py --any   the same, but accept other hashes (after a change, or with another compiler version)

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
CODE_AT, CODE_END = 0x8F69610, 0x8F6C000
STATE_AT, STATE_ROOM = 0xE7C54E8, 11032
HOOK_AT, HOOK_OLD, HOOK_NEW = 0x852213D, 0x70, 0x74
SETUP_AT, RUN_AT = 0xE7C7FFE, 0xE7C7FFF
RATE_AT = 0xE7BBB08
FLIP_STUB = 0x8F69210   # the game's flip call goes here; the hook changes one byte of the call's distance
assert CODE_AT - FLIP_STUB == (HOOK_NEW - HOOK_OLD) << 8
STATE_MAGIC = 0x3444564D
FAMILY_FLAGS = ['-DMD_FLEX_IMAGE', '-DMD_BUILD_FAMILY=120', '-DMD_BUILD_STAGE=2']
PUBLISHED = {
    'status': 'built on 1 Dec 2026; ran on a PS5 Pro on 1 Dec 2026',
    'code': '44d4633aa92ee72994956b5490e10ec1619fe85bb2e611f31b1303d4acda6617',
    'state': '053470abd604e2e4e50be9301a9a97ebb3223b9a61bfdeebf94b3d7ef3757c43',
}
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
             '-fno-slp-vectorize', '-Wall', '-Wextra', '-Werror', *FAMILY_FLAGS]
    run(CLANG, *flags, '-c', 'entry.c', '-o', 'out/entry.o')
    run(CLANG, *flags, '-c', str(STUB / 'hook.S'), '-o', 'out/hook.o')
    for name, extra in (('out/code.elf', []), ('out/code.bin', ['--oformat=binary'])):
        run(LD_LLD, '--gc-sections', '--no-undefined', '-T', 'stub.ld', *extra, '-o', name,
            'out/hook.o', 'out/entry.o')
    code = (OUT / 'code.bin').read_bytes()
    assert code[:4] == bytes.fromhex('554889e5')
    assert CODE_AT + len(code) <= CODE_END, 'code does not fit its room'
    # The game's code area can be executed but not read: the code block must hold no data.
    sections = run(OBJDUMP, '-h', 'out/code.elf')
    assert not any(name in sections for name in ('.rodata', '.data', '.got', '.bss'))
    assert 'RELOCATION RECORDS' not in run(OBJDUMP, '-r', 'out/code.elf')
    assert re.search(r'0*%x\s+g\s+F\s+\.text.*md_hook' % CODE_AT, run(OBJDUMP, '-t', 'out/code.elf'))
    return code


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
    profile = profile_data.pack_profile(PROFILE, layout)
    assert not profile_data.profile_errors(profile, layout)
    state[layout['profile']:] = profile
    struct.pack_into('<I', state, layout['meta_crc'], zlib.crc32(state[layout['programs']:]))
    # Everything before `magic` is the sender's working memory. It must start as zeros, and it must not share a
    # 120-byte piece of the cheat file with the fixed part: the helper puts changed pieces back.
    assert state[:layout['magic']] == bytes(layout['magic']) and layout['magic'] % 120 == 0
    assert STATE_AT + len(state) <= SETUP_AT and RUN_AT < 0xE7C8000
    return bytes(state)


def main():
    accept_any = '--any' in sys.argv[1:]
    OUT.mkdir(exist_ok=True)
    versions = {'clang': run(CLANG, '--version').splitlines()[0], 'ld.lld': run(LD_LLD, '--version').splitlines()[0]}
    for script in ('build.py', 'build_slot2_native.py', 'build_slot2_blob.py'):
        last = run(sys.executable, script, cwd=PACKER).strip().splitlines()[-1]
    print(last)
    code = compile_code()
    digest = hashlib.sha256(code).digest()
    run(CLANG, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', *FAMILY_FLAGS,
        'layout.c', '-o', 'out/layout')
    layout = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', run('out/layout'))}
    assert layout['size'] <= STATE_ROOM and layout['profile_bytes'] == profile_data.PROFILE_SIZE
    programs = json.loads((PACKER / 'out/slot2-blob-manifest.json').read_text())
    state = make_state(layout, (PACKER / 'out/slot2-programs.lz4').read_bytes(), programs, digest)
    (OUT / 'state.bin').write_bytes(state)

    run(CLANG, '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall',
        '-Wextra', '-Werror', '-Wno-unused-function', *FAMILY_FLAGS, 'host_test.c', '-o', 'out/host_test')
    host = run('out/host_test').strip()
    assert host.endswith('PASS (host mocks)'), host

    matches = sha(code) == PUBLISHED['code'] and sha(state) == PUBLISHED['state']
    manifest = {
        'game_version': GAME_VERSION,
        'addresses_are': 'relative to the game executable load base',
        'tools': versions,
        'matches_published': matches,
        'published_status': PUBLISHED['status'],
        'profile': PROFILE,
        'code': {'at': hex(CODE_AT), 'room': CODE_END - CODE_AT, 'file': 'code.bin', 'bytes': len(code),
                 'sha256': sha(code), 'build_id': digest[:4].hex()},
        'state': {'at': hex(STATE_AT), 'room': STATE_ROOM, 'file': 'state.bin', 'bytes': len(state),
                  'sha256': sha(state), 'working_bytes': layout['dynamic_size'], 'field_offsets': layout},
        'build_id': {'at': hex(STATE_AT + layout['build_id']), 'source': 'first four bytes of the code SHA-256'},
        'hook': {'at': hex(HOOK_AT), 'old': '%02x' % HOOK_OLD, 'new': '%02x' % HOOK_NEW},
        'switches': {'setup': hex(SETUP_AT), 'run': hex(RUN_AT)},
        'flip_rate_byte': hex(RATE_AT),
        'phases': {'0': 'NEW', '1': 'READY', '3': 'STOPPED', '4': 'FAILED'},
        'programs': programs,
        'host_test': host,
    }
    (OUT / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print('compiler: %s; linker: %s' % (versions['clang'], versions['ld.lld']))
    print('40 fps sender code %d bytes of %d, %s build %s' % (len(code), CODE_END - CODE_AT, sha(code),
                                                               digest[:4].hex()))
    print('state %d bytes of %d, %s' % (len(state), STATE_ROOM, sha(state)))
    print(host)
    if matches:
        print('matches the published build (%s)' % PUBLISHED['status'])
    elif accept_any:
        print('DIFFERS from the published build (accepted with --any)')
    else:
        raise SystemExit('DIFFERS from the published build: code %s, published %s. The published bytes come from '
                         'LLVM 23.1.2. Run with --any to keep this build anyway.' % (sha(code)[:8],
                                                                                    PUBLISHED['code'][:8]))


if __name__ == '__main__':
    main()

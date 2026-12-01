#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Build the console stub (60 Hz code family) and one starting state per 60 Hz profile.

Needs clang, ld.lld and objdump, and llvm-mc for the packer. No game file is read.
All game addresses are numbers relative to the 01.002.001 executable base.

  python3 build.py         build, run the host test, compare with the published hashes
  python3 build.py --any   the same, but accept other hashes (after a change, or with another compiler version)

Tools are taken from PATH. To use others, set CLANG, LD_LLD, OBJDUMP and LLVM_MC to their paths.
The published hashes come from LLVM 23.1.2 (clang 23.1.2, ld.lld 23.1.2, llvm-mc 23.1.2). Apple clang 21.0.0 and
other versions compile the same source to different code bytes; those builds are not the ones that ran on a console.

entry.c, profile.h, layout.c and host_test.c also hold a 120 Hz code family (MD_BUILD_FAMILY=120). This release does
not build it.
"""
import hashlib
import json
import os
import re
import subprocess
import sys
from pathlib import Path

import dispatch_template

ROOT = Path(__file__).resolve().parent
OUT = ROOT / 'out'
PACKER = ROOT.parent / 'packer'
sys.path.insert(0, str(ROOT.parent / 'profiles'))
import profile_data  # noqa: E402

CLANG = os.environ.get('CLANG', 'clang')
LD_LLD = os.environ.get('LD_LLD', 'ld.lld')
OBJDUMP = os.environ.get('OBJDUMP', 'objdump')
GAME_VERSION = '01.002.001'
CODE_AT, CODE_ROOM = 0x8F69610, 0x8F6C000 - 0x8F69610
STATE_AT, STATE_ROOM = 0xE7C54E8, 11032
HOOK_AT, HOOK_OLD, HOOK_NEW = 0x852213D, 0x70, 0x74
SETUP_AT, RUN_AT = 0xE7C7FFE, 0xE7C7FFF
RATE_AT = 0xE7BBB08
FLIP_STUB = 0x8F69210   # the game's flip call goes here; the hook changes one byte of the call's distance
assert CODE_AT - FLIP_STUB == (HOOK_NEW - HOOK_OLD) << 8
FAMILY = '60'
FAMILY_FLAGS = ['-DMD_BUILD_FAMILY=60']
PROFILES = tuple(p for p in profile_data.BUILT_IDS if profile_data.family_for(p) == FAMILY)
# The published bytes and whether they have run on a console. README.md has the build before them.
PUBLISHED = {
    'status': 'built on 1 Dec 2026; ran on a PS5 Pro on 1 Dec 2026 with the 1080p60 file',
    'code': '497abbb2e911627372dc2a73527b4d5552baf350779a8e5651d5e35e91530a35',
    'states': {
        'standard-v2': 'eabd286e472ccfe4f66208d4ab814af8f4951a4c729862b5e1b71c4ee9bc1387',
    },
}


def run(*args, cwd=ROOT):
    return subprocess.check_output(args, cwd=cwd, text=True)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def tool_versions():
    return {'clang': run(CLANG, '--version').splitlines()[0],
            'ld.lld': run(LD_LLD, '--version').splitlines()[0]}


def resource_word(source):
    """Audit non-comment register references against HEADER.md's formula."""
    lines = ((PACKER / source).read_text().splitlines())
    text = '\n'.join(line.split('//', 1)[0] for line in lines)

    def highest(prefix):
        refs = re.findall(r'\b' + prefix + r'(?:\[(\d+):(\d+)\]|(\d+))(?!\w)', text)
        assert refs, source + ': no ' + prefix + ' registers'
        return max(int(end or single) for _, end, single in refs)
    vector = highest('v') + 1
    scalar = highest('s') + 1 + (2 if re.search(r'\bvcc\b', text) else 0)
    return (((scalar + 7) // 8 - 1) << 6) | ((vector + 3) // 4 - 1)


def compile_code():
    flags = ['-target', 'x86_64-unknown-freebsd', '-ffreestanding',
             '-fno-stack-protector', '-fPIC', '-Oz', '-mno-sse', '-mno-mmx',
             '-fno-vectorize', '-fno-slp-vectorize', '-Wall', '-Wextra',
             '-Werror', '-DMD_FLEX_IMAGE', *FAMILY_FLAGS]
    entry, hook = 'out/entry-60.o', 'out/hook-60.o'
    elf, binary = 'out/code-60.elf', 'out/code-60.bin'
    run(CLANG, *flags, '-c', 'entry.c', '-o', entry)
    run(CLANG, *flags, '-c', 'hook.S', '-o', hook)
    run(LD_LLD, '-T', 'stub.ld', '--no-undefined', '-o', elf, hook, entry)
    run(LD_LLD, '-T', 'stub.ld', '--no-undefined', '--oformat=binary',
        '-o', binary, hook, entry)
    code = (ROOT / binary).read_bytes()
    assert code[:4] == bytes.fromhex('554889e5')
    assert len(code) <= CODE_ROOM - 2, 'code exceeds cave, including two-byte margin'
    sections = run(OBJDUMP, '-h', elf)
    assert '.rodata' not in sections and '.got' not in sections and \
           '.data' not in sections, 'code block must be text only'
    assert 'RELOCATION RECORDS' not in run(OBJDUMP, '-r', elf)
    assert re.search(r'0*%x\s+g\s+F\s+\.text.*md_hook' % CODE_AT,
                     run(OBJDUMP, '-t', elf))
    return code


def state_for(profile_id, layout, program, packet, code_digest):
    state = bytearray(layout['size'])
    state[layout['since_flip']:layout['since_flip'] + 4] = b'\xff' * 4
    assert len(program) == layout['code_bytes']
    assert len(packet) == layout['packet_bytes']
    for name, data in (('code', program), ('packet_a', packet)):
        state[layout[name]:layout[name] + len(data)] = data
    state[layout['build_id']:layout['build_id'] + 4] = code_digest[:4]
    profile = profile_data.pack_profile(profile_id, layout)
    state[layout['profile']:layout['profile'] + len(profile)] = profile
    assert not profile_data.profile_errors(profile, layout)
    assert state[layout['header']:layout['header'] + layout['header_bytes']] == \
           bytes(layout['header_bytes'])
    assert layout['profile'] + profile_data.PROFILE_SIZE == layout['size']
    # State patches write only nonzero 120-byte pieces. A reapply must never
    # erase the stock interval captured by the running stub.
    stock_piece = (layout['rate_stock'] // 120) * 120
    assert stock_piece == (layout['rate_stock_valid'] // 120) * 120
    assert state[stock_piece:stock_piece + 120] == bytes(120), \
        'stock interval bookkeeping shares a reapplied state piece'
    assert STATE_AT + len(state) <= SETUP_AT and RUN_AT < 0xE7C8000
    return bytes(state), profile


def main():
    accept_any = '--any' in sys.argv[1:]
    versions = tool_versions()
    OUT.mkdir(exist_ok=True)
    # The packer builder owns the program bytes. Rebuild instead of using an
    # asset copied from somewhere else.
    print(run(sys.executable, 'build.py', cwd=PACKER).strip())
    program_hdr = (PACKER / 'out/packer_cs_v2.bin').read_bytes()
    program_sdr = (PACKER / 'out/packer_cs_v2_sdr.bin').read_bytes()
    assert len(program_hdr) == len(program_sdr) == 840
    assert sha(program_hdr) == '077e2d508b4a81291d9dc6655ebdfbb3cf7200ec0d3058e2e381f33e75e17d08'
    assert resource_word('packer_cs_v2.s') == 0x014f
    code = compile_code()
    digest = hashlib.sha256(code).digest()
    run(CLANG, '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2',
        *FAMILY_FLAGS, 'layout.c', '-o', 'out/layout-60')
    layout = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', run('out/layout-60'))}
    assert layout['size'] <= STATE_ROOM and layout['phase'] == 0 and \
           layout['since_flip'] == 8 and layout['profile_bytes'] == 176
    packet = dispatch_template.as_bytes()
    assert len(packet) == 148
    (OUT / 'dispatch_template.bin').write_bytes(packet)
    states, profiles = {}, {}
    for profile_id in PROFILES:
        program = program_sdr if '-sdr' in profile_id else program_hdr
        state, profile = state_for(profile_id, layout, program, packet, digest)
        (OUT / ('state-' + profile_id + '.bin')).write_bytes(state)
        states[profile_id] = {'bytes': len(state), 'sha256': sha(state),
                              'file': 'state-' + profile_id + '.bin',
                              'family': FAMILY,
                              'build_id': digest[:4].hex(),
                              'packer_sha256': sha(program),
                              'profile_crc32': '%08x' % int.from_bytes(profile[-4:], 'little')}
        profiles[profile_id] = profile_data.standard_values(profile_id)

    run(CLANG, '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2',
        *FAMILY_FLAGS, 'host_test.c', '-o', 'out/host_test-60')
    host = run('out/host_test-60').strip()
    assert host.endswith('PASS (host mocks)'), host

    matches = sha(code) == PUBLISHED['code'] and all(
        states[name]['sha256'] == value for name, value in PUBLISHED['states'].items())
    manifest = {
        'game_version': GAME_VERSION,
        'addresses_are': 'relative to the game executable load base',
        'tools': versions,
        'matches_published': matches,
        'published_status': PUBLISHED['status'],
        'code_families': {FAMILY: {'at': hex(CODE_AT), 'room': CODE_ROOM,
                                   'file': 'code-60.bin', 'bytes': len(code),
                                   'sha256': sha(code), 'build_id': digest[:4].hex()}},
        'build_id': {'at': hex(STATE_AT + layout['build_id']),
                     'source': 'first four bytes of the code SHA-256'},
        'state': {'at': hex(STATE_AT), 'room': STATE_ROOM,
                  'bytes': states['standard-v2']['bytes'],
                  'sha256': states['standard-v2']['sha256'],
                  'field_offsets': layout},
        'states': states,
        'profiles': profiles,
        'profile_statuses': {'16': 'program header in the running game is not the expected one',
                             '17': 'profile missing or damaged',
                             '18': 'profile value out of range',
                             '19': 'console output mode mismatch (only for a profile that lists output modes; '
                                   'the 60 Hz profiles list none)',
                             '20': 'level form, output descriptor, or embedded shader mismatch',
                             '24': 'profile belongs to the other code family'},
        'hook': {'at': hex(HOOK_AT), 'old': '%02x' % HOOK_OLD,
                 'new': '%02x' % HOOK_NEW},
        'switches': {'setup': hex(SETUP_AT), 'run': hex(RUN_AT)},
        'flip_rate_byte': hex(RATE_AT),
        'source_header': {'at': '0xa3f0d28', 'bytes': 304,
                          'expected_crc32': '0xcb990eec', 'mismatch_status': 16,
                          'guard_stage': 'after restoring the copied live header',
                          'relative_fields': ['0x08', '0x20', '0x28', '0xe0',
                                              '0xe8', '0xf0', '0xf8', '0x100'],
                          'program_pointer_fields': ['0x10', '0x94'],
                          'file_form_accepted': True,
                          'edit_bytes': [['0x44', '48'], ['0x45', '03'],
                                         ['0x76', '02'], ['0xb4', '4f'],
                                         ['0xb5', '01'],
                                         ['0xbc', '84'], ['0x10a', '02']],
                          'copied_at_setup': True, 'initial_state_zero': True},
        'phases': {'0': 'NEW', '1': 'HELD', '2': 'DRAINING',
                   '3': 'DONE', '4': 'FAILED'},
        'data_images': {'set': 1, 'first_index': 2,
                        'count_by_profile': {name: profiles[name]['data_count'] for name in profiles}},
        'packer_programs': {
            'hdr': {'bytes': len(program_hdr), 'sha256': sha(program_hdr)},
            'sdr': {'bytes': len(program_sdr), 'sha256': sha(program_sdr)},
        },
        'host_test': host,
    }
    (OUT / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print('compiler: %s; linker: %s' % (versions['clang'], versions['ld.lld']))
    print('family 60 code %d bytes %s build %s' % (len(code), sha(code), digest[:4].hex()))
    for profile_id in PROFILES:
        print('%s state %d bytes %s' % (profile_id, states[profile_id]['bytes'],
                                        states[profile_id]['sha256']))
    print(host)
    if matches:
        print('matches the published build (code %s, standard-v2 state %s; %s)' %
              (PUBLISHED['code'][:8], PUBLISHED['states']['standard-v2'][:8], PUBLISHED['status']))
    elif accept_any:
        print('DIFFERS from the published build (accepted with --any)')
    else:
        raise SystemExit('DIFFERS from the published build: code %s, published %s. The published bytes come from '
                         'LLVM 23.1.2. Run with --any to keep this build anyway.' % (sha(code)[:8],
                                                                                    PUBLISHED['code'][:8]))


if __name__ == '__main__':
    main()

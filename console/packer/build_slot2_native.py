#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Compile the slot2_*.cl kernels for the console GPU and cut each entry point out as flat code.

The 40 fps sender runs six of these entries after the base packer program: gather, encode, scan, copy, header CRC
and wire. Each entry must stand alone: no calls, no stack, no relocations, two user registers. The script checks
that, and that the bytes assembled from the entry's listing equal the bytes in the compiler's object file.

The sources are compiled with S2_TWO_PICKS (the coarse layer and the EGS5 packet), S2_HUD (HUD records in that
packet) and S2_SCENE (the scan's bit for pick pictures without the HUD); slot2_pick.cl is the pieces pass that
makes such pictures. Writes out/<entry>.bin and out/slot2-native-manifest.json.

Tools are taken from PATH; set CLANG and LLVM_MC to use others. No game file is read.
"""
import hashlib
import json
import os
import re
import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent
OUT = ROOT / 'out'
CLANG = os.environ.get('CLANG', 'clang')
LLVM_MC = os.environ.get('LLVM_MC', 'llvm-mc')
# The sender's state has little room to spare, so the programs are compiled for size with two settings that make
# these sources smaller still (no rewriting of loop counters, more branches turned into selects).
COMPILE = ['--target=amdgcn-amd-amdpal', '-mcpu=gfx1013', '-mwavefrontsize64', '-x', 'cl', '-cl-std=CL2.0',
           '-nogpulib', '-fno-unroll-loops', '-Os', '-mllvm', '-disable-lsr', '-mllvm',
           '-two-entry-phi-node-folding-threshold=32', '-DS2_TWO_PICKS=1', '-DS2_HUD=1', '-DS2_SCENE=1']
ASSEMBLE = ['-triple=amdgcn-amd-amdpal', '-mcpu=gfx1013', '-mattr=+wavefrontsize64', '-filetype=obj']
SOURCES = (('slot2_encode.cl', ('encode_tiles',)),
           ('slot2_gather.cl', ('gather_tiles',)),
           ('slot2_packet.cl', ('scan_tiles', 'copy_tiles', 'header_crc')),
           ('slot2_wire.cl', ('write_wire',)),
           # the pieces pass for pick pictures without the HUD (switch values 11 to 18)
           ('slot2_pick.cl', ('pick_scene',)))
END_OF_PROGRAM = bytes.fromhex('000081bf')


def run(*args):
    done = subprocess.run(args, capture_output=True, text=True)
    if done.returncode:
        raise SystemExit('%s failed:\n%s' % (args[0], done.stderr))


def elf(path):
    """(text bytes, {global protected function: (offset, size)}, has relocations) of a 64-bit ELF object."""
    data = Path(path).read_bytes()
    assert data[:6] == b'\x7fELF\x02\x01'
    shoff, = struct.unpack_from('<Q', data, 0x28)
    shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 0x3a)
    sections = [struct.unpack_from('<IIQQQQIIQQ', data, shoff + i * shentsize) for i in range(shnum)]
    names = sections[shstrndx]

    def text_at(table, offset):
        start = table[4] + offset
        return data[start:data.index(b'\0', start)].decode()

    text, functions, relocations = b'', {}, False
    for section in sections:
        name, kind, _, _, offset, size, link, _, _, entsize = section
        if text_at(names, name) == '.text':
            text = data[offset:offset + size]
        elif kind in (4, 9) and size:
            relocations = True
        elif kind == 2:
            for at in range(offset, offset + size, entsize):
                sym_name, info, other, _, value, sym_size = struct.unpack_from('<IBBHQQ', data, at)
                if info == 0x12 and other & 3 == 3:
                    functions[text_at(sections[link], sym_name)] = (value, sym_size)
    return text, functions, relocations


def main():
    OUT.mkdir(exist_ok=True)
    entries = []
    if os.environ.get('GFG_GROUP') in ('3', '4'):
        COMPILE.append('-DGFG_GROUP=' + os.environ['GFG_GROUP'])
    for source, names in SOURCES:
        stem = Path(source).stem
        listing, obj = OUT / (stem + '.amdpal.s'), OUT / (stem + '.full.o')
        run(CLANG, *COMPILE, '-S', str(ROOT / source), '-o', str(listing))
        run(CLANG, *COMPILE, '-c', str(ROOT / source), '-o', str(obj))
        asm = listing.read_text()
        full, functions, _ = elf(obj)
        for name in names:
            offset, size = functions[name]
            start = asm.index(name + ':')
            end = start + re.search(r'\.Lfunc_end\d+:', asm[start:]).start()
            code = '\n'.join(line for line in asm[start:end].splitlines()
                             if not line.lstrip().startswith('.cfi_')) + '\n'
            info = asm[end:asm.index('\t.text', end)]
            assert not re.search(r'\b(?:s_swappc\S*|s_call\S*|scratch_\S*)\b', code), name
            assert '; ScratchSize: 0' in info and '; COMPUTE_PGM_RSRC2:USER_SGPR: 2' in info, name
            assert '.private_seg_size, 0' in info and '.has_dyn_sized_stack, 0' in info, name
            assert 's[0:1]' in code, name
            entry_source, entry_obj = OUT / (name + '.entry.s'), OUT / (name + '.o')
            entry_source.write_text('.text\n.p2align 8\n.globl ' + name + '\n' + code)
            run(LLVM_MC, *ASSEMBLE, str(entry_source), '-o', str(entry_obj))
            data, _, relocations = elf(entry_obj)
            assert not relocations, name
            assert len(data) == size and data == full[offset:offset + size] and data[-4:] == END_OF_PROGRAM, name
            (OUT / (name + '.bin')).write_bytes(data)
            vector = int(re.search(r'NumVgprs: (\d+)', info)[1])
            scalar = int(re.search(r'TotalNumSgprs: (\d+)', info)[1])
            lds = re.search(r'LDSByteSize: (\d+) bytes/workgroup', info)
            entries.append({'entry': name, 'file': name + '.bin', 'source': source, 'bytes': size,
                            'sha256': hashlib.sha256(data).hexdigest(), 'user_sgprs': 2,
                            'group_id_sgprs': [2, 3], 'local_id_vgprs': [0, 1], 'vgprs': vector, 'sgprs': scalar,
                            'header_resource1_low16': hex((((scalar + 7) // 8 - 1) << 6) | ((vector + 3) // 4 - 1)),
                            'scratch_bytes': 0, 'lds_bytes': int(lds[1]) if lds else 0})
    result = {'target': 'gfx1013, 64 lanes per wave, 8 x 8 thread groups',
              'compiler': subprocess.check_output([CLANG, '--version'], text=True).splitlines()[0],
              'entries': entries, 'total_program_bytes': sum(e['bytes'] for e in entries)}
    (OUT / 'slot2-native-manifest.json').write_text(json.dumps(result, indent=2) + '\n')
    for e in entries:
        print('%s: %d bytes, sha256 %s' % (e['file'], e['bytes'], e['sha256']))


if __name__ == '__main__':
    main()

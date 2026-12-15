#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Run the sender traces, real settings, mock helper and scalar shader checks. No hardware access."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    here = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('veyra', type=Path, help='patched Veyra source')
    parser.add_argument('console', type=Path, help='console folder with all four profiles built')
    parser.add_argument('work', type=Path, help='parent directory for a fresh retained test folder')
    parser.add_argument('--helper', type=Path, help='patched helper payload/include folder')
    args = parser.parse_args()
    tree, console = args.veyra.resolve(), args.console.resolve()
    work = Path(tempfile.mkdtemp(prefix='profiles-', dir=args.work.resolve()))
    print('Test files in', work, flush=True)
    os.environ['TMPDIR'] = str(work)
    common = ['clang++', '-std=c++20', '-UNDEBUG', '-O1', '-fsanitize=address,undefined',
              '-fno-omit-frame-pointer', '-I', tree / 'include']

    def run(*cmd):
        subprocess.run(cmd, cwd=work, check=True)

    run(*common, '-include', here / 'receiver_test_crt.h', here / 'test_capture_group.cpp', '-o', 'groups')
    run(work / 'groups', *(console / 'stub40' / f'out-pieces-{g}' / 'wire.trace' for g in (2, 3, 4)))
    run(*common, '-DHOST_CRT_READ_FILES', '-include', tree / 'tools/extguide/mac/host_crt.h',
        '-I', here / 'mock_helper', here / 'test_group_heartbeat.cpp', '-o', 'beat')
    (work / 'extguide-heartbeat.cfg').write_text(
        'enable=1\nhost=fixture.invalid\nport=9180\npath=/api/cheats/heartbeat\n')
    names = ['1080p120-40fps-pieces2-scene-value', '1080p120hz-30fps', '1080p60hz-30fps', '1440p60hz-30fps']
    for group, name in enumerate(names, 1):
        folder = '120hz' if group == 1 else name.replace('hz-30fps', '-30')
        def entries(version):
            path = console / 'cheat-file/out' / f'PPSA38500_01.002.{version}_motiondata_{name}.json'
            return json.loads(path.read_text())['mods']
        mods = entries('001')
        if group in (3, 4):
            # Only the two 60 Hz modes run without the unlocker. The separate
            # close fix belongs to the older game alone.
            fix = mods[0]['memory'].pop()
            if fix != {'offset': '65742C0', 'on': '31DBE949040000', 'off': '488D9D54FEFFFF'}:
                raise RuntimeError(f'Missing version-specific close fix for {name}')
        if any(row['offset'] == '65742C0' for mod in mods for row in mod['memory']):
            raise RuntimeError(f'Unexpected close fix for {name}')
        if mods != entries('002') or len(mods) != 12:
            raise RuntimeError(f'Unexpected entry difference between game labels for {name}')
        fixture = work / f'list-{group}.json'
        fixture.write_text(json.dumps({'mods': [{'index': i, 'name': mod['name']} for i, mod in enumerate(mods)]}))
        run(work / 'beat', str(work) + os.sep, fixture, str(group), here.parent / 'settings' / folder / 'extguide.ini')
    run(*common, '-I', tree / 'shaders', here / 'test_output.cpp', '-o', 'output')
    run(work / 'output')
    if args.helper:
        run('clang', '-std=c11', '-UNDEBUG', '-I', args.helper.resolve(), here / 'helper_values.c', '-o', 'values')
        run(work / 'values')


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Build and compare synthetic console packets using only temporary outputs."""
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile


def main():
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        print("SKIP: arm64 only (macOS); no kernel cases were run")
        return 0
    here = Path(__file__).resolve().parent
    root = here.parents[2]
    compiler = os.environ.get("CXX", "clang++")
    failed = False
    # Twice: the kernels as the published build compiles them, then as the build that can also send EGS5
    # compiles them (S2_TWO_PICKS). The second set must still give the EGS4 packet, and the EGS5 packet.
    # A third time as the build that also sends HUD records compiles them (S2_HUD): the EGS4 and EGS5 packets must
    # still be the same, and the EGS5 packet with HUD records must be encodeFrame5Hud's.
    # A fourth time as the scene build compiles them (S2_SCENE): everything of the third build again (the same
    # packets), the scan's bit 2 of byte 48 and bytes 56..59 for the console's mode words 31 and 63 (and 47, which
    # the console code never gives: asked for without the picture), the scan's limit on the pieces pass's count of
    # the frame (hud:KIND:MODE:COUNT), and that build's pieces pass, both of its runs in a group (emu_pick.cpp;
    # pick_vs_asm.py runs the assembled pieces program of the other builds on the same picture).
    scenes = (("smooth:0", 100), ("smooth:3", 101), ("still", 102), ("noise:1", 100), ("noise:2", 101), ("noise:3", 102))
    hud_cases = ([((p,), s) for p in "45" for s in (scenes[0], scenes[2], scenes[4])] +
                 [(("hud:" + kind,), scenes[i]) for kind, i in (
                     ("game", 0), ("game", 1), ("game", 2), ("game", 3), ("big", 1), ("big", 4), ("big", 2),
                     ("full", 0), ("full", 5), ("none", 1), ("empty", 0))])
    # Mode word 63 over a calm scene, over noise (fine records give way), with no HUD at all, and twice as all
    # interface; 31 fitting and as all interface; 47. Then the scan's limit: mode word 63 with the frame's own
    # count at 6,000 (bit 2 set), at 6,001 and at the largest number a word holds (not set), and 31 over the limit.
    scene_cases = [(("hud:" + kind,), scenes[i]) for kind, i in (
        ("game:63", 0), ("game:63", 3), ("empty:63", 0), ("big:63", 4), ("full:63", 0),
        ("game:31", 1), ("big:31", 4), ("game:47", 2),
        ("game:63:6000", 0), ("game:63:6001", 0), ("game:63:4294967295", 3), ("game:31:6001", 1))]
    plans = (((), [((), s) for s in scenes]),
             (("-DS2_TWO_PICKS=1",), [((p,), s) for p in "45" for s in scenes]),
             (("-DS2_TWO_PICKS=1", "-DS2_HUD=1"), hud_cases),
             (("-DS2_TWO_PICKS=1", "-DS2_HUD=1", "-DS2_SCENE=1"), hud_cases + scene_cases))
    only = os.environ.get("KERNEL_EMULATOR_ONLY")   # for example S2_HUD: that build's kernels only
    for variant, cases in plans:
        if only and not any(only in flag for flag in variant):
            continue
        with tempfile.TemporaryDirectory(prefix="kernel-emulator-") as directory:
            build = Path(directory)
            subprocess.run([sys.executable, str(here / "prep_kernels.py"),
                            str(root / "console/packer"), str(build)], check=True)
            objects = []
            with_pick = "-DS2_SCENE=1" in variant   # the scene build has a fifth program: its pieces pass
            for name in ("gather", "encode", "packet", "wire") + (("pick",) if with_pick else ()):
                obj = build / (name + ".o")
                subprocess.run([compiler, "-std=c++20", "-O2", "-w", *variant, "-I", str(here),
                                "-c", str(build / ("slot2_" + name + ".cpp")),
                                "-o", str(obj)], check=True)
                objects.append(str(obj))
            fiber = build / "fiber.o"
            subprocess.run([compiler, "-c", str(here / "fiber_arm64.S"),
                            "-o", str(fiber)], check=True)
            program = build / "emulator"
            subprocess.run([compiler, "-std=c++20", "-O2", "-Wall", *variant, "-include",
                            str(here.parent / "receiver_test_crt.h"),
                            "-I", str(root / "pc/reference/include"), "-I", str(here),
                            str(here / "emu_main.cpp"), *((str(here / "emu_pick.cpp"),) if with_pick else ()),
                            *objects, str(fiber), "-o", str(program)], check=True)
            for packet, (scene, frame) in cases:
                if True:
                    result = subprocess.run([str(program), scene, str(frame), *packet],
                                            capture_output=True, text=True)
                    if result.returncode:
                        failed = True
                        detail = " ".join((result.stdout + result.stderr).split())
                        print(f"FAIL {scene} frame={frame} {' '.join(packet)}: exit={result.returncode} {detail}", flush=True)
                    else:
                        print(result.stdout.strip(), flush=True)
            if with_pick:
                # The scene build's pieces pass: with exact powers, with the powers as the console GPU works them
                # out, and with those up to 8 single-precision steps off; then against the assembled pieces
                # program of the switch values 7 to 10 (a Python with numpy runs its machine model).
                for how in ("exact", "gpu", "rough"):
                    result = subprocess.run([str(program), "pick", how], capture_output=True, text=True)
                    if result.returncode:
                        failed = True
                        detail = " ".join((result.stdout + result.stderr).split())
                        print(f"FAIL pick {how}: exit={result.returncode} {detail}", flush=True)
                    else:
                        print(result.stdout.strip(), flush=True)
                numpy_python = next((exe for exe in (sys.executable, "/usr/bin/python3") if subprocess.run(
                    [exe, "-c", "import numpy"], capture_output=True).returncode == 0), None)
                if numpy_python is None:
                    failed = True
                    print("FAIL pick against the assembled program: no Python with numpy (the running one, /usr/bin/python3)", flush=True)
                else:
                    result = subprocess.run([numpy_python, str(here / "pick_vs_asm.py"), str(program), str(build)],
                                            capture_output=True, text=True)
                    failed = failed or result.returncode != 0
                    print((result.stdout.strip() or "FAIL pick against the assembled program: " +
                           " ".join(result.stderr.split())[-600:]), flush=True)
    return int(failed)

if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)

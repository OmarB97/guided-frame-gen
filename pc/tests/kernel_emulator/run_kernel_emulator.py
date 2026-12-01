#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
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
    with tempfile.TemporaryDirectory(prefix="kernel-emulator-") as directory:
        build = Path(directory)
        subprocess.run([sys.executable, str(here / "prep_kernels.py"),
                        str(root / "console/packer"), str(build)], check=True)
        objects = []
        for name in ("gather", "encode", "packet", "wire"):
            obj = build / (name + ".o")
            subprocess.run([compiler, "-std=c++20", "-O2", "-w", "-I", str(here),
                            "-c", str(build / ("slot2_" + name + ".cpp")),
                            "-o", str(obj)], check=True)
            objects.append(str(obj))
        fiber = build / "fiber.o"
        subprocess.run([compiler, "-c", str(here / "fiber_arm64.S"),
                        "-o", str(fiber)], check=True)
        program = build / "emulator"
        subprocess.run([compiler, "-std=c++20", "-O2", "-Wall", "-include",
                        str(here.parent / "receiver_test_crt.h"),
                        "-I", str(root / "pc/reference/include"), "-I", str(here),
                        str(here / "emu_main.cpp"), *objects, str(fiber),
                        "-o", str(program)], check=True)
        failed = False
        for scene, frame in (("smooth:0", 100), ("smooth:3", 101),
                             ("still", 102), ("noise:1", 100),
                             ("noise:2", 101), ("noise:3", 102)):
            result = subprocess.run([str(program), scene, str(frame)],
                                    capture_output=True, text=True)
            if result.returncode:
                failed = True
                detail = " ".join((result.stdout + result.stderr).split())
                print(f"FAIL {scene} frame={frame}: exit={result.returncode} {detail}", flush=True)
            else:
                print(result.stdout.strip(), flush=True)
        return int(failed)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)

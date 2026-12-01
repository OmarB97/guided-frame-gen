#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Build the PC receiver's portable tests and replay the included sample metadata."""
import argparse
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def make_p010_fixture(work, project, width=2560, height=1440):
    try:
        import numpy as np
    except ModuleNotFoundError:
        raise SystemExit("--p010 needs NumPy in the Python environment running this command") from None

    path = project / "console/packer/pack2.py"
    spec = importlib.util.spec_from_file_location("receiver_reference_format", path)
    reference = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(reference)
    capture = work / f"synthetic-{height}p"
    reference.mkstream(str(capture), width, height, "DP", 36, 7)
    for row in (capture / "truth.txt").read_text().splitlines():
        fields = row.split()
        if fields[1] != "D":
            continue
        sample, counter = int(fields[0]), (250 + int(fields[2])) % 256
        headers = []
        for lead in range(4):
            bits = reference.header_bits(8, (width // 2, height // 2), (width, height), lead, counter)
            # P010 stores the ten-bit black and white levels in each word's high bits.
            headers.append(np.where(bits, 940 << 6, 64 << 6))
        np.asarray(headers, dtype="<u2").tofile(capture / f"{sample}.headers")
    return capture


def code_only(source):
    """C or C++ source without comments and without blank lines; string and character literals are kept whole."""
    text = source.decode("utf-8")
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c in "\"'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith("//", i):
            while i < n and text[i] != "\n":
                i += 1
        elif text.startswith("/*", i):
            i = text.find("*/", i + 2)
            i = n if i < 0 else i + 2
            out.append(" ")
        else:
            out.append(c)
            i += 1
    lines = (line.rstrip() for line in "".join(out).split("\n"))
    return "\n".join(line for line in lines if line.strip())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("veyra", nargs="?", type=Path, help="Veyra source tree with the receiver changes")
    parser.add_argument("--compiler", help="C++20 compiler executable (cl, clang++ or g++)")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--p010", action="store_true",
                      help="also generate and replay a 1440p P010 capture (requires NumPy)")
    mode.add_argument("--codec-only", action="store_true",
                      help="test the bundled reference codec without a Veyra checkout")
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    reference_include = here.parent / "reference/include"
    codec = Path("veyra/pipeline/ExtGuideSecondSlot.h")
    if not (reference_include / codec).is_file():
        parser.error("the bundled reference codec is missing")
    if args.codec_only:
        if args.veyra:
            parser.error("--codec-only uses the bundled header and takes no Veyra source path")
        include = reference_include
    else:
        if not args.veyra:
            parser.error("supply the patched Veyra source path or choose --codec-only")
        include = args.veyra.resolve() / "include"
        if not (include / "veyra/pipeline/ExtGuide40Delivery.h").is_file():
            parser.error("the selected source tree is missing the receiver headers")
        shared = here.parents[1] / "console/packer"
        matching_sources = (
            (reference_include / codec, include / codec),
            (shared / "ExtGuideSecondSlotEncodeCore.h", include / codec.parent / "ExtGuideSecondSlotEncodeCore.h"),
            (shared / "ExtGuideSecondSlotPacketCore.h", include / codec.parent / "ExtGuideSecondSlotPacketCore.h"),
        )
        for index, (distributed, application) in enumerate(matching_sources):
            if not distributed.is_file() or not application.is_file():
                parser.error("missing codec source: " + distributed.name)
            # Git can check out LF as CRLF on Windows. Preserve every other byte.
            ours = distributed.read_bytes().replace(b"\r\n", b"\n")
            theirs = application.read_bytes().replace(b"\r\n", b"\n")
            # The reference codec is the patched file itself. The two headers shared with the console build may
            # word a comment differently; their code must be the same.
            if ours != theirs and (index == 0 or code_only(ours) != code_only(theirs)):
                parser.error("release and Veyra sources differ: " + distributed.name)
    compiler = args.compiler or shutil.which("cl") or shutil.which("clang++") or shutil.which("g++")
    if not compiler:
        parser.error("a C++20 compiler is required")
    msvc = Path(compiler).stem.lower() in {"cl", "clang-cl"}
    tests = (
        "test_sixty_pairing", "test_forty", "test_forty_delivery", "test_forty_trace",
        "test_forty_align", "test_hidden_data", "test_second_slot", "test_zero_channels", "test_cadence",
        "camera_test", "freeze_test", "rec_test", "sizerule_test", "v2rules_test",
    )
    fixtures = []
    if args.codec_only:
        tests = ("test_second_slot",)
    else:
        fixtures = sorted((here / "traces").glob("*.trace"))
        required = {"oversize-camera.trace", "oversize-driving.trace", "physical-data-first.trace",
                    "reordered-real-pictures.trace", "stale-base-burst.trace"}
        missing = required.difference(path.name for path in fixtures)
        if missing:
            parser.error("missing required trace fixtures: " + ", ".join(sorted(missing)))

    with tempfile.TemporaryDirectory(prefix="receiver-tests-") as temp:
        work = Path(temp)
        captures = []
        if args.p010:
            # Both 60 Hz capture sizes: 2560 x 1440 and 1920 x 1080.
            captures = [(make_p010_fixture(work, here.parents[1], w, h), w, h) for w, h in ((2560, 1440), (1920, 1080))]
            tests += ("v2_test", "test_sixty_p010")
        for name in tests:
            source = here / f"{name}.cpp"
            program = work / (name + (".exe" if os.name == "nt" else ""))
            if msvc:
                flags = ["/nologo", "/EHsc", "/std:c++20", "/O2", "/DNOMINMAX", "/UNDEBUG",
                         f"/I{include}", str(source), f"/Fe{program}"]
            else:
                flags = ["-std=c++20", "-O2", "-UNDEBUG", "-I", str(include)]
                if os.name != "nt":
                    flags += ["-include", str(here / "receiver_test_crt.h")]
                flags += [str(source), "-o", str(program)]
            subprocess.run([compiler, *flags], cwd=work, check=True)
            runs = [[]]
            if name == "test_forty_trace":
                runs = [list(map(str, fixtures))]
            elif name == "test_hidden_data":
                runs = [[str(here / "traces/physical-data-first.headers"), str(here / "traces/physical-data-first.trace")]]
            elif name == "v2_test":
                runs = [[str(capture), str(w), str(h), "dataon"] for capture, w, h in captures]
            elif name == "test_sixty_p010":
                runs = [[str(capture), str(w), str(h)] for capture, w, h in captures]
            for arguments in runs:
                subprocess.run([str(program), *arguments], cwd=work, check=True)
    if args.codec_only:
        print("Standalone reference codec passed.")
    else:
        print(f"Passed {len(tests)} receiver programs and {len(fixtures)} trace fixtures.")


if __name__ == "__main__":
    main()

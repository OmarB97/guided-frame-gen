#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Build the PC receiver's portable tests and replay the included sample metadata."""
import argparse
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def load_reference(project):
    try:
        import numpy as np
    except ModuleNotFoundError:
        raise SystemExit("--p010 needs NumPy in the Python environment running this command") from None

    path = project / "console/packer/pack2.py"
    spec = importlib.util.spec_from_file_location("receiver_reference_format", path)
    reference = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(reference)
    return np, reference


def make_still_fixture(work, project):
    """Twelve 1920 x 1080 data pictures: a paused world (no motion at all), a live picture at rest (every
    sample moves by a fraction of a pixel) and one where half the picture moves 3 pixels."""
    np, reference = load_reference(project)
    capture = work / "still-pictures"
    capture.mkdir()
    levels = reference.path_levels()
    depth = np.full((1440, 2560), 0.01, np.float16).view("<u2")
    fields = {"paused": (0.0, 0.0, 0.0), "rest": (0.12, -0.07, 0.12), "moving": (3.0, -0.07, 0.12)}
    counter = 40
    for kind, (left, y, right) in fields.items():
        mx = np.full((1440, 2560), right, np.float16)
        mx[:, :1280] = left
        my = np.full((1440, 2560), y, np.float16)
        for n in range(4):
            picture, _ = reference.encode(mx.view("<u2"), my.view("<u2"), depth, 1920, 1080, 8, lead=1, counter=counter)
            counter += 1
            luma = np.floor(levels[picture] + 0.5).astype(np.uint16)
            chroma = np.full((540, 1920), 512, np.uint16)
            np.concatenate([(luma << 6).ravel(), (chroma << 6).ravel()]).astype("<u2").tofile(capture / f"{kind}-{n}.raw")
    return capture


def make_repeat_fixture(work, project):
    """Eighteen 1920 x 1080 data pictures: three of a drive (the road moves down the screen and the depth changes, a
    little differently in each), four that repeat the third under new frame counters (a pause menu), three with that
    same depth and scraps of motion that change (the paused 3D map), two more of the drive, three of open sky (one
    depth everywhere) and three of open water (depth by row only), both with the camera turning."""
    np, reference = load_reference(project)
    capture = work / "repeated-data"
    capture.mkdir()
    levels = reference.path_levels()
    rows = np.linspace(0.0, 1.0, 1440, dtype=np.float32)[:, None]
    columns = np.linspace(0.02, 0.9, 2560, dtype=np.float32)[None, :]
    random = np.random.default_rng(20261202)

    def drive(n):
        mx = np.full((1440, 2560), 0.4 + 0.13 * n, np.float16)
        my = np.broadcast_to((2.0 + (40.0 + 1.7 * n) * rows).astype(np.float16), (1440, 2560)).copy()
        depth = np.roll(np.broadcast_to(columns, (1440, 2560)), 40 * n, axis=1).astype(np.float16)
        return mx, my, depth

    def paused_map(n):
        mx = np.zeros((1440, 2560), np.float16)
        my = np.zeros((1440, 2560), np.float16)
        for _ in range(60):
            top, left = int(random.integers(0, 900)), int(random.integers(0, 2400))
            mx[top:top + 24, left:left + 24] = float(random.uniform(-300.0, 300.0))
            my[top:top + 24, left:left + 24] = float(random.uniform(-300.0, 300.0))
        return mx, my, drive(2)[2]

    def sky(n):
        return (np.full((1440, 2560), 3.0 + n, np.float16), np.full((1440, 2560), 0.5 * n, np.float16),
                np.zeros((1440, 2560), np.float16))

    def sea(n):
        depth = np.broadcast_to((0.05 + 0.8 * rows).astype(np.float16), (1440, 2560)).copy()
        return np.full((1440, 2560), 5.0 + 0.7 * n, np.float16), np.full((1440, 2560), 0.2 + 0.3 * n, np.float16), depth

    order = [("drive-0", drive(0)), ("drive-1", drive(1)), ("drive-2", drive(2)), ("pause-0", drive(2)),
             ("pause-1", drive(2)), ("pause-2", drive(2)), ("pause-3", drive(2)), ("map-0", paused_map(0)),
             ("map-1", paused_map(1)), ("map-2", paused_map(2)), ("drive-3", drive(3)), ("drive-4", drive(4)),
             ("sky-0", sky(0)), ("sky-1", sky(1)), ("sky-2", sky(2)), ("sea-0", sea(0)), ("sea-1", sea(1)),
             ("sea-2", sea(2))]
    for counter, (name, (mx, my, depth)) in enumerate(order, 90):
        picture, _ = reference.encode(mx.view("<u2"), my.view("<u2"), depth.view("<u2"), 1920, 1080, 8, lead=1, counter=counter)
        luma = np.floor(levels[picture] + 0.5).astype(np.uint16)
        chroma = np.full((540, 1920), 512, np.uint16)
        np.concatenate([(luma << 6).ravel(), (chroma << 6).ravel()]).astype("<u2").tofile(capture / f"{name}.raw")
    return capture


def make_color_fixture(work, project, across=96, down=64, frames=10, first=6):
    """Ten game frames of color form 2 as the two pick pictures' color planes carry them, 96 x 64 blocks: the left
    third a standing picture, the middle third one flat color that changes with every game frame and comes back every
    second one, the right third a picture whose colors move a few codes from frame to frame. Per game frame, as 16-bit
    words: the true color of every block, pick picture B's color plane, pick picture A's, and what the rule makes of
    them without and with the guard, worked out here on its own (the app's rule is ExtGuidePiecesColorRule.h)."""
    np, _ = load_reference(project)
    random = np.random.default_rng(4242)
    ys, xs = np.mgrid[0:down, 0:across]
    position = (xs & 1) + (ys & 1) * 2
    patches = random.integers(200, 820, (down // 8, across // 8, 2))
    base = patches[ys // 8, xs // 8] + random.integers(-24, 25, (down, across, 2))
    low, high = (codes * 896 / 1023 * 64 for codes in (4, 12))   # extguide.ini's two ends, in 16-bit words of a limited-range cable
    kept = {guard: None for guard in (0, 1)}   # per block: the value last received, and the one before that
    words = []
    for n in range(frames):
        truth = base.copy()
        truth[:, across // 3:2 * across // 3] = (300, 700) if n & 1 else (500 + 40 * n, 250 + 30 * n)
        truth[:, 2 * across // 3:] += random.integers(-5, 6, (down, across - 2 * across // 3, 2))
        truth = truth * 64.0
        pick_a = (0, 1, 3, 2)[(first + n) & 3]   # the sender's order; pick picture B takes the opposite block
        site = 3 - pick_a
        plane = {s: truth[(s >> 1)::2, (s & 1)::2] for s in (site, 3 - site)}
        received = np.where((position == site)[..., None], plane[site][ys >> 1, xs >> 1], plane[3 - site][ys >> 1, xs >> 1])
        carried = ((position == site) | (position == 3 - site))[..., None]
        made = {}
        for guard in (0, 1):
            have = min(n, 3)
            last, older = kept[guard] if have else (None, None)
            total = np.zeros((down, across, 2))
            count = np.zeros((down, across, 1))
            least = np.full((down, across, 2), np.inf)
            most = np.full((down, across, 2), -np.inf)
            changes = []   # of the four neighbors since they last came; one beyond the picture's edge counts as unchanged
            for dy, dx in ((0, -1), (0, 1), (-1, 0), (1, 0)):
                inside = (ys + dy >= 0) & (ys + dy < down) & (xs + dx >= 0) & (xs + dx < across)
                at = (np.clip(ys + dy, 0, down - 1), np.clip(xs + dx, 0, across - 1))
                value = received[at]
                total += np.where(inside[..., None], value, 0)
                count += inside[..., None]
                least = np.where(inside[..., None], np.minimum(least, value), least)
                most = np.where(inside[..., None], np.maximum(most, value), most)
                changes.append(np.where(inside, np.abs(value - last[at]).max(-1), 0) if have >= 2 else np.zeros((down, across)))
            # Without the guard the largest change decides; with it the third largest: three neighbors must have changed.
            worst = np.sort(np.stack(changes), 0)[1 if guard else 3]
            fill = total / count
            before = last if have else fill
            if guard and have >= 3:
                # A block whose old color lies outside its neighbors' colors now: its own change counts, and so does
                # that distance less the largest difference from the old colors of its diagonal neighbors.
                own = np.abs(last - older).max(-1)
                away = np.maximum(np.maximum(least - before, before - most), 0).max(-1)
                spread = np.zeros((down, across))
                for dy, dx in ((-1, -1), (-1, 1), (1, -1), (1, 1)):
                    inside = (ys + dy >= 0) & (ys + dy < down) & (xs + dx >= 0) & (xs + dx < across)
                    at = (np.clip(ys + dy, 0, down - 1), np.clip(xs + dx, 0, across - 1))
                    spread = np.where(inside, np.maximum(spread, np.abs(last[at] - before).max(-1)), spread)
                worst = np.maximum(worst, np.maximum(np.minimum(own, away), away - spread))
            trust = np.clip((high - worst) / (high - low), 0, 1) if have >= 2 else np.zeros((down, across))
            made[guard] = np.where(carried, received, fill + (before - fill) * trust[..., None])
            kept[guard] = (np.where(carried, received, before), np.where(carried, last if have else received, older if have else fill))
        for part in (truth, plane[site], plane[3 - site], made[0], made[1]):
            words.append(np.floor(part + 0.5).astype("<u2").ravel())
    path = work / "color-form2.raw"
    np.concatenate(words).tofile(path)
    return path, across, down, frames, first


def make_p010_fixture(work, project, width=2560, height=1440):
    np, reference = load_reference(project)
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
        "test_capture_group", "test_sixty_pairing", "test_forty", "test_forty_delivery", "test_forty_trace",
        "test_forty_align", "test_hidden_data", "test_second_slot", "test_egs5", "test_zero_channels", "test_cadence",
        "camera_test", "freeze_test", "rec_test", "sizerule_test", "v2rules_test", "test_ui_mask", "test_thin_objects", "test_ui_mask_worker", "test_ui_zero",
    )
    fixtures = []
    if args.codec_only:
        tests = ("test_second_slot", "test_egs5")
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
            still = make_still_fixture(work, here.parents[1])
            repeated = make_repeat_fixture(work, here.parents[1])
            color = make_color_fixture(work, here.parents[1])
            tests += ("v2_test", "test_sixty_p010", "test_still_picture", "test_repeated_data", "test_color_form2")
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
            elif name == "test_still_picture":
                runs = [[str(still)]]
            elif name == "test_repeated_data":
                runs = [[str(repeated)]]
            elif name == "test_color_form2":
                runs = [list(map(str, color))]
            for arguments in runs:
                subprocess.run([str(program), *arguments], cwd=work, check=True)
    if args.codec_only:
        print("Standalone reference codec passed.")
    else:
        print(f"Passed {len(tests)} receiver programs and {len(fixtures)} trace fixtures.")


if __name__ == "__main__":
    main()

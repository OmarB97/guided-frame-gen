#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Assemble and verify the published and SDR packer programs without game data.

The published programs remain exact regression references. The SDR program is
derived from the one v2 source by substituting only output-level operations.
Set LLVM_MC when llvm-mc is not on PATH.
"""
import hashlib
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE / "out"
MC = os.environ.get("LLVM_MC", "llvm-mc")
TRIPLE = ["-triple=amdgcn", "-mcpu=gfx1013", "-mattr=+wavefrontsize64"]
PUBLISHED_V2 = "077e2d508b4a81291d9dc6655ebdfbb3cf7200ec0d3058e2e381f33e75e17d08"
END = b"\x00\x00\x81\xbf"


def die(msg):
    raise SystemExit("packer build: FAIL: " + msg)


def norm(line):
    return re.sub(r"\s+", " ", line.split("//")[0]).strip().replace(" ,", ",")


def canon(line):
    line = re.sub(r"(?<![\w\[:])0x([0-9a-fA-F]+)\b",
                  lambda m: str(int(m.group(1), 16)), line)
    line = re.sub(r"(s_load_dword\S*\s+s\[\d+:\d+\], s\[\d+:\d+\]), null\b",
                  r"\1, 0", line)
    return line.replace("_e32", "").replace("_e64", "")


def assemble(source, loops=False):
    """loops: the program may branch back to an earlier instruction (pieces_pick2_cs.s goes round twice)."""
    path = HERE / source
    asm = subprocess.run([MC, *TRIPLE, "-show-encoding", str(path)],
                         capture_output=True, text=True)
    if asm.returncode or "error" in asm.stderr:
        die("llvm-mc " + source + ": " + asm.stderr.strip())
    code = bytearray()
    for match in re.finditer(r"encoding: \[([^\]]*)\]", asm.stdout):
        # anything that is not a plain byte stands for one the assembler fills in later (a branch distance):
        # 0 here, replaced below
        code += bytes(int(x, 16) if re.fullmatch(r"0x[0-9a-fA-F]{2}", x) else 0 for x in match.group(1).split(","))
    listed = [item.split(",") for item in re.findall(r"encoding: \[([^\]]*)\]", asm.stdout)]
    if any(not re.fullmatch(r"0x[0-9a-fA-F]{2}", part) for item in listed for part in item):
        # (decided by the listed bytes themselves, not by a word of the assembler's notes: anything that is not
        # a plain byte is a placeholder)
        # A branch to a label: the listing above holds placeholders where the distance belongs. Take the bytes
        # from an object file, in which the assembler has filled the distances in, and check nothing else moved.
        from build_slot2_native import elf
        obj = OUT / (Path(source).stem + ".branches.o")
        done = subprocess.run([MC, *TRIPLE, "-filetype=obj", str(path), "-o", str(obj)],
                              capture_output=True, text=True)
        if done.returncode:
            die("llvm-mc (object) " + source + ": " + done.stderr.strip())
        text, _, relocations = elf(obj)
        if relocations or len(text) != len(code):
            die(source + ": a branch could not be resolved inside the program")
        at = 0
        for parts in listed:
            plain = [bool(re.fullmatch(r"0x[0-9a-fA-F]{2}", part)) for part in parts]
            for k, part in enumerate(parts):
                if plain[k] and int(part, 16) != text[at + k]:
                    die(source + ": object bytes differ from the listing outside a branch distance")
            if not all(plain):
                if plain[:2] != [False, False] or not all(plain[2:]) or len(parts) != 4:
                    die(source + ": a placeholder that is not the two distance bytes of a four-byte branch")
                distance = int.from_bytes(text[at:at + 2], "little", signed=True)
                target = at + 4 + 4 * distance
                if (distance <= 0 and not loops) or target < 0 or target >= len(text) or target % 4:
                    die(source + ": branch distance %d leaves the program" % distance)
            at += len(parts)
        code = bytearray(text)
    if code[-4:] != END or any(code[i:i+4] == END for i in range(0, len(code)-4, 4)):
        die(source + ": the code must end with exactly one s_endpgm")
    dis = subprocess.run([MC, "--disassemble", *TRIPLE],
                         input=" ".join("0x%02x" % b for b in code),
                         capture_output=True, text=True)
    if dis.returncode or "warning" in dis.stderr or "error" in dis.stderr:
        die(source + ": disassembly: " + dis.stderr.strip())
    src_ins = [norm(line) for line in path.read_text().splitlines()
               if norm(line) and not norm(line).endswith(':')]
    dis_ins = [norm(line) for line in dis.stdout.splitlines()
               if norm(line) and not norm(line).startswith(".")]
    def matches(a, b):
        if a.startswith('s_cbranch_') or (loops and a.startswith('s_branch ')):
            return a.split()[0] == b.split()[0]
        return canon(a) == canon(b)
    if len(src_ins) != len(dis_ins) or any(not matches(a, b) for a, b in zip(src_ins, dis_ins)):
        for index, (a, b) in enumerate(zip(src_ins, dis_ins)):
            if not matches(a, b):
                die("%s: round trip instruction %d: %s != %s" % (source, index, a, b))
        die(source + ": round trip instruction count differs")
    return bytes(code), len(src_ins)


# These are exact instruction substitutions, not a second hand-maintained
# shader. Each converts a 10-bit UINT code of 4*byte to an 8-bit UINT code of
# byte. The six-symbol path is included so every output level follows the same
# rule if that wire format is ever paired with the SDR descriptor.
SDR_LEVEL_OPERATIONS = (
    ("v_lshrrev_b32_e32 v10, 22, v6", "v_lshrrev_b32_e32 v10, 24, v6"),
    ("v_and_b32_e32 v10, 0x3fc, v10", "v_and_b32_e32 v10, 0xff, v10"),
    ("v_lshrrev_b32_e32 v11, 14, v6", "v_lshrrev_b32_e32 v11, 16, v6"),
    ("v_and_b32_e32 v11, 0x3fc, v11", "v_and_b32_e32 v11, 0xff, v11"),
    ("v_lshrrev_b32_e32 v12, 6, v6", "v_lshrrev_b32_e32 v12, 8, v6"),
    ("v_and_b32_e32 v12, 0x3fc, v12", "v_and_b32_e32 v12, 0xff, v12"),
    ("v_lshlrev_b32_e32 v13, 2, v9", "v_lshlrev_b32_e32 v13, 0, v9"),
    ("v_lshl_add_u32 v54, v54, 4, 8", "v_lshl_add_u32 v54, v54, 2, 2"),
    ("v_lshl_add_u32 v55, v55, 4, 8", "v_lshl_add_u32 v55, v55, 2, 2"),
    ("v_lshl_add_u32 v56, v56, 4, 8", "v_lshl_add_u32 v56, v56, 2, 2"),
    ("v_lshl_add_u32 v57, v57, 4, 8", "v_lshl_add_u32 v57, v57, 2, 2"),
    ("v_lshl_add_u32 v58, v58, 4, 8", "v_lshl_add_u32 v58, v58, 2, 2"),
    ("v_lshl_add_u32 v59, v59, 8, 8", "v_lshl_add_u32 v59, v59, 6, 2"),
    ("v_cndmask_b32_e64 v62, 0, 1020, vcc", "v_cndmask_b32_e64 v62, 0, 255, vcc"),
    ("v_lshl_add_u32 v61, v61, 4, 8", "v_lshl_add_u32 v61, v61, 2, 2"),
    ("v_lshlrev_b32_e32 v60, 2, v60", "v_lshlrev_b32_e32 v60, 0, v60"),
)


def make_sdr_source():
    source = (HERE / "packer_cs_v2.s").read_text()
    for old, new in SDR_LEVEL_OPERATIONS:
        if source.count(old) != 1:
            die("SDR substitution must match exactly once: " + old)
        source = source.replace(old, new)
    path = OUT / "packer_cs_v2_sdr.generated.s"
    path.write_text("// Generated from packer_cs_v2.s by build.py; do not edit.\n" + source)
    return path


# The base data program without its six-bit form, for a profile that can never select it (the 40 fps profile: the
# sender's own setup check refuses a profile block with the six-bit flag, see ../stub/profile.h). The program has no
# branches: it works out both forms for every pixel and picks one with the flag word at table +0x70, bit 1. With that
# bit 0 every pick below takes its first operand, and the two extra stores run with an empty execution mask. Each
# entry is (text in packer_cs_v2.s, what replaces it, why nothing else can see the difference). Like the SDR
# program this is made by exact substitution, each text matching exactly once: not a second hand-kept program.
EIGHT_BIT_ONLY_OPERATIONS = (
    ("""  v_bfe_u32 v54, v6, 26, 6
  v_lshl_add_u32 v54, v54, 4, 8
  v_bfe_u32 v55, v6, 20, 6
  v_lshl_add_u32 v55, v55, 4, 8
  v_bfe_u32 v56, v6, 14, 6
  v_lshl_add_u32 v56, v56, 4, 8
  v_bfe_u32 v57, v6, 8, 6
  v_lshl_add_u32 v57, v57, 4, 8
  v_bfe_u32 v58, v6, 2, 6
  v_lshl_add_u32 v58, v58, 4, 8
  v_and_b32_e32 v59, 3, v6
  v_lshl_add_u32 v59, v59, 8, 8
  v_mov_b32_e32 v52, s32
  v_and_b32_e32 v52, 2, v52
  v_cmp_ne_u32_e32 vcc, 0, v52
  v_cndmask_b32_e64 v10, v10, v54, vcc
  v_cndmask_b32_e64 v11, v11, v55, vcc
  v_cndmask_b32_e64 v12, v12, v56, vcc
  v_cndmask_b32_e64 v13, v13, v57, vcc
""", "",
     "v54..v57 (six-bit codes of planes 0-3) are read only by the four picks at the end of this text, which keep "
     "v10..v13 when v52 = flags & 2 is 0; v58, v59 (planes 4, 5) are read only by the copies into v44..v50 "
     "(removed below); v52 is read only by the compares removed here and below; vcc is set again (compare of v60) "
     "before its next use"),
    ("""  v_lshrrev_b32_e32 v61, 2, v60
  v_lshl_add_u32 v61, v61, 4, 8
  v_lshlrev_b32_e32 v60, 2, v60
  v_cmp_ne_u32_e32 vcc, 0, v52
  v_cndmask_b32_e64 v62, v60, v61, vcc
""", """  v_lshlrev_b32_e32 v62, 2, v60
""",
     "the calibration ramp: the pick keeps v60 << 2 (one byte for each pixel) when v52 is 0; v61 (the four-pixel "
     "six-bit ramp) is read only by that pick; v60 is not read again; vcc is set again (compare of v3) before its "
     "next use"),
    ("""  v_add_nc_u32_e32 v26, s30, v16
  v_cmp_ne_u32_e32 vcc, 0, v52
  v_cndmask_b32_e64 v18, v2, v26, vcc
  v_cndmask_b32_e64 v19, v27, v3, vcc
  v_cndmask_b32_e64 v20, v16, v2, vcc
  v_mov_b32_e32 v21, v27
  v_mov_b32_e32 v22, v16
  v_mov_b32_e32 v23, v27
  v_mov_b32_e32 v24, v26
  v_mov_b32_e32 v25, v27
""", """  v_mov_b32_e32 v18, v2
  v_mov_b32_e32 v19, v27
  v_mov_b32_e32 v20, v16
  v_mov_b32_e32 v21, v27
""",
     "where planes 2 and 3 are stored: the three picks keep v2, v27, v16 (the 2 x 2 placement) when v52 is 0; v26 "
     "(third column) is read only by the first pick and by v24; v22..v25 are the places of planes 4 and 5, read "
     "only by the two stores removed below"),
    ("""  v_mov_b32_e32 v44, v58
  v_mov_b32_e32 v45, v58
  v_mov_b32_e32 v46, v58
  v_mov_b32_e32 v47, 0
  v_mov_b32_e32 v48, v59
  v_mov_b32_e32 v49, v59
  v_mov_b32_e32 v50, v59
  v_mov_b32_e32 v51, 0
""", "",
     "v44..v51 (the pixels of planes 4 and 5) are read only by the two stores removed below"),
    ("""  v_cmp_ne_u32_e64 s[38:39], 0, v52
  s_and_saveexec_b64 s[36:37], s[38:39]
  image_store v[44:47], v[22:23], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  image_store v[48:51], v[24:25], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  s_mov_b64 exec, s[36:37]
""", "",
     "the stores of planes 4 and 5 run under the mask v52 != 0, which is empty when v52 is 0: nothing is stored; "
     "the mask is put back and the program ends, so removing all five lines leaves every earlier store as it was"),
)


def make_eight_bit_source():
    source = (HERE / "packer_cs_v2.s").read_text()
    for old, new, _ in EIGHT_BIT_ONLY_OPERATIONS:
        if source.count(old) != 1:
            die("eight-bit substitution must match exactly once: " + old.splitlines()[0])
        source = source.replace(old, new)
    # (v60..v62 stay: the header and ramp code uses them too.)
    for register in ("v52", "v54", "v55", "v56", "v57", "v58", "v59", "v26", "v22", "v23", "v24", "v25",
                     "v44", "v45", "v46", "v47", "v48", "v49", "v50", "v51"):
        if re.search(r"\b%s\b" % register, "\n".join(norm(line) for line in source.splitlines())):
            die("eight-bit program still names " + register)
    path = OUT / "packer_cs_v2_8bit.generated.s"
    path.write_text("// Generated from packer_cs_v2.s by build.py; do not edit.\n" + source)
    return path


def eight_bit():
    """The eight-bit-only base program: assembled, round-tripped, same register counts as the full program (no
    register is renumbered). The program bundles carry it in place of the full program."""
    import json
    source = make_eight_bit_source()
    code, count = assemble(str(source.relative_to(HERE)))
    full = (OUT / "packer_cs_v2.bin").read_bytes()
    if len(code) >= len(full):
        die("eight-bit program is not smaller")
    (OUT / "packer_cs_v2_8bit.bin").write_bytes(code)
    removed = sum(len([l for l in old.splitlines() if l.strip()]) - len([l for l in new.splitlines() if l.strip()])
                  for old, new, _ in EIGHT_BIT_ONLY_OPERATIONS)
    (OUT / "packer-8bit-manifest.json").write_text(json.dumps({
        "file": "packer_cs_v2_8bit.bin", "bytes": len(code), "instructions": count,
        "instructions_removed": removed, "sha256": hashlib.sha256(code).hexdigest()}, indent=2) + "\n")
    print("packer_cs_v2_8bit.bin: %d bytes, %d instructions (%d fewer than the full program), sha256 %s" %
          (len(code), count, removed, hashlib.sha256(code).hexdigest()))
    if "--explain-8bit" in sys.argv[1:]:
        for old, new, why in EIGHT_BIT_ONLY_OPERATIONS:
            print("\nREMOVED:\n" + old.rstrip("\n"))
            print("IN ITS PLACE:\n" + (new.rstrip("\n") if new else "  (nothing)"))
            print("WHY: " + why)


def pieces(stem, manifest, loops=False):
    """The pieces program (pieces_pick2_cs.s, one or two pictures from one pass): assembled, round-tripped, and its
    register counts worked out for the program header as HEADER.md describes."""
    import json
    code, count = assemble(stem + ".s", loops)
    text = "\n".join(norm(line) for line in (HERE / (stem + ".s")).read_text().splitlines())
    def highest(kind):
        found = [int(n) for n in re.findall(r"\b%s(\d+)\b" % kind, text)]
        found += [int(b) for _, b in re.findall(r"\b%s\[(\d+):(\d+)\]" % kind, text)]
        return max(found)
    vector, scalar = highest("v") + 1, highest("s") + 1 + (2 if "vcc" in text else 0)
    word = (((scalar + 7) // 8 - 1) << 6) | ((vector + 3) // 4 - 1)
    (OUT / (stem + ".bin")).write_bytes(code)
    (OUT / manifest).write_text(json.dumps({
        "entry": "pieces_pick", "file": stem + ".bin", "source": stem + ".s", "bytes": len(code),
        "sha256": hashlib.sha256(code).hexdigest(), "vgprs": vector, "sgprs": scalar,
        "header_resource1_low16": hex(word), "lds_bytes": 0}, indent=2) + "\n")
    print("%s.bin: %d bytes, %d instructions, %d vector and %d scalar registers, sha256 %s" %
          (stem, len(code), count, vector, scalar, hashlib.sha256(code).hexdigest()))


def main():
    OUT.mkdir(exist_ok=True)
    code, count = assemble("packer_cs_v2.s")
    (OUT / "packer_cs_v2.bin").write_bytes(code)
    got = hashlib.sha256(code).hexdigest()
    print("packer_cs_v2.bin: %d bytes, %d instructions, sha256 %s" % (len(code), count, got))
    if got != PUBLISHED_V2:
        die("packer_cs_v2.bin differs from expected " + PUBLISHED_V2)
    source = make_sdr_source()
    sdr, count = assemble(source)
    published = (OUT / "packer_cs_v2.bin").read_bytes()
    if len(sdr) != len(published) or len(sdr) != 840:
        die("SDR shader must fit the published 840-byte state slot")
    if sdr == published:
        die("SDR shader did not change output levels")
    (OUT / "packer_cs_v2_sdr.bin").write_bytes(sdr)
    print("packer_cs_v2_sdr.bin: %d bytes, %d instructions, sha256 %s" %
          (len(sdr), count, hashlib.sha256(sdr).hexdigest()))
    print("published shaders unchanged; SDR variant assembled and disassembled")
    eight_bit()
    pieces("pieces_pick2_cs", "pieces-pick2-manifest.json", loops=True)


if __name__ == "__main__":
    main()

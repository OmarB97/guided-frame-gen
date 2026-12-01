#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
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
PUBLISHED_V1 = "2dc8586f327edd1b2519b9b2a8d2adb25e13349ddb2e955690e8499814a65625"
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


def assemble(source):
    path = HERE / source
    asm = subprocess.run([MC, *TRIPLE, "-show-encoding", str(path)],
                         capture_output=True, text=True)
    if asm.returncode or "error" in asm.stderr:
        die("llvm-mc " + source + ": " + asm.stderr.strip())
    code = bytearray()
    for match in re.finditer(r"encoding: \[([^\]]*)\]", asm.stdout):
        code += bytes(int(x, 16) for x in match.group(1).split(","))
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
        if a.startswith('s_cbranch_'):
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


def main():
    OUT.mkdir(exist_ok=True)
    for source, output, expected in (
        ("packer_cs.s", "packer_cs.bin", PUBLISHED_V1),
        ("packer_cs_v2.s", "packer_cs_v2.bin", PUBLISHED_V2)):
        code, count = assemble(source)
        (OUT / output).write_bytes(code)
        got = hashlib.sha256(code).hexdigest()
        print("%s: %d bytes, %d instructions, sha256 %s" % (output, len(code), count, got))
        if got != expected:
            die(output + " differs from expected " + expected)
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


if __name__ == "__main__":
    main()

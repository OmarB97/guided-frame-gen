#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Instruction-level simulator of packer_cs.bin, checked bit for bit against ../pack.py (ROUNDED). Final gate for packer_cs.

It runs the DISASSEMBLY OF THE BLOB (packer_cs.bin -> llvm-mc --disassemble), not the source, over every wave of a whole
dispatch at once (numpy: one array element per lane). Only the instructions the shader uses are modelled; anything else
stops the run. The model also checks:
  - every register read was written first (only s0-s3 and v0-v1 come from the hardware);
  - nothing reads a scalar-load or texture result before the matching s_waitcnt;
  - the read T#s are single-mip 2D; the UAV T# is 2_10_10_10_UINT, 2D, XYZW; the table is exactly 0x60 bytes, so a read
    of anything else (e.g. the dropped v1 sampler slot) stops the run; every load coordinate is inside the texture;
  - no store falls outside the data buffer; every data-buffer texel is written exactly once; codes fit 10 bits, A = 0.
Texture contents are raw bits: motion = fp16 pairs (16_16_FLOAT), depth = fp32 (32_FLOAT). The table holds synthetic
descriptors with the same relevant dimensions and formats. The reference uses pack.py's own functions on
(mx, my, fp16(depth)) taken from texel (2sx, 2sy); depth -> fp16 in the reference is numpy's IEEE conversion, which is
independent of the simulator's own integer model of v_cvt_f16_f32 (cross-checked separately in --cvt-check).

Hardware assumption (not provable in a simulator; confirmed on the console): image_load through the game's compressed descriptor returns
the exact decompressed value (fp16 -> f32 exactly, fp16 denormals kept).
Out of contract: NaN motion/depth (the generators exclude NaN; the run stops if one ever reaches the conversion).

  sim_packer_cs.py            # full run (cvt check + 4 dispatches); exit 0 = PASS
"""
import hashlib, json, os, re, struct, subprocess, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pack  # noqa: E402

MC = os.environ.get("LLVM_MC", "llvm-mc")
TRIPLE = ["-triple=amdgcn", "-mcpu=gfx1013", "-mattr=+wavefrontsize64"]
W, H = 2560, 1440          # game motion/depth size and data-buffer size
SW, SH = 1280, 720         # half-res source grid
TABLE_VA = 0x20_0000_1000
UAV_BASE = 0x20_1000_0000
U32 = np.uint32


def die(msg):
    raise SystemExit(f"sim_packer_cs: FAIL: {msg}")


# ---------------------------------------------------------------- program
def load_program():
    code = open(os.path.join(HERE, "out", "packer_cs.bin"), "rb").read()
    dis = subprocess.run([MC, "--disassemble", *TRIPLE], input=" ".join(f"0x{b:02x}" for b in code),
                         capture_output=True, text=True)
    if dis.returncode or dis.stderr.strip(): die(f"disassembly: {dis.stderr.strip()}")
    lines = [l.strip() for l in dis.stdout.splitlines() if l.strip() and not l.strip().startswith(".")]
    return lines, hashlib.sha256(code).hexdigest()


def operand(t):
    t = t.strip()
    m = re.fullmatch(r"([vs])(\d+)", t)
    if m: return (m.group(1), int(m.group(2)), int(m.group(2)))
    m = re.fullmatch(r"([vs])\[(\d+):(\d+)\]", t)
    if m: return (m.group(1), int(m.group(2)), int(m.group(3)))
    if t in ("vcc", "null", "exec"): return (t,)
    if re.fullmatch(r"-?\d+\.\d+", t): return ("f", float(t))
    if re.fullmatch(r"0x[0-9a-fA-F]+|-?\d+", t): return ("imm", int(t, 0) & 0xFFFFFFFF)
    if re.fullmatch(r"(lgkmcnt|vmcnt)\(\d+\)", t): return ("cnt", t)
    die(f"operand not modelled: {t!r}")


def parse(line):
    op, _, rest = line.partition(" ")
    if not rest: return op, [], {}
    parts = [p.strip() for p in rest.split(",")]
    tail = parts[-1].split()
    parts[-1] = tail[0]
    mods = {}
    for m in tail[1:]:
        k, _, v = m.partition(":"); mods[k] = v
    if op == "s_waitcnt": return op, [operand(x) for x in rest.split()], {}
    return op, [operand(p) for p in parts], mods


# ---------------------------------------------------------------- number helpers
def f32(bits): return np.asarray(bits, dtype=U32).view(np.float32)
def bits32(f): return np.asarray(f, dtype=np.float32).view(U32)


def ftz32(bits):
    """FLOAT_MODE fp32 denorm = 0: fp32 denormals read/written as signed zero."""
    b = np.asarray(bits, dtype=U32)
    return np.where((b & U32(0x7F800000)) == 0, b & U32(0x80000000), b).astype(U32)


def cvt_f16_rne(fbits):
    """Integer model of v_cvt_f16_f32: fp32 input denormals flushed (fp32 denorm mode 0), fp16 denormals kept
    (fp16 denorm mode 3), round to nearest even (FP_ROUND 0), overflow -> inf (FP16_OVFL 0). Returns uint32 0..0xffff
    and a NaN mask."""
    f = np.asarray(fbits, dtype=np.uint64)
    sign = ((f >> 31) & 1).astype(np.int64)
    exp = ((f >> 23) & 0xFF).astype(np.int64)
    man = (f & 0x7FFFFF).astype(np.int64)
    isnan = (exp == 0xFF) & (man != 0)
    isinf = (exp == 0xFF) & (man == 0)
    iszero = exp == 0                                   # zero or flushed denormal
    e16 = exp - 112                                     # fp16 biased exponent
    m24 = man | 0x800000
    # normal fp16 result (e16 >= 1): drop 13 bits
    nm = (e16 << 10) | ((m24 >> 13) & 0x3FF)
    rem = m24 & 0x1FFF
    inc = (rem > 0x1000) | ((rem == 0x1000) & ((m24 >> 13) & 1).astype(bool))
    normal = nm + inc                                   # carry into the exponent is the correct encoding (-> inf at top)
    # denormal fp16 result (e16 <= 0): drop 14 - e16 bits (capped; beyond 25 nothing is left and no rounding up)
    sh = np.clip(14 - e16, 14, 26)
    dm = m24 >> sh
    drem = m24 & ((np.int64(1) << sh) - 1)
    half = np.int64(1) << (sh - 1)
    dinc = (drem > half) | ((drem == half) & (dm & 1).astype(bool))
    denorm = dm + dinc
    out = np.where(e16 >= 1, normal, denorm)
    out = np.where(e16 >= 31, 0x7C00, out)
    out = np.where(iszero, 0, out)
    out = np.where(isinf, 0x7C00, out)
    out = np.where(isnan, 0x7E00, out)
    out = np.minimum(out, 0x7C00)                       # normal rounding past 0x7bff lands exactly on 0x7c00 anyway
    return ((sign << 15) | out).astype(U32), isnan


def half_to_f32_bits(h):
    return np.asarray(h, dtype=np.uint16).view(np.float16).astype(np.float32).view(U32)


# ---------------------------------------------------------------- descriptors
def tdesc(w):
    w = [int(x) for x in w]
    return {"base": ((w[1] & 0xFF) << 32 | w[0]) << 8, "fmt": (w[1] >> 20) & 0x1FF,
            "w": ((w[2] & 0x3FFF) << 2 | (w[1] >> 30)) + 1, "h": ((w[2] >> 14) & 0xFFFF) + 1,
            "dst": tuple((w[3] >> s) & 7 for s in (0, 3, 6, 9)), "type": w[3] >> 28,
            "base_level": (w[3] >> 12) & 0xF, "last_level": (w[3] >> 16) & 0xF}


def make_uav_tdesc(base, w, h, fmt=54):
    """Model UAV T#: only the fields the simulator decodes (the stub builds the real one from the buffer it registered)."""
    return [(base >> 8) & 0xFFFFFFFF, ((base >> 40) & 0xFF) | (fmt << 20) | (((w - 1) & 3) << 30),
            ((w - 1) >> 2) | ((h - 1) << 14), 4 | (5 << 3) | (6 << 6) | (7 << 9) | (9 << 28), 0, 0, 0, 0]


# ---------------------------------------------------------------- machine
class Machine:
    def __init__(self, gx, gy, table, tex, rng, hi_policy):
        self.nW = gx * gy
        self.V = rng.integers(0, 2 ** 32, size=(48, self.nW, 64), dtype=np.uint64).astype(U32)   # garbage
        self.S = rng.integers(0, 2 ** 32, size=(108, self.nW), dtype=np.uint64).astype(U32)
        lane = np.arange(64)
        self.V[0] = np.broadcast_to(lane % 8, (self.nW, 64))
        self.V[1] = np.broadcast_to(lane // 8, (self.nW, 64))
        wv = np.arange(self.nW)
        self.S[0] = TABLE_VA & 0xFFFFFFFF; self.S[1] = TABLE_VA >> 32
        self.S[2] = wv % gx; self.S[3] = wv // gx
        self.vdef, self.sdef = {0, 1}, {0, 1, 2, 3}
        self.pend_s, self.pend_v = set(), set()
        self.masks = {}
        self.exec = np.ones((self.nW, 64), bool)
        self.table, self.tex, self.hi_policy = table, tex, hi_policy
        self.uav = np.zeros((H, W, 4), U32)
        self.count = np.zeros((H, W), np.int32)
        self.oob = 0

    # register access
    def rv(self, o):
        if o[0] == "v":
            for i in range(o[1], o[2] + 1):
                if i not in self.vdef: die(f"v{i} read before written")
                if i in self.pend_v: die(f"v{i} read before s_waitcnt vmcnt")
            return self.V[o[1]]
        if o[0] == "s":
            for i in range(o[1], o[2] + 1):
                if i not in self.sdef: die(f"s{i} read before written")
                if i in self.pend_s: die(f"s{i} read before s_waitcnt lgkmcnt")
            return self.S[o[1]][:, None]
        if o[0] == "imm": return U32(o[1])
        if o[0] == "f": return bits32(np.float32(o[1]))
        die(f"read of {o} not modelled")

    def wv(self, o, val):
        if o[0] != "v" or o[1] != o[2]: die(f"VALU destination {o} not modelled")
        val = np.broadcast_to(np.asarray(val, dtype=U32), (self.nW, 64))
        self.V[o[1]] = np.where(self.exec, val, self.V[o[1]])
        self.vdef.add(o[1])

    def mask(self, o):
        k = "vcc" if o[0] == "vcc" else o[1]
        if k not in self.masks: die(f"lane mask {o} read before written")
        return self.masks[k]

    def set_mask(self, o, m):
        k = "vcc" if o[0] == "vcc" else o[1]
        if k != "vcc":
            if o[2] != o[1] + 1: die("64-bit mask must be an SGPR pair")
            self.sdef |= {o[1], o[2]}
        self.masks[k] = m

    def scalar_uniform(self, o, n):
        vals = []
        for i in range(o[1], o[1] + n):
            self.rv(("s", i, i))
            col = self.S[i]
            if not (col == col[0]).all(): die(f"s{i} differs between waves (descriptor must be uniform)")
            vals.append(int(col[0]))
        return vals

    # instructions
    def step(self, op, a, mods):
        if op.startswith("s_load_dword"):
            n = {"s_load_dwordx8": 8, "s_load_dwordx4": 4}.get(op) or die(f"{op} not modelled")
            dst, base, off = a
            if base != ("s", 0, 1) or dst[2] - dst[1] + 1 != n: die(f"{op} operands {a}")
            va = (int(self.scalar_uniform(base, 2)[1]) << 32) | int(self.scalar_uniform(base, 2)[0])
            o = 0 if off[0] == "null" else off[1]
            rel = va + o - TABLE_VA
            if rel < 0 or rel + 4 * n > len(self.table) or (va + o) % 4: die(f"{op} reads outside the table: +{rel:#x}")
            words = struct.unpack_from(f"<{n}I", self.table, rel)
            for i, w_ in enumerate(words):
                self.S[dst[1] + i] = w_; self.sdef.add(dst[1] + i); self.pend_s.add(dst[1] + i)
            if "glc" not in mods or "dlc" not in mods: die(f"{op} without glc dlc")
        elif op == "s_waitcnt":
            for c in a:
                if c[1] == "lgkmcnt(0)": self.pend_s.clear()
                elif c[1] == "vmcnt(0)": self.pend_v.clear()
                else: die(f"waitcnt {c[1]} not modelled")
        elif op == "v_lshl_add_u32":
            self.wv(a[0], (self.rv(a[1]) << (self.rv(a[2]) & U32(31))) + self.rv(a[3]))
        elif op in ("v_cmp_gt_u32_e64", "v_cmp_ne_u32_e32"):
            x, y = self.rv(a[1]), self.rv(a[2])
            r = (x > y) if "gt" in op else (x != y)
            if op.endswith("_e32") and a[0] != ("vcc",): die("VOPC e32 must write vcc")
            self.set_mask(a[0], np.broadcast_to(r, (self.nW, 64)) & self.exec)
        elif op == "s_and_b64":
            self.set_mask(a[0], self.mask(a[1]) & self.mask(a[2]))
        elif op == "s_and_saveexec_b64":
            src = self.mask(a[1]).copy()
            self.set_mask(a[0], self.exec.copy())
            self.exec = src & self.exec
        elif op == "v_lshlrev_b32_e32":
            self.wv(a[0], self.rv(a[2]) << (self.rv(a[1]) & U32(31)))
        elif op == "v_lshrrev_b32_e32":
            self.wv(a[0], self.rv(a[2]) >> (self.rv(a[1]) & U32(31)))
        elif op == "v_cvt_f32_u32_e32":
            self.wv(a[0], bits32(self.rv(a[1]).astype(np.float64).astype(np.float32)))   # exact below 2^24, RNE above
        elif op == "v_add_f32_e32":
            x, y = f32(ftz32(self.rv(a[1]))), f32(ftz32(self.rv(a[2])))
            self.wv(a[0], ftz32(bits32(x + y)))
        elif op == "v_cvt_f16_f32_e32":
            old = self.rv(a[1]) if a[1] == a[0] else self.V[a[0][1]]
            h, nan = cvt_f16_rne(ftz32(self.rv(a[1])))
            if (nan & self.exec).any(): die("NaN reached v_cvt_f16_f32 (out of contract)")
            hi = (old & U32(0xFFFF0000)) if self.hi_policy == "keep" else U32(0)
            self.wv(a[0], hi | h)
        elif op == "v_and_b32_e32":
            self.wv(a[0], self.rv(a[1]) & self.rv(a[2]))
        elif op == "v_or_b32_e32":
            self.wv(a[0], self.rv(a[1]) | self.rv(a[2]))
        elif op == "v_add_nc_u32_e32":
            self.wv(a[0], self.rv(a[1]) + self.rv(a[2]))
        elif op == "v_bfe_u32":
            off, wd = self.rv(a[2]) & U32(31), self.rv(a[3]) & U32(31)
            self.wv(a[0], (self.rv(a[1]) >> off) & ((U32(1) << wd) - U32(1)))
        elif op == "v_cndmask_b32_e64":
            self.wv(a[0], np.where(self.mask(a[3]), self.rv(a[2]), self.rv(a[1])))
        elif op == "v_lshl_or_b32":
            self.wv(a[0], (self.rv(a[1]) << (self.rv(a[2]) & U32(31))) | self.rv(a[3]))
        elif op == "v_mov_b32_e32":
            self.wv(a[0], self.rv(a[1]))
        elif op == "image_load":
            self.load(a, mods)
        elif op == "image_store":
            self.store(a, mods)
        elif op == "s_endpgm":
            return False
        else:
            die(f"instruction not modelled: {op}")
        return True

    def load(self, a, mods):
        dst, addr, t = a
        if mods.get("dim") != "SQ_RSRC_IMG_2D" or addr[2] - addr[1] != 1: die("load form")
        T = tdesc(self.scalar_uniform(t, 8))
        if T["type"] != 9 or T["base_level"] != 0 or T["last_level"] != 0: die(f"T# {T} not a single-mip 2D texture")
        dmask = int(mods["dmask"], 16)
        nd = bin(dmask).count("1")
        if dst[2] - dst[1] + 1 != nd: die("load destination count != dmask")
        ex = self.exec
        x = self.rv(("v", addr[1], addr[1])); y = self.rv(("v", addr[1] + 1, addr[1] + 1))
        if ((x >= T["w"]) | (y >= T["h"]))[ex].any(): die("image_load coordinate outside the texture")
        x = np.where(ex, x, 0).astype(np.int64); y = np.where(ex, y, 0).astype(np.int64)
        tx = self.tex.get(T["base"]) or die(f"no texture at T# base {T['base']:#x}")
        if tx["fmt"] != T["fmt"] or tx["arr"].shape[:2] != (T["h"], T["w"]): die("texture/T# mismatch")
        one, zero = bits32(np.float32(1.0)), U32(0)
        if T["fmt"] == 29:      # 16_16_FLOAT
            px = tx["arr"][y, x]
            ch = [half_to_f32_bits(px[..., 0]), half_to_f32_bits(px[..., 1]), zero, one]
        elif T["fmt"] == 22:    # 32_FLOAT
            ch = [tx["arr"][y, x].astype(U32), zero, zero, one]
        else:
            die(f"texture format {T['fmt']} not modelled")
        sel = {0: zero, 1: one, 4: ch[0], 5: ch[1], 6: ch[2], 7: ch[3]}
        rgba = [sel.get(d) if d in sel else die(f"dst_sel {d}") for d in T["dst"]]
        k = dst[1]
        for c in range(4):
            if dmask >> c & 1:
                self.wv(("v", k, k), np.broadcast_to(rgba[c], (self.nW, 64)))
                self.pend_v.add(k); k += 1

    def store(self, a, mods):
        data, addr, t = a
        if mods.get("dim") != "SQ_RSRC_IMG_2D" or int(mods.get("dmask", "0"), 16) != 0xF: die("store form")
        if data[2] - data[1] != 3 or addr[2] - addr[1] != 1: die("store operands")
        T = tdesc(self.scalar_uniform(t, 8))
        if (T["fmt"], T["type"], T["dst"], T["base"]) != (54, 9, (4, 5, 6, 7), UAV_BASE) or (T["w"], T["h"]) != (W, H):
            die(f"UAV T# {T} is not the 2560x1440 2_10_10_10_UINT data buffer")
        ex = self.exec
        x = self.rv(("v", addr[1], addr[1])); y = self.rv(("v", addr[1] + 1, addr[1] + 1))
        d = [self.rv(("v", i, i)) for i in range(data[1], data[1] + 4)]
        inb = (x < W) & (y < H)
        self.oob += int((ex & ~inb).sum())
        m = ex & inb
        if ((d[0][m] >= 1024) | (d[1][m] >= 1024) | (d[2][m] >= 1024) | (d[3][m] >= 4)).any():
            die("store value does not fit 2_10_10_10")
        xs, ys = x[m].astype(np.int64), y[m].astype(np.int64)
        self.uav[ys, xs] = np.stack([c[m] for c in d], axis=-1)
        np.add.at(self.count, (ys, xs), 1)


def run_dispatch(prog, gx, gy, table, tex, seed, hi_policy):
    m = Machine(gx, gy, table, tex, np.random.default_rng(seed), hi_policy)
    for i, line in enumerate(prog):
        op, a, mods = parse(line)
        if not m.step(op, a, mods):
            if i != len(prog) - 1: die("s_endpgm before the end")
            break
    else:
        die("no s_endpgm")
    return m


# ---------------------------------------------------------------- reference (pack.py itself)
def reference(motion, depth):
    mx = motion[0::2, 0::2, 0].astype(np.int64); my = motion[0::2, 0::2, 1].astype(np.int64)
    z16 = depth[0::2, 0::2].view(np.float32).astype(np.float16).view(np.uint16).astype(np.int64)   # numpy IEEE RNE
    out = np.zeros((H, W, 4), U32)
    pp, boq, cob = pack.pack_pixel, pack.byte_of_quadrant, pack.code_of_byte
    quads = ((0, 0), (1, 0), (0, 1), (1, 1))
    codes = np.zeros((4, SH, SW), U32)
    mxl, myl, zl = mx.tolist(), my.tolist(), z16.tolist()
    for sy in range(SH):
        rx, ry, rz = mxl[sy], myl[sy], zl[sy]
        c0, c1, c2, c3 = codes[0, sy], codes[1, sy], codes[2, sy], codes[3, sy]
        for sx in range(SW):
            p = pp(rx[sx], ry[sx], rz[sx])
            c0[sx] = cob(boq(p, 0, 0)); c1[sx] = cob(boq(p, 1, 0)); c2[sx] = cob(boq(p, 0, 1)); c3[sx] = cob(boq(p, 1, 1))
    for q, (qx, qy) in enumerate(quads):
        blk = out[qy * SH:(qy + 1) * SH, qx * SW:(qx + 1) * SW]
        blk[..., 0] = blk[..., 1] = blk[..., 2] = codes[q]
    return out


# ---------------------------------------------------------------- inputs
def no_nan16(v):
    v = np.asarray(v, dtype=np.uint32) & 0xFFFF
    nan = ((v & 0x7C00) == 0x7C00) & ((v & 0x3FF) != 0)
    return np.where(nan, v & 0xFC00, v).astype(np.uint16)


def no_nan32(v):
    v = np.asarray(v, dtype=U32)
    nan = ((v & U32(0x7F800000)) == U32(0x7F800000)) & ((v & U32(0x7FFFFF)) != 0)
    return np.where(nan, v & U32(0xFF800000), v).astype(U32)


def f16_ties(h):
    """fp32 bits exactly halfway between fp16 h and h+1 (h finite, non-negative, < 0x7bff), plus one fp32 ulp each side."""
    a = np.asarray(h, dtype=np.uint16).view(np.float16).astype(np.float64)
    b = (np.asarray(h, dtype=np.uint16) + 1).astype(np.uint16).view(np.float16).astype(np.float64)
    mid = ((a + b) / 2).astype(np.float32).view(U32)          # exact in fp32
    return mid, mid - U32(1), mid + U32(1)


def depth_mixed(n, rng):
    cat = rng.integers(0, 10, n)
    out = np.empty(n, U32)
    rz = (1.0 - 10 ** rng.uniform(-5, 0, n)).astype(np.float32).view(U32)
    sm = (10 ** rng.uniform(-9, 0, n)).astype(np.float32).view(U32)
    ex16 = no_nan16(rng.integers(0, 0x4000, n)).view(np.float16).astype(np.float32).view(U32)
    hh = rng.integers(0, 0x7BFF, n).astype(np.uint16)
    tm, tl, th = f16_ties(hh)
    big = np.array([2.0, 65504.0, 65519.99, 65520.0, 1e6, np.inf], np.float32).view(U32)
    ge2 = np.where(rng.random(n) < 0.5, big[rng.integers(0, len(big), n)],
                   rng.uniform(2.0, 70000.0, n).astype(np.float32).view(U32))
    tiny = np.where(rng.random(n) < 0.5, rng.integers(0, 0x800000, n).astype(U32),        # fp32 denormals / +0
                    U32(0x80000000) | rng.integers(0, 0x800000, n).astype(U32))          # negative ones / -0
    neg = (-(10 ** rng.uniform(-6, 1, n))).astype(np.float32).view(U32)
    rnd = no_nan32(rng.integers(0, 2 ** 32, n, dtype=np.uint64).astype(U32))
    pick = [rz, sm, ex16, tm, tl, th, ge2, tiny, neg, rnd]
    for k in range(10): out[cat == k] = pick[k][cat == k]
    return out


def frame_mixed(rng):
    motion = no_nan16(rng.integers(0, 65536, (H, W, 2))).reshape(H, W, 2)
    depth = depth_mixed(H * W, rng).reshape(H, W)
    return motion, depth


def frame_exhaustive(rng):
    """Every non-NaN fp16 pattern as mx and as my; every non-NaN fp16 depth value exactly, then every tie (+-1 ulp)."""
    motion = no_nan16(rng.integers(0, 65536, (H, W, 2))).reshape(H, W, 2)   # odd texels: noise the shader must skip
    depth = no_nan32(rng.integers(0, 2 ** 32, (H, W), dtype=np.uint64).astype(U32))
    n = SW * SH
    idx = np.arange(n)
    motion[0::2, 0::2, 0] = no_nan16(idx % 65536).reshape(SH, SW)
    motion[0::2, 0::2, 1] = no_nan16((idx * 40503 + 12345) % 65536).reshape(SH, SW)
    all16 = np.arange(65536, dtype=np.uint32)
    fin = all16[((all16 & 0x7C00) != 0x7C00) | ((all16 & 0x3FF) == 0)].astype(np.uint16)
    exact = fin.view(np.float16).astype(np.float32).view(U32)
    pos = np.arange(0, 0x7BFF, dtype=np.uint16)
    tm, tl, th = f16_ties(pos)
    seq = np.concatenate([exact, tm, tl, th])
    depth[0::2, 0::2] = np.resize(seq, n).reshape(SH, SW)
    return motion, depth, len(seq)


def build_table(game, uav_t):
    t = bytearray(0x60)
    struct.pack_into("<8I", t, 0x00, *game["motion"])
    struct.pack_into("<8I", t, 0x20, *game["depth"])
    struct.pack_into("<8I", t, 0x40, *uav_t)
    return bytes(t)


def game_descriptors():
    g = {"motion": make_uav_tdesc(0x2010000000, W, H, fmt=29),
         "depth": make_uav_tdesc(0x2020000000, W, H, fmt=22)}
    tm, td = tdesc(g["motion"]), tdesc(g["depth"])
    if (tm["fmt"], tm["w"], tm["h"], tm["dst"][:2]) != (29, W, H, (4, 5)): die(f"captured motion T# unexpected: {tm}")
    if (td["fmt"], td["w"], td["h"], td["dst"][0]) != (22, W, H, 4): die(f"captured depth T# unexpected: {td}")
    return g, tm["base"], td["base"]


# ---------------------------------------------------------------- cvt model cross-check
def cvt_check(rng):
    """Simulator's integer v_cvt_f16_f32 vs numpy's IEEE float32->float16 (fp32 denormal inputs flushed first)."""
    parts = [no_nan32(rng.integers(0, 2 ** 32, 1 << 24, dtype=np.uint64).astype(U32))]
    # every rounding boundary for every exponent: low dropped bits in {0, 1, half-1, half, half+1, all}
    for e in range(1, 255):
        e16 = e - 112
        p = 13 if e16 >= 1 else min(14 - e16, 24)
        half = 1 << (p - 1)
        lows = np.array(sorted({0, 1, half - 1, half, half + 1, (1 << p) - 1} & set(range(1 << 23))), np.uint64)
        hi = (np.arange(0, 1 << max(23 - p, 0), max(1, (1 << max(23 - p, 0)) // 1024), dtype=np.uint64) << p)
        m = (hi[:, None] | lows[None, :]).ravel() & 0x7FFFFF
        for s in (0, 1):
            parts.append(((s << 31) | (e << 23) | m).astype(U32))
    allb = np.concatenate(parts)
    got, nan = cvt_f16_rne(ftz32(allb))
    want = f32(ftz32(allb)).astype(np.float16).view(np.uint16).astype(U32)
    bad = (got != want) & ~nan
    if bad.any():
        i = np.flatnonzero(bad)[:5]
        die(f"cvt model != numpy at {[(hex(int(allb[j])), hex(int(got[j])), hex(int(want[j]))) for j in i]}")
    return len(allb)


# ---------------------------------------------------------------- main
def main():
    t0 = time.time()
    prog, sha = load_program()
    rng = np.random.default_rng(20261126)
    report = {"blob_sha256": sha, "instructions": len(prog)}
    report["cvt_model_vs_numpy_values"] = cvt_check(rng)
    print(f"cvt model == numpy on {report['cvt_model_vs_numpy_values']:,} fp32 inputs", flush=True)
    game, mbase, dbase = game_descriptors()
    table = build_table(game, make_uav_tdesc(UAV_BASE, W, H))
    runs = []
    mot_a, dep_a = frame_mixed(rng)
    mot_b, dep_b, nseq = frame_exhaustive(rng)
    cases = [("mixed, full grid 160x90, cvt high half kept", mot_a, dep_a, 160, 90, "keep"),
             ("mixed, full grid, cvt high half zeroed", mot_a, dep_a, 160, 90, "zero"),
             ("exhaustive fp16 motion + every fp16 depth and tie, full grid", mot_b, dep_b, 160, 90, "keep"),
             ("mixed, oversized grid 161x91 (guard)", mot_a, dep_a, 161, 91, "keep")]
    refs = {}
    for name, mot, dep, gx, gy, pol in cases:
        key = id(mot)
        if key not in refs:
            t1 = time.time(); refs[key] = reference(mot, dep); print(f"  reference via pack.py: {time.time() - t1:.1f}s", flush=True)
        tex = {mbase: {"fmt": 29, "arr": mot}, dbase: {"fmt": 22, "arr": dep}}
        t1 = time.time()
        m = run_dispatch(prog, gx, gy, table, tex, seed=len(runs) + 1, hi_policy=pol)
        diff = int((m.uav != refs[key]).any(axis=-1).sum())
        once = bool((m.count == 1).all())
        ok = diff == 0 and once and m.oob == 0
        runs.append({"case": name, "texels_differing": diff, "every_texel_written_once": once,
                     "out_of_bounds_stores": m.oob, "pass": ok, "seconds": round(time.time() - t1, 1)})
        print(f"{'PASS' if ok else 'FAIL'}  {name}: differing texels {diff}, written once {once}, oob {m.oob}", flush=True)
        if not ok:
            ys, xs = np.nonzero((m.uav != refs[key]).any(axis=-1))
            for yy, xx in list(zip(ys, xs))[:5]:
                print(f"   ({xx},{yy}) got {m.uav[yy, xx].tolist()} want {refs[key][yy, xx].tolist()}", file=sys.stderr)
    report["exhaustive_depth_sequence_len"] = nseq
    report["runs"] = runs
    report["pass"] = all(r["pass"] for r in runs)
    report["seconds"] = round(time.time() - t0, 1)
    json.dump(report, open(os.path.join(HERE, "out", "sim_report.json"), "w"), indent=1)
    if not report["pass"]: die("packer_cs != pack.py (see above)")
    print(f"packer_cs.bin == pack.py (rounded), bit-identical on {len(runs)} full dispatches "
          f"({SW * SH:,} source pixels, {W * H:,} data texels each); {report['seconds']}s")


if __name__ == "__main__":
    # over: numpy's float32->float16 of values >= 65520 is the intended inf; invalid: masked-off lanes hold garbage
    with np.errstate(over="ignore", invalid="ignore"):
        main()

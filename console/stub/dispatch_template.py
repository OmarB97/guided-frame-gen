#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""The 148-byte compute bind + dispatch packet sequence the stub appends for the packer each frame.

These are ordinary GPU command packets (type-3 headers, shader register writes, one direct dispatch). The stub fills in
the program address and the eight user-data words at run time. The two writes to 0x2E2A (the shader checksum register)
are zero here: at setup the stub copies both values from the game's own copy shader header in memory (offsets 0xa4
and 0xac), after it has checked that header's CRC. Packet bytes 64 and 76.
Run this file to print the words; build.py imports words()."""
import struct

SET_SH_REG, DISPATCH_DIRECT = 0x76, 0x15
SH_REG_BASE = 0x2C00


def pkt3(op, *body):
    return [0xC0000000 | ((len(body) - 1) << 16) | (op << 8), *body]


def set_sh(reg, *values):
    return pkt3(SET_SH_REG, reg - SH_REG_BASE, *values)


def words():
    w = []
    w += set_sh(0x2E40, 0, 0, 0, 0, 0, 0, 0, 0)        # compute user data 0..7: filled by the stub (table and buffer addresses)
    w += set_sh(0x2E0C, 0, 0)                          # compute program address low, high: filled by the stub
    w += set_sh(0x2E2A, 0)                             # shader checksum, first write: filled by the stub at setup
    w += set_sh(0x2E2A, 0)                             # shader checksum, second write: filled by the stub at setup
    w += set_sh(0x2E12, 0x402C014F, 0x00000984)        # program resource words 1 and 2 for this packer
    w += set_sh(0x2E28, 0)                             # register 0x2E28 = 0
    w += set_sh(0x2E07, 8, 8, 1)                       # threads per group: 8 x 8 x 1
    w += pkt3(DISPATCH_DIRECT, 0, 0, 1, 0x61)           # profile fills thread dimensions; initiator marks these as THREADS
    assert len(w) == 37 and w[16] == 0 and w[19] == 0
    return w


def as_bytes():
    return struct.pack('<37I', *words())


if __name__ == '__main__':
    print(' '.join('%08x' % x for x in words()))

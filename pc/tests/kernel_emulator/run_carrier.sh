#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
set -eu
here=$(cd "$(dirname "$0")" && pwd)
build=$(mktemp -d "${TMPDIR:-/tmp}/carrier-XXXXXX")
python3 "$here/prep_kernels.py" "$here/../../../console/packer" "$build"
for g in 3 4; do
    "${CXX:-clang++}" -std=c++20 -O2 -UNDEBUG -DGFG_GROUP=$g -DS2_SCENE=1 -I"$here" \
        "$here/emu_carrier.cpp" "$build/slot2_pick.cpp" "$here/fiber_arm64.S" -o "$build/carrier$g"
    "$build/carrier$g"
done

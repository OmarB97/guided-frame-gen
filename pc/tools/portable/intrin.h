/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#pragma once
// PictureCompare.h uses the Windows spelling for popcount beside standard SSE intrinsics.
inline unsigned __popcnt(unsigned value) { return __builtin_popcount(value); }

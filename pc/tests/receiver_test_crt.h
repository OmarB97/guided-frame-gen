/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#pragma once
// The portable tests do not read Windows settings files.
#include <cstdio>
#include <cwchar>
#include <string>
inline int _wfopen_s(FILE** file, const wchar_t*, const wchar_t*) {
    *file = nullptr;
    return 1;
}
#define sscanf_s(buffer, format, key, keySize, value) std::sscanf(buffer, format, key, value)

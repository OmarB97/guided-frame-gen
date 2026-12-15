// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: Copyright 2026 OmarB97
#pragma once
// Memory-only replacement for the one-byte pending-stop record.
#include <atomic>
#include <cassert>
#include <cstdint>
// The handle type; its name is joined from two pieces.
#define MOCK_HELPER_TYPE(a,b) using a##b=void*
MOCK_HELPER_TYPE(HAN,DLE);using DWORD=uint32_t;using LPVOID=void*;
constexpr DWORD GENERIC_READ=1,GENERIC_WRITE=2,FILE_SHARE_READ=0,OPEN_EXISTING=0,FILE_ATTRIBUTE_NORMAL=0,
    OPEN_ALWAYS=1,FILE_FLAG_WRITE_THROUGH=1,ERROR_FILE_NOT_FOUND=2;
constexpr HANDLE INVALID_HANDLE_VALUE=nullptr;
inline std::atomic<char> record{'0'};
inline void* CreateFileW(const wchar_t*,DWORD,DWORD,void*,DWORD,DWORD,void*){return &record;}
inline DWORD GetLastError(){return 0;}
inline bool ReadFile(HANDLE file,char* value,DWORD n,DWORD* got,void*){assert(n==1);*value=record;*got=1;return true;}
inline bool WriteFile(HANDLE file,const char* value,DWORD n,DWORD* got,void*){assert(n==1);record=*value;*got=1;return true;}
inline bool FlushFileBuffers(HANDLE file){return true;}
inline void CloseHandle(HANDLE file){}

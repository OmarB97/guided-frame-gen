/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#define P_INLINE static inline __attribute__((always_inline))
#define P_PARAMS __global const uint* blocks,__constant const uint* shifts,__global uint* packet,__local uint* scratch,
#define P_ARGS blocks,shifts,packet,scratch,
#include "slot2_sync64.h"
#define B_LOAD(p) blocks[(p)/4u]
#define P_LOAD(p) packet[(p)/4u]
#define P_STORE(p,v) (packet[(p)/4u]=(v))
#define P_OR(p,v) __atomic_fetch_or(&packet[(p)/4u],(v),__ATOMIC_RELAXED)
#define P_SHIFT(i) shifts[i]
#define P_SUM(v,lane) s_sum(scratch,v,lane)
#define P_PREFIX(v,lane) s_prefix(scratch,v,lane)
#define P_XOR(v,lane) s_xor(scratch,v,lane)
#include "ExtGuideSecondSlotPacketCore.h"
#define LANE (__builtin_amdgcn_workitem_id_y()*8u+__builtin_amdgcn_workitem_id_x())
#define PARAMS __global const uint* blocks,__constant const uint* shifts,__global uint* packet,uint lo,uint hi,uint flags
__attribute__((reqd_work_group_size(8,8,1))) __kernel void scan_tiles(PARAMS){__local uint scratch[64];p_scan(P_ARGS __builtin_amdgcn_workgroup_id_x(),LANE,lo,hi,flags);}
__attribute__((reqd_work_group_size(8,8,1))) __kernel void copy_tiles(PARAMS){__local uint scratch[64];p_copy(P_ARGS __builtin_amdgcn_workgroup_id_y()*120u+__builtin_amdgcn_workgroup_id_x(),LANE);}
__attribute__((reqd_work_group_size(8,8,1))) __kernel void header_crc(PARAMS){__local uint scratch[64];p_crc(P_ARGS LANE,lo,hi);}

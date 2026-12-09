/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
#define P_INLINE static inline __attribute__((always_inline))
#define P_PARAMS __global const uint* blocks,__constant const uint* shifts,__global uint* packet,__local uint* scratch,
#define P_ARGS blocks,shifts,packet,scratch,
#include "slot2_sync64.h"
#ifdef S2_TWO_PICKS
#define P_EGS5 1
#endif
#ifdef S2_HUD
/* The build that also sends HUD records. The three numbers are only passed on, in the packet header: the rule the
 * game lays its HUD on with, the HUD's white in nits, the exponent in ten-thousandths (docs/data-format.md). */
#define P_HUD 1
#ifdef S2_SCENE
#define P_SCENE 1
/* The most HUD pixels the pieces pass's check may count as off in one frame for that frame's pick pictures to go
 * without the HUD (byte 48 bit 2). The TV app's own limit (extguide.ini hudchecklimit) is the same number. */
#ifndef S2_CHECK_LIMIT
#define S2_CHECK_LIMIT 6000
#endif
#define P_CHECK_LIMIT ((uint)S2_CHECK_LIMIT)
#endif
#ifndef S2_HUD_RULE
#define S2_HUD_RULE 1
#define S2_HUD_WHITE 260
#define S2_HUD_EXPONENT 6600
#endif
#define P_HUD_RULE S2_HUD_RULE
#define P_HUD_WHITE S2_HUD_WHITE
#define P_HUD_EXPONENT S2_HUD_EXPONENT
#endif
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

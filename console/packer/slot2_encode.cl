/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Tile encoder for the console GPU (64 threads per group, one group per tile): the shared encoder core,
// tile layout 2. Its input is what slot2_gather.cl wrote.
#define E_NO_UI 1
#define E_OMIT_ZERO_DETAILS 1
#define E_ZERO_CHANNELS 1
#define E_LAYOUT2 1
#define E_LOG2(v) (31u-(uint)__builtin_clz(v))
#define E_INLINE static inline __attribute__((always_inline))
#define E_PARAMS __global const uchar *input, __global const uint *offsets, __global uint *output, __local uint *scratch,
#define E_ARGS input,offsets,output,scratch,
#define min(a,b) ((a)<(b)?(a):(b))
typedef struct ERice ERice;
#include "slot2_sync64.h"
E_INLINE uint e_u8(__global const uchar *input,uint p) { return input[p]; }
E_INLINE uint e_u16(__global const uchar *input,uint p) { return (uint)input[p]|((uint)input[p+1u]<<8); }
E_INLINE uint e_u32(__global const uchar *input,uint p) { return e_u16(input,p)|(e_u16(input,p+2u)<<16); }
E_INLINE void e_barrier(void) {
    s_sync();
}
E_INLINE void e_fence(void) {
    __builtin_amdgcn_fence(__ATOMIC_ACQ_REL,"workgroup");
}
#define E_SUM(v,lane) s_sum(scratch,v,lane)
#define E_XOR(v,lane) s_xor(scratch,v,lane)
#define E_MIN(v,lane) s_min(scratch,v,lane)
#define E_PREFIX(v,lane) s_prefix(scratch,v,lane)
#define E_LEFT(v,lane) ((int)__builtin_amdgcn_ds_bpermute((((lane)&7u)?(lane)-1u:(lane))*4u,(uint)(v)))
#define E_OFFSET(t) offsets[t]
#define E_U8(p) e_u8(input,p)
#define E_U16(p) e_u16(input,p)
#define E_U32(p) e_u32(input,p)
#define E_S16(p) ((int)(e_u16(input,p)<<16)>>16)
#define E_STORE(p,v) (output[(p)/4u]=(v))
#define E_OUT_LOAD(p) output[(p)/4u]
#define E_OR(p,v) __atomic_fetch_or(&output[(p)/4u],(v),__ATOMIC_RELAXED)
#define E_BARRIER() e_barrier()
#define E_FENCE() e_fence()
#include "ExtGuideSecondSlotEncodeCore.h"
__attribute__((reqd_work_group_size(8,8,1)))
__kernel void encode_tiles(__global const uchar *input,__global const uint *offsets,
                           __global uint *output,uint frameLo,uint frameHi,uint inputBytes,uint baseBound) {
    __local uint scratch[64];
    uint lane=__builtin_amdgcn_workitem_id_y()*8u+__builtin_amdgcn_workitem_id_x();
    uint tile=__builtin_amdgcn_workgroup_id_y()*120u+__builtin_amdgcn_workgroup_id_x();
    e_encode2(input,offsets,output,scratch,tile,lane,frameLo,frameHi,inputBytes,baseBound);
}

/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// Tile encoder for the console GPU (64 threads per group, one group per tile): the shared encoder core,
// tile layout 2. Its input is what slot2_gather.cl wrote.
#define E_NO_UI 1
#define E_OMIT_ZERO_DETAILS 1
#define E_ZERO_CHANNELS 1
#define E_LAYOUT2 1
#ifdef S2_TWO_PICKS
#define E_COARSE 1   /* the build that can also send EGS5: one data picture, base words in the packet */
#endif
#define E_LOG2(v) (31u-(uint)__builtin_clz(v))
#define E_INLINE static inline __attribute__((always_inline))
#ifdef S2_SCENE
#define E_EXTRA_WORDS 31u   /* word 31 is the running total of slot2_pick.cl's check: never cleared here */
#endif
#ifdef S2_HUD
#define E_HUD 1      /* the build that also sends HUD records: the game's HUD picture is one more input */
#define E_PARAMS __global const uchar *input, __global const uint *offsets, __global uint *output, __local uint *scratch, __constant const uint8 *hud,
#define E_ARGS input,offsets,output,scratch,hud,
#else
#define E_PARAMS __global const uchar *input, __global const uint *offsets, __global uint *output, __local uint *scratch,
#define E_ARGS input,offsets,output,scratch,
#endif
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
#ifdef S2_HUD
// One pixel of the game's HUD picture (3840 x 2160, four 8-bit values), read as the game's own programs read it
// (values 0 to 1) and turned back into its codes: R | G << 8 | B << 16 | A << 24. Never written.
// In the loop that reads four of them this read comes after ds_bpermute and a branch. On this GPU family a
// shared-memory instruction, a branch and a picture or memory instruction may not follow one another without
// "s_waitcnt_vscnt null, 0x0" in between; the compiler adds that wait itself wherever it sees the three, and it
// cannot see this read. So the line has the wait in front of the read when S2_SCENE is set, as the console's
// programs are built; the form without it is compiled by the kernel emulator's other plans only.
E_INLINE float4 e_hud_texel(uint8 desc,uint2 xy) {
    float4 value;
#ifdef S2_SCENE
    __asm__ volatile("s_waitcnt_vscnt null, 0x0\n\timage_load %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D\n\ts_waitcnt vmcnt(0)" : "=v"(value) : "v"(xy),"s"(desc) : "memory");
#else
    __asm__ volatile("image_load %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D\n\ts_waitcnt vmcnt(0)" : "=v"(value) : "v"(xy),"s"(desc) : "memory");
#endif
    return value;
}
E_INLINE uint e_hud_at(__constant const uint8 *hud,uint x,uint y) {
    uint4 q=__builtin_convertvector(e_hud_texel(hud[0],(uint2)(x,y))*255.0f+0.5f,uint4);
    return q.x|(q.y<<8)|(q.z<<16)|(q.w<<24);
}
#define E_HUD_AT(x,y) e_hud_at(hud,x,y)
#endif
#include "ExtGuideSecondSlotEncodeCore.h"
__attribute__((reqd_work_group_size(8,8,1)))
__kernel void encode_tiles(__global const uchar *input,__global const uint *offsets,
                           __global uint *output,uint frameLo,uint frameHi,uint inputBytes,uint baseBound
#ifdef S2_HUD
                           ,__constant const uint8 *hud
#endif
                           ) {
    __local uint scratch[64];
    uint lane=__builtin_amdgcn_workitem_id_y()*8u+__builtin_amdgcn_workitem_id_x();
    uint tile=__builtin_amdgcn_workgroup_id_y()*120u+__builtin_amdgcn_workgroup_id_x();
#ifdef S2_TWO_PICKS
    e_encode5(E_ARGS tile,lane,frameLo,frameHi,inputBytes,baseBound);
#else
    e_encode2(input,offsets,output,scratch,tile,lane,frameLo,frameHi,inputBytes,baseBound);
#endif
}

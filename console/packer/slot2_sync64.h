/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// GFX10 DS permute stays inside each 32-lane half of a wave64. Reduce
// each half in parallel, then exchange its total through LDS and a real
// workgroup barrier. Never ask DS permute to read the other half.
#define S_INLINE static inline __attribute__((always_inline))
S_INLINE void s_sync(void) {
    __builtin_amdgcn_fence(__ATOMIC_RELEASE,"workgroup");
    __asm__ volatile("s_waitcnt lgkmcnt(0)\n\ts_barrier\n\ts_waitcnt lgkmcnt(0)" ::: "memory");
    __builtin_amdgcn_fence(__ATOMIC_ACQUIRE,"workgroup");
}
S_INLINE uint s_sum(__local uint *scratch,uint v,uint lane) {
    for(uint shift=16u;shift;shift>>=1u)
        v+=__builtin_amdgcn_ds_bpermute((lane^shift)*4u,v);
    if((lane&31u)==0u)scratch[lane>>5]=v;
    s_sync();uint result=scratch[0]+scratch[1];s_sync();return result;
}
S_INLINE uint s_xor(__local uint *scratch,uint v,uint lane) {
    for(uint shift=16u;shift;shift>>=1u)
        v^=__builtin_amdgcn_ds_bpermute((lane^shift)*4u,v);
    if((lane&31u)==0u)scratch[lane>>5]=v;
    s_sync();uint result=scratch[0]^scratch[1];s_sync();return result;
}
S_INLINE uint s_min(__local uint *scratch,uint v,uint lane) {
    for(uint shift=16u;shift;shift>>=1u){
        uint other=__builtin_amdgcn_ds_bpermute((lane^shift)*4u,v);
        v=other<v?other:v;
    }
    if((lane&31u)==0u)scratch[lane>>5]=v;
    s_sync();uint a=scratch[0],b=scratch[1],result=a<b?a:b;s_sync();return result;
}
S_INLINE uint s_prefix(__local uint *scratch,uint v,uint lane) {
    uint original=v,halfLane=lane&31u;
    for(uint shift=1u;shift<32u;shift<<=1u){
        uint source=halfLane>=shift?lane-shift:lane;
        uint other=__builtin_amdgcn_ds_bpermute(source*4u,v);
        if(halfLane>=shift)v+=other;
    }
    if(halfLane==31u)scratch[lane>>5]=v;
    s_sync();uint result=v-original+(lane>=32u?scratch[0]:0u);
    s_sync();return result;
}

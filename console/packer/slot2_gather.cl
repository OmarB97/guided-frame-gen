/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// Reads the game's motion and depth textures (never writes them) and writes one fixed-size record per tile
// for slot2_encode.cl. No interface (UI) data: the game offers no source for it that we have verified.
#define INLINE static inline __attribute__((always_inline))
// The picture of 960 x 540 in tiles of 8 x 8: 120 across and 68 rows, 8160 tiles. The last row (from tile 8040) has
// half the height. A full tile's record is 1413 bytes.
#define G_TILES 8160u
#define G_FULL_TILES 8040u
#define G_FULL_BYTES 1413u
#define FLOAT_ABS 0x7fffffffu    // a float's bits without its sign
#define FLOAT_INF 0x7f800000u    // from here up: infinite or not a number
// A motion value as the 12 high bits of its 16-bit float, rounded.
#define HALF12(value) (((half_bits(value)+8u)>>4)&4095u)
INLINE float2 motion_at(uint8 desc,uint2 xy) {
    float2 value;
    __asm__ volatile("image_load %0, %1, %2 dmask:0x3 dim:SQ_RSRC_IMG_2D\n\ts_waitcnt vmcnt(0)" : "=v"(value) : "v"(xy),"s"(desc) : "memory");
    return value;
}
INLINE float depth_at(uint8 desc,uint2 xy) {
    float value;
    __asm__ volatile("image_load %0, %1, %2 dmask:0x1 dim:SQ_RSRC_IMG_2D\n\ts_waitcnt vmcnt(0)" : "=v"(value) : "v"(xy),"s"(desc) : "memory");
    return value;
}
INLINE uint half_bits(float value) { return __builtin_bit_cast(ushort, __builtin_convertvector((float __attribute__((ext_vector_type(1)))){value}, half __attribute__((ext_vector_type(1))))[0]); }
INLINE uint depth_code(float value) {uint h=half_bits(value);return (h&0x4000u)?255u:((h+32u)>>6)&255u;}
INLINE float base_motion(float value) {
    ushort h=(ushort)HALF12(value);h=(ushort)(h<<4);
    return (float)__builtin_bit_cast(half,h);
}
INLINE void put16(__global uchar* out,uint at,uint value){out[at]=(uchar)value;out[at+1]=(uchar)(value>>8);}
#include "slot2_sync64.h"
#ifndef S2_STEP_SHIFT
#define S2_STEP_SHIFT 5
#endif
INLINE uint mix32(uint v){v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);}
__attribute__((reqd_work_group_size(8,8,1)))
__kernel void gather_tiles(__constant const uint8* descriptors,__global uchar* out,
                            __global uint* offsets,uint frameLo,uint frameHi) {
    __local uint scratch[64];
    uint tx=__builtin_amdgcn_workgroup_id_x(),ty=__builtin_amdgcn_workgroup_id_y();
    uint lx=__builtin_amdgcn_workitem_id_x(),ly=__builtin_amdgcn_workitem_id_y();
    uint lane=ly*8u+lx,tile=ty*120u+tx;
    if(tile>=G_TILES)return;
    uint cells=ty==67u?32u:64u;
    // All full tiles have 1413-byte records; the last row has 709-byte records.
    uint source=14u+(tile<G_FULL_TILES?tile*G_FULL_BYTES:G_FULL_TILES*G_FULL_BYTES+(tile-G_FULL_TILES)*709u);
    if(lane==0){offsets[tile]=source;put16(out,source,tile);put16(out,source+2u,cells*4u);}
    if(tile==0u&&lane==0u){out[0]='Q';out[1]='F';out[2]='4';out[3]='0';
        for(uint i=0;i<4;++i){out[4u+i]=(uchar)(frameLo>>(8u*i));out[8u+i]=(uchar)(frameHi>>(8u*i));}put16(out,12u,G_TILES);}
    uint bad=0,hashLo=0,hashHi=0;
    uint gx=tx*8u+lx,gy=ty*8u+ly;
    const uint sx=174763u,sy=174763u;
    uint baseY=gy==0u&&gx<352u?1u:gy;
    uint2 baseXY=(uint2)((gx*sx)>>16,(baseY*sy)>>16);
    uint8 mvDesc=descriptors[0],zDesc=descriptors[1];
    // Magnitude-relative precision: residual step 2^p/8 px, p from the tile's
    // largest anchor |motion| so that step <= |mv|max/256 (p=0 below 64 px).
    // Anchors are sites, so the step is never coarser than that rule.
    float2 anchor=(float2)(0.0f,0.0f);uint mag=0u;
    if(lane<cells){anchor=motion_at(mvDesc,baseXY);
        // Scalars first: clang's __builtin_bit_cast of a vector element .y returns element 0.
        float fx=anchor.x,fy=anchor.y;uint ax=__builtin_bit_cast(uint,fx)&FLOAT_ABS,ay=__builtin_bit_cast(uint,fy)&FLOAT_ABS;mag=ax>ay?ax:ay;}
    mag=~s_min(scratch,~mag,lane);
    int lg=(int)(mag>>23)-127-S2_STEP_SHIFT;
    uint step=lg<0?0u:lg>5?5u:(uint)lg;
    float scale=__builtin_bit_cast(float,(130u-step)<<23);
    if(lane==0u)out[source+4u]=(uchar)(step<<4);
    if(lane<cells){
        float2 base=(float2)(base_motion(anchor.x),base_motion(anchor.y));
        uint baseZ=depth_code(depth_at(zDesc,baseXY));
        uint word=(HALF12(anchor.x)<<20)|(HALF12(anchor.y)<<8)|baseZ;
#ifdef S2_TWO_PICKS
        // The cell's base word, for the coarse record of slot2_encode.cl: the last 256 bytes of the tile's 4096-byte
        // block. The blocks end where `offsets` begins.
        offsets[(int)(tile*1024u+960u+lane)-(int)(G_TILES*1024u)]=word;
#endif
        uint index=gy*960u+gx;
        hashLo=mix32(word^(index*0x9e3779b9u));
        hashHi=mix32(((word<<13)|(word>>19))^(index*0x85ebca6bu)^0xc2b2ae35u);
        for(uint site=0u;site<4u;++site){
            uint dx=(site==1u||site==2u),dy=(site==1u||site==3u);
            uint2 xy=(uint2)(((gx*2u+dx)*sx)>>17,((gy*2u+dy)*sy)>>17);
            float2 m=motion_at(mvDesc,xy),delta=(m-base)*scale;
            float ex=delta.x,ey=delta.y;   // scalars: see the bit_cast note above (as a vector element, y would never be checked)
            uint bx=__builtin_bit_cast(uint,ex)&FLOAT_ABS,by=__builtin_bit_cast(uint,ey)&FLOAT_ABS;
            bad|=bx>=FLOAT_INF||by>=FLOAT_INF;
            // RNE matches the shared reference quantizer; no saturation is accepted.
            int qx=(int)__builtin_elementwise_roundeven(delta.x);
            int qy=(int)__builtin_elementwise_roundeven(delta.y);
            bad|=qx < -32768||qx>32767||qy < -32768||qy>32767;
            uint at=site*cells+lane;
            put16(out,source+5u+at*2u,(uint)qx);
            put16(out,source+5u+cells*8u+at*2u,(uint)qy);
            if(site){int dz=(int)depth_code(depth_at(zDesc,xy))-(int)baseZ;
                put16(out,source+5u+cells*16u+((site-1u)*cells+lane)*2u,(uint)dz);}
        }
    }
    uint failed=s_sum(scratch,bad,lane);
    hashLo=s_xor(scratch,hashLo,lane);hashHi=s_xor(scratch,hashHi,lane);
    if(lane==0u){offsets[G_TILES+tile*2u]=hashLo;offsets[G_TILES+1u+tile*2u]=hashHi;}
    __builtin_amdgcn_fence(__ATOMIC_RELEASE,"workgroup");
    __builtin_amdgcn_fence(__ATOMIC_RELEASE,"workgroup");__asm__ volatile("s_waitcnt lgkmcnt(0)\n\ts_barrier\n\ts_waitcnt lgkmcnt(0)" ::: "memory");__builtin_amdgcn_fence(__ATOMIC_ACQUIRE,"workgroup");
    if(lane==0u&&failed)put16(out,source+2u,0u);
}

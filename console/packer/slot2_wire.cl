/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// One byte per gray pixel; the first 352 pixels retain a CRC-protected
// version-4 transport header and the full 256-level calibration ramp.
__attribute__((reqd_work_group_size(8,8,1)))
__kernel void write_wire(__constant const uint8* descriptor,
    __global const uint* packet,uint word0,uint word1,uint word2){
    uint x=__builtin_amdgcn_workgroup_id_x()*8u+__builtin_amdgcn_workitem_id_x();
    uint y=__builtin_amdgcn_workgroup_id_y()*8u+__builtin_amdgcn_workitem_id_y();
    if(x>=1920u||y>=1080u)return;
    uint byte=0u,index=y*1920u+x;
    if(y==0u&&x<96u){uint w=x<32u?word0:x<64u?word1:word2;byte=((w>>(31u-(x&31u)))&1u)*255u;}
    else if(y==0u&&x<352u)byte=x-96u;
    else{uint at=index-352u;byte=(packet[at/4u]>>((at&3u)*8u))&255u;}
    uint level=byte*4u;uint4 value=(uint4)(level,level,level,0u);uint2 xy=(uint2)(x,y);uint8 desc=descriptor[0];
    __asm__ volatile("image_store %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D" :: "v"(value),"v"(xy),"s"(desc):"memory");
}

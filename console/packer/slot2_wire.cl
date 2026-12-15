/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// One byte per gray pixel; the first 352 pixels retain a CRC-protected
// version-4 transport header and the full 256-level calibration ramp.
// The last 4,096 bytes behind the packet's room (W_PACKET is P_CAPACITY of ExtGuideSecondSlotPacketCore.h) are the
// camera: the four bytes "CAM1", then the 320 bytes the console's CPU put into this group's table page on this frame
// (../stub40/entry.c, M40_CAMERA_PAGE: the page + 0xc00, which is word 240 behind the descriptor this pass is
// given), then the same 320 bytes a second time, then zeros. They are read from the page, so they belong to this
// picture's group like its header. The camera has no checksum: a reader takes it only when both copies are equal.
#define W_PACKET 2069152u
#define W_CAMERA_MARK 0x314d4143u
#define W_CAMERA_WORD 240u
#define W_CAMERA_BYTES 320u
#define W_CAMERA_END 324u
#define W_CAMERA_END2 644u
__attribute__((reqd_work_group_size(8,8,1)))
__kernel void write_wire(__constant const uint8* descriptor,
    __global const uint* packet,uint word0,uint word1,uint word2){
    uint x=__builtin_amdgcn_workgroup_id_x()*8u+__builtin_amdgcn_workitem_id_x();
    uint y=__builtin_amdgcn_workgroup_id_y()*8u+__builtin_amdgcn_workitem_id_y();
    if(x>=1920u||y>=1080u)return;
    uint byte=0u,index=y*1920u+x;
    if(y==0u&&x<96u){uint w=x<32u?word0:x<64u?word1:word2;byte=((w>>(31u-(x&31u)))&1u)*255u;}
    else if(y==0u&&x<352u)byte=x-96u;
    else{uint at=index-352u;
        if(at<W_PACKET)byte=(packet[at/4u]>>((at&3u)*8u))&255u;
        else{uint c=at-W_PACKET,k=c<W_CAMERA_END?c:c-W_CAMERA_BYTES,w=c<4u?W_CAMERA_MARK:c<W_CAMERA_END2?((__constant const uint*)descriptor)[W_CAMERA_WORD-1u+k/4u]:0u;byte=(w>>((c&3u)*8u))&255u;}}
    uint level=byte*4u;uint4 value=(uint4)(level,level,level,0u);uint2 xy=(uint2)(x,y);uint8 desc=descriptor[0];
    __asm__ volatile("image_store %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D" :: "v"(value),"v"(xy),"s"(desc):"memory");
}

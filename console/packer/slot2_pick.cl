/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// The pieces pass for two pick pictures, compiled from C: the scene build's switch values 11 to 18
// (docs/data-format.md, byte 48 bit 2). One thread per pixel of the two 1920 x 1080 pick pictures, 8 x 8 a group.
//
// The arithmetic is that of pieces_pick2_cs.s (form word bit 1 set: two pictures; bit 0: colour form 1) on the four
// pixels of a 2 x 2 block of the game's 3840 x 2160 screen picture. What is new: where the game's HUD picture has a
// see-through value that is not 0, a pixel can first be replaced by the game's finished picture WITHOUT the HUD
// (floating point, through a fixed matrix and the PQ curve, 10 bits, without the floor of 0.00264 nits: the PC's
// rule 1 adds the floor itself). Every other pixel is the game's own, bit for bit.
//
// Form word bit 2 (switch values 15 to 18): colour form 2. A group is 2 x 2 pixels of a pick picture, which is four
// blocks of the game's picture. All four pixels of a group take the colour of ONE of its blocks and keep their own
// brightness: colour form 1's arithmetic, with that block's sum of four in place of the pixel's own block's.
// Which block: the one at the place in the group that the picture's pick has in its block. B picks pixel (c, r) of
// every block and carries the colour of block (c, r) of every group; A picks the opposite pixel and carries the
// opposite block. So A and B of two game frames in a row bring the colour of all four blocks. The pick is read from
// the weights word (bit 4 of bytes 1, 2 and 3: the sender's weights are 16 for one pixel and 0 for the others).
// Without bit 2 the program stores what it stored before the bit existed.
//
// desc: the page's descriptors, 32 bytes each: 0 the game's screen picture (whole numbers), 1 output B, 2 the three
//       words "weights", "form" and "frame" (not a descriptor), 3 output A, 4 the HUD picture, 5 the picture
//       without the HUD. "frame" is the group's frame counter, the value the sender also gives the scan.
// extras: the 32 words after the tile encoder's directory. Word 2 is this group's mode word: bit 4 = descriptors 4
//       and 5 are bound for this frame; bits 3, 4 and 5 together = pick pictures without the HUD are asked for.
//       Word 31 is the running total of the check below; the encoder of this build leaves it alone and the scan
//       passes it on in the header (bytes 56 to 59). Word 30 is the check's count of this frame alone: the encoder
//       clears it on every frame and the scan compares it with its limit.
// header: the packet header. Byte 48 bit 2 = "the pick pictures are without the HUD".
//
// The pass runs TWICE in a group, so that the console itself judges every frame by that frame's own count before
// the packet is written:
//   1. between the encode pass and the scan. The header is still the one of the group before and is not obeyed.
//      Pick pictures without the HUD whenever they are asked for (mode word bits 3, 4, 5); the check's count goes
//      to words 31 and 30. The scan then sets bit 2 only if the count of word 30 is within its limit (and the
//      frame is not "all interface").
//   2. after the last data pass. Nothing to do unless the pictures were asked without the HUD and the scan left
//      bit 2 clear: then both pictures are written again from the game's own pixels alone, the plain arithmetic,
//      no HUD or scene picture read, nothing counted. So the bit and the pictures agree when the group is shown.
// Which run it is: the scan stores the frame counter it is given in header bytes 8 to 11 and always writes header
// word 1 non-zero. A header with word 1 non-zero and this group's counter is this group's own: the second run.
//
// The check, on every pixel with HUD while the descriptors are bound, whether or not the pictures use it: what the PC
// makes of the replaced pixel with rule 1 (white 260 nits, exponent 0.66) against the game's own pixel. A pixel more
// than 4 codes off in any colour is counted. (The check lays the HUD over the scene in nits before it is rounded to
// its 10-bit code; the PC starts from the code. That is half a code at most.)
#define K_INLINE static inline __attribute__((always_inline))
#include "slot2_sync64.h"
#define K_WHITE 260.0f
#define K_EXPONENT 0.66f
#define K_LIMIT 4
#define K_TOTAL_WORD 31u
#define K_FRAME_WORD 30u
#define K_ASKED 56u
K_INLINE uint4 k_game(uint8 desc,uint2 xy) {
    uint4 value;
    __asm__ volatile("image_load %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D\n\ts_waitcnt vmcnt(0)" : "=v"(value) : "v"(xy),"s"(desc) : "memory");
    return value;
}
K_INLINE float4 k_hud(uint8 desc,uint2 xy) {
    float4 value;
    __asm__ volatile("image_load %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D\n\ts_waitcnt vmcnt(0)" : "=v"(value) : "v"(xy),"s"(desc) : "memory");
    return value;
}
K_INLINE float4 k_scene(uint8 desc,uint2 xy) {
    float4 value;
    __asm__ volatile("image_load %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D\n\ts_waitcnt vmcnt(0)" : "=v"(value) : "v"(xy),"s"(desc) : "memory");
    return value;
}
// B is stored first. The wait after it is the one pieces_pick2_cs.s has: the descriptor's registers may be loaded
// again only after the store has taken them (the compiler cannot see into this line and adds no wait of its own).
K_INLINE void k_put_b(uint8 desc,uint2 xy,uint4 value) {
    __asm__ volatile("image_store %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D\n\ts_waitcnt_depctr depctr_vm_vsrc(0)" :: "v"(value),"v"(xy),"s"(desc):"memory");
}
// A is stored last. With the two pictures bound, a branch and then the group sum follow, and the sum uses the
// shared-memory instructions (ds_bpermute, ds_write, ds_read). On this GPU family a picture or memory instruction, a
// branch and such an instruction may not follow one another without "s_waitcnt_vscnt null, 0x0" in between; the
// compiler adds that wait itself wherever it sees the three, and here it cannot see the store. So the line has it.
// The three picture reads above need none of their own: nothing of the shared-memory kind runs before them, and
// every way from them to the sum goes through this wait.
K_INLINE void k_put_a(uint8 desc,uint2 xy,uint4 value) {
    __asm__ volatile("image_store %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D\n\ts_waitcnt_vscnt null, 0x0" :: "v"(value),"v"(xy),"s"(desc):"memory");
}
K_INLINE float k_pq(float nits) {
    float y=__builtin_powf(__builtin_fmaxf(nits,0.0f)*(1.0f/10000.0f),0.1593017578125f);
    return __builtin_powf((0.8359375f+18.8515625f*y)/(1.0f+18.6875f*y),78.84375f)*1023.0f;
}
K_INLINE uint k_code(float v) { return (uint)(__builtin_fminf(v,1023.0f)+0.5f); }
K_INLINE uint k_off(float code,uint game) {
    int d=(int)k_code(code)-(int)game;
    return (uint)((d<-K_LIMIT)|(d>K_LIMIT));
}
// One output pixel from a sum of four and from 8 + the weighted sum (weights in sixteenths). sum: the pixel's own
// block's, or with colour form 2 that of the group's block this picture carries; the pixel then has that block's
// mean colour, moved to the brightness of its own mix.
K_INLINE uint4 k_out(uint4 sum,uint4 m8,uint form) {
    uint4 mix=m8>>4u;
    if(form&5u){
        int eR=(int)m8.x-4*(int)sum.x,eG=(int)m8.y-4*(int)sum.y,eB=(int)m8.z-4*(int)sum.z,D=4304*eR+11108*eG+972*eB;
        uint r=((sum.x<<16)+(uint)D)>>18,g=((sum.y<<16)+(uint)D)>>18,b=((sum.z<<16)+(uint)D)>>18;
        if((r|g|b)<1024u){mix.x=r;mix.y=g;mix.z=b;}
    }
    mix.w=0u;
    return mix;
}
__attribute__((reqd_work_group_size(8,8,1)))
__kernel void pick_scene(__constant const uint8 *desc,__global uint *extras,__global const uint *header) {
    __local uint scratch[64];
    __constant const uint *words=(__constant const uint *)desc;
    uint lx=__builtin_amdgcn_workitem_id_x(),ly=__builtin_amdgcn_workitem_id_y(),lane=ly*8u+lx;
    uint x=__builtin_amdgcn_workgroup_id_x()*8u+lx,y=__builtin_amdgcn_workgroup_id_y()*8u+ly,bad=0u;
    uint mode=extras[2],asked=(mode&K_ASKED)==K_ASKED,second=(header[1]!=0u)&(header[2]==words[18]);
    // The second run: every thread returns at once unless the pictures were made without the HUD and the scan did
    // not set the bit; then the pass goes on as "not bound".
    if(second&&(!asked||((header[12]>>2)&1u)))return;
    uint weights=words[16],form=words[17],bound=second?0u:(mode>>4)&1u,use=asked;
    uint4 sum=(uint4)(0u,0u,0u,0u),ma=(uint4)(8u,8u,8u,0u),mb=ma;
    for(uint i=0u;i<4u;++i){
        uint2 at=(uint2)(x*2u+(i&1u),y*2u+(i>>1));
        uint4 p=k_game(desc[0],at);
        p.w=0u;
        if(bound){
            float4 h=k_hud(desc[4],at);
            if(h.w!=0.0f){
                // One copy of each power in the program: the values go round a ring of registers. First the HUD's
                // three colours to the power 2.2 and its see-through value to the exponent; then the PQ curve on six
                // values: the scene in nits (the pick) and the scene with the HUD laid over it by rule 1 (the check).
                float4 s=k_scene(desc[5],at),c=h;
                for(uint j=0u;j<4u;++j)c=(float4)(c.y,c.z,c.w,__builtin_powf(c.x,j==3u?K_EXPONENT:2.2f));
                float through=1.0f-c.w;
                float4 n=(float4)(__builtin_fmaxf(0.6698f*s.x-0.0127f*s.y-0.0040f*s.z,0.0f),
                                  __builtin_fmaxf(-0.0014f*s.x+0.6565f*s.y-0.0020f*s.z,0.0f),
                                  __builtin_fmaxf(-0.0028f*s.x-0.0166f*s.y+0.6688f*s.z,0.0f),0.0f);
                float4 l=(float4)(n.x*through+K_WHITE*(0.6274f*c.x+0.3293f*c.y+0.0433f*c.z)+0.00264f,
                                  n.y*through+K_WHITE*(0.0691f*c.x+0.9195f*c.y+0.0114f*c.z)+0.00264f,
                                  n.z*through+K_WHITE*(0.0164f*c.x+0.0880f*c.y+0.8956f*c.z)+0.00264f,0.0f);
                for(uint j=0u;j<6u;++j){float r=k_pq(n.x);n=(float4)(n.y,n.z,l.x,0.0f);l=(float4)(l.y,l.z,r,0.0f);}
                uint4 q=(uint4)(k_code(n.x),k_code(n.y),k_code(n.z),0u);
                bad+=k_off(l.x,p.x)|k_off(l.y,p.y)|k_off(l.z,p.z);
                if(use)p=q;
            }
        }
        uint wa=(weights>>(8u*i))&255u,wb=(weights>>(8u*(3u-i)))&255u;
        sum+=p;ma+=p*wa;mb+=p*wb;
    }
    uint4 sa=sum,sb=sum;
    if(form&4u){
        // Colour form 2. The four threads of a group of 2 x 2 are the lanes base, base + 1, base + 8 and base + 9,
        // always in one half of the 64: the permute can read the sum of the block the picture carries from the
        // thread that has it, with no memory and no barrier. The first wait: picture reads and a branch come before
        // these shared-memory instructions, and the compiler cannot see the reads (see k_put_a). The second: a
        // branch and B's store come after them, and the compiler cannot see the store. It is given the six values
        // so that it cannot be placed before any of the permutes.
        uint off=(((weights>>12)|(weights>>28))&1u)+(((weights>>20)|(weights>>28))&1u)*8u;
        uint base=lane&54u,lb=(base+off)*4u,la=(base+9u-off)*4u;
        __asm__ volatile("s_waitcnt_vscnt null, 0x0" ::: "memory");
        uint ar=__builtin_amdgcn_ds_bpermute(la,sum.x),ag=__builtin_amdgcn_ds_bpermute(la,sum.y),ab=__builtin_amdgcn_ds_bpermute(la,sum.z);
        uint br=__builtin_amdgcn_ds_bpermute(lb,sum.x),bg=__builtin_amdgcn_ds_bpermute(lb,sum.y),bb=__builtin_amdgcn_ds_bpermute(lb,sum.z);
        __asm__ volatile("s_waitcnt_vscnt null, 0x0" :: "v"(ar),"v"(ag),"v"(ab),"v"(br),"v"(bg),"v"(bb):"memory");
        sa=(uint4)(ar,ag,ab,0u);sb=(uint4)(br,bg,bb,0u);
    }
#if GFG_GROUP >= 3
    // One image per frame. A retains the same phase as the first 120 Hz pick.
    k_put_a(desc[3],(uint2)(x,y),k_out(sa,mb,form));
#if GFG_GROUP == 4
    // 1920 x 840 partner samples exactly fill the lower and right margins.
    if(y>=120u && y<960u){
        uint2 dst=y<480u?(uint2)(x,y+960u):(uint2)(1920u+x%640u,y-480u+(x/640u)*480u);
        k_put_b(desc[1],dst,k_out(sb,ma,form));
    }
#endif
#else
    k_put_b(desc[1],(uint2)(x,y),k_out(sb,ma,form));
    k_put_a(desc[3],(uint2)(x,y),k_out(sa,mb,form));
#endif
    if(bound){
        bad=s_sum(scratch,bad,lane);
        if(lane==0u&&bad){__atomic_fetch_add(extras+K_TOTAL_WORD,bad,__ATOMIC_RELAXED);__atomic_fetch_add(extras+K_FRAME_WORD,bad,__ATOMIC_RELAXED);}
    }
}

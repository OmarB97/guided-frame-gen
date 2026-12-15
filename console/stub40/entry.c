/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
/* 40 fps sender for 120 Hz output: two data pictures after every game frame.
 * It uses the same game imports and the same flip call as the 60 Hz stub.
 * The data pictures are queued before the game's own flip, in two picture
 * banks. GPU memory stays owned until the game exits. No kernel calls and no
 * file IO. */
#include <stddef.h>
#include <stdint.h>
#define M40_DATA_FIRST 1 /* the data pictures go before the game's picture; before the includes: profile.h checks the header's lead field by it */
/* The 40 fps sender. On the switch values 7 and up it sends two pick pictures per game frame; for the values 9
 * and 10 the game's HUD picture is one more input of the encode pass, whose packet then carries HUD records
 * (docs/data-format.md). The program bundle is packed with LZMA; the code lies in five places (stub.ld). */
/* The scene part (the lines that name M40_SCENE): on top of the HUD records, and for the switch
 * values 11 to 18 its own pieces pass (../packer/slot2_pick.cl), which can make the pick pictures without the HUD
 * (docs/data-format.md, byte 48 bit 2) and runs twice in a group, before the scan and after the last data pass,
 * so the console itself decides that for every frame. Search for M40_SCENE; for the values 0 to 10 it does what the build with
 * HUD records does. */
/* A separate 30 fps binary for each wire format. The existing 40 fps path is group 1. */
#ifndef GFG_GROUP
#define GFG_GROUP 1
#endif
#define GFG_60 (GFG_GROUP>=3)
#define GFG_RATE (GFG_GROUP==1?3:GFG_GROUP==2?4:2)
#define GFG_WIDTH (GFG_GROUP==4?2560:1920)
#define GFG_HEIGHT (GFG_GROUP==4?1440:1080)
_Static_assert(GFG_GROUP>=1&&GFG_GROUP<=4,"unknown capture format");
#define M40_SCENE 1   /* fixed; the pass loop of group40 and the host test still read it */
#include "../stub/setup.c"
#include "../stub/bind.c"
#include "../stub/dcb.c"
#include "../packer/out/slot2_blob.h"   /* the GPU programs, packed with LZMA */
#include "../packer/slot2_unlzma.h"
#ifdef M40_HOST
static const MdApi*m40_host_api;   /* the host test's function table, copied into the runtime block by setup */
#endif
void *memset(void *dst,int value,size_t n){volatile uint8_t*p=dst;for(size_t i=0;i<n;++i)p[i]=(uint8_t)value;return dst;}
extern void md_hook(void);
#define M40_PROBE_PASSES 0   /* fixed; one fenced block behind group40's passes still reads it */
/* Pieces picture. On every hooked game flip that sends a data group, one more
 * pass writes a 1920 x 1080 picture of our own from the game's 3840 x 2160
 * screen picture, and the game's flip shows that picture in place of its own,
 * with the game's own mode and argument. A switch byte says how, while the game
 * runs; 0 is off. Every frame that sends no data group shows the game's own
 * picture untouched.
 * Switch values 1 to 6: one picture, each pixel mixed from the 2 x 2 block under
 * it with a table of weights (one row per frame counter and 3); the table number
 * is in the switch byte, and three bits in the base picture's header tell the PC
 * which table made the picture that follows.
 * Switch values 7 and 8: two pick pictures for each game frame: the group is one
 * data picture (header version 5, the base samples inside its packet), then pick
 * picture A, then pick picture B, made by one pass from the same game picture. A
 * takes the place of the base picture, so the pictures held stay the same six.
 * Pick position for frame counter c: A = {0, 1, 3, 2}[c & 3], B = 3 - A.
 * The system function table, the pool records and the setup diary (520 bytes)
 * live in the runtime block and not in the state: the programs need the state's
 * room. The pass packets lie in the code pool and not in that block, which is
 * taken from the game's heap. A failed setup keeps the block, so that the diary
 * can still be read. */
#define M40_PIECES 3   /* fixed; the pass loop of group40 and the state's layout printer still read it */
#define M40_PIECE_BANKS 2   /* our pictures of the game picture, used in turn like the data banks */
_Static_assert(M40_PIECE_BANKS>=2&&M40_PIECE_BANKS<=4,"pieces pictures");
/* Picture banks and the order of the flips. The passes and both data flips are
 * queued BEFORE the game's own flip, so the screen shows base N, detail N,
 * picture N. The game draws frame N into its screen buffer only after picture
 * N-2 has left the screen; base N-2 and detail N-2 were shown before picture
 * N-2, so they left the screen earlier still. A group then never writes a
 * picture that is on screen or queued, with two banks and no extra memory.
 * The data belongs to the picture that follows it. */
#define M40_BANKS 2
_Static_assert(M40_BANKS>=2&&M40_BANKS<=7,"buffer indices 2..15");
/* Table pages. The hook writes a group's table page when the game RECORDS the
 * frame; the GPU reads it when it runs the group's passes, which can be a
 * couple of frames later. With one page per picture bank, the hook of frame
 * N+2 could rewrite the page that the passes of group N have not read yet:
 * they would take the counter and the two game descriptors of N+2. So there
 * are three pages per picture bank: page = group mod M40_TABLES, pictures =
 * group mod M40_BANKS, and a page comes round again only after M40_TABLES-1
 * other groups. A page costs 4 KiB of the table pool and one set of pass
 * packets; it needs no picture memory. */
#define M40_PAGE_BYTES 0x1000u
/* Pages: at least three per data bank, and a whole number of rotations of both the data banks and our pictures, so a
 * page always names the same data bank and the same picture of ours (the pages in turn follow the group count). */
enum {M40_PIECE_N=M40_PIECE_BANKS?M40_PIECE_BANKS:1,
      M40_GCD=M40_BANKS==M40_PIECE_N?M40_BANKS:((M40_BANKS%2==0&&M40_PIECE_N%2==0)?2:1),
      M40_LCM=M40_BANKS*M40_PIECE_N/M40_GCD,M40_TABLES=(3*M40_BANKS+M40_LCM-1)/M40_LCM*M40_LCM};
_Static_assert(M40_TABLES%M40_BANKS==0,"a table page fixes its data bank");
_Static_assert(M40_TABLES*M40_PAGE_BYTES<=MD_POOL_SIZE,"the table pool holds every page");
enum {M40_DATA_PASSES=7,M40_PROGRAMS=M40_DATA_PASSES+2,M40_PICTURES=2*M40_BANKS+(GFG_60?0:M40_PIECE_BANKS)};
_Static_assert(2+M40_PICTURES<=16,"buffer indices 2..15");
/* Our picture takes the place of the game's flip, which data-first order
 * leaves as the last flip of the hooked call. A page names one pieces picture. */
_Static_assert(M40_TABLES%M40_PIECE_BANKS==0,"a table page fixes its pieces picture");
/* The switch byte, just below the setup and run switches. The game's screen
 * buffers: the list the game registered them from (32-byte entries, address
 * first) and the size it registered them with. Read only. */
enum {M40_PIECES_OFF=0xe7c7ffd,M40_SCREENS_OFF=0xe3bee20,M40_SCREEN_W_OFF=0xe7bba84,M40_SCREEN_H_OFF=0xe7bba88,
      M40_SOURCE_W=3840,M40_SOURCE_H=2160,M40_PIECES_ARGS=0xa00};
/* The game's copy of the main picture's camera (read only), where its first bytes go in a table page, and how many:
 * world, view, projection and camera matrices, 64 bytes each, then 64 bytes more. The wire pass reads them through
 * its descriptor pointer, which is the page + 0x840 (../packer/slot2_wire.cl, W_CAMERA_WORD). */
enum {M40_CAMERA_OFF=0xdcca1d0,M40_CAMERA_PAGE=0xc00,M40_CAMERA_BYTES=0x140};
_Static_assert(M40_CAMERA_PAGE>=0xb18&&M40_CAMERA_PAGE+M40_CAMERA_BYTES<=M40_PAGE_BYTES&&(M40_CAMERA_PAGE-0x840)%4==0,"the camera lies behind the pass arguments in its page");
/* Word 2 of the descriptor of a 3840 x 2160 picture: its size. */
#define M40_SOURCE_SIZE_WORD (((M40_SOURCE_W-1u)>>2)|((M40_SOURCE_H-1u)<<14))
/* The data pictures and our pictures are 1920 x 1080. The data passes work on half of that each way, 960 x 540, in
 * tiles of 8 x 8, and so run over 960 x 544: 68 rows of tiles, the last one half used. */
enum {M40_W=1920,M40_H=1080,M40_HALF_W=960,M40_HALF_H=540,M40_TILED_H=544};
/* Where the game keeps the pictures the sender reads, each found by game_desc on every frame: motion, depth, the
 * HUD picture and the finished picture without the HUD. */
enum {M40_MV_SLOT=0xd6fabe0,M40_Z_SLOT=0xbf1a428,M40_HUD_SLOT=0xbf1a5c0,M40_SCENE_SLOT=0xbf1a620};
/* Why a frame with the switch on showed the game's own picture (pieces_reason). */
enum {M40_PIECES_INDEX=1,M40_PIECES_SIZE=2,M40_PIECES_ADDRESS=3,M40_PIECES_VALUE=4,M40_PIECES_QUEUE=5,M40_PIECES_SAFE=6};
/* The flip queue. With our picture shown, the game's own screen buffers never go on screen, so the game no longer
 * waits for them and can queue flips faster than the screen shows them, until the video library refuses one.
 * Before a group with ours, the queue is read: flips still waiting for the GPU plus flips waiting for the screen.
 * With M40_QUEUE_LIMIT or more: no data on this frame and the game's own picture; the hook does not wait for room
 * (M40_QUEUE_WAIT_MS is 0). Below the limit the group is sent, and the GPU itself waits until the picture the group
 * rewrites has left the screen and the queue (wait_safe in group40), so two banks are enough. A refused flip holds
 * data off for 40 hooked flips (about 1 s) and then tries again; only 5 refused in a row stop data until the game
 * restarts (status 13).
 * Command room: a frame whose whole group does not fit the game's command buffer sends no data and shows the game's
 * own picture; the next frame tries again. 40 such frames in a row (about 1 s, with no frame that had room between
 * them) stop data until the game restarts (status 22). */
#define M40_QUEUE_LIMIT 12   /* flips waiting at which no data group is sent on this frame */
_Static_assert(M40_QUEUE_LIMIT>=1&&M40_QUEUE_LIMIT<=64,"queue limit");
#define M40_QUEUE_WAIT_MS 0   /* 1 ms sleeps to wait for room in a full queue: none, the frame is skipped at once */
enum {M40_REFUSE_HOLD=40,M40_REFUSE_LATCH=5,M40_ROOM_LATCH=40};
/* Hooked frames without a data group before the pictures are unregistered. The
 * hook records a frame up to two frames before the GPU runs it, and a flip is
 * shown up to five refreshes after the GPU queued it, so two frames (the wait
 * for giving the interval back) is too short: a data picture could still be
 * queued or on screen. Eight is the figure the 60 Hz stub uses. */
enum {M40_DRAIN_FRAMES=8};
enum {M40_NEW=0,M40_READY=1,M40_STOPPED=3,M40_FAILED=4,M40_MAGIC=0x3444564d,
      M40_CODE_OFF=0x1200,   /* behind nine program headers of 512 bytes */
      M40_QF_BYTES=11445614,M40_BLOCK_BYTES=33456128,
      M40_STORAGE0_BYTES=33554432,M40_PACKET_OFFSET=11445760,
      M40_SHIFT_OFFSET=M40_PACKET_OFFSET+2073344,M40_STORAGE1_BYTES=13631488,
      M40_STATE_OFF=0xe7c54e8,M40_STATE_ROOM=11032,M40_SETUP_OFF=0xe7c7ffe,M40_RUN_OFF=0xe7c7fff};
/* Sizes in bytes: a pass packet; the game's program header, and the room each program's copy of it has at the start
 * of the code pool; the pieces in which a cheat file writes the state (PIECE in ../cheat-file/build_cheat_file.py).
 * A frame of 40 fps in microseconds. */
enum {M40_PACKET_BYTES=148,M40_HEADER_BYTES=304,M40_HEADER_ROOM=512,M40_WRITE_BYTES=120,M40_FRAME_US=GFG_GROUP==1?25000:33333};
/* The buffer index of a page's picture of ours: behind the game's two and the data pictures. */
#define M40_OURS_INDEX(page) (GFG_60?2u+2u*((page)%M40_BANKS):2u+2u*M40_BANKS+(page)%M40_PIECE_BANKS)
typedef struct MdVideoBuffer{void*data,*metadata,*r0,*r1;} MdVideoBuffer;
typedef struct{uint8_t bytes[80];} MdVideoAttribute;
typedef struct{
    void(*set_attr)(MdVideoAttribute*,uint64_t,uint32_t,uint32_t,uint32_t,uint64_t,uint32_t,uint64_t);
    int(*register_buffers)(int32_t,int32_t,int32_t,MdVideoBuffer*,int32_t,MdVideoAttribute*,int32_t,void*);
    int(*unregister_buffers)(int32_t,int32_t);
    uint32_t*(*flip)(void*,uint32_t,uint32_t,uint32_t,int64_t);void(*dirty)(void*);
    int(*flip_status)(int32_t,void*);int(*sleep_us)(uint32_t);uint64_t(*tsc)(void);
    /* The game's own pacing of the GPU to the screen: queues a wait until a screen buffer is neither on screen nor
     * waiting to be (the game queues it for its own buffer before drawing into it, exe+0x22f2f). */
    uint32_t*(*wait_safe)(void*,uint32_t,uint32_t);
} MdVideoApi;
typedef struct{
    uintptr_t base;void*ctx,*dcb;uint32_t handle,mode,expected_handle,screen_count,cadence;
    uint8_t second_output,hdr_format,setup_request,run_request;uint8_t*rate;const uint8_t*source_header;
    uint8_t hz120;uint64_t now;
    uint8_t pieces_request;uint32_t screen_w,screen_h;const struct MdVideoBuffer*screens;
#if GFG_GROUP != 1
    uint8_t group_request;
#endif
} MdFrame;
typedef struct {uint32_t offset,size,resource,lds_bytes;} M40Program;
typedef struct{
    MdPool extra[M40_PICTURES-1],storage[2];MdScatter extra_sc[M40_PICTURES-1],storage_sc[2];
    MdVideoBuffer images[M40_PICTURES];MdVideoAttribute attr;void*shaders[M40_PROGRAMS];
    /* The pass packets live in the code pool, behind the programs, and not in this block: the block is taken from
     * the game's heap and must not grow by what else lies in it (below). */
    uint8_t(*packets)[M40_PROGRAMS][M40_PACKET_BYTES];
    uint8_t register_attempted,registered,shader_created,stop;
    MdApi api;MdSetup setup;MdDiag diag;MdScatter base_sc;
    /* The checked copy of the game's program header: the state has no room for it. Read in 64-bit words. */
    _Alignas(8) uint8_t header[M40_HEADER_BYTES];
} M40Runtime;
typedef struct{
    uint8_t phase,status,rate_stock,rate_owned,rate_valid,rate_previous,output_stop,reserved;
    uint32_t frames,groups,flips,since_flip,dispatches,descriptor_skips,mode_skips;
    int32_t register_rc,unregister_rc;uint32_t reg_handle;
    uint64_t output_limit_ticks,max_ticks;
    M40Runtime*runtime;
    uint8_t game_owned,slow_groups,slow_trips;
    uint16_t slow_hold,slow_clear;
    uint64_t group_ticks;
    /* flip_index: the buffer the hooked flip shows. hook_order sets it to the game's index; a group that queued
     * the pieces pass sets it to our picture. The counters and the last source address are for reading back. */
    uint32_t flip_index,pieces_flips,pieces_refused;uint8_t pieces_reason;uint64_t pieces_source;
    /* The flip queue: the parts of the last reading (GPU, screen), the total before the last group with ours and the
     * largest such total, the parts read right after the last refused flip (0xff: not readable then), refusals in a
     * row, and why the queue could not be read (bit 0: the call failed, its code in queue_rc; bit 1: figures out of
     * range; bit 2: the call wrote past 64 bytes, for information only). Counts: refused flips, groups that waited,
     * frames with no data after the wait, frames with no data for want of command room. */
    uint8_t queue_gc,queue_pending,queue_last,queue_max,refused_gc,refused_pending,refused_run,queue_fail;
    uint32_t refusals,brake_waits,brake_skips,room_skips;int32_t queue_rc;
    /* The frame counter of the hooked flip on which the switch byte was last seen to go from 0 to not 0 or back, and
     * which way (1 on). A capture tells the pictures after it (their data carries the counter) from those before. */
    uint32_t switch_frame;uint8_t switch_on;
    /* Flips waiting before any wait, over the whole run: how many groups with ours read each total (0..14, 15 = 15 or
     * more; each count stops at 65535), and the GPU and screen parts of the largest and of the last such reading. */
    uint8_t max_gc,max_pending,pre_gc,pre_pending;uint16_t queue_hist[16];
    /* Frames in a row with no data for want of command room; a frame that had room clears it. */
    uint8_t room_run;
} M40Dynamic;
typedef struct{
    M40Dynamic d;uint8_t padding[M40_WRITE_BYTES-sizeof(M40Dynamic)%M40_WRITE_BYTES];
    uint32_t magic,build_id,meta_crc;M40Program programs[M40_PROGRAMS];
    /* Weights of the pieces pass, [table][frame counter and 3]: one byte for each pixel of the 2 x 2 block, in the
     * order (0,0), (1,0), (0,1), (1,1) from the low byte up. A row adds up to 16. Tables: 0 average, 1 picks, 2 soft. */
    uint32_t weights[3][4];
    uint8_t packet[M40_PACKET_BYTES],pre[32],post[40],blob[S2_BLOB_BYTES];
    MdProfile profile;
} MdState;
/* Where the function table, the pool records and the setup diary are. */
#define M40_SYS(d) ((d)->runtime)
#define M40_HEADER(d) ((d)->runtime->header)
_Static_assert(M40_STATE_OFF+sizeof(MdState)<=M40_PIECES_OFF,"the state ends below the pieces switch");
_Static_assert(sizeof(MdState)<=M40_STATE_ROOM,"state cave capacity");
_Static_assert(offsetof(MdState,magic)%M40_WRITE_BYTES==0,"reapplied metadata must not share dynamic chunks");
_Static_assert(offsetof(MdState,profile)+sizeof(MdProfile)==sizeof(MdState),"profile last");
_Static_assert(M40_PROGRAMS*M40_HEADER_ROOM<=M40_CODE_OFF,"program headers end where the programs begin");
enum {M40_PACKETS_OFF=0x8000};   /* in the code pool: program headers, the programs, then the pass packets */
_Static_assert(M40_CODE_OFF+S2_RAW_BYTES<=M40_PACKETS_OFF&&M40_PACKETS_OFF+M40_TABLES*M40_PROGRAMS*M40_PACKET_BYTES<=MD_POOL_SIZE,"the pass packets fit the code pool behind the programs");
/* The program bundle is packed with LZMA. The
 * unpacker's tables (S2_LZ_PROBS 16-bit words, 9,838 bytes) lie in the code pool behind the pass packets; they are
 * used once, during setup, and cleared again: nothing of them stays in the pool. */
enum {M40_WORK_OFF=0xa000};
_Static_assert(M40_PACKETS_OFF+M40_TABLES*M40_PROGRAMS*M40_PACKET_BYTES<=M40_WORK_OFF&&M40_WORK_OFF+S2_LZ_PROBS*2u<=MD_POOL_SIZE,"the unpacker's tables fit the code pool behind the pass packets");
_Static_assert(M40_SHIFT_OFFSET+2048<=M40_STORAGE1_BYTES,"aux pool bounds");
_Static_assert(M40_BLOCK_BYTES+8160*12<=M40_STORAGE0_BYTES,"offset/hash tail bounds");
static uint32_t word(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
#define M40_EVENT 0xc0004600u   /* the first word of an event packet; one word follows */
static int sync_ok(const MdState*s){
    if(word(s->pre)!=0xc0065800u||word(s->pre+4)||word(s->pre+8)!=UINT32_MAX||
       word(s->pre+12)!=0x00ffffffu||word(s->pre+16)||word(s->pre+20)||
       word(s->pre+24)!=0x19u||word(s->pre+28)!=0x2c380u||
       word(s->post)!=M40_EVENT||word(s->post+4)!=0x407u)return 0;
    for(unsigned i=0;i<32;++i)if(s->post[8+i]!=s->pre[i])return 0;
    return 1;
}
/* The profile's number ranges (md_profile_validate) are checked where the state is built and not here, to save code.
 * build.py's host test runs that very function on the block it packs, the cheat file builder checks the block
 * once more, and the block lies under the state's checksum, which setup40 has compared before this is called.
 * What stays here is what tells this code's profile from another kind with every checksum right: the block's
 * mark and size, the 120 Hz family and stage, no six-bit form (the bundle's base program has none), and a
 * picture size setup can ask the game's heap for. */
static int profile_refused(const MdProfile*p){
    return p->magic!=MD_PROFILE_MAGIC||p->size!=sizeof(*p)||p->reserved!=MD_BUILD_STAGE+1||
           (p->flags&(MD_120HZ|MD_SIX_BIT))!=MD_120HZ||!p->image_bytes||(p->image_bytes&0xffffu)||p->image_bytes>MD_IMAGE_MAX;
}
static void put64(uint8_t*p,uint64_t v){put32(p,(uint32_t)v);put32(p+4,(uint32_t)(v>>32));}
#if GFG_GROUP != 1 && !defined(M40_HOST)
/* The 30 fps targets have no legacy table headers. Use their free CRC space. */
__attribute__((section(".text.crc8n")))
#endif
static int restore_relative(uint8_t*dst,unsigned off,uintptr_t source){
    uint64_t v=dcb_u64(dst,off);if(v<0x1000)return 1;
    uint64_t at=(uint64_t)source+off;if(v<at||v-at>=0x1000)return 0;dcb_put_u64(dst,off,v-at);return 1;}
static int source_header(uint8_t*dst,const uint8_t*source){
    if(!source)return 0;copy_bytes(dst,source,M40_HEADER_BYTES);
    if(!restore_relative(dst,8,(uintptr_t)source)||!restore_relative(dst,0x20,(uintptr_t)source)||!restore_relative(dst,0x28,(uintptr_t)source))return 0;
    for(unsigned at=0xe0;at<=0x100;at+=8)if(!restore_relative(dst,at,(uintptr_t)source))return 0;
    uint64_t program=dcb_u64(dst,0x10);uint32_t gpu=word(dst+0x94);
    if(program||gpu){if(!program||(program&255u)||program>>8!=gpu)return 0;put64(dst+0x10,0);put32(dst+0x94,0);}
    return md_crc32(dst,M40_HEADER_BYTES)==0xcb990eecu;
}
/* What a hooked frame says. 0: the video output is not the one this code works with; data ends until the game
 * restarts. 1: the output is right, but the game's frame time is not that of 40 or 30 frames a second, so another
 * patch is changing the frame rate just now (an fps unlocker that runs the pause menu at 120, say); data waits
 * until the frame time is back. 2: good. */
static int frame_state(const MdState*s,const MdFrame*f){const MdProfile*p=&s->profile;
    if(!(f->hz120&&f->handle&&f->handle==f->expected_handle&&f->screen_count==2&&f->second_output!=1
        &&f->hdr_format==0x18&&p->data_count==2))return 0;
    return 1+(f->cadence==M40_FRAME_US||(GFG_GROUP==1&&f->cadence==33333));}
static int frame_ok(const MdState*s,const MdFrame*f){return frame_state(s,f)==2;}
static uint8_t crc8n(uint32_t a,uint32_t b,uint32_t c,unsigned n){
    uint32_t w[3]={a,b,c};uint8_t crc=0;for(unsigned i=0;i<n;++i){uint8_t v=(uint8_t)(w[i/4]>>(24-8*(i%4)));
        for(unsigned bit=0;bit<8;++bit){uint8_t top=(uint8_t)((crc>>7)^((v>>(7-bit))&1u));crc=(uint8_t)(crc<<1);if(top)crc^=7;}}return crc;}
static uint8_t crc8(uint32_t a,uint32_t b,uint32_t c){return crc8n(a,b,c,11);}
static uint32_t matrix_times(const uint32_t*m,uint32_t v){uint32_t out=0;for(unsigned i=0;v;++i,v>>=1)if(v&1u)out^=m[i];return out;}
static void shift_table(uint32_t*table){
    uint32_t prior[32],next[32];for(unsigned b=0;b<32;++b){uint32_t c=1u<<b;for(unsigned i=0;i<8;++i)c=(c>>1)^((c&1u)?0x82f63b78u:0);prior[b]=c;}
    for(unsigned k=0;k<16;++k){for(unsigned b=0;b<32;++b)table[k*32+b]=prior[b];
        for(unsigned b=0;b<32;++b)next[b]=matrix_times(prior,prior[b]);for(unsigned b=0;b<32;++b)prior[b]=next[b];}}
/* Setup failure before registration releases independent allocations. Shader
 * code backing is retained once an opaque shader was created. A registration
 * attempt may retain images even on failure: hold everything until exit. */
static void setup_fail(MdState*s,uint8_t status){
    M40Dynamic*d=&s->d;M40Runtime*r=d->runtime;d->status=status;d->phase=M40_FAILED;
    /* Every call comes after the runtime block exists; the block stays (it holds the diary). */
    if(r->register_attempted)return;
    for(unsigned i=0;i<M40_PICTURES-1;++i)image_scatter_destroy(&r->extra[i],&r->api,&r->diag,&r->extra_sc[i]);
    for(unsigned i=0;i<2;++i)image_scatter_destroy(&r->storage[i],&r->api,&r->diag,&r->storage_sc[i]);
    image_scatter_destroy(&r->setup.image,&r->api,&r->diag,&r->base_sc);
    (void)pool_destroy(&r->setup.table,&r->api,&r->diag,1);
    if(!r->shader_created)(void)pool_destroy(&r->setup.code,&r->api,&r->diag,2);
}
static int bind_packet(MdState*s,unsigned page,unsigned id,uintptr_t args,unsigned width,unsigned height){
    M40Dynamic*d=&s->d;M40Program*p=&s->programs[id];uint8_t*packet=d->runtime->packets[page][id];
    copy_bytes(packet,s->packet,M40_PACKET_BYTES);
    /* The two shader checksum words are zero in the state. They are taken
     * from the checked copy of the game's header. */
    put32(packet+64,word(M40_HEADER(d)+0xa4));put32(packet+76,word(M40_HEADER(d)+0xac));
    uintptr_t code=(uintptr_t)M40_SYS(d)->setup.code.va+M40_CODE_OFF+p->offset;
    if(md_bind_dispatch(packet,code,args,&s->profile))return -1;
    put32(packet+88,(word(packet+88)&~1023u)|p->resource);
    put32(packet+92,0x984u|(p->lds_bytes?0x8000u:0u));
    put32(packet+132,width);put32(packet+136,height);return 0;
}
/* Both status calls of the video library write into a record of 128 bytes. The part a call is not known to write
 * is filled with 0xa5 first, so a call that writes further than expected is seen. */
enum {M40_RECORD_BYTES=128,M40_RECORD_FILL=0xa5};
static int output120_result(M40Dynamic*d,const uint8_t*record,int rc,uint64_t begin,uint64_t end){
    if(d->output_stop)return 0;
    if(rc||end<begin){d->output_stop=1;return 0;}
    if(end-begin>d->max_ticks)d->max_ticks=end-begin;
    /* A slow query that succeeds still reports the output mode. Its time is only recorded: taken as a lost mode,
     * one slow call would stop a healthy run for good. */
    for(unsigned i=48;i<M40_RECORD_BYTES;++i)if(record[i]!=M40_RECORD_FILL){d->output_stop=1;return 0;}
    d->reserved=(uint8_t)word(record+8);
    return word(record+8)==(GFG_60?3u:0xdu);
}
/* Kept out of line: inlined into the hook, the once-a-session setup costs the per-frame code about 800 bytes. */
__attribute__((noinline)) static void setup40(MdState*s,const MdVideoApi*v,const MdFrame*f){
    M40Dynamic*d=&s->d;MdProfile*p=&s->profile;
    if(s->magic!=M40_MAGIC||s->meta_crc!=md_crc32(s->programs,sizeof(*s)-offsetof(MdState,programs))
        ||!sync_ok(s)||profile_refused(p)||p->cadence_us!=M40_FRAME_US||p->rate_game!=GFG_RATE||p->rate_run!=1||p->data_count!=2||p->group_limit!=2){d->phase=M40_FAILED;d->status=17;return;}
    #if GFG_GROUP == 1
    if(!frame_ok(s,f)||(*f->rate!=2&&*f->rate!=3))return;
#else
    if(!frame_ok(s,f)||*f->rate!=GFG_RATE||f->group_request!=GFG_GROUP)return;
#endif
    /* The function table lives in the block that one of its functions allocates: that one by its address first. */
#ifndef M40_HOST
    M40Runtime*r=((void*(*)(size_t))(f->base+0x8f67820))(sizeof(*r));
#else
    M40Runtime*r=m40_host_api->game_malloc(sizeof(*r));
#endif
    if(!r){d->phase=M40_FAILED;d->status=1;return;}zero_bytes(r,sizeof(*r));d->runtime=r;
#ifndef M40_HOST
    md_bind_eboot(&r->api,f->base);
#else
    r->api=*m40_host_api;
#endif
    if(!source_header(r->header,f->source_header)){setup_fail(s,16);return;}
    if(pool_create(&M40_SYS(d)->setup.table,&M40_SYS(d)->api,&M40_SYS(d)->setup,&M40_SYS(d)->diag,MD_POOL_SIZE,4)
        ||M40_SYS(d)->api.mtypeprotect(M40_SYS(d)->setup.table.va,MD_POOL_SIZE,0xb,0x12)
        ||pool_create(&M40_SYS(d)->setup.code,&M40_SYS(d)->api,&M40_SYS(d)->setup,&M40_SYS(d)->diag,MD_POOL_SIZE,8)){setup_fail(s,5);return;}
    r->packets=(uint8_t(*)[M40_PROGRAMS][M40_PACKET_BYTES])((uint8_t*)r->setup.code.va+M40_PACKETS_OFF);
    zero_bytes(M40_SYS(d)->setup.table.va,MD_POOL_SIZE);
    uint8_t*program=(uint8_t*)M40_SYS(d)->setup.code.va+M40_CODE_OFF;
    {uint16_t*work=(uint16_t*)(void*)((uint8_t*)r->setup.code.va+M40_WORK_OFF);
     const int refused=s2_unlzma(s->blob,S2_BLOB_BYTES,program,S2_RAW_BYTES,work);zero_bytes(work,S2_LZ_PROBS*2u);
     if(refused||md_crc32(program,S2_RAW_BYTES)!=S2_RAW_CRC){setup_fail(s,21);return;}}
    for(unsigned i=0;i<M40_PROGRAMS;++i){
        M40Program*m=&s->programs[i];
        if((m->offset&255u)||!m->size||m->offset>S2_RAW_BYTES||m->size>S2_RAW_BYTES-m->offset||m->resource>1023u||m->lds_bytes>512u){setup_fail(s,21);return;}
        uint8_t*h=(uint8_t*)M40_SYS(d)->setup.code.va+i*M40_HEADER_ROOM;copy_bytes(h,M40_HEADER(d),M40_HEADER_BYTES);put32(h+0x44,m->size);
        h[0x76]=2;h[0x10a]=2;put32(h+0xb4,(word(h+0xb4)&~1023u)|m->resource);put32(h+0xbc,0x984u|(m->lds_bytes?0x8000u:0u));
        r->shaders[i]=h;int rc=M40_SYS(d)->api.create_shader(&r->shaders[i],h,program+m->offset);
        if(r->shaders[i]&&r->shaders[i]!=h)r->shader_created=1;
        if(rc||!r->shaders[i]){setup_fail(s,21);return;}r->shader_created=1;
    }
    if(image_scatter_create(&M40_SYS(d)->setup.image,&M40_SYS(d)->api,&M40_SYS(d)->setup,&M40_SYS(d)->diag,&M40_SYS(d)->base_sc,p->image_bytes)){setup_fail(s,1);return;}
    const unsigned banks=p->group_limit==2?M40_BANKS:1u;
    /* The data pictures of every bank, then the pieces pictures. */
#define M40_REGISTERED (banks*2u+(GFG_60?0u:M40_PIECE_BANKS))
    r->images[0].data=M40_SYS(d)->setup.image.va;
    for(unsigned i=0;i<M40_REGISTERED-1u;++i){
        if(image_scatter_create(&r->extra[i],&M40_SYS(d)->api,&M40_SYS(d)->setup,&M40_SYS(d)->diag,&r->extra_sc[i],p->image_bytes)){setup_fail(s,7);return;}r->images[i+1].data=r->extra[i].va;}
    for(unsigned i=0;i<2;++i)
        if(image_scatter_create(&r->storage[i],&M40_SYS(d)->api,&M40_SYS(d)->setup,&M40_SYS(d)->diag,&r->storage_sc[i],i?M40_STORAGE1_BYTES:M40_STORAGE0_BYTES)){setup_fail(s,8);return;}
    uint8_t*blocks=r->storage[0].va,*input=r->storage[1].va,*offsets=blocks+M40_BLOCK_BYTES,*packet=input+M40_PACKET_OFFSET,*shifts=input+M40_SHIFT_OFFSET;
    shift_table((uint32_t*)shifts);
    for(unsigned page=0;page<(p->group_limit==2?(unsigned)M40_TABLES:1u);++page){
        const unsigned bank=page%banks;uint8_t*t=(uint8_t*)M40_SYS(d)->setup.table.va+page*M40_PAGE_BYTES;
        if(md_set_output(t,(uintptr_t)r->images[bank*2].data,p)||md_set_output(t+0x800,(uintptr_t)r->images[bank*2+1].data,p)){setup_fail(s,12);return;}
        put64(t+0x100,(uintptr_t)t);put64(t+0x108,(uintptr_t)input);put64(t+0x110,(uintptr_t)offsets);
        put64(t+0x200,(uintptr_t)input);put64(t+0x208,(uintptr_t)offsets);put64(t+0x210,(uintptr_t)blocks);put32(t+0x220,M40_QF_BYTES);
        put64(t+0x228,(uintptr_t)(t+0x80));   /* the encode pass's last argument: where group40 puts the HUD picture's descriptor */
        put64(t+0x300,(uintptr_t)blocks);put64(t+0x308,(uintptr_t)shifts);put64(t+0x310,(uintptr_t)packet);put32(t+0x320,2);
        put64(t+0x900,(uintptr_t)(t+0x840));put64(t+0x908,(uintptr_t)packet);
        if(bind_packet(s,page,0,(uintptr_t)t,M40_HALF_W,M40_TILED_H)
            ||bind_packet(s,page,S2_GATHER_TILES_INDEX,(uintptr_t)(t+0x100),M40_HALF_W,M40_TILED_H)
            ||bind_packet(s,page,S2_ENCODE_TILES_INDEX,(uintptr_t)(t+0x200),M40_HALF_W,M40_TILED_H)
            ||bind_packet(s,page,S2_SCAN_TILES_INDEX,(uintptr_t)(t+0x300),1024,8)
            ||bind_packet(s,page,S2_COPY_TILES_INDEX,(uintptr_t)(t+0x300),M40_HALF_W,M40_TILED_H)
            ||bind_packet(s,page,S2_HEADER_CRC_INDEX,(uintptr_t)(t+0x300),8,8)
            ||bind_packet(s,page,S2_WRITE_WIRE_INDEX,(uintptr_t)(t+0x900),M40_W,M40_H)){setup_fail(s,12);return;}
        /* The pieces pass of this page: source descriptor at +0xa00 (written on each frame), output descriptor at
         * +0xa20 (md_set_output writes at its argument + 0x40), weights at +0xa40. */
        if(md_set_output(t+M40_PIECES_ARGS-0x20,(uintptr_t)r->images[M40_OURS_INDEX(page)-2u].data,p)
            ||bind_packet(s,page,S2_PIECES_PICK_INDEX,(uintptr_t)(t+M40_PIECES_ARGS),M40_W,M40_H)){setup_fail(s,12);return;}
        /* Two pick pictures: the second output descriptor at +0xa60 names the page's first data picture (the base
         * picture of the switch values 1 to 6), which then carries pick picture A. */
        if(md_set_output(t+M40_PIECES_ARGS+0x20,(uintptr_t)r->images[bank*2].data,p)){setup_fail(s,12);return;}
        /* The scene build's own pieces pass reads the same block at +0xa00 as a list of descriptors: two more at
         * +0xa80 (the HUD picture) and +0xaa0 (the picture without the HUD), written on each frame that has them,
         * and behind the weights and form words at +0xa40 the frame counter at +0xa48, written on each such frame.
         * Its three pointers at +0xb00: that list, the 32 words behind the encoder's directory, the packet. (A pass's
         * argument block starts on a 256-byte line: md_bind_dispatch refuses any other address, so not +0xac0.) */
        put64(t+0xb00,(uintptr_t)(t+M40_PIECES_ARGS));put64(t+0xb08,(uintptr_t)(blocks+32640));put64(t+0xb10,(uintptr_t)packet);
        if(bind_packet(s,page,S2_PICK_SCENE_INDEX,(uintptr_t)(t+0xb00),M40_W,M40_H)){setup_fail(s,12);return;}
    }
    v->set_attr(&r->attr,p->video_format,p->video_tiling,GFG_WIDTH,GFG_HEIGHT,0,0,0);
    r->register_attempted=1;d->register_rc=v->register_buffers((int32_t)f->handle,1,2,r->images,(int32_t)M40_REGISTERED,&r->attr,0,0);
    if(d->register_rc){setup_fail(s,10);return;}
    r->registered=1;d->reg_handle=f->handle;d->rate_stock=*f->rate;d->rate_valid=1;d->since_flip=2;d->phase=M40_READY;
}
static int rate40(MdState*s,const MdFrame*f,int wanted){
    M40Dynamic*d=&s->d;const MdProfile*p=&s->profile;uint8_t seen=*f->rate;
    if(!d->rate_valid)return 0;
    /* The game passes interval - 1 to the video library's flip rate on
     * every frame. The interval counts refreshes: 3 is 40 fps at 120 Hz,
     * 1 shows each game or data picture for one refresh. */
    int state=frame_state(s,f);
    if(state!=2||!f->setup_request){
        if(d->since_flip>=2){
            if((d->rate_owned&&(seen==p->rate_run||seen==p->rate_game))||
               (d->game_owned&&seen==p->rate_game))*f->rate=d->rate_stock;
            /* While the frame time is another patch's (state 1), the interval is too: no stop for its value. */
            else if(state!=1&&seen!=d->rate_stock&&seen!=0xff){d->status=23;if(d->runtime)d->runtime->stop=1;}
            /* The game owns its auto reset; do not turn 0xff into a forced
             * 40 fps interval when the output is no longer 120 Hz. */
            d->rate_owned=d->rate_previous=d->game_owned=0;
        }
        return 0;
    }
    if(seen!=p->rate_run&&seen!=p->rate_game&&seen!=d->rate_stock&&seen!=0xff){
        d->status=23;if(d->runtime)d->runtime->stop=1;return 0;
    }
    d->game_owned=1;
    if(wanted){
        int ready=d->rate_owned&&seen==p->rate_run&&d->rate_previous;
        if(!d->rate_owned||seen!=p->rate_run){*f->rate=p->rate_run;d->rate_owned=1;d->rate_previous=0;return 0;}
        d->rate_previous=1;return ready;
    }
    if(d->rate_owned&&d->since_flip<2)return 0;
    *f->rate=p->rate_game;d->rate_owned=d->rate_previous=0;return 0;
}
/* What tells a game picture of 3840 x 2160 by words 1 to 3 of its descriptor: the top 12 bits of word 1, the size
 * word, the low 12 bits of word 3. */
#define M40_DESC_IS(desc,kind,order) \
    ((word((desc)+4)&0xfff00000u)==(kind)&&word((desc)+8)==M40_SOURCE_SIZE_WORD&&(word((desc)+12)&0xfffu)==(order))
/* The game's HUD picture: 3840 x 2160, four 8-bit values each read as 0 to 1, in the order red, green, blue,
 * see-through. Words 1 to 3 of its descriptor. */
static int hud_ok(const uint8_t*desc){return M40_DESC_IS(desc,0xc3800000u,0xfacu);}
/* The game's finished picture without the HUD: 3840 x 2160, floats of 11, 11 and 10 bits. Words 1 to 3 of its
 * descriptor. */
static int scene_ok(const uint8_t*desc){return M40_DESC_IS(desc,0xc2400000u,0x3acu);}
/* The game's screen picture that this hooked flip is about to show, or 0 when
 * this flip must show the game's own picture: the switch is off or holds a
 * value this build does not know, the index is not one of the game's screen
 * buffers, the game's screen size is not 3840 x 2160, or the buffer's address
 * is not one a descriptor can name. Reads only. */
static uintptr_t pieces_source(M40Dynamic*d,const MdFrame*f){
    if(!f->pieces_request)return 0;
    uintptr_t source=0;uint8_t why=0;
    if(f->pieces_request>18u||(GFG_GROUP!=1&&f->pieces_request<7u))why=M40_PIECES_VALUE;
    else if(d->flip_index>=f->screen_count)why=M40_PIECES_INDEX;
    else if(f->screen_w!=M40_SOURCE_W||f->screen_h!=M40_SOURCE_H)why=M40_PIECES_SIZE;
    else{source=(uintptr_t)f->screens[d->flip_index].data;if(!source||(source&0xffffu)){source=0;why=M40_PIECES_ADDRESS;}}
    if(why){d->pieces_reason=why;++d->pieces_refused;}
    return source;
}
/* Flips waiting (queued for the GPU plus waiting for the screen), or -1 when the queue cannot be read. The record is
 * the video library's flip status: GPU queue at +48, screen queue at +52, the buffer on screen at +56. */
static int flips_waiting(M40Dynamic*d,const MdVideoApi*v,uint32_t handle){
    _Alignas(16) uint8_t record[M40_RECORD_BYTES];for(unsigned i=0;i<M40_RECORD_BYTES;++i)record[i]=i<64?0:M40_RECORD_FILL;
    const int rc=v->flip_status((int32_t)handle,record);
    for(unsigned i=64;i<M40_RECORD_BYTES;++i)if(record[i]!=M40_RECORD_FILL)d->queue_fail|=4;
    const uint32_t gc=word(record+48),pending=word(record+52),shown=word(record+56)+1u;
    if(rc){d->queue_fail|=1;d->queue_rc=rc;return -1;}
    if(gc>64||pending>64||shown>16){d->queue_fail|=2;return -1;}
    d->queue_gc=(uint8_t)gc;d->queue_pending=(uint8_t)pending;return (int)(gc+pending);
}
/* 1: send the group with ours; 0: the queue stayed full, no data on this frame; -1: the queue cannot be read. */
static int queue_allows(M40Dynamic*d,const MdVideoApi*v,uint32_t handle){
    int n=flips_waiting(d,v,handle);if(n<0)return -1;
    d->queue_last=(uint8_t)n;d->pre_gc=d->queue_gc;d->pre_pending=d->queue_pending;
    if(n>d->queue_max){d->queue_max=(uint8_t)n;d->max_gc=d->queue_gc;d->max_pending=d->queue_pending;}
    uint16_t*h=&d->queue_hist[n<15?n:15];if(*h<UINT16_MAX)++*h;
    if(n<M40_QUEUE_LIMIT)return 1;
    ++d->brake_waits;const uint64_t start=v->tsc(),limit=d->output_limit_ticks*(M40_QUEUE_WAIT_MS/2u);
    for(unsigned k=0;k<M40_QUEUE_WAIT_MS&&v->tsc()-start<limit;++k){
        (void)v->sleep_us(1000);n=flips_waiting(d,v,handle);if(n<0)return -1;if(n<M40_QUEUE_LIMIT)return 1;}
    ++d->brake_skips;return 0;
}
/* A function of its own (not put into its caller) so that tick40 fits its place (stub.ld); it runs only when the
 * video library refuses a flip. */
__attribute__((noinline)) static void flip_refused(M40Dynamic*d,const MdVideoApi*v,uint32_t handle){
    ++d->refusals;d->refused_gc=d->refused_pending=0xff;
    if(flips_waiting(d,v,handle)>=0){d->refused_gc=d->queue_gc;d->refused_pending=d->queue_pending;}
    if(++d->refused_run>=M40_REFUSE_LATCH){d->status=13;d->runtime->stop=1;}
    else if(d->slow_hold<M40_REFUSE_HOLD)d->slow_hold=M40_REFUSE_HOLD;
}
static void group40(MdState*s,const MdVideoApi*v,const MdFrame*f,const uint8_t*mv,const uint8_t*z){
    M40Dynamic*d=&s->d;M40Runtime*r=d->runtime;const unsigned page=s->profile.group_limit==2?d->groups%M40_TABLES:0,bank=page%M40_BANKS;
    const unsigned passes=7;
    /* Decided before anything is written or queued: with a source, this group queues the pieces pass and the
     * hooked flip shows our picture; without one, the group is the data group alone. */
    uintptr_t source=pieces_source(d,f);
    if(source){const int q=queue_allows(d,v,f->handle);if(!q)return;if(q<0){source=0;d->pieces_reason=M40_PIECES_QUEUE;++d->pieces_refused;}}
    /* Room for the whole group (passes, the four words, both data flips and the game's flip) before anything is
     * written; without it, no data on this frame, and after M40_ROOM_LATCH such frames in a row no more data. (The
     * scene build's own pieces pass is queued twice in a group, below; such a group has no base pass, so the room
     * of seven data passes and one pieces pass is exactly its eight passes.) */
    if(reserve_dwords(f->dcb,passes*(MD_PASS_BYTES/4)+(GFG_GROUP==2?4:2+M40_DATA_FIRST)*64+(source?MD_PASS_BYTES/4+4u+64u:0u))){++d->room_skips;if(++d->room_run>=M40_ROOM_LATCH){d->status=22;r->stop=1;}return;}
    d->room_run=0;
    /* Before anything of this group is written or queued: the GPU waits until our picture about to be rewritten
     * (shown two groups ago) has left the screen and the queue. Its base and detail pictures were flipped before it,
     * so the data bank this group writes is free then as well. Refused: the game's own picture, data as usual. */
    if(source&&!v->wait_safe(f->dcb,f->handle,M40_OURS_INDEX(page))){source=0;d->pieces_reason=M40_PIECES_SAFE;++d->pieces_refused;}
    /* Two pick pictures (switch values 7 and 8), decided once the group is certain to carry ours: one data picture
     * with a version 5 header, then picture A, then the hooked flip with picture B. Without ours: base and detail. */
    #if GFG_GROUP != 1
    /* A missing picture must not leave part of a four-refresh group on the wire. */
    if(!source)return;
    const unsigned two=1;
#else
    const unsigned two=source&&f->pieces_request>6u;
#endif
    uint8_t*t=(uint8_t*)M40_SYS(d)->setup.table.va+page*M40_PAGE_BYTES;copy32(t,mv);copy32(t+0x20,z);
    MdProfile*p=&s->profile;put32(t+0x60,p->scale_x);put32(t+0x64,p->scale_y);put32(t+0x68,M40_HALF_W);put32(t+0x6c,M40_HALF_H);put32(t+0x70,p->flags);
    put32(t+0x74,p->header_static[0]);put32(t+0x78,p->header_static[1]);put32(t+0x7c,(p->header_static[2]&0xffff0000u)|((d->frames&255u)<<8)|((d->frames^255u)&255u));
    put32(t+0x118,d->frames);put32(t+0x11c,0);put32(t+0x218,d->frames);put32(t+0x21c,0);put32(t+0x318,d->frames);put32(t+0x31c,0);
    /* The game's camera, for the PC to place a world marker's icon on every refresh (../../docs/data-format.md, "The
     * camera"). The game keeps a copy of the main picture's camera at a fixed place in its data: it copies 0x730
     * bytes there once per frame, and four 4 x 4 float matrices lead them. Those 0x140 bytes go into this group's
     * table page, behind everything else in it; the wire pass sends them in the last bytes of the data picture
     * (../packer/slot2_wire.cl). A read of the game's own data and a write into our own page: no pointer of the game
     * is followed, nothing is checked, nothing can stop or fail. */
    copy_bytes(t+M40_CAMERA_PAGE,(const uint8_t*)f->base+M40_CAMERA_OFF,M40_CAMERA_BYTES);
    uint32_t w0=(p->header_static[0]&~0x00f00000u)|0x00400000u,w1=p->header_static[1];
    /* The base header carries lead 1 (profile); the detail header keeps lead 2 in bits 66-67. */
    uint32_t w2=((p->header_static[2]&0xcf000000u)|0x2d000000u)|((d->frames&255u)<<16)|(0xa0u<<8);
    /* Version 5: lead 1, place 1 of 1, mode 3 (two pick pictures follow). The encode and scan passes are told to
     * put the base samples into the packet (bit 1 of the word at +0x224); the base pass is left out below. */
    if(two){w0+=0x00100000u;w2^=0x3000fc00u;}
    /* Mode 1 = one pick. Bit 86 says that its partner occupies the margins. */
    if(GFG_60)w2=(w2&~0xf00u)|(GFG_GROUP==4?0x600u:0x400u);
    /* Switch values 9 and 10: two pick pictures as with 7 and 8, and HUD records in the packet. Bit 2 of the word
     * tells the passes that the packet's HUD fields are wanted, bit 3 that the game's HUD picture is bound: its
     * descriptor, read on this frame, is at +0x80. Not found, or not a picture of that kind (hud_ok): bit 3 stays
     * clear, nothing reads it, and this frame's packet says that no HUD is known. Reads only. */
    uint32_t mode=two?3u:1u;
    if(two&&f->pieces_request>8u){const uint8_t*h=game_desc(f->base,M40_HUD_SLOT);mode=7u;if(h&&hud_ok(h)){copy32(t+0x80,h);mode=15u;}}
    /* Switch values 11 to 18, HUD picture found: the game's picture without the HUD, read on this frame. Found and
     * the picture the probe found: both descriptors go to the pieces pass's list, bit 4 says they are bound (its
     * check runs), and with 11, 12, 15 or 16 bit 5 asks for pick pictures without the HUD (13, 14, 17 and 18 leave
     * the HUD in: the value + 1 has bit 1 set). The pieces pass then makes them
     * so, the scan answers in the packet's header (byte 48 bit 2) by that pass's count of this frame, and the
     * pieces pass, run again, takes them back when the answer is no (the order of the passes: below). Reads only. */
    if(mode==15u&&f->pieces_request>10u){const uint8_t*n=game_desc(f->base,0xbf1a620);if(n&&scene_ok(n)){copy32(t+0xa80,t+0x80);copy32(t+0xaa0,n);mode=63u-(((f->pieces_request+1u)&2u)<<4);}}
    put32(t+0x224,mode);
    w2|=crc8(w0,w1,w2);
    put32(t+0x910,w0);put32(t+0x914,w1);put32(t+0x918,w2);
    /* The source descriptor of the pieces pass: the output descriptor's form (md_set_output writes at its argument
     * + 0x40) with the game's buffer address, then the size word for 3840 x 2160. */
    if(source){
        if(md_set_output(t+M40_PIECES_ARGS-0x40,source,p)){d->status=12;r->stop=1;return;}
        put32(t+M40_PIECES_ARGS+8,M40_SOURCE_SIZE_WORD);d->pieces_source=source;
    }
#if M40_PIECES>=2
    /* The table row for this picture and the header bits that name it come from the one counter value written
     * into the base header above, in this one call, into this one page. */
    /* Switch values 1, 2, 3: tables 0, 1, 2, the pass sends the mix. 4, 5, 6: the same tables, the pass sends the
     * brightness of the mix with the colour of the plain mean (../packer/pieces_pick2_cs.s, colour form 1). The
     * header names the table only. */
    const unsigned piece_colour=source&&f->pieces_request>3u;
    const unsigned piece_table=source?f->pieces_request-(piece_colour?4u:1u):0u;
    /* The pass makes its first picture with the weights as given and its second with the opposite pixel of the
     * block: the first is B (our own picture, shown by the hooked flip), the second A. Form word: bit 1 two
     * pictures, bit 0 the colour form (switch value 8), bit 2 colour form 2 (switch values 15 to 18: 15 and 16
     * are 11 and 12 with it, 17 and 18 are 13 and 14 with it; ../packer/slot2_pick.cl reads the bit, and with it
     * set bit 0 changes nothing). */
    if(two){put32(t+M40_PIECES_ARGS+0x40,0x10000000u>>(8u*((d->frames^(d->frames>>1&1u))&3u)));put32(t+M40_PIECES_ARGS+0x44,GFG_60?3u:(((f->pieces_request+1u)>>2)&4u)+3u-(f->pieces_request&1u));}
    else
    if(source){
        put32(t+M40_PIECES_ARGS+0x40,s->weights[piece_table][d->frames&3u]);put32(t+M40_PIECES_ARGS+0x44,piece_colour);
        uint32_t h2=(p->header_static[2]&0xff000000u)|0x08000000u|(piece_table<<25);
        put32(t+0x7c,h2|((uint32_t)crc8n(p->header_static[0],p->header_static[1],h2,9)<<16)|((d->frames&255u)<<8)|((d->frames^255u)&255u));
    }
#endif
#if M40_SCENE
    /* The scene build with the values 11 to 18 runs its own pieces pass (../packer/slot2_pick.cl) BEFORE the scan,
     * after gather and encode, so the scan judges this very frame by the pass's count of it; and once more after
     * the last data pass, the same program and the same pass packet, to put the game's own pixels back into both
     * pick pictures when the scan then left bit 2 of byte 48 clear. The pass tells its two runs apart by the frame
     * counter: the word at +0xa48 is the value the scan is given at +0x318 and stores in the header. Every other
     * value: the order as before, the pieces pass last. */
    {const unsigned sc=source&&(GFG_60||f->pieces_request>10u),n=passes+(source?1u+sc:0u);
    if(sc)put32(t+M40_PIECES_ARGS+0x48,d->frames);
    for(unsigned k=two;k<n;++k){
        unsigned id=k-(sc&&k>3u);
        if(source&&k==(sc?3u:passes)){
            /* The game drew its screen picture just before this flip. Before a program reads it: push the colour
             * target's cached pixels out and wait until every pixel program has finished (two event packets, the
             * usual step between drawing into a picture and reading it). The pass's own cache packets follow. */
            uint32_t*c=(uint32_t*)(uintptr_t)dcb_u64(f->dcb,0x10);
            c[0]=0xc0004600u;c[1]=0x31u;c[2]=0xc0004600u;c[3]=0x410u;dcb_put_u64(f->dcb,0x10,(uint64_t)(uintptr_t)(c+4));
            id=sc?S2_PICK_SCENE_INDEX:S2_PIECES_PICK_INDEX;
        }else if(sc&&k==n-1u)id=S2_PICK_SCENE_INDEX;
        else if(id==1u||id==2u)id=3u-id;
        d->since_flip=0;if(md_append_no_flip(f->dcb,s->pre,r->packets[page][id],s->post)){d->status=22;r->stop=1;return;}++d->dispatches;
    }}
#else
    for(unsigned i=two;i<passes;++i){unsigned id=(i==1||i==2)?3u-i:i;d->since_flip=0;if(md_append_no_flip(f->dcb,s->pre,r->packets[page][id],s->post)){d->status=22;r->stop=1;return;}++d->dispatches;}
#if M40_PIECES
    if(source){
        /* The game drew its screen picture just before this flip. Before a program reads it: push the colour
         * target's cached pixels out and wait until every pixel program has finished (two event packets, the
         * usual step between drawing into a picture and reading it). The pass's own cache packets follow. */
        uint32_t*c=(uint32_t*)(uintptr_t)dcb_u64(f->dcb,0x10);
        c[0]=M40_EVENT;c[1]=0x31u;c[2]=M40_EVENT;c[3]=0x410u;dcb_put_u64(f->dcb,0x10,(uint64_t)(uintptr_t)(c+4));
        if(md_append_no_flip(f->dcb,s->pre,r->packets[page][M40_SCENE&&f->pieces_request>10u?S2_PICK_SCENE_INDEX:S2_PIECES_PICK_INDEX],s->post)){d->status=22;r->stop=1;return;}++d->dispatches;
    }
#endif
#endif
#if M40_PROBE_PASSES
    /* Diagnostic build only: no extra presents, no repeated writes, backing
     * retained. A later normally rendered game frame witnesses queue progress. */
    v->dirty(f->ctx);++d->groups;r->stop=1;return;
#endif
    /* A base picture that is on its way to the screen is always followed by our picture (its header has the pieces
     * bit set, and so stays true), also when the detail flip is then refused. */
    /* Two pick pictures: the data picture's flip, then A's. With A's flip refused the hooked flip shows A (below). */
#if GFG_GROUP == 1
    for(unsigned i=0;i<2;++i){uint32_t*rc=v->flip(f->dcb,f->handle,2+bank*2+(i^two),f->mode,-1);v->dirty(f->ctx);
        if(!rc){flip_refused(d,v,f->handle);if(i&&two)goto ours_a;if(i&&source)goto ours;return;}++d->flips;}
#else
    /* At 30/120 the final two refreshes show the same B. The GPU wait above
     * covers B and all earlier flips of that bank. Never queue a third pick. */
    for(unsigned i=0;i<(GFG_60?1u:GFG_GROUP==2?3u:2u);++i){
        const unsigned image=i==2u?M40_OURS_INDEX(page):2+bank*2+(i^two);
        uint32_t*rc=v->flip(f->dcb,f->handle,image,f->mode,-1);v->dirty(f->ctx);
        if(!rc){flip_refused(d,v,f->handle);if(i==1&&two)goto ours_a;if(i&&source)goto ours;return;}++d->flips;}
#endif
    d->refused_run=0;
    ++d->groups;if(p->group_limit==1)r->stop=1;
    if(!source)return;
ours:
    d->flip_index=M40_OURS_INDEX(page);
    /* Two pick pictures and the flip of A refused: the hooked flip shows A itself, so the one picture that
     * follows the data picture is the one the PC takes for A ("B does not arrive"). */
    if(0){ours_a:d->flip_index=2u+bank*2u;}
    ++d->pieces_flips;
}
/* Slow-frame watch. While data is on, every hooked game flip sends a group.
 * If another patch fixes the video library's flip rate, each picture, data
 * pictures included, stays up for three refreshes and the game drops to
 * about 13 frames a second. A trip is sixteen groups in a row, each more
 * than 60 ms after the one before; one long frame or a pause is a single gap
 * and never a trip. A trip switches data off for 400 hooked flips (10 s at
 * 40 fps), then data is tried again. The third trip switches it off until
 * the game restarts (status 25). 1200 groups without a trip (30 s) clear
 * the trip count, so a real stall now and then never adds up. */
enum {M40_SLOW_STATUS=25,M40_SLOW_GROUPS=16,M40_SLOW_LIMITS=30,M40_SLOW_HOLD=400,M40_SLOW_TRIPS=3,M40_SLOW_CLEAR=1200};
static int watch_allows(M40Dynamic*d){if(!d->slow_hold)return 1;--d->slow_hold;return 0;}
static void watch40(M40Dynamic*d,const MdFrame*f,int sent){
    if(!sent||!f->now||!d->output_limit_ticks){d->group_ticks=0;d->slow_groups=0;return;}
    /* output_limit_ticks is 2 ms of the same counter. */
    if(!d->group_ticks||f->now-d->group_ticks<=M40_SLOW_LIMITS*d->output_limit_ticks)d->slow_groups=0;
    else if(++d->slow_groups>=M40_SLOW_GROUPS){
        d->slow_groups=0;d->slow_clear=0;d->group_ticks=0;
        if(++d->slow_trips<M40_SLOW_TRIPS)d->slow_hold=M40_SLOW_HOLD;
        else if(!d->runtime->stop){d->status=M40_SLOW_STATUS;d->runtime->stop=1;}
        return;
    }
    if(d->slow_clear<M40_SLOW_CLEAR&&++d->slow_clear==M40_SLOW_CLEAR)d->slow_trips=0;
    d->group_ticks=f->now;
}
__attribute__((noinline)) static void tick40(MdState*s,const MdVideoApi*v,const MdFrame*f){
    M40Dynamic*d=&s->d;++d->frames;if(d->since_flip<UINT32_MAX)++d->since_flip;
    if(d->phase==M40_NEW&&f->setup_request)setup40(s,v,f);
    if(d->phase!=M40_READY)return;
    const uint8_t*mv=game_desc(f->base,M40_MV_SLOT),*z=game_desc(f->base,M40_Z_SLOT);
    int descriptors=mv&&z&&input_size_ok(mv,&s->profile)&&input_size_ok(z,&s->profile);
    int state=frame_state(s,f),good=state==2;if(!good){++d->mode_skips;if(!state)d->runtime->stop=1;}
    if(!descriptors)++d->descriptor_skips;
    int allowed=watch_allows(d);
    int wanted=allowed&&f->setup_request&&f->run_request&&!d->runtime->stop&&good&&descriptors;
    #if GFG_GROUP != 1
    wanted=wanted&&f->group_request==GFG_GROUP&&f->pieces_request>=7u&&f->pieces_request<=18u;
#endif
    if(rate40(s,f,wanted)){
        group40(s,v,f,mv,z);
#if GFG_GROUP != 1
        /* Two plain flips in a row mean the queue is no longer pacing the game.
         * Return its interval and let the reader stop before considering another request. */
        if(d->since_flip>=2){d->slow_hold=30;*f->rate=GFG_RATE;d->rate_owned=d->rate_previous=0;}
#endif
    }
    watch40(d,f,!d->since_flip); /* since_flip is 0 only when this flip queued a group */
    if(!f->setup_request&&d->since_flip>=M40_DRAIN_FRAMES&&!d->rate_owned&&!d->game_owned){
        d->unregister_rc=v->unregister_buffers((int32_t)d->reg_handle,1);
        if(d->unregister_rc){d->status=11;d->phase=M40_FAILED;return;}
        d->phase=M40_STOPPED; // the memory is kept until the game exits: nothing verified says when the GPU has finished with it
    }
}
/* One hooked game flip: our frame work first, then the game's flip with its own
 * arguments; its return value goes back to the game unchanged. */
static uint32_t*hook_order(MdState*s,const MdVideoApi*v,const MdFrame*f,uint32_t index,int64_t arg){
    /* The game's index, unless this call's group queued the pieces pass: then our picture, with the game's own
     * mode and argument. Set afresh on every hooked flip, so a frame without a group shows the game's picture. */
    s->d.flip_index=index;tick40(s,v,f);
    if((f->pieces_request!=0)!=s->d.switch_on){s->d.switch_on=f->pieces_request!=0;s->d.switch_frame=s->d.frames;}
    return v->flip(f->dcb,f->handle,s->d.flip_index,f->mode,arg);
}
#ifndef M40_HOST
#define M40_CODE_AT 0x8f69610 /* where stub.ld places md_hook */
enum {M40_TSC_AT=0x8f665c0};   /* sceKernelReadTsc, as the game's own code calls it */
static uintptr_t game_base(void){uintptr_t entry;__asm__ volatile("leaq md_hook(%%rip), %0":"=r"(entry));return entry-UINT64_C(M40_CODE_AT);}
static int read120(M40Dynamic*d,uintptr_t base,uint32_t handle,uint64_t*now){
    if(d->output_stop||!handle)return 0;
    if(!d->output_limit_ticks){uint64_t(*freq)(void)=(uint64_t(*)(void))(base+0x8f67540);d->output_limit_ticks=freq()/500u;if(!d->output_limit_ticks){d->output_stop=1;return 0;}}
    _Alignas(16) uint8_t record[M40_RECORD_BYTES];for(unsigned i=0;i<M40_RECORD_BYTES;++i)record[i]=i<48?0:M40_RECORD_FILL;
    uint64_t(*tsc)(void)=(uint64_t(*)(void))(base+M40_TSC_AT);int(*status)(int32_t,void*)=(int(*)(int32_t,void*))(base+0x8f678a0);
    uint64_t begin=tsc();int rc=status((int32_t)handle,record);uint64_t end=tsc();*now=begin;
    return output120_result(d,record,rc,begin,end);
}
uint32_t*md_hook_impl(void*ctx,void*dcb,uint32_t handle,uint32_t index,uint32_t mode,int64_t arg){
    uintptr_t base=game_base();uint32_t*(*flip)(void*,uint32_t,uint32_t,uint32_t,int64_t)=(uint32_t*(*)(void*,uint32_t,uint32_t,uint32_t,int64_t))(base+0x8f69210);
    MdState*s=(MdState*)(base+M40_STATE_OFF);MdVideoApi v={
      (void(*)(MdVideoAttribute*,uint64_t,uint32_t,uint32_t,uint32_t,uint64_t,uint32_t,uint64_t))(base+0x8f678d0),
      (int(*)(int32_t,int32_t,int32_t,MdVideoBuffer*,int32_t,MdVideoAttribute*,int32_t,void*))(base+0x8f678e0),
      (int(*)(int32_t,int32_t))(base+0x8f67990),flip,(void(*)(void*))(base+0x229c80)
      /* sceVideoOutGetFlipStatus, sceKernelUsleep, sceKernelReadTsc: each address as the game's own code calls it (the
       * game sleeps 1 ms and reads the flip status in a loop at exe+0x44a2f1d). */
      ,(int(*)(int32_t,void*))(base+0x8f67980),(int(*)(uint32_t))(base+0x8f670e0),(uint64_t(*)(void))(base+M40_TSC_AT)
      ,(uint32_t*(*)(void*,uint32_t,uint32_t))(base+0x8f69200)   /* sceAgcDcbWaitUntilSafeForRendering, called at exe+0x22f2f */
      };
    MdFrame f={base,ctx,dcb,handle,mode,*(const uint32_t*)(base+0xe3bd530),*(const uint32_t*)(base+0xe7bbac4),*(const uint32_t*)(base+0xe3be220),
      *(const uint8_t*)(base+0xe7bbaac),*(const uint8_t*)(base+0xe7bba94),*(const uint8_t*)(base+M40_SETUP_OFF),*(const uint8_t*)(base+M40_RUN_OFF),
      (uint8_t*)(base+0xe7bbb08),(const uint8_t*)(base+0xa3f0d28),0,0
      ,*(const uint8_t*)(base+M40_PIECES_OFF),*(const uint32_t*)(base+M40_SCREEN_W_OFF),*(const uint32_t*)(base+M40_SCREEN_H_OFF),
      (const MdVideoBuffer*)(base+M40_SCREENS_OFF)
#if GFG_GROUP != 1
      ,*(const uint8_t*)(base+M40_PIECES_OFF-1u)
#endif
      };
    if(handle==f.expected_handle)f.hz120=(uint8_t)read120(&s->d,base,handle,&f.now);
    return hook_order(s,&v,&f,index,arg);
}
#endif

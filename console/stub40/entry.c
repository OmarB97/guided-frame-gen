/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* 40 fps sender for 120 Hz output: two data pictures after every game frame.
 * It uses the same game imports and the same flip call as the 60 Hz stub.
 * The data pictures are queued before the game's own flip, in two picture
 * banks. GPU memory stays owned until the game exits. No kernel calls and no
 * file IO. */
#include <stddef.h>
#include <stdint.h>
#ifndef M40_DATA_FIRST
#define M40_DATA_FIRST 1 /* before the includes: profile.h checks the header's lead field by it */
#endif
#include "../stub/setup.c"
#include "../stub/bind.c"
#include "../stub/dcb.c"
#include "../packer/out/slot2_blob.h"
#include "../packer/slot2_decompress.h"
void *memset(void *dst,int value,size_t n){volatile uint8_t*p=dst;for(size_t i=0;i<n;++i)p[i]=(uint8_t)value;return dst;}
extern void md_hook(void);
#ifndef M40_PROBE_PASSES
#define M40_PROBE_PASSES 0
#endif
_Static_assert(M40_PROBE_PASSES>=0&&M40_PROBE_PASSES<=7,"bounded diagnostic prefix");
/* Picture banks. With the game picture flipped first (M40_DATA_FIRST=0) the
 * game lets frame N's flip, and so our passes, start as soon as picture N-2 has left the
 * screen. That is the refresh on which the base picture of group N-2 goes on
 * screen, with its detail picture and both pictures of group N-1 still
 * queued. A group must therefore not write any of the last two groups' four
 * pictures: three banks. With two, the base of N-2 was torn (top rows old,
 * header counter two groups old) and data ran two frames ahead of the game
 * picture beside it (seen on a console with the game at a steady 40 fps). */
#ifndef M40_BANKS
#define M40_BANKS 2
#endif
_Static_assert(M40_BANKS>=2&&M40_BANKS<=7,"buffer indices 2..15");
/* Data-first order (M40_DATA_FIRST=1): the passes and both data flips are
 * queued BEFORE the game's own flip, so the screen shows base N, detail N,
 * picture N. The game draws frame N into its screen buffer only after picture
 * N-2 has left the screen; base N-2 and detail N-2 were shown before picture
 * N-2, so they left the screen earlier still. A group then never writes a
 * picture that is on screen or queued, with two banks and no extra memory.
 * The data belongs to the picture that follows it. */
_Static_assert(M40_DATA_FIRST==0||M40_DATA_FIRST==1,"order switch");
/* Table pages. The hook writes a group's table page when the game RECORDS the
 * frame; the GPU reads it when it runs the group's passes, which can be a
 * couple of frames later. With one page per picture bank, the hook of frame
 * N+2 could rewrite the page that the passes of group N have not read yet:
 * they would take the counter and the two game descriptors of N+2. So there
 * are three pages per picture bank: page = group mod M40_TABLES, pictures =
 * group mod M40_BANKS, and a page comes round again only after M40_TABLES-1
 * other groups. A page costs 4 KiB of the table pool and one set of pass
 * packets; it needs no picture memory. */
enum {M40_TABLES=3*M40_BANKS};
_Static_assert(M40_TABLES*0x1000u<=MD_POOL_SIZE,"the table pool holds every page");
_Static_assert(M40_BANKS>=3||M40_DATA_FIRST,"picture-first order needs three banks");
/* Hooked frames without a data group before the pictures are unregistered. The
 * hook records a frame up to two frames before the GPU runs it, and a flip is
 * shown up to five refreshes after the GPU queued it, so two frames (the wait
 * for giving the interval back) is too short: a data picture could still be
 * queued or on screen. Eight is the figure the 60 Hz stub uses. */
enum {M40_DRAIN_FRAMES=8};
enum {M40_NEW=0,M40_READY=1,M40_STOPPED=3,M40_FAILED=4,M40_MAGIC=0x3444564d,
      M40_CODE_OFF=0x1000,M40_QF_BYTES=11445614,M40_BLOCK_BYTES=33456128,
      M40_STORAGE0_BYTES=33554432,M40_PACKET_OFFSET=11445760,
      M40_SHIFT_OFFSET=M40_PACKET_OFFSET+2073344,M40_STORAGE1_BYTES=13631488,
      M40_SETUP_OFF=0xe7c7ffe,M40_RUN_OFF=0xe7c7fff};
typedef struct{void*data,*metadata,*r0,*r1;} MdVideoBuffer;
typedef struct{uint8_t bytes[80];} MdVideoAttribute;
typedef struct{
    void(*set_attr)(MdVideoAttribute*,uint64_t,uint32_t,uint32_t,uint32_t,uint64_t,uint32_t,uint64_t);
    int(*register_buffers)(int32_t,int32_t,int32_t,MdVideoBuffer*,int32_t,MdVideoAttribute*,int32_t,void*);
    int(*unregister_buffers)(int32_t,int32_t);
    uint32_t*(*flip)(void*,uint32_t,uint32_t,uint32_t,int64_t);void(*dirty)(void*);
} MdVideoApi;
typedef struct{
    uintptr_t base;void*ctx,*dcb;uint32_t handle,mode,expected_handle,screen_count,cadence;
    uint8_t second_output,hdr_format,setup_request,run_request;uint8_t*rate;const uint8_t*source_header;
    uint8_t hz120;uint64_t now;
} MdFrame;
typedef struct {uint32_t offset,size,resource,lds_bytes;} M40Program;
typedef struct{
    MdPool extra[2*M40_BANKS-1],storage[2];MdScatter extra_sc[2*M40_BANKS-1],storage_sc[2];
    MdVideoBuffer images[2*M40_BANKS];MdVideoAttribute attr;void*shaders[7];
    uint8_t packets[M40_TABLES][7][148];
    uint8_t register_attempted,registered,shader_created,stop;
} M40Runtime;
typedef struct{
    uint8_t phase,status,rate_stock,rate_owned,rate_valid,rate_previous,output_stop,reserved;
    uint32_t frames,groups,flips,since_flip,dispatches,descriptor_skips,mode_skips;
    int32_t register_rc,unregister_rc;uint32_t reg_handle;
    uint64_t output_limit_ticks,max_ticks;
    MdApi api;MdSetup setup;MdDiag diag;MdScatter base_sc;
    M40Runtime*runtime;uint8_t header[304];
    uint8_t game_owned,slow_groups,slow_trips;
    uint16_t slow_hold,slow_clear;
    uint64_t group_ticks;
} M40Dynamic;
typedef struct{
    M40Dynamic d;uint8_t padding[120-sizeof(M40Dynamic)%120];
    uint32_t magic,build_id,meta_crc;M40Program programs[7];
    uint8_t packet[148],pre[32],post[40],blob[S2_BLOB_BYTES];
    MdProfile profile;
} MdState;
_Static_assert(sizeof(MdState)<=11032,"state cave capacity");
_Static_assert(offsetof(MdState,magic)%120==0,"reapplied metadata must not share dynamic chunks");
_Static_assert(offsetof(MdState,profile)+sizeof(MdProfile)==sizeof(MdState),"profile last");
_Static_assert(M40_SHIFT_OFFSET+2048<=M40_STORAGE1_BYTES,"aux pool bounds");
_Static_assert(M40_BLOCK_BYTES+8160*12<=M40_STORAGE0_BYTES,"offset/hash tail bounds");
static uint32_t word(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static int sync_ok(const MdState*s){
    if(word(s->pre)!=0xc0065800u||word(s->pre+4)||word(s->pre+8)!=UINT32_MAX||
       word(s->pre+12)!=0x00ffffffu||word(s->pre+16)||word(s->pre+20)||
       word(s->pre+24)!=0x19u||word(s->pre+28)!=0x2c380u||
       word(s->post)!=0xc0004600u||word(s->post+4)!=0x407u)return 0;
    for(unsigned i=0;i<32;++i)if(s->post[8+i]!=s->pre[i])return 0;
    return 1;
}
static void put64(uint8_t*p,uint64_t v){put32(p,(uint32_t)v);put32(p+4,(uint32_t)(v>>32));}
static int restore_relative(uint8_t*dst,unsigned off,uintptr_t source){uint64_t v=dcb_u64(dst,off);if(v<0x1000)return 1;uint64_t at=(uint64_t)source+off;if(v<at||v-at>=0x1000)return 0;dcb_put_u64(dst,off,v-at);return 1;}
static int source_header(uint8_t*dst,const uint8_t*source){
    if(!source)return 0;copy_bytes(dst,source,304);
    if(!restore_relative(dst,8,(uintptr_t)source)||!restore_relative(dst,0x20,(uintptr_t)source)||!restore_relative(dst,0x28,(uintptr_t)source))return 0;
    for(unsigned at=0xe0;at<=0x100;at+=8)if(!restore_relative(dst,at,(uintptr_t)source))return 0;
    uint64_t program=dcb_u64(dst,0x10);uint32_t gpu=word(dst+0x94);
    if(program||gpu){if(!program||(program&255u)||program>>8!=gpu)return 0;put64(dst+0x10,0);put32(dst+0x94,0);}
    return md_crc32(dst,304)==0xcb990eecu;
}
static int frame_ok(const MdState*s,const MdFrame*f){const MdProfile*p=&s->profile;return f->hz120&&f->handle&&f->handle==f->expected_handle&&f->screen_count==2&&f->second_output!=1&&f->hdr_format==0x18&&(f->cadence==25000||f->cadence==33333)&&p->data_count==2;}
static uint8_t crc8(uint32_t a,uint32_t b,uint32_t c){uint32_t w[3]={a,b,c};uint8_t crc=0;for(unsigned i=0;i<11;++i){uint8_t v=(uint8_t)(w[i/4]>>(24-8*(i%4)));for(unsigned bit=0;bit<8;++bit){uint8_t top=(uint8_t)((crc>>7)^((v>>(7-bit))&1u));crc=(uint8_t)(crc<<1);if(top)crc^=7;}}return crc;}
static uint32_t matrix_times(const uint32_t*m,uint32_t v){uint32_t out=0;for(unsigned i=0;v;++i,v>>=1)if(v&1u)out^=m[i];return out;}
static void shift_table(uint32_t*table){uint32_t prior[32],next[32];for(unsigned b=0;b<32;++b){uint32_t c=1u<<b;for(unsigned i=0;i<8;++i)c=(c>>1)^((c&1u)?0x82f63b78u:0);prior[b]=c;}for(unsigned k=0;k<16;++k){for(unsigned b=0;b<32;++b)table[k*32+b]=prior[b];for(unsigned b=0;b<32;++b)next[b]=matrix_times(prior,prior[b]);for(unsigned b=0;b<32;++b)prior[b]=next[b];}}
/* Setup failure before registration releases independent allocations. Shader
 * code backing is retained once an opaque shader was created. A registration
 * attempt may retain images even on failure: hold everything until exit. */
static void setup_fail(MdState*s,uint8_t status){
    M40Dynamic*d=&s->d;M40Runtime*r=d->runtime;d->status=status;d->phase=M40_FAILED;
    if(r&&r->register_attempted)return;
    if(r){for(unsigned i=0;i<2*M40_BANKS-1;++i)image_scatter_destroy(&r->extra[i],&d->api,&d->diag,&r->extra_sc[i]);for(unsigned i=0;i<2;++i)image_scatter_destroy(&r->storage[i],&d->api,&d->diag,&r->storage_sc[i]);}
    image_scatter_destroy(&d->setup.image,&d->api,&d->diag,&d->base_sc);
    (void)pool_destroy(&d->setup.table,&d->api,&d->diag,1);
    if(!r||!r->shader_created)(void)pool_destroy(&d->setup.code,&d->api,&d->diag,2);
    if(r){d->api.game_free(r);d->runtime=0;}
}
static int bind_packet(MdState*s,unsigned page,unsigned id,uintptr_t args,unsigned width,unsigned height){
    M40Dynamic*d=&s->d;M40Program*p=&s->programs[id];uint8_t*packet=d->runtime->packets[page][id];
    copy_bytes(packet,s->packet,148);
    /* The two shader checksum words are zero in the state. They are taken
     * from the checked copy of the game's header. */
    put32(packet+64,word(d->header+0xa4));put32(packet+76,word(d->header+0xac));
    uintptr_t code=(uintptr_t)d->setup.code.va+M40_CODE_OFF+p->offset;
    if(md_bind_dispatch(packet,code,args,&s->profile))return -1;
    put32(packet+88,(word(packet+88)&~1023u)|p->resource);
    put32(packet+92,0x984u|(p->lds_bytes?0x8000u:0u));
    put32(packet+132,width);put32(packet+136,height);return 0;
}
static int output120_result(M40Dynamic*d,const uint8_t*record,int rc,uint64_t begin,uint64_t end){
    if(d->output_stop)return 0;
    if(rc||end<begin){d->output_stop=1;return 0;}
    if(end-begin>d->max_ticks)d->max_ticks=end-begin;
    /* A successful slow query still reports the output mode. Treating its
     * latency as a mode loss permanently stopped an otherwise healthy run. */
    for(unsigned i=48;i<128;++i)if(record[i]!=0xa5){d->output_stop=1;return 0;}
    d->reserved=(uint8_t)word(record+8);
    return word(record+8)==0xdu;
}
/* Kept out of line: inlined into the hook, the once-a-session setup costs the per-frame code about 800 bytes. */
__attribute__((noinline)) static void setup40(MdState*s,const MdVideoApi*v,const MdFrame*f){
    M40Dynamic*d=&s->d;MdProfile*p=&s->profile;
    if(s->magic!=M40_MAGIC||s->meta_crc!=md_crc32(s->programs,sizeof(*s)-offsetof(MdState,programs))||!sync_ok(s)||md_profile_validate(p)||p->cadence_us!=25000||p->rate_game!=3||p->rate_run!=1||p->data_count!=2){d->phase=M40_FAILED;d->status=17;return;}
    if(!frame_ok(s,f)||(*f->rate!=2&&*f->rate!=3))return;
    if(!source_header(d->header,f->source_header)){d->phase=M40_FAILED;d->status=16;return;}
#ifndef M40_HOST
    md_bind_eboot(&d->api,f->base);
#endif
    M40Runtime*r=d->api.game_malloc(sizeof(*r));if(!r){d->phase=M40_FAILED;d->status=1;return;}zero_bytes(r,sizeof(*r));d->runtime=r;
    if(pool_create(&d->setup.table,&d->api,&d->setup,&d->diag,MD_POOL_SIZE,4)||d->api.mtypeprotect(d->setup.table.va,MD_POOL_SIZE,0xb,0x12)||pool_create(&d->setup.code,&d->api,&d->setup,&d->diag,MD_POOL_SIZE,8)){setup_fail(s,5);return;}
    zero_bytes(d->setup.table.va,MD_POOL_SIZE);
    uint8_t*program=(uint8_t*)d->setup.code.va+M40_CODE_OFF;
    if(s2_decompress(s->blob,S2_BLOB_BYTES,program,S2_RAW_BYTES)||md_crc32(program,S2_RAW_BYTES)!=S2_RAW_CRC){setup_fail(s,21);return;}
    for(unsigned i=0;i<7;++i){
        M40Program*m=&s->programs[i];
        if((m->offset&255u)||!m->size||m->offset>S2_RAW_BYTES||m->size>S2_RAW_BYTES-m->offset||m->resource>1023u||m->lds_bytes>512u){setup_fail(s,21);return;}
        uint8_t*h=(uint8_t*)d->setup.code.va+i*512u;copy_bytes(h,d->header,304);put32(h+0x44,m->size);
        h[0x76]=2;h[0x10a]=2;put32(h+0xb4,(word(h+0xb4)&~1023u)|m->resource);put32(h+0xbc,0x984u|(m->lds_bytes?0x8000u:0u));
        r->shaders[i]=h;int rc=d->api.create_shader(&r->shaders[i],h,program+m->offset);
        if(r->shaders[i]&&r->shaders[i]!=h)r->shader_created=1;
        if(rc||!r->shaders[i]){setup_fail(s,21);return;}r->shader_created=1;
    }
    if(image_scatter_create(&d->setup.image,&d->api,&d->setup,&d->diag,&d->base_sc,p->image_bytes)){setup_fail(s,1);return;}
    const unsigned banks=p->group_limit==2?M40_BANKS:1u;
    r->images[0].data=d->setup.image.va;
    for(unsigned i=0;i<banks*2u-1u;++i){if(image_scatter_create(&r->extra[i],&d->api,&d->setup,&d->diag,&r->extra_sc[i],p->image_bytes)){setup_fail(s,7);return;}r->images[i+1].data=r->extra[i].va;}
    for(unsigned i=0;i<2;++i)if(image_scatter_create(&r->storage[i],&d->api,&d->setup,&d->diag,&r->storage_sc[i],i?M40_STORAGE1_BYTES:M40_STORAGE0_BYTES)){setup_fail(s,8);return;}
    uint8_t*blocks=r->storage[0].va,*input=r->storage[1].va,*offsets=blocks+M40_BLOCK_BYTES,*packet=input+M40_PACKET_OFFSET,*shifts=input+M40_SHIFT_OFFSET;
    shift_table((uint32_t*)shifts);
    for(unsigned page=0;page<(p->group_limit==2?(unsigned)M40_TABLES:1u);++page){
        const unsigned bank=page%banks;uint8_t*t=(uint8_t*)d->setup.table.va+page*0x1000u;
        if(md_set_output(t,(uintptr_t)r->images[bank*2].data,p)||md_set_output(t+0x800,(uintptr_t)r->images[bank*2+1].data,p)){setup_fail(s,12);return;}
        put64(t+0x100,(uintptr_t)t);put64(t+0x108,(uintptr_t)input);put64(t+0x110,(uintptr_t)offsets);
        put64(t+0x200,(uintptr_t)input);put64(t+0x208,(uintptr_t)offsets);put64(t+0x210,(uintptr_t)blocks);put32(t+0x220,M40_QF_BYTES);put32(t+0x224,1);
        put64(t+0x300,(uintptr_t)blocks);put64(t+0x308,(uintptr_t)shifts);put64(t+0x310,(uintptr_t)packet);put32(t+0x320,2);
        put64(t+0x900,(uintptr_t)(t+0x840));put64(t+0x908,(uintptr_t)packet);
        if(bind_packet(s,page,0,(uintptr_t)t,960,544)||bind_packet(s,page,S2_GATHER_TILES_INDEX,(uintptr_t)(t+0x100),960,544)||bind_packet(s,page,S2_ENCODE_TILES_INDEX,(uintptr_t)(t+0x200),960,544)||bind_packet(s,page,S2_SCAN_TILES_INDEX,(uintptr_t)(t+0x300),1024,8)||bind_packet(s,page,S2_COPY_TILES_INDEX,(uintptr_t)(t+0x300),960,544)||bind_packet(s,page,S2_HEADER_CRC_INDEX,(uintptr_t)(t+0x300),8,8)||bind_packet(s,page,S2_WRITE_WIRE_INDEX,(uintptr_t)(t+0x900),1920,1080)){setup_fail(s,12);return;}
    }
    v->set_attr(&r->attr,p->video_format,p->video_tiling,1920,1080,0,0,0);
    r->register_attempted=1;d->register_rc=v->register_buffers((int32_t)f->handle,1,2,r->images,(int32_t)(banks*2u),&r->attr,0,0);
    if(d->register_rc){setup_fail(s,10);return;}
    r->registered=1;d->reg_handle=f->handle;d->rate_stock=*f->rate;d->rate_valid=1;d->since_flip=2;d->phase=M40_READY;
}
static int rate40(MdState*s,const MdFrame*f,int wanted){
    M40Dynamic*d=&s->d;const MdProfile*p=&s->profile;uint8_t seen=*f->rate;
    if(!d->rate_valid)return 0;
    /* The game passes interval - 1 to the video library's flip rate on
     * every frame. The interval counts refreshes: 3 is 40 fps at 120 Hz,
     * 1 shows each game or data picture for one refresh. */
    if(!frame_ok(s,f)||!f->setup_request){
        if(d->since_flip>=2){
            if((d->rate_owned&&(seen==p->rate_run||seen==p->rate_game))||
               (d->game_owned&&seen==p->rate_game))*f->rate=d->rate_stock;
            else if(seen!=d->rate_stock&&seen!=0xff){d->status=23;if(d->runtime)d->runtime->stop=1;}
            /* The game owns its auto reset; do not turn 0xff into a forced
             * 40FPS interval when the output is no longer120Hz. */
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
static void group40(MdState*s,const MdVideoApi*v,const MdFrame*f,const uint8_t*mv,const uint8_t*z){
    M40Dynamic*d=&s->d;M40Runtime*r=d->runtime;const unsigned page=s->profile.group_limit==2?d->groups%M40_TABLES:0,bank=page%M40_BANKS;
    const unsigned passes=M40_PROBE_PASSES?M40_PROBE_PASSES:7;
    if(reserve_dwords(f->dcb,passes*(MD_PASS_BYTES/4)+(2+M40_DATA_FIRST)*64)){d->status=22;r->stop=1;return;}
    uint8_t*t=(uint8_t*)d->setup.table.va+page*0x1000u;copy32(t,mv);copy32(t+0x20,z);
    MdProfile*p=&s->profile;put32(t+0x60,p->scale_x);put32(t+0x64,p->scale_y);put32(t+0x68,960);put32(t+0x6c,540);put32(t+0x70,p->flags);
    put32(t+0x74,p->header_static[0]);put32(t+0x78,p->header_static[1]);put32(t+0x7c,(p->header_static[2]&0xffff0000u)|((d->frames&255u)<<8)|((d->frames^255u)&255u));
    put32(t+0x118,d->frames);put32(t+0x11c,0);put32(t+0x218,d->frames);put32(t+0x21c,0);put32(t+0x318,d->frames);put32(t+0x31c,0);
    uint32_t w0=(p->header_static[0]&~0x00f00000u)|0x00400000u,w1=p->header_static[1];
#if M40_DATA_FIRST
    /* The base header carries lead 1 (profile); the detail header keeps lead 2 in bits 66-67. */
    uint32_t w2=((p->header_static[2]&0xcf000000u)|0x2d000000u)|((d->frames&255u)<<16)|(0xa0u<<8);
#else
    uint32_t w2=((p->header_static[2]&0xff000000u)|0x0d000000u)|((d->frames&255u)<<16)|(0xa0u<<8);
#endif
    w2|=crc8(w0,w1,w2);
    put32(t+0x910,w0);put32(t+0x914,w1);put32(t+0x918,w2);
    for(unsigned i=0;i<passes;++i){unsigned id=(i==1||i==2)?3u-i:i;d->since_flip=0;if(md_append_no_flip(f->dcb,s->pre,r->packets[page][id],s->post)){d->status=22;r->stop=1;return;}++d->dispatches;}
#if M40_PROBE_PASSES
    /* Diagnostic build only: no extra presents, no repeated writes, backing
     * retained. A later normally rendered game frame witnesses queue progress. */
    v->dirty(f->ctx);++d->groups;r->stop=1;return;
#endif
    for(unsigned i=0;i<2;++i){uint32_t*rc=v->flip(f->dcb,f->handle,2+bank*2+i,f->mode,-1);v->dirty(f->ctx);if(!rc){d->status=13;r->stop=1;return;}++d->flips;}
    ++d->groups;if(p->group_limit==1)r->stop=1;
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
    const uint8_t*mv=game_desc(f->base,0xd6fabe0),*z=game_desc(f->base,0xbf1a428);
    int descriptors=mv&&z&&input_size_ok(mv,&s->profile)&&input_size_ok(z,&s->profile);
    int good=frame_ok(s,f);if(!good){++d->mode_skips;d->runtime->stop=1;}if(!descriptors)++d->descriptor_skips;
    int allowed=watch_allows(d);
    int wanted=allowed&&f->setup_request&&f->run_request&&!d->runtime->stop&&good&&descriptors;
    if(rate40(s,f,wanted))group40(s,v,f,mv,z);
    watch40(d,f,!d->since_flip); /* since_flip is 0 only when this flip queued a group */
    if(!f->setup_request&&d->since_flip>=M40_DRAIN_FRAMES&&!d->rate_owned&&!d->game_owned){
        d->unregister_rc=v->unregister_buffers((int32_t)d->reg_handle,1);
        if(d->unregister_rc){d->status=11;d->phase=M40_FAILED;return;}
        d->phase=M40_STOPPED; // retain backing until process exit; no unverified GPU-fence inference
    }
}
#if M40_DATA_FIRST
/* One hooked game flip: our frame work first, then the game's flip with its own
 * arguments; its return value goes back to the game unchanged. */
static uint32_t*hook_order(MdState*s,const MdVideoApi*v,const MdFrame*f,uint32_t index,int64_t arg){
    tick40(s,v,f);return v->flip(f->dcb,f->handle,index,f->mode,arg);
}
#endif
#ifndef M40_HOST
#define M40_CODE_AT 0x8f69610 /* where stub.ld places md_hook */
static uintptr_t game_base(void){uintptr_t entry;__asm__ volatile("leaq md_hook(%%rip), %0":"=r"(entry));return entry-UINT64_C(M40_CODE_AT);}
static int read120(M40Dynamic*d,uintptr_t base,uint32_t handle,uint64_t*now){
    if(d->output_stop||!handle)return 0;
    if(!d->output_limit_ticks){uint64_t(*freq)(void)=(uint64_t(*)(void))(base+0x8f67540);d->output_limit_ticks=freq()/500u;if(!d->output_limit_ticks){d->output_stop=1;return 0;}}
    _Alignas(16) uint8_t record[128];for(unsigned i=0;i<128;++i)record[i]=i<48?0:0xa5;
    uint64_t(*tsc)(void)=(uint64_t(*)(void))(base+0x8f665c0);int(*status)(int32_t,void*)=(int(*)(int32_t,void*))(base+0x8f678a0);
    uint64_t begin=tsc();int rc=status((int32_t)handle,record);uint64_t end=tsc();*now=begin;
    return output120_result(d,record,rc,begin,end);
}
uint32_t*md_hook_impl(void*ctx,void*dcb,uint32_t handle,uint32_t index,uint32_t mode,int64_t arg){
    uintptr_t base=game_base();uint32_t*(*flip)(void*,uint32_t,uint32_t,uint32_t,int64_t)=(uint32_t*(*)(void*,uint32_t,uint32_t,uint32_t,int64_t))(base+0x8f69210);
#if !M40_DATA_FIRST
    uint32_t*original=flip(dcb,handle,index,mode,arg);if(!original)return original;
#endif
    MdState*s=(MdState*)(base+0xe7c54e8);MdVideoApi v={
      (void(*)(MdVideoAttribute*,uint64_t,uint32_t,uint32_t,uint32_t,uint64_t,uint32_t,uint64_t))(base+0x8f678d0),
      (int(*)(int32_t,int32_t,int32_t,MdVideoBuffer*,int32_t,MdVideoAttribute*,int32_t,void*))(base+0x8f678e0),
      (int(*)(int32_t,int32_t))(base+0x8f67990),flip,(void(*)(void*))(base+0x229c80)};
    MdFrame f={base,ctx,dcb,handle,mode,*(const uint32_t*)(base+0xe3bd530),*(const uint32_t*)(base+0xe7bbac4),*(const uint32_t*)(base+0xe3be220),
      *(const uint8_t*)(base+0xe7bbaac),*(const uint8_t*)(base+0xe7bba94),*(const uint8_t*)(base+M40_SETUP_OFF),*(const uint8_t*)(base+M40_RUN_OFF),
      (uint8_t*)(base+0xe7bbb08),(const uint8_t*)(base+0xa3f0d28),0,0};
    if(handle==f.expected_handle)f.hz120=(uint8_t)read120(&s->d,base,handle,&f.now);
#if M40_DATA_FIRST
    return hook_order(s,&v,&f,index,arg);
#else
    tick40(s,&v,&f);return original;
#endif
}
#endif

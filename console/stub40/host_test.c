/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
#define M40_HOST 1
#include "entry.c"
#ifndef M40_STATE_FILE
#define M40_STATE_FILE "out/state.bin"
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define M40_HUD 1   /* fixed: every build sends HUD records; one fence below still reads it */

static const char *room_said="";
static struct Owned { void *p; size_t n; } owned[64];
static unsigned nowned, shader_calls, register_calls, flip_calls, game_flips, unregister_calls;
static uint8_t dcb[0x40];static _Alignas(16) uint8_t commands[8192];
static uintptr_t data_flip_cursor[2],game_flip_cursor;static unsigned data_flips_at_game_flip;
/* The index the test expects the game's own flip to carry (-1: the game's own index, below 2); a pieces picture index is accepted only when a test names it. */
static int64_t expect_game_index=-1;static uint32_t last_game_shown;static unsigned fail_data_flip,fail_second_flip,registered_count;
/* 1 while a test expects a group of two pick pictures: the data picture's flip first, then the bank's first picture (pick picture A). */
static unsigned expect_two;
static void *keep(void *p,size_t n){assert(p&&nowned<64);owned[nowned++]=(struct Owned){p,n};return p;}
static int reserve(void **p,size_t n,int flags,size_t a){assert(n==MD_POOL_SIZE&&a==MD_ALIGN&&flags==0);*p=keep(aligned_alloc(a,n),n);return 0;}
static uint64_t direct_size(void){return UINT64_C(0x355600000);}
static int allocate(int64_t a,int64_t b,size_t n,size_t align,int type,int64_t *phys){
    assert(!a&&b==(int64_t)direct_size()&&n==MD_POOL_SIZE&&align==MD_ALIGN&&type==0xb);
    *phys=(int64_t)(nowned+1);return 0;
}
static int map(void **p,size_t n,int prot,int flags,int64_t phys,size_t align){
    assert(*p&&n==MD_POOL_SIZE&&prot==0xf3&&flags==0x10&&phys&&align==MD_ALIGN);return 0;
}
static int unmap(void *p,size_t n){(void)p;(void)n;return 0;}
static int release(int64_t phys,size_t n){assert(phys&&n==MD_POOL_SIZE);return 0;}
static int typeprotect(void *p,size_t n,int type,int prot){
    assert(p&&n==MD_POOL_SIZE&&type==0xb&&prot==0x12);return 0;
}
static int shader(void **obj,const void *hdr,const void *code){
    assert(*obj==hdr&&hdr&&code);++shader_calls;*obj=(void*)code;return 0;
}
static void *game_malloc(size_t n){return keep(malloc(n),n);}
static void game_free(void *p){
    for(unsigned i=0;i<nowned;++i)if(owned[i].p==p){free(p);owned[i].p=0;return;}
    assert(!"unowned free");
}
static int protect(const void *p,size_t n,int prot){(void)p;(void)n;(void)prot;assert(0);return -1;}
static int query(const void *p,int flags,void *out,size_t n){
    assert(flags==0&&n==0x48);
    for(unsigned i=0;i<nowned;++i)if(owned[i].p&&(uintptr_t)p>=(uintptr_t)owned[i].p&&
        (uintptr_t)p<(uintptr_t)owned[i].p+owned[i].n){
        MdVirtualQueryInfo *q=out;q->start=owned[i].p;q->end=(uint8_t*)owned[i].p+owned[i].n;
        q->prot=0xf3;q->flags=0x12;return 0;
    }
    assert(!"query outside allocation");return -1;
}
static const MdApi api={reserve,direct_size,allocate,map,unmap,release,
                        typeprotect,shader,game_malloc,game_free,protect,query};
static void attribute(MdVideoAttribute *p,uint64_t fmt,uint32_t tile,uint32_t w,uint32_t h,
                      uint64_t o,uint32_t d,uint64_t clear){
    assert(p&&fmt==UINT64_C(0x8100070422000000)&&tile==0&&w==GFG_WIDTH&&h==GFG_HEIGHT&&!o&&!d&&!clear);
}
static int register_buffers(int32_t handle,int32_t set,int32_t start,MdVideoBuffer *b,int32_t count,
                            MdVideoAttribute *attr,int32_t category,void *option){
    assert(handle==42&&set==1&&start==2&&count==M40_PICTURES&&b&&attr&&!category&&!option);registered_count=count;
    /* every registered picture is its own 64 KiB-aligned allocation */
    for(int i=0;i<count;++i){assert(b[i].data&&!((uintptr_t)b[i].data&0xffff));for(int j=0;j<i;++j)assert(b[j].data!=b[i].data);}
    ++register_calls;return 0;
}
static int unregister_buffers(int32_t handle,int32_t set){assert(handle==42&&set==1);++unregister_calls;return 0;}
#if GFG_GROUP != 1
static unsigned wire_index[4], wire_count, reject_slot;
#endif
static uint32_t *flip(void *dcb,uint32_t handle,uint32_t index,uint32_t mode,int64_t arg){
    static uint32_t result=1,game_result=2;
    if(arg!=-1){   /* the game's own flip (data-first order only): its own index and argument */
        assert(dcb&&handle==42&&mode==9&&arg==0x1234567890ll);
        if(expect_game_index>=0)assert(index==(uint32_t)expect_game_index);else assert(index<2);
        last_game_shown=index;game_flip_cursor=(uintptr_t)dcb_u64(dcb,0x10);data_flips_at_game_flip=flip_calls;++game_flips;return &game_result;}
#if GFG_GROUP != 1
    assert(dcb&&handle==42&&mode==9&&wire_count<3&&index>=2&&index<2+registered_count);
    if(reject_slot==wire_count+1u)return 0;
    wire_index[wire_count++]=index;
#else
    /* group g shows bank g%M40_BANKS: base index 2+bank*2, then detail 3+bank*2 */
    assert(dcb&&handle==42&&index==2u+((flip_calls/2u)%M40_BANKS)*2u+((flip_calls&1u)^expect_two)&&mode==9&&arg==-1);
    if(fail_data_flip){fail_data_flip=0;return 0;}   /* a refused data flip, on request */
    if(fail_second_flip&&(flip_calls&1u)){fail_second_flip=0;return 0;}   /* a refused detail flip, on request */
    data_flip_cursor[flip_calls&1u]=(uintptr_t)dcb_u64(dcb,0x10);
#endif
    ++flip_calls;return &result;
}
static void dirty(void *ctx){assert(ctx==(void*)0x1234);}
/* The fake flip queue: a script of (GPU, screen) readings, one per read; the last one repeats. A fake clock that
 * moves 1 ms per sleep. */
static unsigned queue_script[40][2],queue_steps,queue_reads,sleeps;static int queue_rc_next;static uint64_t clock_now;
static int flip_status(int32_t handle,void *out){
    assert(handle==42&&out&&!((uintptr_t)out&15));uint8_t *r=out;for(unsigned i=0;i<64;++i)assert(!r[i]);
    if(queue_rc_next)return queue_rc_next;
    const unsigned at=queue_steps?(queue_reads<queue_steps?queue_reads:queue_steps-1):0;++queue_reads;
    put32(r+48,queue_steps?queue_script[at][0]:0);put32(r+52,queue_steps?queue_script[at][1]:1);put32(r+56,UINT32_MAX);return 0;
}
static int sleep_us(uint32_t us){assert(us==1000);++sleeps;clock_now+=1000;return 0;}
static uint64_t tsc(void){return clock_now;}
/* The game's wait-until-safe call: counts calls, keeps the index and the command cursor of the last one, refuses on request. */
static unsigned safe_calls,safe_refuse;static uint32_t safe_index;static uintptr_t safe_cursor;
static uint32_t *wait_safe(void *dcbp,uint32_t handle,uint32_t index){
    static uint32_t ok=1;assert(dcbp==dcb&&handle==42);++safe_calls;safe_index=index;safe_cursor=(uintptr_t)dcb_u64(dcb,0x10);
    if(safe_refuse){safe_refuse=0;return 0;}return &ok;
}
static const MdVideoApi video={attribute,register_buffers,unregister_buffers,flip,dirty,flip_status,sleep_us,tsc,wait_safe};
/* A mock game image, so the real per-frame path (tick40, hook_order) runs on the host: the two descriptor
 * roots (motion M40_MV_SLOT, depth M40_Z_SLOT) lead through rt+8 -> tex+0x28 -> mem+0x18 to a 32-byte descriptor
 * whose size words are the profile's. */
/* The game's copy of the camera in a fake game: a pattern that depends on a seed, for the tests to find in the
 * table page of the group that read it. */
static void fake_camera(uintptr_t game,unsigned seed){uint8_t *c=(uint8_t*)game+M40_CAMERA_OFF;for(unsigned i=0;i<M40_CAMERA_BYTES;++i)c[i]=(uint8_t)(i*7u+seed*13u+3u);}
static int camera_is(const uint8_t *page,unsigned seed){for(unsigned i=0;i<M40_CAMERA_BYTES;++i)if(page[M40_CAMERA_PAGE+i]!=(uint8_t)(i*7u+seed*13u+3u))return 0;return 1;}
_Static_assert(M40_CAMERA_OFF>M40_MV_SLOT+0x100,"the fake game reaches the camera");
/* A game with a camera and no pictures (every root is empty): what a frame has when a test names no other. */
static uintptr_t bare_game(void){static uint8_t *g;if(!g){g=calloc(1,M40_CAMERA_OFF+M40_CAMERA_BYTES);assert(g);}fake_camera((uintptr_t)g,0);return (uintptr_t)g;}
static uintptr_t fake_game(const MdProfile *p){
    uint8_t *g=calloc(1,M40_CAMERA_OFF+M40_CAMERA_BYTES);assert(g);fake_camera((uintptr_t)g,0);
    static const uintptr_t roots[2]={M40_MV_SLOT,M40_Z_SLOT};
    for(unsigned i=0;i<2;++i){
        uintptr_t *rt=calloc(8,8),*tex=calloc(8,8),*mem=calloc(8,8);uint8_t *desc=calloc(1,32);assert(rt&&tex&&mem&&desc);
        put32(desc+4,p->in_d1_value);put32(desc+8,p->in_d2_value);desc[0]=(uint8_t)(0x11*(i+1));
        mem[3]=(uintptr_t)desc;tex[5]=(uintptr_t)mem;rt[1]=(uintptr_t)tex;memcpy(g+roots[i],&rt,sizeof rt);
    }
    /* The HUD picture's root, with the descriptor words the game's own picture has. */
    {uintptr_t *rt=calloc(8,8),*tex=calloc(8,8),*mem=calloc(8,8);uint8_t *desc=calloc(1,32);assert(rt&&tex&&mem&&desc);
     static const uint32_t probe[8]={0xfbdbf800u,0xc3800000u,0x021bc3bfu,0x91b00facu,0x1234u,0x5678u,0x9abcu,0xdef0u};
     for(unsigned i=0;i<8;++i)put32(desc+4*i,probe[i]);
     mem[3]=(uintptr_t)desc;tex[5]=(uintptr_t)mem;rt[1]=(uintptr_t)tex;const uintptr_t at=M40_HUD_SLOT;memcpy(g+at,&rt,sizeof rt);}
#if M40_SCENE
    /* The root of the game's picture without the HUD, with the descriptor words the game's own picture has. */
    {uintptr_t *rt=calloc(8,8),*tex=calloc(8,8),*mem=calloc(8,8);uint8_t *desc=calloc(1,32);assert(rt&&tex&&mem&&desc);
     static const uint32_t probe[8]={0xfbe0e700u,0xc2400000u,0x021bc3bfu,0x91b003acu,0x2345u,0x6789u,0xabcdu,0xef01u};
     for(unsigned i=0;i<8;++i)put32(desc+4*i,probe[i]);
     mem[3]=(uintptr_t)desc;tex[5]=(uintptr_t)mem;rt[1]=(uintptr_t)tex;const uintptr_t at=M40_SCENE_SLOT;memcpy(g+at,&rt,sizeof rt);}
#endif
    return (uintptr_t)g;
}
static void file(const char *path,void *p,size_t n){
    FILE *f=fopen(path,"rb");assert(f&&fread(p,1,n,f)==n&&fgetc(f)==EOF);fclose(f);
}
static void source_fixture(uint8_t *p){
    for(unsigned i=0;i<300;++i)p[i]=(uint8_t)(i*73u+19u);
    static const unsigned rel[]={8,0x20,0x28,0xe0,0xe8,0xf0,0xf8,0x100};
    for(unsigned i=0;i<8;++i)put64(p+rel[i],0x20u+0x10u*i);
    put64(p+0x10,0);put32(p+0x94,0);
    p[300]=0xb7;p[301]=0xda;p[302]=0xbd;p[303]=0xf9;
    assert(md_crc32(p,304)==0xcb990eecu);
    for(unsigned i=0;i<8;++i){uint64_t at=(uintptr_t)p+rel[i];put64(p+rel[i],at+0x20u+0x10u*i);}
}
static uint8_t bit(uint32_t a,uint32_t b,uint32_t c,unsigned i){
    uint32_t w=i<32?a:i<64?b:c;return (uint8_t)((w>>(31-(i&31)))&1);
}
static unsigned field(uint32_t a,uint32_t b,uint32_t c,unsigned at,unsigned n){
    unsigned v=0;for(unsigned i=0;i<n;++i)v=(v<<1)|bit(a,b,c,at+i);return v;
}
/* The function table lives in the runtime block: setup copies it from here. */
#define HOST_API(s) (m40_host_api=&api)
/* The game's own interval is 120 / fps once something has given it 120 Hz output: 3 at 40 fps. */
static MdState *fresh(void){
    MdState *s=calloc(1,sizeof(*s));assert(s);
    file(M40_STATE_FILE,s,sizeof(*s));HOST_API(s);return s;
}
static MdFrame frame(uint8_t *rate,const uint8_t *src,uint32_t cadence,uint8_t hz120){
    memset(dcb,0,sizeof dcb);put64(dcb+0x10,(uintptr_t)commands);put64(dcb+0x18,(uintptr_t)(commands+sizeof(commands)));
    MdFrame f={.ctx=(void*)0x1234,.dcb=dcb,.handle=42,.mode=9,.expected_handle=42,
        .screen_count=2,.cadence=cadence,.second_output=0,.hdr_format=0x18,
        .setup_request=1,.run_request=1,.rate=rate,.source_header=src,.hz120=hz120,.base=bare_game()};
    return f;
}
static void rate_cases(void){
    uint8_t src[304];source_fixture(src);
    /* 1. 120 Hz output but the game still capped at 30 fps: interval 4. Setup must refuse, allocate nothing
     *    and write nothing. */
    {MdState *s=fresh();uint8_t rate=4;MdFrame f=frame(&rate,src,33333,1);
     for(unsigned i=0;i<300;++i)tick40(s,&video,&f);
     assert(s->d.phase==M40_NEW&&s->d.status==0&&rate==4&&nowned==0&&register_calls==0&&shader_calls==0);
     assert(s->d.frames==300);free(s);}
    /* 2. 40 fps but the interval still counts 60 Hz refreshes: interval 1. Refuse. */
    {MdState *s=fresh();uint8_t rate=1;MdFrame f=frame(&rate,src,25000,1);
     for(unsigned i=0;i<10;++i)tick40(s,&video,&f);
     assert(s->d.phase==M40_NEW&&rate==1&&nowned==0);free(s);}
    /* 3. output not 120 Hz (enum != 0xd): refuse even with interval 3. */
    {MdState *s=fresh();uint8_t rate=3;MdFrame f=frame(&rate,src,25000,0);
     for(unsigned i=0;i<10;++i)tick40(s,&video,&f);
     assert(s->d.phase==M40_NEW&&rate==3&&nowned==0);free(s);}
    /* 4. The game's "work the interval out again" value 0xff seen at setup time: wait, write nothing. */
    {MdState *s=fresh();uint8_t rate=0xff;MdFrame f=frame(&rate,src,25000,1);
     for(unsigned i=0;i<10;++i)tick40(s,&video,&f);
     assert(s->d.phase==M40_NEW&&rate==0xff&&nowned==0);free(s);}
    /* 5. Interval 3, frame time 25000, 120 Hz: set up and run. */
    MdState *s=fresh();uint8_t rate=3;MdFrame f=frame(&rate,src,25000,1);
    setup40(s,&video,&f);
    assert(s->d.phase==M40_READY&&s->d.status==0&&s->d.rate_stock==3&&register_calls==1&&shader_calls==M40_PROGRAMS);
    assert(rate40(s,&f,1)==0&&rate==1);            /* RUN: interval 1 for the data pictures */
    assert(rate40(s,&f,1)==0);assert(rate40(s,&f,1)==1);
    uint8_t mv[32]={0},z[32]={0};s->d.frames=91;group40(s,&video,&f,mv,z);
    assert(s->d.groups==1&&flip_calls==2&&s->d.flips==2&&s->d.dispatches==7);
    /* Header fields as the PC reads them. Base: magic, version 2, lead (1 = the pair belongs to the next game
     * picture, data-first order; 2 otherwise), header check over the first 72 bits, counter and its inverse.
     * Detail: version 4, lead always 2, counter, check over 88 bits. */
    {const uint8_t *tb=M40_SYS(&s->d)->setup.table.va;uint32_t a=word(tb+0x74),b=word(tb+0x78),c=word(tb+0x7c);uint8_t crc=0;
     for(unsigned i=0;i<72;++i){crc^=(uint8_t)(bit(a,b,c,i)<<7);crc=(crc&0x80)?(uint8_t)((crc<<1)^7):(uint8_t)(crc<<1);}
     assert(field(a,b,c,0,8)==0xd7&&field(a,b,c,8,4)==2&&field(a,b,c,12,4)==8&&field(a,b,c,16,12)==960&&field(a,b,c,28,12)==540);
     assert(field(a,b,c,40,13)==2560&&field(a,b,c,53,13)==1440&&field(a,b,c,66,2)==1u&&field(a,b,c,68,4)==0);
     assert(field(a,b,c,72,8)==crc&&field(a,b,c,80,8)==91&&(field(a,b,c,80,8)^field(a,b,c,88,8))==0xff);
     a=word(tb+0x910);b=word(tb+0x914);c=word(tb+0x918);
     assert(field(a,b,c,0,8)==0xd7&&field(a,b,c,8,4)==4&&field(a,b,c,12,4)==8&&field(a,b,c,16,12)==960&&field(a,b,c,28,12)==540);
     assert(field(a,b,c,40,13)==2560&&field(a,b,c,53,13)==1440&&field(a,b,c,66,2)==2&&field(a,b,c,68,4)==13&&field(a,b,c,72,8)==91);
     assert(field(a,b,c,80,2)==2&&field(a,b,c,82,2)==2&&field(a,b,c,84,4)==0&&field(a,b,c,88,8)==crc8(a,b,c));}
    /* Rotation. Pictures: group g uses bank g%M40_BANKS, so a bank comes round again only after M40_BANKS-1
     * other groups (the pictures of a group still on screen or queued are never written). Table pages: group g
     * writes page g%M40_TABLES and names only that page in its seven passes, so a page comes round again only
     * after M40_TABLES-1 other groups: the hooks of the next two frames, which the game may record before the
     * GPU has run this group's passes, write other pages. */
    _Static_assert(M40_TABLES>=3&&M40_TABLES%M40_BANKS==0,"a page must outlast the two frames the hook can be ahead, and fix its picture bank");
    {uint8_t *table=M40_SYS(&s->d)->setup.table.va;static uint8_t before[M40_TABLES*0x1000];unsigned last_use[M40_TABLES],last_bank[M40_BANKS];
     for(unsigned b=0;b<M40_TABLES;++b)last_use[b]=b==0?0:~0u;
     for(unsigned b=0;b<M40_BANKS;++b)last_bank[b]=b==0?0:~0u;
     for(unsigned b=0;b<M40_BANKS;++b)for(unsigned c=0;c<b;++c)assert(s->d.runtime->images[b*2].data!=s->d.runtime->images[c*2+1].data);
     for(unsigned b=0;b<M40_TABLES;++b)for(unsigned c=0;c<b;++c)
        for(unsigned id=0;id<7;++id)assert(memcmp(s->d.runtime->packets[b][id]+8,s->d.runtime->packets[c][id]+8,8));
     for(unsigned g=1;g<2*M40_TABLES+2;++g){
        unsigned page=g%M40_TABLES,bank=g%M40_BANKS;uint8_t *t=table+page*0x1000u;
        put64(dcb+0x10,(uintptr_t)commands);memset(commands,0,sizeof commands);memcpy(before,table,sizeof before);
        fake_camera(f.base,g);s->d.frames=91+g;group40(s,&video,&f,mv,z);
        assert(s->d.groups==g+1&&flip_calls==2*(g+1));
        /* the camera the game had on this frame is in this group's page, and the page before still has its own */
        assert(camera_is(t,g)&&(g<2||camera_is(table+((g-1)%M40_TABLES)*0x1000u,g-1)));
        for(unsigned b=0;b<M40_TABLES;++b)if(b!=page)assert(!memcmp(before+b*0x1000u,table+b*0x1000u,0x1000));
        assert((word(t+0x7c)>>8&255u)==((91+g)&255u)&&word(t+0x118)==91+g&&word(t+0x218)==91+g&&word(t+0x318)==91+g);
        static const unsigned arg_off[7]={0,0x200,0x100,0x300,0x300,0x300,0x900};   /* by pass id */
        for(unsigned i=0;i<7;++i){unsigned id=(i==1||i==2)?3u-i:i;const uint8_t *pk=commands+i*MD_PASS_BYTES+MD_PRE_BYTES;
            assert(!memcmp(pk,s->d.runtime->packets[page][id],MD_DISPATCH_BYTES));
            assert(((uint64_t)word(pk+8)|((uint64_t)word(pk+12)<<32))==(uintptr_t)t+arg_off[id]);}
        /* the output pictures named by this page are this group's bank's two registered pictures */
        assert(word(t+0x40)==(s->profile.out_desc[0]|(uint32_t)((uintptr_t)s->d.runtime->images[bank*2].data>>8)));
        assert(word(t+0x840)==(s->profile.out_desc[0]|(uint32_t)((uintptr_t)s->d.runtime->images[bank*2+1].data>>8)));
        if(last_use[page]!=~0u)assert(g-last_use[page]==M40_TABLES);last_use[page]=g;
        if(last_bank[bank]!=~0u)assert(g-last_bank[bank]==M40_BANKS);last_bank[bank]=g;}
    }
    s->d.groups=1;
    /* Data-first order, through the real hook_order: every hooked game flip ends with exactly one game flip (its
     * own index and argument, its return value handed back); when a group runs, the seven passes and both data
     * flips are queued before it. */
    {MdState *o=fresh();uint8_t orate=3;MdFrame of=frame(&orate,src,25000,1);of.base=fake_game(&o->profile);
     o->d.groups=flip_calls/2;unsigned data0=flip_calls,game0=game_flips;uintptr_t at=(uintptr_t)commands;
     for(unsigned call=0;call<6;++call){
        uint32_t *rv=hook_order(o,&video,&of,call&1u,0x1234567890ll);
        assert(rv&&*rv==2&&game_flips==game0+call+1&&o->d.frames==call+1&&o->d.status==0);
        if(call<2){   /* setup, then the interval must read 1 on two hooked frames: game flip alone */
            assert(o->d.phase==M40_READY&&orate==1&&flip_calls==data0&&game_flip_cursor==at);
        }else{        /* a group: 7 passes, base flip, detail flip, then the game's flip */
            unsigned g=call-2;at+=7*MD_PASS_BYTES;
            assert(flip_calls==data0+2*(g+1)&&data_flips_at_game_flip==flip_calls);
            assert(data_flip_cursor[0]==at&&data_flip_cursor[1]==at&&game_flip_cursor==at);
            assert(o->d.dispatches==7*(g+1)&&o->d.flips==2*(g+1));
            const uint8_t *tb=(const uint8_t*)M40_SYS(&o->d)->setup.table.va+((data0/2+g)%M40_TABLES)*0x1000u;
            assert(tb[0]==0x11&&tb[0x20]==0x22&&(word(tb+0x7c)>>8&255u)==call+1);
        }
     }
     /* room: three flips' worth is reserved before anything is appended; 4 bytes short appends nothing */
     put64(dcb+0x10,(uintptr_t)commands);put64(dcb+0x18,(uintptr_t)(commands+7*MD_PASS_BYTES+3*64*4-4));
     unsigned before=flip_calls;uint32_t *rv=hook_order(o,&video,&of,0,0x1234567890ll);
     /* pieces builds: no data on this frame, counted, and no stop */
     assert(rv&&*rv==2&&flip_calls==before&&o->d.status==0&&!o->d.runtime->stop&&o->d.room_skips==1&&dcb_u64(dcb,0x10)==(uintptr_t)commands);
     free(o);}
    s->d.since_flip=1;assert(!rate40(s,&f,0)&&rate==1); /* two hooked frames before returning */
    s->d.since_flip=2;assert(!rate40(s,&f,0)&&rate==3&&!s->d.rate_owned&&s->d.game_owned);
    rate=0xff;assert(!rate40(s,&f,0)&&rate==3&&s->d.status==0); /* 0xff is the game working it out again */
    rate=4;assert(!rate40(s,&f,1)&&rate==4&&s->d.status==23&&s->d.runtime->stop); /* foreign: stop */
    s->d.status=0;s->d.runtime->stop=0;rate=3;
    f.hz120=0;s->d.since_flip=2;assert(!rate40(s,&f,0)&&rate==3&&!s->d.game_owned); /* mode loss: stock 3 */
    f.hz120=1;assert(!rate40(s,&f,0)&&rate==3&&s->d.game_owned);
    f.setup_request=0;s->d.since_flip=2;assert(!rate40(s,&f,0)&&rate==3&&!s->d.game_owned&&!s->d.rate_owned);
    /* Setup switch off after data has run: the interval goes back after 2 hooked frames, but the
     * pictures stay registered until M40_DRAIN_FRAMES hooked frames have passed without a data group, so no queued
     * or showing flip names them. Then exactly one unregister. */
    {MdState *o=fresh();uint8_t orate=3;MdFrame of=frame(&orate,src,25000,1);of.base=fake_game(&o->profile);
     o->d.groups=flip_calls/2;unsigned u0=unregister_calls,groups0=o->d.groups;
     for(unsigned i=0;i<4;++i)tick40(o,&video,&of);                 /* setup, interval 1 twice, two groups */
     assert(o->d.phase==M40_READY&&o->d.groups==groups0+2&&orate==1&&o->d.since_flip==0);
     of.setup_request=0;
     for(unsigned i=1;i<M40_DRAIN_FRAMES;++i){put64(dcb+0x10,(uintptr_t)commands);tick40(o,&video,&of);
        assert(o->d.phase==M40_READY&&unregister_calls==u0&&o->d.since_flip==i&&o->d.groups==groups0+2);
        assert(i<2?orate==1:(orate==3&&!o->d.rate_owned&&!o->d.game_owned));}
     tick40(o,&video,&of);assert(o->d.phase==M40_STOPPED&&unregister_calls==u0+1&&o->d.status==0&&orate==3);
     tick40(o,&video,&of);assert(o->d.phase==M40_STOPPED&&unregister_calls==u0+1);free(o);}
    /* Another patch changes the game's frame time while data is on: an fps unlocker that runs the pause menu at
     * 120 frames a second writes 8,333 there and 0xff to the interval, and 25,000 and 0xff when play is back.
     * Data waits and nothing stops; data is back on the third hooked frame after the frame time is. */
    {MdState *o=fresh();uint8_t orate=3;MdFrame of=frame(&orate,src,25000,1);of.base=fake_game(&o->profile);
     o->d.groups=flip_calls/2;unsigned groups0=o->d.groups;
     for(unsigned i=0;i<4;++i)tick40(o,&video,&of);                 /* setup, interval 1 twice, two groups */
     assert(o->d.phase==M40_READY&&o->d.groups==groups0+2&&orate==1&&!o->d.mode_skips);
     of.cadence=8333;orate=0xff;put64(dcb+0x10,(uintptr_t)commands);tick40(o,&video,&of);    /* the menu opens */
     assert(!o->d.runtime->stop&&!o->d.status&&o->d.groups==groups0+2&&orate==0xff&&o->d.mode_skips==1);
     orate=1;tick40(o,&video,&of);        /* the game has worked out 1; it reads as ours: the game's 3 goes back */
     assert(orate==3&&!o->d.rate_owned&&!o->d.game_owned&&!o->d.runtime->stop&&!o->d.status);
     orate=1;                             /* worked out again: now it is the other patch's and is left alone */
     for(unsigned i=0;i<300;++i)tick40(o,&video,&of);
     assert(o->d.phase==M40_READY&&orate==1&&!o->d.runtime->stop&&!o->d.status&&o->d.groups==groups0+2);
     of.cadence=25000;orate=0xff;                                   /* play is back */
     for(unsigned i=0;i<4;++i){put64(dcb+0x10,(uintptr_t)commands);tick40(o,&video,&of);}
     assert(o->d.groups==groups0+4&&orate==1&&!o->d.since_flip&&!o->d.runtime->stop&&!o->d.status);
     /* The video output itself changing is still the end of the data until the game restarts. */
     of.hz120=0;put64(dcb+0x10,(uintptr_t)commands);tick40(o,&video,&of);
     assert(o->d.runtime->stop&&o->d.groups==groups0+4);free(o);}
    for(unsigned i=0;i<nowned;++i)free(owned[i].p);
    free(s);nowned=shader_calls=register_calls=flip_calls=0;
}
/* The slow-frame watch: one tick is one microsecond here. Each hooked game flip asks watch_allows, sends a group
 * when data is on and allowed, and reports to watch40, as tick40 does. */
static void hooked(MdState *s,MdFrame *f,uint64_t *now,unsigned frames,uint64_t gap,int data_on){
    for(unsigned i=0;i<frames;++i){
        int sent=watch_allows(&s->d)&&data_on&&!s->d.runtime->stop;
        *now+=gap;f->now=*now;watch40(&s->d,f,sent);
    }
}
static MdState *watched(MdFrame *f,uint8_t *rate,const uint8_t *src){
    MdState *s=fresh();*f=frame(rate,src,25000,1);
    setup40(s,&video,f);assert(s->d.phase==M40_READY);s->d.output_limit_ticks=2000;return s;
}
static void unwatch(MdState *s){
    for(unsigned i=0;i<nowned;++i)free(owned[i].p);
    free(s);nowned=shader_calls=register_calls=flip_calls=0;
}
static void watch_cases(void){
    uint8_t src[304];source_fixture(src);uint8_t rate=3;MdFrame f;uint64_t now=1000000;
    MdState *s=watched(&f,&rate,src);M40Dynamic *d=&s->d;
    /* 40, 30 and 25 frames a second with data on, and a gap of exactly 60 ms: never a trip. */
    hooked(s,&f,&now,2000,25000,1);hooked(s,&f,&now,2000,33333,1);hooked(s,&f,&now,2000,40000,1);
    hooked(s,&f,&now,2000,60000,1);
    assert(!d->slow_trips&&!d->slow_hold&&!d->slow_groups&&!d->status&&!d->runtime->stop);
    /* One 2 s frame, one 5 s frame, a 30 s pause with no flips at all: each is a single gap. */
    hooked(s,&f,&now,1,2000000,1);assert(d->slow_groups==1);
    hooked(s,&f,&now,100,25000,1);assert(!d->slow_groups);
    hooked(s,&f,&now,1,5000000,1);hooked(s,&f,&now,1,25000,1);
    hooked(s,&f,&now,1,30000000,1);hooked(s,&f,&now,1,25000,1);
    /* Fifteen slow groups, one normal one, fifteen slow groups. */
    hooked(s,&f,&now,15,75000,1);assert(d->slow_groups==15);
    hooked(s,&f,&now,1,25000,1);hooked(s,&f,&now,15,75000,1);
    assert(!d->slow_trips&&!d->slow_hold&&d->slow_groups==15);
    /* 13 frames a second while data is off, or with no time for the frame: nothing counts. */
    hooked(s,&f,&now,200,75000,0);assert(!d->slow_groups&&!d->group_ticks);
    for(unsigned i=0;i<200;++i){f.now=0;watch40(d,&f,1);}
    assert(!d->slow_trips&&!d->slow_hold&&!d->status&&!d->runtime->stop);

    /* A real stall: 2 s at 13 frames a second, then 40 again. The first group only sets the time; the 16th
     * slow gap is the trip. Data is off for 400 hooked flips and comes back by itself. */
    hooked(s,&f,&now,16,75000,1);assert(!d->slow_trips&&d->slow_groups==15);
    hooked(s,&f,&now,1,75000,1);
    assert(d->slow_trips==1&&d->slow_hold==M40_SLOW_HOLD&&M40_SLOW_HOLD==400&&!d->status&&!d->runtime->stop);
    hooked(s,&f,&now,10,75000,1);            /* the rest of the stall: data is already off */
    assert(d->slow_trips==1&&d->slow_hold==390&&!d->group_ticks);
    hooked(s,&f,&now,389,25000,1);assert(d->slow_hold==1&&!d->group_ticks);
    hooked(s,&f,&now,1,25000,1);assert(!d->slow_hold&&!d->group_ticks);
    hooked(s,&f,&now,1,25000,1);assert(d->group_ticks);                  /* data is on again */
    /* 30 s of data without a trip clears the count: 1200 groups. */
    hooked(s,&f,&now,1198,25000,1);assert(d->slow_trips==1);
    hooked(s,&f,&now,1,25000,1);assert(!d->slow_trips&&!d->status&&!d->runtime->stop);
    /* So two stalls a minute apart are two first trips, not a second one. */
    hooked(s,&f,&now,16,75000,1);assert(d->slow_trips==1&&d->slow_hold==M40_SLOW_HOLD);  /* data was on: 16 gaps */
    hooked(s,&f,&now,400,25000,1);hooked(s,&f,&now,1300,25000,1);assert(!d->slow_trips&&!d->status);
    unwatch(s);

    /* Another patch holds the flip rate: 13 frames a second whenever data is on, 40 when it is off. */
    s=watched(&f,&rate,src);d=&s->d;now=1000000;
    assert(!rate40(s,&f,1)&&rate==1&&!rate40(s,&f,1)&&rate40(s,&f,1)); /* data on: interval 1 */
    hooked(s,&f,&now,17,75000,1);assert(d->slow_trips==1&&d->slow_hold==400&&!d->runtime->stop);
    hooked(s,&f,&now,400,25000,1);assert(!d->slow_hold);
    hooked(s,&f,&now,17,75000,1);assert(d->slow_trips==2&&d->slow_hold==400&&!d->status&&!d->runtime->stop);
    hooked(s,&f,&now,400,25000,1);
    hooked(s,&f,&now,16,75000,1);assert(d->slow_trips==2&&!d->runtime->stop);
    hooked(s,&f,&now,1,75000,1);              /* the third trip */
    assert(d->slow_trips==3&&!d->slow_hold&&d->runtime->stop&&d->status==M40_SLOW_STATUS&&M40_SLOW_STATUS==25);
    /* Data goes off the way every stop does: the game's interval 3 comes back after two hooked frames. */
    d->since_flip=1;assert(!rate40(s,&f,0)&&rate==1);
    d->since_flip=2;assert(!rate40(s,&f,0)&&rate==3&&!d->rate_owned);
    /* It stays off, with the same status, whatever the frame times do afterwards. */
    hooked(s,&f,&now,3000,25000,1);hooked(s,&f,&now,100,75000,1);
    assert(d->runtime->stop&&d->status==25&&d->slow_trips==3);
    unwatch(s);
}
/* ---- Pieces picture: the real hook_order with a fake game, one case per behaviour. ---- */
#define PIECES_SAID \
    "pieces picture: 8 passes and 16 extra bytes per group with the switch on, the shown picture rotating over its banks, every refusal and stop showing " \
    "the game's own picture, room short = no data that frame, 40 such frames in a row stop, refused base or detail flip = 1 s hold, 5 in a row stop, the " \
    "flip queue (under the limit sends, at the limit no data on that frame, unreadable = game's picture, switch off never reads), switch toggling, setup " \
    "and drain; "
/* Fake game screen buffers: 64 KiB aligned, distinct, never dereferenced. */
static MdVideoBuffer screens[2]={{.data=(void*)UINT64_C(0x7a5bc3d10000)},{.data=(void*)UINT64_C(0x6d2984e20000)}};
typedef struct{MdState *s;MdFrame f;uint8_t rate,src[304];} PCase;
static PCase *pbegin(void){
    PCase *c=calloc(1,sizeof *c);assert(c);source_fixture(c->src);c->rate=3;c->s=fresh();
    c->f=frame(&c->rate,c->src,25000,1);c->f.base=fake_game(&c->s->profile);
    c->f.pieces_request=1;c->f.screen_w=3840;c->f.screen_h=2160;c->f.screens=screens;
    c->s->d.output_limit_ticks=2000;   /* 2 ms of the fake clock, which moves 1000 a sleep */
    assert(c->s->profile.group_limit==2);return c;
}
static void pend(PCase *c){
    for(unsigned i=0;i<nowned;++i)free(owned[i].p);
    free(c->s);free(c);nowned=shader_calls=register_calls=flip_calls=0;
    queue_steps=queue_reads=sleeps=0;queue_rc_next=0;clock_now=0;safe_calls=safe_refuse=0;
}
/* The next flip-queue readings, as (GPU, screen) pairs; the last repeats. */
static void qset(unsigned n,const unsigned (*pairs)[2]){assert(n<=40);for(unsigned i=0;i<n;++i){queue_script[i][0]=pairs[i][0];queue_script[i][1]=pairs[i][1];}queue_steps=n;queue_reads=0;}
static size_t pused(void){return (size_t)(dcb_u64(dcb,0x10)-(uintptr_t)commands);}
/* One hooked flip with the game's index, in a command buffer of "room" bytes; the game's own flip must show "shown". */
static uint32_t *pcall_(PCase *c,uint32_t index,size_t room,uint32_t shown,int line){(void)line;
    memset(commands,0,sizeof commands);put64(dcb+0x10,(uintptr_t)commands);put64(dcb+0x18,(uintptr_t)(commands+room));
    unsigned g0=game_flips;expect_game_index=shown;
    uint32_t *rv=hook_order(c->s,&video,&c->f,index,0x1234567890ll);
    expect_game_index=-1;assert(game_flips==g0+1&&last_game_shown==shown);return rv;
}
#define pcall(c,i,r,sh) pcall_(c,i,r,sh,__LINE__)
#if M40_SCENE
/* Which of a page's two pieces passes a group dispatched, read from the dispatched bytes themselves: the program's
 * address in the code pool and the address of its argument block. The page's two packets differ in both, so this
 * tells them apart (the old pass: program 7, arguments at the page's +0xa00; the scene build's own: program 8,
 * arguments at +0xb00). Every argument block starts on a 256-byte line: md_bind_dispatch binds no other. */
static void pieces_pass_is(const MdState *s,unsigned page,const uint8_t *pk,unsigned id){
    const M40Dynamic *d=&s->d;const uint8_t *t=(const uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u;
    _Static_assert(S2_PICK_SCENE_INDEX==8&&S2_PIECES_PICK_INDEX==7,"the two pieces programs");
    assert(id==S2_PICK_SCENE_INDEX||id==S2_PIECES_PICK_INDEX);
    const uintptr_t code=(uintptr_t)M40_SYS(d)->setup.code.va+M40_CODE_OFF+s->programs[id].offset,
        args=(uintptr_t)t+(id==S2_PICK_SCENE_INDEX?0xb00u:0xa00u);
    assert(!(args&255u)&&!(code&255u));
    assert((((uint64_t)word(pk+48)|((uint64_t)word(pk+52)<<32))<<8)==code&&((uint64_t)word(pk+8)|((uint64_t)word(pk+12)<<32))==args);
    assert(word(pk+132)==1920&&word(pk+136)==1080&&(word(pk+88)&1023u)==s->programs[id].resource&&word(pk+92)==(0x984u|(s->programs[id].lds_bytes?0x8000u:0u)));
    const uint8_t *other=d->runtime->packets[page][id==S2_PICK_SCENE_INDEX?S2_PIECES_PICK_INDEX:S2_PICK_SCENE_INDEX];
    assert(memcmp(pk+48,other+48,8)&&memcmp(pk+8,other+8,8)&&memcmp(pk,other,MD_DISPATCH_BYTES));
}
/* The scene build's own pieces pass on every page: its three pointers at +0xb00 (the page's descriptor list, the 32
 * words behind the tile encoder's directory of 8160 words, the packet the scan writes) and its packet, which names
 * them. Asked after setup and after groups: nothing but setup writes them. */
static void scene_pointers(const MdState *s){
    const M40Dynamic *d=&s->d;const uintptr_t blocks=(uintptr_t)d->runtime->storage[0].va,packet=(uintptr_t)d->runtime->storage[1].va+M40_PACKET_OFFSET;
    for(unsigned page=0;page<M40_TABLES;++page){
        const uint8_t *t=(const uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u;uint64_t p[3],encoder_out,scan_out;
        memcpy(p,t+0xb00,sizeof p);memcpy(&encoder_out,t+0x210,8);memcpy(&scan_out,t+0x310,8);
        assert(p[0]==(uintptr_t)t+0xa00&&p[1]==blocks+8160u*4u&&p[2]==packet&&encoder_out==blocks&&scan_out==packet);
        for(unsigned i=0xac0;i<0xb00;++i)assert(!t[i]);   /* nothing between the list and the pointers, nothing behind them */
        /* (the camera of the frame that last wrote the page is the one thing behind them: M40_CAMERA_PAGE) */
        for(unsigned i=0xb18;i<0x1000;++i)assert(!t[i]||(i>=M40_CAMERA_PAGE&&i<M40_CAMERA_PAGE+M40_CAMERA_BYTES));
        pieces_pass_is(s,page,d->runtime->packets[page][S2_PICK_SCENE_INDEX],S2_PICK_SCENE_INDEX);
        pieces_pass_is(s,page,d->runtime->packets[page][S2_PIECES_PICK_INDEX],S2_PIECES_PICK_INDEX);}
}
#endif
/* The setup and the two interval frames: the game's flip alone. */
static void pwarm(PCase *c){
    for(unsigned i=0;i<2;++i){
        uint32_t *rv=pcall(c,i,sizeof commands,i);
        assert(rv&&*rv==2&&c->s->d.phase==M40_READY&&flip_calls==0&&c->s->d.dispatches==0&&!pused());
    }
    assert(c->s->d.pieces_flips==0&&c->s->d.pieces_refused==0);
#if M40_SCENE
    scene_pointers(c->s);
#endif
}
static unsigned long long pbytes_at(const MdState *s,unsigned page,const uint8_t *at,unsigned id){
    return !memcmp(at,s->pre,MD_PRE_BYTES)&&!memcmp(at+MD_PRE_BYTES,s->d.runtime->packets[page][id],MD_DISPATCH_BYTES)&&
           !memcmp(at+MD_PRE_BYTES+MD_DISPATCH_BYTES,s->post,MD_POST_BYTES);
}
static unsigned long long pbytes_ok(const MdState *s,unsigned page,unsigned i,unsigned id){return pbytes_at(s,page,commands+i*MD_PASS_BYTES,id);}
/* A group with the switch on and a source: 8 passes, 16 extra bytes, our picture shown. Returns the shown index. */
static uint32_t pgroup_(PCase *c,uint32_t idx,size_t room,int line){(void)line;
    MdState *s=c->s;M40Dynamic *d=&s->d;const unsigned page=d->groups%M40_TABLES;
    uint8_t *t=(uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u;
    const uintptr_t source=(uintptr_t)screens[idx].data,pic=(uintptr_t)d->runtime->images[2*M40_BANKS+page%M40_PIECE_BANKS].data;
    const uint32_t shown=2u+2u*M40_BANKS+page%M40_PIECE_BANKS;const uint32_t *od=s->profile.out_desc;
    unsigned f0=flip_calls,pf=d->pieces_flips,pr=d->pieces_refused,dis=d->dispatches,fl=d->flips,gr=d->groups;
    assert(c->f.pieces_request>=1&&c->f.pieces_request<=6u&&idx<2&&shown<2+M40_PICTURES);
    const unsigned sc=safe_calls;
#if M40_SCENE
    uint8_t list0[0x98];memcpy(list0,t+0xa80,sizeof list0);   /* the scene pass's two descriptors and, at +0xb00, its three pointers, before the call */
    const uint32_t a48=word(t+0xa48);                         /* the scene pass's frame counter word */
#endif
    uint32_t *rv=pcall(c,idx,room,shown);
    /* the GPU wait for the copy about to be written, once, before the first pass */
    assert(safe_calls==sc+1&&safe_index==shown&&safe_cursor==(uintptr_t)commands);
    assert(rv&&*rv==2&&d->status==0&&!d->runtime->stop);
    assert(flip_calls==f0+2&&data_flips_at_game_flip==flip_calls&&d->groups==gr+1&&d->flips==fl+2);   /* both data flips before the game's */
    assert(pused()==7*MD_PASS_BYTES+16+MD_PASS_BYTES&&d->dispatches==dis+8);
    assert(data_flip_cursor[0]==(uintptr_t)commands+pused()&&data_flip_cursor[1]==data_flip_cursor[0]&&game_flip_cursor==data_flip_cursor[0]);
    for(unsigned i=0;i<7;++i)assert(pbytes_ok(s,page,i,(i==1||i==2)?3u-i:i));
    const uint8_t *x=commands+7*MD_PASS_BYTES;           /* the four words sit right after the 7th data pass */
    assert(word(x)==0xc0004600u&&word(x+4)==0x31u&&word(x+8)==0xc0004600u&&word(x+12)==0x410u);
    const uint8_t *pass=x+16;                            /* then the pieces pass: pre + packet + post */
    assert(!memcmp(pass,s->pre,MD_PRE_BYTES)&&!memcmp(pass+MD_PRE_BYTES,d->runtime->packets[page][S2_PIECES_PICK_INDEX],MD_DISPATCH_BYTES)&&
           !memcmp(pass+MD_PRE_BYTES+MD_DISPATCH_BYTES,s->post,MD_POST_BYTES));
    const uint8_t *pk=d->runtime->packets[page][S2_PIECES_PICK_INDEX];
    assert(((uint64_t)word(pk+8)|((uint64_t)word(pk+12)<<32))==(uintptr_t)t+0xa00&&word(pk+132)==1920&&word(pk+136)==1080);
#if M40_SCENE
    /* values 1 to 6 in the scene build: the old pass, and nothing of the scene pass's list written */
    pieces_pass_is(s,page,pass+MD_PRE_BYTES,S2_PIECES_PICK_INDEX);assert(!memcmp(list0,t+0xa80,sizeof list0)&&word(t+0xa48)==a48);
#endif
    assert(word(t+0xa00)==(od[0]|(uint32_t)(source>>8))&&word(t+0xa04)==(od[1]|(uint32_t)((source>>40)&0xff))&&word(t+0xa08)==0x021BC3BFu);
    for(unsigned i=3;i<8;++i)assert(word(t+0xa00+4*i)==od[i]);
    assert(word(t+0xa20)==(od[0]|(uint32_t)(pic>>8))&&word(t+0xa24)==(od[1]|(uint32_t)((pic>>40)&0xff))&&word(t+0xa28)==od[2]);
    for(unsigned i=3;i<8;++i)assert(word(t+0xa20+4*i)==od[i]);
    for(unsigned i=0;i<2*M40_BANKS;++i)assert(d->runtime->images[i].data!=(void*)pic);   /* not one of the data pictures */
    assert(d->pieces_flips==pf+1&&d->pieces_refused==pr&&d->pieces_source==source);
    return shown;
}
#define pgroup(c,i,r) pgroup_(c,i,r,__LINE__)
/* A group that shows the game's own picture: 7 passes only, nothing else written. */
static void pplain(PCase *c,uint32_t idx){
    MdState *s=c->s;M40Dynamic *d=&s->d;const unsigned page=d->groups%M40_TABLES;uint8_t *t=(uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u;
    uint8_t keep0[0x118];memcpy(keep0,t+0xa00,sizeof keep0);   /* scene build: with the scene pass's list and pointers */
    unsigned f0=flip_calls,pf=d->pieces_flips,dis=d->dispatches,gr=d->groups;
    const unsigned sc=safe_calls;
    uint32_t *rv=pcall(c,idx,sizeof commands,idx);
    assert(rv&&*rv==2&&d->status==0&&!d->runtime->stop&&flip_calls==f0+2&&data_flips_at_game_flip==flip_calls&&d->groups==gr+1);
    assert(safe_calls==sc||(safe_calls==sc+1&&d->pieces_reason==M40_PIECES_SAFE));   /* only a refused wait is called here */
    assert(pused()==7*MD_PASS_BYTES&&d->dispatches==dis+7&&d->pieces_flips==pf&&!memcmp(keep0,t+0xa00,sizeof keep0));
    for(unsigned i=0;i<7;++i)assert(pbytes_ok(s,page,i,(i==1||i==2)?3u-i:i));
    assert(game_flip_cursor==(uintptr_t)commands+7*MD_PASS_BYTES);
}
/* No group on this call: the game's own flip alone. */
static void pstop_(PCase *c,uint32_t idx,int line){(void)line;
    M40Dynamic *d=&c->s->d;unsigned f0=flip_calls,pf=d->pieces_flips,dis=d->dispatches,fl=d->flips;
    uint32_t *rv=pcall(c,idx,sizeof commands,idx);
    assert(rv&&*rv==2&&flip_calls==f0&&d->pieces_flips==pf&&d->dispatches==dis&&d->flips==fl&&!pused());
}
#define pstop(c,i) pstop_(c,i,__LINE__)
/* ---- Level 2: three weight tables, the table number and the counter in the base header. ---- */
#define PIECES_L2 \
    "level 2: the three weight tables follow the switch, each flip's header names the table and counter of its own row, refusals keep the plain header, " \
    "and a refused second flip still shows our picture; switch values 4 to 6 use the same tables and headers and hand the pass colour form 1, values 1 to " \
    "3 form 0" PIECES_L2_REFUSED "; "
#define PIECES_L2_REFUSED ""
#define PK(a,b,c,d) ((uint32_t)(a)|((uint32_t)(b)<<8)|((uint32_t)(c)<<16)|((uint32_t)(d)<<24))
static const uint32_t WANT_W[3][4]={
    {PK(4,4,4,4),PK(4,4,4,4),PK(4,4,4,4),PK(4,4,4,4)},
    {PK(16,0,0,0),PK(0,0,0,16),PK(0,16,0,0),PK(0,0,16,0)},
    {PK(10,2,2,2),PK(2,2,2,10),PK(2,10,2,2),PK(2,2,10,2)}};
/* CRC-8, polynomial 7, start 0, most significant bit first, over the first "bits" bits of a 96-bit header. */
static uint8_t tcrc(uint32_t a,uint32_t b,uint32_t c,unsigned bits){
    uint8_t crc=0;for(unsigned i=0;i<bits;++i){crc^=(uint8_t)(bit(a,b,c,i)<<7);crc=(crc&0x80)?(uint8_t)((crc<<1)^7):(uint8_t)(crc<<1);}return crc;
}
/* The header of the group just sent (counter n = d->frames) in the page "page": the detail header is the no-pieces one. */
static void p2_detail(MdState *s,unsigned page){
    const M40Dynamic *d=&s->d;const uint8_t *t=(const uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u;const uint32_t *hs=s->profile.header_static;
    const unsigned n=d->frames&255u;
    uint32_t w0=(hs[0]&~0x00f00000u)|0x00400000u,w1=hs[1];
    uint32_t w2=((hs[2]&0xcf000000u)|0x2d000000u)|((uint32_t)n<<16)|(0xa0u<<8);
    w2|=tcrc(w0,w1,w2,88);
    assert(word(t+0x910)==w0&&word(t+0x914)==w1&&word(t+0x918)==w2);
    assert(field(w0,w1,w2,0,8)==0xd7&&field(w0,w1,w2,8,4)==4&&field(w0,w1,w2,68,4)==13&&field(w0,w1,w2,72,8)==n&&field(w0,w1,w2,88,8)==tcrc(w0,w1,w2,88));
}
/* The base header with no pieces bits: the profile's words and the counter. */
static void p2_plain_base(MdState *s,unsigned page){
    const M40Dynamic *d=&s->d;const uint8_t *t=(const uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u;const uint32_t *hs=s->profile.header_static;
    const unsigned n=d->frames&255u;uint32_t a=word(t+0x74),b=word(t+0x78),c=word(t+0x7c);
    assert(a==hs[0]&&b==hs[1]&&c==((hs[2]&0xffff0000u)|(n<<8)|(n^255u)));
    assert(field(a,b,c,68,4)==0&&field(a,b,c,72,8)==tcrc(a,b,c,72)&&field(a,b,c,80,8)==n&&field(a,b,c,88,8)==(n^255u));
    assert(field(a,b,c,0,8)==0xd7&&field(a,b,c,8,4)==2&&field(a,b,c,66,2)==1u);
    p2_detail(s,page);
}
/* A group with the switch on (1 to 6): checks the table, counter, CRC, the weights row of that same flip and the
 * colour form handed to the pass: 0 for switch values 1-3 (the pass sends the mix), 1 for 4-6 (the same
 * three tables; the pass sends the brightness of the mix with the colour of the mean). The header names the table
 * only, so it is the same for 2 and 5. */
static void pgroup2(PCase *c,uint32_t idx){
    MdState *s=c->s;M40Dynamic *d=&s->d;const unsigned page=d->groups%M40_TABLES,colour=c->f.pieces_request>3u,
        table=c->f.pieces_request-(colour?4u:1u);
    pgroup(c,idx,sizeof commands);
    const uint8_t *t=(const uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u;const uint32_t *hs=s->profile.header_static;
    const unsigned n=d->frames&255u;uint32_t a=word(t+0x74),b=word(t+0x78),cc=word(t+0x7c);
    assert(table<3&&word(t+0xa40)==WANT_W[table][n&3u]&&word(t+0xa44)==colour);
    assert(a==hs[0]&&b==hs[1]&&(cc&0xf0000000u)==(hs[2]&0xf0000000u));
    assert(field(a,b,cc,0,8)==0xd7&&field(a,b,cc,8,4)==2&&field(a,b,cc,66,2)==1u);
    assert(field(a,b,cc,68,1)==1&&field(a,b,cc,69,2)==table&&field(a,b,cc,71,1)==0);
    assert(field(a,b,cc,72,8)==tcrc(a,b,cc,72)&&field(a,b,cc,80,8)==n&&field(a,b,cc,88,8)==(n^255u));
    assert(((word(t+0x7c)>>8)&255u)==n&&(n&3u)==(((word(t+0x7c)>>8)&255u)&3u));   /* row and header counter are one value */
    p2_detail(s,page);
}
/* A group showing the game's own picture (switch 0 or a refusal): the base header is the one without pieces. */
static void pplain2(PCase *c,uint32_t idx){
    const unsigned page=c->s->d.groups%M40_TABLES;pplain(c,idx);p2_plain_base(c->s,page);
}
static void pieces2_cases(void){
    /* 1+2. Each switch value, 12 hooked flips, the counter running over a wrap of 8 bits. */
    for(unsigned req=1;req<=6;++req){
        PCase *c=pbegin();pwarm(c);c->f.pieces_request=(uint8_t)req;c->s->d.frames=249;
        for(unsigned g=0;g<12;++g){pgroup2(c,g&1u);assert(c->s->d.frames==250+g&&c->s->d.pieces_flips==g+1);}
        assert(c->s->d.dispatches==8*12);pend(c);}
    /* 3. Switch 0 and each refusal, after every page held a pieces header. */
    for(unsigned k=0;k<7;++k){
        PCase *c=pbegin();pwarm(c);c->s->d.frames=253;
        for(unsigned g=0;g<M40_TABLES;++g)pgroup2(c,g&1u);
        switch(k){
        case 0:c->f.pieces_request=0;break;
        case 1:break;
        case 2:c->f.screen_w=1920;c->f.screen_h=1080;break;
        case 3:screens[0].data=0;break;
        case 4:screens[0].data=(void*)(UINT64_C(0x7a5bc3d10000)+0x100);break;
        case 5:c->f.pieces_request=19;break;
        default:c->f.pieces_request=255;break;}
        for(unsigned g=0;g<M40_TABLES;++g)pplain2(c,k==1?5u:0u);
        screens[0].data=(void*)UINT64_C(0x7a5bc3d10000);pend(c);}
    /* 4. The value changes between consecutive flips. */
    {PCase *c=pbegin();pwarm(c);static const uint8_t sw[]={1,2,3,0,2,5,2,6,0,4,1};c->s->d.frames=250;
     for(unsigned i=0;i<sizeof sw;++i){c->f.pieces_request=sw[i];if(sw[i])pgroup2(c,i&1u);else pplain2(c,i&1u);}pend(c);}
    /* 5. Refused base flip: the game's own index, no pieces flip. Refused detail flip: our index on this call, then the game's. */
    for(unsigned req=1;req<=3;++req){
        PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;c->f.pieces_request=(uint8_t)req;fail_data_flip=1;
        uint32_t *rv=pcall(c,1,sizeof commands,1);
        assert(rv&&*rv==2&&!fail_data_flip&&d->status==0&&!d->runtime->stop&&d->refusals==1&&d->slow_hold==M40_REFUSE_HOLD&&d->pieces_flips==0&&flip_calls==0);pend(c);
        c=pbegin();pwarm(c);d=&c->s->d;c->f.pieces_request=(uint8_t)req;fail_second_flip=1;
        const unsigned page=d->groups%M40_TABLES;const uint32_t shown=2u+2u*M40_BANKS+page%M40_PIECE_BANKS;
        rv=pcall(c,1,sizeof commands,shown);
        assert(rv&&*rv==2&&!fail_second_flip&&d->status==0&&!d->runtime->stop&&d->refusals==1&&d->pieces_flips==1&&flip_calls==1&&d->flips==1);
        pstop(c,0);assert(d->pieces_flips==1&&d->status==0&&d->slow_hold==M40_REFUSE_HOLD-1);pstop(c,1);pend(c);}
    /* 6. The state file's tables. */
    {_Static_assert(0xe7c54e8+sizeof(MdState)<=0xe7c7ffd,"the state ends below the pieces switch");
     MdState *s=fresh();
     for(unsigned t=0;t<3;++t)for(unsigned r=0;r<4;++r){
        assert(s->weights[t][r]==WANT_W[t][r]);
        assert((s->weights[t][r]&255u)+((s->weights[t][r]>>8)&255u)+((s->weights[t][r]>>16)&255u)+(s->weights[t][r]>>24)==16);}
     free(s);}
}
/* ---- Level 3: two pick pictures per game frame on switch values 7 and 8. ---- */
#define PIECES_L3 \
    "level 3: switch values 7 and 8 send one data picture with a version 5 header (the three words of the reference codec), then pick picture A, then B: " \
    "six data passes without the base pass, one pieces pass with two outputs, B's weights for A = {0,1,3,2}[counter and 3], form word 2 or 3, the packet " \
    "mode word 3; values 0 to 6, every refusal and a change of value between flips give level 2's group with mode word 1; a refused data flip shows the " \
    "game's picture, a refused A flip shows A on the game's flip; " \
    PIECES_L3_REFUSED
#if M40_SCENE
#define PIECES_L3_REFUSED ""
#else
#define PIECES_L3_REFUSED "9 is refused; "
#endif
static int hud_expected=1;
static uint8_t *hud_now(PCase *c){
    const uintptr_t rt=*(uintptr_t*)(c->f.base+M40_HUD_SLOT),tex=*(uintptr_t*)(rt+8),mem=*(uintptr_t*)(tex+0x28);return (uint8_t*)*(uintptr_t*)(mem+0x18);
}
#if M40_SCENE
/* The game's picture without the HUD: 1 while a test expects the sender to find it and take it. */
static int scene_expected=1;
static uint8_t *scene_now(PCase *c){
    const uintptr_t rt=*(uintptr_t*)(c->f.base+M40_SCENE_SLOT),tex=*(uintptr_t*)(rt+8),mem=*(uintptr_t*)(tex+0x28);return (uint8_t*)*(uintptr_t*)(mem+0x18);
}
#endif
/* What the sender must give for a switch value of two pick pictures, written out value by value: the form word
 * (bit 1 two pictures, bit 0 colour form 1 for the even values, bit 2 colour form 2 for 15 to 18), and the mode
 * word of the scene build's own pass with both pictures found (63 pick pictures without the HUD, 31 the check alone). */
static uint32_t form_of(unsigned req){
    static const uint8_t forms[19]={0,0,0,0,0,0,0,2,3,2,3,2,3,2,3,6,7,6,7};assert(req>=7&&req<=18);return forms[req];
}
static uint32_t scene_mode_of(unsigned req){
    static const uint8_t modes[19]={0,0,0,0,0,0,0,0,0,0,0,63,63,31,31,63,63,31,31};assert(req<=18);return modes[req];
}
/* A group of two pick pictures: checks the passes, the two outputs, the weights, the form word, the header and the flips. */
static void pgroup3_(PCase *c,uint32_t idx,size_t room,int line){(void)line;
    MdState *s=c->s;M40Dynamic *d=&s->d;const unsigned page=d->groups%M40_TABLES,bank=page%M40_BANKS;
    uint8_t *t=(uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u;
    const uintptr_t source=(uintptr_t)screens[idx].data,picb=(uintptr_t)d->runtime->images[2*M40_BANKS+page%M40_PIECE_BANKS].data,
        pica=(uintptr_t)d->runtime->images[bank*2].data;
    const uint32_t shown=2u+2u*M40_BANKS+page%M40_PIECE_BANKS;const uint32_t *od=s->profile.out_desc;
    unsigned f0=flip_calls,pf=d->pieces_flips,pr=d->pieces_refused,dis=d->dispatches,fl=d->flips,gr=d->groups;const unsigned sc=safe_calls;
    assert(c->f.pieces_request>=7&&c->f.pieces_request<=18&&idx<2&&f0/2u%M40_BANKS==bank);
#if M40_SCENE
    uint8_t list0[0x98];memcpy(list0,t+0xa80,sizeof list0);   /* the scene pass's two descriptors and, at +0xb00, its three pointers, before the call */
    const uint32_t a48=word(t+0xa48);                         /* the scene pass's frame counter word */
    /* 11 to 18: the scene build's own pieces pass, queued twice in the group */
    const unsigned twice=c->f.pieces_request>10u;
#else
    enum {twice=0};
#endif
    expect_two=1;uint32_t *rv=pcall(c,idx,room,shown);expect_two=0;
    assert(safe_calls==sc+1&&safe_index==shown&&safe_cursor==(uintptr_t)commands);
    assert(rv&&*rv==2&&d->status==0&&!d->runtime->stop);
    /* the data picture's flip and A's flip (the mock checks the two indices and their order), both before the game's */
    assert(flip_calls==f0+2&&data_flips_at_game_flip==flip_calls&&d->groups==gr+1&&d->flips==fl+2);
    /* six data passes: gather, encode, scan, copy, header check, wire; no base pass. The order, read from the
     * dispatched bytes. 7 to 10: the six, the four words, the pieces pass (the old program's). 11 to 18 (scene
     * build), whatever the packet mode word comes out as: gather, encode, the four words, the scene build's own
     * pieces pass, then scan, copy, header check, wire, then the same pieces pass once more. */
    assert(pused()==(6+twice)*MD_PASS_BYTES+16+MD_PASS_BYTES&&d->dispatches==dis+7+twice);
    assert(data_flip_cursor[0]==(uintptr_t)commands+pused()&&data_flip_cursor[1]==data_flip_cursor[0]&&game_flip_cursor==data_flip_cursor[0]);
    static const unsigned ids[6]={S2_GATHER_TILES_INDEX,S2_ENCODE_TILES_INDEX,S2_SCAN_TILES_INDEX,S2_COPY_TILES_INDEX,S2_HEADER_CRC_INDEX,S2_WRITE_WIRE_INDEX};
    const unsigned head=twice?2u:6u;   /* the data passes before the four words */
    for(unsigned i=0;i<6;++i)assert(ids[i]!=0&&pbytes_at(s,page,commands+i*MD_PASS_BYTES+(i<head?0u:16u+MD_PASS_BYTES),ids[i]));
    const uint8_t *x=commands+head*MD_PASS_BYTES;
    assert(word(x)==0xc0004600u&&word(x+4)==0x31u&&word(x+8)==0xc0004600u&&word(x+12)==0x410u);
    const uint8_t *pass=x+16;
    const unsigned pid=twice?S2_PICK_SCENE_INDEX:S2_PIECES_PICK_INDEX;
    assert(pbytes_at(s,page,pass,pid));
#if M40_SCENE
    pieces_pass_is(s,page,pass+MD_PRE_BYTES,pid);
    if(twice){
        /* the second run is the group's last pass; the pass tells its runs apart by the frame counter, which it is
         * given at +0xa48 and the scan at +0x318: the same value in every group */
        const uint8_t *again=commands+7*MD_PASS_BYTES+16;
        assert(again+MD_PASS_BYTES==commands+pused()&&pbytes_at(s,page,again,pid));pieces_pass_is(s,page,again+MD_PRE_BYTES,pid);
        assert(d->frames!=0&&word(t+0xa48)==d->frames&&word(t+0x318)==d->frames&&word(t+0x31c)==0);
    }else assert(word(t+0xa48)==a48);   /* 7 to 10: the word is not written */
#endif
    assert(word(t+0xa00)==(od[0]|(uint32_t)(source>>8))&&word(t+0xa04)==(od[1]|(uint32_t)((source>>40)&0xff))&&word(t+0xa08)==0x021BC3BFu);
    /* first output: our own picture (B, shown by the game's flip); second output: the bank's first data picture (A) */
    assert(word(t+0xa20)==(od[0]|(uint32_t)(picb>>8))&&word(t+0xa24)==(od[1]|(uint32_t)((picb>>40)&0xff))&&word(t+0xa28)==od[2]);
    assert(word(t+0xa60)==(od[0]|(uint32_t)(pica>>8))&&word(t+0xa64)==(od[1]|(uint32_t)((pica>>40)&0xff))&&word(t+0xa68)==od[2]);
    for(unsigned i=3;i<8;++i)assert(word(t+0xa20+4*i)==od[i]&&word(t+0xa60+4*i)==od[i]);
    assert(pica!=picb&&word(t+0x840)==(od[0]|(uint32_t)((uintptr_t)d->runtime->images[bank*2+1].data>>8)));   /* the data picture is the bank's second */
    /* B's weights are given (the pass turns them round for A): B = 3 - A, A = {0,1,3,2}[counter and 3] */
    const unsigned n=d->frames&255u;static const unsigned pos_a[4]={0,1,3,2};
    /* 9 and 10: the form word of 7 and 8; the packet mode word 15 with the HUD picture's descriptor of this frame at
     * +0x80, or 7 when the picture is not there or not the probe's; the encode pass's last argument points at +0x80. */
    const unsigned asked=c->f.pieces_request>8u;
#if M40_SCENE
    /* 11 to 18, with the HUD picture found: the game's picture without the HUD, found and the probe's: mode word 63
     * (11, 12, 15, 16: pick pictures without the HUD asked for) or 31 (13, 14, 17, 18: the check alone), and this frame's two
     * descriptors in the scene pass's list at +0xa80 and +0xaa0. Otherwise the word of 9 and 10 (15, or 7 without
     * the HUD picture) and the list as it was. The form word is 2 for 7, 9, 11, 13 and 3 for 8, 10, 12, 14. */
    const unsigned both=asked&&hud_expected&&c->f.pieces_request>10u&&scene_expected;
    const uint32_t mode=!asked?3u:!hud_expected?7u:!both?15u:scene_mode_of(c->f.pieces_request);
    assert(word(t+0xa44)==form_of(c->f.pieces_request));
    if(both)assert(!memcmp(t+0xa80,hud_now(c),32)&&!memcmp(t+0xaa0,scene_now(c),32));else assert(!memcmp(t+0xa80,list0,0x40));
    assert(!memcmp(t+0xac0,list0+0x40,0x58));scene_pointers(s);
#else
    const uint32_t mode=asked?(hud_expected?15u:7u):3u;
#endif
    assert(word(t+0xa40)==(16u<<(8u*(3u-pos_a[n&3u])))&&word(t+0xa44)==form_of(c->f.pieces_request)&&word(t+0x224)==mode);
    {const uintptr_t at=(uintptr_t)(t+0x80);assert(word(t+0x228)==(uint32_t)at&&word(t+0x22c)==(uint32_t)(at>>32));}
    if(asked&&hud_expected)assert(!memcmp(t+0x80,hud_now(c),32));
    /* header version 5: the words of headerV5Words in the reference codec (ExtGuideSecondSlot.h), field by field */
    const uint32_t a=word(t+0x910),b=word(t+0x914),cc=word(t+0x918);
    assert(a==0xD7583C02u&&b==0x1C500168u&&cc==(0x1D005C00u|((uint32_t)n<<16)|tcrc(a,b,cc,88)));
    assert(field(a,b,cc,0,8)==0xd7&&field(a,b,cc,8,4)==5&&field(a,b,cc,12,4)==8&&field(a,b,cc,16,12)==960&&field(a,b,cc,28,12)==540);
    assert(field(a,b,cc,40,13)==2560&&field(a,b,cc,53,13)==1440&&field(a,b,cc,66,2)==1&&field(a,b,cc,68,4)==13&&field(a,b,cc,72,8)==n);
    assert(field(a,b,cc,80,2)==1&&field(a,b,cc,82,2)==1&&field(a,b,cc,84,2)==3&&field(a,b,cc,86,2)==0);
    assert(d->pieces_flips==pf+1&&d->pieces_refused==pr&&d->pieces_source==source);
}
#define pgroup3(c,i) pgroup3_(c,i,sizeof commands,__LINE__)
#if M40_HUD
#define HUD_SAID \
    "HUD records: switch values 9 and 10 send the group of 7 and 8 with the packet mode word 15 and the game's HUD picture's descriptor, read on that " \
    "frame, for the encode pass; the HUD picture missing, without memory, of another size, kind of values or colour order: mode word 7, nothing copied, " \
    "the same group; 7 and 8 keep mode word 3, 0 to 6 mode word 1; " \
    HUD_REFUSED
#if M40_SCENE
#define HUD_REFUSED ""
#else
#define HUD_REFUSED "11 is refused; "
#endif
static void hud_cases(void){
    /* 1. Each of the two values over a wrap of the counter; the descriptor changes from frame to frame and the copy follows. */
    for(unsigned req=9;req<=10;++req){
        PCase *c=pbegin();pwarm(c);c->f.pieces_request=(uint8_t)req;c->s->d.frames=249;
        for(unsigned g=0;g<12;++g){hud_now(c)[0]=(uint8_t)(g+1);hud_now(c)[28]=(uint8_t)(g*7);pgroup3(c,g&1u);}
        assert(c->s->d.dispatches==7*12);pend(c);}
    /* 2. Asked for, and the picture is not there or not of its kind: mode word 7 on every page, the page's old copy
     * left as it was; back again, mode word 15 again. */
    for(unsigned k=0;k<6;++k){
        PCase *c=pbegin();pwarm(c);c->f.pieces_request=(uint8_t)(9+(k&1u));uint8_t *h=hud_now(c);uint8_t keep[32];memcpy(keep,h,32);
        uintptr_t *root=(uintptr_t*)(c->f.base+M40_HUD_SLOT),*tex=(uintptr_t*)*(uintptr_t*)(*root+8);const uintptr_t was=*root,mem=tex[5];
        for(unsigned g=0;g<M40_TABLES;++g)pgroup3(c,g&1u);
        switch(k){
        case 0:*root=0;break;
        case 1:tex[5]=0;break;
        case 2:put32(h+8,0x010dc1dfu);break;                 /* 1920 x 1080 */
        case 3:put32(h+4,word(h+4)^0x00100000u);break;       /* another kind of values */
        case 4:put32(h+4,word(h+4)&~0x40000000u);break;      /* another width */
        default:put32(h+12,word(h+12)^1u);break;}            /* another colour order */
        hud_expected=0;
        for(unsigned g=0;g<2*M40_TABLES;++g){const uint8_t *t=(const uint8_t*)M40_SYS(&c->s->d)->setup.table.va+(c->s->d.groups%M40_TABLES)*0x1000u;
            pgroup3(c,g&1u);assert(!memcmp(t+0x80,keep,32));}
        hud_expected=1;*root=was;tex[5]=mem;memcpy(h,keep,32);
        for(unsigned g=0;g<M40_TABLES;++g)pgroup3(c,g&1u);
        pend(c);}
    /* 3. The value changes between consecutive flips, all eleven values. */
    {PCase *c=pbegin();pwarm(c);static const uint8_t sw[]={9,7,10,0,5,9,9,1,10,8,3,0,6,9,4,2,10,0,1,8,9,7};c->s->d.frames=250;
     for(unsigned i=0;i<sizeof sw;++i){const uint8_t *t=(const uint8_t*)M40_SYS(&c->s->d)->setup.table.va+(c->s->d.groups%M40_TABLES)*0x1000u;
        c->f.pieces_request=sw[i];
        if(sw[i]>6)pgroup3(c,i&1u);else{if(sw[i])pgroup2(c,i&1u);else pplain2(c,i&1u);assert(word(t+0x224)==1u);}}
     pend(c);}
}
#endif
#if M40_SCENE
#define SCENE_SAID "scene build: nine programs, the ninth (the scene build's own pieces pass) bound on every page with its three pointers at +0xb00 (the page's descriptor list, the 32 words behind the tile encoder's directory, the packet), there after setup and after every group; switch values 11 to 18 send the passes of 9 and 10 in the order gather, encode, the four words, that pass in place of the old one (told apart by the program's address and the argument block's in the dispatched bytes), scan, copy, header check, wire, that pass again, eight passes in the room of 9 and 10, with the frame counter the scan is given also in the pass's word at +0xa48 in every group, the packet mode word 63 for 11, 12, 15 and 16 and 31 for 13, 14, 17 and 18, the form word 2 or 3 for 11 to 14 as for 7 to 10 and 6 or 7 (colour form 2) for 15 to 18, and this frame's descriptors of the HUD picture and of the game's picture without the HUD in the pass's list; that picture missing, without memory, of another size, kind of values, width or channel order: mode word 15, the list's old copies left as they were, the same pass; the HUD picture missing or not the probe's: mode word 7, nothing copied, the other picture's root never read; 0 to 10 as in the HUD build, with the old pass, the list never written and that root never read; every refusal with 11 to 18 gives level 2's group, a refused data flip the game's picture, a refused A flip A on the game's flip; 19 is refused; "
/* What stands at a root that must not be followed: the first read through it stops the test. */
#define SCENE_NO_ROOT ((uintptr_t)1)
static const uint8_t *scene_page(PCase *c){return (const uint8_t*)M40_SYS(&c->s->d)->setup.table.va+(c->s->d.groups%M40_TABLES)*0x1000u;}
static void scene_cases(void){
    /* 1. Each of the four values over a wrap of the counter; both descriptors change from frame to frame and the copies follow. */
    for(unsigned req=11;req<=18;++req){
        PCase *c=pbegin();pwarm(c);c->f.pieces_request=(uint8_t)req;c->s->d.frames=249;
        for(unsigned g=0;g<12;++g){
            hud_now(c)[0]=(uint8_t)(g+1);hud_now(c)[28]=(uint8_t)(g*7);scene_now(c)[0]=(uint8_t)(g*3+2);scene_now(c)[24]=(uint8_t)(g*5+1);
            pgroup3(c,g&1u);assert(c->s->d.frames==250+g&&c->s->d.pieces_flips==g+1);}
        assert(c->s->d.dispatches==8*12);pend(c);}
    /* 2. Asked for, the HUD picture there, and the picture without the HUD is not there or not the probe's: mode word
     * 15 on every page, the scene build's pass still the one dispatched, the old copies in its list left as they were
     * (the HUD descriptor goes on changing, and only its copy for the encode pass follows); back again: 63 or 31. */
    for(unsigned req=11;req<=18;++req)for(unsigned k=0;k<6;++k){
        PCase *c=pbegin();pwarm(c);c->f.pieces_request=(uint8_t)req;uint8_t *h=hud_now(c),*n=scene_now(c);uint8_t keeph[32],keepn[32];memcpy(keeph,h,32);memcpy(keepn,n,32);
        uintptr_t *root=(uintptr_t*)(c->f.base+M40_SCENE_SLOT),*tex=(uintptr_t*)*(uintptr_t*)(*root+8);const uintptr_t was=*root,mem=tex[5];
        for(unsigned g=0;g<M40_TABLES;++g)pgroup3(c,g&1u);
        switch(k){
        case 0:*root=0;break;
        case 1:tex[5]=0;break;
        case 2:put32(n+8,0x010dc1dfu);break;                 /* 1920 x 1080 */
        case 3:put32(n+4,word(n+4)^0x00100000u);break;       /* another kind of values */
        case 4:put32(n+4,word(n+4)&~0x40000000u);break;      /* another width */
        default:put32(n+12,word(n+12)^1u);break;}            /* another channel order */
        scene_expected=0;
        for(unsigned g=0;g<2*M40_TABLES;++g){const uint8_t *t=scene_page(c);
            h[28]=(uint8_t)(g+1);pgroup3(c,g&1u);
            assert(word(t+0x224)==15u&&!memcmp(t+0x80,h,32)&&!memcmp(t+0xa80,keeph,32)&&!memcmp(t+0xaa0,keepn,32)&&memcmp(t+0x80,t+0xa80,32));}
        scene_expected=1;*root=was;tex[5]=mem;memcpy(n,keepn,32);
        for(unsigned g=0;g<M40_TABLES;++g){const uint8_t *t=scene_page(c);pgroup3(c,g&1u);assert(word(t+0x224)==scene_mode_of(req)&&!memcmp(t+0xa80,h,32));}
        pend(c);}
    /* 3. Asked for, and the HUD picture is not there or not of its kind: mode word 7 as with 9 and 10, nothing copied,
     * and the other picture's root is not read (k 0: it cannot be followed; k 1: it holds a newer descriptor that
     * would show in the list). The scene build's pass is still the one dispatched. Back again: 63 or 31. */
    for(unsigned req=11;req<=18;++req)for(unsigned k=0;k<2;++k){
        PCase *c=pbegin();pwarm(c);c->f.pieces_request=(uint8_t)req;uint8_t *h=hud_now(c),*n=scene_now(c);uint8_t keeph[32],keepn[32];memcpy(keeph,h,32);memcpy(keepn,n,32);
        uintptr_t *hroot=(uintptr_t*)(c->f.base+M40_HUD_SLOT),*nroot=(uintptr_t*)(c->f.base+M40_SCENE_SLOT);const uintptr_t hwas=*hroot,nwas=*nroot;
        for(unsigned g=0;g<M40_TABLES;++g)pgroup3(c,g&1u);
        if(k){put32(h+12,word(h+12)^1u);n[0]^=0x5a;}else{*hroot=0;*nroot=SCENE_NO_ROOT;}
        hud_expected=0;
        for(unsigned g=0;g<2*M40_TABLES;++g){const uint8_t *t=scene_page(c);
            pgroup3(c,g&1u);assert(word(t+0x224)==7u&&!memcmp(t+0x80,keeph,32)&&!memcmp(t+0xa80,keeph,32)&&!memcmp(t+0xaa0,keepn,32));}
        hud_expected=1;*hroot=hwas;*nroot=nwas;memcpy(h,keeph,32);
        for(unsigned g=0;g<M40_TABLES;++g){const uint8_t *t=scene_page(c);pgroup3(c,g&1u);assert(word(t+0x224)==scene_mode_of(req)&&!memcmp(t+0xaa0,n,32));}
        pend(c);}
    /* 4. The value changes between consecutive flips, all nineteen values: the right pass and mode word for each (0 to 6
     * mode word 1; 7 and 8 mode word 3 and 9 and 10 mode word 15, with the old pass; 11 to 18 with the scene build's),
     * and what an earlier group left in the scene pass's list stays until the next group with 11 to 18 on that page. */
    {PCase *c=pbegin();pwarm(c);c->s->d.frames=250;unsigned seen=0;
     static const uint8_t sw[]={11,7,12,0,5,13,14,1,10,12,9,8,3,11,0,6,13,4,2,14,10,11,9,12,7,14,8,13,0,11,11,12,10,13,9,14,14,6,12,1,
                               16,12,15,0,18,7,17,14,16,16,10,18,13,15,4,17,11,18,16,12,8,15,17,2};
     for(unsigned i=0;i<sizeof sw;++i){const uint8_t *t=scene_page(c);
        c->f.pieces_request=sw[i];seen|=1u<<sw[i];hud_now(c)[28]=(uint8_t)(i*7+1);scene_now(c)[24]=(uint8_t)(i*5+2);
        if(sw[i]>6)pgroup3(c,i&1u);else{if(sw[i])pgroup2(c,i&1u);else pplain2(c,i&1u);assert(word(t+0x224)==1u);}}
     assert(seen==0x7ffffu);pend(c);}
    /* 5. The values 0 to 10 in the scene build: the root of the picture without the HUD cannot be followed here, so a
     * single read through it stops the test; the scene pass's list stays empty on every page. */
    {PCase *c=pbegin();pwarm(c);c->s->d.frames=250;uintptr_t *nroot=(uintptr_t*)(c->f.base+M40_SCENE_SLOT);const uintptr_t nwas=*nroot;*nroot=SCENE_NO_ROOT;
     for(unsigned i=0;i<3*11;++i){const uint8_t *t=scene_page(c);const unsigned v=(i*7u)%11u;
        c->f.pieces_request=(uint8_t)v;hud_now(c)[28]=(uint8_t)(i+1);
        if(v>6)pgroup3(c,i&1u);else{if(v)pgroup2(c,i&1u);else pplain2(c,i&1u);assert(word(t+0x224)==1u);}}
     for(unsigned page=0;page<M40_TABLES;++page){const uint8_t *t=(const uint8_t*)M40_SYS(&c->s->d)->setup.table.va+page*0x1000u;
        for(unsigned i=0xa80;i<0xac0;++i)assert(!t[i]);}
     *nroot=nwas;pend(c);}
    /* 6. Asked for with 11 to 18, but refused: level 2's plain group (seven passes, plain base header, mode word 1),
     * nothing of the scene pass's list or pointers written (pplain keeps them), one case each. */
    for(unsigned req=11;req<=18;++req)for(unsigned k=0;k<6;++k){
        PCase *c=pbegin();pwarm(c);c->f.pieces_request=(uint8_t)req;c->s->d.frames=253;M40Dynamic *d=&c->s->d;
        for(unsigned g=0;g<M40_TABLES;++g)pgroup3(c,g&1u);
        uint32_t idx=0;unsigned reason=0;
        switch(k){
        case 0:idx=5;reason=M40_PIECES_INDEX;break;
        case 1:c->f.screen_w=1920;c->f.screen_h=1080;reason=M40_PIECES_SIZE;break;
        case 2:screens[0].data=0;reason=M40_PIECES_ADDRESS;break;
        case 3:c->f.pieces_request=19;reason=M40_PIECES_VALUE;break;
        case 4:queue_rc_next=(int)0x80290012u;reason=M40_PIECES_QUEUE;break;
        default:reason=M40_PIECES_SAFE;break;}
        for(unsigned g=0;g<M40_TABLES;++g){const uint8_t *t=scene_page(c);
            if(k==5)safe_refuse=1;
            pplain2(c,idx);assert(word(t+0x224)==1u&&d->pieces_reason==reason);}
        screens[0].data=(void*)UINT64_C(0x7a5bc3d10000);queue_rc_next=0;pend(c);}
    /* 7. A refused flip of the data picture: the game's own picture. A refused flip of A: the game's flip shows A, and
     * the pass that made it was the scene build's. As with 7 and 8. */
    for(unsigned req=11;req<=18;++req){
        PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;c->f.pieces_request=(uint8_t)req;fail_data_flip=1;
        expect_two=1;uint32_t *rv=pcall(c,1,sizeof commands,1);expect_two=0;
        assert(rv&&*rv==2&&!fail_data_flip&&d->status==0&&!d->runtime->stop&&d->refusals==1&&d->slow_hold==M40_REFUSE_HOLD&&d->pieces_flips==0&&flip_calls==0);pend(c);
        c=pbegin();pwarm(c);d=&c->s->d;c->f.pieces_request=(uint8_t)req;fail_second_flip=1;
        const unsigned page=d->groups%M40_TABLES;const uint32_t shown=2u+(page%M40_BANKS)*2u;
        expect_two=1;rv=pcall(c,1,sizeof commands,shown);expect_two=0;
        assert(rv&&*rv==2&&!fail_second_flip&&d->status==0&&!d->runtime->stop&&d->refusals==1&&d->pieces_flips==1&&flip_calls==1&&d->flips==1);
        assert(pused()==7*MD_PASS_BYTES+16+MD_PASS_BYTES);
        pieces_pass_is(c->s,page,commands+2*MD_PASS_BYTES+16+MD_PRE_BYTES,S2_PICK_SCENE_INDEX);pieces_pass_is(c->s,page,commands+7*MD_PASS_BYTES+16+MD_PRE_BYTES,S2_PICK_SCENE_INDEX);
        assert(word((const uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u+0x224)==scene_mode_of(req));
        pstop(c,0);assert(d->pieces_flips==1&&d->status==0&&d->slow_hold==M40_REFUSE_HOLD-1);pend(c);}
    /* 8. Room: a group with 11 to 18 queues eight passes (no base pass, its own pieces pass twice) in the room that
     * is asked for seven data passes and one pieces pass: refused 4 bytes short of it; with exactly that room it
     * runs, and its passes and four words fill their part of it to the byte (what is left is the four flips'). */
    for(unsigned req=11;req<=18;++req){
        const size_t need=7*MD_PASS_BYTES+3*64*4+MD_PASS_BYTES+16+64*4;
        PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;c->f.pieces_request=(uint8_t)req;
        uint32_t *rv=pcall(c,1,need-4,1);
        assert(rv&&*rv==2&&!pused()&&d->status==0&&!d->runtime->stop&&d->room_skips==1&&flip_calls==0&&d->pieces_flips==0&&d->dispatches==0);
        pgroup3_(c,0,need,__LINE__);assert(d->room_skips==1&&pused()+4*64*4==need);pend(c);}
}
#endif
static void two_cases(void){
    /* 1. Each of the two values, 12 hooked flips, the counter running over a wrap of 8 bits. */
    for(unsigned req=7;req<=8;++req){
        PCase *c=pbegin();pwarm(c);c->f.pieces_request=(uint8_t)req;c->s->d.frames=249;
        for(unsigned g=0;g<12;++g){pgroup3(c,g&1u);assert(c->s->d.frames==250+g&&c->s->d.pieces_flips==g+1);}
        assert(c->s->d.dispatches==7*12);pend(c);}
    /* 2. The value changes between consecutive flips: every page that held two picks is level 2's again on the
     * next use (the packet mode word back at 1, the version 4 header, the weights row and form of the table). */
    {PCase *c=pbegin();pwarm(c);static const uint8_t sw[]={7,2,8,0,5,7,7,1,8,8,3,0,6,7,4,2,8,0,1};c->s->d.frames=250;
     for(unsigned i=0;i<sizeof sw;++i){const uint8_t *t=(const uint8_t*)M40_SYS(&c->s->d)->setup.table.va+(c->s->d.groups%M40_TABLES)*0x1000u;
        c->f.pieces_request=sw[i];
        if(sw[i]>6)pgroup3(c,i&1u);else{if(sw[i])pgroup2(c,i&1u);else pplain2(c,i&1u);assert(word(t+0x224)==1u);}}
     pend(c);}
    /* 3. Asked for, but refused: level 2's plain group (seven passes, plain base header, version 4), one case each. */
    for(unsigned k=0;k<7;++k){
        PCase *c=pbegin();pwarm(c);c->f.pieces_request=(uint8_t)(7+(k&1u));c->s->d.frames=253;M40Dynamic *d=&c->s->d;
        for(unsigned g=0;g<M40_TABLES;++g)pgroup3(c,g&1u);
        uint32_t idx=0;unsigned reason=0;
        switch(k){
        case 0:idx=5;reason=M40_PIECES_INDEX;break;
        case 1:c->f.screen_w=1920;c->f.screen_h=1080;reason=M40_PIECES_SIZE;break;
        case 2:screens[0].data=0;reason=M40_PIECES_ADDRESS;break;
        case 3:c->f.pieces_request=19;reason=M40_PIECES_VALUE;break;
        case 4:queue_rc_next=(int)0x80290012u;reason=M40_PIECES_QUEUE;break;
        case 5:c->f.pieces_request=0;break;
        default:reason=M40_PIECES_SAFE;break;}
        for(unsigned g=0;g<M40_TABLES;++g){const uint8_t *t=(const uint8_t*)M40_SYS(d)->setup.table.va+(d->groups%M40_TABLES)*0x1000u;
            if(k==6)safe_refuse=1;
            pplain2(c,idx);assert(word(t+0x224)==1u&&(!reason||d->pieces_reason==reason));}
        screens[0].data=(void*)UINT64_C(0x7a5bc3d10000);queue_rc_next=0;pend(c);}
    /* 4. A refused flip of the data picture: the game's own picture, nothing of ours shown. A refused flip of A: the
     * game's flip on that call shows A itself (the data picture that announces the pair is on its way, and the one
     * picture after it must be the one the PC takes for A), then the hold. */
    for(unsigned req=7;req<=8;++req){
        PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;c->f.pieces_request=(uint8_t)req;fail_data_flip=1;
        expect_two=1;uint32_t *rv=pcall(c,1,sizeof commands,1);expect_two=0;
        assert(rv&&*rv==2&&!fail_data_flip&&d->status==0&&!d->runtime->stop&&d->refusals==1&&d->slow_hold==M40_REFUSE_HOLD&&d->pieces_flips==0&&flip_calls==0);pend(c);
        c=pbegin();pwarm(c);d=&c->s->d;c->f.pieces_request=(uint8_t)req;fail_second_flip=1;
        const unsigned page=d->groups%M40_TABLES;const uint32_t shown=2u+(page%M40_BANKS)*2u;   /* A: the bank's first picture */
        assert(shown<2u+2u*M40_BANKS&&word((const uint8_t*)M40_SYS(d)->setup.table.va+page*0x1000u+0xa60)==(c->s->profile.out_desc[0]|(uint32_t)((uintptr_t)d->runtime->images[shown-2u].data>>8)));
        expect_two=1;rv=pcall(c,1,sizeof commands,shown);expect_two=0;
        assert(rv&&*rv==2&&!fail_second_flip&&d->status==0&&!d->runtime->stop&&d->refusals==1&&d->pieces_flips==1&&flip_calls==1&&d->flips==1);
        pstop(c,0);assert(d->pieces_flips==1&&d->status==0&&d->slow_hold==M40_REFUSE_HOLD-1);pend(c);}
    /* 5. Room: the group is refused 4 bytes short of what level 2's group with ours needs, and runs with exactly that. */
    {const size_t need=7*MD_PASS_BYTES+3*64*4+MD_PASS_BYTES+16+64*4;
     PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;c->f.pieces_request=7;
     uint32_t *rv=pcall(c,1,need-4,1);
     assert(rv&&*rv==2&&!pused()&&d->status==0&&!d->runtime->stop&&d->room_skips==1&&flip_calls==0&&d->pieces_flips==0&&d->dispatches==0);
     pgroup3(c,0);assert(d->room_skips==1);pend(c);}
}
static void pieces_cases(void){
    _Static_assert(M40_PROGRAMS==9&&M40_PICTURES==2*M40_BANKS+(GFG_60?0:M40_PIECE_BANKS),"pieces counts");
    /* a. Switch off: the plain group and the game's own picture. */
    {PCase *c=pbegin();c->f.pieces_request=0;pwarm(c);
     for(unsigned g=0;g<2*M40_TABLES+1;++g)pplain(c,g&1u);
     assert(c->s->d.pieces_flips==0&&c->s->d.pieces_refused==0&&c->s->d.dispatches==7*(2*M40_TABLES+1));pend(c);}
    /* b. Switch on, many groups, the game's index alternating 0,1. */
    {PCase *c=pbegin();pwarm(c);uint32_t log[4*M40_TABLES];
     for(unsigned g=0;g<4*M40_TABLES;++g){
        log[g]=pgroup(c,g&1u,sizeof commands);
        if(g)assert(log[g]!=log[g-1]);                                  /* never the same picture twice in a row */
        for(unsigned j=1;j<M40_PIECE_BANKS&&j<=g;++j)assert(log[g-j]!=log[g]);
        if(g>=M40_PIECE_BANKS)assert(log[g]==log[g-M40_PIECE_BANKS]);   /* comes round after exactly M40_PIECE_BANKS groups */
        assert(c->s->d.pieces_flips==g+1);}
     assert(c->s->d.dispatches==8*4*M40_TABLES);pend(c);}
    /* c. Switch on but refused: one case each. */
    for(unsigned k=0;k<5;++k){
        PCase *c=pbegin();pwarm(c);uint32_t idx=0;unsigned reason=0;
        switch(k){
        case 0:idx=5;reason=M40_PIECES_INDEX;break;
        case 1:c->f.screen_w=1920;c->f.screen_h=1080;reason=M40_PIECES_SIZE;break;
        case 2:screens[0].data=0;reason=M40_PIECES_ADDRESS;break;
        case 3:screens[0].data=(void*)(UINT64_C(0x7a5bc3d10000)+0x100);reason=M40_PIECES_ADDRESS;break;
        default:c->f.pieces_request=19;reason=M40_PIECES_VALUE;break;}
        pplain(c,idx);
        assert(c->s->d.pieces_refused==1&&c->s->d.pieces_reason==reason&&c->s->d.pieces_flips==0);
        screens[0].data=(void*)UINT64_C(0x7a5bc3d10000);pend(c);}
    /* d. Every stop shows the game's own index on the same call, after a group that showed ours. */
    for(unsigned k=0;k<6;++k){
        PCase *c=pbegin();pwarm(c);pgroup(c,0,sizeof commands);unsigned pf=c->s->d.pieces_flips;assert(pf==1);
        switch(k){
        case 0:c->f.run_request=0;break;
        case 1:c->f.hz120=0;break;
        case 2:c->f.setup_request=0;break;
        case 3:c->s->d.runtime->stop=1;break;
        case 4:c->s->d.slow_hold=3;break;
        default:memset((void*)(c->f.base+M40_MV_SLOT),0,8);break;}
        pstop(c,1);assert(c->s->d.pieces_flips==pf);
        if(k==4)assert(c->s->d.slow_hold==2);
        pend(c);}
    /* e. Room: 4 bytes short of the pieces pass and the 16 bytes appends nothing; with exactly that room it runs. */
    {const size_t need=7*MD_PASS_BYTES+3*64*4+MD_PASS_BYTES+16+64*4;
     PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;
     uint32_t *rv=pcall(c,1,need-4,1);
     assert(rv&&*rv==2&&!pused()&&d->status==0&&!d->runtime->stop&&d->room_skips==1&&flip_calls==0&&d->pieces_flips==0&&d->dispatches==0);
     pgroup(c,0,sizeof commands);assert(d->room_skips==1);pend(c);   /* the next frame with room sends again */
     c=pbegin();pwarm(c);pgroup(c,1,need);pend(c);}
    /* e2. A run of frames without room, with the switch on and off: 39 in a row do not stop, a frame with room
     * clears the run, 40 in a row stop data until the game restarts (status 22). Every such frame appends nothing,
     * flips nothing of ours and shows the game's own picture, and so does every frame after the stop. The stop is
     * the usual stop flag: the next hooked flip gives the game its own interval back (3), and it stays there. */
    for(unsigned on=0;on<2;++on){
     const size_t need=7*MD_PASS_BYTES+3*64*4+(on?MD_PASS_BYTES+16+64*4:0);
     PCase *c=pbegin();c->f.pieces_request=on?2:0;pwarm(c);M40Dynamic *d=&c->s->d;
     _Static_assert(M40_ROOM_LATCH==40,"the run length the kit names");
     for(unsigned i=0;i<M40_ROOM_LATCH-1;++i){uint32_t *rv=pcall(c,i&1u,need-4,i&1u);
        assert(rv&&*rv==2&&!pused()&&d->status==0&&!d->runtime->stop&&d->room_skips==i+1&&d->room_run==i+1&&flip_calls==0&&d->dispatches==0);
        assert(c->rate==c->s->profile.rate_run);}
     if(on)pgroup(c,1,need);else pplain(c,1);
     assert(d->room_run==0&&d->room_skips==M40_ROOM_LATCH-1&&d->status==0&&!d->runtime->stop&&d->groups==1&&d->dispatches==7+on);
     if(on)pgroup(c,0,need);else pplain(c,0);   /* data goes on: the frame after is a group as well */
     assert(d->room_run==0&&d->groups==2&&d->status==0);
     for(unsigned i=0;i<M40_ROOM_LATCH;++i){uint32_t *rv=pcall(c,i&1u,need-4,i&1u);
        assert(rv&&*rv==2&&!pused()&&d->room_run==i+1&&flip_calls==4&&d->groups==2&&c->rate==c->s->profile.rate_run);
        if(i<M40_ROOM_LATCH-1)assert(d->status==0&&!d->runtime->stop);else assert(d->status==22&&d->runtime->stop);}
     assert(d->room_skips==2*M40_ROOM_LATCH-1&&d->pieces_flips==2*on);
     _Static_assert(M40_ROOM_LATCH<M40_SLOW_HOLD,"not the slow-frame hold");assert(d->slow_hold==0&&d->refusals==0);
     pstop(c,0);assert(c->rate==c->s->profile.rate_game&&c->s->profile.rate_game==3&&!d->rate_owned);   /* the interval is the game's again */
     for(unsigned i=0;i<6;++i){pstop(c,(i+1)&1u);assert(c->rate==3&&d->status==22&&d->runtime->stop);}
     assert(d->room_skips==2*M40_ROOM_LATCH-1&&d->room_run==M40_ROOM_LATCH&&d->pieces_flips==2*on);pend(c);}
    /* f. A refused base flip: the game's own picture, data held off about 1 s, the queue read at the refusal. A refused
     * detail flip: our picture on that call (its base is on the way), then the same hold. Neither stops data. */
    {PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;fail_data_flip=1;static const unsigned q[][2]={{1,1},{7,5}};qset(2,q);
     uint32_t *rv=pcall(c,1,sizeof commands,1);
     assert(rv&&*rv==2&&!fail_data_flip&&d->status==0&&!d->runtime->stop&&d->pieces_flips==0&&flip_calls==0);
     assert(d->refusals==1&&d->refused_run==1&&d->refused_gc==7&&d->refused_pending==5&&d->slow_hold==M40_REFUSE_HOLD&&d->queue_last==2);
     for(unsigned i=0;i<M40_REFUSE_HOLD;++i)pstop(c,i&1u);
     static const unsigned q2[][2]={{0,1}};qset(1,q2);pstop(c,0);pstop(c,1);   /* the two interval frames after the hold, as after any pause */
     pgroup(c,0,sizeof commands);assert(d->refused_run==0&&d->refusals==1);pend(c);}
    {PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;fail_second_flip=1;
     const uint32_t shown=2u+2u*M40_BANKS+(d->groups%M40_TABLES)%M40_PIECE_BANKS;
     uint32_t *rv=pcall(c,0,sizeof commands,shown);
     assert(rv&&*rv==2&&d->status==0&&!d->runtime->stop&&d->pieces_flips==1&&d->flips==1&&d->refusals==1&&d->slow_hold==M40_REFUSE_HOLD);
     pstop(c,1);pend(c);}
    /* f2. Five refusals in a row, each after its hold, stop data until the game restarts (status 13); four do not. */
    {PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;
     for(unsigned k=1;k<=M40_REFUSE_LATCH;++k){
        fail_data_flip=1;uint32_t *rv=pcall(c,0,sizeof commands,0);assert(rv&&d->refusals==k&&d->refused_run==k);
        if(k<M40_REFUSE_LATCH){assert(d->status==0&&!d->runtime->stop);for(unsigned i=0;i<M40_REFUSE_HOLD+2;++i)pstop(c,i&1u);}
        else assert(d->status==13&&d->runtime->stop);}
     pstop(c,0);pstop(c,1);pend(c);}
    /* f3. Queue: fewer than 3 waiting sends at once; 3 or more waits in 1 ms sleeps and sends when it drops; still 3
     * or more after 30 ms sends nothing (the game's own picture, no data) and the next frame tries again; a queue
     * that cannot be read shows the game's own picture with data as usual; switch off never reads the queue. */
    {PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;
     static const unsigned a[][2]={{1,1}};qset(1,a);pgroup(c,0,sizeof commands);
     assert(sleeps==0&&d->queue_last==2&&d->queue_max==2&&d->brake_waits==0&&queue_reads==1);
     assert(d->queue_hist[2]==1&&d->pre_gc==1&&d->pre_pending==1&&d->max_gc==1&&d->max_pending==1);
     enum{L=M40_QUEUE_LIMIT};static const unsigned b[][2]={{L-1,2},{L-1,1},{0,L-1}};qset(3,b);
     /* no wait on the game's thread: a full queue skips the frame at once */
     pstop(c,1);assert(sleeps==0&&d->queue_last==L+1&&d->queue_max==L+1&&d->brake_waits==1&&d->brake_skips==1);
     const unsigned skips0=1;qset(1,a);
     assert(d->queue_hist[L+1<15?L+1:15]>=1&&d->pre_gc==L-1&&d->pre_pending==2&&d->max_gc==L-1&&d->max_pending==2);   /* pre-wait parts, not the last read */
     static const unsigned full[][2]={{L,0}};qset(1,full);sleeps=0;unsigned g=d->groups,sc=safe_calls,sk=d->brake_skips;pstop(c,0);
     assert(sleeps==M40_QUEUE_WAIT_MS&&d->brake_skips==sk+1&&d->groups==g&&d->status==0&&!d->runtime->stop&&d->queue_max==L+1&&safe_calls==sc);(void)skips0;
     qset(1,a);pgroup(c,1,sizeof commands);assert(d->groups==g+1);
     queue_rc_next=(int)0x80290012u;unsigned r0=d->pieces_refused;pplain(c,0);
     assert(d->pieces_reason==M40_PIECES_QUEUE&&d->pieces_refused==r0+1&&(d->queue_fail&1)&&d->queue_rc==(int)0x80290012u);
     queue_rc_next=0;static const unsigned bad[][2]={{65,0}};qset(1,bad);pplain(c,1);assert(d->queue_fail&2);
     qset(1,a);c->f.pieces_request=0;pplain(c,0);assert(queue_reads==0);pend(c);}
    /* f5. The GPU wait refused: no pass of ours, no header bit, the game's own picture, data as usual, reason 6. */
    {PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;safe_refuse=1;unsigned r0=d->pieces_refused;pplain(c,1);
     assert(safe_calls==1&&d->pieces_reason==M40_PIECES_SAFE&&d->pieces_refused==r0+1&&d->pieces_flips==0);
     pgroup(c,0,sizeof commands);pend(c);}
    /* f4. The switch's frame: the counter of the first hooked flip that saw the byte change, both ways; the group on
     * that flip carries the same counter in its base header. */
    {PCase *c=pbegin();c->f.pieces_request=0;pwarm(c);M40Dynamic *d=&c->s->d;assert(!d->switch_on);
     pplain(c,0);c->f.pieces_request=1;pgroup(c,1,sizeof commands);const uint32_t on=d->frames;
     assert(d->switch_on==1&&d->switch_frame==on);
     const uint8_t *t=(const uint8_t*)M40_SYS(d)->setup.table.va+((d->groups-1)%M40_TABLES)*0x1000u;assert((word(t+0x7c)>>8&255u)==(on&255u));
     pgroup(c,0,sizeof commands);assert(d->switch_frame==on);
     c->f.pieces_request=0;pplain(c,1);assert(!d->switch_on&&d->switch_frame==on+2);pend(c);}
    /* g. The switch toggled on, off, on between consecutive hooked flips is followed on the same call. */
    {PCase *c=pbegin();pwarm(c);M40Dynamic *d=&c->s->d;static const uint8_t sw[]={1,0,1,1,0,1,0,0,1};unsigned on=0;
     for(unsigned i=0;i<sizeof sw;++i){c->f.pieces_request=sw[i];if(sw[i]){pgroup(c,i&1u,sizeof commands);++on;}else pplain(c,i&1u);
        assert(d->pieces_flips==on&&!d->pieces_refused);}
     pend(c);}
    /* h. Setup with pieces: M40_PICTURES registered (the mock checks aligned and distinct), 8 shaders (9 in the scene build), group limit other than 2 refused. */
    {PCase *c=pbegin();setup40(c->s,&video,&c->f);
     assert(c->s->d.phase==M40_READY&&c->s->d.status==0&&register_calls==1&&registered_count==M40_PICTURES&&shader_calls==9&&M40_PROGRAMS==8+M40_SCENE);pend(c);
     c=pbegin();MdProfile *p=&c->s->profile;p->group_limit=1;p->crc32=md_crc32(p,offsetof(MdProfile,crc32));
     c->s->meta_crc=md_crc32(c->s->programs,sizeof(*c->s)-offsetof(MdState,programs));assert(!md_profile_validate(p));
     setup40(c->s,&video,&c->f);
     assert(c->s->d.phase==M40_FAILED&&c->s->d.status==17&&nowned==0&&register_calls==0&&shader_calls==0);pend(c);}
    /* The pieces bundle carries the base data program WITHOUT its six-bit form (../packer/build.py, eight_bit()).
     * So a state whose profile asks for the six-bit form, with every checksum made right again, must be refused
     * at setup (status 17, nothing taken): the form can never be asked for in a running game. */
    {PCase *c=pbegin();MdProfile *p=&c->s->profile;p->flags|=MD_SIX_BIT;p->crc32=md_crc32(p,offsetof(MdProfile,crc32));
     c->s->meta_crc=md_crc32(c->s->programs,sizeof(*c->s)-offsetof(MdState,programs));assert(md_profile_validate(p));
     setup40(c->s,&video,&c->f);
     assert(c->s->d.phase==M40_FAILED&&c->s->d.status==17&&nowned==0&&register_calls==0&&shader_calls==0);pend(c);}
    /* A game program header that is not the expected one: the runtime block is taken first
     * and the header copied into it, so the refusal (status 16) must free it again, with nothing registered and no
     * program created; the next hooked flip is the game's own. */
    {PCase *c=pbegin();c->src[7]^=0x40;setup40(c->s,&video,&c->f);
     /* the runtime block is kept after a failed setup (it holds the setup diary); nothing else is held */
     assert(c->s->d.phase==M40_FAILED&&c->s->d.status==16&&c->s->d.runtime&&nowned==1&&register_calls==0&&shader_calls==0);
     uint32_t *rv=pcall(c,0,sizeof commands,0);assert(rv&&*rv==2&&!pused());pend(c);}
    /* i. Setup switch off after pieces pictures were shown: drain, then exactly one unregister. */
    {PCase *c=pbegin();M40Dynamic *d=&c->s->d;unsigned u0=unregister_calls;pwarm(c);
     pgroup(c,0,sizeof commands);pgroup(c,1,sizeof commands);assert(d->pieces_flips==2&&d->since_flip==0);
     c->f.setup_request=0;
     for(unsigned i=1;i<M40_DRAIN_FRAMES;++i){pstop(c,i&1u);assert(d->phase==M40_READY&&unregister_calls==u0&&d->since_flip==i&&d->pieces_flips==2);}
     pstop(c,0);assert(d->phase==M40_STOPPED&&unregister_calls==u0+1&&d->status==0&&d->pieces_flips==2);
     pstop(c,1);assert(d->phase==M40_STOPPED&&unregister_calls==u0+1);pend(c);}
}
/* The unpacker (../packer/slot2_unlzma.h). Every buffer here is its exact size from malloc, so a read
 * or write one byte outside any of them stops the test (the address checker this test is built with). */
static unsigned room_same,room_refused,room_caught;
static void room_try(const uint8_t *in,uint32_t n,const uint8_t *good,uint32_t where,uint32_t first_harmless){
    uint8_t *exact=malloc(n?n:1),*out=malloc(S2_RAW_BYTES);uint16_t *probs=malloc(S2_LZ_PROBS*2u);assert(exact&&out&&probs);
    memcpy(exact,in,n);
    if(s2_unlzma(exact,n,out,S2_RAW_BYTES,probs))++room_refused;
    else if(memcmp(out,good,S2_RAW_BYTES)){assert(md_crc32(out,S2_RAW_BYTES)!=S2_RAW_CRC);++room_caught;}   /* wrong bytes: the CRC says so */
    else{assert(where>=first_harmless);++room_same;}   /* the right bytes all the same: only from the stream's closing bytes */
    free(exact);free(out);free(probs);
}
static void room_cases(void){
    MdState *s=fresh();
    uint8_t *good=malloc(S2_RAW_BYTES),*copy=malloc(S2_BLOB_BYTES);uint16_t *probs=malloc(S2_LZ_PROBS*2u);assert(good&&copy&&probs);
    /* 1. The packed bundle unpacks to the bytes of its CRC. */
    assert(!s2_unlzma(s->blob,S2_BLOB_BYTES,good,S2_RAW_BYTES,probs)&&md_crc32(good,S2_RAW_BYTES)==S2_RAW_CRC);
    /* 2. Cut short at every length: refused, or caught by the CRC; the right bytes come out only when no more than
     *    the stream's closing bytes are missing (S2_ROOM_TAIL: the end mark and the coder's last five bytes). */
    enum {S2_ROOM_TAIL=16};
    for(uint32_t n=0;n<S2_BLOB_BYTES;++n)room_try(s->blob,n,good,n,S2_BLOB_BYTES-S2_ROOM_TAIL);
    assert(room_refused+room_caught+room_same==S2_BLOB_BYTES&&room_same<=S2_ROOM_TAIL&&room_refused+room_caught>=S2_BLOB_BYTES-S2_ROOM_TAIL);
    const unsigned cut_refused=room_refused,cut_caught=room_caught,cut_same=room_same;room_refused=room_caught=room_same=0;
    /* 3. Damaged: each byte in turn with one bit changed, the bit moving with the byte. The same rule; a changed
     *    byte is harmless only among the closing bytes. The stream's first byte must be zero: anything else is refused. */
    for(uint32_t i=0;i<S2_BLOB_BYTES;++i){
        memcpy(copy,s->blob,S2_BLOB_BYTES);copy[i]^=(uint8_t)(1u<<(i&7u));
        room_try(copy,S2_BLOB_BYTES,good,i,S2_BLOB_BYTES-S2_ROOM_TAIL);}
    assert(room_refused+room_caught+room_same==S2_BLOB_BYTES&&room_same<=S2_ROOM_TAIL);
    {memcpy(copy,s->blob,S2_BLOB_BYTES);copy[0]=1;assert(s2_unlzma(copy,S2_BLOB_BYTES,good,S2_RAW_BYTES,probs)==-1);
     assert(!s2_unlzma(s->blob,S2_BLOB_BYTES,good,S2_RAW_BYTES,probs));}
    /* 4. Asked for more bytes than the stream holds, or handed nothing: refused. Asked for none: nothing is written. */
    {uint8_t *more=malloc(S2_RAW_BYTES+4096u);assert(more&&s2_unlzma(s->blob,S2_BLOB_BYTES,more,S2_RAW_BYTES+4096u,probs));free(more);
     uint8_t none=0x5a;assert(s2_unlzma(s->blob,4,&none,1,probs)&&!s2_unlzma(s->blob,S2_BLOB_BYTES,&none,0,probs)&&none==0x5a);}
    /* 5. Bytes that are no stream at all, 2,000 different ones: it comes back every time (and never the bundle). */
    {uint32_t seed=0x2545f491u;unsigned came_back=0;
     for(unsigned k=0;k<2000;++k){for(uint32_t i=0;i<S2_BLOB_BYTES;++i){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;copy[i]=(uint8_t)(seed>>11);}
        copy[0]=0;uint8_t *out=malloc(S2_RAW_BYTES);assert(out);
        assert(s2_unlzma(copy,S2_BLOB_BYTES,out,S2_RAW_BYTES,probs)||md_crc32(out,S2_RAW_BYTES)!=S2_RAW_CRC);++came_back;free(out);}
     assert(came_back==2000);}
    free(good);free(copy);free(probs);free(s);
    /* 6. Setup with a damaged bundle and every checksum of the state made right again: it ends as a failed setup
     *    does (status 21, data never on, nothing registered, no program handed to the GPU), both pools given
     *    back, the block kept for its diary. A good state sets up, and leaves the unpacker's tables cleared. */
    for(unsigned damage=0;damage<3;++damage){
        PCase *c=pbegin();MdState *b=c->s;
        if(damage==0)b->blob[S2_BLOB_BYTES/2u]^=0x10;            /* one bit in the middle */
        if(damage==1)memset(b->blob+S2_BLOB_BYTES/3u,0,64);      /* a run of zeros */
        if(damage==2)memset(b->blob,0xff,S2_BLOB_BYTES);         /* nothing left of it */
        b->meta_crc=md_crc32(b->programs,sizeof(*b)-offsetof(MdState,programs));
        setup40(b,&video,&c->f);
        assert(b->d.phase==M40_FAILED&&b->d.status==21&&register_calls==0&&shader_calls==0&&b->d.runtime&&nowned==3);
        assert(!b->d.runtime->setup.code.va&&!b->d.runtime->setup.table.va&&!b->d.runtime->registered&&!b->d.runtime->shader_created);
        for(unsigned i=0;i<20;++i){uint32_t *rv=pcall(c,i&1u,sizeof commands,i&1u);assert(rv&&*rv==2);}   /* the game's own picture, untouched */
        assert(b->d.phase==M40_FAILED&&b->d.status==21&&flip_calls==0&&b->d.groups==0&&c->rate==3);pend(c);}
    {PCase *c=pbegin();setup40(c->s,&video,&c->f);assert(c->s->d.phase==M40_READY&&c->s->d.status==0&&shader_calls==M40_PROGRAMS);
     const uint8_t *pool=c->s->d.runtime->setup.code.va;
     for(unsigned i=M40_PACKETS_OFF+M40_TABLES*M40_PROGRAMS*148u;i<MD_POOL_SIZE;++i)assert(!pool[i]);
     assert(md_crc32(pool+M40_CODE_OFF,S2_RAW_BYTES)==S2_RAW_CRC);pend(c);}
    (void)cut_same;
    static char said[1024];
    snprintf(said,sizeof said,"scene build: the profile's ranges hold for the packed block, and the short check on the console refuses a wrong mark, size, "
        "family, 60 Hz, the six-bit form and a picture size out of range; the LZMA bundle unpacks to its CRC; cut short at each of %u lengths: %u refused, "
        "%u caught by the CRC, %u complete (closing bytes only); one bit changed in each of %u bytes: %u refused, %u caught by the CRC, %u harmless (closing bytes only); 2000 "
        "random streams come back; a setup with a damaged bundle fails with status 21 and shows the game's picture; ",
        (unsigned)S2_BLOB_BYTES,cut_refused,cut_caught,cut_same,(unsigned)S2_BLOB_BYTES,room_refused,room_caught,room_same);
    room_said=said;
}
#define ROOM_SAID "%s"
#ifndef HUD_SAID
#define HUD_SAID ""
#endif
#ifndef SCENE_SAID
#define SCENE_SAID ""
#endif
int main(void){
    (void)last_game_shown;(void)registered_count;
    rate_cases();watch_cases();
    pieces_cases();
    pieces2_cases();
    two_cases();
    hud_cases();
#if M40_SCENE
    scene_cases();
#endif
    room_cases();
    M40Dynamic output={0};uint8_t record[128]={0};
    for(unsigned i=48;i<128;++i)record[i]=0xa5;put32(record+8,0xd);
    output.output_limit_ticks=100;
    assert(output120_result(&output,record,0,1000,1500)==1);
    assert(!output.output_stop&&output.max_ticks==500&&output.reserved==0xd);
    put32(record+8,0xc);assert(!output120_result(&output,record,0,2000,2010));
    assert(!output.output_stop&&output.reserved==0xc);
    put32(record+8,0xd);record[127]=0;
    assert(!output120_result(&output,record,0,3000,3010)&&output.output_stop);
    record[127]=0xa5;assert(!output120_result(&output,record,0,4000,4010));
    MdState *s=calloc(1,sizeof(*s));assert(s);
    file(M40_STATE_FILE,s,sizeof(*s));HOST_API(s);
    /* The profile's number ranges, checked here on the very block the build packed. The sender has only a
     * short check on the console (entry.c, profile_refused), so this line is where its ranges are checked. */
    assert(!md_profile_validate(&s->profile)&&!profile_refused(&s->profile));
    /* The short check still refuses a block of another kind whose own checksum is right. */
    {MdProfile p=s->profile;p.magic^=1u;assert(profile_refused(&p));p=s->profile;p.size=(uint16_t)(p.size+1u);assert(profile_refused(&p));
     p=s->profile;p.reserved=2;assert(profile_refused(&p));p=s->profile;p.flags&=(uint16_t)~MD_120HZ;assert(profile_refused(&p));
     p=s->profile;p.flags|=MD_SIX_BIT;assert(profile_refused(&p));p=s->profile;p.image_bytes=0;assert(profile_refused(&p));
     p=s->profile;p.image_bytes+=4096u;assert(profile_refused(&p));p=s->profile;p.image_bytes=MD_IMAGE_MAX+0x10000u;assert(profile_refused(&p));}
    uint8_t src[304];source_fixture(src);
    uint8_t rate=2;uint8_t dcb[0x40]={0};_Alignas(16) uint8_t commands[4096]={0};
    put64(dcb+0x10,(uintptr_t)commands);put64(dcb+0x18,(uintptr_t)(commands+sizeof(commands)));
    MdFrame f={.ctx=(void*)0x1234,.dcb=dcb,.handle=42,.mode=9,.expected_handle=42,
        .screen_count=2,.cadence=33333,.second_output=0,.hdr_format=0x18,
        .setup_request=1,.run_request=1,.rate=&rate,.source_header=src,.hz120=1,.base=bare_game()};
    MdState *bad=malloc(sizeof(*bad));assert(bad);memcpy(bad,s,sizeof(*bad));
    memset(bad->pre,0,sizeof(bad->pre));memset(bad->post,0,sizeof(bad->post));
    bad->meta_crc=md_crc32(bad->programs,sizeof(*bad)-offsetof(MdState,programs));
    setup40(bad,&video,&f);
    assert(bad->d.phase==M40_FAILED&&bad->d.status==17&&nowned==0&&register_calls==0&&shader_calls==0);
    free(bad);assert(sync_ok(s));
    assert(frame_ok(s,&f));setup40(s,&video,&f);
    assert(s->d.phase==M40_READY&&s->d.status==0&&register_calls==1&&shader_calls==M40_PROGRAMS);
    /* The two checksum words are zero in the state and come from the game's header at setup. */
    assert(!word(s->packet+64)&&!word(s->packet+76)&&word(src+0xa4)&&word(src+0xac));
    for(unsigned page=0;page<M40_TABLES;++page)for(unsigned id=0;id<7;++id)
        assert(word(s->d.runtime->packets[page][id]+64)==word(src+0xa4)&&
               word(s->d.runtime->packets[page][id]+76)==word(src+0xac));
    for(unsigned id=0;id<7;++id){
        uint32_t wanted=0x984u|(s->programs[id].lds_bytes?0x8000u:0u);
        assert(word(s->d.runtime->packets[0][id]+92)==wanted);
        for(unsigned b=1;b<M40_TABLES;++b)assert(word(s->d.runtime->packets[b][id]+92)==wanted);
    }
    assert(s->d.runtime->packets[0][S2_GATHER_TILES_INDEX][88]!=s->d.runtime->packets[0][0][88]);
    assert(s->d.runtime->packets[1][S2_WRITE_WIRE_INDEX][132]==(1920&255));
    assert(rate40(s,&f,1)==0&&rate==1);
    assert(rate40(s,&f,1)==0);
    assert(rate40(s,&f,1)==1);
    uint8_t mv[32]={0},z[32]={0};s->d.frames=91;
    group40(s,&video,&f,mv,z);
    assert(s->d.groups==1&&flip_calls==2&&s->d.flips==2);
    assert(s->d.dispatches==7);
    assert(dcb_u64(dcb,0x10)==(uintptr_t)commands+7*MD_PASS_BYTES);
    unsigned cursor=0,packets=0,used=(unsigned)(dcb_u64(dcb,0x10)-(uintptr_t)commands)/4;
    while(cursor<used){
        uint32_t header=word(commands+cursor*4);assert((header>>30)==3);
        unsigned op=(header>>8)&255u;assert(op==0x58||op==0x76||op==0x15||op==0x46);
        cursor+=((header>>16)&0x3fffu)+2;assert(cursor<=used);++packets;
    }
    assert(cursor==used&&packets>=11*s->d.dispatches);
    const uint8_t*t=(const uint8_t*)M40_SYS(&s->d)->setup.table.va;
    uint32_t a=word(t+0x910),b=word(t+0x914),c=word(t+0x918);
    assert(field(a,b,c,0,8)==0xd7&&field(a,b,c,8,4)==4&&
           field(a,b,c,68,4)==13&&field(a,b,c,72,8)==91&&
           field(a,b,c,80,2)==2&&field(a,b,c,82,2)==2&&
           field(a,b,c,88,8)==crc8(a,b,c));
    assert(s->d.runtime->packets[0][S2_WRITE_WIRE_INDEX][84]==0x12);
    /* These transitions rely on the game passing interval - 1 to the video library each frame. */
    s->d.since_flip=1;assert(!rate40(s,&f,0)&&rate==1);
    s->d.since_flip=2;assert(!rate40(s,&f,0)&&rate==3&&!s->d.rate_owned&&s->d.game_owned);
    f.hz120=0;assert(!rate40(s,&f,0)&&rate==2&&!s->d.game_owned);
    rate=0xff;assert(!rate40(s,&f,0)&&rate==0xff);
    f.hz120=1;assert(!rate40(s,&f,0)&&rate==3&&s->d.game_owned);
    rate=0xff;assert(!rate40(s,&f,1)&&rate==1);
    assert(!rate40(s,&f,1));assert(rate40(s,&f,1));
    s->d.since_flip=1;f.hz120=0;assert(!rate40(s,&f,0)&&rate==1);
    s->d.since_flip=2;assert(!rate40(s,&f,0)&&rate==2&&!s->d.game_owned&&!s->d.rate_owned);
    f.hz120=1;rate=9;assert(!rate40(s,&f,1)&&rate==9&&s->d.status==23);
    f.hz120=0;assert(!rate40(s,&f,0)&&rate==9);
    f.hz120=1;rate=2;assert(!rate40(s,&f,0)&&rate==3);
    f.setup_request=0;assert(!rate40(s,&f,0)&&rate==2);
    printf("40 fps sender: setup refused at interval 4, 1 and 0xff and without 120 Hz; blank cache packets "
           "rejected; %d banks rotate and each group writes only its own; %u dispatches and %u flips per group; interval 3 -> 1 -> 3; foreign interval stops the "
           "run; slow-frame watch: no trip at 25 to 40 fps or on one long frame, a 2 s stall recovers, a held flip rate stops data at the third trip: "
           PIECES_SAID PIECES_L2 PIECES_L3 ROOM_SAID HUD_SAID SCENE_SAID "PASS (host mocks)\n",M40_BANKS,s->d.dispatches,s->d.flips,room_said);
    return 0;
}

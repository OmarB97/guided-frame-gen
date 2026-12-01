/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#define M40_HOST 1
#include "entry.c"
_Static_assert(M40_BANKS>=3||M40_DATA_FIRST,"picture-first order: two banks let group N write the pictures of group N-2 while they are on screen or queued");
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct Owned { void *p; size_t n; } owned[40];
static unsigned nowned, shader_calls, register_calls, flip_calls, game_flips, unregister_calls;
static uint8_t dcb[0x40];static _Alignas(16) uint8_t commands[8192];
static uintptr_t data_flip_cursor[2],game_flip_cursor;static unsigned data_flips_at_game_flip;
static void *keep(void *p,size_t n){assert(p&&nowned<40);owned[nowned++]=(struct Owned){p,n};return p;}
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
    assert(p&&fmt==UINT64_C(0x8100070422000000)&&tile==0&&w==1920&&h==1080&&!o&&!d&&!clear);
}
static int register_buffers(int32_t handle,int32_t set,int32_t start,MdVideoBuffer *b,int32_t count,
                            MdVideoAttribute *attr,int32_t category,void *option){
    assert(handle==42&&set==1&&start==2&&count==2*M40_BANKS&&b&&attr&&!category&&!option);
    /* every registered picture is its own 64 KiB-aligned allocation */
    for(int i=0;i<count;++i){assert(b[i].data&&!((uintptr_t)b[i].data&0xffff));for(int j=0;j<i;++j)assert(b[j].data!=b[i].data);}
    ++register_calls;return 0;
}
static int unregister_buffers(int32_t handle,int32_t set){assert(handle==42&&set==1);++unregister_calls;return 0;}
static uint32_t *flip(void *dcb,uint32_t handle,uint32_t index,uint32_t mode,int64_t arg){
    static uint32_t result=1,game_result=2;
    if(arg!=-1){   /* the game's own flip (data-first order only): its own index and argument */
        assert(M40_DATA_FIRST&&dcb&&handle==42&&index<2&&mode==9&&arg==0x1234567890ll);
        game_flip_cursor=(uintptr_t)dcb_u64(dcb,0x10);data_flips_at_game_flip=flip_calls;++game_flips;return &game_result;}
    /* group g shows bank g%M40_BANKS: base index 2+bank*2, then detail 3+bank*2 */
    assert(dcb&&handle==42&&index==2u+((flip_calls/2u)%M40_BANKS)*2u+(flip_calls&1u)&&mode==9&&arg==-1);
    data_flip_cursor[flip_calls&1u]=(uintptr_t)dcb_u64(dcb,0x10);
    ++flip_calls;return &result;
}
static void dirty(void *ctx){assert(ctx==(void*)0x1234);}
static const MdVideoApi video={attribute,register_buffers,unregister_buffers,flip,dirty};
/* A mock game image, so the real per-frame path (tick40, hook_order) runs on the host: the two descriptor
 * roots (motion 0xd6fabe0, depth 0xbf1a428) lead through rt+8 -> tex+0x28 -> mem+0x18 to a 32-byte descriptor
 * whose size words are the profile's. */
static uintptr_t fake_game(const MdProfile *p){
    uint8_t *g=calloc(1,0xd6fabe0+0x100);assert(g);
    static const uintptr_t roots[2]={0xd6fabe0,0xbf1a428};
    for(unsigned i=0;i<2;++i){
        uintptr_t *rt=calloc(8,8),*tex=calloc(8,8),*mem=calloc(8,8);uint8_t *desc=calloc(1,32);assert(rt&&tex&&mem&&desc);
        put32(desc+4,p->in_d1_value);put32(desc+8,p->in_d2_value);desc[0]=(uint8_t)(0x11*(i+1));
        mem[3]=(uintptr_t)desc;tex[5]=(uintptr_t)mem;rt[1]=(uintptr_t)tex;memcpy(g+roots[i],&rt,sizeof rt);
    }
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
/* The game's own interval is 120 / fps once something has given it 120 Hz output: 3 at 40 fps. */
static MdState *fresh(void){
    MdState *s=calloc(1,sizeof(*s));assert(s);
    file("out/state.bin",s,sizeof(*s));s->d.api=api;return s;
}
static MdFrame frame(uint8_t *rate,const uint8_t *src,uint32_t cadence,uint8_t hz120){
    memset(dcb,0,sizeof dcb);put64(dcb+0x10,(uintptr_t)commands);put64(dcb+0x18,(uintptr_t)(commands+sizeof(commands)));
    MdFrame f={.ctx=(void*)0x1234,.dcb=dcb,.handle=42,.mode=9,.expected_handle=42,
        .screen_count=2,.cadence=cadence,.second_output=0,.hdr_format=0x18,
        .setup_request=1,.run_request=1,.rate=rate,.source_header=src,.hz120=hz120};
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
    assert(s->d.phase==M40_READY&&s->d.status==0&&s->d.rate_stock==3&&register_calls==1&&shader_calls==7);
    assert(rate40(s,&f,1)==0&&rate==1);            /* RUN: interval 1 for the data pictures */
    assert(rate40(s,&f,1)==0);assert(rate40(s,&f,1)==1);
    uint8_t mv[32]={0},z[32]={0};s->d.frames=91;group40(s,&video,&f,mv,z);
    assert(s->d.groups==1&&flip_calls==2&&s->d.flips==2&&s->d.dispatches==7);
    /* Header fields as the PC reads them. Base: magic, version 2, lead (1 = the pair belongs to the next game
     * picture, data-first order; 2 otherwise), header check over the first 72 bits, counter and its inverse.
     * Detail: version 4, lead always 2, counter, check over 88 bits. */
    {const uint8_t *tb=s->d.setup.table.va;uint32_t a=word(tb+0x74),b=word(tb+0x78),c=word(tb+0x7c);uint8_t crc=0;
     for(unsigned i=0;i<72;++i){crc^=(uint8_t)(bit(a,b,c,i)<<7);crc=(crc&0x80)?(uint8_t)((crc<<1)^7):(uint8_t)(crc<<1);}
     assert(field(a,b,c,0,8)==0xd7&&field(a,b,c,8,4)==2&&field(a,b,c,12,4)==8&&field(a,b,c,16,12)==960&&field(a,b,c,28,12)==540);
     assert(field(a,b,c,40,13)==2560&&field(a,b,c,53,13)==1440&&field(a,b,c,66,2)==(M40_DATA_FIRST?1u:2u)&&field(a,b,c,68,4)==0);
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
    {uint8_t *table=s->d.setup.table.va;static uint8_t before[M40_TABLES*0x1000];unsigned last_use[M40_TABLES],last_bank[M40_BANKS];
     for(unsigned b=0;b<M40_TABLES;++b)last_use[b]=b==0?0:~0u;
     for(unsigned b=0;b<M40_BANKS;++b)last_bank[b]=b==0?0:~0u;
     for(unsigned b=0;b<M40_BANKS;++b)for(unsigned c=0;c<b;++c)assert(s->d.runtime->images[b*2].data!=s->d.runtime->images[c*2+1].data);
     for(unsigned b=0;b<M40_TABLES;++b)for(unsigned c=0;c<b;++c)
        for(unsigned id=0;id<7;++id)assert(memcmp(s->d.runtime->packets[b][id]+8,s->d.runtime->packets[c][id]+8,8));
     for(unsigned g=1;g<2*M40_TABLES+2;++g){
        unsigned page=g%M40_TABLES,bank=g%M40_BANKS;uint8_t *t=table+page*0x1000u;
        put64(dcb+0x10,(uintptr_t)commands);memset(commands,0,sizeof commands);memcpy(before,table,sizeof before);
        s->d.frames=91+g;group40(s,&video,&f,mv,z);
        assert(s->d.groups==g+1&&flip_calls==2*(g+1));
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
#if M40_DATA_FIRST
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
            const uint8_t *tb=(const uint8_t*)o->d.setup.table.va+((data0/2+g)%M40_TABLES)*0x1000u;
            assert(tb[0]==0x11&&tb[0x20]==0x22&&(word(tb+0x7c)>>8&255u)==call+1);
        }
     }
     /* room: three flips' worth is reserved before anything is appended; 4 bytes short appends nothing */
     put64(dcb+0x10,(uintptr_t)commands);put64(dcb+0x18,(uintptr_t)(commands+7*MD_PASS_BYTES+3*64*4-4));
     unsigned before=flip_calls;uint32_t *rv=hook_order(o,&video,&of,0,0x1234567890ll);
     assert(rv&&*rv==2&&flip_calls==before&&o->d.status==22&&o->d.runtime->stop&&dcb_u64(dcb,0x10)==(uintptr_t)commands);
     free(o);}
#endif
    s->d.since_flip=1;assert(!rate40(s,&f,0)&&rate==1); /* two hooked frames before returning */
    s->d.since_flip=2;assert(!rate40(s,&f,0)&&rate==3&&!s->d.rate_owned&&s->d.game_owned);
    rate=0xff;assert(!rate40(s,&f,0)&&rate==3&&s->d.status==0); /* 0xff is the game working it out again */
    rate=4;assert(!rate40(s,&f,1)&&rate==4&&s->d.status==23&&s->d.runtime->stop); /* foreign: stop */
    s->d.status=0;s->d.runtime->stop=0;rate=3;
    f.hz120=0;s->d.since_flip=2;assert(!rate40(s,&f,0)&&rate==3&&!s->d.game_owned); /* mode loss: stock 3 */
    f.hz120=1;assert(!rate40(s,&f,0)&&rate==3&&s->d.game_owned);
    f.setup_request=0;s->d.since_flip=2;assert(!rate40(s,&f,0)&&rate==3&&!s->d.game_owned&&!s->d.rate_owned);
    /* Setup switch off after data has run: the interval goes back after 2 hooked frames as before, but the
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
int main(void){
    rate_cases();watch_cases();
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
    file("out/state.bin",s,sizeof(*s));s->d.api=api;
    uint8_t src[304];source_fixture(src);
    uint8_t rate=2;uint8_t dcb[0x40]={0};_Alignas(16) uint8_t commands[4096]={0};
    put64(dcb+0x10,(uintptr_t)commands);put64(dcb+0x18,(uintptr_t)(commands+sizeof(commands)));
    MdFrame f={.ctx=(void*)0x1234,.dcb=dcb,.handle=42,.mode=9,.expected_handle=42,
        .screen_count=2,.cadence=33333,.second_output=0,.hdr_format=0x18,
        .setup_request=1,.run_request=1,.rate=&rate,.source_header=src,.hz120=1};
    MdState *bad=malloc(sizeof(*bad));assert(bad);memcpy(bad,s,sizeof(*bad));
    memset(bad->pre,0,sizeof(bad->pre));memset(bad->post,0,sizeof(bad->post));
    bad->meta_crc=md_crc32(bad->programs,sizeof(*bad)-offsetof(MdState,programs));
    setup40(bad,&video,&f);
    assert(bad->d.phase==M40_FAILED&&bad->d.status==17&&nowned==0&&register_calls==0&&shader_calls==0);
    free(bad);assert(sync_ok(s));
    assert(frame_ok(s,&f));setup40(s,&video,&f);
    assert(s->d.phase==M40_READY&&s->d.status==0&&register_calls==1&&shader_calls==7);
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
#if M40_PROBE_PASSES
    assert(s->d.groups==1&&flip_calls==0&&s->d.flips==0&&s->d.runtime->stop);
    assert(s->d.dispatches==M40_PROBE_PASSES);
    assert(dcb_u64(dcb,0x10)==(uintptr_t)commands+M40_PROBE_PASSES*MD_PASS_BYTES);
#else
    assert(s->d.groups==1&&flip_calls==2&&s->d.flips==2);
    assert(s->d.dispatches==7);
    assert(dcb_u64(dcb,0x10)==(uintptr_t)commands+7*MD_PASS_BYTES);
#endif
    unsigned cursor=0,packets=0,used=(unsigned)(dcb_u64(dcb,0x10)-(uintptr_t)commands)/4;
    while(cursor<used){
        uint32_t header=word(commands+cursor*4);assert((header>>30)==3);
        unsigned op=(header>>8)&255u;assert(op==0x58||op==0x76||op==0x15||op==0x46);
        cursor+=((header>>16)&0x3fffu)+2;assert(cursor<=used);++packets;
    }
    assert(cursor==used&&packets>=11*s->d.dispatches);
    const uint8_t*t=(const uint8_t*)s->d.setup.table.va;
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
           "rejected; %d banks rotate and each group writes only its own; %u dispatches and %u flips per group; interval 3 -> 1 -> 3; foreign interval stops the run; slow-frame watch: no trip at 25 to 40 fps or on one long frame, a 2 s stall recovers, a held flip rate stops data at the third trip: "
           "PASS (host mocks)\n",M40_BANKS,s->d.dispatches,s->d.flips);
    return 0;
}

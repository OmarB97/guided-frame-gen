/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef memset
#define MD_FLEX_IMAGE 1
#define MD_LAYOUT_ONLY 1
#include "entry.c"
void md_hook(void) {}

static void *raw[6];static size_t raw_size[6];
static int malloc_calls,free_calls,query_calls,pool_allocs,pool_frees;
static int create_calls,reg_calls,unreg_calls,flip_calls,dirty_calls;
static int fail_malloc_at,fail_query_at,fail_reg,fail_unreg,fail_flip,missing_desc;
static int bad_class_at,bad_prot_at,fail_reserve_at,fail_alloc_at;
static int fail_table_protect,fail_shader,fail_shader_changed,reserve_calls,alloc_calls;
static uint32_t indices[32];
static uint8_t motion[32],depth[32],rate;
static uint8_t target_header[MD_HEADER_SIZE],game_source_header[MD_HEADER_SIZE];
static uint8_t file_source_header[MD_HEADER_SIZE];
static uint8_t dcb[0x40];
static _Alignas(16) uint8_t commands[8192];
static uintptr_t expected_append_start;
static MdProfile *expected_profile;
static int reserve(void **p,size_t n,int flags,size_t align)
{assert(flags==0&&align==MD_ALIGN);
 if(++reserve_calls==fail_reserve_at)return -51;
 *p=aligned_alloc(align,n);assert(*p);return 0;}
static uint64_t direct_size(void){return UINT64_C(0x355600000);}
static int alloc(int64_t a,int64_t b,size_t n,size_t align,int type,int64_t *phys)
{assert(a==0&&b==(int64_t)direct_size()&&n==MD_POOL_SIZE&&align==MD_ALIGN&&type==0xb);
 if(++alloc_calls==fail_alloc_at)return -52;
 *phys=++pool_allocs;return 0;}
static int map(void **p,size_t n,int prot,int flags,int64_t phys,size_t align)
{assert(*p&&n==MD_POOL_SIZE&&prot==0xf3&&flags==0x10&&phys&&align==MD_ALIGN);return 0;}
static int unmap(void *p,size_t n)
{assert(p&&n==MD_POOL_SIZE);free(p);return 0;}
static int release(int64_t phys,size_t n)
{assert(phys&&n==MD_POOL_SIZE);pool_frees++;return 0;}
static int protect_table(void *p,size_t n,int type,int prot)
{assert(p&&n==MD_POOL_SIZE&&type==0xb&&prot==0x12);
 return fail_table_protect?-53:0;}
static int shader(void **obj,const void *hdr,const void *code)
{assert(*obj==hdr&&code==(const uint8_t *)hdr+MD_CODE_OFFSET);
 create_calls++;if(fail_shader==create_calls){if(fail_shader_changed)*obj=(void *)code;return -54;}
 *obj=(void *)code;return 0;}
static void *game_malloc(size_t n)
{
    assert(expected_profile&&n==expected_profile->image_bytes+MD_ALIGN);
    if(++malloc_calls==fail_malloc_at)return 0;
    void *p=malloc(n);assert(p);
    assert(malloc_calls<=6);
    raw[malloc_calls-1]=p;raw_size[malloc_calls-1]=n;return p;
}
static void game_free(void *p)
{
    for(int i=0;i<6;i++)if(raw[i]==p){free(p);raw[i]=0;free_calls++;return;}
    assert(!"free of unowned image");
}
static int reject_mprotect(const void *p,size_t n,int prot)
{(void)p;(void)n;(void)prot;assert(!"no mprotect");return -1;}
static int query(const void *p,int flags,void *out,size_t n)
{
    assert(p&&flags==0&&n==0x48);
    query_calls++;
    if(query_calls==fail_query_at)return -22;
    MdVirtualQueryInfo *q=out;
    for(int i=0;i<6;i++)if(raw[i]&&(uintptr_t)p>=(uintptr_t)raw[i]&&
        (uintptr_t)p<(uintptr_t)raw[i]+raw_size[i]){
        q->start=raw[i];q->end=(uint8_t *)raw[i]+raw_size[i];
        q->prot=query_calls==bad_prot_at?3:0xf3;
        q->flags=query_calls==bad_class_at?1:0x12;return 0;
    }
    assert(!"query outside malloc block");return -1;
}
static const MdApi api={reserve,direct_size,alloc,map,unmap,release,
                         protect_table,shader,game_malloc,game_free,
                         reject_mprotect,query};
static void attr(MdVideoAttribute *a,uint64_t format,uint32_t tiling,
                 uint32_t w,uint32_t h,uint64_t option,uint32_t dcc,uint64_t clear)
{assert(a&&expected_profile&&format==expected_profile->video_format&&
        tiling==expected_profile->video_tiling&&w==expected_profile->out_w&&
        h==expected_profile->out_h&&option==0&&dcc==0&&clear==0);}
static int reg(int32_t handle,int32_t set,int32_t start,MdVideoBuffer *b,
               int32_t count,MdVideoAttribute *a,int32_t category,void *option)
{
    assert(handle==42&&set==1&&start==2&&
           count==(expected_profile->group_limit==2?2*expected_profile->data_count:expected_profile->data_count)&&
           b&&a&&category==0&&!option);
    assert(b[0].data);
    if(count>=2)assert(b[1].data&&b[0].data!=b[1].data);
    else assert(!b[1].data);
    if(count==3)assert(b[2].data&&b[2].data!=b[0].data&&
                       b[2].data!=b[1].data);
    else if(count>3){
        for(int i=0;i<count;i++){
            assert(b[i].data);
            for(int j=0;j<i;j++)assert(b[i].data!=b[j].data);
        }
    }else assert(!b[2].data);
    reg_calls++;return fail_reg?-31:0;
}
static int unreg(int32_t handle,int32_t set)
{assert(handle==42&&set==1);unreg_calls++;return fail_unreg?-41:0;}
static uint32_t *flip(void *dcb_arg,uint32_t handle,uint32_t index,
                      uint32_t mode,int64_t arg)
{
    assert(dcb_arg==dcb&&handle==42&&(index>=2&&index<=7)&&mode==9&&arg==-1);
    indices[flip_calls++]=index;
    if(fail_flip==flip_calls)return 0;
    uint64_t cur=dcb_u64(dcb,0x10);
    assert(cur==expected_append_start+MD_PASS_BYTES);
    assert(cur+256<=dcb_u64(dcb,0x18));
    expected_append_start=cur+256;
    dcb_put_u64(dcb,0x10,cur+256);
    static uint32_t ok=1;return &ok;
}
static void dirty(void *ctx){assert(ctx==(void *)0x1234);dirty_calls++;}
static const uint8_t *descriptor(uintptr_t base,uintptr_t root)
{assert(base==1);if(missing_desc&&root==0xbf1a428)return 0;
 return root==0xd6fabe0?motion:depth;}
static const MdVideoApi video={attr,reg,unreg,flip,dirty,descriptor};
static void asset(const char *path,void *p,size_t n)
{FILE *f=fopen(path,"rb");assert(f);assert(fread(p,1,n,f)==n);assert(fgetc(f)==EOF);fclose(f);}
static void mock_rewrite_header(uint8_t *p,uintptr_t header_va)
{
    static const unsigned offsets[]={0x08,0x20,0x28,0xe0,0xe8,0xf0,0xf8,0x100};
    for(unsigned i=0;i<sizeof(offsets)/sizeof(offsets[0]);i++){
        uint64_t relative;
        memcpy(&relative,p+offsets[i],sizeof(relative));
        uint64_t absolute=(uint64_t)header_va+offsets[i]+relative;
        memcpy(p+offsets[i],&absolute,sizeof(absolute));
    }
    uint64_t program_va=UINT64_C(0x12345000);
    uint32_t gpu_address=(uint32_t)(program_va>>8);
    memcpy(p+0x10,&program_va,sizeof(program_va));
    memcpy(p+0x94,&gpu_address,sizeof(gpu_address));
}
static void standard_profile(MdProfile *p)
{
    memset(p,0,sizeof(*p));
    p->magic=MD_PROFILE_MAGIC;p->size=sizeof(*p);
    p->out_w=p->in_w=2560;p->out_h=p->in_h=1440;
    p->image_bytes=15u*1024u*1024u;
    p->video_format=UINT64_C(0x8100070422000000);
    p->out_desc[1]=UINT32_C(0xc3600000);
    p->out_desc[2]=UINT32_C(0x0167c27f);
    p->out_desc[3]=UINT32_C(0x91b00fac);
    p->out_desc[5]=UINT32_C(0x00700000);
    p->in_d1_mask=p->in_d1_value=UINT32_C(0xc0000000);
    p->in_d2_value=UINT32_C(0x0167c27f);
    p->grid_w=1280;p->grid_h=720;
    p->scale_x=p->scale_y=0x20000;
    p->cadence_us=33333;p->rate_game=2;p->rate_run=1;
    p->format_byte=0x18;p->screen_count=2;p->data_count=2;
    p->lead=MD_DATA_FIRST?1:2;p->bits_per_pixel=8;   /* data-first order: the data belongs to the next game picture */
    p->reserved=1;
    p->crc32=md_crc32(p,offsetof(MdProfile,crc32));
}
static void seal_profile(MdProfile *p)
{p->crc32=md_crc32(p,offsetof(MdProfile,crc32));}
static void init(MdState *s,MdFrame *f)
{
    memset(s,0,sizeof(*s));
    s->api=api;s->since_flip=UINT32_MAX;
    standard_profile(&s->profile);
    expected_profile=&s->profile;
    /* Synthetic file-form fixture: no bytes from the game's executable.
     * The last four bytes were solved for the same CRC as the real source. */
    for(unsigned i=0;i<MD_HEADER_SIZE-4;i++)
        game_source_header[i]=(uint8_t)(i*73u+19u);
    static const unsigned relatives[]={0x08,0x20,0x28,0xe0,0xe8,0xf0,0xf8,0x100};
    for(unsigned i=0;i<sizeof(relatives)/sizeof(relatives[0]);i++){
        uint64_t value=0x20u+0x10u*i;
        memcpy(game_source_header+relatives[i],&value,sizeof(value));
    }
    uint64_t zero64=0;uint32_t zero32=0;
    memcpy(game_source_header+0x10,&zero64,sizeof(zero64));
    memcpy(game_source_header+0x94,&zero32,sizeof(zero32));
    game_source_header[MD_HEADER_SIZE-4]=0xb7;
    game_source_header[MD_HEADER_SIZE-3]=0xda;
    game_source_header[MD_HEADER_SIZE-2]=0xbd;
    game_source_header[MD_HEADER_SIZE-1]=0xf9;
    assert(live_header_crc32(game_source_header)==UINT32_C(0xcb990eec));
    memcpy(file_source_header,game_source_header,sizeof(file_source_header));
    memcpy(target_header,game_source_header,sizeof(target_header));
    target_header[0x44]=0x48;target_header[0x45]=0x03;
    target_header[0x76]=0x02;
    target_header[0xb4]=0x4f;target_header[0xb5]=0x01;
    target_header[0xbc]=0x84;target_header[0x10a]=0x02;
    mock_rewrite_header(game_source_header,(uintptr_t)game_source_header);
    for(unsigned i=0;i<MD_HEADER_SIZE;i++)assert(s->header[i]==0);
    asset("../packer/out/packer_cs_v2.bin",s->code,sizeof(s->code));
    asset("out/dispatch_template.bin",s->packet_a,sizeof(s->packet_a));
    memset(motion,0,sizeof(motion));memset(depth,0,sizeof(depth));
    put32(motion+4,UINT32_C(0xc0000000));put32(depth+4,UINT32_C(0xc0000000));
    put32(motion+8,UINT32_C(0x0167c27f));put32(depth+8,UINT32_C(0x0167c27f));
    rate=2;memset(dcb,0,sizeof(dcb));
    *(uint64_t *)(dcb+0x10)=(uintptr_t)commands;
    *(uint64_t *)(dcb+0x18)=(uintptr_t)(commands+sizeof(commands));
    expected_append_start=(uintptr_t)commands;
    *f=(MdFrame){.base=1,.ctx=(void *)0x1234,.dcb=dcb,.handle=42,.mode=9,
        .expected_handle=42,.screen_count=2,.cadence=33333,
        .second_output=0,.hdr_format=0x18,.setup_request=1,.run_request=0,
        .rate=&rate,.source_header=game_source_header};
    for(unsigned i=0;i<6;i++){raw[i]=0;raw_size[i]=0;}
    malloc_calls=free_calls=query_calls=pool_allocs=pool_frees=0;
    create_calls=reg_calls=unreg_calls=flip_calls=dirty_calls=0;
    fail_malloc_at=fail_query_at=fail_reg=fail_unreg=fail_flip=missing_desc=0;
    bad_class_at=bad_prot_at=fail_reserve_at=fail_alloc_at=0;
    fail_table_protect=fail_shader=fail_shader_changed=reserve_calls=alloc_calls=0;
}
#if MD_BUILD_FAMILY == 60
static void success(void)
{
    MdState s;MdFrame f;init(&s,&f);
    f.screen_count=3;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_NEW&&s.skipped_guard==1&&malloc_calls==0);
    f.screen_count=2;f.hdr_format=0;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_NEW&&s.skipped_guard==2&&malloc_calls==0);
    f.hdr_format=0x18;f.expected_handle=43;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_NEW&&s.skipped_guard==3&&malloc_calls==0);
    f.expected_handle=42;
    f.screen_count=2;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_HELD&&s.status==0&&s.setup_runs==1);
    assert(memcmp(s.header,target_header,sizeof(target_header))==0);
    assert(s.held_raw[0]&&s.held_raw[1]&&s.held_image[0]&&s.held_image[1]);
    assert(malloc_calls==2&&query_calls==2&&create_calls==1&&reg_calls==1);
    assert(s.entries[0].data&&s.entries[1].data&&s.entries[0].data!=s.entries[1].data);
    assert(live_word(s.pre)==UINT32_C(0xc0065800));
    assert(live_word(s.pre+8)==UINT32_MAX);
    assert(live_word(s.pre+12)==UINT32_C(0x00ffffff));
    assert(live_word(s.pre+28)==UINT32_C(0x0002c380));
    assert(live_word(s.post)==UINT32_C(0xc0004600));
    assert(live_word(s.post+4)==0x407);
    assert(memcmp(s.post+8,s.pre,32)==0);
    assert((uintptr_t)s.entries[0].data%MD_ALIGN==0&&
           (uintptr_t)s.entries[1].data%MD_ALIGN==0);
    for(unsigned i=0;i<MD_BIND_PACKET_BYTES;i++)
        if(i<8||i>=16)assert(s.packet_a[i]==s.packet_b[i]);
    /* the two checksum words come from the game's header, not from the state */
    assert(live_word(s.packet_a+64)==live_word(target_header+0xa4)&&live_word(s.packet_a+64));
    assert(live_word(s.packet_a+76)==live_word(target_header+0xac)&&live_word(s.packet_a+76));
    assert(live_word((uint8_t *)s.setup.table.va+0x40)==
           (uint32_t)((uintptr_t)s.entries[0].data>>8));
    assert(live_word((uint8_t *)s.setup.table.va+0x140)==
           (uint32_t)((uintptr_t)s.entries[1].data>>8));
    for(int i=0;i<4;i++)live_tick(&s,&video,&f);
    assert(s.setup_runs==1&&malloc_calls==2&&reg_calls==1&&rate==2&&s.flipped==0);
    f.run_request=1;
    live_tick(&s,&video,&f);assert(rate==1&&s.flipped==0);
    live_tick(&s,&video,&f);assert(s.flipped==0);
    live_tick(&s,&video,&f);assert(s.flipped==1&&indices[0]==2);
    assert(live_word((uint8_t *)s.setup.table.va+0x7c)==0xff);
    assert(live_word((uint8_t *)s.setup.table.va+0x60)==0x20000);
    assert(live_word((uint8_t *)s.setup.table.va+0x68)==1280);
    assert(live_word((uint8_t *)s.setup.table.va+0x6c)==720);
    live_tick(&s,&video,&f);assert(s.flipped==2&&indices[1]==3&&s.next_index==2);
    assert(live_word((uint8_t *)s.setup.table.va+0x17c)==0x1fe);
    f.run_request=0;live_tick(&s,&video,&f);assert(s.flipped==2&&rate==1);
    live_tick(&s,&video,&f);assert(rate==2&&s.phase==LIVE_HELD);
    f.run_request=1;live_tick(&s,&video,&f);live_tick(&s,&video,&f);
    live_tick(&s,&video,&f);assert(s.flipped==3&&indices[2]==2);
    f.run_request=0;f.setup_request=0;
    for(int i=0;i<7;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DRAINING&&unreg_calls==0&&free_calls==0);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&rate==2&&unreg_calls==1&&free_calls==2);
    assert(pool_allocs==pool_frees&&s.reg_handle==0);
    assert(!s.held_raw[0]&&!s.held_raw[1]&&!s.held_image[0]&&!s.held_image[1]);
    f.setup_request=1;f.run_request=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&malloc_calls==2&&reg_calls==1);
}
static void failures(void)
{
    MdState s;MdFrame f;
    init(&s,&f);fail_malloc_at=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_B_MALLOC&&malloc_calls==1&&reg_calls==0);
    init(&s,&f);fail_malloc_at=2;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==1&&malloc_calls==2&&free_calls==1);
    init(&s,&f);fail_query_at=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_B_QUERY&&free_calls==1);
    init(&s,&f);fail_query_at=2;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==2&&free_calls==2);
    init(&s,&f);bad_class_at=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_B_CLASS&&free_calls==1);
    init(&s,&f);bad_prot_at=2;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==2&&free_calls==2);
    init(&s,&f);fail_reserve_at=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==3&&free_calls==2);
    init(&s,&f);fail_alloc_at=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==3&&free_calls==2);
    init(&s,&f);fail_table_protect=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==4&&free_calls==2);
    init(&s,&f);fail_reserve_at=2;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==5&&free_calls==2);
    init(&s,&f);fail_shader=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==6&&free_calls==2);
    init(&s,&f);fail_shader=fail_shader_changed=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==6&&s.setup.cleanup_failed&&
           free_calls==2&&reg_calls==0);
    init(&s,&f);fail_reg=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_REGISTER&&reg_calls==1&&free_calls==2);
    assert(s.setup.failing_call==13&&s.setup.raw_rc==-31);
    assert(pool_allocs==pool_frees);
    init(&s,&f);live_tick(&s,&video,&f);assert(s.phase==LIVE_HELD);
    fail_unreg=1;f.setup_request=0;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_UNREGISTER&&free_calls==0);
    assert(s.setup.failing_call==14&&s.setup.raw_rc==-41);
    for(int i=0;i<2;i++)if(raw[i])game_free(raw[i]);
    /* Mock cleanup above represents a process restart, not stub behavior. */
    init(&s,&f);live_tick(&s,&video,&f);assert(s.phase==LIVE_HELD);
    f.run_request=1;f.handle=43;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_HANDLE&&free_calls==0);
    assert(s.setup.failing_call==15&&s.setup.raw_rc==43);
    for(int i=0;i<2;i++)if(raw[i])game_free(raw[i]);
}
static void header_source_checks(void)
{
    MdState s;MdFrame f;init(&s,&f);
    /* The normal fixture starts in the live, address-rewritten form. */
    assert(live_header_crc32(game_source_header)!=UINT32_C(0xcb990eec));
    init(&s,&f);memcpy(game_source_header,file_source_header,sizeof(file_source_header));
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_HELD&&s.status==0&&
           memcmp(s.header,target_header,sizeof(target_header))==0);
    f.setup_request=0;
    for(int i=0;i<8;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&free_calls==2);
    init(&s,&f);memcpy(game_source_header,file_source_header,sizeof(file_source_header));
    mock_rewrite_header(game_source_header,(uintptr_t)game_source_header+0x10000);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_HEADER_SOURCE&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    for(unsigned i=0;i<MD_HEADER_SIZE;i++)assert(s.header[i]==0);
    init(&s,&f);
    game_source_header[0]^=1;
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_HEADER_SOURCE&&
           s.setup_runs==1&&malloc_calls==0&&query_calls==0&&
           pool_allocs==0&&create_calls==0&&reg_calls==0&&free_calls==0);
    for(unsigned i=0;i<MD_HEADER_SIZE;i++)assert(s.header[i]==0);
    game_source_header[0]^=1;
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_HEADER_SOURCE&&
           s.setup_runs==1&&malloc_calls==0&&create_calls==0);
}
static void skips_and_flip_failure(void)
{
    MdState s;MdFrame f;init(&s,&f);live_tick(&s,&video,&f);
    assert(s.phase==LIVE_HELD);f.run_request=1;
    missing_desc=1;live_tick(&s,&video,&f);
    assert(s.skipped_descriptors==1&&s.status==0&&flip_calls==0);
    missing_desc=0;depth[8]=0;live_tick(&s,&video,&f);
    assert(s.skipped_size==1&&s.status==0&&flip_calls==0);
    f.cadence=30000;live_tick(&s,&video,&f);
    assert(s.skipped_size==2&&s.skipped_cadence==0&&flip_calls==0);
    depth[8]=0x7f;f.cadence=30000;live_tick(&s,&video,&f);
    assert(s.skipped_cadence==1&&rate==2&&s.status==0);
    f.cadence=33333;rate=3;live_tick(&s,&video,&f);
    assert(s.skipped_rate==1&&flip_calls==0&&rate==3);
    rate=2;live_tick(&s,&video,&f);live_tick(&s,&video,&f);
    assert(rate==1&&flip_calls==0);
    *(uint64_t *)(dcb+0x18)=dcb_u64(dcb,0x10)+100;
    live_tick(&s,&video,&f);
    assert(s.skipped_dcb==1&&flip_calls==0&&s.status==0);
#if MD_DATA_FIRST
    /* Room for the pass and the data flip but not for the game's own flip after them: nothing is appended. */
    *(uint64_t *)(dcb+0x18)=dcb_u64(dcb,0x10)+MD_PASS_BYTES+2*64*4-4;
    live_tick(&s,&video,&f);
    assert(s.skipped_dcb==2&&flip_calls==0&&s.status==0);
#endif
    *(uint64_t *)(dcb+0x18)=(uintptr_t)(commands+sizeof(commands));
    fail_flip=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_FLIP&&s.flip_failed);
    assert(s.setup.failing_call==16&&s.setup.raw_rc==-1);
    assert(dirty_calls==1&&s.flipped==0&&free_calls==0);
    live_tick(&s,&video,&f);assert(rate==2&&free_calls==0);
    for(int i=0;i<2;i++)if(raw[i])game_free(raw[i]);
}
static void second_output_bookkeeping(void)
{
    MdState s;MdFrame f;init(&s,&f);
    live_second_output_tick(&s,&f);
    assert(s.phase==LIVE_NEW&&s.frames_seen==1&&s.since_flip==UINT32_MAX&&
           malloc_calls==0&&reg_calls==0&&rate==2);
    live_tick(&s,&video,&f);assert(s.phase==LIVE_HELD);
    f.run_request=1;
    live_tick(&s,&video,&f);live_tick(&s,&video,&f);live_tick(&s,&video,&f);
    assert(s.flipped==1&&rate==1&&s.rate_owned);
    uint32_t seen=s.frames_seen;
    int calls=flip_calls;
    live_second_output_tick(&s,&f);
    assert(s.phase==LIVE_HELD&&s.frames_seen==seen+1&&s.since_flip==1&&
           s.flipped==1&&flip_calls==calls&&rate==1);
    live_second_output_tick(&s,&f);
    assert(s.phase==LIVE_HELD&&s.since_flip==2&&rate==2&&!s.rate_owned&&
           malloc_calls==2&&reg_calls==1&&unreg_calls==0);
    f.setup_request=0;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DRAINING);
    for(int i=0;i<8;i++)live_second_output_tick(&s,&f);
    assert(s.phase==LIVE_DRAINING&&unreg_calls==0&&free_calls==0);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&unreg_calls==1&&free_calls==2);
}
static void profile_failures(void)
{
    MdState s;MdFrame f;
    for(uint16_t other=2;other<=3;other++){
        init(&s,&f);s.profile.reserved=other;
        s.profile.flags|=MD_120HZ;seal_profile(&s.profile);
        live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_WRONG_FAMILY&&
               malloc_calls==0&&create_calls==0&&reg_calls==0);
    }
    init(&s,&f);s.profile.magic=0;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_DAMAGED&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);s.profile.size=0;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_DAMAGED&&malloc_calls==0);
    init(&s,&f);s.profile.crc32^=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_DAMAGED&&malloc_calls==0);
    init(&s,&f);s.profile.grid_w=0;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&malloc_calls==0);
    init(&s,&f);s.profile.image_bytes=MD_IMAGE_MAX+MD_ALIGN;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&malloc_calls==0);
    init(&s,&f);s.profile.scale_x++;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&malloc_calls==0);
    init(&s,&f);s.profile.in_d1_mask=0;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&malloc_calls==0);
    init(&s,&f);s.profile.in_d1_value=0;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&malloc_calls==0);
    init(&s,&f);s.profile.in_d2_value=0;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&malloc_calls==0);
    init(&s,&f);s.profile.rate_run=s.profile.rate_game;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&malloc_calls==0);
    init(&s,&f);s.profile.flags=MD_SIX_BIT;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&malloc_calls==0);
    init(&s,&f);s.profile.flags=MD_V2_HEADER|MD_EIGHT_BIT_LEVELS;
    seal_profile(&s.profile);live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);s.profile.out_desc[1]=UINT32_C(0xc3c00000);
    seal_profile(&s.profile);live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);s.code[0]^=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);s.profile.mode_w=2560;s.profile.mode_h=1440;
    seal_profile(&s.profile);live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_OUTPUT_MODE&&malloc_calls==0);
    init(&s,&f);s.profile.mode_w=2560;s.profile.mode_h=1440;
    seal_profile(&s.profile);f.observed_mode_w=2560;f.observed_mode_h=1440;
    live_tick(&s,&video,&f);assert(s.phase==LIVE_HELD);
    f.observed_mode_w=1920;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_OUTPUT_MODE&&
           reg_calls==1&&flip_calls==0);
    for(int i=0;i<2;i++)if(raw[i])game_free(raw[i]);
}
static void profile_sizes_and_rates(void)
{
    MdState s;MdFrame f;
    for(unsigned which=0;which<2;which++){
        init(&s,&f);
        if(which==0){
            s.profile.out_w=s.profile.mode_w=1920;
            s.profile.out_h=s.profile.mode_h=1080;
            s.profile.grid_w=960;s.profile.grid_h=540;
            s.profile.image_bytes=9u*1024u*1024u;
        }else{
            s.profile.out_w=s.profile.mode_w=3840;
            s.profile.out_h=s.profile.mode_h=2160;
            s.profile.grid_w=1920;s.profile.grid_h=1080;
            s.profile.image_bytes=MD_IMAGE_MAX;
        }
        s.profile.out_desc[2]=
            ((uint32_t)(s.profile.out_w-1)>>2)|
            ((uint32_t)(s.profile.out_h-1)<<14);
        s.profile.scale_x=((uint64_t)s.profile.in_w*65536u+
                          s.profile.grid_w-1u)/s.profile.grid_w;
        s.profile.scale_y=((uint64_t)s.profile.in_h*65536u+
                          s.profile.grid_h-1u)/s.profile.grid_h;
        assert(s.profile.scale_x==(which==0?174763u:87382u));
        if(which==1){
            s.profile.scale_x=87381u;seal_profile(&s.profile);
            assert(md_profile_validate(&s.profile)==LIVE_PROFILE_RANGE);
            assert((3u*s.profile.scale_x>>16)==3u);
            s.profile.scale_x=87382u;
        }
        for(uint32_t x=0;x<s.profile.grid_w;x++)
            assert(((uint64_t)x*s.profile.scale_x>>16)==
                   ((uint64_t)x*s.profile.in_w/s.profile.grid_w));
        for(uint32_t y=0;y<s.profile.grid_h;y++)
            assert(((uint64_t)y*s.profile.scale_y>>16)==
                   ((uint64_t)y*s.profile.in_h/s.profile.grid_h));
        seal_profile(&s.profile);
        f.observed_mode_w=s.profile.mode_w;f.observed_mode_h=s.profile.mode_h;
        assert(md_profile_validate(&s.profile)==0);
        live_tick(&s,&video,&f);
        assert(s.phase==LIVE_HELD&&s.status==0&&malloc_calls==2&&reg_calls==1);
        assert(live_word(s.packet_a+132)==((s.profile.grid_w+7u)&~7u));
        assert(live_word(s.packet_a+136)==((s.profile.grid_h+7u)&~7u));
        f.setup_request=0;
        for(int i=0;i<8;i++)live_tick(&s,&video,&f);
        assert(s.phase==LIVE_DONE&&free_calls==2&&unreg_calls==1);
    }
    const uint8_t bad_rates[][2]={{4,3},{4,1},{2,4},{0,1},{2,0}};
    for(unsigned i=0;i<sizeof(bad_rates)/sizeof(bad_rates[0]);i++){
        init(&s,&f);
        s.profile.rate_game=bad_rates[i][0];
        s.profile.rate_run=bad_rates[i][1];
        seal_profile(&s.profile);
        assert(md_profile_validate(&s.profile)==LIVE_PROFILE_RANGE);
        live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
               malloc_calls==0&&reg_calls==0&&create_calls==0&&rate==2);
        f.run_request=1;
        live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
               malloc_calls==0&&rate==2);
    }
    init(&s,&f);s.profile.flags=MD_V2_HEADER|MD_SIX_BIT;
    s.profile.out_w=s.profile.mode_w=3840;
    s.profile.out_h=s.profile.mode_h=2160;
    s.profile.grid_w=1280;s.profile.grid_h=1080;
    s.profile.image_bytes=MD_IMAGE_MAX;
    s.profile.out_desc[2]=UINT32_C(0x021bc3bf);
    s.profile.scale_x=0x20000;
    s.profile.scale_y=((uint64_t)s.profile.in_h*65536u+
                      s.profile.grid_h-1u)/s.profile.grid_h;
    s.profile.bits_per_pixel=6;seal_profile(&s.profile);
    assert(md_profile_validate(&s.profile)==0);
}
static void numeric_60_mode_guard(void)
{
    MdState s;MdFrame f;
    for(unsigned size=0;size<2;size++)for(unsigned sdr=0;sdr<2;sdr++){
        init(&s,&f);
        s.profile.out_w=size?3840:1920;
        s.profile.out_h=size?2160:1080;
        s.profile.grid_w=size?1920:960;
        s.profile.grid_h=size?1080:540;
        s.profile.image_bytes=size?33226752:8323072;
        s.profile.scale_x=((uint64_t)s.profile.in_w*65536u+s.profile.grid_w-1)/s.profile.grid_w;
        s.profile.scale_y=((uint64_t)s.profile.in_h*65536u+s.profile.grid_h-1)/s.profile.grid_h;
        s.profile.out_desc[2]=((uint32_t)(s.profile.out_w-1)>>2)|
                              ((uint32_t)(s.profile.out_h-1)<<14);
        if(sdr){s.profile.flags=MD_V2_HEADER|MD_EIGHT_BIT_LEVELS;
            s.profile.out_desc[1]=UINT32_C(0xc3c00000);
            s.profile.video_format=UINT64_C(0x8000000022000000);
            s.profile.format_byte=0x1c;}
        else s.profile.flags=MD_V2_HEADER;
        s.profile.mode_w=s.profile.mode_h=0;
        s.profile.mode_count=0;
        seal_profile(&s.profile);
        assert(md_profile_validate(&s.profile)==0);
        s.profile.flags|=MD_120HZ;seal_profile(&s.profile);
        assert(md_profile_validate(&s.profile)==LIVE_WRONG_FAMILY);
        s.profile.flags&=~MD_120HZ;seal_profile(&s.profile);
        assert(md_profile_validate(&s.profile)==0);
        s.profile.image_bytes=0;seal_profile(&s.profile);
        live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
               malloc_calls==0&&reg_calls==0);
    }
    init(&s,&f);s.profile.out_w=1280;s.profile.out_h=720;
    s.profile.grid_w=640;s.profile.grid_h=360;
    seal_profile(&s.profile);
    assert(md_profile_validate(&s.profile)==LIVE_PROFILE_RANGE);
}
static void six_bit_neutral_padding(void)
{
    MdState s;MdFrame f;
    init(&s,&f);
    FILE *file=fopen("out/state-standard-six-bit.bin","rb");assert(file);
    assert(fseek(file,(long)offsetof(MdState,profile),SEEK_SET)==0);
    assert(fread(&s.profile,1,sizeof(s.profile),file)==sizeof(s.profile));
    assert(fclose(file)==0);
    assert(s.profile.grid_w==853&&s.profile.out_w==2560&&
           (s.profile.flags&MD_SIX_BIT)&&md_profile_validate(&s.profile)==0);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_HELD&&reg_calls==1&&malloc_calls==2);
    for(unsigned i=0;i<s.profile.image_bytes;i++){
        assert(((uint8_t *)s.setup.image.va)[i]==0);
        assert(((uint8_t *)s.image_b.va)[i]==0);
    }
    f.setup_request=0;
    for(int i=0;i<8;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&free_calls==2&&unreg_calls==1);
}
static void sdr_profile_setup(void)
{
    MdState s;MdFrame f;
    init(&s,&f);
    s.profile.flags=MD_V2_HEADER|MD_EIGHT_BIT_LEVELS;
    s.profile.out_desc[1]=UINT32_C(0xc3c00000);
    s.profile.video_format=UINT64_C(0x8000000022000000);
    s.profile.format_byte=0x1c;
    f.hdr_format=0x1c;
    seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);
    s.profile.flags=MD_V2_HEADER|MD_EIGHT_BIT_LEVELS;
    s.profile.out_desc[1]=UINT32_C(0xc3c00000);
    s.profile.video_format=UINT64_C(0x8000000022000000);
    s.profile.format_byte=0x1c;
    f.hdr_format=0x1c;
    asset("../packer/out/packer_cs_v2_sdr.bin",s.code,sizeof(s.code));
    seal_profile(&s.profile);
    assert(md_profile_validate(&s.profile)==0);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_HELD&&s.status==0&&malloc_calls==2&&reg_calls==1);
    assert((live_word((uint8_t *)s.setup.table.va+0x44)&UINT32_C(0xffffff00))==
           UINT32_C(0xc3c00000));
    f.setup_request=0;
    for(int i=0;i<8;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&free_calls==2&&unreg_calls==1);
}
static void sdr_six_bit_profile(MdState *s,MdFrame *f,unsigned size)
{
    static const uint16_t widths[3]={1920,2560,3840};
    static const uint16_t heights[3]={1080,1440,2160};
    static const uint16_t grids[3]={640,853,1280};
    static const uint32_t bytes[3]={8323072,15u*1024u*1024u,33226752};
    init(s,f);
    s->profile.flags=MD_V2_HEADER|MD_SIX_BIT|MD_EIGHT_BIT_LEVELS;
    s->profile.out_w=widths[size];s->profile.out_h=heights[size];
    s->profile.grid_w=grids[size];s->profile.grid_h=heights[size]/2;
    s->profile.image_bytes=bytes[size];
    s->profile.scale_x=((uint64_t)s->profile.in_w*65536u+
                        s->profile.grid_w-1u)/s->profile.grid_w;
    s->profile.scale_y=((uint64_t)s->profile.in_h*65536u+
                        s->profile.grid_h-1u)/s->profile.grid_h;
    s->profile.out_desc[1]=UINT32_C(0xc3c00000);
    s->profile.out_desc[2]=((uint32_t)(widths[size]-1)>>2)|
                            ((uint32_t)(heights[size]-1)<<14);
    s->profile.video_format=UINT64_C(0x8000000022000000);
    s->profile.format_byte=0x1c;s->profile.bits_per_pixel=6;
    f->hdr_format=0x1c;
    seal_profile(&s->profile);
}
static void hdr_six_bit_profile(MdState *s,MdFrame *f)
{
    sdr_six_bit_profile(s,f,0);
    s->profile.flags=MD_V2_HEADER|MD_SIX_BIT;
    s->profile.out_desc[1]=UINT32_C(0xc3600000);
    s->profile.video_format=UINT64_C(0x8100070422000000);
    s->profile.format_byte=f->hdr_format=0x18;
    seal_profile(&s->profile);
}
static void sdr_six_bit_setup(void)
{
    MdState s;MdFrame f;
    for(unsigned size=0;size<3;size++){
        sdr_six_bit_profile(&s,&f,size);
        assert(md_profile_validate(&s.profile)==0);
        /* A matching numeric profile cannot use the HDR packer program. */
        live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
               malloc_calls==0&&create_calls==0&&reg_calls==0);
        sdr_six_bit_profile(&s,&f,size);
        asset("../packer/out/packer_cs_v2_sdr.bin",s.code,sizeof(s.code));
        live_tick(&s,&video,&f);
        assert(s.phase==LIVE_HELD&&s.status==0&&malloc_calls==2&&reg_calls==1);
        assert((live_word((uint8_t *)s.setup.table.va+0x44)&UINT32_C(0xffffff00))==
               UINT32_C(0xc3c00000));
        if(size==1){
            for(unsigned i=0;i<s.profile.image_bytes;i++){
                assert(((uint8_t *)s.setup.image.va)[i]==0);
                assert(((uint8_t *)s.image_b.va)[i]==0);
            }
        }
        f.setup_request=0;
        for(int i=0;i<8;i++)live_tick(&s,&video,&f);
        assert(s.phase==LIVE_DONE&&free_calls==2&&unreg_calls==1);
    }
    sdr_six_bit_profile(&s,&f,0);
    s.profile.flags&=~MD_V2_HEADER;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    sdr_six_bit_profile(&s,&f,0);
    s.profile.out_desc[1]=UINT32_C(0xc3600000);seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    sdr_six_bit_profile(&s,&f,0);
    s.profile.flags&=~MD_EIGHT_BIT_LEVELS;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    sdr_six_bit_profile(&s,&f,0);
    s.profile.flags|=MD_EXPERIMENTAL;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    sdr_six_bit_profile(&s,&f,0);
    s.profile.format_byte=0x18;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    sdr_six_bit_profile(&s,&f,0);
    s.profile.video_format=UINT64_C(0x8100070422000000);
    seal_profile(&s.profile);live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    sdr_six_bit_profile(&s,&f,0);
    s.profile.format_byte=0x18;
    s.profile.video_format=UINT64_C(0x8100070422000000);
    seal_profile(&s.profile);live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    hdr_six_bit_profile(&s,&f);
    assert(md_profile_validate(&s.profile)==0);
    s.profile.flags|=MD_EXPERIMENTAL;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    hdr_six_bit_profile(&s,&f);
    s.profile.format_byte=0x1c;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    hdr_six_bit_profile(&s,&f);
    s.profile.video_format=UINT64_C(0x8000000022000000);
    seal_profile(&s.profile);live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_LEVEL_FORMAT&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
}
#endif
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 1
static void stage1_from_image(MdProfile *p)
{
    FILE *file=fopen("out/state-1080p120-stage1.bin","rb");assert(file);
    assert(fseek(file,(long)offsetof(MdState,profile),SEEK_SET)==0);
    assert(fread(p,1,sizeof(*p),file)==sizeof(*p));
    assert(fclose(file)==0);
}
static void stage1_fail_closed(void)
{
    MdState s;MdFrame f;uint8_t raw_status[48]={0};
    for(uint16_t other=1;other<=3;other+=2){
        init(&s,&f);stage1_from_image(&s.profile);
        s.profile.reserved=other;
        if(other==1)s.profile.flags&=~MD_120HZ;
        seal_profile(&s.profile);live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_WRONG_FAMILY&&
               malloc_calls==0&&create_calls==0&&reg_calls==0);
    }
    init(&s,&f);stage1_from_image(&s.profile);
    s.profile.data_count=2;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);stage1_from_image(&s.profile);
    s.profile.flags|=MD_SIX_BIT;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);stage1_from_image(&s.profile);
    assert(md_profile_validate(&s.profile)==0);
    assert(s.profile.data_count==1&&s.profile.rate_game==4&&
           s.profile.rate_run==2&&s.profile.mode_count==1&&
           s.profile.mode_words[0].offset==8&&
           s.profile.mode_words[0].value==0xd&&(s.profile.flags&MD_120HZ));
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_OUTPUT_MODE&&
           malloc_calls==0&&reg_calls==0&&create_calls==0&&flip_calls==0&&
           rate==2);
    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    put32(raw_status+8,3);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_OUTPUT_MODE&&
           malloc_calls==0&&rate==2&&!s.rate_stock_valid);
    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    put32(raw_status+8,UINT32_C(0x87654321));
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_OUTPUT_MODE&&malloc_calls==0);
    /* Synthetic record injection only: verifies one-buffer mechanics, not
     * scan-out retirement or an actual console output mode. */
    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    put32(raw_status+8,0xd);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_HELD&&s.status==0&&malloc_calls==1&&reg_calls==1&&
           !s.entries[1].data&&rate==4&&s.rate_stock==2);
    f.run_request=1;
    for(int i=0;i<3;i++)live_tick(&s,&video,&f);
    assert(s.flipped==1&&indices[0]==2&&rate==2&&s.rate_owned);
    f.run_request=0;f.setup_request=0;
    for(int i=0;i<8;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&free_calls==1&&unreg_calls==1&&rate==4);
}
static void rate_policy_120(void)
{
    MdState s;MdFrame f;uint8_t raw_status[48]={0};
    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    put32(raw_status+8,3);
    assert(!live_rate_step(&s,0,&f,0)&&rate==2&&!s.rate_stock_valid);
    put32(raw_status+8,0xd);
    assert(!live_rate_step(&s,0,&f,0)&&rate==4&&s.rate_stock==2&&
           s.rate_stock_valid);
    assert(!live_rate_step(&s,0,&f,0)&&rate==4);
    rate=0xff;
    uint8_t status_before=s.status;
    assert(!live_rate_step(&s,0,&f,0)&&rate==4&&
           s.status==status_before);
    assert(!live_rate_step(&s,1,&f,0)&&rate==2&&s.rate_owned);
    assert(!live_rate_step(&s,1,&f,0)&&rate==2);
    assert(live_rate_step(&s,1,&f,0)&&rate==2);
    put32(raw_status+8,3);
    assert(!live_rate_step(&s,1,&f,0)&&rate==2&&!s.rate_stock_valid&&
           !s.rate_owned);
    put32(raw_status+8,0xd);
    assert(!live_rate_step(&s,0,&f,0)&&rate==4&&s.rate_stock==2);
    rate=7;
    assert(!live_rate_step(&s,0,&f,0)&&rate==7&&
           s.status==LIVE_RATE_FOREIGN&&s.phase==LIVE_NEW);

    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    put32(raw_status+8,0xd);
    live_second_output_tick(&s,&f);
    assert(s.phase==LIVE_NEW&&s.status==0&&rate==4&&malloc_calls==0);
    rate=7;live_second_output_tick(&s,&f);
    assert(s.phase==LIVE_NEW&&s.status==0&&rate==7&&malloc_calls==0);

    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    put32(raw_status+8,0xd);
    live_tick(&s,&video,&f);assert(s.phase==LIVE_HELD&&rate==4);
    f.run_request=1;
    for(int i=0;i<3;i++)live_tick(&s,&video,&f);
    assert(s.flipped==1&&rate==2);
    put32(raw_status+8,3);
    uint32_t flips=s.flipped;
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DRAINING&&rate==2&&s.flipped==flips&&
           !s.rate_stock_valid);
    f.setup_request=0;
    for(int i=0;i<8;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&free_calls==1&&unreg_calls==1&&rate==2);

    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    put32(raw_status+8,0xd);
    live_tick(&s,&video,&f);assert(s.phase==LIVE_HELD&&rate==4);
    f.run_request=1;
    for(int i=0;i<3;i++)live_tick(&s,&video,&f);
    assert(s.flipped==1&&rate==2&&reg_calls==1);
    rate=7;
    uint32_t flipped_before=s.flipped;
    for(int i=0;i<10;i++){
        live_tick(&s,&video,&f);
        if(i<7)assert(s.phase==LIVE_DRAINING&&unreg_calls==0);
    }
    assert(s.phase==LIVE_DONE&&s.status==LIVE_RATE_FOREIGN&&
           s.flipped==flipped_before&&rate==7&&
           unreg_calls==1&&free_calls==1);
}
static void rate_stock_and_mode_list(void)
{
    MdState s;MdFrame f;uint8_t raw_status[48]={0};
    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    put32(raw_status+8,0xd);
    rate=4;
    assert(live_listed_120(&s.profile,&f));
    assert(!live_rate_step(&s,0,&f,0)&&s.rate_stock==0xff&&rate==4);
    put32(raw_status+8,3);
    uint8_t status_before=s.status;
    assert(!live_rate_step(&s,0,&f,0)&&rate==0xff&&!s.rate_stock_valid&&
           s.status==status_before);
    rate=4;
    assert(!live_rate_step(&s,0,&f,0)&&rate==4);
    put32(raw_status+8,0xe);
    assert(!live_listed_120(&s.profile,&f));
    assert(!live_rate_step(&s,0,&f,0)&&rate==4&&!s.rate_stock_valid);
    f.output_status_valid=0;
    put32(raw_status+8,0xd);
    assert(!live_listed_120(&s.profile,&f));
    assert(!live_rate_step(&s,0,&f,0)&&rate==4);

    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    s.profile.mode_count=2;
    s.profile.mode_words[1]=s.profile.mode_words[0];
    s.profile.mode_words[1].value=0xe; /* synthetic only; never shipped */
    seal_profile(&s.profile);
    put32(raw_status+8,0xd);
    assert(live_listed_120(&s.profile,&f));
    assert(!live_rate_step(&s,0,&f,0)&&rate==4);
    put32(raw_status+8,0xe);
    assert(live_listed_120(&s.profile,&f));
    assert(!live_rate_step(&s,0,&f,0)&&rate==4);
    put32(raw_status+8,3);
    rate=0xff;
    status_before=s.status;
    assert(!live_rate_step(&s,0,&f,0)&&rate==0xff&&!s.rate_stock_valid&&
           s.status==status_before);
}
static void recorder_switch_sequence(void)
{
    MdState s;MdFrame f;uint8_t raw_status[48]={0};
    const uint32_t words[4]={3,0xd,3,0xd};
    const uint8_t before[4]={2,2,4,2};
    const uint8_t after[4]={2,4,2,4};
    init(&s,&f);stage1_from_image(&s.profile);
    f.raw_output_status=raw_status;f.output_status_valid=1;
    assert(md_profile_validate(&s.profile)==0);
    for(unsigned i=0;i<4;i++){
        put32(raw_status+8,words[i]);
        uint8_t was=rate;
        assert(was==before[i]);
        (void)live_rate_step(&s,0,&f,0);
        s.frames_seen++;
        live_rate_record(&s,&f,was);
        assert(rate==after[i]);
        assert(s.rate_log_next==i+1);
        assert(s.rate_log[i].frame==i+1&&s.rate_log[i].word==words[i]&&
               s.rate_log[i].valid&&s.rate_log[i].before==before[i]&&
               s.rate_log[i].after==after[i]);
    }
    assert(s.rate_restores==1&&s.status==0&&s.phase==LIVE_NEW);
}
#endif
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
static void stage2_from_image(MdState *s)
{
    FILE *file=fopen("out/state-1080p120-stage2-once.bin","rb");assert(file);
    assert(fseek(file,(long)offsetof(MdState,profile),SEEK_SET)==0);
    assert(fread(&s->profile,1,sizeof(s->profile),file)==sizeof(s->profile));
    assert(fseek(file,(long)offsetof(MdState,crc_coeff_full),SEEK_SET)==0);
    assert(fread(s->crc_coeff_full,1,sizeof(s->crc_coeff_full),file)==sizeof(s->crc_coeff_full));
    assert(fread(s->crc_coeff_bottom,1,sizeof(s->crc_coeff_bottom),file)==sizeof(s->crc_coeff_bottom));
    assert(fclose(file)==0);
    asset("../packer/out/packer_cs_detail_a.bin",s->code_detail_a,
          sizeof(s->code_detail_a));
    asset("../packer/out/packer_cs_detail_b.bin",s->code_detail_b,
          sizeof(s->code_detail_b));
}
static void stage2_match(MdState *s,MdFrame *f,uint8_t raw_status[48])
{
    stage2_from_image(s);
    f->raw_output_status=raw_status;f->output_status_valid=1;
    put32(raw_status+8,0xd);
}
static void stage2_headers(void)
{
    MdState s;MdFrame f;uint8_t table[256]={0},stage1_table[256]={0};
    MdProfile stage1;
    init(&s,&f);stage2_from_image(&s);
    FILE *file=fopen("out/state-1080p120-stage1.bin","rb");assert(file);
    assert(fseek(file,(long)offsetof(MdState,profile),SEEK_SET)==0);
    assert(fread(&stage1,1,sizeof(stage1),file)==sizeof(stage1));
    assert(fclose(file)==0);
    const uint32_t counters[]={0,42,255};
    const uint32_t detail_a_last[]={UINT32_C(0x2900b0e5),
                                     UINT32_C(0x292ab0c9),
                                     UINT32_C(0x29ffb032)};
    const uint32_t detail_b_last[]={UINT32_C(0x2b00f0f4),
                                     UINT32_C(0x2b2af0d8),
                                     UINT32_C(0x2bfff023)};
    for(unsigned i=0;i<3;i++){
        uint32_t counter=counters[i];
        live_table_constants(stage1_table,&stage1,counter);
        live_table_constants(table,&s.profile,counter);
        assert(live_word(table+0x74)==live_word(stage1_table+0x74));
        assert(live_word(table+0x78)==live_word(stage1_table+0x78));
        assert((live_word(table+0x7c)&UINT32_C(0xffff00ff))==
               (live_word(stage1_table+0x7c)&UINT32_C(0xffff00ff)));
        live_detail_table_constants(table,&s.profile,1,counter);
        assert(live_word(table+0x74)==UINT32_C(0xd7383c02)&&
               live_word(table+0x78)==UINT32_C(0x1c500168)&&
               live_word(table+0x7c)==detail_a_last[i]);
        live_detail_table_constants(table,&s.profile,2,counter);
        assert(live_word(table+0x74)==UINT32_C(0xd7383c02)&&
               live_word(table+0x78)==UINT32_C(0x1c500168)&&
               live_word(table+0x7c)==detail_b_last[i]);
    }
    live_table_constants(table,&s.profile,42);
    assert(live_word(table+0x74)==UINT32_C(0xd7283c02));
    assert(live_word(table+0x78)==UINT32_C(0x1c500168));
    assert(live_word(table+0x7c)==UINT32_C(0x20042ad5));
    live_detail_table_constants(table,&s.profile,1,42);
    assert(live_word(table+0x74)==UINT32_C(0xd7383c02));
    assert(live_word(table+0x78)==UINT32_C(0x1c500168));
    assert(live_word(table+0x7c)==UINT32_C(0x292ab0c9));
    live_detail_table_constants(table,&s.profile,2,42);
    assert(live_word(table+0x74)==UINT32_C(0xd7383c02));
    assert(live_word(table+0x78)==UINT32_C(0x1c500168));
    assert(live_word(table+0x7c)==UINT32_C(0x2b2af0d8));
}
static void stage2_one_group(void)
{
    MdState s;MdFrame f;uint8_t raw_status[48]={0};
    for(uint16_t other=1;other<=2;other++){
        init(&s,&f);stage2_from_image(&s);
        s.profile.reserved=other;
        if(other==1)s.profile.flags&=~MD_120HZ;
        seal_profile(&s.profile);live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_WRONG_FAMILY&&
               malloc_calls==0&&create_calls==0&&reg_calls==0);
    }
    init(&s,&f);stage2_from_image(&s);
    s.profile.data_count=1;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);stage2_from_image(&s);
    s.profile.flags|=MD_SIX_BIT;seal_profile(&s.profile);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_PROFILE_RANGE&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);stage2_from_image(&s);
    assert(md_profile_validate(&s.profile)==0&&s.profile.data_count==3&&
           s.profile.group_limit==1);
    MdProfile invalid=s.profile;
    invalid.flags|=MD_SIX_BIT;invalid.bits_per_pixel=6;
    invalid.grid_w=640;invalid.scale_x=(invalid.in_w*65536u+639u)/640u;
    seal_profile(&invalid);
    assert(md_profile_validate(&invalid)==LIVE_PROFILE_RANGE);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_OUTPUT_MODE&&
           malloc_calls==0&&create_calls==0&&reg_calls==0);
    init(&s,&f);stage2_match(&s,&f,raw_status);
    f.output_status_valid=0;f.raw_output_status=0;
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_OUTPUT_MODE&&
           malloc_calls==0&&reg_calls==0);
    init(&s,&f);stage2_match(&s,&f,raw_status);
    f.hdr_format=0x1c;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_NEW&&s.skipped_guard==1&&malloc_calls==0);
    init(&s,&f);stage2_match(&s,&f,raw_status);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_HELD&&s.status==0&&malloc_calls==3&&
           create_calls==3&&reg_calls==1&&
           live_word(s.packet_a+88)==UINT32_C(0x402c014f)&&
           live_word(s.packet_b+88)==UINT32_C(0x402c01d2)&&
           live_word(s.packet_c+88)==UINT32_C(0x402c01d2));
    assert(s.header_detail[0][0x44]==0xc0&&s.header_detail[0][0x45]==0x06&&
           s.header_detail[1][0x44]==0x98&&s.header_detail[1][0x45]==0x07&&
           s.header_detail[0][0xb4]==0xd2&&s.header_detail[1][0xb4]==0xd2);
    f.run_request=1;
    for(int i=0;i<3;i++)live_tick(&s,&video,&f);
    assert(s.flipped==3&&s.groups_done==1&&s.group_limit_reached&&
           flip_calls==3&&indices[0]==2&&indices[1]==3&&indices[2]==4);
    uint32_t counters[3];
    for(unsigned i=0;i<3;i++){
        uint8_t *table=(uint8_t *)s.setup.table.va+DETAIL_TABLE_STRIDE*i;
        counters[i]=(live_word(table+0x7c)>>(i?16:8))&255u;
    }
    assert(counters[0]==counters[1]&&counters[1]==counters[2]);
    for(int i=0;i<10;i++)live_tick(&s,&video,&f);
    assert(flip_calls==3&&s.groups_done==1&&s.phase==LIVE_HELD);
    f.run_request=0;live_tick(&s,&video,&f);
    assert(flip_calls==3&&s.phase==LIVE_HELD);
    f.setup_request=0;
    for(int i=0;i<8;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&free_calls==3&&unreg_calls==1&&
           s.setup.code.va&&rate==4);
    assert(pool_destroy(&s.setup.code,&s.api,&s.diag,2)==0);
    for(int ordinal=1;ordinal<=3;ordinal++){
        init(&s,&f);stage2_match(&s,&f,raw_status);
        live_tick(&s,&video,&f);assert(s.phase==LIVE_HELD);
        fail_flip=ordinal;f.run_request=1;
        for(int i=0;i<3;i++)live_tick(&s,&video,&f);
        assert(s.status==LIVE_FLIP&&s.group_limit_reached&&
               s.groups_done==0&&flip_calls==ordinal);
        if(ordinal==1){
            f.setup_request=0;
            live_tick(&s,&video,&f);
            assert(s.phase==LIVE_DRAINING&&free_calls==0&&unreg_calls==0);
            f.setup_request=1;
        }
        if(ordinal==2){
            s.profile.mode_period=1;
            put32(raw_status+8,0);
            live_tick(&s,&video,&f);
            assert(s.phase==LIVE_DRAINING&&s.status==LIVE_FLIP&&
                   free_calls==0&&unreg_calls==0);
            live_second_output_tick(&s,&f);
            assert(s.phase==LIVE_DRAINING&&free_calls==0&&unreg_calls==0);
        }
        for(int i=0;i<4;i++)live_tick(&s,&video,&f);
        assert(flip_calls==ordinal);
        f.setup_request=0;f.run_request=0;
        for(int i=0;i<8;i++)live_tick(&s,&video,&f);
        assert(s.phase==LIVE_DONE&&free_calls==3&&unreg_calls==1);
        assert(pool_destroy(&s.setup.code,&s.api,&s.diag,2)==0);
    }
}
static void stage2_setup_failures(void)
{
    MdState s;MdFrame f;uint8_t raw_status[48]={0};
    for(int ordinal=1;ordinal<=2;ordinal++){
        init(&s,&f);stage2_match(&s,&f,raw_status);
        fail_malloc_at=ordinal;live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_B_MALLOC&&
               reg_calls==0&&create_calls==0&&
               free_calls==ordinal-1&&s.setup.code.va==0);
        init(&s,&f);stage2_match(&s,&f,raw_status);
        fail_query_at=ordinal;live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_B_QUERY&&
               reg_calls==0&&create_calls==0&&
               free_calls==ordinal&&s.setup.code.va==0);
    }
    for(int ordinal=2;ordinal<=3;ordinal++){
        init(&s,&f);stage2_match(&s,&f,raw_status);
        fail_shader=ordinal;fail_shader_changed=1;
        live_tick(&s,&video,&f);
        assert(s.phase==LIVE_FAILED&&s.status==LIVE_DETAIL_SHADER&&
               create_calls==ordinal&&reg_calls==0&&free_calls==3&&
               s.setup.code.va&&s.setup.table.va==0);
        assert(pool_destroy(&s.setup.code,&s.api,&s.diag,2)==0);
    }
    init(&s,&f);stage2_match(&s,&f,raw_status);
    fail_reg=1;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_FAILED&&s.status==LIVE_REGISTER&&
           reg_calls==1&&free_calls==0&&s.setup.code.va&&s.setup.table.va&&
           s.held_raw[0]==0&&s.setup.image.raw_va&&s.image_b.raw_va&&
           s.image_c.raw_va);
    /* The opaque failed registration is conservatively held to process exit. */
}
static void stage2_partial_queue(void)
{
    MdState s;MdFrame f;uint8_t raw_status[48]={0};
    init(&s,&f);stage2_match(&s,&f,raw_status);
    live_tick(&s,&video,&f);assert(s.phase==LIVE_HELD);
    dcb_put_u64(dcb,0x18,dcb_u64(dcb,0x10)+1400);
    f.run_request=1;
    for(int i=0;i<3;i++)live_tick(&s,&video,&f);
    assert(s.status==LIVE_GROUP_PARTIAL&&s.group_limit_reached&&
           flip_calls==0&&s.groups_done==0);
    f.setup_request=0;live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DRAINING&&free_calls==0&&unreg_calls==0);
    for(int i=0;i<8;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&free_calls==3&&unreg_calls==1&&
           s.status==LIVE_GROUP_PARTIAL);
    assert(pool_destroy(&s.setup.code,&s.api,&s.diag,2)==0);
}
static void stage2_twobank(void)
{
    MdState s;MdFrame f;uint8_t raw_status[48]={0};
    init(&s,&f);stage2_match(&s,&f,raw_status);
    FILE *file=fopen("out/state-1080p120-stage2-twobank.bin","rb");assert(file);
    assert(fseek(file,(long)offsetof(MdState,profile),SEEK_SET)==0);
    assert(fread(&s.profile,1,sizeof(s.profile),file)==sizeof(s.profile));
    assert(fclose(file)==0);
    assert(s.profile.group_limit==2&&md_profile_validate(&s.profile)==0);
    live_tick(&s,&video,&f);
    assert(s.phase==LIVE_HELD&&malloc_calls==6&&query_calls==6&&
           reg_calls==1&&create_calls==3&&s.entries[5].data);
    for(unsigned i=0;i<6;i++)assert(s.held_raw[i]&&s.held_image[i]);
    f.run_request=1;
    for(int i=0;i<2;i++)live_tick(&s,&video,&f);
    for(unsigned frame=0;frame<3;frame++){
        live_tick(&s,&video,&f);
        assert(s.groups_done==frame+1&&s.flipped==3*(frame+1)&&
               !s.group_limit_reached&&s.status==0);
        for(unsigned i=0;i<3;i++){
            assert(indices[frame*3+i]==2+3*(frame&1u)+i);
            uint8_t *table=(uint8_t *)s.setup.table.va+
                           (3*(frame&1u)+i)*DETAIL_TABLE_STRIDE;
            assert(((live_word(table+0x7c)>>(i?16:8))&255u)==
                   (s.frames_seen&255u));
        }
    }
    f.run_request=0;live_tick(&s,&video,&f);
    assert(s.flipped==9&&s.phase==LIVE_HELD);
    f.setup_request=0;
    for(int i=0;i<8;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&free_calls==6&&unreg_calls==1);
    assert(pool_destroy(&s.setup.code,&s.api,&s.diag,2)==0);

    init(&s,&f);stage2_match(&s,&f,raw_status);
    file=fopen("out/state-1080p120-stage2-twobank.bin","rb");assert(file);
    assert(fseek(file,(long)offsetof(MdState,profile),SEEK_SET)==0);
    assert(fread(&s.profile,1,sizeof(s.profile),file)==sizeof(s.profile));
    assert(fclose(file)==0);
    live_tick(&s,&video,&f);assert(s.phase==LIVE_HELD);
    fail_flip=4;f.run_request=1;
    for(int i=0;i<2;i++)live_tick(&s,&video,&f);
    live_tick(&s,&video,&f);assert(s.groups_done==1&&s.flipped==3);
    live_tick(&s,&video,&f);
    assert(s.status==LIVE_FLIP&&s.group_limit_reached&&
           s.groups_done==1&&s.flipped==3&&flip_calls==4);
    f.run_request=0;f.setup_request=0;
    for(int i=0;i<8;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&s.status==LIVE_FLIP&&free_calls==6&&
           unreg_calls==1&&flip_calls==4);
    assert(pool_destroy(&s.setup.code,&s.api,&s.diag,2)==0);
}
static void stage2_two_slots(void)
{
    MdState s;MdFrame f;uint8_t raw_status[48]={0};
    for(unsigned banks=1;banks<=2;banks++){
        init(&s,&f);stage2_match(&s,&f,raw_status);
        s.profile.data_count=2;s.profile.group_limit=(uint8_t)banks;
        s.profile.rate_game=3;s.profile.cadence_us=25000;f.cadence=25000;
        seal_profile(&s.profile);assert(md_profile_validate(&s.profile)==0);
        live_tick(&s,&video,&f);
        assert(s.phase==LIVE_HELD&&malloc_calls==(int)(2*banks)&&create_calls==2);
        assert(!s.image_c.raw_va&&s.entries[2*banks-1].data);
        f.run_request=1;
        for(unsigned i=0;i<2;i++)live_tick(&s,&video,&f);
        unsigned groups=banks==1?1:3;
        for(unsigned frame=0;frame<groups;frame++){
            live_tick(&s,&video,&f);
            assert(s.groups_done==frame+1&&s.flipped==2*(frame+1));
            for(unsigned i=0;i<2;i++){
                unsigned bank=banks==2?(frame&1u):0;
                assert(indices[frame*2+i]==2+2*bank+i);
                uint8_t *table=(uint8_t *)s.setup.table.va+(2*bank+i)*DETAIL_TABLE_STRIDE;
                assert(((live_word(table+0x7c)>>(i?16:8))&255u)==(s.frames_seen&255u));
                if(i)assert(((live_word(table+0x7c)>>12)&3u)==2);
            }
        }
        f.run_request=0;f.setup_request=0;
        for(unsigned i=0;i<8;i++)live_tick(&s,&video,&f);
        assert(s.phase==LIVE_DONE&&free_calls==(int)(2*banks)&&unreg_calls==1);
        assert(pool_destroy(&s.setup.code,&s.api,&s.diag,2)==0);
    }
}

#endif
/* The header's lead field must match the order the code sends in: 1 with the data picture first. */
#if MD_BUILD_FAMILY == 60
/* Table ring. Frame n writes only block n mod (3 x pictures) and its pass, as copied to the command buffer, names
 * only that block; the block's output words name picture n mod pictures, the picture that is flipped. A block
 * comes round again only after 3 x pictures - 1 other frames: the hooks of the next two frames, which the game
 * may record before the GPU has run this frame's pass, write other blocks. */
static void table_ring(void)
{
    enum { PICTURES=2, RING=MD_TABLE_RING*PICTURES };
    _Static_assert(MD_TABLE_RING>=3,"a block must outlast the two frames the hook can be ahead");
    MdState s;MdFrame f;init(&s,&f);live_tick(&s,&video,&f);
    assert(s.phase==LIVE_HELD&&s.profile.data_count==PICTURES);
    uint8_t *table=s.setup.table.va;static uint8_t before[RING*MD_BIND_TABLE_BYTES];
    unsigned last_block[RING],last_picture[PICTURES];
    for(unsigned k=0;k<RING;k++){
        last_block[k]=~0u;
        assert(live_word(table+k*MD_BIND_TABLE_BYTES+0x40)==
               (s.profile.out_desc[0]|(uint32_t)((uintptr_t)s.entries[k%PICTURES].data>>8)));
    }
    for(unsigned k=0;k<PICTURES;k++)last_picture[k]=~0u;
    f.run_request=1;live_tick(&s,&video,&f);live_tick(&s,&video,&f);
    assert(rate==1&&s.flipped==0);
    for(unsigned n=0;n<2*RING+2;n++){
        unsigned block=n%RING,picture=n%PICTURES;uint8_t *t=table+block*MD_BIND_TABLE_BYTES;
        *(uint64_t *)(dcb+0x10)=(uintptr_t)commands;expected_append_start=(uintptr_t)commands;
        memset(commands,0,sizeof(commands));flip_calls=0;memcpy(before,table,sizeof(before));
        motion[0]=(uint8_t)(0x40+n);depth[0]=(uint8_t)(0x80+n);
        live_tick(&s,&video,&f);
        assert(s.flipped==n+1&&flip_calls==1&&indices[0]==2+picture);
        for(unsigned k=0;k<RING;k++)if(k!=block)
            assert(!memcmp(before+k*MD_BIND_TABLE_BYTES,table+k*MD_BIND_TABLE_BYTES,MD_BIND_TABLE_BYTES));
        assert(t[0]==(uint8_t)(0x40+n)&&t[0x20]==(uint8_t)(0x80+n)&&((live_word(t+0x7c)>>8)&255u)==(n&255u));
        const uint8_t *pk=commands+MD_PRE_BYTES;
        assert(((uint64_t)live_word(pk+8)|((uint64_t)live_word(pk+12)<<32))==(uintptr_t)t);
        assert(!memcmp(pk,picture?s.packet_b:s.packet_a,MD_DISPATCH_BYTES));
        assert(live_word(t+0x40)==(s.profile.out_desc[0]|(uint32_t)((uintptr_t)s.entries[picture].data>>8)));
        if(last_block[block]!=~0u)assert(n-last_block[block]==RING);last_block[block]=n;
        if(last_picture[picture]!=~0u)assert(n-last_picture[picture]==PICTURES);last_picture[picture]=n;
    }
    f.run_request=0;f.setup_request=0;
    for(int i=0;i<12&&s.phase!=LIVE_DONE;i++)live_tick(&s,&video,&f);
    assert(s.phase==LIVE_DONE&&unreg_calls==1&&pool_allocs==pool_frees);
}
static void lead_field(void)
{
    MdProfile p;standard_profile(&p);
    assert(MD_DATA_FIRST&&p.lead==1&&!md_profile_validate(&p));
    p.lead=2;seal_profile(&p);assert(md_profile_validate(&p));
    p.lead=0;seal_profile(&p);assert(md_profile_validate(&p));
}
#endif
int main(void)
{
#if MD_BUILD_FAMILY == 60
    lead_field();success();table_ring();header_source_checks();failures();skips_and_flip_failure();
    second_output_bookkeeping();profile_failures();profile_sizes_and_rates();
    numeric_60_mode_guard();
    six_bit_neutral_padding();
    sdr_profile_setup();sdr_six_bit_setup();
#elif MD_BUILD_STAGE == 1
    stage1_fail_closed();rate_policy_120();rate_stock_and_mode_list();
    recorder_switch_sequence();
#else
    stage2_headers();stage2_one_group();stage2_setup_failures();
    stage2_partial_queue();stage2_twobank();stage2_two_slots();
#endif
    puts("host test: family setup/flip/failure/drain PASS (host mocks)");
}

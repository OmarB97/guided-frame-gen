/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* Stub entry: the per-frame hook body. Holds two data images, packs the game's motion and
 * depth into one of them on the GPU each frame and flips it in the spare refresh. */
#include <stddef.h>
#include <stdint.h>
/* Data-first order: the pass and the data flip are queued before the game's
 * own flip, so the data picture goes on screen before the game picture of
 * the same hooked frame. The game draws a new frame into a screen buffer
 * only after the picture that used it has left the screen, and the data
 * picture queued ahead of that picture left earlier still. A data picture is
 * then never rewritten while it is queued or on screen, and the data picture
 * in front of game picture N is always the data of N: the header's lead
 * field is 1. With the game picture first a data picture was rewritten
 * while shown about once in 3,600 pictures. Defined before the includes:
 * profile.h checks the lead field by it. */
#ifndef MD_DATA_FIRST
#define MD_DATA_FIRST (MD_BUILD_FAMILY == 60)
#endif
#include "setup.c"
#include "bind.c"
#include "dcb.c"
#if MD_BUILD_FAMILY == 120 && (!defined(MD_BUILD_STAGE) || \
                                    (MD_BUILD_STAGE != 1 && MD_BUILD_STAGE != 2))
#error "Family 120 requires MD_BUILD_STAGE=1 or 2"
#endif

/* Freestanding zero-initializers may lower to memset. Keep this local to the
 * cave, without an unverified game import. */
void *memset(void *dst,int value,size_t n)
{
    volatile uint8_t *p=(volatile uint8_t *)dst;
    for(size_t i=0;i<n;i++)p[i]=(uint8_t)value;
    return dst;
}

extern void md_hook(void);
enum { LIVE_NEW=0,LIVE_HELD=1,LIVE_DRAINING=2,LIVE_DONE=3,LIVE_FAILED=4,
       LIVE_B_MALLOC=7,LIVE_B_QUERY=8,LIVE_B_CLASS=9,LIVE_REGISTER=10,
       LIVE_UNREGISTER=11,LIVE_HANDLE=12,LIVE_FLIP=13,LIVE_PACKET=14,LIVE_CLEANUP=15,
       LIVE_HEADER_SOURCE=16,LIVE_PROFILE_DAMAGED=17,LIVE_PROFILE_RANGE=18,
       LIVE_OUTPUT_MODE=19,LIVE_LEVEL_FORMAT=20,LIVE_DETAIL_SHADER=21,
       LIVE_GROUP_PARTIAL=22,LIVE_RATE_FOREIGN=23,LIVE_WRONG_FAMILY=24,
       LIVE_SETUP_REQUEST_OFF=0xe7c7ffe,LIVE_RUN_REQUEST_OFF=0xe7c7fff };
typedef struct { void *data,*metadata,*reserved0,*reserved1; } MdVideoBuffer;
typedef struct { uint8_t bytes[80]; } MdVideoAttribute;
typedef struct {
    uint32_t frame,word;
    uint8_t valid,before,after,pad;
} MdRateEvent;
_Static_assert(sizeof(MdVideoBuffer)==32,"VideoOut entry size");
_Static_assert(sizeof(MdVideoAttribute)==80,"VideoOut attribute size");
_Static_assert(MD_HEADER_SIZE==0x130,"source header size");
typedef struct {
    void (*set_attr)(MdVideoAttribute *,uint64_t,uint32_t,uint32_t,uint32_t,
                     uint64_t,uint32_t,uint64_t);
    int (*register_buffers)(int32_t,int32_t,int32_t,MdVideoBuffer *,int32_t,
                            MdVideoAttribute *,int32_t,void *);
    int (*unregister_buffers)(int32_t,int32_t);
    uint32_t *(*flip)(void *,uint32_t,uint32_t,uint32_t,int64_t);
    void (*dirty)(void *);
    const uint8_t *(*descriptor)(uintptr_t,uintptr_t);
} MdVideoApi;
typedef struct {
    uint8_t phase,status,rate_owned,rate_prev_one;
    uint8_t next_index,last_index,flip_failed,group_limit_reached;
    uint32_t since_flip,setup_runs,reg_handle;
    uint64_t held_raw[6],held_image[6];
    int32_t register_rc,unregister_rc;
    uint8_t rate_stock,rate_stock_valid,output_read_stop;
    uint64_t output_limit_ticks;
    uint64_t stub_max_ticks,stub_500us_ticks;
    uint32_t stub_over_500us;
    uint32_t other_handle_frames,output_read_failures,rate_restores;
    uint32_t rate_log_word;
    uint8_t output_read_reason,rate_log_started,rate_log_valid,rate_log_next;
    MdRateEvent rate_log[8];
    uint32_t frames_seen,flipped,groups_done,skipped_guard,skipped_descriptors;
    uint32_t skipped_size,skipped_cadence,skipped_rate,skipped_dcb;
    MdApi api;
    MdSetup setup;
    MdPool image_b,image_c,image_extra[3];
    MdDiag diag;
    MdScatter scatter_a,scatter_b,scatter_c,scatter_extra[3];
    MdVideoBuffer entries[6];
    MdVideoAttribute attr;
    uint8_t header[MD_HEADER_SIZE],code[MD_CODE_SIZE];
    uint8_t header_detail[2][MD_HEADER_SIZE];
    uint8_t code_detail_a[1728],code_detail_b[1944];
    uint32_t crc_coeff_full[64],crc_coeff_bottom[32];
    void *shader_detail[2];
    int32_t shader_detail_rc[2];
    uint8_t packet_a[MD_BIND_PACKET_BYTES],packet_b[MD_BIND_PACKET_BYTES],
            packet_c[MD_BIND_PACKET_BYTES];
    uint8_t packet_extra[3][MD_BIND_PACKET_BYTES];
    uint8_t pre[MD_PRE_BYTES],post[MD_POST_BYTES];
    uint32_t build_id;
    MdProfile profile; /* LAST: cheat-file profiles may not move earlier state fields. */
} MdState;
_Static_assert(offsetof(MdState,profile)+sizeof(MdProfile)==sizeof(MdState),
               "profile must be the last field");
_Static_assert(offsetof(MdState,crc_coeff_bottom)==
               offsetof(MdState,crc_coeff_full)+sizeof(((MdState *)0)->crc_coeff_full),
               "CRC factor arrays must be contiguous");

typedef struct {
    uintptr_t base;
    void *ctx,*dcb;
    uint32_t handle,mode,expected_handle,screen_count,cadence;
    uint8_t second_output,hdr_format,setup_request,run_request;
    uint8_t *rate;
    const uint8_t *source_header;
    uint16_t observed_mode_w,observed_mode_h;
    const uint8_t *raw_output_status;
    uint8_t output_status_valid;
} MdFrame;

static uint32_t live_word(const uint8_t *p)
{ return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
static int live_packet_shape(const uint8_t *p,const MdProfile *profile)
{ return live_word(p+132)==(((uint32_t)profile->grid_w+7u)&~7u)&&
         live_word(p+136)==(((uint32_t)profile->grid_h+7u)&~7u)&&
         live_word(p+140)==1&&live_word(p+144)==0x61; }
static uint32_t live_header_crc32(const uint8_t *p)
{ return md_crc32(p,MD_HEADER_SIZE); }
static int live_restore_relative(uint8_t *dst,unsigned offset,uintptr_t source_va)
{
    uint64_t value=dcb_u64(dst,offset);
    if(value<0x1000u)return 1; /* file form has a small relative offset */
    uint64_t field_va=(uint64_t)source_va+offset;
    if(value<field_va || value-field_va>=0x1000u)return 0;
    dcb_put_u64(dst,offset,value-field_va);
    return 1;
}
static int live_restore_header(uint8_t *dst,uintptr_t source_va)
{
    if(!live_restore_relative(dst,0x08,source_va) ||
       !live_restore_relative(dst,0x20,source_va) ||
       !live_restore_relative(dst,0x28,source_va))return 0;
    for(unsigned offset=0xe0;offset<=0x100;offset+=8)
        if(!live_restore_relative(dst,offset,source_va))return 0;
    uint64_t program_va=dcb_u64(dst,0x10);
    uint32_t gpu_address=live_word(dst+0x94);
    if(program_va || gpu_address){
        if(!program_va || (program_va&0xffu) ||
           program_va>>8!=gpu_address)return 0;
        dcb_put_u64(dst,0x10,0);
        put32(dst+0x94,0);
    }
    return 1;
}
static int live_make_header(uint8_t dst[MD_HEADER_SIZE],const uint8_t *source)
{
    if(!source)return 0;
    copy_bytes(dst,source,MD_HEADER_SIZE);
    if(!live_restore_header(dst,(uintptr_t)source) ||
       live_header_crc32(dst)!=UINT32_C(0xcb990eec)){
        zero_bytes(dst,MD_HEADER_SIZE);
        return 0;
    }
    /* Header values for this packer program, derived from its size and
     * register use. The game source is copied, never modified. */
    dst[0x44]=0x48;dst[0x45]=0x03;dst[0x76]=0x02;
    dst[0xb4]=0x4f;dst[0xb5]=0x01;dst[0xbc]=0x84;
    dst[0x10a]=0x02;
    return 1;
}
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
enum { DETAIL_A_HEADER_OFF=0x600, DETAIL_A_CODE_OFF=0x800,
       DETAIL_B_HEADER_OFF=0x1000, DETAIL_B_CODE_OFF=0x1200,
       DETAIL_TABLE_STRIDE=0x300 };
static void live_detail_header(uint8_t dst[MD_HEADER_SIZE],
                               const uint8_t base_header[MD_HEADER_SIZE],
                               unsigned size)
{
    copy_bytes(dst,base_header,MD_HEADER_SIZE);
    dst[0x44]=(uint8_t)size;dst[0x45]=(uint8_t)(size>>8);
    dst[0xb4]=0xd2;dst[0xb5]=0x01;
}
/* v3 CRC-8 covers the first 88 MSB-first header bits. */
static uint8_t live_v3_crc(uint32_t w0,uint32_t w1,uint32_t w2)
{
    uint8_t crc=0;
    uint32_t words[3]={w0,w1,w2};
    for(unsigned byte=0;byte<11;byte++){
        uint32_t w=words[byte/4];
        uint8_t value=(uint8_t)(w>>(24-8*(byte%4)));
        for(unsigned bit=0;bit<8;bit++){
            uint8_t input=(value>>(7-bit))&1u;
            uint8_t high=(crc>>7)&1u;
            crc=(uint8_t)(crc<<1);
            if(input^high)crc^=7u;
        }
    }
    return crc;
}
static uint32_t live_crc32c_seed(uint32_t counter,uint32_t power)
{
    uint32_t a=UINT32_MAX^(counter&255u),out=0;
    for(unsigned i=0;i<32;i++){
        if(power&1u)out^=a;
        power>>=1;
        uint32_t top=a>>31;
        a=(a<<1)^(top?UINT32_C(0x1edc6f41):0);
    }
    return out;
}
static void live_detail_table_constants(uint8_t *table,const MdProfile *p,
                                        unsigned layout,uint32_t counter)
{
    unsigned layout_id=layout+3u;
    uint32_t w0=(p->header_static[0]&~UINT32_C(0x00f00000))|
                 UINT32_C(0x00300000);
    uint32_t w1=p->header_static[1];
    uint32_t w2=((0x20u|(layout_id<<1)|1u)<<24)|
                ((counter&255u)<<16)|
                (((layout+1u)<<6|(unsigned)p->data_count<<4)<<8);
    w2|=live_v3_crc(w0,w1,w2);
    put32(table+0x60,p->scale_x);put32(table+0x64,p->scale_y);
    put32(table+0x68,p->grid_w);put32(table+0x6c,p->grid_h);
    put32(table+0x70,p->flags);
    put32(table+0x74,w0);put32(table+0x78,w1);put32(table+0x7c,w2);
    put32(table+0x80,live_crc32c_seed(counter,UINT32_C(0xc3a80f3a)));
    put32(table+0x84,live_crc32c_seed(counter,UINT32_C(0x920db960)));
}
#endif
static int live_extra_images_destroy(MdState *s)
{
    int failed=0;
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
    if(s->profile.data_count>=2&&s->profile.group_limit==2)
        for(unsigned i=s->profile.data_count;i>0;i--)
            failed|=image_scatter_destroy(&s->image_extra[i-1],&s->api,
                                          &s->diag,&s->scatter_extra[i-1]);
    if(s->profile.data_count==3)
        failed|=image_scatter_destroy(&s->image_c,&s->api,&s->diag,&s->scatter_c);
#endif
    if(s->profile.data_count>=2)
        failed|=image_scatter_destroy(&s->image_b,&s->api,&s->diag,&s->scatter_b);
    return failed;
}
static void live_fail_setup(MdState *s,uint8_t status);
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
/* A successfully created shader has no verified destroy call. On a failure
 * after CreateShader, release independent image/table allocations but retain
 * the entire shader code pool until process exit. */
static void live_stage2_discard(MdState *s,uint8_t status)
{
    int failed=pool_destroy(&s->setup.table,&s->api,&s->diag,1);
    failed|=image_scatter_destroy(&s->setup.image,&s->api,&s->diag,&s->scatter_a);
    failed|=live_extra_images_destroy(s);
    if(failed)s->setup.cleanup_failed=1;
    live_fail_setup(s,failed?LIVE_CLEANUP:status);
}
static uint8_t live_detail_prepare(MdState *s)
{
    if(md_crc32(s->code_detail_a,sizeof(s->code_detail_a))!=UINT32_C(0xec7deef2)||
       (s->profile.data_count==3&&md_crc32(s->code_detail_b,sizeof(s->code_detail_b))!=UINT32_C(0xc9c58649)))
        return LIVE_LEVEL_FORMAT;
    for(unsigned i=0;i+1u<s->profile.data_count;i++){
        unsigned header_off=i?DETAIL_B_HEADER_OFF:DETAIL_A_HEADER_OFF;
        unsigned code_off=i?DETAIL_B_CODE_OFF:DETAIL_A_CODE_OFF;
        unsigned code_bytes=i?sizeof(s->code_detail_b):sizeof(s->code_detail_a);
        const uint8_t *code=i?s->code_detail_b:s->code_detail_a;
        uint8_t *packet=i?s->packet_c:s->packet_b;
        MdPool *image=i?&s->image_c:&s->image_b;
        uint8_t *header_va=(uint8_t *)s->setup.code.va+header_off;
        uint8_t *code_va=(uint8_t *)s->setup.code.va+code_off;
        uint8_t *table=(uint8_t *)s->setup.table.va+(i+1u)*DETAIL_TABLE_STRIDE;
        live_detail_header(s->header_detail[i],s->header,code_bytes);
        copy_bytes(header_va,s->header_detail[i],MD_HEADER_SIZE);
        copy_bytes(code_va,code,code_bytes);
        zero_bytes(table,DETAIL_TABLE_STRIDE);
        copy_bytes(table+0x100,(const uint8_t *)s+offsetof(MdState,crc_coeff_full),
                   sizeof(s->crc_coeff_full)+sizeof(s->crc_coeff_bottom));
        copy_bytes(packet,s->packet_a,MD_BIND_PACKET_BYTES);
        if(live_word(packet+88)!=UINT32_C(0x402c014f))return LIVE_PACKET;
        put32(packet+88,UINT32_C(0x402c01d2));
        if(md_set_output(table,(uintptr_t)image->va,&s->profile)!=0||
           md_bind_dispatch(packet,(uintptr_t)code_va,
                            (uintptr_t)table,&s->profile)!=0)
            return LIVE_PACKET;
        s->shader_detail[i]=header_va;
        s->shader_detail_rc[i]=s->api.create_shader(&s->shader_detail[i],
                                                     header_va,code_va);
        if(s->shader_detail_rc[i]||!s->shader_detail[i])return LIVE_DETAIL_SHADER;
    }
    return 0;
}
#endif
static void live_sync(MdState *s)
{
    put32(s->pre,UINT32_C(0xc0065800));put32(s->pre+4,0);
    put32(s->pre+8,UINT32_MAX);put32(s->pre+12,UINT32_C(0x00ffffff));
    put32(s->pre+16,0);put32(s->pre+20,0);put32(s->pre+24,0x19);
    put32(s->pre+28,UINT32_C(0x0002c380));
    put32(s->post,UINT32_C(0xc0004600));put32(s->post+4,0x407);
    for(unsigned i=0;i<32;i++)s->post[8+i]=s->pre[i];
}
static void live_fail_setup(MdState *s,uint8_t status)
{
    s->status=status;
    s->phase=LIVE_FAILED;
}
#if MD_BUILD_FAMILY == 120
static int live_listed_120(const MdProfile *p,const MdFrame *f)
{
    if(!p->mode_count || !f->output_status_valid || !f->raw_output_status)
        return 0;
    if(md_profile_validate(p))return 0;
    for(unsigned i=0;i<p->mode_count;i++){
        const MdModeWord *m=&p->mode_words[i];
        if((live_word(f->raw_output_status+m->offset)&m->mask)==m->value)
            return 1;
    }
    return 0;
}
#endif
static int live_mode_mismatch(const MdProfile *p,const MdFrame *f)
{
#if MD_BUILD_FAMILY == 120
    if(p->flags&MD_120HZ)return !live_listed_120(p,f);
#endif
    return p->mode_w && (f->observed_mode_w!=p->mode_w ||
                         f->observed_mode_h!=p->mode_h);
}
/* Table blocks. The hook writes a frame's table block (the two game
 * descriptors and the counter) when the game RECORDS the frame; the GPU reads
 * it when it runs the frame's pass, which can be a couple of frames later.
 * With one block per data picture, the hook of frame N+2 could rewrite the
 * block that the pass of frame N has not read yet: that data picture would
 * carry the counter and the descriptors of N+2. So there are three blocks per
 * data picture, used in a ring: a frame's block is picture + slots * (frame
 * count / slots mod 3), its picture is block mod slots, and a block comes
 * round again only after 3*slots-1 other frames. A block is 256 bytes of the
 * table pool; it needs no picture memory and no room in the state. */
enum { MD_TABLE_RING=3 };
_Static_assert(MD_TABLE_RING*2*MD_BIND_TABLE_BYTES<=MD_POOL_SIZE,
               "the table pool holds every block");
static void live_table_constants(uint8_t *table,const MdProfile *p,
                                 uint32_t counter)
{
    put32(table+0x60,p->scale_x);put32(table+0x64,p->scale_y);
    put32(table+0x68,p->grid_w);put32(table+0x6c,p->grid_h);
    put32(table+0x70,p->flags);
    put32(table+0x74,p->header_static[0]);
    put32(table+0x78,p->header_static[1]);
    put32(table+0x7c,(p->header_static[2]&UINT32_C(0xffff0000))|
                       ((counter&255u)<<8)|((counter^255u)&255u));
}
static void live_setup(MdState *s,const MdVideoApi *v,const MdFrame *f)
{
    uint8_t profile_status=md_profile_validate(&s->profile);
    if(profile_status){
        s->setup_runs++;live_fail_setup(s,profile_status);return;
    }
    /* The level flag must also select the matching 840-byte shader in STATE.
     * Both published HDR states retain their original shader bytes. */
    uint32_t want_code_crc=(s->profile.flags&MD_EIGHT_BIT_LEVELS)?
        UINT32_C(0x6fd46707):UINT32_C(0xc15c3425);
    if(md_crc32(s->code,MD_CODE_SIZE)!=want_code_crc){
        s->setup_runs++;live_fail_setup(s,LIVE_LEVEL_FORMAT);return;
    }
    if(live_mode_mismatch(&s->profile,f)){
        s->setup_runs++;live_fail_setup(s,LIVE_OUTPUT_MODE);return;
    }
    if(f->screen_count!=s->profile.screen_count||f->second_output==1||
       f->hdr_format!=s->profile.format_byte||!f->handle||
       f->handle!=f->expected_handle){s->skipped_guard++;return;}
    s->setup_runs++;
    put32(s->packet_a+132,((uint32_t)s->profile.grid_w+7u)&~7u);
    put32(s->packet_a+136,((uint32_t)s->profile.grid_h+7u)&~7u);
    if(!live_packet_shape(s->packet_a,&s->profile)){
        live_fail_setup(s,LIVE_PACKET);return;
    }
    if(!live_make_header(s->header,f->source_header)){
        live_fail_setup(s,LIVE_HEADER_SOURCE);return;
    }
    /* The two shader checksum words of the dispatch packet are zero in the
     * state. They are taken from the checked copy of the game's header. */
    put32(s->packet_a+64,live_word(s->header+0xa4));
    put32(s->packet_a+76,live_word(s->header+0xac));
    if(!s->api.game_malloc)md_bind_eboot(&s->api,f->base);
    /* Additional images are acquired before the first shader setup. */
    MdSetup scratch={0};
    MdDiag scratch_diag={0};
    int rc=s->profile.data_count>=2?
        image_scatter_create(&s->image_b,&s->api,&scratch,&scratch_diag,
                             &s->scatter_b,s->profile.image_bytes):0;
    if(rc){
        uint8_t status=rc==1?LIVE_B_MALLOC:
                       s->scatter_b.before_query_rc?LIVE_B_QUERY:LIVE_B_CLASS;
        s->setup.failing_call=scratch.failing_call;
        s->setup.raw_rc=scratch.raw_rc;
        if(image_scatter_destroy(&s->image_b,&s->api,&s->diag,&s->scatter_b))
            status=LIVE_CLEANUP;
        live_fail_setup(s,status);return;
    }
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
    if(s->profile.data_count==3){
        zero_bytes(&scratch,sizeof(scratch));
        zero_bytes(&scratch_diag,sizeof(scratch_diag));
        rc=image_scatter_create(&s->image_c,&s->api,&scratch,&scratch_diag,
                                &s->scatter_c,s->profile.image_bytes);
        if(rc){
            uint8_t status=rc==1?LIVE_B_MALLOC:
                           s->scatter_c.before_query_rc?LIVE_B_QUERY:LIVE_B_CLASS;
            int failed=live_extra_images_destroy(s);
            live_fail_setup(s,failed?LIVE_CLEANUP:status);return;
        }
    }
    if(s->profile.data_count>=2&&s->profile.group_limit==2){
        for(unsigned i=0;i<s->profile.data_count;i++){
            zero_bytes(&scratch,sizeof(scratch));
            zero_bytes(&scratch_diag,sizeof(scratch_diag));
            rc=image_scatter_create(&s->image_extra[i],&s->api,&scratch,
                                    &scratch_diag,&s->scatter_extra[i],
                                    s->profile.image_bytes);
            if(rc){
                uint8_t status=rc==1?LIVE_B_MALLOC:
                               s->scatter_extra[i].before_query_rc?LIVE_B_QUERY:LIVE_B_CLASS;
                int failed=live_extra_images_destroy(s);
                live_fail_setup(s,failed?LIVE_CLEANUP:status);return;
            }
        }
    }
#endif
    uint8_t setup_rc=md_setup(&s->setup,&s->api,s->header,s->code,
                           s->packet_a,&s->diag,&s->scatter_a,&s->profile);
    if(setup_rc){
        uint8_t status=setup_rc;
        int bfail=live_extra_images_destroy(s);
        if((bfail||s->setup.cleanup_failed)&&setup_rc!=6)status=LIVE_CLEANUP;
        live_fail_setup(s,status);return;
    }
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
    if(s->profile.data_count>=2){
        uint8_t detail_rc=live_detail_prepare(s);
        if(detail_rc){live_stage2_discard(s,detail_rc);return;}
        if(s->profile.group_limit==2){
            uint8_t *source[3]={s->packet_a,s->packet_b,s->packet_c};
            for(unsigned i=0;i<s->profile.data_count;i++){
                uint8_t *table=(uint8_t *)s->setup.table.va+
                                (i+s->profile.data_count)*DETAIL_TABLE_STRIDE;
                uint8_t *packet=s->packet_extra[i];
                uintptr_t code_va=(uintptr_t)s->setup.code.va+
                    (i==0?MD_CODE_OFFSET:
                     i==1?DETAIL_A_CODE_OFF:DETAIL_B_CODE_OFF);
                zero_bytes(table,DETAIL_TABLE_STRIDE);
                if(i){
                    copy_bytes(table+0x100,(const uint8_t *)s+offsetof(MdState,crc_coeff_full),
                               sizeof(s->crc_coeff_full)+sizeof(s->crc_coeff_bottom));
                }
                copy_bytes(packet,source[i],MD_BIND_PACKET_BYTES);
                if(md_set_output(table,(uintptr_t)s->image_extra[i].va,
                                 &s->profile)!=0 ||
                   md_bind_dispatch(packet,code_va,(uintptr_t)table,
                                    &s->profile)!=0){
                    live_stage2_discard(s,LIVE_PACKET);return;
                }
            }
        }
    }else
#endif
    {
        /* The ring of table blocks. md_setup made block 0 for picture 0;
         * block k names picture k mod slots. With two pictures the second
         * packet is a copy of the first; the table address of either one is
         * written per frame, before the packet is copied to the game's
         * command buffer. */
        const unsigned slots=s->profile.data_count;
        int bad=0;
        if(slots==2){
            copy_bytes(s->packet_b,s->packet_a,MD_BIND_PACKET_BYTES);
            bad=md_bind_dispatch(s->packet_b,
                    (uintptr_t)s->setup.code.va+MD_CODE_OFFSET,
                    (uintptr_t)s->setup.table.va+MD_BIND_TABLE_BYTES,&s->profile);
        }
        for(unsigned k=1;!bad&&k<MD_TABLE_RING*slots;k++){
            uint8_t *block=(uint8_t *)s->setup.table.va+k*MD_BIND_TABLE_BYTES;
            zero_bytes(block,MD_BIND_TABLE_BYTES);
            bad=md_set_output(block,(uintptr_t)(k%slots?s->image_b.va:s->setup.image.va),
                              &s->profile);
        }
        if(bad){
            md_teardown(&s->setup,&s->api,&s->diag,&s->scatter_a);
            live_extra_images_destroy(s);
            live_fail_setup(s,s->setup.cleanup_failed?LIVE_CLEANUP:LIVE_PACKET);return;
        }
    }
    /* At 1440p six-bit the 853 cells cover 2559 columns. The last column
     * has no shader store, so establish a neutral RGB zero in both held
     * images before VideoOut can acquire them. They are never reallocated. */
#if MD_BUILD_FAMILY == 60
    if((s->profile.flags&MD_SIX_BIT) && s->profile.out_w==2560){
        zero_bytes(s->setup.image.va,s->profile.image_bytes);
        zero_bytes(s->image_b.va,s->profile.image_bytes);
    }
#endif
    live_sync(s);
    s->entries[0].data=s->setup.image.va;
    s->entries[1].data=s->profile.data_count>=2?s->image_b.va:0;
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
    s->entries[2].data=s->profile.data_count==3?s->image_c.va:0;
    if(s->profile.data_count>=2&&s->profile.group_limit==2)
        for(unsigned i=0;i<s->profile.data_count;i++)s->entries[i+s->profile.data_count].data=s->image_extra[i].va;
#endif
    /* The state image zeros all metadata and failed setup is latched. */
    v->set_attr(&s->attr,s->profile.video_format,s->profile.video_tiling,
                s->profile.out_w,s->profile.out_h,0,0,0);
    s->register_rc=v->register_buffers((int32_t)f->handle,1,2,s->entries,
#if MD_BUILD_FAMILY==120 && MD_BUILD_STAGE==2
                                       s->profile.group_limit==2?2*s->profile.data_count:s->profile.data_count,
#else
                                       s->profile.group_limit==2?6:s->profile.data_count,
#endif
                                       &s->attr,0,0);
    if(s->register_rc){
        /* Register was the last fallible setup call. */
        s->setup.failing_call=13;s->setup.raw_rc=s->register_rc;
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
        if(s->profile.data_count==3){
            /* A failed opaque register may still retain a reference. Hold all
             * three images and shader/table backing until process exit. */
            live_fail_setup(s,LIVE_REGISTER);return;
        }
#endif
        md_teardown(&s->setup,&s->api,&s->diag,&s->scatter_a);
        live_extra_images_destroy(s);
        live_fail_setup(s,s->setup.cleanup_failed?LIVE_CLEANUP:LIVE_REGISTER);return;
    }
    s->reg_handle=f->handle;
    s->held_raw[0]=(uintptr_t)s->setup.image.raw_va;
    s->held_raw[1]=s->profile.data_count>=2?
                   (uintptr_t)s->image_b.raw_va:0;
    s->held_image[0]=(uintptr_t)s->setup.image.va;
    s->held_image[1]=s->profile.data_count>=2?
                     (uintptr_t)s->image_b.va:0;
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
    s->held_raw[2]=s->profile.data_count==3?
                   (uintptr_t)s->image_c.raw_va:0;
    s->held_image[2]=s->profile.data_count==3?
                     (uintptr_t)s->image_c.va:0;
    if(s->profile.data_count>=2&&s->profile.group_limit==2)
        for(unsigned i=0;i<s->profile.data_count;i++){
            s->held_raw[i+s->profile.data_count]=(uintptr_t)s->image_extra[i].raw_va;
            s->held_image[i+s->profile.data_count]=(uintptr_t)s->image_extra[i].va;
        }
#endif
    s->next_index=2;
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
    if(s->profile.data_count>=2)s->since_flip=0;
#endif
    s->status=0;
    __atomic_store_n(&s->phase,LIVE_HELD,__ATOMIC_RELEASE); /* LAST setup store */
}

/* A full hooked frame without a data flip increments since_flip, saturating.
 * Two observed 1s are required before a data flip, including after 2->1. */
static int live_rate_step(MdState *s,int wanted,const MdFrame *f,int rate_only)
{
    uint8_t *rate=f->rate;
    uint8_t observed=*rate;
#if MD_BUILD_FAMILY == 120
    if(s->profile.flags&MD_120HZ){
        int hz120=live_listed_120(&s->profile,f);
        if(!hz120){
            if(s->rate_stock_valid){
                if(observed!=0xff &&
                   (observed==s->profile.rate_game ||
                    (s->rate_owned&&observed==s->profile.rate_run)))
                    {
                        *rate=s->rate_stock;
#if MD_BUILD_STAGE == 1
                        s->rate_restores++;
#endif
                    }
                else if(observed!=0xff && !rate_only){
                    s->status=LIVE_RATE_FOREIGN;
                    if(s->phase==LIVE_HELD)s->phase=LIVE_DRAINING;
                }
                s->rate_stock_valid=0;
            }
            s->rate_owned=s->rate_prev_one=0;
            return 0;
        }
        if(!s->rate_stock_valid){
            s->rate_stock=observed==s->profile.rate_game?0xff:observed;
            s->rate_stock_valid=1;
            if(observed!=s->profile.rate_game)*rate=s->profile.rate_game;
            s->rate_prev_one=0;
            return 0;
        }
        if(observed==0xff){
            *rate=s->profile.rate_game;
            s->rate_owned=s->rate_prev_one=0;
            return 0;
        }
        if(observed!=s->profile.rate_game &&
           !(s->rate_owned&&observed==s->profile.rate_run)){
            if(!rate_only){
                s->status=LIVE_RATE_FOREIGN;
                if(s->phase==LIVE_HELD)s->phase=LIVE_DRAINING;
            }
            s->rate_owned=s->rate_prev_one=0;return 0;
        }
    }
#else
    (void)rate_only;
#endif
    int ready=observed==s->profile.rate_run&&s->rate_prev_one&&
#if MD_BUILD_FAMILY == 120
              (!(s->profile.flags&MD_120HZ)||s->rate_owned);
#else
              1;
#endif
    if(wanted){
        if(observed==s->profile.rate_game){
            *rate=s->profile.rate_run;s->rate_owned=1;ready=0;
        }
    }else if(s->rate_owned&&s->since_flip>=2){
        if(observed==s->profile.rate_run)*rate=s->profile.rate_game;
        s->rate_owned=0;
    }
    s->rate_prev_one=(*rate==s->profile.rate_run&&
                       observed==s->profile.rate_run);
    return wanted&&ready;
}
static void live_second_output_tick(MdState *s,const MdFrame *f)
{
    s->frames_seen++;
    if(s->since_flip!=UINT32_MAX)s->since_flip++;
    (void)live_rate_step(s,0,f,1);
}
static void live_teardown(MdState *s,const MdVideoApi *v)
{
    s->unregister_rc=v->unregister_buffers((int32_t)s->reg_handle,1);
    if(s->unregister_rc){
        s->setup.failing_call=14;s->setup.raw_rc=s->unregister_rc;
        s->status=LIVE_UNREGISTER;s->phase=LIVE_FAILED;return;
    }
    int bfail=live_extra_images_destroy(s);
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
    if(s->profile.data_count>=2){
        /* Keep code pool backing for all three opaque shader objects until
         * process exit; no destroy contract is established for this stage. */
        bfail|=pool_destroy(&s->setup.table,&s->api,&s->diag,1);
        bfail|=image_scatter_destroy(&s->setup.image,&s->api,&s->diag,&s->scatter_a);
    }else
#endif
    md_teardown(&s->setup,&s->api,&s->diag,&s->scatter_a);
    if(bfail||s->setup.cleanup_failed){s->status=LIVE_CLEANUP;s->phase=LIVE_FAILED;return;}
    s->reg_handle=0;s->next_index=s->last_index=0;
    zero_bytes(s->held_raw,sizeof(s->held_raw));
    zero_bytes(s->held_image,sizeof(s->held_image));
    zero_bytes(s->entries,sizeof(s->entries));
    s->phase=LIVE_DONE;
}

/* One game frame submits its complete two- or three-picture group. The bounded
 * witness stops after one; two-bank mode alternates registered groups. */
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
static void live_stage2_group(MdState *s,const MdVideoApi *v,const MdFrame *f,
                              const uint8_t *motion,const uint8_t *depth)
{
    enum { FLIP_GROWTH_BUDGET_DWORDS=64 };
    unsigned count=s->profile.data_count;
    uint32_t needed=count*(MD_PASS_BYTES/4u+FLIP_GROWTH_BUDGET_DWORDS);
    if(reserve_dwords(f->dcb,needed)!=0){
        s->skipped_dcb++;s->status=LIVE_GROUP_PARTIAL;
        s->group_limit_reached=1;return;
    }
    unsigned bank=s->profile.group_limit==2?(s->groups_done&1u):0;
    uint8_t *packets[3]={bank?s->packet_extra[0]:s->packet_a,
                         bank?s->packet_extra[1]:s->packet_b,
                         bank?s->packet_extra[2]:s->packet_c};
    /* Snapshot the hooked game-frame counter once for all three pictures. */
    uint32_t counter=s->frames_seen&255u;
    for(unsigned i=0;i<count;i++){
        uint8_t *table=(uint8_t *)s->setup.table.va+
                       (bank*count+i)*DETAIL_TABLE_STRIDE;
        if(reserve_dwords(f->dcb,MD_PASS_BYTES/4u+FLIP_GROWTH_BUDGET_DWORDS)!=0){
            s->skipped_dcb++;s->status=LIVE_GROUP_PARTIAL;
            s->group_limit_reached=1;return;
        }
        copy32(table,motion);copy32(table+0x20,depth);
        if(i==0)live_table_constants(table,&s->profile,counter);
        else live_detail_table_constants(table,&s->profile,i,counter);
        if(md_append_no_flip(f->dcb,s->pre,packets[i],s->post)!=0){
            s->skipped_dcb++;s->status=LIVE_GROUP_PARTIAL;
            s->group_limit_reached=1;return;
        }
        /* A queued dispatch can remain in flight even when SetFlip returns
         * NULL. Start teardown's drain clock before the opaque flip call. */
        s->since_flip=0;
        uint32_t *flipped=v->flip(f->dcb,f->handle,2u+bank*count+i,f->mode,-1);
        v->dirty(f->ctx);
        if(!flipped){
            s->flip_failed=1;s->setup.failing_call=16;
            s->setup.raw_rc=-1;s->status=LIVE_FLIP;
            s->group_limit_reached=1;return;
        }
        s->last_index=(uint8_t)(2u+bank*count+i);
        s->next_index=(uint8_t)(3u+bank*count+i);
        s->since_flip=0;s->flipped++;
    }
    s->groups_done++;
    if(s->profile.group_limit==1)s->group_limit_reached=1;
}
#endif

void live_tick(MdState *s,const MdVideoApi *v,const MdFrame *f)
{
    s->frames_seen++;
    if(s->since_flip!=UINT32_MAX)s->since_flip++;
    if(s->phase==LIVE_NEW&&f->setup_request){
        live_setup(s,v,f);
    }
    if(s->phase==LIVE_HELD&&!f->setup_request)s->phase=LIVE_DRAINING;
#if MD_BUILD_FAMILY == 120
    if(s->phase==LIVE_HELD&&
       (!(s->profile.flags&MD_120HZ) ||
        (!s->profile.mode_period ||
         s->frames_seen%s->profile.mode_period==0)) &&
       live_mode_mismatch(&s->profile,f)){
        /* A bounded group may have failed after one or more flips. Keep its
         * first diagnostic latched while still entering the drain below. */
        if(s->profile.data_count<2 || !s->group_limit_reached ||
           (s->status!=LIVE_GROUP_PARTIAL && s->status!=LIVE_FLIP))
            s->status=LIVE_OUTPUT_MODE;
        s->phase=(s->profile.flags&MD_120HZ)?LIVE_DRAINING:LIVE_FAILED;
    }
#else
    if(s->phase==LIVE_HELD&&live_mode_mismatch(&s->profile,f)){
        s->status=LIVE_OUTPUT_MODE;s->phase=LIVE_FAILED;
    }
#endif
    int active=s->phase==LIVE_HELD&&f->setup_request&&f->run_request&&
               !s->group_limit_reached;
    const uint8_t *motion=0,*depth=0;
    int descriptors_ok=0;
    if(active){
        if(f->handle!=s->reg_handle){
            s->setup.failing_call=15;s->setup.raw_rc=(int32_t)f->handle;
            s->status=LIVE_HANDLE;s->phase=LIVE_FAILED;active=0;
        }
        else{
            motion=v->descriptor(f->base,0xd6fabe0);
            depth=v->descriptor(f->base,0xbf1a428);
            if(!motion||!depth)s->skipped_descriptors++;
            else if(!input_size_ok(motion,&s->profile)||
                    !input_size_ok(depth,&s->profile))s->skipped_size++;
            else descriptors_ok=1;
            if(descriptors_ok&&f->cadence!=s->profile.cadence_us)
                s->skipped_cadence++;
        }
    }
    int wanted=active&&f->cadence==s->profile.cadence_us;
    int rate_ready=live_rate_step(s,wanted,f,0);
    if(wanted&&descriptors_ok){
        if(!rate_ready){s->skipped_rate++;}
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 2
        else if(s->profile.data_count>=2){
            live_stage2_group(s,v,f,motion,depth);
        }
#endif
        /* room for the pass, the data flip and, in data-first order, the game's flip after them */
        else if(reserve_dwords(f->dcb,MD_PASS_BYTES/4+64*(1+MD_DATA_FIRST))!=0){s->skipped_dcb++;}
        else{
            unsigned which=s->profile.data_count==1?0:
                           (s->next_index==2?0:1);
            const unsigned slots=s->profile.data_count;
            unsigned block=which+slots*((s->flipped>>(slots-1u))%MD_TABLE_RING);
            uint8_t *table=(uint8_t *)s->setup.table.va+block*MD_BIND_TABLE_BYTES;
            uint8_t *packet=which?s->packet_b:s->packet_a;
            put32(packet+8,(uint32_t)(uintptr_t)table);
            put32(packet+12,(uint32_t)((uint64_t)(uintptr_t)table>>32));
            copy32(table,motion);copy32(table+0x20,depth);
            live_table_constants(table,&s->profile,s->flipped&255u);
            if(md_append_no_flip(f->dcb,s->pre,packet,s->post)!=0){
                s->skipped_dcb++;
            }else{
                uint32_t *flipped=v->flip(f->dcb,f->handle,s->next_index,
                                           f->mode,-1);
                v->dirty(f->ctx);
                if(!flipped){
                    s->flip_failed=1;s->setup.failing_call=16;s->setup.raw_rc=-1;
                    s->status=LIVE_FLIP;s->phase=LIVE_FAILED;
                }
                else{
                    s->last_index=s->next_index;
                    s->next_index=s->profile.data_count==1?2:
                                  (s->next_index==2?3:2);
                    s->since_flip=0;s->flipped++;
                }
            }
        }
    }
    if(s->phase==LIVE_DRAINING&&s->since_flip>=8&&!s->rate_owned)
        live_teardown(s,v);
}

static uintptr_t game_base(void)
{
#ifdef MD_LAYOUT_ONLY
    return 0;
#else
    uintptr_t entry;
    __asm__ volatile("leaq md_hook(%%rip), %0":"=r"(entry));
    return entry-UINT64_C(0x8f69610);
#endif
}
#if MD_BUILD_FAMILY == 120
static int live_read_output(MdState *s,uintptr_t base,uint32_t handle,
                            uint8_t *record)
{
    if(s->output_read_stop||!handle)return 0;
    if(!s->output_limit_ticks){
        uint64_t (*frequency)(void)=(uint64_t (*)(void))(base+UINT64_C(0x8f67540));
        s->output_limit_ticks=frequency()/500u;
        if(!s->output_limit_ticks){s->output_read_stop=1;
#if MD_BUILD_STAGE == 1
            s->output_read_failures++;s->output_read_reason=1;return 0;}
#else
            return 0;}
#endif
    }
    for(unsigned i=0;i<128;i++)record[i]=i<48?0:0xa5;
    uint64_t (*tsc)(void)=(uint64_t (*)(void))(base+UINT64_C(0x8f665c0));
    int (*get_status)(int32_t,void *)=(int (*)(int32_t,void *))
        (base+UINT64_C(0x8f678a0));
    uint64_t begin=tsc();
    int rc=get_status((int32_t)handle,record);
    uint64_t end=tsc();
    if(rc||end<begin||end-begin>s->output_limit_ticks){
        s->output_read_stop=1;
#if MD_BUILD_STAGE == 1
        s->output_read_failures++;
        s->output_read_reason=rc?2:(end<begin?3:4);return 0;
#else
        return 0;
#endif
    }
    for(unsigned i=48;i<128;i++)if(record[i]!=0xa5){
        s->output_read_stop=1;
#if MD_BUILD_STAGE == 1
        s->output_read_failures++;
        s->output_read_reason=5;return 0;
#else
        return 0;
#endif
    }
    return 1;
}
#endif
static void live_time_record(MdState *s,uint64_t elapsed)
{
    if(elapsed>s->stub_max_ticks)s->stub_max_ticks=elapsed;
    if(s->stub_500us_ticks&&elapsed>s->stub_500us_ticks)
        s->stub_over_500us++;
}
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 1
static void live_rate_record(MdState *s,const MdFrame *f,uint8_t before)
{
    if(!(s->profile.flags&MD_120HZ))return;
    uint32_t word=f->output_status_valid?live_word(f->raw_output_status+8):0;
    if(!s->rate_log_started || s->rate_log_valid!=f->output_status_valid ||
       s->rate_log_word!=word){
        MdRateEvent *e=&s->rate_log[s->rate_log_next&7u];
        e->frame=s->frames_seen;e->word=word;
        e->valid=f->output_status_valid;e->before=before;
        e->after=*f->rate;
        s->rate_log_next++;s->rate_log_started=1;
        s->rate_log_valid=f->output_status_valid;s->rate_log_word=word;
    }
}
#endif
uint32_t *md_hook_impl(void *ctx,void *dcb,uint32_t handle,uint32_t index,
                          uint32_t mode,int64_t arg)
{
    uintptr_t base=game_base();
    uint32_t *(*real_flip)(void *,uint32_t,uint32_t,uint32_t,int64_t)=
        (uint32_t *(*)(void *,uint32_t,uint32_t,uint32_t,int64_t))
        (base+UINT64_C(0x8f69210));
#if !MD_DATA_FIRST
    uint32_t *original=real_flip(dcb,handle,index,mode,arg);
    if(!original)return original;
#endif
    MdState *s=(MdState *)(base+UINT64_C(0xe7c54e8));
    MdVideoApi v={
        (void (*)(MdVideoAttribute *,uint64_t,uint32_t,uint32_t,uint32_t,
                  uint64_t,uint32_t,uint64_t))(base+UINT64_C(0x8f678d0)),
        (int (*)(int32_t,int32_t,int32_t,MdVideoBuffer *,int32_t,
                 MdVideoAttribute *,int32_t,void *))(base+UINT64_C(0x8f678e0)),
        (int (*)(int32_t,int32_t))(base+UINT64_C(0x8f67990)),
        real_flip,(void (*)(void *))(base+UINT64_C(0x229c80)),game_desc};
    MdFrame f={base,ctx,dcb,handle,mode,
        *(const uint32_t *)(base+UINT64_C(0xe3bd530)),
        *(const uint32_t *)(base+UINT64_C(0xe7bbac4)),
        *(const uint32_t *)(base+UINT64_C(0xe3be220)),
        *(const uint8_t *)(base+UINT64_C(0xe7bbaac)),
        *(const uint8_t *)(base+UINT64_C(0xe7bba94)),
        *(const uint8_t *)(base+LIVE_SETUP_REQUEST_OFF),
        *(const uint8_t *)(base+LIVE_RUN_REQUEST_OFF),
        (uint8_t *)(base+UINT64_C(0xe7bbb08)),
        (const uint8_t *)(base+UINT64_C(0xa3f0d28)),
        0,0,0,0};
#if MD_BUILD_FAMILY == 120
    _Alignas(16) uint8_t raw_status[128];
    if((s->profile.flags&MD_120HZ)&&handle==f.expected_handle){
        f.raw_output_status=raw_status;
        f.output_status_valid=live_read_output(s,base,handle,raw_status);
    }
#if MD_BUILD_STAGE == 1
    else if(s->profile.flags&MD_120HZ)s->other_handle_frames++;
    uint8_t rate_before=*f.rate;
#endif
#endif
    uint64_t (*tsc)(void)=(uint64_t (*)(void))(base+UINT64_C(0x8f665c0));
    uint64_t begin=f.second_output==1?0:tsc();
    if(f.second_output==1){
        live_second_output_tick(s,&f);
    }else live_tick(s,&v,&f);
    if(f.second_output!=1){
        uint64_t end=tsc();
        if(end>=begin){
            uint64_t elapsed=end-begin;
            if(!s->stub_500us_ticks){
                uint64_t (*frequency)(void)=
                    (uint64_t (*)(void))(base+UINT64_C(0x8f67540));
                s->stub_500us_ticks=frequency()/2000u;
            }
            live_time_record(s,elapsed);
        }
    }
#if MD_BUILD_FAMILY == 120 && MD_BUILD_STAGE == 1
    live_rate_record(s,&f,rate_before);
#endif
#if MD_DATA_FIRST
    /* the game's own flip, with its own arguments; its result goes back to the game */
    return real_flip(dcb,handle,index,mode,arg);
#else
    return original;
#endif
}

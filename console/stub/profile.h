/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* Numeric profile carried by the initial state image. No game data lives here. */
#ifndef MD_PROFILE_H
#define MD_PROFILE_H
#include <stddef.h>
#include <stdint.h>

#if !defined(MD_BUILD_FAMILY) || (MD_BUILD_FAMILY!=60 && MD_BUILD_FAMILY!=120)
#error "MD_BUILD_FAMILY must be 60 or 120"
#endif
#if MD_BUILD_FAMILY==120 && (!defined(MD_BUILD_STAGE) || (MD_BUILD_STAGE!=1 && MD_BUILD_STAGE!=2))
#error "120 Hz builds require MD_BUILD_STAGE=1 or 2"
#endif

enum { MD_PROFILE_MAGIC=0x3250444d, MD_V2_HEADER=1, MD_SIX_BIT=2,
       MD_EXPERIMENTAL=4, MD_EIGHT_BIT_LEVELS=8, MD_120HZ=16,
       MD_IMAGE_MAX=32*1024*1024 };

typedef struct { uint32_t offset,mask,value; } MdModeWord;
_Static_assert(sizeof(MdModeWord)==12,"mode word size");

typedef struct {
    uint32_t magic;
    uint16_t size,flags;
    uint16_t out_w,out_h;
    uint32_t image_bytes;
    uint64_t video_format;
    uint32_t video_tiling;
    uint32_t out_desc[8];
    uint16_t in_w,in_h;
    uint32_t in_d1_mask,in_d1_value,in_d2_value;
    uint16_t grid_w,grid_h;
    uint32_t scale_x,scale_y,cadence_us;
    uint8_t rate_game,rate_run,format_byte,screen_count;
    uint16_t mode_w,mode_h;
    uint32_t header_static[3];
    uint8_t lead,bits_per_pixel;
    uint16_t reserved;
    uint8_t data_count,mode_count,mode_period,group_limit;
    MdModeWord mode_words[4];
    uint32_t mode_table_reserved;
    uint32_t crc32;
} MdProfile;
_Static_assert(sizeof(MdProfile)==176,"profile layout size");
_Static_assert(offsetof(MdProfile,crc32)==172,"profile CRC span");

static uint32_t md_crc32(const void *data,size_t size)
{
    const uint8_t *p=(const uint8_t *)data;
    uint32_t crc=UINT32_MAX;
    for(size_t i=0;i<size;i++){
        crc^=p[i];
        for(unsigned bit=0;bit<8;bit++)
            crc=(crc>>1)^((crc&1)?UINT32_C(0xedb88320):0);
    }
    return ~crc;
}

/* 20 is a level/descriptor disagreement; it is rejected before allocation. */
static uint8_t md_profile_validate(const MdProfile *p)
{
    if(p->magic!=MD_PROFILE_MAGIC || p->size!=sizeof(*p) ||
       md_crc32(p,offsetof(MdProfile,crc32))!=p->crc32)return 17;
#if MD_BUILD_FAMILY==60
    if(p->reserved!=1 || (p->flags&MD_120HZ))return 24;
    if(p->rate_game!=2 || p->rate_run!=1)return 18;
#else
    if(p->reserved!=(MD_BUILD_STAGE+1) || !(p->flags&MD_120HZ))return 24;
#endif
    int output_ok=(p->out_w==1920&&p->out_h==1080)||
                  (p->out_w==2560&&p->out_h==1440)||
                  (p->out_w==3840&&p->out_h==2160);
    uint32_t columns=(p->flags&MD_SIX_BIT)?3:2;
    uint32_t bpp=(p->flags&MD_SIX_BIT)?6:8;
    if(!output_ok || (p->flags&~31u) ||
#if MD_BUILD_FAMILY==120
       (p->flags&MD_SIX_BIT) ||
       (MD_BUILD_STAGE==1 && p->data_count!=1) ||
       (MD_BUILD_STAGE==2 && (p->data_count<2 || p->data_count>3)) ||
#endif
       ((p->flags&MD_SIX_BIT)&&!(p->flags&MD_V2_HEADER)) ||
#if MD_BUILD_FAMILY==60
       ((p->flags&MD_SIX_BIT) &&
        p->flags!=(MD_V2_HEADER|MD_SIX_BIT) &&
        p->flags!=(MD_V2_HEADER|MD_SIX_BIT|MD_EIGHT_BIT_LEVELS)) ||
#endif
       !p->image_bytes || (p->image_bytes&0xffff) ||
       p->image_bytes>MD_IMAGE_MAX ||
       p->image_bytes<(uint32_t)p->out_w*p->out_h*4u ||
       !p->in_w || !p->in_h || p->in_w>8191 || p->in_h>8191 ||
       p->in_d1_mask!=UINT32_C(0xc0000000) ||
       p->in_d1_value!=((((uint32_t)p->in_w-1u)&3u)<<30) ||
       p->in_d2_value!=((((uint32_t)p->in_w-1u)>>2)|
                          (((uint32_t)p->in_h-1u)<<14)) ||
       !p->grid_w || !p->grid_h || p->grid_w>1920 || p->grid_h>1080 ||
       p->grid_w>p->in_w || p->grid_h>p->in_h ||
       (p->grid_w*columns!=p->out_w &&
        !((p->flags&MD_SIX_BIT) && p->out_w==2560 &&
          p->grid_w*columns==2559)) || p->grid_h*2u!=p->out_h ||
       p->scale_x!=(((uint64_t)p->in_w*65536u+p->grid_w-1u)/p->grid_w) ||
       p->scale_y!=(((uint64_t)p->in_h*65536u+p->grid_h-1u)/p->grid_h) ||
       !p->cadence_us || !p->rate_game || !p->rate_run ||
       p->rate_game==p->rate_run ||
#if MD_BUILD_FAMILY==120
       (p->reserved==2 && (p->rate_game!=4 || p->rate_run!=2)) ||
       (p->reserved==3 && (p->rate_game!=p->data_count+1 || p->rate_run!=1)) ||
#endif
       !p->screen_count ||
#if (defined(M40_DATA_FIRST)&&M40_DATA_FIRST)||(defined(MD_DATA_FIRST)&&MD_DATA_FIRST)
       /* data-first order: the header says "this data belongs to the NEXT game picture" */
       p->bits_per_pixel!=bpp || p->lead!=1 ||
#else
       p->bits_per_pixel!=bpp || p->lead!=2 ||
#endif
       p->data_count<1 || p->data_count>3 ||
       (p->data_count==1 && !(p->flags&MD_120HZ)) ||
#if MD_BUILD_FAMILY==120 && MD_BUILD_STAGE==2
       (p->reserved==3 && (!(p->flags&MD_120HZ) ||
                             (p->group_limit!=1 && p->group_limit!=2) ||
                             p->out_w!=1920 ||
                             p->out_h!=1080 || p->grid_w!=960 ||
                             p->grid_h!=540 || p->in_w!=2560 ||
                             p->in_h!=1440 ||
                             (p->flags&(MD_EIGHT_BIT_LEVELS|MD_SIX_BIT)) ||
                             p->format_byte!=0x18 ||
                             p->screen_count!=2)) ||
       (p->reserved!=3 && p->group_limit) ||
#else
       (p->data_count==3 && (!(p->flags&MD_120HZ) ||
                             (p->group_limit!=1 && p->group_limit!=2) ||
                             p->out_w!=1920 ||
                             p->out_h!=1080 || p->grid_w!=960 ||
                             p->grid_h!=540 || p->in_w!=2560 ||
                             p->in_h!=1440 ||
                             (p->flags&(MD_EIGHT_BIT_LEVELS|MD_SIX_BIT)) ||
                             p->format_byte!=0x18 ||
                             p->screen_count!=2)) ||
       (p->data_count!=3 && p->group_limit) ||
#endif
       p->mode_count>4 || p->mode_table_reserved ||
       ((p->flags&MD_120HZ) ?
         (!p->mode_period || p->mode_period>30 || !((p->flags&MD_V2_HEADER))) :
         (p->mode_count || p->mode_period)) ||
       p->out_desc[0] || (p->out_desc[1]&0xffu) ||
       (p->out_desc[1]&UINT32_C(0xc0000000))!=
           (((uint32_t)p->out_w-1u)&3u)<<30 ||
       p->out_desc[2]!=((((uint32_t)p->out_w-1u)>>2)|
                          (((uint32_t)p->out_h-1u)<<14)) ||
       (p->mode_w==0)!=(p->mode_h==0) ||
       (p->mode_w && (p->mode_w!=p->out_w || p->mode_h!=p->out_h)) ||
       (p->flags&MD_120HZ && !p->mode_count))
        return 18;
    for(unsigned i=0;i<4;i++){
        const MdModeWord *m=&p->mode_words[i];
        if(i<p->mode_count){
            if((m->offset&3u) || m->offset>44 || !m->mask ||
               (m->value&~m->mask) ||
               ((p->flags&MD_120HZ) &&
                (m->offset!=8u || m->mask!=UINT32_MAX ||
                 (m->value!=0xdu && m->value!=0xeu))))return 18;
        }else if(m->offset||m->mask||m->value)return 18;
    }
    uint32_t format=(p->out_desc[1]>>20)&0x1ffu;
    int eight_bit=(p->flags&MD_EIGHT_BIT_LEVELS)!=0;
    if(format!=(eight_bit?60u:54u) ||
       (eight_bit&&!(p->flags&MD_V2_HEADER)))
        return 20;
#if MD_BUILD_FAMILY==60
    if((p->flags&MD_SIX_BIT) &&
       ((eight_bit && (p->format_byte!=0x1c ||
                       p->video_format!=UINT64_C(0x8000000022000000))) ||
        (!eight_bit && (p->format_byte!=0x18 ||
                        p->video_format!=UINT64_C(0x8100070422000000)))))
        return 20;
#endif
    return 0;
}
#endif

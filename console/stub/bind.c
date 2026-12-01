/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* Packet and table binding. Uses the 148-byte dispatch template (dispatch_template.py).
 * Staging memory and the descriptor table must be CPU-writable; the code area is execute-only.
 */
#include <stddef.h>
#include <stdint.h>

enum { MD_BIND_PACKET_BYTES = 148, MD_BIND_TABLE_BYTES = 256 };

static void put32(uint8_t *p, uint32_t v)
{
    p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);
    p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);
}
static void copy32(uint8_t *dst, const uint8_t *src)
{ for(unsigned i=0;i<32;i++)dst[i]=src[i]; }

/* The output words come from the checked profile; only address bits are added. */
int md_set_output(uint8_t table[MD_BIND_TABLE_BYTES], uintptr_t image_va,
                  const MdProfile *profile)
{
    if (!table || !image_va || (image_va & 0xffff) || !profile) return -1;
    uint8_t *p=table+0x40;
    put32(p+0x00,profile->out_desc[0]|(uint32_t)(image_va>>8));
    put32(p+0x04,profile->out_desc[1]|((uint32_t)(image_va>>40)&0xff));
    for(unsigned i=2;i<8;i++)put32(p+4*i,profile->out_desc[i]);
    return 0;
}

/* Relocations from dispatch-template.json. The staged 148-byte packet has
 * zero THREAD dimensions at +132/+136; the profile supplies both. */
int md_bind_dispatch(uint8_t packet[MD_BIND_PACKET_BYTES],
                     uintptr_t shader_va, uintptr_t table_va,
                     const MdProfile *profile)
{
    if (!packet || !shader_va || !table_va || !profile ||
        (shader_va & 0xff) || (table_va & 0xff)) return -1;
    uint64_t pgm=(uint64_t)shader_va>>8;
    put32(packet+48,(uint32_t)pgm);
    put32(packet+52,(uint32_t)(pgm>>32));
    put32(packet+8,(uint32_t)table_va);
    put32(packet+12,(uint32_t)((uint64_t)table_va>>32));
    put32(packet+132,((uint32_t)profile->grid_w+7u)&~7u);
    put32(packet+136,((uint32_t)profile->grid_h+7u)&~7u);
    return 0;
}

static const uint8_t *game_desc(uintptr_t base, uintptr_t root_off)
{
    uintptr_t rt=*(const uintptr_t *)(base+root_off);
    if (!rt) return 0;
    uintptr_t tex=*(const uintptr_t *)(rt+8);
    if (!tex) return 0;
    uintptr_t mem=*(const uintptr_t *)(tex+0x28);
    if (!mem) return 0;
    uintptr_t desc=*(const uintptr_t *)(mem+0x18);
    return desc ? (const uint8_t *)desc : 0;
}

/* Input size words are precomputed in the profile. */
static int input_size_ok(const uint8_t *desc,const MdProfile *profile)
{
    uint32_t d1 = (uint32_t)desc[4] | ((uint32_t)desc[5] << 8) |
                  ((uint32_t)desc[6] << 16) | ((uint32_t)desc[7] << 24);
    uint32_t d2 = (uint32_t)desc[8] | ((uint32_t)desc[9] << 8) |
                  ((uint32_t)desc[10] << 16) | ((uint32_t)desc[11] << 24);
    return (d1 & profile->in_d1_mask) == profile->in_d1_value &&
           d2 == profile->in_d2_value;
}

/* The read-only check proved these game records are shader-bound descriptors.
 * -1 is a missing root/pointer; -2 is an input size mismatch. Both skip
 * only this frame and leave the patch enabled. No table write on either. */
int md_copy_inputs(uint8_t table[MD_BIND_TABLE_BYTES], uintptr_t eboot,
                   const MdProfile *profile)
{
    if (!table || !eboot || !profile) return -1;
    const uint8_t *motion=game_desc(eboot,0xd6fabe0);
    const uint8_t *depth=game_desc(eboot,0xbf1a428);
    if (!motion || !depth) return -1;
    if (!input_size_ok(motion,profile) || !input_size_ok(depth,profile))
        return -2;
    copy32(table+0x00,motion);
    copy32(table+0x20,depth);
    return 0;
}

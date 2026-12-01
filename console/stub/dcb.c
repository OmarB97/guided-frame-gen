/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* Command append, following the game's own command-buffer room/grow sequence
 * at executable+0x43875d8..0x438765a. Packet source bytes live in writable
 * staging memory; the code area is execute-only.
 */
#include <stddef.h>
#include <stdint.h>

enum { MD_PRE_BYTES = 32, MD_DISPATCH_BYTES = 148,
       MD_POST_BYTES = 40, MD_PASS_BYTES = 220 };

static uint64_t dcb_u64(const void *dcb, size_t off)
{
    return *(const uint64_t *)((const uint8_t *)dcb + off);
}
static uint32_t dcb_u32(const void *dcb, size_t off)
{
    return *(const uint32_t *)((const uint8_t *)dcb + off);
}
static void dcb_put_u64(void *dcb, size_t off, uint64_t v)
{
    *(uint64_t *)((uint8_t *)dcb + off) = v;
}

static uint64_t available_dwords(const void *dcb)
{
    uint64_t cur = dcb_u64(dcb, 0x10), end = dcb_u64(dcb, 0x18);
    uint32_t margin = dcb_u32(dcb, 0x30);
    if (end < cur || (cur & 3) || (end & 3)) return 0;
    uint64_t remaining = (end - cur) >> 2;
    return remaining >= margin ? remaining - margin : 0;
}

static int reserve_dwords(void *dcb, uint32_t needed)
{
    if (available_dwords(dcb) >= needed) return 0;
    uint32_t margin = dcb_u32(dcb, 0x30);
    uint64_t request = (uint64_t)margin + needed;
    if (request > UINT32_MAX) return -1;
    void (*grow)(void *, uint64_t, void *) =
        *(void (**)(void *, uint64_t, void *))((uint8_t *)dcb + 0x20);
    if (!grow) return -1;
    grow(dcb, request, (void *)(uintptr_t)dcb_u64(dcb, 0x28));
    return available_dwords(dcb) >= needed ? 0 : -1;
}

static void copy_to_dcb(uint8_t **cursor, const uint8_t *source, size_t count)
{
    for (size_t i = 0; i < count; ++i) (*cursor)[i] = source[i];
    *cursor += count;
}

/* The whole per-frame packet sequence reserves atomically before the first dword is
 * appended. In the no-flip test mode there is no SetFlip; the post packet is the required
 * EVENT_WRITE (8 bytes) + full-range ACQUIRE_MEM (32 bytes). */
int md_append_no_flip(void *dcb, const uint8_t pre[MD_PRE_BYTES],
                         const uint8_t dispatch[MD_DISPATCH_BYTES],
                         const uint8_t post[MD_POST_BYTES])
{
    if (!dcb || !pre || !dispatch || !post) return -1;
    if (reserve_dwords(dcb, MD_PASS_BYTES / 4) != 0) return -1;
    uint8_t *cursor = (uint8_t *)(uintptr_t)dcb_u64(dcb, 0x10);
    copy_to_dcb(&cursor, pre, MD_PRE_BYTES);
    copy_to_dcb(&cursor, dispatch, MD_DISPATCH_BYTES);
    copy_to_dcb(&cursor, post, MD_POST_BYTES);
    dcb_put_u64(dcb, 0x10, (uint64_t)(uintptr_t)cursor);
    return 0;
}

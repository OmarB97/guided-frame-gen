/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* Setup: memory for the data image, the descriptor table and the packer program.
 * The hook binds the game's import table at run time.
 */
#include <stddef.h>
#include <stdint.h>
#include "profile.h"

enum { MD_POOL_SIZE = 64 * 1024,
       MD_ALIGN = 64 * 1024, MD_CODE_OFFSET = 512,
       MD_HEADER_SIZE = 304, MD_CODE_SIZE = 840,
       MD_SCATTER_MAX = MD_IMAGE_MAX / MD_ALIGN,
       MD_SCATTER_TOP = 8 * 1024 * 1024 };

typedef struct {
    int (*reserve_virtual)(void **, size_t, int, size_t);
    uint64_t (*get_direct_size)(void);
    int (*allocate_direct)(int64_t, int64_t, size_t, size_t, int, int64_t *);
    int (*map_direct)(void **, size_t, int, int, int64_t, size_t);
    int (*munmap)(void *, size_t);
    int (*release_direct)(int64_t, size_t);
    int (*mtypeprotect)(void *, size_t, int, int);
    int (*create_shader)(void **, const void *, const void *);
#ifdef MD_FLEX_IMAGE
    void *(*game_malloc)(size_t);
    void (*game_free)(void *);
    int (*mprotect)(const void *, size_t, int);
    int (*virtual_query)(const void *, int, void *, size_t);
#endif
} MdApi;

/* Offsets verified at the game call sites. The final hook passes its
 * measured eboot base; no hard-coded process VA is embedded in this object. */
void md_bind_eboot(MdApi *api, uintptr_t base)
{
    api->reserve_virtual = (int (*)(void **, size_t, int, size_t))(base + 0x8f669e0);
    api->get_direct_size = (uint64_t (*)(void))(base + 0x8f66a00);
    api->allocate_direct = (int (*)(int64_t, int64_t, size_t, size_t, int, int64_t *))(base + 0x8f669f0);
    api->map_direct = (int (*)(void **, size_t, int, int, int64_t, size_t))(base + 0x8f66a10);
    api->munmap = (int (*)(void *, size_t))(base + 0x8f66a20);
    api->release_direct = (int (*)(int64_t, size_t))(base + 0x8f669b0);
    api->mtypeprotect = (int (*)(void *, size_t, int, int))(base + 0x8f679f0);
    api->create_shader = (int (*)(void **, const void *, const void *))(base + 0x8f68ee0);
#ifdef MD_FLEX_IMAGE
    api->game_malloc = (void *(*)(size_t))(base + 0x8f67820);
    api->game_free = (void (*)(void *))(base + 0x8f66cb0);
    api->mprotect = (int (*)(const void *, size_t, int))(base + 0x8f677e0);
    api->virtual_query = (int (*)(const void *, int, void *, size_t))(base + 0x8f67810);
#endif
}

typedef struct {
    void *va, *reservation_va;
    int64_t physical;
    size_t size;
    uint8_t reserved, allocated, mapped;
#ifdef MD_FLEX_IMAGE
    void *raw_va;
    int32_t old_prot;
    uint8_t protection_touched, old_prot_valid;
#endif
} MdPool;

typedef struct {
    MdPool image, table, code;
    void *shader;
    uint8_t status, cleanup_failed, failing_call, diagnostic_pad;
    int32_t raw_rc;
} MdSetup;

typedef struct {
    uint32_t version;
    int32_t available_rc; /* INT32_MIN: no verified import, query not called */
    uint64_t available_addr, available_size;
    int32_t rc[12]; /* indexed by failing-call ID minus one */
    uint8_t last_step, failing_call, query_attempted, reserved_byte;
    uint64_t physical, reserved_va, direct_total;
    int32_t cleanup_rc[9]; /* image/table/code: mapped, reservation, physical */
    uint16_t cleanup_called;
} MdDiag;

/* Appended after the old diagnostic block. Earlier status, setup.image.va
 * and shader/packet offsets stay fixed for the library reader. */
#ifdef MD_FLEX_IMAGE
typedef struct {
    uint64_t raw_va, image_va, before_start, before_end, after_start, after_end;
    uint32_t allocated_size, original_prot, observed_prot, original_flags, observed_flags;
    int32_t malloc_rc, before_query_rc, mprotect_rc, after_query_rc, restore_rc;
    uint8_t restore_attempted, free_called, verified, reserved_byte;
} MdScatter;

typedef struct {
    void *start, *end;
    int64_t offset;
    int32_t prot, mtype;
    uint8_t flags;
    uint8_t opaque_tail[0x27];
} MdVirtualQueryInfo;
_Static_assert(sizeof(MdVirtualQueryInfo)==0x48,"VirtualQuery ABI size");
_Static_assert(offsetof(MdVirtualQueryInfo,prot)==0x18,"VirtualQuery prot offset");
_Static_assert(offsetof(MdVirtualQueryInfo,flags)==0x20,"VirtualQuery flags offset");
#else
typedef struct {
    uint64_t physical, mapped_va;
    uint32_t size, flags; /* bit 0 allocated, bit 1 mapped */
    int32_t unmap_rc, release_rc;
} MdChunk;
typedef struct {
    uint32_t version, count, assembled, last_try_size;
    int32_t last_try_rc, reserve_rc, suffix_unmap_rc;
    uint32_t cleanup_failed;
    MdChunk chunks[MD_SCATTER_MAX];
} MdScatter;
#endif

/* failing_call: image reserve/allocate/map = 1/2/3; table = 4/5/6;
 * mtypeprotect = 7; code reserve/allocate/map = 8/9/10;
 * CreateShader = 11; local descriptor/packet binding = 12. */

int md_set_output(uint8_t table[256], uintptr_t image_va,
                  const MdProfile *profile);
int md_bind_dispatch(uint8_t packet[148], uintptr_t shader_va,
                     uintptr_t table_va,const MdProfile *profile);

static void zero_bytes(void *dst, size_t n)
{
    uint8_t *p = dst;
    for (size_t i = 0; i < n; ++i) p[i] = 0;
}

static void copy_bytes(void *dst, const void *src, size_t n)
{
    uint8_t *d = dst;
    const uint8_t *s = src;
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
}

static void log_rc(MdSetup *s, MdDiag *diag, uint8_t id, int rc)
{
    diag->last_step=id;
    diag->rc[id-1]=rc;
    if (rc != 0) {
        diag->failing_call=id;
        s->failing_call=id;
        s->raw_rc=rc;
    }
}

static int pool_create(MdPool *p, const MdApi *api,
                       MdSetup *s, MdDiag *diag,
                       size_t size, uint8_t first_call)
{
    int rc;
    p->size = size;
    /* The game's allocator uses 0x400090 with its own non-null cursor. This
     * independent pool has no cursor: let the kernel select a free range. */
    diag->last_step=first_call;
    rc = api->reserve_virtual(&p->va, size, 0, MD_ALIGN);
    log_rc(s,diag,first_call,rc);
    if (rc != 0) return 1;
    diag->reserved_va=(uintptr_t)p->va;
    p->reservation_va = p->va;
    p->reserved = 1;
    diag->last_step=first_call+1;
    diag->direct_total=api->get_direct_size();
    rc = api->allocate_direct(0, (int64_t)diag->direct_total, size,
                              MD_ALIGN, 0xb, &p->physical);
    log_rc(s,diag,first_call+1,rc);
    if (rc != 0) return 1;
    diag->physical=(uint64_t)p->physical;
    p->allocated = 1;
    void *mapped = p->reservation_va;
    diag->last_step=first_call+2;
    rc = api->map_direct(&mapped, size, 0xf3, 0x10,
                         p->physical, MD_ALIGN);
    log_rc(s,diag,first_call+2,rc);
    if (rc != 0) return 2;
    p->va = mapped;
    p->mapped = 1;
    if (mapped != p->reservation_va) {
        diag->failing_call=first_call+2;
        s->failing_call=first_call+2; s->raw_rc=0; return 2;
    }
    return 0;
}

#ifdef MD_FLEX_IMAGE
/* A malloc allocation is used only when one VirtualQuery direct mapping covers
 * the whole aligned image and already grants GPU read/write. The alignment
 * margin remains owned by this allocation. No protection change is made. */
static int image_scatter_create(MdPool *p, const MdApi *api,
                                MdSetup *s, MdDiag *diag,
                                MdScatter *sc,size_t image_size)
{
    MdVirtualQueryInfo before;
    uintptr_t aligned;
    const size_t total=image_size+MD_ALIGN;
    p->size=image_size;
    sc->allocated_size=(uint32_t)total;
    diag->last_step=1;
    p->raw_va=api->game_malloc(total);
    sc->raw_va=(uintptr_t)p->raw_va;
    if(!p->raw_va) {
        sc->malloc_rc=-1;
        log_rc(s,diag,1,-1);
        return 1;
    }
    aligned=((uintptr_t)p->raw_va+MD_ALIGN-1)&~((uintptr_t)MD_ALIGN-1);
    if((uintptr_t)p->raw_va+total<(uintptr_t)p->raw_va ||
       aligned<(uintptr_t)p->raw_va ||
       aligned+image_size<aligned ||
       aligned+image_size>(uintptr_t)p->raw_va+total) {
        log_rc(s,diag,1,-2);
        return 1;
    }
    p->va=(void *)aligned;
    sc->image_va=aligned;
    zero_bytes(&before,sizeof(before));
    diag->last_step=2;
    sc->before_query_rc=api->virtual_query(p->va,0,&before,sizeof(before));
    if(sc->before_query_rc) {
        log_rc(s,diag,2,sc->before_query_rc);
        return 2;
    }
    sc->before_start=(uintptr_t)before.start;
    sc->before_end=(uintptr_t)before.end;
    sc->original_prot=(uint32_t)before.prot;
    sc->original_flags=before.flags;
    /* The live query returned flags 0x12 and prot 0xf3 for the game's malloc
     * pool. Require direct memory and both GPU access bits; a CPU-only or
     * flexible mapping must stop before shader creation or dispatch. */
    if(!(before.flags&2u) || (before.prot&0x30)!=0x30 ||
       (uintptr_t)before.start>aligned ||
       (uintptr_t)before.end<aligned+image_size ||
       (uintptr_t)before.end<=(uintptr_t)before.start) {
        log_rc(s,diag,2,-2);
        return 2;
    }
    sc->observed_prot=(uint32_t)before.prot;
    sc->observed_flags=before.flags;
    sc->verified=1;
    return 0;
}

static int image_scatter_destroy(MdPool *p, const MdApi *api,
                                 MdDiag *diag, MdScatter *sc)
{
    (void)diag;
    if(!p->raw_va) return 0;
    api->game_free(p->raw_va);
    sc->free_called=1;
    zero_bytes(p,sizeof(*p));
    return 0;
}
#else
/* Reserve one contiguous VA, then fill its prefix with physically separate
 * type-0xb direct chunks. Only EAGAIN may trigger a smaller-size retry.
 * Return 1 on short allocation, 2 on map failure, 0 only for full backing. */
static int image_scatter_create(MdPool *p, const MdApi *api,
                                MdSetup *s, MdDiag *diag,
                                MdScatter *sc,size_t image_size)
{
    int rc;
    p->size=image_size;
    sc->version=1;
    diag->last_step=1;
    rc=api->reserve_virtual(&p->va,image_size,0,MD_ALIGN);
    sc->reserve_rc=rc;
    log_rc(s,diag,1,rc);
    if(rc) return 1;
    p->reservation_va=p->va;
    p->reserved=1;
    diag->reserved_va=(uintptr_t)p->va;
    diag->direct_total=api->get_direct_size();
    while(sc->assembled<image_size) {
        size_t remaining=image_size-sc->assembled;
        size_t request=MD_SCATTER_TOP;
        while(request>remaining) request>>=1;
        int64_t physical=0;
        for(;;) {
            sc->last_try_size=(uint32_t)request;
            diag->last_step=2;
            rc=api->allocate_direct(0,(int64_t)diag->direct_total,request,
                                    MD_ALIGN,0xb,&physical);
            sc->last_try_rc=rc;
            if(rc==0) break;
            if((uint32_t)rc!=UINT32_C(0x80020023) || request==MD_ALIGN) {
                log_rc(s,diag,2,rc);
                return 1;
            }
            request>>=1;
        }
        if(sc->count>=MD_SCATTER_MAX) {
            /* Impossible with 64 KiB minimum, but never drop an allocation. */
            api->release_direct(physical,request);
            log_rc(s,diag,2,-1);
            return 1;
        }
        MdChunk *c=&sc->chunks[sc->count++];
        c->physical=(uint64_t)physical;
        c->size=(uint32_t)request;
        c->flags=1;
        diag->physical=(uint64_t)physical;
        void *expected=(uint8_t *)p->reservation_va+sc->assembled;
        void *mapped=expected;
        diag->last_step=3;
        rc=api->map_direct(&mapped,request,0xf3,0x10,physical,MD_ALIGN);
        diag->rc[2]=rc;
        if(rc) {
            log_rc(s,diag,3,rc);
            return 2;
        }
        c->mapped_va=(uintptr_t)mapped;
        c->flags|=2;
        if(mapped!=expected) {
            diag->failing_call=3;s->failing_call=3;s->raw_rc=0;
            return 2;
        }
        sc->assembled+=(uint32_t)request;
    }
    /* A full, gap-free prefix is the sole permit for the existing shader. */
    if(sc->assembled!=image_size) return 1;
    diag->rc[1]=0;
    p->mapped=1;
    return 0;
}

static int image_scatter_destroy(MdPool *p, const MdApi *api,
                                 MdDiag *diag, MdScatter *sc)
{
    int failed=0;
    for(uint32_t i=sc->count;i>0;--i) {
        MdChunk *c=&sc->chunks[i-1];
        if(c->flags&2) {
            c->unmap_rc=api->munmap((void *)(uintptr_t)c->mapped_va,c->size);
            if(c->unmap_rc) { failed=1; continue; }
            c->flags&=~2u;
        }
        if(c->flags&1) {
            c->release_rc=api->release_direct((int64_t)c->physical,c->size);
            if(c->release_rc) { failed=1; continue; }
            c->flags&=~1u;
        }
    }
    /* Fixed maps replaced the reservation prefix. A short allocation still
     * has an unmapped reserved suffix; on moved-map failure it is all of it. */
    if(p->reserved && sc->assembled<p->size) {
        void *suffix=(uint8_t *)p->reservation_va+sc->assembled;
        sc->suffix_unmap_rc=api->munmap(suffix,p->size-sc->assembled);
        if(sc->suffix_unmap_rc) failed=1;
        else p->reserved=0;
    }
    sc->cleanup_failed=(uint32_t)failed;
    (void)diag; /* per-chunk cleanup returns remain in sc->chunks */
    if(!failed) zero_bytes(p,sizeof(*p));
    return failed;
}
#endif

static int pool_destroy(MdPool *p, const MdApi *api,
                        MdDiag *diag, unsigned pool_index)
{
    int rc;
    unsigned slot=pool_index*3;
    /* Never release physical pages under a mapping. Keep addresses on a
     * cleanup error so diagnostics and a controlled retry remain possible. */
    if (p->mapped) {
        rc=api->munmap(p->va, p->size);
        diag->cleanup_rc[slot]=rc;
        diag->cleanup_called |= (uint16_t)(1u<<slot);
        if (rc != 0) return 1;
        p->mapped = 0;
        if (p->va == p->reservation_va) p->reserved = 0;
    }
    if (p->reserved) {
        rc=api->munmap(p->reservation_va, p->size);
        diag->cleanup_rc[slot+1]=rc;
        diag->cleanup_called |= (uint16_t)(1u<<(slot+1));
        if (rc != 0) return 1;
        p->reserved = 0;
    }
    if (p->allocated) {
        rc=api->release_direct(p->physical, p->size);
        diag->cleanup_rc[slot+2]=rc;
        diag->cleanup_called |= (uint16_t)(1u<<(slot+2));
        if (rc != 0) return 1;
    }
    zero_bytes(p, sizeof(*p));
    return 0;
}

void md_teardown(MdSetup *s, const MdApi *api, MdDiag *diag,
                    MdScatter *sc)
{
    s->cleanup_failed |= (uint8_t)pool_destroy(&s->code, api, diag, 2);
    s->cleanup_failed |= (uint8_t)pool_destroy(&s->table, api, diag, 1);
    s->cleanup_failed |= (uint8_t)image_scatter_destroy(&s->image, api, diag, sc);
    s->shader = 0;
}

/* Returns the setup status 0..6. Ordinary failures release partial pools.
 * A failed release, or a changed opaque shader output on CreateShader error,
 * sets cleanup_failed and must halt the native test. */
uint8_t md_setup(MdSetup *s, const MdApi *api,
                    const uint8_t header[MD_HEADER_SIZE],
                    const uint8_t code[MD_CODE_SIZE], uint8_t packet[148],
                    MdDiag *diag, MdScatter *sc,const MdProfile *profile)
{
    int rc;
    void *header_va, *code_va;
    zero_bytes(s, sizeof(*s));
    zero_bytes(diag, sizeof(*diag));
    zero_bytes(sc, sizeof(*sc));
    diag->version=1;
    diag->available_rc=INT32_MIN;
    rc = image_scatter_create(&s->image, api, s, diag, sc,
                              profile->image_bytes);
    if (rc) { s->status = (uint8_t)rc; goto failed; }
    rc = pool_create(&s->table, api, s, diag, MD_POOL_SIZE, 4);
    if (rc) { s->status = 3; goto failed; }
    zero_bytes(s->table.va, 256);
    diag->last_step=7;
    rc = api->mtypeprotect(s->table.va, MD_POOL_SIZE, 0xb, 0x12);
    log_rc(s,diag,7,rc);
    if (rc != 0) {
        s->status = 4; goto failed;
    }
    rc = pool_create(&s->code, api, s, diag, MD_POOL_SIZE, 8);
    if (rc) { s->status = 5; goto failed; }
    header_va = s->code.va;
    code_va = (uint8_t *)s->code.va + MD_CODE_OFFSET;
    copy_bytes(header_va, header, MD_HEADER_SIZE);
    copy_bytes(code_va, code, MD_CODE_SIZE);
    /* Complete the deterministic bindings before CreateShader. If a kernel
     * return violates an alignment promise, all pools are still releasable. */
    if (md_set_output((uint8_t *)s->table.va,
                         (uintptr_t)s->image.va,profile) != 0 ||
        md_bind_dispatch(packet, (uintptr_t)code_va,
                             (uintptr_t)s->table.va,profile) != 0) {
        log_rc(s,diag,12,-1); s->status = 0x32;
        goto failed;
    }
    s->shader = header_va; /* game's call site seeds the output slot likewise */
    diag->last_step=11;
    int shader_rc = api->create_shader(&s->shader, header_va, code_va);
    log_rc(s,diag,11,shader_rc);
    if (shader_rc != 0 || !s->shader) {
        if (!s->shader && shader_rc == 0) {
            diag->failing_call=11;
            s->failing_call=11;
        }
        s->status = 6;
        /* A changed non-null output on failure may be a live opaque shader.
         * No verified destroy import exists. Keep only its code/header
         * backing; release the independent data and descriptor pools. */
        if (s->shader && s->shader != header_va) {
            s->cleanup_failed = 1;
            s->cleanup_failed |= (uint8_t)pool_destroy(&s->table, api, diag, 1);
            s->cleanup_failed |= (uint8_t)image_scatter_destroy(&s->image, api, diag, sc);
            return s->status;
        }
        goto failed;
    }
    s->status = 0;
    return 0;
failed:
    md_teardown(s, api, diag, sc);
    return s->status;
}

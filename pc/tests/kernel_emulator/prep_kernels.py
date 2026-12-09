#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 OmarB97
"""Turn the console OpenCL kernels into host C++ for the lane emulator. Only
harness copies are rewritten; every pattern must match exactly as expected."""
import re,sys
from pathlib import Path
src=Path(sys.argv[1]);out=Path(sys.argv[2]);out.mkdir(parents=True,exist_ok=True)
BAR='__asm__ volatile("s_waitcnt lgkmcnt(0)\\n\\ts_barrier\\n\\ts_waitcnt lgkmcnt(0)" ::: "memory");'
def inline(path,seen):
    text=path.read_text()
    def sub(m):
        p=(path.parent/m.group(1)).resolve()
        return inline(p,seen)
    return re.sub(r'#include "([^"]+)"',sub,text)
def must(text,old,new,count=None):
    n=text.count(old)
    assert n and (count is None or n==count),(old,n)
    return text.replace(old,new)
for name in ['slot2_gather.cl','slot2_encode.cl','slot2_packet.cl','slot2_wire.cl','slot2_pick.cl']:
    t=inline(src/name,set())
    if BAR in t:t=t.replace(BAR,'emu::barrier();')
    t=re.sub(r'__attribute__\(\(reqd_work_group_size\(8,8,1\)\)\)','',t)
    t=t.replace('__local uint scratch[64];','static uint scratch[64];')
    t=re.sub(r'\(float2\)\(','HOST_F2(',t);t=re.sub(r'\(uint2\)\(','HOST_U2(',t);t=re.sub(r'\(uint4\)\(','HOST_U4(',t)
    if name=='slot2_pick.cl':
        # The scene build's pieces pass: its three picture reads and its two stores become hooks that are handed the
        # descriptor the program chose, and its powers go through a hook so the harness can also work them out the
        # way the console GPU does (logarithm, multiply, exponent in single precision).
        t=re.sub(r'\(float4\)\(','HOST_F4(',t)
        for fn,kind,hook in (('k_game','uint4','emu_pick_game'),('k_hud','float4','emu_pick_hud'),('k_scene','float4','emu_pick_scene')):
            t,n=re.subn(r'K_INLINE %s %s\(uint8 desc,uint2 xy\) \{.*?\n\}'%(kind,fn),'K_INLINE %s %s(uint8 desc,uint2 xy){return %s(desc,xy);}'%(kind,fn,hook),t,count=1,flags=re.S)
            assert n==1,fn
        assert 'image_load' not in t
        t=must(t,'__asm__ volatile("image_store %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D\\n\\ts_waitcnt_depctr depctr_vm_vsrc(0)"'
               ' :: "v"(value),"v"(xy),"s"(desc):"memory");','emu_pick_put(desc,xy,value);',1)
        t=must(t,'__asm__ volatile("image_store %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D\\n\\ts_waitcnt_vscnt null, 0x0" :: "v"(value),"v"(xy),"s"(desc):"memory");','emu_pick_put(desc,xy,value);',1)
        # Colour form 2's two waits around its permutes: nothing to wait for here.
        t=must(t,'__asm__ volatile("s_waitcnt_vscnt null, 0x0" ::: "memory");','',1)
        t=must(t,'__asm__ volatile("s_waitcnt_vscnt null, 0x0" :: "v"(ar),"v"(ag),"v"(ab),"v"(br),"v"(bg),"v"(bb):"memory");','',1)
        t=must(t,'__builtin_powf(','emu_pick_pow(',3)
        t=must(t,'__atomic_fetch_add(extras+K_TOTAL_WORD,bad,__ATOMIC_RELAXED)','(++emu::st().atomics,__atomic_fetch_add(extras+K_TOTAL_WORD,bad,__ATOMIC_RELAXED))',1)
        t=must(t,'__atomic_fetch_add(extras+K_FRAME_WORD,bad,__ATOMIC_RELAXED)','(++emu::st().atomics,__atomic_fetch_add(extras+K_FRAME_WORD,bad,__ATOMIC_RELAXED))',1)
    if name=='slot2_gather.cl':
        t=re.sub(r'INLINE float2 motion_at\(uint8 desc,uint2 xy\) \{.*?\n\}','INLINE float2 motion_at(uint8 desc,uint2 xy){(void)desc;return emu_motion(xy);}',t,count=1,flags=re.S)
        t=re.sub(r'INLINE float depth_at\(uint8 desc,uint2 xy\) \{.*?\n\}','INLINE float depth_at(uint8 desc,uint2 xy){(void)desc;return emu_depth(xy);}',t,count=1,flags=re.S)
        assert 'image_load' not in t
    if name=='slot2_wire.cl':
        t=must(t,'__asm__ volatile("image_store %0, %1, %2 dmask:0xf dim:SQ_RSRC_IMG_2D" :: "v"(value),"v"(xy),"s"(desc):"memory");','(void)desc;emu_store(xy,value);',1)
    if name=='slot2_encode.cl':
        t,n=re.subn(r'E_INLINE float4 e_hud_texel\(uint8 desc,uint2 xy\) \{.*?\n\}','E_INLINE float4 e_hud_texel(uint8 desc,uint2 xy){(void)desc;return emu_hud(xy);}',t,count=1,flags=re.S)
        assert n==1 and 'image_load' not in t
        t=must(t,'#define E_STORE(p,v) (output[(p)/4u]=(v))','#define E_STORE(p,v) (++emu::st().stores,output[(p)/4u]=(v))',1)
        t=must(t,'#define E_OUT_LOAD(p) output[(p)/4u]','#define E_OUT_LOAD(p) (++emu::st().reloads,output[(p)/4u])',1)
        t=must(t,'#define E_OR(p,v) __atomic_fetch_or(&output[(p)/4u],(v),__ATOMIC_RELAXED)','#define E_OR(p,v) (++emu::st().atomics,__atomic_fetch_or(&output[(p)/4u],(v),__ATOMIC_RELAXED))',1)
    assert '__asm__' not in t,name
    (out/(name.replace('.cl','.cpp'))).write_text('#include "cl_prelude.h"\n'+t)

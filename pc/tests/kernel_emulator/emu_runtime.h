/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#pragma once
// Offline wave64 emulator: one fiber per lane, all on one host thread. Every
// cross-lane operation (ds_bpermute) and barrier is a phase; all 64 lanes must
// reach the same phase sequence or the run fails (non-uniform control flow).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>
extern "C" void emu_switch(void** save,void* load);
extern "C" void emu_trampoline();
namespace emu {
struct Fiber { void* sp=nullptr; std::vector<uint8_t> stack; bool done=false; uint64_t phase=0; };
struct State {
    Fiber lanes[64]; void* sched=nullptr; unsigned current=0; unsigned gx=0,gy=0;
    std::function<void()> body; uint32_t exch[2][64]{}; uint64_t phases=0,switches=0;
    uint64_t atomics=0,stores=0,reloads=0,bpermutes=0,barriers=0;
};
inline State& st(){static State s;return s;}
inline unsigned lane(){return st().current;}
inline void yield(){auto& s=st();++s.lanes[s.current].phase;++s.switches;emu_switch(&s.lanes[s.current].sp,s.sched);}
inline uint32_t bpermute(uint32_t addr,uint32_t v){
    auto& s=st();if(s.current==0)++s.bpermutes;unsigned l=s.current;uint64_t p=s.lanes[l].phase;s.exch[p&1][l]=v;yield();
    // GFX10 wave64: DS permute stays inside each 32-lane half.
    return s.exch[p&1][(l&32u)|((addr>>2)&31u)];
}
inline void barrier(){if(st().current==0)++st().barriers;yield();}
inline void entry(void*){auto& s=st();s.body();s.lanes[s.current].done=true;emu_switch(&s.lanes[s.current].sp,s.sched);std::abort();}
// Run one workgroup of 64 lanes to completion.
inline void group(unsigned gx,unsigned gy,std::function<void()> body){
    auto& s=st();s.gx=gx;s.gy=gy;s.body=std::move(body);
    for(unsigned l=0;l<64;++l){auto& f=s.lanes[l];if(f.stack.empty())f.stack.resize(512*1024);f.done=false;f.phase=0;
        uintptr_t top=(reinterpret_cast<uintptr_t>(f.stack.data())+f.stack.size())&~uintptr_t(15);
        uint64_t* frame=reinterpret_cast<uint64_t*>(top-160);for(int i=0;i<20;++i)frame[i]=0;
        frame[0]=0;frame[1]=reinterpret_cast<uint64_t>(&entry);frame[10]=0;frame[11]=reinterpret_cast<uint64_t>(&emu_trampoline);
        f.sp=frame;}
    for(;;){
        bool anyLive=false;
        for(unsigned l=0;l<64;++l){auto& f=s.lanes[l];if(f.done)continue;s.current=l;++s.switches;emu_switch(&s.sched,f.sp);}
        uint64_t phase=UINT64_MAX;unsigned done=0;
        for(unsigned l=0;l<64;++l){auto& f=s.lanes[l];if(f.done){++done;continue;}anyLive=true;
            if(phase==UINT64_MAX)phase=f.phase;else if(phase!=f.phase){std::fprintf(stderr,"EMU FAIL: lanes at different phases in group %u,%u\n",gx,gy);std::exit(3);}}
        if(!anyLive)break;
        if(done){std::fprintf(stderr,"EMU FAIL: %u lanes returned while others wait at a cross-lane step (group %u,%u)\n",done,gx,gy);std::exit(3);}
        ++s.phases;
    }
}
}

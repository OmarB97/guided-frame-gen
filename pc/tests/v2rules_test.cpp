/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Host test of the format v2 rules (ExtGuideV2.h): the header read under dimming and its "part of the picture" bit, the frame-counter tracker (repeat, stale,
// missing, restart after a gap) and the gate at 60 Hz (a late game frame is shown at once; covered data is not; a single repeat
// does not switch the 120 Hz rules on).
// Build: any C++20 compiler with the patched tree's include directory on the include path. Exit code 0 = pass.
#include <cstdio>
#include <cwchar>
#ifndef _WIN32
#include "receiver_test_crt.h"
#endif
#include "veyra/pipeline/ExtGuideV2.h"
using namespace veyra::extguide;
static int bad=0;
#define CHECK(c) do{if(!(c)){++bad;printf("FAIL line %d: %s\n",__LINE__,#c);}}while(0)
// one 2560x1440 picture whose top row carries a header for counter n, written with the given black and white codes
static std::vector<uint16_t> picture(uint8_t n,uint16_t black,uint16_t white,std::vector<uint16_t>& uv,uint32_t reserved=0){
    const uint32_t W=2560,H=1440;std::vector<uint16_t> y(size_t(W)*H,uint16_t(500<<6));uv.assign(size_t(W)*H/2,uint16_t(512<<6));
    uint8_t b[96]{};const auto put=[&](uint32_t at,uint32_t bits,uint32_t v){for(uint32_t i=0;i<bits;++i)b[at+i]=uint8_t((v>>(bits-1-i))&1);};
    put(0,8,0xD7);put(8,4,2);put(12,4,8);put(16,12,1280);put(28,12,720);put(40,13,2560);put(53,13,1440);put(66,2,2);put(68,4,reserved);
    uint8_t c=0;for(uint32_t i=0;i<72;++i){c^=uint8_t(b[i]<<7);c=(c&0x80)?uint8_t((c<<1)^0x07):uint8_t(c<<1);}
    put(72,8,c);put(80,8,n);put(88,8,uint8_t(~n));
    for(uint32_t i=0;i<96;++i)y[i]=uint16_t((b[i]?white:black)<<6);
    return y;
}
int main(){
    std::vector<uint16_t> uv;
    {auto y=picture(0x41,64,942,uv);const P010View v{reinterpret_cast<const uint8_t*>(y.data()),2560*2,reinterpret_cast<const uint8_t*>(uv.data()),2560*2,2560,1440};
     const HeaderV2 h=parseHeaderV2(v);CHECK(h.ok&&!h.dim&&h.counter==0x41&&h.gridW==1280&&h.lead==2);}
    {auto y=picture(0x42,83,488,uv);const P010View v{reinterpret_cast<const uint8_t*>(y.data()),2560*2,reinterpret_cast<const uint8_t*>(uv.data()),2560*2,2560,1440};
     const HeaderV2 h=parseHeaderV2(v);CHECK(h.ok&&h.dim&&h.counter==0x42);}                       // as measured under the PS control centre
    {auto y=picture(0x43,300,360,uv);const P010View v{reinterpret_cast<const uint8_t*>(y.data()),2560*2,reinterpret_cast<const uint8_t*>(uv.data()),2560*2,2560,1440};
     CHECK(!parseHeaderV2(v).ok);}                                                                // too little contrast: not a header
    {auto y=picture(0x44,64,942,uv,1);const P010View v{reinterpret_cast<const uint8_t*>(y.data()),2560*2,reinterpret_cast<const uint8_t*>(uv.data()),2560*2,2560,1440};
     const HeaderV2 h=parseHeaderV2(v);CHECK(h.ok&&h.part&&!h.dim&&h.counter==0x44);}             // a test build's "part of the picture" bit
    CounterTrack t;const int64_t s=10000000;                                                      // one second
    CHECK(t.onData(10,1*s));CHECK(t.onData(11,2*s));CHECK(!t.onData(11,2*s));CHECK(t.repeats()==1);
    CHECK(!t.onData(10,2*s));CHECK(t.stale()==1&&t.lost()==0);                                    // one step back: stale, not 254 missing
    CHECK(t.onData(13,3*s));CHECK(t.lost()==1);                                                   // 12 was never shown
    CHECK(t.onData(200,9*s));CHECK(t.lost()==1);                                                  // six seconds without a header: count starts again
    CHECK(t.onData(255,9*s+1)==true);CHECK(t.lost()==55);CHECK(t.onData(0,9*s+2));CHECK(t.lost()==55);   // wrap is not a loss
    V2Gate g;int64_t now=100*s;uint64_t slot=1000;const int64_t tick=166833;
    // 60 Hz, format v2: picture, data, picture, data ...; the decider (not modelled) would drop the data slot
    for(int k=0;k<20;++k){CHECK(!g.isData(now,slot,false,false,false,0.10,90));now+=tick;++slot;CHECK(g.isData(now,slot,true,false,true,1.0,240));now+=tick;++slot;}
    // a late game frame: the data picture repeats (header, repeat), the next picture falls on the data slot and the decider says drop
    CHECK(!g.isData(now,slot,false,false,false,0.10,90));now+=tick;++slot;CHECK(g.isData(now,slot,true,false,true,1.0,240));now+=tick;++slot;
    CHECK(g.isData(now,slot,true,true,true,1.0,240));now+=tick;++slot;                            // the repeat
    CHECK(!g.multi(now));                                                                         // one repeat is not a 120 Hz stream
    CHECK(!g.isData(now,slot,false,false,true,0.10,90));CHECK(g.lateShown==1);now+=tick;++slot;   // the late picture is SHOWN
    CHECK(g.isData(now,slot,false,false,true,0.55,190));now+=tick;++slot;                         // covered-looking frame on the data slot: still dropped
    // 120 Hz: every data picture comes three times; after two such pictures the 120 Hz rules are on
    {V2Gate m;int64_t t=500*s;uint64_t sl=0;for(int k=0;k<3;++k){m.isData(t,sl++,false,false,false,0.1,90);t+=tick/2;m.isData(t,sl++,true,false,true,1.0,240);t+=tick/2;m.isData(t,sl++,true,true,true,1.0,240);t+=tick/2;m.isData(t,sl++,true,true,true,1.0,240);t+=tick/2;if(k==1)CHECK(!m.multi(t));}
     CHECK(m.multi(t));}
    // long after the last header the decider rules alone
    now+=20*s;CHECK(g.isData(now,slot,false,false,true,0.10,90));CHECK(!g.isData(now,slot+1,false,false,false,0.10,90));
    printf("v2 rules test: %s\n",bad?"FAIL":"PASS");return bad?1:0;
}

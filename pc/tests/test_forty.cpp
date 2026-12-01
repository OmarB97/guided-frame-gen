/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#include <cassert>
#include <cstdio>
#include "veyra/pipeline/ExtGuide40.h"
using namespace veyra::extguide;
static void header(std::vector<uint16_t>& y,unsigned counter){
    std::vector<unsigned> bits;
    const auto add=[&](unsigned v,unsigned n){for(unsigned i=0;i<n;++i)bits.push_back((v>>(n-i-1))&1u);};
    add(0xd7,8);add(4,4);add(8,4);add(960,12);add(540,12);add(2560,13);add(1440,13);add(2,2);add(13,4);add(counter,8);add(2,2);add(2,2);add(0,4);
    unsigned crc=0;for(auto bit:bits){crc^=bit<<7;crc=((crc<<1)^((crc&128)?7:0))&255;}add(crc,8);assert(bits.size()==96);
    for(unsigned i=0;i<96;++i)y[i]=uint16_t((64+bits[i]*765)<<6);
    for(unsigned i=0;i<256;++i)y[96+i]=uint16_t((64+3*i)<<6);
}
int main(){
    FortyGate gate;
    for(unsigned i=0;i<600;++i){unsigned part=i%3;assert(gate.drop(i,uint8_t(part),uint8_t(i/3),false)==(part!=0));}
    assert(gate.active(599));assert(!gate.drop(1000,0,0,false));assert(!gate.active(1000));
    gate.reset();gate.drop(1,1,1,false);gate.drop(2,2,2,false);assert(!gate.active(2));
    gate.reset();gate.drop(1,1,1,false);gate.drop(2,2,1,false);
    for(unsigned i=3;i<30;++i)assert(!gate.drop(i,0,0,false));
    assert(!gate.drop(40,0,0,false)&&!gate.active(40));
    // Reproduce real/base/detail/detail/real groups and irregular render gaps.
    // The old modulo-three fallback dropped genuine non-data pictures here.
    gate.reset();unsigned slot=0;
    for(unsigned group=0;group<256;++group){
        assert(!gate.drop(slot++,0,0,false));
        assert(gate.drop(slot++,1,uint8_t(group),false));
        assert(gate.drop(slot++,2,uint8_t(group),false));
        for(unsigned repeat=0;repeat<group%3;++repeat)assert(gate.drop(slot++,2,uint8_t(group),false));
        assert(!gate.drop(slot++,0,0,false));
    }
    assert(gate.drop(slot++,0,0,true)); // covered data signature is still hidden
    std::vector<second::Tile> tiles(second::kTiles);
    for(unsigned i=0;i<tiles.size();++i){auto& t=tiles[i];t.id=uint16_t(i);unsigned n=i/120==67?128:256;t.detail[0].resize(n);t.detail[1].resize(n);t.detail[2].resize(n*3/4);}
    auto words=std::make_shared<std::vector<uint32_t>>(960*540,0x12345678u);
    second::FrameInfo info{42,false,second::baseFingerprint(*words),true};auto bytes=second::encodeFrame(tiles,info);assert(bytes);
    std::vector<uint16_t> y(1920*1080,uint16_t(64<<6));
    header(y,42);for(unsigned i=0;i<bytes->size();++i)y[352+i]=uint16_t((64+3*(*bytes)[i])<<6);
    P010View view{reinterpret_cast<const uint8_t*>(y.data()),1920*2,nullptr,0,1920,1080};
    LevelCal cal;for(unsigned i=0;i<4;++i)cal.add(view);assert(cal.valid());
    auto h=parsePackedHeader40(view);assert(h.ok&&!h.dim&&h.counter==42);
    FortyReader reader;auto g=std::make_shared<Guidance>();g->baseWords=words;
    reader.onBase(g,42,1);auto first=reader.onDetail(view,h,cal,2);assert(first&&first->secondSlot&&first->secondSlot->packet==*bytes);
    assert(reader.result()==DetailResult::Accepted);
    auto repeated=reader.onDetail(view,h,cal,3);assert(repeated==first&&reader.result()==DetailResult::Repeat);
    repeated=reader.onDetail(view,h,cal,4);assert(repeated==first);
    // A held detail refresh must still identify the following real picture.
    gate.reset();assert(gate.drop(1,1,42,false));assert(gate.drop(2,2,42,false));
    assert(gate.drop(3,2,42,false));assert(!gate.drop(4,3,43,false));
    auto saved=y[352+bytes->size()-1];y[352+bytes->size()-1]=uint16_t(64<<6);
    if(saved==y[352+bytes->size()-1])y[352+bytes->size()-1]=uint16_t(829<<6);
    assert(!reader.onDetail(view,h,cal,5)&&reader.result()==DetailResult::NoBase);y[352+bytes->size()-1]=saved;
    assert(!reader.onDetail(view,h,cal,6)); // a failed repeat cannot bridge a gap
    reader.reset();assert(!reader.onDetail(view,h,cal,7)&&reader.result()==DetailResult::NoBase);
    reader.onBase(g,42,1);first=reader.onDetail(view,h,cal,2);assert(first);
    reader.onBase(g,42,3);assert(!reader.onDetail(view,h,cal,4)&&reader.result()==DetailResult::Frame); // the same frame again is not a new one
    reader.reset();reader.onBase(g,42,5);assert(!reader.onDetail(view,h,cal,7)&&reader.result()==DetailResult::Adjacency);
    reader.reset();auto wrong=std::make_shared<Guidance>();auto changed=std::make_shared<std::vector<uint32_t>>(*words);(*changed)[1]^=1;wrong->baseWords=changed;
    reader.onBase(wrong,42,8);assert(!reader.onDetail(view,h,cal,9)&&reader.result()==DetailResult::Fingerprint);
    assert(first->secondSlot->packet==*bytes); // prior published packet is immutable
    // Every other first failing check is named, and none of them accepts.
    const auto wire=[&](unsigned i,uint8_t b){y[352+i]=uint16_t((64+3*b)<<6);};
    reader.reset();reader.onBase(g,40,10);assert(!reader.onDetail(view,h,cal,11)&&reader.result()==DetailResult::Counter); // base header names another frame
    reader.reset();reader.onBase(g,42,12);for(unsigned i=0;i<4;++i)wire(32+i,uint8_t((second::kFrameCapacity+1)>>(8*i)));
    assert(!reader.onDetail(view,h,cal,13)&&reader.result()==DetailResult::Oversize);
    for(unsigned i=0;i<4;++i)wire(32+i,uint8_t(100u>>(8*i)));
    reader.onBase(g,42,14);assert(!reader.onDetail(view,h,cal,15)&&reader.result()==DetailResult::Damaged);
    for(unsigned i=0;i<4;++i)wire(32+i,(*bytes)[32+i]);
    wire(70,uint8_t((*bytes)[70]^1u));reader.onBase(g,42,16);assert(!reader.onDetail(view,h,cal,17)&&reader.result()==DetailResult::Damaged); // directory byte
    wire(70,(*bytes)[70]);
    wire(41,uint8_t((*bytes)[41]^1u));reader.onBase(g,42,18);assert(!reader.onDetail(view,h,cal,19)&&reader.result()==DetailResult::Damaged); // a damaged fingerprint field is damage, not a base mismatch
    wire(41,(*bytes)[41]);
    wire(8,43);reader.onBase(g,42,20);assert(!reader.onDetail(view,h,cal,21)&&reader.result()==DetailResult::Frame);wire(8,42);
    reader.onBase(g,42,22);assert(reader.onDetail(view,h,cal,23)&&reader.result()==DetailResult::Accepted);
    LevelCal cold;reader.onBase(g,42,24);assert(!reader.onDetail(view,h,cold,25)&&reader.result()==DetailResult::NotReady);
    y[88]=uint16_t(((y[88]>>6)>447?64:829)<<6);assert(!parsePackedHeader40(view).ok);
    std::puts("PASS: three-slot beat, drop/re-anchor/expiry, calibrated wire, immutable association, counter repeats, wrong-base rejection and a named result for every detail");
}

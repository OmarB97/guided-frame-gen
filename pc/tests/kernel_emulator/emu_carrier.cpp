/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// Feed the real 60 Hz pick kernel a full-resolution image. Check every store
// against the independent 64-bit colour reference used by the original emulator.
#define emu_pick_put legacy_store
#include "emu_pick.cpp"
#undef emu_pick_put
#include <cassert>
static constexpr unsigned width=GFG_GROUP==4?2560:1920,height=GFG_GROUP==4?1440:1080;
static std::vector<uint32_t> carrier(width*height);
void emu_pick_put(uint8 desc,uint2 xy,uint4 v){
    assert(xy.x<width&&xy.y<height&&v.x<=1023&&v.y<=1023&&v.z<=1023&&!v.w);
    const bool isA=xy.x<1920&&xy.y<1080;
    assert(desc[0]==TAG+(isA?3:1));
    auto& pixel=carrier[xy.x+width*xy.y];
    assert(pixel==0xffffffffu);
    pixel=v.x|(v.y<<10)|(v.z<<20);
}
int main(){
    std::mt19937 gen(0x5123);
    gGame.resize(3840*2160);for(auto& p:gGame)p=gen()&0x3fffffffu;
    for(unsigned a:{0u,1u,3u,2u}){
        std::fill(carrier.begin(),carrier.end(),0xffffffffu);
        alignas(32) uint32_t table[48]{},extras[32]{},header[16]{};
        for(unsigned i:{0u,1u,3u,4u,5u})table[8*i]=TAG+i;
        std::array<unsigned,4> weights{};weights[3-a]=16;
        table[16]=packed(weights);table[17]=3;table[18]=FRAME;extras[2]=15;
        const auto first=mixRef(gGame,turned(weights),true),second=mixRef(gGame,weights,true);
        for(unsigned y=0;y<135;++y)for(unsigned x=0;x<240;++x)
            emu::group(x,y,[&]{pick_scene(reinterpret_cast<const uint8*>(table),extras,header);});
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
            const unsigned col=x<1920?x:x-1920+640*(y/480);
            const unsigned row=x<1920?y-960:y%480+480;
            const unsigned want=x<1920&&y<1080?first[y*1920+x]:second.at(row*1920+col);
            assert(carrier[y*width+x]==want);
        }
        assert(!extras[30]&&!extras[31]);
    }
    std::printf("PASS %ux%u carrier: four phases, %u stores, all RGB codes exact, no gaps or overlapping writes\n",width,height,4*width*height);
}

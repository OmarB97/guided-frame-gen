/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// What HUD records of H bytes take from the fine layer of real game frames (docs/data-format.md, "What gives way when it doesn't fit").
//   clang++ -std=c++20 -O2 -I ../reference/include hud_room.cpp -o hud_room
//   ./hud_room H [H ...] NAME.base [NAME.base ...]       pairs cut from captures by egs5_pairs.py
// Each pair is written as one EGS5 packet by the reference codec, with the room made smaller by H bytes. Per pair:
// coarse and fine layer in bytes, tiles with a fine record, outline tiles, fine records left out without HUD, and
// for every H: fine records left out, outline tiles among them, fine bytes left out.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include "veyra/pipeline/ExtGuideSecondSlot.h"
using namespace veyra::extguide::second;
static Bytes readFile(const std::string& p){std::ifstream in(p,std::ios::binary);if(!in){std::printf("cannot read %s\n",p.c_str());std::exit(1);}return Bytes((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());}
int main(int argc,char**argv){
    std::vector<unsigned> huds;int first=1;
    for(;first<argc&&argv[first][0]>='0'&&argv[first][0]<='9';++first)huds.push_back(unsigned(std::atoi(argv[first])));
    for(int a=first;a<argc;++a){
        std::string name=argv[a];if(!name.ends_with(".base"))continue;name.resize(name.size()-5);
        const Bytes bb=readFile(name+".base"),detail=readFile(name+".detail");
        std::vector<uint32_t> base(kBaseWords);for(unsigned i=0;i<kBaseWords;++i)base[i]=get32(bb,i*4);
        uint64_t frame=0;for(unsigned i=0;i<8;++i)frame|=uint64_t(detail[8+i])<<(i*8);
        const auto old=decodeFrame(detail,{frame,false,baseFingerprint(base),true});if(!old){std::printf("%s: packet not read\n",name.c_str());continue;}
        std::vector<Tile> tiles(kTiles);unsigned fineTiles=0;
        for(unsigned i=0;i<kTiles;++i){const unsigned n=tileCells(i)*4;tiles[i].id=uint16_t(i);tiles[i].detail[0].assign(n,0);tiles[i].detail[1].assign(n,0);tiles[i].detail[2].assign(n*3/4,0);
            if(old->tiles[i]){bool zero=true;for(auto&ch:old->tiles[i]->detail)for(auto v:ch)zero=zero&&v==0;if(!zero){tiles[i]=*old->tiles[i];}}}
        const auto fit=encodeFrame5(base,tiles,frame);
        const unsigned dir=kFrameHeader+4*(kTiles+1);
        if(!fit){std::printf("%s: no packet\n",name.c_str());continue;}
        uint64_t coarse=0;for(unsigned i=0;i<kTiles;++i)coarse+=unsigned(fit->packet[get32(fit->packet,kFrameHeader+4*i)+1])*4u;
        const uint64_t fine=fit->wanted-dir-coarse;fineTiles=fit->present+fit->omitted;
        unsigned edges=0;for(unsigned i=0;i<kTiles;++i)edges+=fit->priority[i]>=128;
        std::printf("%s coarse %llu fine %llu tiles %u edge %u wanted %llu left0 %u",name.substr(name.find_last_of('/')+1).c_str(),(unsigned long long)coarse,(unsigned long long)fine,fineTiles,edges,(unsigned long long)fit->wanted,fit->omitted);
        for(unsigned h:huds){
            const auto cut=encodeFrame5(base,tiles,frame,kFrameCapacity-h);
            if(!cut){std::printf(" | H %u none",h);continue;}
            uint64_t kept=cut->packet.size()-dir-coarse;
            std::printf(" | H %u out %u edge %u bytes %llu",h,cut->omitted,cut->omittedEdge,(unsigned long long)(fine-kept));
        }
        std::printf("\n");
    }
}

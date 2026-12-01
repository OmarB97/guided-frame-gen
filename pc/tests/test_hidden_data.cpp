/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// A data picture never reaches the screen, with the data in use or not. The capture reads every readable sample's
// header (dataHeaderKind) and the program drops every sample that has one, also with extguide.ini enable=0, where
// none of the data is used. This replays a recorded 40 fps data-first stream with the data off and counts what
// would be shown.
//   test_hidden_data <headers file> <trace>     headers: one text line per capture sample with the first 96 pixels of
//                                               row 0 as three hex digits each (10-bit codes). A data picture's line
//                                               holds its header as captured; a game picture's line holds only what
//                                               the header reader makes of it, black or white per pixel.
//                                               trace: the same capture's trace (part 1 base, 2 detail, 0 other)
//   test_hidden_data --raw <folder> [<trace>]   the raw 1920x1080 P010 samples themselves (N.raw, as dump=N writes them);
//                                               also checks that no shown sample looks like data
//   test_hidden_data --write-headers <folder> <out>   make the headers file from a raw folder
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "veyra/pipeline/ExtGuide40.h"
using namespace veyra::extguide;
namespace fs=std::filesystem;
static constexpr uint32_t W=1920,H=1080;
static constexpr size_t kRawBytes=size_t(W)*H*3;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static std::vector<fs::path> rawFiles(const char* folder){
    std::vector<std::pair<uint64_t,fs::path>> files;
    for(auto& f:fs::directory_iterator(folder))if(f.path().extension()==".raw")files.emplace_back(std::stoull(f.path().stem().string()),f.path());
    std::sort(files.begin(),files.end());
    std::vector<fs::path> out;for(auto& f:files)out.push_back(f.second);return out;
}
static bool readRaw(const fs::path& path,std::vector<uint8_t>& raw){
    raw.resize(kRawBytes);std::ifstream f(path,std::ios::binary);f.read(reinterpret_cast<char*>(raw.data()),std::streamsize(raw.size()));
    return size_t(f.gcount())==raw.size();
}
static std::vector<int> traceParts(const char* path){
    std::vector<int> parts;std::ifstream in(path);std::string line;
    while(std::getline(in,line)){if(line.empty()||line[0]=='#')continue;std::istringstream s(line);uint64_t sample=0;int part=-1;s>>sample>>part;
        if(sample!=parts.size())return {};parts.push_back(part);}
    return parts;
}
int main(int argc,char** argv){
    if(argc>=4&&!std::strcmp(argv[1],"--write-headers")){
        std::ofstream out(argv[3]);std::vector<uint8_t> raw;unsigned n=0;
        for(auto& p:rawFiles(argv[2])){if(!readRaw(p,raw)){std::printf("short file %s\n",p.string().c_str());return 2;}
            const P010View v{raw.data(),size_t(W)*2,raw.data()+size_t(W)*H*2,size_t(W)*2,W,H};
            uint16_t code[kV2HeaderPixels],lo=1023,hi=0;
            for(uint32_t x=0;x<kV2HeaderPixels;++x){code[x]=uint16_t(v.Y(x,0)&1023);lo=std::min(lo,code[x]);hi=std::max(hi,code[x]);}
            // A game picture keeps no pixel values: only black or white, split where both header readers split.
            if(!dataHeaderKind(v)){const uint16_t split=hi-lo>=120?uint16_t((lo+hi+1)/2):uint16_t(502);for(auto& c:code)c=c>=split?940:64;}
            char text[4];for(auto c:code){std::snprintf(text,sizeof text,"%03x",unsigned(c));out<<text;}
            out<<'\n';++n;}
        std::printf("%u samples written\n",n);return out.good()?0:2;
    }
    const bool rawMode=argc>=3&&!std::strcmp(argv[1],"--raw");
    if(!rawMode&&argc!=3){std::fprintf(stderr,"usage: test_hidden_data <headers> <trace> | --raw <folder> [<trace>]\n");return 2;}
    const char* tracePath=rawMode?(argc>=4?argv[3]:nullptr):argv[2];
    const std::vector<int> parts=tracePath?traceParts(tracePath):std::vector<int>{};
    if(tracePath)CHECK(!parts.empty());

    // Samples, one P010 picture each (only row 0's header pixels when replaying the headers file; the rest black).
    std::vector<std::vector<uint8_t>> rows;std::vector<fs::path> files;
    if(rawMode)files=rawFiles(argv[2]);
    else{std::ifstream in(argv[1]);std::string line;
        while(std::getline(in,line)){
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            if(line.empty()||line[0]=='#')continue;
            CHECK(line.size()==kV2HeaderPixels*3);
            std::vector<uint8_t> row(size_t(W)*2);for(uint32_t x=0;x<W;++x){const uint16_t black=64<<6;std::memcpy(row.data()+x*2,&black,2);}
            for(uint32_t x=0;x<kV2HeaderPixels;++x){const uint16_t word=uint16_t(std::stoul(line.substr(x*3,3),nullptr,16)<<6);std::memcpy(row.data()+x*2,&word,2);}
            rows.push_back(std::move(row));}}
    const size_t count=rawMode?files.size():rows.size();
    CHECK(count>0);
    if(tracePath)CHECK(parts.size()==count);

    // The data is off (enable=0): the capture does nothing but read the header, the program drops what has one.
    enabledFlag().store(false);
    unsigned shown=0,dropped=0,bases=0,details=0,shownLookingData=0,droppedNotLookingData=0,disagree=0;
    std::vector<uint8_t> raw;
    for(size_t i=0;i<count;++i){
        P010View v;
        if(rawMode){CHECK(readRaw(files[i],raw));v={raw.data(),size_t(W)*2,raw.data()+size_t(W)*H*2,size_t(W)*2,W,H};}
        else v={rows[i].data(),size_t(W)*2,nullptr,0,W,H};
        const uint8_t kind=dataHeaderKind(v);
        if(kind){++dropped;if(kind==1)++bases;else ++details;}else ++shown;
        if(tracePath&&int(kind)!=parts[i]){++disagree;std::printf("sample %zu: header %u, trace part %d\n",i,kind,parts[i]);}
        if(rawMode){const Feat f=features(v);
            if(!kind&&(f.data()||f.like())){++shownLookingData;std::printf("sample %zu shown but looks like data: gf=%.3f sd=%.1f\n",i,f.gf,f.sd);}
            if(kind&&!(f.data()||f.like()))++droppedNotLookingData;}
    }
    std::printf("enable=0: %zu samples, %u data pictures dropped (%u base, %u detail), %u shown, %u shown that look like data, %u header/trace disagreements",
        count,dropped,bases,details,shown,shownLookingData,disagree);
    if(rawMode)std::printf(", %u dropped that do not look like data",droppedNotLookingData);
    std::printf("\n");
    CHECK(dropped>0);
    CHECK(disagree==0);
    CHECK(shownLookingData==0);
    if(tracePath){unsigned data=0;for(int p:parts)if(p==1||p==2)++data;CHECK(dropped==data);CHECK(shown==count-data);}
    std::printf("PASS: no data picture shown with the data off\n");
    return 0;
}

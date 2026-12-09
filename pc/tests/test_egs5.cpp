/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// EGS5 round trip. Without arguments: generated data only. With files cut from a capture by egs5_pairs.py
// (NAME.base NAME.detail, any number of pairs): for each pair the real base words and the real detail packet
// go into an EGS5 packet and come back, the base words bit for bit and the fine layer unchanged; then the same
// with the room forced too small, where only fine records may be left out.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <string>
#include "veyra/pipeline/ExtGuideSecondSlot.h"
using namespace veyra::extguide::second;
#define CHECK(x) do{if(!(x)){std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);std::exit(1);}}while(0)
static Bytes readFile(const std::string& path) {
    std::ifstream in(path,std::ios::binary);if(!in){std::printf("FAIL cannot read %s\n",path.c_str());std::exit(1);}
    return Bytes((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
}
static std::vector<Tile> zeroTiles() {
    std::vector<Tile> tiles(kTiles);
    for(unsigned i=0;i<kTiles;++i){
        const unsigned n=tileCells(i)*4;tiles[i].id=uint16_t(i);
        tiles[i].detail[0].assign(n,0);tiles[i].detail[1].assign(n,0);tiles[i].detail[2].assign(n*3/4,0);
    }
    return tiles;
}
static bool sameTile(const Tile& a,const Tile& b) { return a.id==b.id&&a.stepPower==b.stepPower&&a.detail==b.detail&&!a.ui&&!b.ui; }
static uint64_t coarseTotal(std::span<const uint8_t> packet) {
    uint64_t n=0;for(unsigned i=0;i<kTiles;++i)n+=unsigned(packet[get32(packet,kFrameHeader+4*i)+1])*4u;return n;
}
// What every EGS5 packet must give back, whatever was left out.
static DecodedFrame5 roundTrip(const FitFrame& fit,std::span<const uint32_t> base,std::span<const Tile> tiles,uint64_t frame) {
    const auto decoded=decodeFrame5(fit.packet);CHECK(decoded);
    CHECK(decoded->sourceFrame==frame&&decoded->baseOk&&!decoded->rejectedCoarse&&!decoded->rejectedFine);
    CHECK(decoded->base.size()==base.size()&&!std::memcmp(decoded->base.data(),base.data(),base.size()*4));
    CHECK(decoded->fingerprint==baseFingerprint(base));
    CHECK(decoded->present==fit.present&&decoded->leftOut==fit.omitted);
    for(unsigned i=0;i<kTiles;++i){
        bool refined=false;for(const auto& ch:tiles[i].detail)for(auto v:ch)refined=refined||v!=0;
        CHECK(decoded->coarseOk[i]&&bool(decoded->fine[i])==bool(fit.kept[i])&&bool(decoded->fineLeftOut[i])==(refined&&!fit.kept[i]));
        if(fit.kept[i])CHECK(sameTile(*decoded->fine[i],tiles[i]));
        // Left out means lowest priority first: nothing below the cut is kept, nothing at or above it is left out.
        if(refined)CHECK(bool(fit.kept[i])==(fit.priority[i]>=fit.threshold));
    }
    return *decoded;
}
static void generated() {
    std::mt19937 rng(0x455335);
    // The 12-bit codes keep their order as signed integers; both zeros are told apart.
    CHECK(coarseSigned(0)==0&&coarseSigned(0x800)==-1&&coarseSigned(0x7ff)==2047&&coarseSigned(0xfff)==-2048);
    for(uint32_t c=0;c<4096;++c)CHECK(coarseCode(coarseSigned(c))==c);
    CHECK(medianPredict(5,9,3)==9&&medianPredict(5,9,11)==5&&medianPredict(5,9,7)==7);
    // One coarse record: flat, smooth, noise, extremes; both tile sizes.
    for(unsigned tile:{0u,1234u,kTiles-1})for(unsigned kind=0;kind<6;++kind){
        const unsigned cells=tileCells(tile);std::vector<uint32_t> words(cells);
        for(unsigned c=0;c<cells;++c)
            words[c]=kind==0?0x12345678u:kind==1?((0x400u+c)<<20)|((0xc00u+(c>>3))<<8)|(40u+(c&7u)):
                     kind==2?uint32_t(rng()):kind==3?((c&1u)?0xffffffffu:0u):kind==4?((c&1u)?0x7ff7ff00u:0xffffffffu):0x80080000u;
        for(bool hasFine:{false,true}){
            const auto record=encodeCoarse(words,tile,77,hasFine);CHECK(record&&record->size()%4==0&&record->size()<=680);
            const auto decoded=decodeCoarse(*record,77,tile);
            CHECK(decoded&&decoded->cells==cells&&decoded->bytes==record->size()&&decoded->hasFine==hasFine);
            CHECK(!std::memcmp(decoded->words.data(),words.data(),cells*4));
            if(kind==0||kind==5)CHECK(record->size()==kCoarseHeader);
            CHECK(!decodeCoarse(*record,78,tile)&&!decodeCoarse(*record,77,tile==0?1:tile-1));
            for(size_t byte=0;byte<record->size();++byte)for(unsigned bit=0;bit<8;++bit){
                auto bad=*record;bad[byte]^=uint8_t(1u<<bit);CHECK(!decodeCoarse(bad,77,tile));
            }
            for(size_t n=0;n<record->size();++n)CHECK(!decodeCoarse(std::span(*record).first(n),77,tile));
            // Bytes after the record (the fine record) are not the coarse record's business.
            auto longer=*record;longer.resize(longer.size()+33,0xa5);CHECK(decodeCoarse(longer,77,tile));
        }
    }
    CHECK(!encodeCoarse(std::vector<uint32_t>(64),kTiles-1,1,false)&&!encodeCoarse(std::vector<uint32_t>(32),0,1,false));
    // Header, version 5.
    for(unsigned counter=0;counter<256;++counter)for(unsigned mode=0;mode<4;++mode){
        const HeaderV5 h{uint8_t(counter),uint8_t(mode)};const auto bits=encodeHeaderV5(h);
        const auto back=decodeHeaderV5(bits);CHECK(back&&*back==h);
        for(unsigned i=0;i<96;++i){auto bad=bits;bad[i]^=1;CHECK(!decodeHeaderV5(bad));}
    }
    const auto w=headerV5Words({0x5a,3});
    std::printf("header v5, counter 0x5a, mode 3: %08x %08x %08x\n",w[0],w[1],w[2]);
    CHECK(w[0]==0xd7583c02u&&w[1]==0x1c500168u&&(w[2]>>8)==0x1d5a5cu);   // worked out by hand from the field list
    // A whole frame of generated data, then the room forced too small.
    std::vector<uint32_t> base(kBaseWords);
    for(unsigned i=0;i<kBaseWords;++i){
        const unsigned x=i%kGridW,y=i/kGridW;
        base[i]=(coarseCode(int32_t(x/3)-160+int32_t(rng()%3))<<20)|(coarseCode(int32_t(y/2)-135)<<8)|((x+y)/8&255u);
    }
    auto tiles=zeroTiles();
    for(unsigned i=0;i<kTiles;++i)if(i%4==1){
        tiles[i].stepPower=uint8_t(i%6);
        for(unsigned ch=0;ch<3;++ch)for(auto& v:tiles[i].detail[ch])v=int16_t(int(rng()%(ch==2?9:41))-(ch==2?4:20));
    }
    const auto whole=encodeFrame5(base,tiles,0x1234567890ull);CHECK(whole&&!whole->omitted&&whole->present==kTiles/4);
    roundTrip(*whole,base,tiles,0x1234567890ull);
    const unsigned coarse=unsigned(coarseTotal(whole->packet)),directoryEnd=kFrameHeader+4*(kTiles+1);
    const unsigned tight=directoryEnd+coarse+(unsigned(whole->packet.size())-directoryEnd-coarse)/2;
    const auto cut=encodeFrame5(base,tiles,0x1234567890ull,tight);
    CHECK(cut&&cut->packet.size()<=tight&&cut->omitted&&cut->present&&coarseTotal(cut->packet)==coarse);
    roundTrip(*cut,base,tiles,0x1234567890ull);
    // Room for the coarse layer alone: every fine record goes, nothing else; one byte less: no packet.
    const auto bare=encodeFrame5(base,tiles,0x1234567890ull,directoryEnd+coarse);
    CHECK(bare&&!bare->present&&bare->omitted==whole->present&&bare->packet.size()==directoryEnd+coarse);
    roundTrip(*bare,base,tiles,0x1234567890ull);
    CHECK(!encodeFrame5(base,tiles,0x1234567890ull,directoryEnd+coarse-1));
    // Damage: one coarse record, one fine record, the directory.
    auto bad=whole->packet;bad[get32(bad,kFrameHeader+4*500)+9]^=4;
    auto hurt=decodeFrame5(bad);CHECK(hurt&&hurt->rejectedCoarse==1&&!hurt->coarseOk[500]&&!hurt->baseOk&&hurt->coarseOk[499]&&hurt->coarseOk[501]);
    bad=whole->packet;{const unsigned at=get32(bad,kFrameHeader+4*501);bad[at+bad[at+1]*4u+21]^=4;}
    hurt=decodeFrame5(bad);CHECK(hurt&&hurt->rejectedFine==1&&!hurt->fine[501]&&!hurt->fineLeftOut[501]&&hurt->baseOk&&hurt->fine[497]&&hurt->fine[505]);
    bad=whole->packet;bad[kFrameHeader+4*500]^=4;CHECK(!decodeFrame5(bad));
    bad=whole->packet;bad[3]='4';CHECK(!decodeFrame5(bad));
    CHECK(!validateFrameEnvelope(whole->packet,{0x1234567890ull,false,baseFingerprint(base),true}));   // not an EGS4 packet
    std::printf("generated data: PASS (packet %zu bytes, coarse layer %u; forced to %u: %u fine records left out, %u kept, every coarse record kept)\n",
        whole->packet.size(),coarse,tight,cut->omitted,cut->present);
}
static void capture(const std::string& name) {
    const Bytes baseBytes=readFile(name+".base"),detail=readFile(name+".detail");
    CHECK(baseBytes.size()==kBaseWords*4);
    std::vector<uint32_t> base(kBaseWords);for(unsigned i=0;i<kBaseWords;++i)base[i]=get32(baseBytes,i*4);
    // The capture's own packet: it names this base, and its tiles are the fine layer.
    CHECK(detail.size()>=48);
    uint64_t frame=0;for(unsigned i=0;i<8;++i)frame|=uint64_t(detail[8+i])<<(i*8);
    const FrameInfo info{frame,false,baseFingerprint(base),true};
    const auto old=decodeFrame(detail,info);CHECK(old);   // header, directory, fingerprint; an absent tile counts as rejected there
    auto tiles=zeroTiles();unsigned fineTiles=0;
    for(unsigned i=0;i<kTiles;++i)if(get32(detail,kFrameHeader+4*(i+1))!=get32(detail,kFrameHeader+4*i)){CHECK(old->tiles[i]);tiles[i]=*old->tiles[i];++fineTiles;}
    const auto fit=encodeFrame5(base,tiles,frame);CHECK(fit&&!fit->omitted&&fit->present==fineTiles);
    roundTrip(*fit,base,tiles,frame);
    // The fine record of every tile is the capture's record, byte for byte.
    uint64_t fineBytes=0;
    for(unsigned i=0;i<kTiles;++i){
        const unsigned a=get32(detail,kFrameHeader+4*i),n=get32(detail,kFrameHeader+4*(i+1))-a;
        const unsigned b=get32(fit->packet,kFrameHeader+4*i),m=get32(fit->packet,kFrameHeader+4*(i+1))-b,c=fit->packet[b+1]*4u;
        CHECK(m==c+n&&!std::memcmp(detail.data()+a,fit->packet.data()+b+c,n));fineBytes+=n;
    }
    const unsigned coarse=unsigned(coarseTotal(fit->packet)),directoryEnd=kFrameHeader+4*(kTiles+1);
    CHECK(fit->packet.size()==directoryEnd+coarse+fineBytes);
    // Forced over the room: space for the coarse layer and half of the fine bytes.
    const unsigned tight=directoryEnd+coarse+unsigned(fineBytes/2);
    const auto cut=encodeFrame5(base,tiles,frame,tight);
    CHECK(cut&&cut->packet.size()<=tight&&cut->omitted&&coarseTotal(cut->packet)==coarse&&cut->present+cut->omitted==fineTiles);
    roundTrip(*cut,base,tiles,frame);
    unsigned keptEdge=0,edge=0;
    for(unsigned i=0;i<kTiles;++i)if(cut->priority[i]>=128){++edge;keptEdge+=cut->kept[i];}
    std::printf("%s: frame %llu PASS\n  today: base picture 2073600 bytes + detail packet %zu = %zu in two pictures\n"
        "  EGS5: %zu bytes of %u (%.1f %%): coarse layer %u, fine layer %llu in %u tiles, header and directory %u\n"
        "  base words: %u of %u bit for bit; fine records: %u byte for byte\n"
        "  forced to %u bytes: %u fine records left out (lowest priority first, cut at %u), %u kept, outline tiles kept %u of %u;"
        " all %u coarse records kept, base words bit for bit, packet %zu bytes\n",
        name.substr(name.find_last_of('/')+1).c_str(),(unsigned long long)frame,detail.size(),size_t(2073600)+detail.size(),
        fit->packet.size(),kFrameCapacity,100.0*double(fit->packet.size())/kFrameCapacity,coarse,(unsigned long long)fineBytes,fineTiles,directoryEnd,
        kBaseWords,kBaseWords,fineTiles,tight,cut->omitted,cut->threshold,cut->present,keptEdge,edge,kTiles,cut->packet.size());
}
int main(int argc,char** argv) {
    generated();
    // Each pair is named once, by its .base file (the .detail file beside it is found by name).
    int pairs=0;
    for(int i=1;i<argc;++i){
        std::string name=argv[i];
        if(!name.ends_with(".base"))continue;
        name.resize(name.size()-5);capture(name);++pairs;
    }
    std::printf("EGS5 round trip: PASS (%d capture pairs)\n",pairs);
    return 0;
}

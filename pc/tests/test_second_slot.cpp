/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#include <cassert>
#include <cstdio>
#include <random>
#include "veyra/pipeline/ExtGuideSecondSlot.h"
using namespace veyra::extguide::second;
int main() {
    std::mt19937 rng(0x40120);
    for(unsigned kind=0;kind<7;++kind){
        UiTile ui;
        for(unsigned i=0;i<256;++i){
            ui.alpha[i]=kind==0?0:kind==1?255:kind==2?127:kind==3?((i%3)?255:0):kind==4?uint8_t(1+i%16):kind==5?uint8_t(1+i%17):uint8_t(rng());
            if(ui.alpha[i])ui.hudlessRgb10[i]=rng()&0x3fffffffu;
        }
        const auto bytes=encodeUi(ui);assert(bytes);const auto decoded=decodeUi(*bytes);assert(decoded&&*decoded==ui);
        for(size_t n=1;n<bytes->size();++n)assert(!decodeUi(std::span(*bytes).first(n)));
    }
    for(unsigned count:{96u,192u,128u,256u})for(unsigned kind=0;kind<5;++kind){
        Tile tile;tile.id=123;tile.stepPower=uint8_t(kind);
        for(unsigned channel=0;channel<3;++channel)for(unsigned i=0;i<((channel==2&&(count==128||count==256))?count*3/4:count);++i){
            const int limit=channel==2?255:32767;
            const int v=kind==0?0:kind==1?int(i%7)-3:kind==2?(i&1?-limit:limit):int(rng()%(2*limit+1))-limit;
            tile.detail[channel].push_back(int16_t(v));
        }
        if(kind&1){tile.ui.emplace();for(unsigned i=16;i<72;++i){tile.ui->alpha[i]=uint8_t(i+10);tile.ui->hudlessRgb10[i]=rng()&0x3fffffffu;}}
        const auto bytes=encodeTile(tile,0x12345678abcdull);assert(bytes);
        const auto decoded=decodeTile(*bytes,0x12345678abcdull,123);
        assert(decoded&&decoded->id==tile.id&&decoded->stepPower==tile.stepPower&&decoded->detail==tile.detail&&decoded->ui==tile.ui);
        assert(!decodeTile(*bytes,0x12345678abceull,123));assert(!decodeTile(*bytes,0x12345678abcdull,124));
        for(size_t byte=0;byte<bytes->size();++byte)for(unsigned bit=0;bit<8;++bit){
            auto bad=*bytes;bad[byte]^=uint8_t(1u<<bit);assert(!decodeTile(bad,0x12345678abcdull,123));
        }
        for(size_t n=0;n<bytes->size();++n)assert(!decodeTile(std::span(*bytes).first(n),0x12345678abcdull,123));
    }
    // Untrusted streams have bounded unary prefixes and lengths.
    Bytes bad(768,255);assert(!decodeRice(bad,192,0,16));
    assert(!decodeRice({},257,0,16));assert(!decodeRice({},192,16,16));
    Tile invalid;for(auto& v:invalid.detail)v.resize(192);invalid.detail[2][0]=256;
    assert(!encodeTile(invalid,1));invalid.detail[2][0]=0;invalid.stepPower=6;assert(!encodeTile(invalid,1));
    UiTile ui;ui.alpha[0]=255;ui.hudlessRgb10[0]=0x40000000;assert(!encodeUi(ui));
    std::vector<Tile> frame(kTiles);
    for(unsigned i=0;i<kTiles;++i){
        auto& t=frame[i];t.id=uint16_t(i);
        unsigned n=i/kCols==kRows-1?128:256;
        t.detail[0].resize(n);t.detail[1].resize(n);t.detail[2].resize(n*3/4);
    }
    auto whole=encodeFrame(frame,{42,false});assert(whole&&whole->size()<=kFrameCapacity);
    auto valid=decodeFrame(*whole,{42,false});assert(valid&&valid->rejected==0);
    assert(!decodeFrame(*whole,{43,false}));assert(!decodeFrame(*whole,{42,true}));
    assert(!encodeFrame(frame,{42,false},unsigned(whole->size()-1)));
    auto badFrame=*whole;
    badFrame[get32(badFrame,kFrameHeader+4*120)+kTileHeader]^=1;
    auto partly=decodeFrame(badFrame,{42,false});
    assert(partly&&partly->rejected==1&&!partly->tiles[120]&&partly->tiles[119]&&partly->tiles[121]);
    badFrame=*whole;badFrame[8]^=1;assert(!decodeFrame(badFrame,{42,false}));
    badFrame=*whole;badFrame[kFrameHeader+4*120]^=1;assert(!decodeFrame(badFrame,{42,false}));
    std::vector<uint32_t> base(960*540,0x12345678u);
    FrameInfo bound{42,false,baseFingerprint(base),true};
    auto associated=encodeFrame(frame,bound);assert(associated&&decodeFrame(*associated,bound));
    base[100]^=1;auto mismatch=bound;mismatch.baseFingerprint=baseFingerprint(base);
    assert(mismatch.baseFingerprint!=bound.baseFingerprint&&!decodeFrame(*associated,mismatch));
    assert(!decodeFrame(*associated,{42,false}));
    puts("PASS: bounded detail streams, lossless UI alpha/RGB10, frame/tile binding, every bit corruption and truncation");
}

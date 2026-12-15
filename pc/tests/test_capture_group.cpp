// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: Copyright 2026 OmarB97
// Pass one or more wire.trace files from console/stub40/build.py.
#include "veyra/pipeline/ExtGuideCaptureGroup.h"
#include "veyra/pipeline/ExtGuide40Delivery.h"
#include <cassert>
#include <fstream>
#include <random>
#include <iostream>
using namespace veyra::extguide;
using S=CaptureGroup::Sample;
using P=CaptureGroup::Phase;
static void sampleBits(uint16_t* y,const uint32_t* words){
    for(unsigned i=0;i<96;++i)y[i]=uint16_t(((words[i/32]>>(31-i%32))&1u?940:64)<<6);
}
static void trace(const char* path){
    std::ifstream f(path);assert(f);
    int group=-1;unsigned rows=0,n,idx,w[3],flips,d,a,b,shown;std::string tag;
    std::vector<uint16_t> buf(1920*1620);
    const P010View v{reinterpret_cast<uint8_t*>(buf.data()),3840,nullptr,0,1920,1080};
    CaptureGroup guard;PiecesTrack pieces;FortyDelivery delivery;
    int64_t now=1000;uint64_t slot=0;uint8_t prev=0;
    while(f>>tag>>n>>idx>>std::hex>>w[0]>>w[1]>>w[2]>>std::dec>>flips>>d>>a>>b>>shown){
        if(!rows){
            group=int(n);guard.open(group,false);
            assert(guard.sample(now,true,false,{})==S::Plain&&guard.begin(now));
            assert(guard.sample(now,true,false,{})==S::Hold);
        }
        assert(tag=="wire"&&idx==rows++&&int(n)==group&&flips==(group==2?3u:1u));
        assert(d%2==1&&(group==2?b==shown&&a+1==d:shown+1==d));
        sampleBits(buf.data(),w);
        const auto h=parsePackedHeader5(v);
        assert(h.ok&&!h.dim&&h.wide==(group==4)&&h.mode==(group==2?3:1)&&dataHeaderKind(v)==2);
        assert(!idx||uint8_t(prev+1)==h.counter);prev=h.counter;
        assert(guard.sample(now,true,true,h)==S::Data);
        if(idx==0){
            for(unsigned i=0;i<96;++i){
                const auto save=buf[i];buf[i]=uint16_t((1004<<6)-save);
                assert(!packedDataMarker(v)&&!parsePackedHeader5(v).ok);buf[i]=save;
            }
            // Simulate a scaler changing the first row in either direction.
            // The request is armed, but no unplaced sample may reach the graph.
            for(auto sizes:{std::pair{1920,2560},std::pair{2560,1920}}){
                CaptureGroup scaled;scaled.open(group,false);
                assert(scaled.sample(now,true,false,{})==S::Plain&&scaled.begin(now));scaled.onReply(now);
                std::vector<uint16_t> y(2560,64u<<6);
                for(int x=0;x<1920;++x)y[x]=buf[(x*sizes.first)/sizes.second];
                auto r=v;r.y=reinterpret_cast<uint8_t*>(y.data());
                assert(!parsePackedHeader5(r).ok);
                for(int tick=0;tick<=1150;tick+=8)
                    assert(scaled.sample(now+tick,true,dataHeaderKind(r)!=0,parsePackedHeader5(r))==S::Hold);
                assert(scaled.state(now+1150)==P::Stopping);
            }
            for(unsigned mode=0;mode<16;++mode){
                // A fresh checksum on every mode and reserved-bit combination.
                uint32_t t[3]={w[0],w[1],(w[2]&~4095u)|(mode<<8)};
                uint8_t check=0;
                for(unsigned i=0;i<88;++i){check^=uint8_t(((t[i/32]>>(31-i%32))&1)<<7);
                    check=uint8_t((check<<1)^((check&128)?7:0));}
                t[2]|=check;sampleBits(buf.data(),t);assert(dataHeaderKind(v)==2);
                CaptureGroup changed;changed.open(group,false);changed.sample(now,true,false,{});assert(changed.begin(now));
                assert(changed.sample(now,true,true,parsePackedHeader5(v))==(((w[2]>>8)&15u)==mode?S::Data:S::Hold));
            }
            // Unknown version and reserved bit, correct CRC. Hide even when strict decoding refuses it.
            uint32_t future[3]={w[0]|0x00a00000u,w[1],(w[2]&~255u)|256u};
            uint8_t crc=0;
            for(unsigned i=0;i<88;++i){crc^=uint8_t(((future[i/32]>>(31-i%32))&1)<<7);crc=uint8_t((crc<<1)^((crc&128)?7:0));}
            future[2]|=crc;sampleBits(buf.data(),future);
            for(unsigned width:{1920u,2560u,3840u}){
                auto test=v;test.w=width;test.h=width*9/16;test.yStride=width*2;
                assert(!parsePackedHeader5(test).ok&&dataHeaderKind(test)==2);
            }
        }
        auto guide=std::make_shared<Guidance>();
        const auto first=delivery.ingest(++slot,4,h.counter,true,false,nullptr,guide);assert(!first.passCurrent);
        pieces.onGroup(h.counter,h.mode,false,group>=3);
        assert(guard.sample(now+8,true,false,{})==(group==4?S::Wide:S::Pick));
        auto p=pieces.onPicture(false);
        assert(p.on&&piecesPickOf(p.w)==piecesPickA(h.counter));
        auto result=delivery.ingest(++slot,0,0,false,false,nullptr,nullptr,DetailResult::Damaged,0,p.wait?1:0);
        if(group==2){
            assert(p.wait&&result.holdCurrent);
            assert(guard.sample(now+16,true,false,{})==S::Pick);
            const auto other=pieces.onPicture(false);
            assert(other.two&&piecesPickOf(other.w)==piecesPickB(h.counter));
            result=delivery.ingest(++slot,0,0,false,false,nullptr,nullptr,DetailResult::Damaged,0,2);
            assert(guard.sample(now+25,true,false,{})==S::Hold);
        }
        assert(result.passCurrent&&result.attachCurrent&&result.counter==h.counter&&result.guidance==guide);
        assert(guard.sample(now+29,true,false,{})==S::Hold);
        now+=33;
    }
    assert(rows==320&&guard.state(now+251)==P::Stopping);
    std::cout<<"PASS group "<<group<<" sender -> P010 -> reader -> delivery, "<<rows<<" groups, wrap, all phases, both scaled directions, all mode bits, damaged and unknown headers\n";
}
static void wide(){
    const unsigned pitch=2576,uvPitch=2624,off=pitch*1440+32;
    std::vector<uint16_t> raw(off+uvPitch*720,0xffff);
    for(unsigned y=0;y<1440;++y)for(unsigned x=0;x<2560;++x)raw[pitch*y+x]=uint16_t((x*137+y*941)&65535);
    for(unsigned y=0;y<720;++y)for(unsigned x=0;x<2560;++x)raw[off+uvPitch*y+x]=uint16_t(x+y*17);
    WidePicture pic;
    const auto convert=[&](S k,int minus=0){return pic.convert(reinterpret_cast<const uint8_t*>(raw.data()),2*raw.size()-minus,pitch*2,off*2,uvPitch*2,k);};
    assert(!convert(S::Wide,1)&&!convert(S::Hold));
    assert(convert(S::Data)&&!pic.partner);
    for(unsigned y=0;y<1080;++y)assert(!std::memcmp(raw.data()+y*pitch,pic.pixels.data()+1920*y,3840));
    assert(convert(S::Wide)&&pic.partner);
    unsigned seen=0;
    for(unsigned y=0;y<1440;++y)for(unsigned x=0;x<2560;++x){
        if(y<1080&&x<1920){assert(pic.pixels[y*1920+x]==raw[pitch*y+x]);continue;}
        const unsigned col=x<1920?x:(x-1920)+(y/480)*640;
        const unsigned row=x<1920?y-960:y%480+480;
        assert(row>=120&&row<960&&col<1920&&pic.partner->at(row*1920+col)==raw[pitch*y+x]);++seen;
    }
    assert(seen==1920*840);
    for(unsigned y=0;y<540;++y)for(unsigned x=0;x<1920;++x)
        assert(pic.pixels[1920*(1080+y)+x]==raw[off+uvPitch*std::min(y,538u)+(x>=1918?x-2:x)]);
    assert(convert(S::Plain)&&!pic.partner);
    assert(pic.pixels[0]==raw[0]&&pic.pixels[1920*1080-1]==raw[1439*pitch+2559]);
    std::cout<<"PASS all 3686400 wide positions, chroma seams, full fallback, padded planes, one-byte truncation\n";
}
static void safety(){
    assert(matchesCapture(2,1920,1080,119.88,true)&&matchesCapture(3,1920,1080,59.94,true)&&matchesCapture(4,2560,1440,60,true));
    assert(!matchesCapture(2,1920,1080,60,true)&&!matchesCapture(4,2560,1440,60,false)&&!matchesCapture(3,2560,1440,60,true));
    const std::string list=R"json({"mods":[{"index":8,"name":"Motion data for Veyra"},{"index":10,"name":"Motion data: pieces picture (leave on)"},{"index":11,"name":"Motion data: 1080p 60 Hz at 30 fps (leave on)"}]})json";
    assert(groupFile(list,3)&&!groupFile(list,2)&&!groupFile(list,4)&&!groupFile(list+list,3)&&!groupFile(list.substr(0,list.size()-1),3));
    assert(!groupFile("{\"truncated\":true,"+list,3));
    for(const char* state:{"off","not_allowed","no_game"})assert(groupOff(state,"0"));
    for(const char* state:{"","refused","waiting","on","setting_up","timeout"})assert(!groupOff(state,"0"));
    assert(groupOff("no_game","12")&&!groupOff("off","12")&&!groupOff("not_allowed",""));
    std::mt19937 rng(314159);CaptureGroup g;
    g.open(3,false);g.sample(100,true,false,{});assert(g.begin(100));
    for(int t=100;t<350;t+=10)assert(g.sample(t,true,true,{true,false,4,1,false})==S::Data);
    assert(g.sample(350,true,true,{true,false,4,1,false})==S::Hold&&g.state(350)==P::Stopping);
    // The old Pro path keeps ordinary pictures while starting ahead of the game.
    g.open(1,false);assert(!g.gameClosed(500));
    assert(g.sample(500,true,false,{})==S::Plain&&g.begin(500));
    for(int i=1;i<801;++i){
        if(i%100==0)g.awaitingGame(500+8*i);
        assert(g.sample(500+8*i,true,false,{})==S::Plain);
    }
    g.onReply(6900);assert(g.sample(6901,true,false,{})==S::Hold);
    assert(g.sample(6910,true,true,{true,false,2,3,false})==S::Data);
    assert(!g.gameClosed(6910)&&g.sample(6919,true,false,{})==S::Plain);
    assert(g.state(7169)==P::Stopping&&g.gameClosed(7169));
    assert(g.sample(7668,true,false,{})==S::Hold&&g.sample(7669,true,false,{})==S::Plain);
    assert(!g.begin(7670)&&g.sample(7671,true,true,{true,false,3,3,false})==S::Hold);
    assert(g.state(7671)==P::Stopping);
    std::cout<<"PASS Pro startup, 250 ms loss, explicit recovery only after stop, delayed marker held\n";
    unsigned scenarios=0;
    for(int mask=0;mask<8;++mask)for(int screen:{60,120,144})for(int factor:{1,2,3,4,6})
        for(bool pro:{false,true})for(bool unlocker:{false,true})for(bool thirty:{false,true}){
            ++scenarios;
            const auto plan=guidePlan(pro,unlocker,thirty,mask&1,mask&2,mask&4,screen,factor);
            if(factor==1||(!(unlocker&&(mask&1))&&!(mask&6))){assert(!plan.group);continue;}
            assert(plan.multiplier<=factor&&plan.hz<=screen&&plan.hz==plan.multiplier*(plan.group==1?40:30));
            if(!pro||thirty||screen==60)assert(plan.group!=1);
            if(unlocker&&(mask&1))assert(plan.group==1||plan.group==2);
            else assert(plan.group==((mask&2)?4:3));
        }
    std::cout<<"PASS "<<scenarios<<" console, P010, display, unlocker and GPU combinations\n";
    for(int trial=0;trial<10000;++trial){
        const int group=2+int(rng()%3);int64_t t=10000;
        g.open(group,false);assert(!g.begin(t));assert(g.sample(t,true,false,{})==S::Plain&&g.begin(t));
        for(int i=0;i<100;++i){t+=10;assert(g.sample(t,true,false,{})==S::Hold);}
        g.onReply(t);const PackedHeader5 h{true,false,27,uint8_t(group==2?3:1),group==4};
        switch(trial%6){
        case 0:g.open(group,true);break;
        case 1:g.sample(t,false,false,{});break;
        case 2:g.sample(t,true,true,{});break;
        case 3:for(int i=0;i<100;++i){t+=10;assert(g.sample(t,true,false,{})==S::Hold);}break;
        case 4:assert(g.sample(t,true,true,h)==S::Data);t+=250;break;
        default:assert(g.sample(t,true,true,h)==S::Data);g.stop();break;
        }
        assert(g.state(t)==P::Stopping);
        t+=rng()%10000;assert(g.sample(t,true,false,{})==S::Hold);g.confirmed(t);
        assert(g.sample(t+499,true,false,{})==S::Hold&&g.sample(t+500,true,false,{})==S::Plain);
        for(int i=0;i<12;++i)assert(g.sample(t+501+i,true,false,{})==S::Plain);
        assert(!g.begin(t+514));
    }
    std::cout<<"PASS 10000 stop/recovery trials, lost signal, unknown group, delayed off, sudden exit, 500 ms drain, no restart loop\n";
}
int main(int argc,char** argv){
    safety();wide();for(int i=1;i<argc;++i)trace(argv[i]);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: Copyright 2026 OmarB97
// Combine an earlier P010 recording's real picture rows with the new sender's
// headers. This checks slot gating and loss recovery, not new hardware timing.
#include "veyra/pipeline/ExtGuideCaptureGroup.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace veyra::extguide;
using S=CaptureGroup::Sample;
namespace fs=std::filesystem;
int main(int argc,char** argv){
    if(argc!=5){std::cerr<<"usage: replay_capture_guard raw-directory first count console/stub40\n";return 2;}
    const unsigned first=std::stoul(argv[2]),count=std::stoul(argv[3]);
    std::vector<uint8_t> data(1920*1080*3);
    const P010View v{data.data(),3840,data.data()+3840*1080,3840,1920,1080};
    std::vector<std::array<uint16_t,96>> pictures;
    unsigned hidden=0;
    for(unsigned j=0;j<count;++j){
        std::ifstream f(fs::path(argv[1])/(std::to_string(first+j)+".raw"),std::ios::binary);
        if(!f.read(reinterpret_cast<char*>(data.data()),data.size())||f.peek()!=EOF)return 2;
        if(dataHeaderKind(v)){++hidden;continue;}
        const auto featuresNow=features(v);
        assert(!featuresNow.like()&&!featuresNow.data());
        std::array<uint16_t,96> row{};std::memcpy(row.data(),data.data(),sizeof(row));pictures.push_back(row);
    }
    assert(hidden>0&&pictures.size()>=48);
    std::cout<<"Recorded P010: "<<count<<" samples, "<<hidden<<" headers hidden, "<<pictures.size()<<" ordinary pictures\n";
    for(int g:{1,2,3,4}){
        std::ifstream trace(fs::path(argv[4])/("out-pieces-"+std::to_string(g==1?2:g))/"wire.trace");
        CaptureGroup guard;guard.open(g,false);int64_t now=1000;
        assert(guard.sample(now,true,false,{})==S::Plain&&guard.begin(now));
        unsigned released=0;
        for(auto& pic:pictures){
            std::string tag;unsigned n,idx,w[3],a,b,c,d,e;
            assert(trace>>tag>>n>>idx>>std::hex>>w[0]>>w[1]>>w[2]>>std::dec>>a>>b>>c>>d>>e);
            assert(tag=="wire"&&idx==released&&int(n)==(g==1?2:g));
            for(unsigned i=0;i<96;++i){
                const uint16_t y=uint16_t(((w[i/32]>>(31-i%32))&1u?940:64)<<6);
                std::memcpy(data.data()+i*2,&y,2);
            }
            assert(guard.sample(now,true,dataHeaderKind(v)!=0,parsePackedHeader5(v))==S::Data);
            std::memcpy(data.data(),pic.data(),sizeof(pic));
            const auto offer=[&](int delay){return guard.sample(now+delay,true,dataHeaderKind(v)!=0,parsePackedHeader5(v));};
            if(g<=2)assert(offer(8)==(g==1?S::Plain:S::Pick));
            assert(offer(16)==(g==1?S::Plain:g==4?S::Wide:S::Pick));
            if(g==2)assert(offer(25)==S::Hold);
            now+=g==1?25:33;++released;
        }
        assert(guard.state(now)==CaptureGroup::Phase::Running);
        // Simulate a scaler which makes every header unreadable. A 30 fps
        // request must never start releasing those samples as game pictures.
        if(g!=1){
            guard.open(g,false);assert(guard.sample(now,true,false,{})==S::Plain&&guard.begin(now));
            guard.onReply(now);
            for(int ms=0;ms<=1200;ms+=8)assert(guard.sample(now+ms,true,false,{})==S::Hold);
            assert(guard.state(now+1200)==CaptureGroup::Phase::Stopping);
            guard.confirmed(now+1200);
            for(int ms=0;ms<500;ms+=8)assert(guard.sample(now+1200+ms,true,false,{})==S::Hold);
            for(int ms=0;ms<500;ms+=8)assert(guard.sample(now+1700+ms,true,false,{})==S::Plain);
        }
        std::cout<<"PASS profile "<<g<<" simulated slots, "<<released<<" of "<<pictures.size()<<" game pictures admitted\n";
    }
}

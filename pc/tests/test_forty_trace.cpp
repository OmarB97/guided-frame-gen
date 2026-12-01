/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Replays recorded capture traces through the delivery rules. A trace has one
// line per capture sample (what kind of picture it was, its header counter and
// what the reader made of it) and no picture content. ../tools/capture_trace.cpp
// writes one from a raw dump, with the totals to expect in its last line.
//   test_forty_trace <trace> [<trace> ...]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include "veyra/pipeline/ExtGuide40Delivery.h"
using namespace veyra::extguide;
#define CHECK(x) do{if(!(x)){std::printf("FAIL %s line %d: %s\n",path,__LINE__,#x);return false;}}while(0)
static DetailResult resultOf(const std::string& name){
    for(unsigned i=0;i<=unsigned(DetailResult::Damaged);++i)if(name==detailResultName(DetailResult(i)))return DetailResult(i);
    return DetailResult::Damaged;
}
static bool run(const char* path){
    std::ifstream in(path);CHECK(in.good());
    FortyDelivery delivery;std::map<std::string,long> got,expect;std::string line;
    std::shared_ptr<Guidance> pendingBase;std::shared_ptr<const Guidance> accepted;
    struct Held{uint64_t slot=0;bool any=false;} held;
    struct Group{int base=-1,detail=-1;DetailResult result=DetailResult::Damaged;bool baseDecoded=false;uint64_t baseFp=0,detailFp=0;};
    std::map<uint64_t,Group> groups;uint64_t lastPicture=0;bool havePicture=false;unsigned samples=0;
    bool dataFirst=false;
    Group preceding;
    uint64_t precedingSlot=0;
    while(std::getline(in,line)){
        if(line.rfind("# expect",0)==0){std::istringstream s(line.substr(8));std::string kv;while(s>>kv)expect[kv.substr(0,kv.find('='))]=std::atol(kv.c_str()+kv.find('=')+1);continue;}
        if(line.empty()||line[0]=='#')continue;
        std::istringstream s(line);unsigned long long slot=0,fp=0;unsigned part=0,counter=0,like=0,decoded=0;std::string name;
        s>>slot>>part>>counter>>like>>decoded>>name>>std::hex>>fp;CHECK(!s.fail());++samples;
        unsigned lead=0,repeat=0;
        s >> std::ws;
        if(!s.eof()){
            s >> std::dec >> lead >> repeat;
            CHECK(!s.fail()&&lead<=3&&repeat<=1);
            s >> std::ws;
            CHECK(s.eof());
        }
        if(part==1) dataFirst=lead==kLeadDataFirst;
        std::shared_ptr<const Guidance> base,detail;const DetailResult result=resultOf(name);
        if(part==1){
            if(decoded){auto g=std::make_shared<Guidance>();g->baseWords=std::make_shared<const std::vector<uint32_t>>(std::vector<uint32_t>{uint32_t(fp),uint32_t(fp>>32)});pendingBase=g;base=g;}
            else pendingBase.reset();
            if(dataFirst||havePicture){
                if(dataFirst){preceding={};precedingSlot=slot;}
                auto& g=dataFirst?preceding:groups[lastPicture];
                g.base=int(counter);g.baseDecoded=decoded!=0;g.baseFp=fp;
            }
        }else if(part==2){
            if(result==DetailResult::Accepted){
                CHECK(pendingBase);auto g=std::make_shared<Guidance>(*pendingBase);auto d=std::make_shared<SecondSlotFrame>();
                d->baseWords=pendingBase->baseWords;d->info.sourceFrame=counter;g->secondSlot=d;accepted=g;detail=g;
            }else if(result==DetailResult::Repeat)detail=accepted;
            pendingBase.reset();
            if(dataFirst||havePicture){
                if(dataFirst){
                    if(slot-precedingSlot!=1)preceding={};
                    precedingSlot=slot;
                }
                auto& g=dataFirst?preceding:groups[lastPicture];
                if(g.detail<0){g.detail=int(counter);g.result=result;g.detailFp=fp;}
            }
        }else if(!like){
            lastPicture=slot;havePicture=true;
            if(dataFirst&&slot-precedingSlot==1) groups[slot]=preceding;
            if(dataFirst) preceding={};
        }
        const auto d=delivery.ingest(slot,uint8_t(part),uint8_t(counter),like!=0,repeat!=0,base,detail,result,uint8_t(lead));
        if(d.discardHeld)++got["discarded"];
        if(d.passCurrent&&!d.attachCurrent)++got["passed"];
        if(d.dropCurrent)++got["repeatsdropped"];
        if(d.publishHeld||d.attachCurrent){
            CHECK(d.attachCurrent||held.any);
            const auto pictureSlot=d.attachCurrent?uint64_t(slot):held.slot;
            const auto found=groups.find(pictureSlot);const Group g=found==groups.end()?Group{}:found->second;
            ++got["pictures"];++got[d.detail?"detail":d.guidance?"base":"none"];if(!d.detail)++got[fallbackName(d.why)];
            if(slot-pictureSlot>2)++got["late"];
            // What a picture may carry, whatever the trace:
            if(d.detail){
                // full detail only from this picture's own group, bound to the base received in it
                CHECK(g.result==DetailResult::Accepted&&g.base==g.detail&&g.baseFp==g.detailFp&&d.why==Fallback::None);
                CHECK(uint8_t(d.guidance->secondSlot->info.sourceFrame)==uint8_t(g.detail));
                CHECK(d.guidance->baseWords && d.guidance->baseWords->size()==2);
                CHECK(d.guidance->baseWords->at(0)==uint32_t(g.baseFp)&&d.guidance->baseWords->at(1)==uint32_t(g.baseFp>>32));
            }else if(d.guidance){
                // a base alone only when no checked header in the group contradicts it
                CHECK(g.baseDecoded&&(g.detail<0||g.detail==g.base));
                CHECK(g.result!=DetailResult::Fingerprint&&d.why!=Fallback::Counter&&d.why!=Fallback::Fingerprint&&d.why!=Fallback::NoBase&&d.why!=Fallback::None);
                if(g.detail>=0&&g.base!=g.detail)++got["wrongframe"];
            }else CHECK(d.why==Fallback::Counter||d.why==Fallback::Fingerprint||d.why==Fallback::NoBase);
            if(g.base>=0&&g.detail>=0&&g.base!=g.detail)CHECK(!d.guidance&&d.why==Fallback::Counter&&(d.attachCurrent||slot-held.slot==2));
            if(g.result==DetailResult::Accepted)CHECK(d.detail);                    // an accepted detail is never wasted
            if(d.publishHeld)held.any=false;
        }
        if(d.holdCurrent){held.slot=slot;held.any=true;}
    }
    CHECK(samples>0&&!expect.empty());
    for(auto& [k,n]:expect)if(got[k]!=n){std::printf("FAIL %s: expected %s=%ld, got %ld\n",path,k.c_str(),n,got[k]);return false;}
    for(auto& [k,n]:got)if(n&&!expect.count(k)){std::printf("FAIL %s: unexpected %s=%ld\n",path,k.c_str(),n);return false;}
    CHECK(got["wrongframe"]==0);
    std::printf("ok   %s: %u samples, %ld pictures, %ld with detail, %ld with the base alone, %ld with nothing, %ld late\n",path,samples,got["pictures"],got["detail"],got["base"],got["none"],got["late"]);
    return true;
}
int main(int argc,char** argv){
    if(argc<2){std::puts("usage: test_forty_trace <trace> [<trace> ...]");return 2;}
    bool ok=true;for(int i=1;i<argc;++i)ok=run(argv[i])&&ok;
    std::puts(ok?"PASS: recorded captures replay with every picture released on time, no base from another frame and every accepted detail used":"FAIL");
    return ok?0:1;
}

/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// What did the reader make of a capture? Replays raw P010 capture samples (N.raw, 1920x1080, Y rows then UV rows,
// as the patched Veyra writes them with dump=N in extguide.ini) through the reader's own classification, checks and
// delivery, in the order the capture callback runs them, and prints what every game picture was released with:
// base and detail, base only or nothing, the reason, and how long it waited. Game pictures are told apart with the
// program's own picture comparison, so a repeated picture is seen as a repeat even through cable noise.
// With --trace it also writes one line per sample for tests/test_forty_trace.cpp: numbers only, no picture content.
//   capture_trace <folder> [--trace out.trace] [--expect key=value ...]
// Build on Windows in a Visual Studio developer shell, against a patched Veyra source tree:
//   cl /EHsc /O2 /std:c++20 /DNOMINMAX /I <veyra>\include capture_trace.cpp
// Elsewhere (x86-64 only, the comparison uses SSE):
//   clang++ -std=c++20 -O2 -msse4.1 -include ../tests/receiver_test_crt.h -I <veyra>/include -I portable capture_trace.cpp
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include "veyra/pipeline/PictureCompare.h"
#include <string>
#include "veyra/pipeline/ExtGuide40Delivery.h"
using namespace veyra::extguide;
namespace fs=std::filesystem;
int main(int argc,char**argv){
    if(argc<2){std::fprintf(stderr,"usage: capture_trace <folder> [--trace file] [--expect key=value ...]\n");return 2;}
    fortyFlag().store(true);
    std::string tracePath;std::map<std::string,long> expect;
    for(int i=2;i<argc;++i){
        if(!std::strcmp(argv[i],"--trace")&&i+1<argc)tracePath=argv[++i];
        else if(!std::strcmp(argv[i],"--expect")){while(i+1<argc&&std::strchr(argv[i+1],'=')&&argv[i+1][0]!='-'){std::string kv=argv[++i];expect[kv.substr(0,kv.find('='))]=std::stol(kv.substr(kv.find('=')+1));}}
    }
    std::vector<std::pair<uint64_t,fs::path>> files;
    for(auto& f:fs::directory_iterator(argv[1]))if(f.path().extension()==".raw")files.emplace_back(std::stoull(f.path().stem().string()),f.path());
    std::sort(files.begin(),files.end());
    std::vector<uint8_t> raw(1920*1080*3);LevelCal cal;FortyReader reader;FortyDelivery delivery;
    FILE* trace=tracePath.empty()?nullptr:std::fopen(tracePath.c_str(),"w");
    if(!tracePath.empty()&&!trace){std::perror(tracePath.c_str());return 2;}
    if(trace)std::fprintf(trace,"# sample part counter datalike base result fingerprint lead repeat\n# part: 0 picture or other, 1 base, 2 detail. datalike: 1 when the sample looks like data. base: 1 when the base decoded.\n# result: what the reader made of a detail. fingerprint: of the decoded base (part 1) or the one the detail carries (part 2).\n# lead: the base header's lead field (1 = the pair belongs to the next picture). repeat: 1 for a game picture equal to the one before.\n");
    uint64_t heldSample=0,lastPicture=0;bool havePicture=false,dataFirst=false;std::optional<uint64_t> heldId, publishedId;
    veyra::pipeline::PictureReference identities;
    uint64_t precedingDetailSlot=0;int precedingDetail=-1;
    std::map<uint64_t,int> groupDetail;                        // picture sample -> counter of the detail in its group
    std::map<std::string,long> got;
    struct Pub{uint64_t picture,at;bool detail,base;int counter;Fallback why;};std::vector<Pub> pubs;
    for(auto& [sample,path]:files){
        std::ifstream f(path,std::ios::binary);f.read(reinterpret_cast<char*>(raw.data()),std::streamsize(raw.size()));
        if(size_t(f.gcount())!=raw.size()){std::fprintf(stderr,"short file %s\n",path.string().c_str());return 2;}
        P010View v{raw.data(),3840,raw.data()+1920*1080*2,3840,1920,1080};
        const Feat ft=features(v);const bool like=ft.data()||ft.like();
        const auto h2=parseHeaderV2(v);const auto h4=parsePackedHeader40(v);
        if(h2.ok){if(!h2.dim)cal.add(v);}else if(h4.ok&&!h4.dim)cal.add(v);
        uint8_t part=0,counter=0,lead=0;std::shared_ptr<const Guidance> g;DetailResult result=DetailResult::Damaged;uint64_t fp=0;
        if(h2.ok&&h2.gridW==960&&h2.gridH==540){part=1;counter=h2.counter;lead=h2.lead;
            if(!h2.dim&&!h2.part&&cal.valid()){auto b=decodeV2(v,h2,cal);if(b&&b->baseWords)fp=second::baseFingerprint(*b->baseWords);g=b;reader.onBase(std::move(b),h2.counter,sample);}}
        else if(h4.ok){part=2;counter=h4.counter;g=reader.onDetail(v,h4,cal,sample);result=reader.result();
            precedingDetailSlot=sample;precedingDetail=h4.counter;
            if(!dataFirst&&havePicture)groupDetail.try_emplace(lastPicture,h4.counter);
            if(cal.valid()){second::Bytes head(48);for(unsigned i=0;i<48;++i){unsigned s=kV2Top+i;head[i]=cal.byteOf(v.Y(s%1920,s/1920));}fp=uint64_t(second::get32(head,40))|uint64_t(second::get32(head,44))<<32;}}
        else if(!like){lastPicture=sample;havePicture=true;
            if(dataFirst&&precedingDetail>=0&&sample-precedingDetailSlot==1)groupDetail[sample]=precedingDetail;
        }
        // Compare every incoming P010 sample using the capture callback's whole-frame identity.
        namespace pipefx=veyra::pipeline;
        const pipefx::PicturePlane planes[]={{raw.data(),3840,3840,1080},{raw.data()+3840*1080,3840,3840,540}};
        const auto id=identities.observe(planes,2,pipefx::PictureComponents::Words,
                                      pipefx::PictureReference::bandFor(10,6)).id;
        const auto previousId=delivery.holding()?heldId:publishedId;
        const bool repeat=!part&&!like&&previousId&&*previousId==id;
        if(trace)std::fprintf(trace,"%llu %u %u %u %u %s %016llx %u %u\n",(unsigned long long)sample,part,counter,unsigned(like),unsigned(part==1&&g),part==2?detailResultName(result):"-",(unsigned long long)fp,unsigned(lead),unsigned(repeat));
        if(part==1){dataFirst=lead==kLeadDataFirst;precedingDetail=-1;}
        const auto d=delivery.ingest(sample,part,counter,like,repeat,part==1?g:nullptr,part==2?g:nullptr,result,lead);
        if(d.discardHeld)heldId.reset();
        if(d.publishHeld){publishedId=heldId;heldId.reset();}
        if(d.holdCurrent)heldId=id;
        if(d.attachCurrent)publishedId=id;
        if(d.attachCurrent){pubs.push_back({sample,sample,d.detail,bool(d.guidance),d.guidance?int(d.counter):-1,d.why});}
        if(d.dropCurrent)++got["repeatsdropped"];
        if(d.publishHeld)pubs.push_back({heldSample,sample,d.detail,bool(d.guidance),d.guidance?int(d.counter):-1,d.why});
        if(d.discardHeld)++got["discarded"];
        if(d.holdCurrent)heldSample=sample;
        if(d.passCurrent&&!d.attachCurrent)++got["passed"];
    }
    for(auto& p:pubs){
        const auto it=groupDetail.find(p.picture);const int truth=it==groupDetail.end()?-1:it->second;
        const bool wrong=p.base&&truth>=0&&p.counter!=truth;const bool late=p.at-p.picture>2;
        ++got["pictures"];++got[p.detail?"detail":p.base?"base":"none"];if(!p.detail)++got[fallbackName(p.why)];if(wrong)++got["wrongframe"];if(late)++got["late"];
        std::printf("picture %3llu released at %3llu (+%llu) with %-6s %-11s base counter %3d, group's detail counter %3d%s%s\n",(unsigned long long)p.picture,(unsigned long long)p.at,
            (unsigned long long)(p.at-p.picture),p.detail?"detail":p.base?"base":"none",p.detail?"":fallbackName(p.why),p.counter,truth,wrong?"  <-- base of ANOTHER frame":"",late?"  <-- late":"");
    }
    std::printf("totals:");for(auto& [k,n]:got)std::printf(" %s=%ld",k.c_str(),n);std::printf("\n");
    if(trace){std::fprintf(trace,"# expect");for(auto& [k,n]:got)std::fprintf(trace," %s=%ld",k.c_str(),n);std::fprintf(trace,"\n");std::fclose(trace);}
    int bad=0;for(auto& [k,n]:expect)if(got[k]!=n){std::printf("EXPECTED %s=%ld, got %ld\n",k.c_str(),n,got[k]);++bad;}
    if(!expect.empty())std::printf("%s\n",bad?"FAIL":"PASS");
    return bad?1:0;
}

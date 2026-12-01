/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// v2_test: reads a test stream written by pack2.py (mkstream) through the format v2 reader (ExtGuideV2.h). Console program.
// usage: v2_test DIR W H [dataon]   (dataon: the size rule armed, as when the console's helper reports the data on)
// DIR holds <i>.raw (P010 frames), <i>.exp (expected sample words of data pictures) and truth.txt ("i P", "i D counter",
// "i X" = a data picture that was left out, "i x" = its repeats; "i H counter" = a real captured
// data picture with a header written into it, "i C" = a real captured data picture under a system overlay). Checks: every data picture is recognised and no game picture is; the counter
// is read right; repeats and lost data pictures are counted right; once the level table has been built from the ramps,
// every decoded sample equals the expected one; and the decision chain (decider + header rule) never shows a data picture
// and holds at most the first few game pictures.
#include "veyra/pipeline/ExtGuideV2.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
using namespace veyra::extguide;
static bool load(const std::string& p,std::vector<uint8_t>& b,size_t want){FILE* f=fopen(p.c_str(),"rb");if(!f)return false;b.resize(want);const size_t n=fread(b.data(),1,want,f);fclose(f);return n==want;}
int main(int argc,char** argv){
    if(argc<4){fprintf(stderr,"usage: v2_test DIR W H [dataon]\n");return 2;}
    const bool dataOn=argc>4&&std::string(argv[4])=="dataon";   // the console's helper reports the data on: arms the size-mismatch rule
    const std::string dir=argv[1];const uint32_t W=uint32_t(atoi(argv[2])),H=uint32_t(atoi(argv[3]));
    std::ifstream in(dir+"/truth.txt");if(!in){fprintf(stderr,"FAIL truth\n");return 2;}
    std::vector<uint8_t> buf,exp;std::vector<uint32_t> words;LevelCal cal;CounterTrack track;
    Decider decider;V2Gate gate;uint64_t dataShown=0,picHeld=0,picHeldLate=0,covered=0,coveredShown=0,coveredShownLate=0;int64_t now=0;   // the whole decision chain, as the engine runs it
    uint64_t frames=0,pics=0,data=0,falsePos=0,falseNeg=0,badCounter=0,decoded=0,wrong=0,expectLost=0,undecoded=0;int firstDecoded=-1;
    uint64_t picLooksData=0,dataLooksData=0,dataLooksLike=0,greyData=0,noThumb=0,badGuide=0;
    uint64_t dataShownPlain=0,dataKinds=0;bool prevGrey=false;   // size rule: data pictures shown without one of its two stated reasons
    std::string line;
    while(std::getline(in,line)){std::istringstream ss(line);int i;std::string kind;if(!(ss>>i>>kind))continue;
        if(kind=="X"){++expectLost;continue;}
        if(kind=="x")continue;   // a repeat of the lost data picture: lost with it
        if(!load(dir+"/"+std::to_string(i)+".raw",buf,size_t(W)*H*3)){fprintf(stderr,"FAIL frame %d\n",i);return 2;}
        P010View v;v.y=buf.data();v.yStride=size_t(W)*2;v.uv=buf.data()+size_t(W)*H*2;v.uvStride=size_t(W)*2;v.w=W;v.h=H;
        const HeaderV2 h=parseHeaderV2(v);++frames;
        Feat ft=features(v);const auto th=thumb(v);noThumb+=!th;   // the look of the frame, as the decider sees it
        {Feat fd=ft;if(h.ok)fd.kind=Kind::Data;const bool drop=decider.drop(fd,int64_t(i));now+=dir.find("120")!=std::string::npos?83417:166833;
         const bool isData=gate.isData(now,uint64_t(i),h.ok,h.ok&&track.isRepeat(h.counter),drop,fd.gf,fd.sd,dataOn);
         if(kind=="P"){picHeld+=isData;picHeldLate+=isData&&frames>12;}else if(kind=="C"){++covered;coveredShown+=!isData;coveredShownLate+=!isData&&gate.period>=3;}else{dataShown+=!isData;dataShownPlain+=!isData&&dataKinds>0&&!prevGrey;++dataKinds;}
         prevGrey=fd.gf>=V2Gate::kScaledGrey&&fd.sd>=V2Gate::kScaledSpread;}
        if(kind=="P"){++pics;falsePos+=h.ok;picLooksData+=ft.data()||ft.like();continue;}
        if(kind=="C"){falsePos+=h.ok;continue;}                                  // a covered data picture: no header to read
        if(kind=="H"){++data;++greyData;if(!h.ok){++falseNeg;continue;}int c=0;ss>>c;badCounter+=h.counter!=uint8_t(c);track.onData(h.counter);cal.add(v);++decoded;continue;}   // a real captured data picture with a header written in: no expected words
        dataLooksData+=ft.data();dataLooksLike+=ft.like();greyData+=ft.gf>=0.995&&ft.sd>=40;
        int c=0;ss>>c;++data;if(!h.ok){++falseNeg;continue;}
        badCounter+=h.counter!=uint8_t(c);track.onData(h.counter);cal.add(v);
        if(!decodeWordsV2(v,h,cal,words)){++undecoded;continue;}
        if(firstDecoded<0)firstDecoded=int(data);
        if(!load(dir+"/"+std::to_string(i)+".exp",exp,words.size()*4)){fprintf(stderr,"FAIL expected %d\n",i);return 2;}
        ++decoded;for(size_t k=0;k<words.size();++k){uint32_t e;memcpy(&e,exp.data()+k*4,4);wrong+=e!=words[k];}
        auto g=decodeV2(v,h,cal);badGuide+=!g||g->w*2!=W||g->h*2!=H||g->mv.size()!=words.size()||g->inW!=2560||g->inH!=1440||g->counter!=h.counter;
    }
    if(dataOn)printf("decision chain, size rule: data pictures shown without cause=%llu (not counted: the first one, and one right after a fully grey game picture); held by the rule=%llu, counted as evidence=%llu, heartbeat stop=%s\n",
        (unsigned long long)dataShownPlain,(unsigned long long)gate.mismatchHeld,(unsigned long long)gate.mismatchSeen,gate.sizeMismatch()?"yes":"no");
    const bool ok=!falsePos&&!falseNeg&&!badCounter&&!wrong&&track.lost()==expectLost&&decoded>0&&!picLooksData&&greyData==data&&!noThumb&&!badGuide&&!dataShown&&!picHeldLate&&picHeld<=3&&!coveredShownLate;
    printf("%s %ux%u frames=%llu pictures=%llu data=%llu new=%llu repeats=%llu lost=%llu (expected %llu) header false+=%llu false-=%llu counter wrong=%llu | level table after %d data frames, decoded=%llu, before the table=%llu, wrong samples=%llu | by look alone: pictures taken for data=%llu, data pictures grey and textured=%llu of %llu (on the v1 level table: %llu) | decision chain: data pictures shown=%llu, game pictures held=%llu (after the first 12 frames: %llu), covered data pictures=%llu shown=%llu (with the rhythm known: %llu), rhythm learned again=%llu | %s\n",
        dir.c_str(),W,H,(unsigned long long)frames,(unsigned long long)pics,(unsigned long long)data,(unsigned long long)track.fresh(),(unsigned long long)track.repeats(),
        (unsigned long long)track.lost(),(unsigned long long)expectLost,(unsigned long long)falsePos,(unsigned long long)falseNeg,(unsigned long long)badCounter,firstDecoded,
        (unsigned long long)decoded,(unsigned long long)undecoded,(unsigned long long)wrong,(unsigned long long)picLooksData,(unsigned long long)greyData,(unsigned long long)data,(unsigned long long)dataLooksData,(unsigned long long)dataShown,(unsigned long long)picHeld,(unsigned long long)picHeldLate,(unsigned long long)covered,(unsigned long long)coveredShown,(unsigned long long)coveredShownLate,(unsigned long long)gate.relearned,ok?"PASS":"FAIL");
    return ok?0:1;
}

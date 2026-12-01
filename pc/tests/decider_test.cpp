/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// decider_test: replays frame LISTS through the data-frame Decider (ExtGuideDecider.h). Console program, no window.
// usage: decider_test CACHE.bin LIST [DECISIONS.txt|-] [--drift PPM PHASE JITTER_US]
// A list line is "A[|B] TRUTH SLOT TAG": A (and optionally B) are raw 2560x1440 P010 frame files (Y plane then UV plane,
// 5120-byte rows, as the app's dump setting writes them), TRUTH is D (data), P (picture), ? (decide by look) or R (repeat
// the last picture), SLOT is the transport slot number, TAG groups the result lines.
// CACHE.bin stores the features of every frame file already read, so a second run does not read the raw files again.
// --drift: the list's slot is the TRUE transport slot; each sample gets a driver timestamp
//          pts = (slot + PHASE) * 166833.33 * (1 + PPM/1e6) + uniform jitter of +-JITTER_US microseconds (100 ns units), and the
//          slots are numbered from those timestamps the way the app does it (nominal period 166833).
// Per tag: frames, data, DATA_SHOWN, pictures shown / dropped, longest run with nothing shown.
// TOTAL also gives the leak counter the app would log (shownDataish), split into real data and pictures, and greyShown.
#include "veyra/pipeline/ExtGuideDecider.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
using namespace veyra::extguide;
struct Rec {double gf=0,sd=0,al=-1;float sig[40*24]{};};
static std::unordered_map<std::string,Rec> g_cache;static FILE* g_cacheOut=nullptr;
static void cacheLoad(const char* p){FILE* f=fopen(p,"rb");if(f){for(;;){uint16_t n=0;if(fread(&n,2,1,f)!=1)break;std::string k(n,'\0');Rec r;
        if(fread(k.data(),1,n,f)!=n||fread(&r,sizeof r,1,f)!=1)break;g_cache[k]=r;}fclose(f);}
    g_cacheOut=fopen(p,"ab");}
static Rec compute(const std::string& p){
    std::vector<uint8_t> b(size_t(kW)*kH*3);FILE* f=fopen(p.c_str(),"rb");if(!f){fprintf(stderr,"FAIL open %s\n",p.c_str());exit(2);}
    const size_t n=fread(b.data(),1,b.size(),f);fclose(f);if(n!=b.size()){fprintf(stderr,"FAIL short %s\n",p.c_str());exit(2);}
    P010View v;v.y=b.data();v.yStride=kW*2;v.uv=b.data()+size_t(kW)*kH*2;v.uvStride=kW*2;v.w=kW;v.h=kH;
    const Feat ft=features(v);Rec r;r.gf=ft.gf;r.sd=ft.sd;r.al=ft.al;for(size_t k=0;k<ft.sig.size();++k)r.sig[k]=ft.sig[k];return r;}
static const Rec& rec(const std::string& p){auto it=g_cache.find(p);if(it!=g_cache.end())return it->second;
    const Rec r=compute(p);if(g_cacheOut){const uint16_t n=uint16_t(p.size());fwrite(&n,2,1,g_cacheOut);fwrite(p.data(),1,n,g_cacheOut);fwrite(&r,sizeof r,1,g_cacheOut);fflush(g_cacheOut);}
    return g_cache[p]=r;}
static Feat feat(const Rec& r){Feat f;f.gf=r.gf;f.sd=r.sd;f.al=r.al;for(size_t k=0;k<f.sig.size();++k)f.sig[k]=r.sig[k];f.kind=kindOf(r.gf,r.sd,r.al);return f;}
struct T{uint64_t n=0,data=0,dataShown=0,picShown=0,picDropped=0;int maxDark=0;};
int main(int argc,char** argv){
    if(argc<3){fprintf(stderr,"usage: decider_test CACHE.bin LIST [DECISIONS.txt|-] [--drift PPM PHASE JITTER_US]\n");return 2;}
    cacheLoad(argv[1]);std::ifstream in(argv[2]);if(!in){fprintf(stderr,"FAIL list %s\n",argv[2]);return 2;}
    FILE* dec=(argc>3&&std::string(argv[3])!="-"&&std::string(argv[3]).rfind("--",0)!=0)?fopen(argv[3],"w"):nullptr;
    bool drift=false;double ppm=0,phase=0,jitUs=0;
    for(int i=3;i<argc;++i)if(std::string(argv[i])=="--drift"&&i+3<argc){drift=true;ppm=atof(argv[i+1]);phase=atof(argv[i+2]);jitUs=atof(argv[i+3]);}
    const int64_t kNominal=166833;const double kTrue=10000000.0*1001.0/60000.0;   // 100 ns
    uint32_t lcg=12345u;auto rnd=[&]{lcg=lcg*1664525u+1013904223u;return double(lcg>>8)/double(1u<<24);};   // 0..1
    SlotCounter slots;
    std::string line;Decider d;std::map<std::string,T> tags;std::vector<std::string> order;
    int dark=0,maxDarkAll=0;uint64_t leaks=0,frames=0,counter=0,counterOnData=0,counterOnPic=0,grey=0;Rec lastPic;bool haveLastPic=false;
    while(std::getline(in,line)){std::istringstream ss(line);std::string fa,truth,tag;long long slot;if(!(ss>>fa>>truth>>slot>>tag))continue;
        std::string a=fa,b;const auto bar=fa.find('|');if(bar!=std::string::npos){a=fa.substr(0,bar);b=fa.substr(bar+1);}
        Rec r=rec(a);bool dataish=r.gf>=0.5&&r.sd>=150;
        if(!b.empty()&&!dataish){r=rec(b);dataish=r.gf>=0.5&&r.sd>=150;truth="P";}
        if(truth=="R"){if(dataish&&haveLastPic){r=lastPic;dataish=false;}truth="P";}
        const bool isData=truth=="D"||(truth=="?"&&dataish);
        if(!isData){lastPic=r;haveLastPic=true;}
        int64_t engineSlot=slot;
        if(drift){const int64_t pts=std::llround((double(slot)+phase)*kTrue*(1.0+ppm*1e-6)+(rnd()*2.0-1.0)*jitUs*10.0)+int64_t(1000)*kNominal;
            engineSlot=int64_t(slots.next(pts,kNominal));
        }
        const Feat f=feat(r);const bool dr=d.drop(f,engineSlot);++frames;
        if(!tags.count(tag))order.push_back(tag);T& t=tags[tag];++t.n;
        dark=dr?dark+1:0;if(dark>t.maxDark)t.maxDark=dark;if(dark>maxDarkAll)maxDarkAll=dark;
        if(isData){++t.data;if(!dr){++t.dataShown;++leaks;}}
        else{if(dr)++t.picDropped;else ++t.picShown;}
        if(!dr){   // what the build's leak counter does with a shown frame
            const Shown sh=shownClass(f,d.covered()||(d.alternating()&&!d.beatKnown()),d.beatKnown()||d.alternating());
            if(sh==Shown::Data){++counter;if(isData)++counterOnData;else ++counterOnPic;}else if(sh==Shown::Grey)++grey;
        }
        if(dec)fprintf(dec,"%lld %lld %c %c %s gf=%.3f sd=%.1f al=%.3f known=%d par=%d\n",slot,(long long)engineSlot,dr?'H':'S',isData?'D':'P',tag.c_str(),r.gf,r.sd,r.al,int(d.beatKnown()),d.dataParity());}
    if(dec)fclose(dec);if(g_cacheOut)fclose(g_cacheOut);
    for(auto& k:order){auto& t=tags[k];
        printf("  %-10s frames=%5llu data=%5llu DATA_SHOWN=%3llu pic_shown=%5llu pic_dropped=%5llu longest_dark=%4d slots (%.2f s)\n",k.c_str(),(unsigned long long)t.n,(unsigned long long)t.data,
            (unsigned long long)t.dataShown,(unsigned long long)t.picShown,(unsigned long long)t.picDropped,t.maxDark,t.maxDark/59.94);}
    printf("  TOTAL frames=%llu DATA_SHOWN=%llu longest_dark=%d held=%llu slips=%llu coveredShown=%llu rescues=%llu | leak counter=%llu (on real data %llu, on pictures %llu) greyShown=%llu\n",
        (unsigned long long)frames,(unsigned long long)leaks,maxDarkAll,(unsigned long long)d.holds(),(unsigned long long)d.slips(),(unsigned long long)d.coveredShown(),(unsigned long long)d.rescues(),
        (unsigned long long)counter,(unsigned long long)counterOnData,(unsigned long long)counterOnPic,(unsigned long long)grey);
    return 0;}

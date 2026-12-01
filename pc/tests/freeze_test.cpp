/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Host test of the freeze timer (ExtGuideFreeze.h): made thumbnails of a picture that pans, sent the way the capture sees them
// with the data on (a game picture every second refresh) and with it off (every game picture twice, the repeat with cable dither).
// The same holds are put into both streams: one picture a single refresh late, one hold of 9 and one of 20 refreshes, a still
// stretch and a five-second pause. Both streams must give the same counts.
// Optional: freeze_test <thumbs.bin> <first slot is data: 0|1> runs the timer over real thumbnails (160 x 90 16-bit samples per
// captured refresh, data pictures as all zero) and prints what it finds.
// Build: any C++20 compiler with the patched tree's include directory on the include path. Exit code 0 = pass.
#include <cstdio>
#include <random>
#include "veyra/pipeline/ExtGuideFreeze.h"
using namespace veyra::extguide;
static const int TW=160,TH=90;
static std::vector<uint16_t> picture(int shift){   // a textured picture panned by `shift` thumbnail cells
    std::vector<uint16_t> t(size_t(TW)*TH);
    for(int r=0;r<TH;++r)for(int x=0;x<TW;++x){const unsigned u=unsigned(x+shift),h=(u*2654435761u)^(unsigned(r)*40503u);t[size_t(r)*TW+x]=uint16_t(200+((h>>7)%500));}
    return t;
}
struct Counts{uint64_t moving,late,lng,extra;std::vector<uint32_t> holds;};
// plan: for each game picture, how many refreshes it stays (2 = usual); still: the pan stops for that picture
static Counts run(bool dataOn,std::mt19937& rng){
    FreezeTimer fz;Counts c{};std::uniform_int_distribution<int> dither(-1,1);uint64_t slot=0;int shift=0;
    for(int k=0;k<900;++k){
        int stay=2;if(k==300)stay=3;if(k==400)stay=9;if(k==500)stay=20;if(k==700)stay=300;   // late, two freezes, a pause
        const bool still=k>=600&&k<660;if(!still)shift+=3;
        const auto p=picture(shift);
        for(int s=0;s<stay;++s,++slot){
            if(dataOn&&s%2==1&&stay==2)continue;                // the data picture's refresh
            if(dataOn&&s>=1)continue;                           // a hold with the data on: the data picture is repeated, no game picture arrives
            auto q=p;if(s>0)for(auto& v:q)v=uint16_t(int(v)+dither(rng));      // a repeat over the cable: not bit-identical
            if(const uint32_t h=fz.onPicture(slot,q.data(),q.size()))c.holds.push_back(h);
        }
    }
    c.moving=fz.moving();c.late=fz.late();c.lng=fz.longHolds();c.extra=fz.extra();
    printf("%s: usual every %u refreshes; holds measured %llu; one refresh late %llu; longer %llu; refreshes lost %llu; long holds:",dataOn?"data on ":"data off",fz.usual(),
        (unsigned long long)c.moving,(unsigned long long)c.late,(unsigned long long)c.lng,(unsigned long long)c.extra);
    for(uint32_t h:c.holds)printf(" %u",h);printf("\n");
    return c;
}
int main(int argc,char** argv){
    if(argc>=3){   // real thumbnails
        FILE* f=fopen(argv[1],"rb");if(!f){printf("cannot open %s\n",argv[1]);return 2;}
        std::vector<uint16_t> t(size_t(TW)*TH);FreezeTimer fz;uint64_t slot=0;
        while(fread(t.data(),2,t.size(),f)==t.size()){bool data=true;for(uint16_t v:t)if(v){data=false;break;}
            if(!data)if(const uint32_t h=fz.onPicture(slot,t.data(),t.size()))printf("  hold of %u refreshes ending at sample %llu\n",h,(unsigned long long)slot);
            ++slot;}
        fclose(f);
        printf("%s: %llu samples; usual every %u; holds measured %llu; one refresh late %llu; longer %llu; refreshes lost %llu\n",argv[1],(unsigned long long)slot,fz.usual(),
            (unsigned long long)fz.moving(),(unsigned long long)fz.late(),(unsigned long long)fz.longHolds(),(unsigned long long)fz.extra());
        return 0;
    }
    std::mt19937 rng(20261128);int bad=0;
    const Counts on=run(true,rng),off=run(false,rng);
    for(const Counts* c:{&on,&off}){
        if(c->late!=1||c->lng!=2||c->extra!=1+7+18||c->holds.size()!=2||c->holds[0]!=9||c->holds[1]!=20){++bad;printf("FAIL: wrong counts\n");}
    }
    if(on.moving!=off.moving){++bad;printf("FAIL: the two streams measured a different number of holds\n");}
    printf("freeze timer test: %s\n",bad?"FAIL":"PASS");return bad?1:0;
}

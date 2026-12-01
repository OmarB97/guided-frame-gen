/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// The alignment check on made-up pictures: a textured picture that slides with changing speed, and data that is
// sent with its own picture, or one or two pictures early.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "veyra/pipeline/ExtGuide40Align.h"
using namespace veyra::extguide;
static uint16_t half(float v){   // float -> fp16 bits (normal numbers and zero are all this test needs)
    if(v==0)return 0;const uint16_t sign=v<0?0x8000:0;float a=std::fabs(v);int e=0;const float m=std::frexp(a,&e);   // a = m * 2^e, m in [0.5,1)
    const int exp=e-1+15;const unsigned mant=unsigned(std::lround((m*2-1)*1024));
    return uint16_t(sign|((mant==1024?exp+1:exp)<<10)|(mant==1024?0:mant));
}
static float texture(float x,float y){return 400+180*std::sin(0.37f*x+0.11f*y)*std::cos(0.23f*y)+90*std::sin(0.71f*x-0.53f*y);}
// picture k shows the texture moved by (dx,dy) thumbnail cells in total
static std::shared_ptr<Thumb> picture(float dx,float dy){auto t=std::make_shared<Thumb>();
    for(uint32_t r=0;r<kTH;++r)for(uint32_t x=0;x<kTW;++x)t->y[r*kTW+x]=uint16_t(texture(float(x)+dx,float(r)+dy));return t;}
// data of a picture that moved by (sx,sy) cells since the one before: motion current -> previous in game-buffer pixels
static std::shared_ptr<Guidance> data(float sx,float sy){auto g=std::make_shared<Guidance>();g->w=960;g->h=540;g->inW=2560;g->inH=1440;
    const float px=sx*2560/kTW,py=sy*1440/kTH;g->mv.assign(size_t(g->w)*g->h,uint32_t(half(px))|uint32_t(half(py))<<16);g->depth.assign(g->mv.size(),0.5f);
    g->meanAbs=std::hypot(px,py);g->moving=g->meanAbs>=0.5f?uint32_t(g->mv.size()):0;return g;}
int main(){
    // A camera that speeds up, slows down and turns: steps differ from picture to picture.
    const auto step=[](int k){return std::pair<float,float>{1.5f+2.5f*std::sin(0.9f*float(k)),0.8f*std::cos(0.7f*float(k))};};
    std::vector<std::shared_ptr<Guidance>> all;for(int k=0;k<200;++k)all.push_back(data(step(k).first,step(k).second));
    for(unsigned ahead:{0u,1u,2u}){
        FortyAlign a;float dx=0,dy=0;unsigned votes=0,right=0,exact=0;
        for(int k=0;k<60;++k){dx+=step(k).first;dy+=step(k).second;
            const auto r=a.onPicture(picture(dx,dy),all[size_t(k)+ahead]);   // the console sends the data of picture k+ahead with picture k
            if(r.vote>=0){++votes;right+=unsigned(r.vote)==ahead;}
            if(k>=10){assert(a.lag()==ahead);exact+=a.pick()==all[size_t(k)];}
        }
        assert(votes>=20&&right==votes&&exact==50);                          // settled: every picture gets its own data
    }
    // The lag changes with load: 0, then 2, then 0 again. Every picture with a clear answer gets its own data at once.
    {FortyAlign a;float dx=0,dy=0;unsigned clearRight=0,clear=0,changes=0;
        for(int k=0;k<150;++k){dx+=step(k).first;dy+=step(k).second;const unsigned ahead=k>=50&&k<100?2u:0u;
            const auto r=a.onPicture(picture(dx,dy),all[size_t(k)+ahead]);changes+=r.changed;
            if(r.vote>=0&&k>=2){++clear;clearRight+=a.pick()==all[size_t(k)];}
            if(k==45||k==145)assert(a.lag()==0);if(k==95)assert(a.lag()==2);
        }
        assert(clear>=60&&clearRight==clear&&changes==2);
    }
    // Too little motion to tell, or the same motion every picture: nothing is concluded and nothing changes.
    {FortyAlign a;float dx=0;for(int k=0;k<40;++k){dx+=0.2f;const auto r=a.onPicture(picture(dx,0),data(0.2f,0));assert(!r.checked&&r.vote<0&&a.lag()==0);}}
    {FortyAlign a;float dx=0;for(int k=0;k<40;++k){dx+=2;const auto r=a.onPicture(picture(dx,0),data(2,0));assert(r.vote<0&&!r.changed&&a.lag()==0);}}
    // ... also after a lag was learned: a still stretch keeps it.
    {FortyAlign a;float dx=0,dy=0;for(int k=0;k<30;++k){dx+=step(k).first;dy+=step(k).second;a.onPicture(picture(dx,dy),all[size_t(k)+2]);}
        assert(a.lag()==2);for(int k=0;k<60;++k){dx+=0.1f;const auto r=a.onPicture(picture(dx,dy),data(0.1f,0));assert(!r.changed&&a.lag()==2);}}
    // Torn groups between good ones (no data sent with every fifth picture): the lag is still learned and held, a
    // picture whose own data is missing gets nothing, and data never moves to a neighbouring picture.
    {FortyAlign a;float dx=0,dy=0;unsigned got=0;
        for(int k=0;k<100;++k){dx+=step(k).first;dy+=step(k).second;const bool torn=k%5==1;
            a.onPicture(picture(dx,dy),torn?nullptr:all[size_t(k)+2]);
            if(k>=40){const bool had=(k-2)%5!=1;assert(a.lag()==2);assert(a.pick()==(had?all[size_t(k)]:nullptr));got+=had;}
        }
        assert(got>=45);
    }
    // One of three candidates missing proves nothing, even when the rest differ clearly.
    {FortyAlign a;float dx=0,dy=0;
        for(int k=0;k<60;++k){dx+=step(k).first;dy+=step(k).second;const auto r=a.onPicture(picture(dx,dy),k%3==1?nullptr:all[size_t(k)+2]);assert(r.vote<0&&a.lag()==0);}
    }
    // A fixed setting is obeyed whatever the pictures say; the measurement still runs.
    {FortyAlign a;float dx=0,dy=0;unsigned votes=0;
        for(int k=0;k<40;++k){dx+=step(k).first;dy+=step(k).second;const auto r=a.onPicture(picture(dx,dy),all[size_t(k)+2],0);votes+=r.vote==2;assert(r.lag==0&&a.pick()==all[size_t(k)+2]);}
        assert(votes>=10);}
    // A break keeps what was learned; a full reset forgets it.
    {FortyAlign a;float dx=0,dy=0;
        for(int k=0;k<40;++k){dx+=step(k).first;dy+=step(k).second;a.onPicture(picture(dx,dy),all[size_t(k)+2]);}
        assert(a.lag()==2);a.restart();assert(a.lag()==2&&!a.pick());a.reset();assert(a.lag()==0);}
    std::puts("PASS: data sent with its own picture, one or two pictures early is recognised from the pictures and followed when it changes; still or steady scenes change nothing; torn groups, fixed setting, breaks and reset");
}

/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Host test of the size-mismatch rule in V2Gate (ExtGuideV2.h): data pictures the console scaled (wrong output size) are held,
// and a GAME picture can never be frozen by the rule. Synthetic sample sequences through the gate, as the engine calls it.
// Build: cl /EHsc /O2 /std:c++20 /I <veyra>\include sizerule_test.cpp      Exit code 0 = pass.
#include <cstdio>
#include <random>
#include "veyra/pipeline/ExtGuideV2.h"
using namespace veyra::extguide;
static int bad=0;
#define CHECK(c,msg) do{if(!(c)){++bad;printf("FAIL: %s\n",msg);}}while(0)
static const int64_t tick=166833;
struct Run{V2Gate g;int64_t now=0;uint64_t slot=0;uint64_t gameHeld=0,dataShown=0,consecutive=0;bool lastWasRule=false;
    // kind: 'G' colourful game picture, 'g' grey textured game picture, 'S' scaled data (grey, no header, decider does not know it),
    //       'D' readable data (header), 'C' covered data the decider drops (grey, no header)
    bool step(char kind,bool dataOn){const uint64_t before=g.mismatchHeld;
        const bool grey=kind!='G',header=kind=='D',drop=kind=='D'||kind=='C';
        const double gf=kind=='t'?0.60:grey?1.0:0.1,sd=kind=='t'?200.0:grey?120.0:90.0;   // 't': a tinted, contrasty game picture (not colour-neutral)
        const bool held=g.isData(now,slot,header,false,drop,gf,sd,dataOn);
        const bool rule=g.mismatchHeld!=before;if(rule&&lastWasRule)++consecutive;lastWasRule=rule;
        if(kind=='G'||kind=='g'||kind=='t')gameHeld+=held;if(kind=='S')dataShown+=!held;
        now+=tick;++slot;return held;}
};
int main(){
    {Run r;for(int k=0;k<300;++k){r.step('G',true);r.step('S',true);}                 // the case: scaled data, colourful game, 10 s
     CHECK(r.gameHeld==0,"a game picture was held next to scaled data");CHECK(r.dataShown<=1+300-V2Gate::kMismatchCap,"scaled data shown before the cap");
     CHECK(r.g.mismatchHeld==V2Gate::kMismatchCap,"the cap");CHECK(r.g.sizeMismatch(),"evidence not reached");CHECK(r.consecutive==0,"two slots in a row");
     printf("scaled data, colourful game: game pictures held %llu, scaled data shown %llu of 300 (1 before the rhythm shows, the rest after the cap of %llu)\n",
         (unsigned long long)r.gameHeld,(unsigned long long)r.dataShown,(unsigned long long)V2Gate::kMismatchCap);}
    {Run r;for(int k=0;k<8;++k){r.step('G',true);r.step('S',true);}CHECK(r.g.sizeMismatch()==false||r.g.mismatchSeen>=8,"evidence count");
     Run q;for(int k=0;k<4;++k){q.step('G',true);q.step('S',true);}CHECK(!q.g.sizeMismatch(),"heartbeat would stop after too little evidence");}
    {Run r;for(int k=0;k<300;++k){r.step('g',true);r.step('S',true);}                 // grey game scene + scaled data: nothing may be held
     CHECK(r.g.mismatchHeld==0&&r.gameHeld==0,"grey game scene: something was held");}
    {Run r;for(int k=0;k<600;++k){r.step('G',false);r.step('S',false);}               // helper does not report data on: rule off
     CHECK(r.g.mismatchHeld==0&&r.gameHeld==0,"rule acted without the helper reporting data on");}
    {Run r;for(int k=0;k<600;++k){r.step('G',true);r.step('D',true);}                 // normal readable data
     CHECK(r.g.mismatchHeld==0&&r.gameHeld==0&&!r.g.sizeMismatch(),"rule acted on readable data");}
    {Run r;for(int k=0;k<600;++k){r.step('G',true);r.step('C',true);}                 // covered data the decider drops (and format v1 data)
     CHECK(r.g.mismatchHeld==0&&r.gameHeld==0&&!r.g.sizeMismatch(),"rule acted on data the decider already drops");}
    {Run r;for(int k=0;k<300;++k){const char p=(k/7)%2?'g':'G';r.step(p,true);r.step(p,true);}   // data off, game at 30 on 60 Hz, grey scenes
     CHECK(r.g.mismatchHeld==0&&r.gameHeld==0,"game at 30 fps with grey scenes: something was held");}
    {Run r;for(int k=0;k<600;++k){r.step('G',true);r.step('t',true);}                 // tinted contrasty pictures every second slot: not this rule's business
     CHECK(r.g.mismatchHeld==0&&r.gameHeld==0,"a tinted game picture was held");}
    {std::mt19937 rng(20261128);Run r;uint64_t maxRun=0,run=0;                        // any sequence at all: never two slots in a row, never past the cap
     const char kinds[5]={'G','g','S','D','C'};
     for(int k=0;k<1000000;++k){const bool held=r.step(kinds[rng()%5],true);run=held?run+1:0;maxRun=std::max(maxRun,run);}
     CHECK(r.consecutive==0,"random: the rule held two slots in a row");CHECK(r.g.mismatchHeld<=V2Gate::kMismatchCap,"random: cap exceeded");
     printf("1,000,000 random samples with the rule armed: rule holds %llu (cap %llu), never two in a row\n",(unsigned long long)r.g.mismatchHeld,(unsigned long long)V2Gate::kMismatchCap);}
    {std::mt19937 rng(7);Run r;                                                        // grey/colour flicker game, data off but helper state stale "on"
     for(int k=0;k<100000;++k)r.step((rng()%2)?'g':'G',true);
     CHECK(r.consecutive==0&&r.g.mismatchHeld<=V2Gate::kMismatchCap,"flicker content: invariant broken");
     printf("worst case, a game flickering grey/colour while the rule is armed: at most %llu single pictures dropped in the whole run, never two in a row\n",(unsigned long long)r.g.mismatchHeld);}
    printf("size rule test: %s\n",bad?"FAIL":"PASS");return bad?1:0;
}

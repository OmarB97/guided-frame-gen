/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// feat_dump: prints everything the PC side computes from 2560x1440 P010 samples (features, thumbnail, decode), so two
// versions of ExtGuideDecider.h can be compared on the same frames. usage: feat_dump DIR FIRST LAST
#include "veyra/pipeline/ExtGuideDecider.h"
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace veyra::extguide;
static uint64_t fnv(const void* p,size_t n){uint64_t h=1469598103934665603ull;const uint8_t* b=static_cast<const uint8_t*>(p);for(size_t i=0;i<n;++i){h^=b[i];h*=1099511628211ull;}return h;}
int main(int argc,char** argv){
    if(argc<4)return 2;const std::string dir=argv[1];std::vector<uint8_t> b(size_t(kW)*kH*3);
    for(int i=atoi(argv[2]);i<=atoi(argv[3]);++i){
        FILE* f=fopen((dir+"/"+std::to_string(i)+".raw").c_str(),"rb");if(!f){printf("%d missing\n",i);continue;}
        const size_t n=fread(b.data(),1,b.size(),f);fclose(f);if(n!=b.size()){printf("%d short\n",i);continue;}
        P010View v;v.y=b.data();v.yStride=kW*2;v.uv=b.data()+size_t(kW)*kH*2;v.uvStride=kW*2;v.w=kW;v.h=kH;
        const Feat ft=features(v);double s=0;for(float x:ft.sig)s+=x;
        const auto th=thumb(v);const auto g=decode(v);
        printf("%d kind=%d like=%d gf=%.17g sd=%.17g al=%.17g sig=%.17g sigh=%016llx thumb=%016llx",i,int(ft.kind),int(ft.like()),ft.gf,ft.sd,ft.al,s,
            (unsigned long long)fnv(ft.sig.data(),ft.sig.size()*sizeof(float)),(unsigned long long)(th?fnv(th->y.data(),th->y.size()*2):0));
        if(g)printf(" mv=%016llx z=%016llx mean=%.9g moving=%u invalid=%u",(unsigned long long)fnv(g->mv.data(),g->mv.size()*4),(unsigned long long)fnv(g->depth.data(),g->depth.size()*4),g->meanAbs,g->moving,g->invalid);
        printf("\n");
    }
    return 0;
}

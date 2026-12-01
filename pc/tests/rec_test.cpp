/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Host test of the event recorder (ExtGuideV2.h, class Recorder): fills it with synthetic samples, checks the once-per-interval
// rule, prints the start of the report and writes the thumbnail sheet to rec_test.pgm (480 x 192, 8-bit grey).
// Build: any C++20 compiler with the patched tree's include directory on the include path. Exit code 0 = pass.
#include <cstdio>
#include <cwchar>
#ifndef _WIN32
#include "receiver_test_crt.h"
#endif
#include "veyra/pipeline/ExtGuideV2.h"
using namespace veyra::extguide;
int main(){
    Recorder r; if(r.report().size()!=0) return 1;
    for(int i=0;i<150;++i){Feat f; f.gf=(i&1)?1.0:0.1; f.sd=(i&1)?200:80; f.al=(i&1)?0.99:0.5; f.kind=(i&1)?Kind::Data:Kind::Picture;
        for(size_t k=0;k<f.sig.size();++k) f.sig[k]=float(((i&1)?((k%40)<20?200:800):((k/40)*40))+i);
        r.add(uint64_t(147000+i),(i==77)?nullptr:&f,(i&1)!=0,true,i>100,true,false,1);}
    if(!r.due(1000000000)) return 2; if(r.due(1000000001)) return 3; if(!r.due(1000000000+100000000)) return 4;
    const std::string s=r.report(); const auto img=r.sheet();
    printf("events %llu, report %zu chars, sheet %zu bytes, starts %.2s\n%.180s\n",(unsigned long long)r.events(),s.size(),img.size(),(const char*)img.data(),s.c_str());
    FILE* f=fopen("rec_test.pgm","wb"); fwrite(img.data(),1,img.size(),f); fclose(f);
    return img.size()==15+480*192?0:5;
}

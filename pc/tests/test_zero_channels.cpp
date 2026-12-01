/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#include <cassert>
#include <cstdio>
#include <random>
#include "veyra/pipeline/ExtGuideSecondSlot.h"
using namespace veyra::extguide::second;
int main(){std::mt19937 gen(12040);unsigned tested=0,sentinels=0;for(unsigned mask=0;mask<8;++mask)for(unsigned run=0;run<40;++run){Tile t;t.id=uint16_t(run%2?8159:120);unsigned cells=run%2?32:64;t.stepPower=uint8_t(run%6);for(unsigned ch=0;ch<3;++ch){t.detail[ch].resize(cells*(ch==2?3:4));for(auto& q:t.detail[ch])q=(mask&(1u<<ch))?0:int16_t(ch==2?int(gen()%511)-255:int(gen()%65536)-32768);}if(run%7==0){t.ui.emplace();for(unsigned i=0;i<cells*4;++i)if(i%3){t.ui->alpha[i]=uint8_t(gen()%255+1);t.ui->hudlessRgb10[i]=gen()&0x3fffffffu;}}
auto a=encodeTile(t,88),b=encodeTile(t,88,true);assert(a&&b&&b->size()<=a->size());auto v=decodeTile(*b,88,t.id);assert(v&&v->id==t.id&&v->stepPower==t.stepPower&&v->detail==t.detail&&v->ui==t.ui);for(unsigned ch=0;ch<3;++ch){if(mask&(1u<<ch)){assert(b->at(4+ch)==255&&get16(*b,8+ch*2)==0);++sentinels;}else assert(b->at(4+ch)!=255);}auto bad=*b;bad.back()^=1;assert(!decodeTile(bad,88,t.id));++tested;}
std::vector<int16_t> allzero(256,0);auto r=encodeRice(allzero,16,true);assert(r&&r->k==255&&r->bytes.empty());Bytes nonempty{0};assert(!decodeRice(nonempty,256,255,16));assert(!decodeRice({},257,255,16));assert(!decodeRice({},256,255,17));assert(!decodeRice({},256,0,16));
std::printf("PASS zero-channel exact roundtrip=%u sentinels=%u; x/y/depth combinations,UI,bottom row,all6steps,CRC,malformed sentinel bounds\n",tested,sentinels);}

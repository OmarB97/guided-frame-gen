/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// End-to-end offline check of the console slot2 kernels (gather, encode, scan,
// copy, header CRC, wire) executed lane-by-lane from their own OpenCL sources,
// against an independent C++ gather and the shared CPU canonical encoder.
// Input: synthetic smooth motion or noise that exercises tile omission.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <random>
#include <stdexcept>
#include <string>
#include "cl_prelude.h"
#include "veyra/pipeline/ExtGuideSecondSlot.h"
namespace sc=veyra::extguide::second;
void gather_tiles(const uint8* descriptors,uchar* out,uint* offsets,uint frameLo,uint frameHi);
void encode_tiles(const uchar* input,const uint* offsets,uint* output,uint frameLo,uint frameHi,uint inputBytes,uint baseBound);
void scan_tiles(const uint* blocks,const uint* shifts,uint* packet,uint lo,uint hi,uint flags);
void copy_tiles(const uint* blocks,const uint* shifts,uint* packet,uint lo,uint hi,uint flags);
void header_crc(const uint* blocks,const uint* shifts,uint* packet,uint lo,uint hi,uint flags);
void write_wire(const uint8* descriptor,const uint* packet,uint word0,uint word1,uint word2);
static constexpr unsigned GW=2560,GH=1440,QF=11445614,SX=174763,CAP=2073248;
static std::vector<float> gMotion(GW*GH*2),gDepth(GW*GH);static std::vector<uint8_t> gWire(1920*1080);
float2 emu_motion(uint2 xy){if(xy.x>=GW||xy.y>=GH)throw std::runtime_error("motion read out of range");return HOST_F2(gMotion[(xy.y*GW+xy.x)*2],gMotion[(xy.y*GW+xy.x)*2+1]);}
float emu_depth(uint2 xy){if(xy.x>=GW||xy.y>=GH)throw std::runtime_error("depth read out of range");return gDepth[xy.y*GW+xy.x];}
void emu_store(uint2 xy,uint4 v){if(xy.x>=1920||xy.y>=1080||v.x!=v.y||v.x!=v.z||v.w||(v.x&3u)||v.x>1020)throw std::runtime_error("wire store");gWire[xy.y*1920+xy.x]=uint8_t(v.x/4);}
static uint16_t halfBits(float v){_Float16 h=(_Float16)v;uint16_t b;std::memcpy(&b,&h,2);return b;}
static float halfFloat(uint16_t b){_Float16 h;std::memcpy(&h,&b,2);return float(h);}
static unsigned depthCode(float v){uint16_t h=halfBits(v);return (h&0x4000u)?255u:((h+32u)>>6)&255u;}
static uint32_t code12(float v){return ((halfBits(v)+8u)>>4)&4095u;}
static float baseMotion(float v){return halfFloat(uint16_t(code12(v)<<4));}
static uint32_t mix(uint32_t v){return sc::fingerprintMix(v);}
static void put16(std::vector<uint8_t>& b,size_t at,unsigned v){b[at]=uint8_t(v);b[at+1]=uint8_t(v>>8);}
static unsigned siteX(unsigned gx,unsigned dx){return ((gx*2+dx)*SX)>>17;}
static unsigned siteY(unsigned gy,unsigned dy){return ((gy*2+dy)*SX)>>17;}
// ---- independent reference gather (spec: stepPower from the tile's largest anchor |motion|) ----
struct Ref { std::vector<uint8_t> qf;std::vector<uint32_t> offsets,words;std::vector<sc::Tile> tiles;std::array<unsigned,6> steps{}; };
static Ref refGather(uint32_t frameLo){
    Ref r;r.qf.assign(QF,0);r.offsets.assign(8160*3,0);r.words.assign(960*540,0);r.tiles.resize(8160);
    std::memcpy(r.qf.data(),"QF40",4);for(int i=0;i<4;++i)r.qf[4+i]=uint8_t(frameLo>>(8*i));put16(r.qf,12,8160);
    for(unsigned tile=0;tile<8160;++tile){
        const unsigned tx=tile%120,ty=tile/120,cells=ty==67?32:64;
        const size_t source=14+(tile<8040?size_t(tile)*1413:size_t(8040)*1413+size_t(tile-8040)*709);
        r.offsets[tile]=uint32_t(source);put16(r.qf,source,tile);put16(r.qf,source+2,cells*4);
        float mag=0;
        for(unsigned c=0;c<cells;++c){const unsigned gx=tx*8+c%8,gy=ty*8+c/8,by=(gy==0&&gx<352)?1:gy;
            const size_t a=(size_t((by*SX)>>16)*GW+((gx*SX)>>16))*2;mag=std::max({mag,std::fabs(gMotion[a]),std::fabs(gMotion[a+1])});}
        int e=0;std::frexp(mag,&e);const int lg=mag>0?e-1:-127;const unsigned step=unsigned(std::clamp(lg-5,0,5));
        r.qf[source+4]=uint8_t(step<<4);++r.steps[step];
        const float scale=std::ldexp(8.0f,-int(step));
        auto& t=r.tiles[tile];t.id=uint16_t(tile);t.stepPower=uint8_t(step);t.detail[0].assign(cells*4,0);t.detail[1].assign(cells*4,0);t.detail[2].assign(cells*3,0);
        bool bad=false;uint32_t lo=0,hi=0;
        for(unsigned c=0;c<cells;++c){
            const unsigned gx=tx*8+c%8,gy=ty*8+c/8,by=(gy==0&&gx<352)?1:gy;
            const size_t a=size_t((by*SX)>>16)*GW+((gx*SX)>>16);
            const float ax=gMotion[a*2],ay=gMotion[a*2+1],bx=baseMotion(ax),byv=baseMotion(ay);const unsigned bz=depthCode(gDepth[a]);
            const uint32_t word=(code12(ax)<<20)|(code12(ay)<<8)|bz;r.words[gy*960+gx]=word;
            const uint32_t index=gy*960+gx;lo^=mix(word^(index*0x9e3779b9u));hi^=mix(((word<<13)|(word>>19))^(index*0x85ebca6bu)^0xc2b2ae35u);
            for(unsigned s=0;s<4;++s){
                const unsigned dx=(s==1||s==2),dy=(s==1||s==3);const size_t p=size_t(siteY(gy,dy))*GW+siteX(gx,dx);
                const float qx=(gMotion[p*2]-bx)*scale,qy=(gMotion[p*2+1]-byv)*scale;
                if(!std::isfinite(qx)||!std::isfinite(qy)){bad=true;continue;}
                const float rx=std::nearbyint(qx),ry=std::nearbyint(qy);
                if(rx<-32768||rx>32767||ry<-32768||ry>32767){bad=true;continue;}
                const int ix=int(rx),iy=int(ry);
                put16(r.qf,source+5+(s*cells+c)*2,uint16_t(ix));put16(r.qf,source+5+cells*8+(s*cells+c)*2,uint16_t(iy));
                t.detail[0][s*cells+c]=int16_t(ix);t.detail[1][s*cells+c]=int16_t(iy);
                if(s){const int dz=int(depthCode(gDepth[p]))-int(bz);put16(r.qf,source+5+cells*16+((s-1)*cells+c)*2,uint16_t(dz));t.detail[2][(s-1)*cells+c]=int16_t(dz);}
            }
        }
        r.offsets[8160+tile*2]=lo;r.offsets[8161+tile*2]=hi;
        if(bad){put16(r.qf,source+2,0);for(auto& ch:t.detail)std::fill(ch.begin(),ch.end(),0);}  // failed tile: count 0, absent
    }
    return r;
}
static void shiftTable(uint32_t* table){   // CRC-32C zero-byte shift matrices
    uint32_t prior[32],next[32];
    auto times=[](const uint32_t* m,uint32_t v){uint32_t o=0;for(unsigned i=0;v;++i,v>>=1)if(v&1u)o^=m[i];return o;};
    for(unsigned b=0;b<32;++b){uint32_t c=1u<<b;for(unsigned i=0;i<8;++i)c=(c>>1)^((c&1u)?0x82f63b78u:0);prior[b]=c;}
    for(unsigned k=0;k<16;++k){for(unsigned b=0;b<32;++b)table[k*32+b]=prior[b];for(unsigned b=0;b<32;++b)next[b]=times(prior,prior[b]);for(unsigned b=0;b<32;++b)prior[b]=next[b];}
}
static void dispatch(unsigned gx,unsigned gy,const std::function<void()>& k){for(unsigned y=0;y<gy;++y)for(unsigned x=0;x<gx;++x)emu::group(x,y,k);}
static void fail(const std::string& m){throw std::runtime_error(m);}
// A smooth background pans behind a nearer moving disc. A still corner supplies
// zero-detail tiles; a still plane supplies a zero-tile packet.
static void synthSmooth(unsigned time, bool still){
    for(unsigned y=0;y<GH;++y)for(unsigned x=0;x<GW;++x){
        const size_t p=size_t(y)*GW+x;
        const bool corner=x<320&&y<320;
        const bool near=std::hypot(float(x)-(900.f+time*60.f),float(y)-720.f)<260.f;
        const float mx=near?-9.f:3.f+float(y)/GH;
        gMotion[p*2]=still||corner?0.f:halfFloat(halfBits(mx));
        gMotion[p*2+1]=still||corner?0.f:halfFloat(halfBits(near?1.25f:0.f));
        gDepth[p]=halfFloat(uint16_t((still?64:near?160:64)<<6));
    }
}
// Noise picture: fast pan with per-texel jitter (huge residuals) and depth steps.
static void synthNoise(uint32_t seed){
    std::mt19937 g(seed);std::uniform_real_distribution<float> j(-6.f,6.f);
    for(unsigned y=0;y<GH;++y)for(unsigned x=0;x<GW;++x){const size_t p=size_t(y)*GW+x;
        const float pan=40.f+90.f*float(x)/GW;gMotion[p*2]=halfFloat(halfBits(pan+j(g)));gMotion[p*2+1]=halfFloat(halfBits(-20.f+j(g)));
        const bool person=std::hypot(float(x)-1280.f,float(y)-720.f)<300.f;gDepth[p]=halfFloat(uint16_t((person?200:60+(y*7/GH))<<6));}
}
int main(int argc,char**argv)try{
    if(argc!=3){std::fprintf(stderr,"usage: emulator (noise:SEED|smooth:TIME|still) frameNumber\n");return 2;}
    const std::string what=argv[1];const uint32_t frameLo=uint32_t(std::stoul(argv[2]));
    if(what.rfind("noise:",0)==0)synthNoise(uint32_t(std::stoul(what.substr(6))));
    else if(what.rfind("smooth:",0)==0)synthSmooth(unsigned(std::stoul(what.substr(7))),false);
    else if(what=="still")synthSmooth(0,true);
    else fail("unknown synthetic scene");
    auto ref=refGather(frameLo);
    std::vector<uint8_t> qf(QF+64,0xa5);std::vector<uint32_t> offsets(8160*3,0xdeadbeef),blocks((32768+8160*4096)/4,0xcdcdcdcd),packet(2073344/4,0x77777777),shifts(512);
    shiftTable(shifts.data());uint8 desc[2]{};
    auto t0=std::chrono::steady_clock::now();
    dispatch(120,68,[&]{gather_tiles(desc,qf.data(),offsets.data(),frameLo,0);});
    // QF40 records (sources the encoder reads) and the per-tile base hashes.
    for(unsigned t=0;t<8160;++t){if(offsets[t]!=ref.offsets[t]||offsets[8160+t*2]!=ref.offsets[8160+t*2]||offsets[8161+t*2]!=ref.offsets[8161+t*2])fail("gather offsets/hash tile "+std::to_string(t));
        const unsigned n=t/120==67?709:1413;if(std::memcmp(qf.data()+ref.offsets[t],ref.qf.data()+ref.offsets[t],n)){for(unsigned i=0;i<n;++i)if(qf[ref.offsets[t]+i]!=ref.qf[ref.offsets[t]+i]){std::fprintf(stderr,"byte %u gpu=%02x ref=%02x\n",i,qf[ref.offsets[t]+i],ref.qf[ref.offsets[t]+i]);break;}fail("gather record tile "+std::to_string(t));}}
    if(std::memcmp(qf.data(),ref.qf.data(),14))fail("gather QF header");
    dispatch(120,68,[&]{encode_tiles(qf.data(),offsets.data(),blocks.data(),frameLo,0,QF,1);});
    // Canonical CPU expectation from the reference tiles.
    sc::FrameInfo info;info.sourceFrame=frameLo;info.baseBound=true;info.baseFingerprint=sc::baseFingerprint(ref.words);
    if(blocks[8160]!=uint32_t(info.baseFingerprint)||blocks[8161]!=uint32_t(info.baseFingerprint>>32))fail("base fingerprint");
    unsigned present=0,edge=0;
    for(unsigned t=0;t<8160;++t){
        const auto& tile=ref.tiles[t];bool zero=true;for(auto& ch:tile.detail)for(auto v:ch)zero=zero&&v==0;
        if(zero){if(blocks[t])fail("tile should be absent "+std::to_string(t));continue;}
        auto rec=sc::encodeTile(tile,frameLo,true,true);if(!rec)fail("cpu encode");
        const uint32_t want=uint32_t(rec->size())|(uint32_t(sc::tilePriority(tile,unsigned(rec->size()),frameLo))<<16);
        if(blocks[t]!=want){char b[128];std::snprintf(b,sizeof b,"length/priority tile %u gpu=%08x cpu=%08x",t,blocks[t],want);fail(b);}
        if(std::memcmp(reinterpret_cast<const uint8_t*>(blocks.data())+32768+size_t(t)*4096,rec->data(),rec->size()))fail("block bytes tile "+std::to_string(t));
        ++present;edge+=(want>>23)&1;
    }
    dispatch(128,1,[&]{scan_tiles(blocks.data(),shifts.data(),packet.data(),frameLo,0,2);});
    dispatch(120,68,[&]{copy_tiles(blocks.data(),shifts.data(),packet.data(),frameLo,0,2);});
    dispatch(1,1,[&]{header_crc(blocks.data(),shifts.data(),packet.data(),frameLo,0,2);});
    auto fit=sc::encodeFrameFit(ref.tiles,info);if(!fit)fail("cpu fit");
    if(what.rfind("noise:",0)==0 && !fit->omitted)fail("noise did not exercise overflow");
    if(what.rfind("smooth:",0)==0 && (fit->omitted||!present||present==8160))fail("smooth scene must fit with some zero tiles");
    if(what=="still" && (present||fit->present||fit->omitted))fail("still scene must have zero tiles");
    const uint8_t* got=reinterpret_cast<const uint8_t*>(packet.data());
    if(std::memcmp(got,fit->packet.data(),fit->packet.size()))fail("packet differs from canonical");
    for(size_t i=fit->packet.size();i<CAP;++i)if(got[i])fail("packet tail not zero");
    const uint32_t w0=0xd7480000u|0x1234,w1=0x5a5a0f0fu,w2=0x0d00a000u|(frameLo&255)<<16;
    for(unsigned gy=0;gy<135;++gy)for(unsigned gx=0;gx<240;++gx){emu::st().gx=gx;emu::st().gy=gy;for(unsigned l=0;l<64;++l){emu::st().current=l;write_wire(desc,packet.data(),w0,w1,w2);}}
    for(unsigned i=0;i<96;++i){const uint32_t w=i<32?w0:i<64?w1:w2;if(gWire[i]!=((w>>(31-(i&31)))&1u)*255u)fail("wire header bit");}
    for(unsigned i=96;i<352;++i)if(gWire[i]!=i-96)fail("wire ramp");
    for(size_t i=0;i<1920*1080-352;++i)if(gWire[352+i]!=got[i])fail("wire payload byte "+std::to_string(i));
    auto dec=sc::decodeFrame(fit->packet,info);if(!dec)fail("cpu decode envelope");
    for(unsigned t=0;t<8160;++t){if(bool(dec->tiles[t])!=bool(fit->kept[t]))fail("decode presence");
        if(fit->kept[t]&&(dec->tiles[t]->detail!=ref.tiles[t].detail||dec->tiles[t]->stepPower!=ref.tiles[t].stepPower))fail("decoded values");}
    const double sec=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
    std::printf("PASS %s frame=%u: gather records+hashes, encode blocks+length|priority words, fingerprint, scan/copy/CRC packet and wire byte-identical to canonical; "
        "wanted=%llu sent=%zu present=%u omitted=%u (silhouette omitted %u, threshold %u) nonzeroTiles=%u silhouetteTiles=%u steps p0..p5=%u/%u/%u/%u/%u/%u phases=%llu (%.1fs)\n",
        what.c_str(),frameLo,(unsigned long long)fit->wanted,fit->packet.size(),fit->present,fit->omitted,fit->omittedEdge,fit->threshold,present,edge,
        ref.steps[0],ref.steps[1],ref.steps[2],ref.steps[3],ref.steps[4],ref.steps[5],(unsigned long long)emu::st().phases,sec);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"FAIL %s\n",e.what());return 1;}

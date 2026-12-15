/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// End-to-end offline check of the console slot2 kernels (gather, encode, scan,
// copy, header CRC, wire) executed lane-by-lane from their own OpenCL sources,
// against an independent C++ gather and the shared CPU canonical encoder.
// Input: synthetic smooth motion or noise that exercises tile omission.
// Built a second time from the kernels of the build that can also send EGS5
// (-DS2_TWO_PICKS=1): the same check with the EGS4 packet (third argument 4),
// and the EGS5 packet against encodeFrame5 (third argument 5).
// Built a third time from the kernels of the build that also sends HUD records
// (-DS2_TWO_PICKS=1 -DS2_HUD=1): 4 and 5 as before, and hud:KIND, the EGS5 packet
// with HUD records against encodeFrame5Hud. KIND: none (asked for, the picture not
// bound), empty, game (a made-up HUD), big (1.5 MB of HUD: fits beside a calm scene,
// all interface over the noise scene), full (HUD edge to edge: all interface).
// Built a fourth time from the kernels of the scene build (-DS2_TWO_PICKS=1 -DS2_HUD=1 -DS2_SCENE=1): everything
// of the third build with the same packets, and hud:KIND:MODE with the console's mode word given (31 and 63: the
// game's picture without the HUD is bound as well; 63: pick pictures without the HUD are asked for), or
// hud:KIND:MODE:COUNT with the count the pieces pass's first run leaves for this frame as well (it runs before the
// scan). The scan then sets bit 2 of byte 48 only for 63, never with all interface and never with a count of the
// frame over S2_CHECK_LIMIT, and writes the running total of the pieces pass's check (the word the encoder must
// leave alone, this frame's count in it) into bytes 56..59 when bit 4 is set. The pieces pass of that build:
// emu_pick.cpp (first argument "pick").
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
#ifdef S2_HUD
void encode_tiles(const uchar* input,const uint* offsets,uint* output,uint frameLo,uint frameHi,uint inputBytes,uint baseBound,const uint8* hud);
#else
void encode_tiles(const uchar* input,const uint* offsets,uint* output,uint frameLo,uint frameHi,uint inputBytes,uint baseBound);
#endif
void scan_tiles(const uint* blocks,const uint* shifts,uint* packet,uint lo,uint hi,uint flags);
void copy_tiles(const uint* blocks,const uint* shifts,uint* packet,uint lo,uint hi,uint flags);
void header_crc(const uint* blocks,const uint* shifts,uint* packet,uint lo,uint hi,uint flags);
void write_wire(const uint8* descriptor,const uint* packet,uint word0,uint word1,uint word2);
#ifdef S2_SCENE
int pick_main(int argc,char** argv);
#endif
static constexpr unsigned GW=2560,GH=1440,QF=11445614,SX=174763,CAP=2069152,WIRE=2073248;   // CAP: the packet's room; WIRE: the bytes behind the header row, of which the last 4,096 are the camera
static std::vector<float> gMotion(GW*GH*2),gDepth(GW*GH);static std::vector<uint8_t> gWire(1920*1080);
float2 emu_motion(uint2 xy){if(xy.x>=GW||xy.y>=GH)throw std::runtime_error("motion read out of range");return HOST_F2(gMotion[(xy.y*GW+xy.x)*2],gMotion[(xy.y*GW+xy.x)*2+1]);}
float emu_depth(uint2 xy){if(xy.x>=GW||xy.y>=GH)throw std::runtime_error("depth read out of range");return gDepth[xy.y*GW+xy.x];}
void emu_store(uint2 xy,uint4 v){if(xy.x>=1920||xy.y>=1080||v.x!=v.y||v.x!=v.z||v.w||(v.x&3u)||v.x>1020)throw std::runtime_error("wire store");gWire[xy.y*1920+xy.x]=uint8_t(v.x/4);}
// The game's HUD picture: 3840 x 2160, R | G << 8 | B << 16 | A << 24. Read only when it is bound.
static constexpr unsigned HW=3840,HH=2160;static std::vector<uint32_t> gHud;static bool gHudBound=false;static uint64_t gHudReads=0;
float4 emu_hud(uint2 xy){
    if(!gHudBound)throw std::runtime_error("HUD picture read while it is not bound");
    if(xy.x>=HW||xy.y>=HH)throw std::runtime_error("HUD read out of range");
    const uint32_t p=gHud[size_t(xy.y)*HW+xy.x];++gHudReads;float4 v;
    v.x=float(p&255u)/255.0f;v.y=float((p>>8)&255u)/255.0f;v.z=float((p>>16)&255u)/255.0f;v.w=float(p>>24)/255.0f;return v;
}
static void hudRect(unsigned x0,unsigned y0,unsigned x1,unsigned y1,const std::function<uint32_t(unsigned,unsigned)>& f){
    for(unsigned y=y0;y<y1&&y<HH;++y)for(unsigned x=x0;x<x1&&x<HW;++x)gHud[size_t(y)*HW+x]=f(x,y);
}
static void synthHud(const std::string& kind){
    gHud.assign(size_t(HW)*HH,0);std::mt19937 g(77);
    auto noise=[&](unsigned,unsigned){return uint32_t(g())|0x01000000u;};
    if(kind=="empty"||kind=="none")return;
    if(kind=="full"){hudRect(0,0,HW,HH,noise);return;}
    // A map disc with a soft edge and a picture inside, a dark panel with thin bright strokes, noise that is and
    // is not on tile edges, values under a see-through value of 0, the bottom row, single pixels in the corners.
    hudRect(200,1540,660,2000,[](unsigned x,unsigned y){
        const float d=std::hypot(float(x)-430.f,float(y)-1770.f);if(d>=220.f)return 0u;
        const unsigned a=d<212.f?255u:unsigned((220.f-d)*31.f),c=((x/6)^(y/6))&1u?90u:(x*3+y)&255u;
        return (c*a/255u)|((c/2*a/255u)<<8)|(((255u-c)*a/255u)<<16)|(a<<24);});
    hudRect(3000,80,3700,200,[](unsigned,unsigned){return 0xc0101010u;});
    hudRect(3100,100,3600,180,[](unsigned x,unsigned y){return (x%3==0&&y%7<5)?0xffffffffu:0xc0101010u;});
    hudRect(1800,1000,1864,1064,noise);hudRect(640,640,672,672,noise);
    hudRect(2000,300,2100,340,[](unsigned,unsigned){return 0x00123456u;});gHud[size_t(320)*HW+2050]=0x01123456u;
    hudRect(100,2150,1000,HH,[](unsigned,unsigned){return 0xff2040c0u;});hudRect(2000,2144,2100,HH,noise);
    gHud[HW-1]=0x80ffffffu;gHud[size_t(HH-1)*HW]=0xff0000ffu;gHud[size_t(HH-1)*HW+HW-1]=0x40004000u;
    // big: five tile rows of noise as well.
    if(kind=="big")hudRect(0,640,HW,800,noise);
    else if(kind!="game")throw std::runtime_error("unknown HUD kind");
}
static std::vector<sc::HudPicks> hudPicks(uint32_t frame){
    std::vector<sc::HudPicks> out(8160);
    for(unsigned t=0;t<8160;++t){
        sc::HudPicks picks(sc::tileCells(t)*8);uint32_t seen=0;
        for(unsigned c=0;c<sc::tileCells(t);++c)for(unsigned j=0;j<8;++j){
            unsigned x,y;sc::hudPickXY(t,c,j,frame,x,y);if(x>=HW||y>=HH)throw std::runtime_error("pick out of range");
            picks[c*8+j]=gHud[size_t(y)*HW+x];seen|=picks[c*8+j]>>24;
        }
        if(seen)out[t]=std::move(picks);
    }
    return out;
}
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
static unsigned got48(const uint32_t* packet){return packet[12]&255u;}
static std::string hex8(uint32_t v){char b[12];std::snprintf(b,sizeof b,"%08x",v);return b;}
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
#ifdef S2_SCENE
    if(argc>=2&&std::string(argv[1]).rfind("pick",0)==0)return pick_main(argc,argv);
#endif
    if(argc!=3&&argc!=4){std::fprintf(stderr,"usage: emulator (noise:SEED|smooth:TIME|still) frameNumber [4|5|hud:KIND[:MODE[:COUNT]]]\n");return 2;}
    const std::string what=argv[1];const uint32_t frameLo=uint32_t(std::stoul(argv[2]));
    const std::string packetKind=argc==4?argv[3]:"";
    const bool hud=packetKind.rfind("hud:",0)==0,five=hud||packetKind=="5";
    std::string kind=hud?packetKind.substr(4):"";
    const size_t colon=kind.find(':');std::string modeGiven=colon==std::string::npos?"":kind.substr(colon+1);
    if(colon!=std::string::npos)kind.resize(colon);
    // The scene build, hud:KIND:MODE:COUNT: what its pieces pass, which runs before the scan, counted as off in this
    // frame. The scan must set bit 2 of byte 48 only up to its limit of 6,000 (written out here once more).
    const size_t colon2=modeGiven.find(':');const std::string countGiven=colon2==std::string::npos?"":modeGiven.substr(colon2+1);
    if(colon2!=std::string::npos)modeGiven.resize(colon2);
    const uint32_t frameCount=countGiven.empty()?0u:uint32_t(std::stoul(countGiven));
#ifndef S2_SCENE
    if(!countGiven.empty())fail("these kernels know no count of the frame");
#endif
#ifndef S2_HUD
    if(hud)fail("these kernels send no HUD records");
#endif
    // The mode word of the console: 1 = EGS4, 3 = EGS5, bit 2 = HUD records asked for, bit 3 = the HUD picture bound.
    // The scene build: bit 4 = the game's picture without the HUD is bound as well, bit 5 = pick pictures without
    // the HUD are asked for.
    const uint32_t mode=!hud?(five?3u:1u):!modeGiven.empty()?uint32_t(std::stoul(modeGiven)):kind=="none"?7u:15u;
    if(hud&&((mode&7u)!=7u||mode>63u||((mode&8u)!=0u)==(kind=="none")))fail("mode word and HUD kind do not go together");
#ifndef S2_SCENE
    if(mode>15u)fail("these kernels know no mode word above 15");
#endif
    std::vector<sc::HudPicks> picks(8160);
    if(hud){synthHud(kind);gHudBound=kind!="none";if(gHudBound)picks=hudPicks(frameLo);}
#ifndef S2_TWO_PICKS
    if(argc==4)fail("these kernels send EGS4 only");
#endif
    if(what.rfind("noise:",0)==0)synthNoise(uint32_t(std::stoul(what.substr(6))));
    else if(what.rfind("smooth:",0)==0)synthSmooth(unsigned(std::stoul(what.substr(7))),false);
    else if(what=="still")synthSmooth(0,true);
    else fail("unknown synthetic scene");
    auto ref=refGather(frameLo);
    // The blocks and the offsets are one piece of memory, as on the console: the offsets begin where the blocks end.
    constexpr size_t blockWords=(32768+8160*4096)/4;
    std::vector<uint8_t> qf(QF+64,0xa5);std::vector<uint32_t> storage(blockWords+8160*3,0xcdcdcdcd),packet(2073344/4,0x77777777),shifts(512);
    uint32_t* const blocks=storage.data();uint32_t* const offsets=blocks+blockWords;
    shiftTable(shifts.data());uint8 desc[40]{};   // the descriptor, then the camera at +0x3c0 (word 240): 320 bytes of a pattern
    for(unsigned i=240;i<320;++i)reinterpret_cast<uint32_t*>(desc)[i]=0x9e3779b1u*(i+1)^0x5bd1e995u*(frameLo+7);
    // The 32 words behind the encoder's directory. The last is the running total of the scene build's check: its
    // encoder must leave it alone, every other build's encoder clears it with the rest.
    constexpr uint32_t totalBefore=0xfedcba98u;blocks[8160+31]=totalBefore;
    auto t0=std::chrono::steady_clock::now();
    dispatch(120,68,[&]{gather_tiles(desc,qf.data(),offsets,frameLo,0);});
    // QF40 records (sources the encoder reads) and the per-tile base hashes.
    for(unsigned t=0;t<8160;++t){if(offsets[t]!=ref.offsets[t]||offsets[8160+t*2]!=ref.offsets[8160+t*2]||offsets[8161+t*2]!=ref.offsets[8161+t*2])fail("gather offsets/hash tile "+std::to_string(t));
        const unsigned n=t/120==67?709:1413;
        if(std::memcmp(qf.data()+ref.offsets[t],ref.qf.data()+ref.offsets[t],n)){
            for(unsigned i=0;i<n;++i)if(qf[ref.offsets[t]+i]!=ref.qf[ref.offsets[t]+i]){std::fprintf(stderr,"byte %u gpu=%02x ref=%02x\n",i,qf[ref.offsets[t]+i],ref.qf[ref.offsets[t]+i]);break;}
            fail("gather record tile "+std::to_string(t));}}
    if(std::memcmp(qf.data(),ref.qf.data(),14))fail("gather QF header");
#ifdef S2_TWO_PICKS
    // The base words the gather left for the coarse records: the last 256 bytes of every block.
    for(unsigned t=0;t<8160;++t)for(unsigned c=0;c<sc::tileCells(t);++c)
        if(blocks[8192+size_t(t)*1024+960+c]!=ref.words[sc::tileCellIndex(t,c)])fail("gather base word tile "+std::to_string(t));
#endif
#ifdef S2_HUD
    uint8 hudDesc[1]{};
    dispatch(120,68,[&]{encode_tiles(qf.data(),offsets,blocks,frameLo,0,QF,mode,hudDesc);});
    if(!(mode&8u)&&gHudReads)fail("the HUD picture was read without being asked for");
#else
    dispatch(120,68,[&]{encode_tiles(qf.data(),offsets,blocks,frameLo,0,QF,mode);});
#endif
#ifdef S2_SCENE
    constexpr uint32_t totalAfter=totalBefore;
#else
    constexpr uint32_t totalAfter=0;
#endif
    if(blocks[8160+31]!=totalAfter)fail("the last word behind the directory after the encoder");
    for(unsigned i=3;i<31;++i)if(blocks[8160+i])fail("a word behind the directory was not cleared");
#ifdef S2_SCENE
    // The pieces pass's first run comes here, between the encoder and the scan (emu_pick.cpp runs the program): it
    // adds its count of this frame to the frame's own word, which the encoder has just cleared, and to the total.
    if(mode&16u){blocks[8160+30]+=frameCount;blocks[8160+31]+=frameCount;}
    else if(frameCount)fail("a count of the frame without the picture without the HUD");
#endif
#ifdef S2_TWO_PICKS
    if(blocks[8162]!=mode)fail("the mode word behind the fingerprint");
#endif
    // Canonical CPU expectation from the reference tiles.
    sc::FrameInfo info;info.sourceFrame=frameLo;info.baseBound=true;info.baseFingerprint=sc::baseFingerprint(ref.words);
    if(blocks[8160]!=uint32_t(info.baseFingerprint)||blocks[8161]!=uint32_t(info.baseFingerprint>>32))fail("base fingerprint");
    unsigned present=0,edge=0,hudBlockTiles=0;uint64_t coarseBytes=0,hudBlockBytes=0;
    for(unsigned t=0;t<8160;++t){
        const auto& tile=ref.tiles[t];bool zero=true;for(auto& ch:tile.detail)for(auto v:ch)zero=zero&&v==0;
        const uint8_t* block=reinterpret_cast<const uint8_t*>(blocks)+32768+size_t(t)*4096;
        // EGS5: the coarse record comes first in the block and is there for every tile.
        sc::Bytes coarse;
        if(five){
            std::array<uint32_t,64> words{};const unsigned cells=sc::tileCells(t);
            for(unsigned c=0;c<cells;++c)words[c]=ref.words[sc::tileCellIndex(t,c)];
            auto c=sc::encodeCoarse(std::span(words).first(cells),t,frameLo,!zero,!picks[t].empty());if(!c)fail("cpu coarse");
            coarse=std::move(*c);coarseBytes+=coarse.size();
            if(std::memcmp(block,coarse.data(),coarse.size())){
                for(unsigned i=0;i<coarse.size();++i)if(block[i]!=coarse[i]){std::fprintf(stderr,"coarse byte %u gpu=%02x cpu=%02x\n",i,block[i],coarse[i]);break;}
                fail("coarse record tile "+std::to_string(t));}
        }
        uint32_t front=uint32_t(coarse.size()/4)<<24;
        // The HUD record comes next, and bit 15 of the length word says it is there.
        if(!picks[t].empty()){
            const auto layer=sc::encodeHud(picks[t],t,frameLo);if(layer.empty())fail("cpu HUD record");
            if(std::memcmp(block+coarse.size(),layer.data(),layer.size())){
                for(unsigned i=0;i<layer.size();++i)if(block[coarse.size()+i]!=layer[i]){std::fprintf(stderr,"HUD byte %u gpu=%02x cpu=%02x\n",i,block[coarse.size()+i],layer[i]);break;}
                fail("HUD record tile "+std::to_string(t));}
            front|=0x8000u;coarse.insert(coarse.end(),layer.begin(),layer.end());hudBlockBytes+=layer.size();++hudBlockTiles;
        }
        if(zero){if(blocks[t]!=front)fail("tile should have no fine record "+std::to_string(t));continue;}
        auto rec=sc::encodeTile(tile,frameLo,true,true);if(!rec)fail("cpu encode");
        const uint32_t want=uint32_t(rec->size())|(uint32_t(sc::tilePriority(tile,unsigned(rec->size()),frameLo))<<16)|front;
        if(blocks[t]!=want){char b[128];std::snprintf(b,sizeof b,"length/priority tile %u gpu=%08x cpu=%08x",t,blocks[t],want);fail(b);}
        if(std::memcmp(block+coarse.size(),rec->data(),rec->size()))fail("block bytes tile "+std::to_string(t));
        ++present;edge+=(want>>23)&1;
    }
    dispatch(128,1,[&]{scan_tiles(blocks,shifts.data(),packet.data(),frameLo,0,2);});
    dispatch(120,68,[&]{copy_tiles(blocks,shifts.data(),packet.data(),frameLo,0,2);});
    dispatch(1,1,[&]{header_crc(blocks,shifts.data(),packet.data(),frameLo,0,2);});
    // The scene build's header: pick pictures without the HUD only when the HUD picture, the picture without the
    // HUD and the asking are all there (the reference then leaves the bit out of an all-interface packet); the
    // check's total, 31 bits, when the picture without the HUD is bound.
    // The scene build's scan: the bit only for a frame whose own count is at most 6,000; the total includes it.
    const bool picksWithout=(mode&8u)&&(mode&16u)&&(mode&32u)&&frameCount<=6000u;
    const uint32_t check=(mode&16u)?((totalBefore+frameCount)&0x7fffffffu):0xffffffffu;
    auto fit=hud?sc::encodeFrame5Hud(ref.words,ref.tiles,picks,frameLo,sc::HudSource{gHudBound,1,260,6600,picksWithout,check}):
             five?sc::encodeFrame5(ref.words,ref.tiles,frameLo):sc::encodeFrameFit(ref.tiles,info);if(!fit)fail("cpu fit");
    const bool heavy=kind=="big"||kind=="full";
    if(what.rfind("noise:",0)==0 && !fit->omitted)fail("noise did not exercise overflow");
    if(what.rfind("smooth:",0)==0 && ((!heavy&&fit->omitted)||!present||present==8160))fail("smooth scene must fit with some zero tiles");
    if(what=="still" && (present||fit->present||fit->omitted))fail("still scene must have zero tiles");
    if(hud){
        // Each kind must reach its own case, or the comparison below proves less than it says.
        if(fit->hudTiles!=hudBlockTiles||fit->hudBytes!=hudBlockBytes)fail("HUD tiles counted");
        if((kind=="none"||kind=="empty")&&fit->hudTiles)fail("this kind has no HUD");
        if((kind=="game"||heavy)&&fit->hudTiles<100)fail("this kind has a HUD");
        // All interface: the HUD edge to edge, and also the big HUD over the noise scene, whose coarse records
        // leave it no room. The made-up HUD over noise fits, and fine records give way to it.
        const bool noise=what.rfind("noise:",0)==0;
        if(fit->allInterface!=(kind=="full"||(kind=="big"&&noise)))fail("all interface in the wrong case");
        if(kind=="big"&&!noise&&fit->omitted)fail("the big HUD fits beside a calm scene");
        if(fit->allInterface&&(fit->present||fit->packet.size()!=32708u+coarseBytes))fail("all interface sends coarse records only");
    }
    if(five){
        // What the PC reads back: every base word, and the fine layer of every tile that was sent.
        auto back=sc::decodeFrame5(fit->packet);
        if(!back||!back->baseOk||back->sourceFrame!=frameLo||back->base!=ref.words||back->present!=fit->present||back->leftOut!=fit->omitted)fail("EGS5 decode");
        if(back->hudKnown!=hud)fail("HUD fields");
        if(hud){
            const auto& f=back->hudFields;
            // Written out once more, value by value, for the mode words the console code can give.
            const unsigned wantBits=!gHudBound?0u:fit->allInterface?2u:(mode==63u&&frameCount<6001u)?5u:1u;
            const uint32_t wantCheck=(mode==31u||mode==63u)?((0xfedcba98u+frameCount)&0x7fffffffu):mode<=15u?0xffffffffu:check;
            if(f.bits!=wantBits||f.form!=1||f.rule!=1||f.brightness!=260||f.exponent!=6600||f.tiles!=fit->hudTiles||
               f.checkCount!=wantCheck||f.kib!=(fit->hudBytes+1023u)/1024u||back->rejectedHud)fail("HUD header fields");
            if(got48(packet.data())!=wantBits||packet[14]!=wantCheck)fail("byte 48 or bytes 56..59 of the program's packet");
            for(unsigned t=0;t<8160;++t){
                const unsigned want=picks[t].empty()?sc::kHudStateNone:fit->allInterface?sc::kHudStateLeftOut:sc::kHudStatePicks;
                if(back->hudState[t]!=want||(want==sc::kHudStatePicks&&back->hud[t]!=picks[t]))fail("decoded HUD tile "+std::to_string(t));
            }
        }
        for(unsigned t=0;t<8160;++t)
            if(bool(back->fine[t])!=bool(fit->kept[t])||(fit->kept[t]&&(back->fine[t]->detail!=ref.tiles[t].detail||back->fine[t]->stepPower!=ref.tiles[t].stepPower)))
                fail("EGS5 decoded fine tile");
    }
    const uint8_t* got=reinterpret_cast<const uint8_t*>(packet.data());
    if(std::memcmp(got,fit->packet.data(),fit->packet.size()))fail("packet differs from canonical");
    for(size_t i=fit->packet.size();i<CAP;++i)if(got[i])fail("packet tail not zero");
    const uint32_t w0=0xd7480000u|0x1234,w1=0x5a5a0f0fu,w2=0x0d00a000u|(frameLo&255)<<16;
    for(unsigned gy=0;gy<135;++gy)for(unsigned gx=0;gx<240;++gx){emu::st().gx=gx;emu::st().gy=gy;for(unsigned l=0;l<64;++l){emu::st().current=l;write_wire(desc,packet.data(),w0,w1,w2);}}
    for(unsigned i=0;i<96;++i){const uint32_t w=i<32?w0:i<64?w1:w2;if(gWire[i]!=((w>>(31-(i&31)))&1u)*255u)fail("wire header bit");}
    for(unsigned i=96;i<352;++i)if(gWire[i]!=i-96)fail("wire ramp");
    for(size_t i=0;i<CAP;++i)if(gWire[352+i]!=got[i])fail("wire payload byte "+std::to_string(i));
    {   // the camera: CAM1, the 320 bytes, the same 320 bytes, zeros; the packet buffer's bytes behind CAP (0x77) must not appear
        const uint8_t* cam=reinterpret_cast<const uint8_t*>(desc)+960;const uint8_t* tail=gWire.data()+352+CAP;
        if(std::memcmp(tail,"CAM1",4))fail("camera mark");
        if(std::memcmp(tail+4,cam,320))fail("camera first copy");
        if(std::memcmp(tail+324,cam,320))fail("camera second copy");
        for(size_t i=644;i<WIRE-CAP;++i)if(tail[i])fail("camera tail not zero at "+std::to_string(i));
        if(352+WIRE!=1920*1080)fail("wire size");
    }
    if(!five){
    auto dec=sc::decodeFrame(fit->packet,info);if(!dec)fail("cpu decode envelope");
    for(unsigned t=0;t<8160;++t){if(bool(dec->tiles[t])!=bool(fit->kept[t]))fail("decode presence");
        if(fit->kept[t]&&(dec->tiles[t]->detail!=ref.tiles[t].detail||dec->tiles[t]->stepPower!=ref.tiles[t].stepPower))fail("decoded values");}
    }
    const double sec=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
    std::printf("PASS %s frame=%u %s: gather records+hashes, encode blocks+length|priority words, fingerprint, scan/copy/CRC packet and wire byte-identical to canonical; "
        "wanted=%llu sent=%zu present=%u omitted=%u (silhouette omitted %u, threshold %u) nonzeroTiles=%u silhouetteTiles=%u steps p0..p5=%u/%u/%u/%u/%u/%u phases=%llu coarse=%llu%s (%.1fs)\n",
        what.c_str(),frameLo,hud?("EGS5 with HUD records ("+kind+")").c_str():five?"EGS5":
#ifdef S2_TWO_PICKS
        "EGS4 (kernels of the two-picks build)"
#else
        "EGS4"
#endif
        ,(unsigned long long)fit->wanted,fit->packet.size(),fit->present,fit->omitted,fit->omittedEdge,fit->threshold,present,edge,
        ref.steps[0],ref.steps[1],ref.steps[2],ref.steps[3],ref.steps[4],ref.steps[5],(unsigned long long)emu::st().phases,(unsigned long long)coarseBytes,
        hud?(" HUD tiles="+std::to_string(fit->hudTiles)+" bytes="+std::to_string(fit->hudBytes)+(fit->allInterface?" all interface":"")+" picture reads="+std::to_string(gHudReads)+
             " mode word="+std::to_string(mode)+(countGiven.empty()?"":" count of the frame="+std::to_string(frameCount))+" byte 48="+std::to_string(got48(packet.data()))+" bytes 56..59="+hex8(packet[14])+" last word after the encoder="+hex8(blocks[8160+31])).c_str():"",sec);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"FAIL %s\n",e.what());return 1;}

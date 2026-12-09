/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// The scene build's pieces pass (console/packer/slot2_pick.cl, switch values 11 to 18), run lane by lane from its
// own source against a reference that is NOT taken from that source:
//   - the mix and colour form 1: the header comment of console/packer/pieces_pick2_cs.s, in 64-bit whole numbers
//     (pick_vs_asm.py also runs the assembled pieces_pick2_cs program itself on the same picture);
//   - colour form 2 (form word bit 2, switch values 15 to 18), written out here from the picture
//     alone: a pixel of a pick picture takes the mean colour of ONE block of its group of 2 x 2 (the block at the
//     place its picture's pick has in a block) and keeps the brightness of its own mix;
//   - the pick under HUD: "Frames A and B" of docs/data-format.md (the matrix Mscene) and SMPTE ST 2084
//     from its rational constants, in double precision, 10 bits, WITHOUT the floor of 0.00264 nits;
//   - the check: blend rule 1 of docs/data-format.md (white 260 nits, exponent 0.66, the floor), a HUD pixel more
//     than 4 codes off the game's own in any colour counts.
// The pass runs twice in a group and tells its runs apart by the packet header: a header whose word 1 is not 0
// and whose word 2 is the frame counter of the pass's own list (word 18) is this group's own, written by the
// scan: the second run. Anything else is the first run: here the header of the group before (another counter,
// with every value of byte 48), memory never written (all zero), and word 1 zero with word 2 the counter.
// What is proven (arguments "pick exact"):
//   1. First run, not bound (mode word without bit 4): both pick pictures are the plain arithmetic bit for bit,
//      form words 2 and 3, all four pick positions and two soft sets of weights; the HUD picture and the picture
//      without the HUD are never read (the hooks stop the run), the two count words are not touched.
//   2. First run, bound, pictures without the HUD not asked for (mode word 31, values 13, 14, 17 and 18): the pictures
//      are still the plain arithmetic bit for bit, and the check's count is added to the total (word 31) and to
//      this frame's own count (word 30), the same number.
//   3. First run, mode word 63, whatever the old header says (bit 2 of byte 48 set, clear, "all interface",
//      never written): in both pictures and at every pick position, a pixel whose HUD see-through value is 0 is
//      the game's own bit for bit and every other pixel is the scene pick, within 1 code of the double-precision
//      reference; A is made of the very values of B's blocks, and every other set of weights and colour form 1
//      are exact on those values (the picture the program really used is read back through the four pick
//      positions of form word 2). The count is the same and is added once, to both words.
//   4. The count is exact: the game's picture is built so that a HUD pixel is either within 2.6 codes of rule 1 or
//      at least 5.6 codes off, by both readings of rule 1 (from the scene's light, as the program does, and from
//      the 10-bit pick, as the PC does); and, to hold the limit itself, about one in sixteen is exactly 4 codes
//      off (not counted) or exactly 5 (counted) by the program's reading, where the reference's code is certain.
//   5. Second run, the scan set bit 2 (mode word 63), or the pictures were never asked without the HUD (mode
//      words 31, 15 and 7, with either value of the bit): no picture is read, none is stored, no word changes.
//   6. Second run, mode word 63 and the scan left bit 2 clear (a count over its limit; "all interface"): both
//      pictures are stored again and are the plain arithmetic bit for bit, form words 2 and 3; the HUD picture
//      and the picture without the HUD are never read, the two count words are not touched.
//   7. Colour form 2 (form words 6 and 7, which mean the same): the first run not bound, the first run with mode
//      word 31 (the count as before), the first run with mode word 63 (on the picks the program really used) and
//      the second run that stores again: both pictures are the reference bit for bit at all four pick positions,
//      and all 64 threads of a group reach the permutes together (the emulator stops a run where they do not).
//      Every case of 1 to 6 runs with form words 2 and 3 as before: without bit 2 nothing changed.
// "pick gpu": the powers worked out as the console GPU does (logarithm, multiply, exponent in single precision).
// "pick rough": the same with each logarithm and each exponent up to 8 single-precision steps off, either way
// (a logarithm of exactly 0 and the exponent of it, 1, stay exact: under solid HUD nothing of the scene shows).
// "pick-file IN W H WEIGHTS FORM OUT": one not-bound run on a picture from a file, for pick_vs_asm.py.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>
#include "cl_prelude.h"
void pick_scene(const uint8* desc,uint* extras,const uint* header);
namespace {
unsigned PW=3840,PH=2160;                 // the game's picture; a pick picture is half of it each way
std::vector<uint32_t> gGame,gLayer;       // R | G << 10 | B << 20 | spare << 30;  R | G << 8 | B << 16 | A << 24
std::vector<float> gScene;                // three floats a pixel
std::vector<uint32_t> gOut[2];            // B, A: R | G << 10 | B << 20
std::vector<uint8_t> gWrites[2];
bool gBound=false;uint64_t gGameReads=0,gLayerReads=0,gSceneReads=0;int gPow=0;std::mt19937 gJitter(4242);
constexpr uint32_t TAG=0x5ce0e000u;       // descriptor i of the list starts with TAG + i
[[noreturn]] void stop(const std::string& m){std::fprintf(stderr,"FAIL %s\n",m.c_str());std::fflush(stderr);std::_Exit(1);}
}
uint4 emu_pick_game(uint8 desc,uint2 xy){
    if(desc[0]!=TAG)stop("the game's picture was read through another descriptor than the list's first");
    if(xy.x>=PW||xy.y>=PH)stop("game picture read out of range");
    ++gGameReads;const uint32_t p=gGame[size_t(xy.y)*PW+xy.x];return HOST_U4(p&1023u,(p>>10)&1023u,(p>>20)&1023u,p>>30);
}
float4 emu_pick_hud(uint8 desc,uint2 xy){
    if(!gBound)stop("the HUD picture was read while it is not bound");
    if(desc[0]!=TAG+4u)stop("the HUD picture was read through another descriptor than the list's fifth");
    if(xy.x>=PW||xy.y>=PH)stop("HUD picture read out of range");
    ++gLayerReads;const uint32_t p=gLayer[size_t(xy.y)*PW+xy.x];
    return HOST_F4(float(p&255u)/255.0f,float((p>>8)&255u)/255.0f,float((p>>16)&255u)/255.0f,float(p>>24)/255.0f);
}
float4 emu_pick_scene(uint8 desc,uint2 xy){
    if(!gBound)stop("the picture without the HUD was read while it is not bound");
    if(desc[0]!=TAG+5u)stop("the picture without the HUD was read through another descriptor than the list's sixth");
    if(xy.x>=PW||xy.y>=PH)stop("picture without the HUD read out of range");
    ++gSceneReads;const float* s=&gScene[(size_t(xy.y)*PW+xy.x)*3];return HOST_F4(s[0],s[1],s[2],1.0f);
}
void emu_pick_put(uint8 desc,uint2 xy,uint4 v){
    const unsigned which=desc[0]==TAG+1u?0u:desc[0]==TAG+3u?1u:2u;
    if(which==2u)stop("a pick picture was stored through another descriptor than the list's second (B) or fourth (A)");
    if(xy.x>=PW/2||xy.y>=PH/2)stop("store out of range");
    if(v.x>1023u||v.y>1023u||v.z>1023u||v.w)stop("stored value out of range, or spare bits not 0");
    const size_t at=size_t(xy.y)*(PW/2)+xy.x;
    if(gWrites[which][at]++)stop("a pixel was stored twice");
    if(which==1u&&!gWrites[0][at])stop("A was stored before B");
    gOut[which][at]=v.x|(v.y<<10)|(v.z<<20);
}
float emu_pick_pow(float x,float y){
    if(gPow==0)return std::pow(x,y);
    // The console GPU: exponent(y * logarithm(x)) in single precision, where a product with a factor 0 is 0.
    const auto off=[](float v){if(gPow!=2||!std::isfinite(v)||v==0.0f)return v;return v*(1.0f+float(int(gJitter()%17u)-8)*1.1920929e-7f);};
    const float l=off(std::log2(x));
    if(y==0.0f||l==0.0f)return 1.0f;
    return off(std::exp2(y*l));
}
namespace {
// ---- the reference ----
const double MSCENE[3][3]={{0.6698,-0.0127,-0.0040},{-0.0014,0.6565,-0.0020},{-0.0028,-0.0166,0.6688}};      // nits per unit of the scene's value
const double M709TO2020[3][3]={{0.6274,0.3293,0.0433},{0.0691,0.9195,0.0114},{0.0164,0.0880,0.8956}};
const double M1=2610.0/16384.0,M2=2523.0/4096.0*128.0,C1=3424.0/4096.0,C2=2413.0/4096.0*32.0,C3=2392.0/4096.0*32.0;
double pq(double nits){const double y=std::pow(std::max(nits,0.0)/10000.0,M1);return std::pow((C1+C2*y)/(1.0+C3*y),M2);}
double pqNits(double v){const double p=std::pow(v,1.0/M2);return 10000.0*std::pow(std::max(p-C1,0.0)/(C2-C3*p),1.0/M1);}
struct Under { double pick[3],finished[3],fromCode[3];bool over; };
// A pixel under HUD: the pick (the scene alone, no floor), and what rule 1 makes of it, from the scene's light and
// from the pick's 10-bit code. over: the scene is brighter than the curve reaches, so the two readings part.
Under under(uint32_t layer,const float* s){
    Under u{};const double k=std::pow(double(layer>>24)/255.0,0.66);double c[3];
    for(unsigned i=0;i<3;++i)c[i]=std::pow(double((layer>>(8*i))&255u)/255.0,2.2);
    u.over=false;
    for(unsigned ch=0;ch<3;++ch){
        const double n=std::max(MSCENE[ch][0]*double(s[0])+MSCENE[ch][1]*double(s[1])+MSCENE[ch][2]*double(s[2]),0.0);
        const double hud=260.0*(M709TO2020[ch][0]*c[0]+M709TO2020[ch][1]*c[1]+M709TO2020[ch][2]*c[2]);
        u.pick[ch]=std::min(1023.0*pq(n),1023.0);u.over=u.over||n>9990.0;
        u.finished[ch]=std::min(1023.0*pq(n*(1.0-k)+hud+0.00264),1023.0);
        u.fromCode[ch]=std::min(1023.0*pq(pqNits(std::floor(u.pick[ch]+0.5)/1023.0)*(1.0-k)+hud+0.00264),1023.0);
    }
    return u;
}
// The plain arithmetic of the pieces program: one picture for the weights as given (the caller turns them round
// for the second). colour: colour form 1. carried: colour form 2, for a picture that picks one pixel of each block
// (one weight 16): the colour is that of the block at the pick's place in the pixel's group of 2 x 2.
std::vector<uint32_t> mixRef(const std::vector<uint32_t>& src,const std::array<unsigned,4>& w,bool colour,uint64_t* fellBack=nullptr,bool carried=false){
    std::vector<uint32_t> out(size_t(PW/2)*(PH/2));unsigned k=0;
    if(carried){while(k<4&&w[k]!=16u)++k;if(k==4)stop("the reference of colour form 2 needs a picture that picks one pixel");}
    for(unsigned y=0;y<PH/2;++y)for(unsigned x=0;x<PW/2;++x){
        int64_t sum[3]={0,0,0},m8[3]={8,8,8},o[3];
        for(unsigned i=0;i<4;++i){const uint32_t p=src[size_t(2*y+(i>>1))*PW+2*x+(i&1u)];
            for(unsigned ch=0;ch<3;++ch){const int64_t v=(p>>(10*ch))&1023u;sum[ch]+=v;m8[ch]+=int64_t(w[i])*v;}}
        for(unsigned ch=0;ch<3;++ch)o[ch]=m8[ch]>>4;
        if(carried){
            const unsigned bx=(x&~1u)+(k&1u),by=(y&~1u)+(k>>1);
            for(unsigned ch=0;ch<3;++ch)sum[ch]=0;
            for(unsigned i=0;i<4;++i){const uint32_t p=src[size_t(2*by+(i>>1))*PW+2*bx+(i&1u)];
                for(unsigned ch=0;ch<3;++ch)sum[ch]+=(p>>(10*ch))&1023u;}
        }
        if(colour||carried){
            const int64_t d=4304*(m8[0]-4*sum[0])+11108*(m8[1]-4*sum[1])+972*(m8[2]-4*sum[2]);int64_t cand[3];bool in=true;
            for(unsigned ch=0;ch<3;++ch){cand[ch]=(65536*sum[ch]+d)>>18;in=in&&cand[ch]>=0&&cand[ch]<=1023;}
            if(in)for(unsigned ch=0;ch<3;++ch)o[ch]=cand[ch];else if(fellBack)++*fellBack;
        }
        out[size_t(y)*(PW/2)+x]=uint32_t(o[0])|(uint32_t(o[1])<<10)|(uint32_t(o[2])<<20);
    }
    return out;
}
std::array<unsigned,4> turned(const std::array<unsigned,4>& w){return {w[3],w[2],w[1],w[0]};}
uint32_t packed(const std::array<unsigned,4>& w){return w[0]|(w[1]<<8)|(w[2]<<16)|(w[3]<<24);}
// ---- the pictures ----
// Floats of 11 and 10 bits as the game's picture holds them: 5 bits of exponent, 6 or 5 of fraction, no sign.
float small(unsigned e,unsigned m,unsigned frac){return e?std::ldexp(1.0f+float(m)/float(frac),int(e)-15):std::ldexp(float(m)/float(frac),-14);}
void rect(unsigned x0,unsigned y0,unsigned x1,unsigned y1,const std::function<uint32_t(unsigned,unsigned)>& f){
    for(unsigned y=y0;y<y1&&y<PH;++y)for(unsigned x=x0;x<x1&&x<PW;++x)gLayer[size_t(y)*PW+x]=f(x,y);
}
uint64_t gHudPixels=0,gExpected=0,gOverPixels=0,gAtFour=0,gAtFive=0;
void buildPictures(){
    std::mt19937 g(20261208);
    gLayer.assign(size_t(PW)*PH,0);gScene.assign(size_t(PW)*PH*3,0.0f);gGame.assign(size_t(PW)*PH,0);
    // The scene: values from 2^-11 to 16,256 (codes from 0 to past 1023), some zeros, some of one colour only (the
    // matrix then gives light below 0), some smaller than the smallest ordinary float, some far over the curve.
    for(size_t i=0;i<size_t(PW)*PH;++i){
        float* s=&gScene[i*3];const unsigned kind=g()%64u;
        for(unsigned ch=0;ch<3;++ch){
            const unsigned frac=ch==2?32u:64u,m=g()%frac;
            s[ch]=kind==0?0.0f:kind==1?(ch==(g()%3u)?small(27+g()%3u,m,frac):0.0f):kind==2?small(30,m,frac):kind==3?small(0,m,frac):small(4+g()%25u,m,frac);
        }
    }
    // The HUD picture: colour under a see-through value of 0; a disc with a soft edge; a solid panel with strokes;
    // noise with every see-through value; blocks where only one of the four pixels has HUD, each position in turn;
    // the last rows and columns; a see-through value of 1; colours already multiplied, as the game stores them.
    rect(100,100,1300,700,[&](unsigned,unsigned){return uint32_t(g())&0x00ffffffu;});
    rect(300,1000,1300,2000,[](unsigned x,unsigned y){
        const float d=std::hypot(float(x)-800.f,float(y)-1500.f);if(d>=500.f)return 0u;
        const unsigned a=d<470.f?255u:unsigned((500.f-d)*8.5f),c=((x/6)^(y/6))&1u?90u:(x*3+y)&255u;
        return (c*a/255u)|((c/2*a/255u)<<8)|(((255u-c)*a/255u)<<16)|(a<<24);});
    rect(2400,200,3600,800,[](unsigned x,unsigned y){return (x%3==0&&y%7<5)?0xffffffffu:0xff101010u;});
    rect(1800,900,2300,1500,[&](unsigned,unsigned){const uint32_t v=uint32_t(g());return (v&3u)?v:(v&0x00ffffffu);});
    rect(2600,1200,3000,1600,[&](unsigned x,unsigned y){
        const unsigned pos=(x>=2800?1u:0u)|(y>=1400?2u:0u);return ((x&1u)|((y&1u)<<1))==pos?(uint32_t(g())|0x01000000u):0u;});
    rect(0,2150,PW,PH,[](unsigned x,unsigned){const unsigned c=x&127u;return c|((c/2)<<8)|((c/4)<<16)|0x80000000u;});
    rect(3838,0,PW,PH,[](unsigned,unsigned y){return 0xff000000u|(y&255u);});
    rect(3000,1700,3400,2000,[&](unsigned,unsigned){return 0x01000000u|(uint32_t(g())&0x00010101u);});
    rect(0,1900,280,2100,[&](unsigned,unsigned){const unsigned a=1u+g()%255u;return (g()%(a+1u))|((g()%(a+1u))<<8)|((g()%(a+1u))<<16)|(a<<24);});
    gLayer[0]=0x80ffffffu;gLayer[PW-1]=0xffff00ffu;gLayer[size_t(PH-1)*PW]=0x40004000u;gLayer[size_t(1079)*PW+1919]=0xc0c0c0c0u;
    // The game's own picture. Without HUD: anything. Under HUD: what rule 1 gives, plus a step that keeps the pixel
    // clearly inside the limit of 4 codes (at most 2 off) or clearly outside it (at least 7 off in a colour or
    // more); left half of the solid panel: no pixel outside; its right quarter: every pixel outside.
    // And the limit itself: about one HUD pixel in sixteen is exactly 4 codes off in one colour (not counted) or
    // exactly 5 (counted), and only where the reference's own code is certain: its value at least a quarter of a
    // code from a rounding step. (By the PC's reading, from the 10-bit pick, such a pixel can fall on either side.)
    gHudPixels=gExpected=gOverPixels=gAtFour=gAtFive=0;
    for(unsigned y=0;y<PH;++y)for(unsigned x=0;x<PW;++x){
        const size_t i=size_t(y)*PW+x;const uint32_t layer=gLayer[i];
        if(!(layer>>24)){gGame[i]=uint32_t(g());continue;}
        ++gHudPixels;const Under u=under(layer,&gScene[i*3]);gOverPixels+=u.over;
        const bool panel=x>=2400&&x<3600&&y>=200&&y<800;
        const bool wantBad=panel?(x>=3300?true:x<3000?false:g()%50u==0):g()%50u==0;
        const unsigned which=wantBad?1u+g()%7u:0u;uint32_t packedGame=uint32_t(g())&0xc0000000u;bool bad=false;
        const bool pin=!panel&&!wantBad&&g()%16u==0;const unsigned pinColour=g()%3u;const int pinStep=((g()&1u)?1:-1)*(4+int(g()%2u));
        for(unsigned ch=0;ch<3;++ch){
            const int base=int(std::floor(u.finished[ch]+0.5));
            if(pin&&ch==pinColour){
                const double part=u.finished[ch]-std::floor(u.finished[ch]);
                if(std::fabs(part-0.5)>=0.25&&u.finished[ch]<1022.0&&base+pinStep>=0&&base+pinStep<=1023){
                    if(std::abs(pinStep)==5){bad=true;++gAtFive;}else ++gAtFour;
                    packedGame|=uint32_t(base+pinStep)<<(10*ch);continue;
                }
            }
            int step=int(g()%5u)-2;if((which>>ch)&1u)step=(7+int(g()%34u))*((g()&1u)?1:-1);
            int code=std::clamp(base+step,0,1023);
            double a=std::fabs(double(code)-u.finished[ch]),b=u.over?a:std::fabs(double(code)-u.fromCode[ch]);
            if((a>2.6&&a<5.6)||(b>3.4&&b<5.6)||((a<=2.6)!=(b<=3.4))){code=base;a=std::fabs(double(code)-u.finished[ch]);b=u.over?a:std::fabs(double(code)-u.fromCode[ch]);
                if(a>0.5||b>3.4)stop("the test picture cannot keep a pixel away from the limit");}
            bad=bad||a>=5.6;packedGame|=uint32_t(code)<<(10*ch);
        }
        gGame[i]=packedGame;gExpected+=bad;
    }
}
struct Result { std::vector<uint32_t> b,a;uint32_t added=0;uint64_t gameReads=0,layerReads=0,sceneReads=0,adds=0; };
// What the packet header holds when the pass runs. Before: the header of the group before (word 1 not 0, another
// frame counter). Fresh: memory never written. Zero1: word 1 zero, word 2 this group's counter. All three are a
// first run. Own: this group's own header, as the scan writes it: the second run.
enum class Header { Before,Fresh,Zero1,Own };
constexpr uint32_t FRAME=0x00a1b2c3u,FRAME_START=0x00000040u;   // the group's frame counter; word 30 before the run
// nothing: the run must return at once (no picture read, none stored). Otherwise it must store every pixel once.
Result run(uint32_t weights,uint32_t form,uint32_t mode,uint32_t byte48,uint32_t start,Header how=Header::Before,bool nothing=false){
    alignas(32) uint32_t table[48];uint32_t extras[32],header[16],keepTable[48],keepExtras[32],keepHeader[16];
    for(unsigned i=0;i<48;++i)table[i]=0xdead0000u+i;
    for(unsigned i:{0u,1u,3u,4u,5u})table[i*8]=TAG+i;
    table[16]=weights;table[17]=form;table[18]=FRAME;
    for(unsigned i=0;i<32;++i)extras[i]=0xe7000000u+i*0x01010101u;
    extras[2]=mode;extras[30]=FRAME_START;extras[31]=start;
    for(unsigned i=0;i<16;++i)header[i]=0x48440000u+i;
    header[2]=how==Header::Before?FRAME-1u:FRAME;header[12]=byte48|(1u<<8)|(1u<<16);
    if(how==Header::Zero1)header[1]=0;
    if(how==Header::Fresh)std::memset(header,0,sizeof header);
    const bool second=how==Header::Own;
    std::memcpy(keepTable,table,sizeof table);std::memcpy(keepExtras,extras,sizeof extras);std::memcpy(keepHeader,header,sizeof header);
    gBound=!second&&((mode>>4)&1u);gGameReads=gLayerReads=gSceneReads=0;const uint64_t adds=emu::st().atomics;
    for(auto& o:gOut)o.assign(size_t(PW/2)*(PH/2),0xffffffffu);
    for(auto& w:gWrites)w.assign(size_t(PW/2)*(PH/2),0);
    for(unsigned gy=0;gy<PH/16;++gy)for(unsigned gx=0;gx<PW/16;++gx)emu::group(gx,gy,[&]{pick_scene(reinterpret_cast<const uint8*>(table),extras,header);});
    for(auto& w:gWrites)for(auto n:w)if(n!=(nothing?0:1))stop(nothing?"a pixel of a pick picture was stored by a run that had nothing to do":"a pixel of a pick picture was not stored");
    Result r;r.b=gOut[0];r.a=gOut[1];r.added=extras[31]-start;r.gameReads=gGameReads;r.layerReads=gLayerReads;r.sceneReads=gSceneReads;r.adds=emu::st().atomics-adds;
    if(extras[30]-FRAME_START!=r.added)stop("the count added to this frame's own word (30) is not the count added to the total (31)");
    if(second&&(r.added||r.adds))stop("a second run touched the count words");
    keepExtras[30]=extras[30];keepExtras[31]=extras[31];
    if(std::memcmp(keepTable,table,sizeof table)||std::memcmp(keepExtras,extras,sizeof extras)||std::memcmp(keepHeader,header,sizeof header))
        stop("the program wrote to its list, to the packet header or to another word than the two count words");
    if(r.gameReads!=(nothing?0:uint64_t(PW)*PH))stop(nothing?"a run that had nothing to do read the game's picture":"the game's picture was not read once for each pixel");
    return r;
}
std::string where(const char* what,uint32_t weights,uint32_t form,uint32_t mode,uint32_t byte48){
    char b[160];std::snprintf(b,sizeof b,"%s (weights %08x, form %u, mode word %u, byte 48 = %u)",what,weights,form,mode,byte48);return b;
}
void same(const std::vector<uint32_t>& got,const std::vector<uint32_t>& want,const std::string& what){
    if(got==want)return;
    for(size_t i=0;i<got.size();++i)if(got[i]!=want[i]){char b[120];std::snprintf(b,sizeof b,": first at (%zu, %zu), program %08x, reference %08x",i%(PW/2),i/(PW/2),got[i],want[i]);stop(what+b);}
}
int pickFile(int argc,char** argv){
    if(argc!=8)stop("usage: emulator pick-file IN WIDTH HEIGHT WEIGHTS FORM OUT");
    PW=unsigned(std::stoul(argv[3]));PH=unsigned(std::stoul(argv[4]));
    if(!PW||!PH||PW%16||PH%16)stop("the picture must be a whole number of 16 x 16 blocks");
    std::vector<uint32_t> in(size_t(PW)*PH*4);FILE* f=std::fopen(argv[2],"rb");
    if(!f||std::fread(in.data(),4,in.size(),f)!=in.size())stop("cannot read the picture");
    std::fclose(f);gGame.resize(size_t(PW)*PH);
    for(size_t i=0;i<gGame.size();++i){if(in[i*4]>1023||in[i*4+1]>1023||in[i*4+2]>1023||in[i*4+3]>3)stop("picture value out of range");
        gGame[i]=in[i*4]|(in[i*4+1]<<10)|(in[i*4+2]<<20)|(in[i*4+3]<<30);}
    const Result r=run(uint32_t(std::stoul(argv[5],nullptr,0)),uint32_t(std::stoul(argv[6],nullptr,0)),15u,1u,0u);
    if(r.added||r.layerReads||r.sceneReads)stop("a not-bound run touched the total or the other pictures");
    f=std::fopen(argv[7],"wb");if(!f)stop("cannot write the result");
    for(const auto* o:{&r.b,&r.a})for(uint32_t v:*o){const uint32_t px[4]={v&1023u,(v>>10)&1023u,(v>>20)&1023u,0u};if(std::fwrite(px,4,4,f)!=4)stop("cannot write the result");}
    std::fclose(f);return 0;
}
}
int pick_main(int argc,char** argv){
    if(std::string(argv[1])=="pick-file")return pickFile(argc,argv);
    const std::string how=argc==3?argv[2]:"";
    if(std::string(argv[1])!="pick"||(how!="exact"&&how!="gpu"&&how!="rough")){std::fprintf(stderr,"usage: emulator pick (exact|gpu|rough)\n");return 2;}
    gPow=how=="exact"?0:how=="gpu"?1:2;const bool all=gPow==0;
    buildPictures();
    if(gExpected<1000||gHudPixels<1000000||gHudPixels-gExpected<1000000||gAtFour<10000||gAtFive<10000)stop("the test pictures do not reach their cases");
    std::vector<uint32_t> game(gGame);for(auto& v:game)v&=0x3fffffffu;
    const std::array<std::array<unsigned,4>,4> picks{{{16,0,0,0},{0,16,0,0},{0,0,16,0},{0,0,0,16}}};
    const std::array<unsigned,4> softA{10,2,2,2},softB{1,3,5,7};
    uint64_t fellBack=0,runs=0;
    const auto plain=[&](const std::array<unsigned,4>& w,uint32_t form,uint32_t mode,uint32_t byte48,uint32_t start,bool counted,Header how=Header::Before){
        const Result r=run(packed(w),form,mode,byte48,start,how);++runs;
        same(r.b,mixRef(game,w,form&1u,&fellBack,form&4u),where("picture B is not the plain arithmetic",packed(w),form,mode,byte48));
        same(r.a,mixRef(game,turned(w),form&1u,&fellBack,form&4u),where("picture A is not the plain arithmetic",packed(w),form,mode,byte48));
        if(counted){
            if(r.layerReads!=uint64_t(PW)*PH||r.sceneReads!=gHudPixels)
                stop(where("the check did not read the HUD picture everywhere and the picture without the HUD under HUD only",packed(w),form,mode,byte48));
            if(r.added!=gExpected){char b[96];std::snprintf(b,sizeof b,": added %u, reference %llu",r.added,(unsigned long long)gExpected);
                stop(where("the check's count",packed(w),form,mode,byte48)+b);}
        } else if(r.added||r.adds||r.layerReads||r.sceneReads)stop(where("a not-bound run touched the total or the other pictures",packed(w),form,mode,byte48));
    };
    if(all){
        // 1. First run, not bound: the plain arithmetic, nothing else read, the count words untouched.
        for(uint32_t form:{2u,3u})for(const auto& w:picks)plain(w,form,15u,1u,0x12345678u,false);
        plain(softA,2u,15u,1u,0u,false);plain(softB,3u,15u,1u,0u,false,Header::Fresh);
        plain(picks[1],3u,15u,5u,0u,false);plain(picks[2],2u,7u,0u,0u,false,Header::Zero1);
        if(!fellBack)stop("colour form 1 never had to send the mix: the case is not reached");
    }
    // 7. Colour form 2, first run: not bound (both form words, the four pick positions), and with mode word 31.
    // The case must be a real one: form 2's picture differs from form 1's nearly everywhere on this picture.
    uint64_t fellBack2=0,carriedOther=0;
    {const auto one=mixRef(game,picks[1],true),two=mixRef(game,picks[1],true,&fellBack2,true);
     for(size_t i=0;i<one.size();++i)carriedOther+=one[i]!=two[i];
     if(carriedOther<one.size()/2||!fellBack2)stop("colour form 2's test picture does not reach its cases");}
    plain(picks[1],7u,15u,1u,0u,false);plain(picks[2],6u,31u,1u,3u,true,Header::Fresh);
    if(all){
        for(uint32_t form:{6u,7u})for(const auto& w:picks)if(!(form==7u&&w==picks[1]))plain(w,form,15u,1u,0x12345678u,false);
        plain(picks[0],7u,31u,5u,0xfffffff0u,true);plain(picks[3],7u,31u,1u,0u,true,Header::Zero1);
    }
    // 2. First run, bound, not asked for (values 13, 14, 17 and 18): the plain arithmetic, and the count is added to both words.
    plain(picks[0],2u,31u,1u,0u,true);
    if(all){plain(picks[2],3u,31u,1u,0xfffffff0u,true);plain(picks[3],2u,31u,5u,5u,true,Header::Fresh);plain(softB,3u,31u,5u,0u,true,Header::Zero1);}
    if(all){
        // 5. Second run with nothing to do: the scan set the bit, or the pictures were never asked without the HUD.
        const auto none=[&](uint32_t mode,uint32_t byte48){
            const Result r=run(packed(picks[1]),2u,mode,byte48,77u,Header::Own,true);++runs;
            if(r.layerReads||r.sceneReads)stop(where("a second run with nothing to do read a picture",packed(picks[1]),2u,mode,byte48));
        };
        none(63u,5u);none(31u,1u);none(31u,5u);none(15u,1u);none(15u,5u);none(7u,0u);none(7u,4u);
        // 6. Second run, asked for and the scan left the bit clear (count over the limit: byte 48 = 1; all interface:
        // 2): the plain arithmetic again, nothing else read (the hooks stop the run), nothing counted (run() stops).
        plain(picks[0],2u,63u,1u,9u,false,Header::Own);plain(picks[3],3u,63u,1u,9u,false,Header::Own);
        plain(picks[2],2u,63u,2u,9u,false,Header::Own);plain(softB,3u,63u,2u,0xfffffff0u,false,Header::Own);
        plain(picks[1],7u,63u,1u,9u,false,Header::Own);plain(picks[2],6u,63u,2u,9u,false,Header::Own);
    }
    // 3. First run, mode word 63, form word 2, the four pick positions: B is pixel k of each block and A the opposite
    // one, whatever the old header says: bit 2 set, clear, "all interface", memory never written.
    // Each stored value: the game's own where the HUD's see-through value is 0, else within 1 code of the pick.
    double worst=0;uint64_t notNearest=0,under0=0,without0=0;
    const auto picked=[&](const std::vector<uint32_t>& picture,unsigned k,const char* name){
        for(unsigned y=0;y<PH/2;++y)for(unsigned x=0;x<PW/2;++x){
            const size_t i=size_t(2*y+(k>>1))*PW+2*x+(k&1u);const uint32_t got=picture[size_t(y)*(PW/2)+x];
            if(!(gLayer[i]>>24)){++without0;if(got!=game[i])stop(std::string("a pixel without HUD is not the game's own, bit for bit, in picture ")+name);continue;}
            const Under u=under(gLayer[i],&gScene[i*3]);++under0;
            for(unsigned ch=0;ch<3;++ch){const double code=double((got>>(10*ch))&1023u),off=std::fabs(code-u.pick[ch]);
                worst=std::max(worst,off);notNearest+=code!=std::floor(u.pick[ch]+0.5);
                if(off>1.0){char b[220];
                    std::snprintf(b,sizeof b,"a pixel under HUD is more than 1 code from the reference: picture %s, pixel (%zu, %zu) colour %u, program %.0f, reference %.4f",
                    name,i%PW,i/PW,ch,code,u.pick[ch]);stop(b);}}
        }
    };
    std::vector<uint32_t> used(size_t(PW)*PH,0xffffffffu);std::array<std::vector<uint32_t>,4> second;
    for(unsigned k=0;k<4;++k){
        const Result r=run(packed(picks[k]),2u,63u,k==0?5u:k,k==1?0xfffffff0u:k*1000u,k==3?Header::Fresh:Header::Before);++runs;second[k]=r.a;
        if(r.added!=gExpected||r.layerReads!=uint64_t(PW)*PH||r.sceneReads!=gHudPixels){char b[96];std::snprintf(b,sizeof b,": added %u, reference %llu",r.added,(unsigned long long)gExpected);
            stop(where("the check's count or its reads, with the pictures without the HUD",packed(picks[k]),2u,63u,5u)+b);}
        picked(r.b,k,"B");picked(r.a,3u-k,"A");
        for(unsigned y=0;y<PH/2;++y)for(unsigned x=0;x<PW/2;++x)used[size_t(2*y+(k>>1))*PW+2*x+(k&1u)]=r.b[size_t(y)*(PW/2)+x];
    }
    if(under0!=2*gHudPixels||without0!=2*(uint64_t(PW)*PH-gHudPixels))stop("HUD pixels counted");
    if(gPow!=2){
        // The powers give the same value each time, so the four B pictures together are the picture the program
        // used: A must be made of the very same values, and every other set of weights and colour form 1 are
        // exact on it. (With the rough powers every run differs; there each stored value was judged above.)
        for(unsigned k=0;k<4;++k)for(unsigned y=0;y<PH/2;++y)for(unsigned x=0;x<PW/2;++x)
            if(second[k][size_t(y)*(PW/2)+x]!=used[size_t(2*y+((3u-k)>>1))*PW+2*x+((3u-k)&1u)])stop("picture A is not the opposite pixel of picture B's block");
        const auto onUsed=[&](const std::array<unsigned,4>& w,uint32_t form){
            const Result r=run(packed(w),form,63u,1u,0u,form&1u?Header::Before:Header::Zero1);++runs;
            if(r.added!=gExpected)stop("the check's count, colour form or soft weights");
            same(r.b,mixRef(used,w,form&1u,&fellBack,form&4u),where("picture B without the HUD is not the arithmetic on the picks",packed(w),form,63u,5u));
            same(r.a,mixRef(used,turned(w),form&1u,&fellBack,form&4u),where("picture A without the HUD is not the arithmetic on the picks",packed(w),form,63u,5u));
        };
        onUsed(picks[1],3u);onUsed(picks[3],7u);
        if(all){onUsed(picks[0],3u);onUsed(picks[2],3u);onUsed(picks[3],3u);onUsed(softA,2u);onUsed(softB,3u);
            onUsed(picks[0],7u);onUsed(picks[1],6u);onUsed(picks[2],7u);}
    }
    std::printf("PASS pick_scene, powers %s: %llu runs of 1920 x 1080; %sfirst run, not bound or mode word 31: both pictures the plain arithmetic bit for bit; "
        "first run, mode word 63, whatever the old header says: in both pictures, every pick position, a pixel without HUD is the game's own bit for bit and a pixel under HUD is within %.3f codes "
        "of the double-precision pick (%llu of %llu colour values not the nearest code)%s; colour form 2 (form words 6 and 7), not bound, mode word 31%s: both pictures the reference "
        "bit for bit (it differs from colour form 1 at %llu of %llu pixels of a picture); %sthe check adds %llu each time to the total and to the frame's own count "
        "(reference: %llu of %llu HUD pixels more than 4 codes off; %llu of the others exactly 4 off and %llu of the counted exactly 5 off in a colour, "
        "the rest at most 2.6 or at least 5.6); scene brighter than the curve under %llu of them\n",
        how=="exact"?"exact":how=="gpu"?"as the console GPU works them out":"as the console GPU, each logarithm and exponent up to 8 single-precision steps off",
        (unsigned long long)runs,all?"":"(short list) ",worst,(unsigned long long)notNearest,(unsigned long long)(under0*3),
        gPow!=2?", A the very values of B's blocks, the other weights and colour form 1 exact on them":"",
        gPow!=2?" and mode word 63":"",(unsigned long long)carriedOther,(unsigned long long)(size_t(PW/2)*(PH/2)),
        all?"second run (the header is the group's own): bit 2 set, or mode word 31, 15 or 7: no picture read or stored, no word changed; mode word 63 without bit 2: both pictures the plain arithmetic bit for bit again (colour form 2 as well), no other picture read, nothing counted; ":"",
        (unsigned long long)gExpected,(unsigned long long)gExpected,(unsigned long long)gHudPixels,(unsigned long long)gAtFour,(unsigned long long)gAtFive,(unsigned long long)gOverPixels);
    return 0;
}

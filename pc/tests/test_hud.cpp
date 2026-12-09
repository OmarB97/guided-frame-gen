/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// The HUD records of the reference codec (docs/data-format.md). Without arguments: generated data only.
//   test_hud [LAYER.rgba [OUT] NAME.base ...]
// LAYER.rgba is a 3840 x 2160 picture, four bytes a pixel (R G B A), for example the made-up layer of
// console/packer/hud_ref.py. Each pair cut from a capture by egs5_pairs.py goes into one packet with that layer's
// HUD records and comes back; with OUT (a folder) the packets are written there as NAME.hud5 for
// `hud_ref.py check`, which reads them with the Python decoder and compares record bytes and picks.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <string>
#include "veyra/pipeline/ExtGuideSecondSlot.h"
using namespace veyra::extguide::second;
#define CHECK(x) do{if(!(x)){std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);std::exit(1);}}while(0)
static constexpr unsigned kW=3840,kH=2160,kDirectoryEnd=kFrameHeader+4*(kTiles+1);
static Bytes readFile(const std::string& path) {
    std::ifstream in(path,std::ios::binary);if(!in){std::printf("FAIL cannot read %s\n",path.c_str());std::exit(1);}
    return Bytes((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
}
static std::vector<Tile> zeroTiles() {
    std::vector<Tile> tiles(kTiles);
    for(unsigned i=0;i<kTiles;++i){
        const unsigned n=tileCells(i)*4;tiles[i].id=uint16_t(i);
        tiles[i].detail[0].assign(n,0);tiles[i].detail[1].assign(n,0);tiles[i].detail[2].assign(n*3/4,0);
    }
    return tiles;
}
// The picks of every tile of a layer for one frame; a tile without any A above 0 stays empty.
static std::vector<HudPicks> layerPicks(const Bytes& layer,uint64_t frame) {
    std::vector<HudPicks> out(kTiles);
    for(unsigned t=0;t<kTiles;++t){
        HudPicks picks(tileCells(t)*8);uint32_t seen=0;
        for(unsigned c=0;c<tileCells(t);++c)for(unsigned j=0;j<8;++j){
            unsigned x,y;hudPickXY(t,c,j,frame,x,y);CHECK(x<kW&&y<kH);
            picks[c*8+j]=get32(layer,(y*kW+x)*4);seen|=picks[c*8+j]>>24;
        }
        if(seen)out[t]=std::move(picks);
    }
    return out;
}
// What the PC does with its layer for one decoded packet (the table of the interface file).
static void lay(Bytes& mine,const DecodedFrame5& d) {
    if(!d.hudKnown||!(d.hudFields.bits&kHudRecords))return;
    for(unsigned t=0;t<kTiles;++t){
        if(d.hudState[t]!=kHudStateNone&&d.hudState[t]!=kHudStatePicks)continue;
        for(unsigned c=0;c<tileCells(t);++c)for(unsigned j=0;j<8;++j){
            unsigned x,y;hudPickXY(t,c,j,d.sourceFrame,x,y);
            overwrite32(mine,(y*kW+x)*4,d.hudState[t]==kHudStatePicks?d.hud[t][c*8+j]:0u);
        }
    }
}
static void records() {
    std::mt19937 rng(5);unsigned cases=0;
    // Two frames in a row hold every pixel of a tile once; the picks are pictures A and B's positions.
    for(unsigned tile:{0u,119u,4000u,8040u,8159u}){
        std::vector<uint8_t> seen(kW*kH/1,0);unsigned n=0;
        for(uint64_t frame:{6u,7u})for(unsigned c=0;c<tileCells(tile);++c)for(unsigned j=0;j<8;++j){
            unsigned x,y;hudPickXY(tile,c,j,frame,x,y);
            CHECK(x/32==tile%kCols&&y/32==tile/kCols&&y<kH&&!((x+y+frame)&1u)&&!seen[y*kW+x]);seen[y*kW+x]=1;++n;
        }
        CHECK(n==tileCells(tile)*16);
    }
    for(unsigned c=0;c<8;++c){
        const unsigned a=std::array<unsigned,4>{0,1,3,2}[c&3],b=3-a;unsigned found=0;
        for(unsigned j=0;j<8;++j){unsigned x,y;hudPickXY(0,0,j,c,x,y);const unsigned p=(x&1)+2*(y&1);CHECK(p==a||p==b);found|=1u<<p;}
        CHECK(found==((1u<<a)|(1u<<b)));
    }
    for(unsigned tile:{0u,77u,8040u,8159u}){
        const unsigned n=tileCells(tile)*8;
        for(unsigned kind=0;kind<7;++kind){
            HudPicks picks(n,0);const uint64_t frame=0x123456789aull+kind;
            if(kind==0)picks.assign(n,0xff203040u);
            if(kind==1)for(auto& p:picks)p=rng()|0x01000000u;
            if(kind==2)picks[rng()%n]=0x80ffffffu;
            if(kind==3)for(unsigned i=0;i<n;++i)picks[i]=(i/8)%3?0xc8101010u:0u;
            if(kind==4)for(auto& p:picks)p=std::array<uint32_t,4>{0,0,0x7f0000ffu,0xff00ff00u}[rng()&3];
            if(kind==5){picks.assign(n,0x00123456u);picks[5]=0x01123456u;}
            if(kind==6)picks.assign(n,0x00ffffffu);
            const Bytes r=encodeHud(picks,tile,frame);
            if(kind==6){CHECK(r.empty());continue;}
            CHECK(!(r.size()&3)&&r.size()<=kHudMaxBytes&&hudLength(r)==r.size());
            auto back=decodeHud(r,tile,frame);CHECK(back&&*back==picks);
            CHECK(!decodeHud(r,tile,frame+1)&&!decodeHud(r,tile^1u,frame));
            Bytes longer=r;longer.resize(r.size()+4,0);CHECK(!decodeHud(longer,tile,frame));
            CHECK(!decodeHud(std::span(r).first(r.size()-4),tile,frame));
            for(unsigned at=0;at<r.size();++at){Bytes bad=r;bad[at]^=uint8_t(1u<<(rng()&7));CHECK(!decodeHud(bad,tile,frame));}
            ++cases;
        }
    }
    CHECK(encodeHud(HudPicks(512,0xff203040u),0,0).size()==12+64+32*4);
    {HudPicks p(512);for(auto& v:p)v=rng()|0x01000000u;CHECK(encodeHud(p,0,0).size()==kHudMaxBytes&&kHudMaxBytes==2124);}
    std::printf("HUD records: PASS (%u cases: round trip, bound to tile and frame, every damaged byte refused)\n",cases);
}
// A generated base, a fine layer on some tiles, and a layer with a few boxes.
struct Scene { std::vector<uint32_t> base;std::vector<Tile> tiles;Bytes layer; };
static Scene scene(unsigned seed,bool busy) {
    std::mt19937 rng(seed);Scene s;s.base.resize(kBaseWords);s.tiles=zeroTiles();s.layer.assign(size_t(kW)*kH*4,0);
    for(unsigned i=0;i<kBaseWords;++i){const unsigned x=i%kGridW,y=i/kGridW;s.base[i]=(((x/7+seed)&4095u)<<20)|(((y/5)&4095u)<<8)|((x/11+y/13)&255u);}
    for(unsigned i=0;i<kTiles;++i)if(busy||i%6==0){
        auto& t=s.tiles[i];t.stepPower=uint8_t(i%4);
        for(unsigned ch=0;ch<3;++ch)for(auto& v:t.detail[ch])v=int16_t(int(rng()%(busy?4001:13))-(busy?2000:6))/int16_t(ch==2?(busy?16:1):1);
    }
    const auto box=[&](unsigned x0,unsigned y0,unsigned w,unsigned h,unsigned kind){
        for(unsigned y=y0;y<y0+h&&y<kH;++y)for(unsigned x=x0;x<x0+w&&x<kW;++x){
            const uint32_t v=kind==0?0xc0102030u:kind==1?(rng()|0x01000000u):(0xff000000u|((x/9)&255u)|(((y/5)&255u)<<8));
            overwrite32(s.layer,(y*kW+x)*4,v);
        }
    };
    box(100,1500,520,520,2);box(1200,1900,1500,130,0);box(3300,60,420,300,1);box(0,2130,3840,30,0);
    return s;
}
static void checkFrame(const FitFrame& fit,const Scene& s,const std::vector<HudPicks>& picks,uint64_t frame,HudSource source,const DecodedFrame5& d) {
    CHECK(d.sourceFrame==frame&&d.baseOk&&d.base==s.base&&d.hudKnown&&!d.rejectedCoarse&&!d.rejectedFine&&!d.rejectedHud);
    unsigned wanted=0,bytes=0;for(unsigned t=0;t<kTiles;++t)if(source.found&&!picks[t].empty()){++wanted;bytes+=unsigned(encodeHud(picks[t],t,frame).size());}
    CHECK(d.hudFields==(HudFields{uint8_t(!source.found?0:fit.allInterface?kHudAllInterface:kHudRecords),kHudForm,source.rule,source.brightness,uint16_t(wanted),kHudNotChecked,source.exponent,uint16_t((bytes+1023)/1024)}));
    CHECK(fit.hudTiles==wanted&&fit.hudBytes==bytes);
    unsigned present=0,leftOut=0;
    for(unsigned t=0;t<kTiles;++t){
        const bool has=source.found&&!picks[t].empty();
        CHECK(d.hudState[t]==(!has?kHudStateNone:fit.allInterface?kHudStateLeftOut:kHudStatePicks));
        if(has&&!fit.allInterface)CHECK(d.hud[t]==picks[t]);
        // The fine layer: kept records come back as they went in; the others are marked left out.
        bool zero=true;for(const auto& ch:s.tiles[t].detail)for(auto v:ch)zero=zero&&v==0;
        if(fit.kept[t]){CHECK(d.fine[t]&&d.fine[t]->detail==s.tiles[t].detail&&d.fine[t]->stepPower==s.tiles[t].stepPower);++present;}
        else {CHECK(!d.fine[t]&&d.fineLeftOut[t]==(zero?0:1));leftOut+=!zero;}
    }
    CHECK(present==fit.present&&leftOut==fit.omitted&&d.present==present&&d.leftOut==leftOut&&d.hudPresent==(fit.allInterface?0u:wanted)&&d.hudLeftOut==(fit.allInterface?wanted:0u));
}
static void generated() {
    const Scene calm=scene(3,false),busy=scene(4,true);
    // Two frames: the layer is whole. Then a box goes away and the place is cleared in two more.
    Bytes mine(size_t(kW)*kH*4,0);Scene s=calm;uint64_t frame=0xabcdef0120ull;unsigned sizes[2]={0,0};
    for(unsigned step=0;step<4;++step,++frame){
        if(step==2)for(unsigned y=1900;y<2030;++y)for(unsigned x=1200;x<2700;++x)overwrite32(s.layer,(y*kW+x)*4,0);
        const auto picks=layerPicks(s.layer,frame);
        const auto fit=encodeFrame5Hud(s.base,s.tiles,picks,frame,{true,7,300,6600});CHECK(fit&&!fit->allInterface&&!fit->omitted&&fit->hudTiles);
        const auto d=decodeFrame5(fit->packet);CHECK(d);checkFrame(*fit,s,picks,frame,{true,7,300,6600},*d);
        lay(mine,*d);if(step&1)CHECK(mine==s.layer);
        if(step<2)sizes[step]=fit->hudBytes;
        // Without any HUD the packet is encodeFrame5's but for the flags byte, the fields and the CRC.
        if(step==0){
            const std::vector<HudPicks> none(kTiles);
            const auto bare=encodeFrame5Hud(s.base,s.tiles,none,frame),old=encodeFrame5(s.base,s.tiles,frame);CHECK(bare&&old&&bare->packet.size()==old->packet.size());
            for(unsigned i=0;i<old->packet.size();++i)CHECK(bare->packet[i]==old->packet[i]||i==5||(i>=36&&i<40)||(i>=48&&i<64));
            CHECK(bare->packet[5]==3&&bare->packet[48]==kHudRecords&&get16(bare->packet,54)==0&&get32(bare->packet,60)==0);
            const auto db=decodeFrame5(bare->packet),dold=decodeFrame5(old->packet);CHECK(db&&dold&&db->hudKnown&&!dold->hudKnown&&db->base==dold->base);
            // The console found no HUD picture: fields valid, no bit set, no record, though the layer has HUD.
            const auto blind=encodeFrame5Hud(s.base,s.tiles,picks,frame,{false,7,300,6600});CHECK(blind&&blind->packet.size()==old->packet.size()&&blind->packet[48]==0);
            const auto dn=decodeFrame5(blind->packet);CHECK(dn);checkFrame(*blind,s,picks,frame,{false,7,300,6600},*dn);
            // A coarse record with the HUD flag in a packet without HUD fields is refused.
            Bytes forged=fit->packet;forged[5]=2;std::fill(forged.begin()+48,forged.begin()+64,uint8_t(0));
            overwrite32(forged,36,0);overwrite32(forged,36,boundCrc(std::span(forged).first(kDirectoryEnd),frame,0xffff));
            const auto df=decodeFrame5(forged);CHECK(df&&df->rejectedCoarse==fit->hudTiles&&!df->hudKnown);
        }
    }
    // The room rule on a busy frame: HUD first, the fine records take what is left; then all interface.
    frame=0x77000001ull;const auto picks=layerPicks(busy.layer,frame);
    const auto whole=encodeFrame5Hud(busy.base,busy.tiles,picks,frame);CHECK(whole);
    uint64_t coarse=0;for(unsigned t=0;t<kTiles;++t)coarse+=unsigned(whole->packet[get32(whole->packet,kFrameHeader+4*t)+1])*4u;
    const unsigned floor=unsigned(kDirectoryEnd+coarse+whole->hudBytes);
    for(unsigned capacity:{kFrameCapacity,floor+400000u,floor+1u,floor}){
        const auto fit=encodeFrame5Hud(busy.base,busy.tiles,picks,frame,{},capacity);CHECK(fit&&!fit->allInterface&&fit->packet.size()<=capacity&&fit->hudTiles==whole->hudTiles);
        const auto d=decodeFrame5(fit->packet);CHECK(d);checkFrame(*fit,busy,picks,frame,{},*d);
        if(capacity<=floor+1u)CHECK(!fit->present&&fit->packet.size()==floor);
    }
    const auto all=encodeFrame5Hud(busy.base,busy.tiles,picks,frame,{},floor-1);
    CHECK(all&&all->allInterface&&!all->present&&all->packet.size()==kDirectoryEnd+coarse&&all->packet[48]==kHudAllInterface);
    const auto da=decodeFrame5(all->packet);CHECK(da);checkFrame(*all,busy,picks,frame,{},*da);
    CHECK(!encodeFrame5Hud(busy.base,busy.tiles,picks,frame,{},unsigned(kDirectoryEnd+coarse-1)));
    // A tile whose three records are over 4,096 bytes together sends no fine record.
    {
        Scene big=busy;const unsigned t=1234;std::mt19937 rng(9);
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)overwrite32(big.layer,(((t/kCols)*32+y)*kW+(t%kCols)*32+x)*4,rng()|0x01000000u);
        const auto p2=layerPicks(big.layer,frame);const auto fit=encodeFrame5Hud(big.base,big.tiles,p2,frame);CHECK(fit);
        const unsigned a=get32(fit->packet,kFrameHeader+4*t),n=get32(fit->packet,kFrameHeader+4*(t+1))-a;
        CHECK(n<=kMaxTileBytes&&!fit->kept[t]&&(fit->packet[a]&kCoarseHasFine)&&(fit->packet[a]&kCoarseHasHud));
        const auto d=decodeFrame5(fit->packet);CHECK(d&&d->hudState[t]==kHudStatePicks&&d->hud[t]==p2[t]&&d->fineLeftOut[t]&&!d->fine[t]);
    }
    // Damage: a HUD record (the tile keeps the last good HUD, its neighbours are read; the fine record behind it is
    // lost with it), a coarse record, the header.
    {
        unsigned t=0;while(whole->packet[get32(whole->packet,kFrameHeader+4*t)]!=(kCoarse|kCoarseHasFine|kCoarseHasHud)||!whole->kept[t])++t;
        const unsigned a=get32(whole->packet,kFrameHeader+4*t);
        Bytes bad=whole->packet;bad[a+bad[a+1]*4u+kHudHeader+3]^=0x10;
        auto d=decodeFrame5(bad);CHECK(d&&d->hudState[t]==kHudStateBad&&d->rejectedHud==1&&d->rejectedFine==1&&!d->fine[t]&&d->baseOk&&d->hudPresent==whole->hudTiles-1);
        Bytes before(size_t(kW)*kH*4,0x5a),after=before;lay(after,*d);
        for(unsigned c=0;c<tileCells(t);++c)for(unsigned j=0;j<8;++j){unsigned x,y;hudPickXY(t,c,j,frame,x,y);CHECK(get32(after,(y*kW+x)*4)==0x5a5a5a5au);}
        bad=whole->packet;bad[a+9]^=4;d=decodeFrame5(bad);CHECK(d&&d->hudState[t]==kHudStateNoCoarse&&d->rejectedCoarse==1&&!d->rejectedHud);
        bad=whole->packet;bad[50]^=1;CHECK(!decodeFrame5(bad));
        bad=whole->packet;bad[48]=3;overwrite32(bad,36,0);overwrite32(bad,36,boundCrc(std::span(bad).first(kDirectoryEnd),frame,0xffff));CHECK(!decodeFrame5(bad));
    }
    std::printf("generated frames: PASS (a layer whole after two frames, %u and %u HUD bytes; cleared in two more; room: HUD kept down to the last byte, then all interface)\n",sizes[0],sizes[1]);
}
static void capture(const std::string& name,const Bytes& layer,const std::string& out) {
    const Bytes baseBytes=readFile(name+".base"),detail=readFile(name+".detail");CHECK(baseBytes.size()==kBaseWords*4&&detail.size()>=48);
    std::vector<uint32_t> base(kBaseWords);for(unsigned i=0;i<kBaseWords;++i)base[i]=get32(baseBytes,i*4);
    uint64_t frame=0;for(unsigned i=0;i<8;++i)frame|=uint64_t(detail[8+i])<<(i*8);
    const auto old=decodeFrame(detail,{frame,false,baseFingerprint(base),true});CHECK(old);
    Scene s;s.base=base;s.tiles=zeroTiles();
    for(unsigned i=0;i<kTiles;++i)if(old->tiles[i]){bool zero=true;for(const auto& ch:old->tiles[i]->detail)for(auto v:ch)zero=zero&&v==0;if(!zero)s.tiles[i]=*old->tiles[i];}
    const auto picks=layerPicks(layer,frame);
    // The first kit's numbers: rule 1, white at 260 nits, exponent 0.66.
    const HudSource kit{true,1,260,6600};
    const auto plain=encodeFrame5(s.base,s.tiles,frame),fit=encodeFrame5Hud(s.base,s.tiles,picks,frame,kit);CHECK(plain&&fit);
    const auto d=decodeFrame5(fit->packet);CHECK(d);checkFrame(*fit,s,picks,frame,kit,*d);
    const std::string shortName=name.substr(name.find_last_of('/')+1);
    std::printf("%s: frame %llu PASS: packet %zu bytes of %u; HUD %u tiles, %u bytes; fine records %u kept, %u left out (%u without HUD), outline tiles left out %u (%u)\n",
        shortName.c_str(),(unsigned long long)frame,fit->packet.size(),kFrameCapacity,fit->hudTiles,fit->hudBytes,fit->present,fit->omitted,plain->omitted,fit->omittedEdge,plain->omittedEdge);
    if(!out.empty()){std::ofstream f(out+"/"+shortName+".hud5",std::ios::binary);f.write(reinterpret_cast<const char*>(fit->packet.data()),std::streamsize(fit->packet.size()));CHECK(f.good());}
}
int main(int argc,char** argv) {
    records();generated();
    int pairs=0;
    if(argc>1){
        const Bytes layer=readFile(argv[1]);CHECK(layer.size()==size_t(kW)*kH*4);
        std::string out;
        for(int i=2;i<argc;++i){
            std::string name=argv[i];
            if(!name.ends_with(".base")){out=name;continue;}
            name.resize(name.size()-5);capture(name,layer,out);++pairs;
        }
    }
    std::printf("HUD in EGS5: PASS (%d capture pairs)\n",pairs);
    return 0;
}

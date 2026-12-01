#pragma once
// Reference codec for the 40 fps detail picture. The live reader uses its
// packet checks (validateFrameEnvelope, baseFingerprint); tests use encodeFrame/decodeFrame.
//
// Each 8x8 base-cell tile refines all 3 missing sites, optionally also
// correcting the base-site motion (256 motion sites,192 depth sites; half
// those counts in the bottom tile). Signed Rice streams carry x/y and D8
// depth-code residuals. Optional UI records carry 8-bit alpha and RGB10
// pre-UI colour only where alpha>0; without a UI source there are none.
//
// All allocations and reads are bounded by one tile. CRC binds the record
// to a 64-bit source frame and tile id. A detail that fails a check is not used; the base stays.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace veyra::extguide::second {
using Bytes = std::vector<uint8_t>;
inline constexpr unsigned kTilePixels = 256, kMaxSites = 256, kTileHeader = 20;
inline constexpr unsigned kMaxTileBytes = 4096;
struct UiTile {
    std::array<uint8_t,kTilePixels> alpha{};
    std::array<uint32_t,kTilePixels> hudlessRgb10{};
    bool operator==(const UiTile&) const = default;
};
struct Tile {
    uint16_t id = 0;
    uint8_t stepPower = 0; // residual step = (1/8 pixel) * 2^stepPower
    std::array<std::vector<int16_t>,3> detail; // dx,dy: A/B/C, or anchor+A/B/C; depth: A/B/C
    std::optional<UiTile> ui; // present only for an established source
};
inline void put16(Bytes& b,uint16_t v) { b.push_back(uint8_t(v));b.push_back(uint8_t(v>>8)); }
inline void put32(Bytes& b,uint32_t v) { for(unsigned i=0;i<4;++i)b.push_back(uint8_t(v>>(i*8))); }
inline uint16_t get16(std::span<const uint8_t> b,unsigned at) { return uint16_t(b[at]|unsigned(b[at+1])<<8); }
inline uint32_t get32(std::span<const uint8_t> b,unsigned at) {
    uint32_t n=0;for(unsigned i=0;i<4;++i)n|=uint32_t(b[at+i])<<(i*8);return n;
}
inline constexpr auto kCrcTable=[] {
    std::array<uint32_t,256> table{};
    for(unsigned n=0;n<256;++n){uint32_t c=n;for(unsigned i=0;i<8;++i)c=(c>>1)^((c&1)?0x82f63b78u:0);table[n]=c;}
    return table;
}();
inline uint32_t crcByte(uint32_t c,uint8_t b) { return (c>>8)^kCrcTable[(c^b)&255]; }
inline uint32_t boundCrc(std::span<const uint8_t> b,uint64_t frame,uint16_t tile) {
    uint32_t c=0xffffffffu;
    for(unsigned i=0;i<8;++i)c=crcByte(c,uint8_t(frame>>(i*8)));
    c=crcByte(c,uint8_t(tile));c=crcByte(c,uint8_t(tile>>8));
    for(auto v:b)c=crcByte(c,v);
    return ~c;
}
class BitWriter {
public:
    void bit(unsigned v) { value(v&1,1); }
    void value(uint32_t v,unsigned bits) {
        while(bits){
            if(!(n_&7))bytes.push_back(0);
            const unsigned count=std::min(bits,8u-unsigned(n_&7));
            bytes.back()|=uint8_t((v&((1u<<count)-1))<<(n_&7));
            v>>=count;bits-=count;n_+=count;
        }
    }
    Bytes bytes;
private:
    size_t n_=0;
};
class BitReader {
public:
    explicit BitReader(std::span<const uint8_t> b):bytes_(b){}
    bool value(unsigned bits,uint32_t& v) {
        if(bits>32||bits>bytes_.size()*8-pos_)return false;
        v=peek(bits);pos_+=bits;
        return true;
    }
    bool unary(unsigned& q) {
        const unsigned available=unsigned(std::min<size_t>(16,bytes_.size()*8-pos_));
        if(!available)return false;
        q=std::countr_one(peek(available));
        if(q>=available||q>15)return false;
        pos_+=q+1;return true;
    }
    bool done() const {
        // Canonical zero padding, at most seven bits; no hidden trailing bytes.
        if(bytes_.size()*8-pos_>=8)return false;
        for(size_t i=pos_;i<bytes_.size()*8;++i)if((bytes_[i/8]>>(i%8))&1)return false;
        return true;
    }
private:
    uint32_t peek(unsigned bits) const {
        if(!bits)return 0;
        const unsigned shift=unsigned(pos_&7),count=(shift+bits+7)/8;
        uint64_t word=0;
        for(unsigned i=0;i<count;++i)word|=uint64_t(bytes_[pos_/8+i])<<(8*i);
        return uint32_t(word>>shift)&(bits==32?0xffffffffu:(1u<<bits)-1);
    }
    std::span<const uint8_t> bytes_;size_t pos_=0;
};
inline uint32_t zigzag(int16_t v) { return v<0?uint32_t(-2*int32_t(v)-1):uint32_t(v)*2; }
struct Rice { uint8_t k=0;Bytes bytes; };
inline std::optional<Rice> encodeRice(std::span<const int16_t> values,unsigned rawBits,bool zeroChannels=false) {
    if(values.size()>kMaxSites||rawBits<1||rawBits>16)return {};
    const uint32_t limit=uint32_t(1)<<rawBits;
    for(auto v:values)if(zigzag(v)>=limit)return {};
    if(zeroChannels&&std::all_of(values.begin(),values.end(),[](int16_t v){return v==0;}))return Rice{255,{}};
    size_t best=SIZE_MAX;unsigned selected=0;
    for(unsigned k=0;k<rawBits;++k){
        size_t cost=0;
        for(auto v:values){const uint32_t q=zigzag(v)>>k;cost+=q<15?q+1+k:16+rawBits;}
        if(cost<best){best=cost;selected=k;}
    }
    BitWriter w;
    for(auto v:values){
        const uint32_t u=zigzag(v),q=u>>selected;
        const unsigned prefix=std::min(q,15u);w.value((1u<<prefix)-1,prefix);
        w.bit(0);w.value(q<15?u&((1u<<selected)-1):u,q<15?selected:rawBits);
    }
    return Rice{uint8_t(selected),std::move(w.bytes)};
}
inline std::optional<std::vector<int16_t>> decodeRice(std::span<const uint8_t> b,unsigned count,unsigned k,unsigned rawBits) {
    if(count>kMaxSites||rawBits<1||rawBits>16||b.size()>kMaxSites*4)return {};
    if(k==255u)return b.empty()?std::optional(std::vector<int16_t>(count,0)):std::nullopt;
    if(k>=rawBits)return {};
    BitReader r(b);std::vector<int16_t> values;values.reserve(count);
    for(unsigned i=0;i<count;++i){
        unsigned q=0;uint32_t tail=0;
        if(!r.unary(q))return {};
        if(!r.value(q<15?k:rawBits,tail))return {};
        const uint32_t u=q<15?(q<<k)|tail:tail;
        if(u>=(1u<<rawBits))return {};
        const int32_t v=(u&1)?-int32_t((u+1)/2):int32_t(u/2);
        values.push_back(int16_t(v));
    }
    if(!r.done())return {};
    return values;
}
inline unsigned widthFor(unsigned n) { unsigned bits=0;while((1u<<bits)<n)++bits;return bits; }
inline uint32_t fingerprintMix(uint32_t v) {
    v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);
}

// ---- Tile layout 2 (flag bit 3) -------------------------------------------
// Values are cell-major. Motion: per cell the site-0 correction (its own Rice
// parameter, byte 7 nibble: x low, y high; 15 = every site-0 value is zero and
// sends no bits), then sites 1..3 as differences from site 0 (17-bit escape,
// so any int16 pair fits). Depth: per cell sites 1..3. Decoded values are the
// same per-site residuals (relative to the cell base, in stepPower units) as
// layout 1, so a layout-2 tile reconstructs exactly what layout 1 would.
// The 32-bit check is a lane-parallel sum of mixed words bound to frame, tile
// and length, replacing the serial CRC-32C of layout 1.
inline constexpr uint8_t kLayout2=8;
inline constexpr unsigned kAnchorNone=15,kLayout2ChannelBytes=1088;
inline uint32_t tileSeed(uint64_t frame,unsigned tile,unsigned length) {
    return fingerprintMix(uint32_t(frame)^fingerprintMix(uint32_t(frame>>32)^(tile<<13)^length^0x53320001u));
}
inline uint32_t tileHash(std::span<const uint8_t> b,uint64_t frame,unsigned tile) {
    const unsigned length=unsigned(b.size());const uint32_t seed=tileSeed(frame,tile,length);uint32_t sum=0;
    for(unsigned i=0;i*4<length;++i){
        uint32_t w=0;
        if(i!=4)for(unsigned j=0;j<4&&i*4+j<length;++j)w|=uint32_t(b[i*4+j])<<(8*j);
        sum+=fingerprintMix(w^seed^(i*0x9e3779b9u));
    }
    return fingerprintMix(sum^seed);
}
inline uint32_t riceCost(int32_t v,unsigned k,unsigned rawBits) {
    const uint32_t u=v<0?uint32_t(-2*v-1):uint32_t(v)*2,q=u>>k;return q<15?q+1+k:16+rawBits;
}
// Exhaustive k, first minimum (the GPU evaluates two k per reduction, same result).
inline unsigned bestRiceK(std::span<const int32_t> values,unsigned limit,unsigned rawBits,uint32_t& bits) {
    bits=UINT32_MAX;unsigned selected=0;
    for(unsigned k=0;k<limit;++k){uint32_t c=0;for(auto v:values)c+=riceCost(v,k,rawBits);if(c<bits){bits=c;selected=k;}}
    return selected;
}
inline void putRice(BitWriter& w,int32_t v,unsigned k,unsigned rawBits) {
    const uint32_t u=v<0?uint32_t(-2*v-1):uint32_t(v)*2,q=u>>k;const unsigned prefix=std::min(q,15u);
    w.value((1u<<prefix)-1,prefix);w.bit(0);w.value(q<15?u&((1u<<k)-1):u,q<15?k:rawBits);
}
inline bool getRice(BitReader& r,unsigned k,unsigned rawBits,int32_t& v) {
    unsigned q=0;uint32_t tail=0;
    if(!r.unary(q)||!r.value(q<15?k:rawBits,tail))return false;
    const uint32_t u=q<15?(q<<k)|tail:tail;
    if(u>=(1u<<rawBits))return false;
    v=(u&1)?-int32_t((u+1)/2):int32_t(u/2);return true;
}
struct Layout2Stream { uint8_t k=255,anchorK=0;Bytes bytes; };
// motion: values site-major (site*cells+cell); depth: three sites site-major.
inline std::optional<Layout2Stream> encodeLayout2(std::span<const int16_t> values,unsigned cells,bool motion) {
    const unsigned sites=motion?4:3;if(values.size()!=cells*sites)return {};
    std::vector<int32_t> anchors,rest;
    for(unsigned c=0;c<cells;++c){
        if(motion)anchors.push_back(values[c]);
        for(unsigned s=motion?1:0;s<sites;++s)rest.push_back(int32_t(values[s*cells+c])-(motion?int32_t(values[c]):0));
    }
    const auto zero=[](const std::vector<int32_t>& v){return std::all_of(v.begin(),v.end(),[](int32_t x){return x==0;});};
    Layout2Stream out;if(zero(anchors)&&zero(rest))return out;
    const unsigned raw=motion?17:9;uint32_t bits=0;
    const unsigned k=bestRiceK(rest,motion?16:9,raw,bits);
    unsigned anchorK=kAnchorNone;if(motion&&!zero(anchors))anchorK=bestRiceK(anchors,kAnchorNone,16,bits);
    BitWriter w;unsigned at=0;
    for(unsigned c=0;c<cells;++c){
        if(motion&&anchorK!=kAnchorNone)putRice(w,anchors[c],anchorK,16);
        for(unsigned s=motion?1:0;s<sites;++s)putRice(w,rest[at++],k,raw);
    }
    out.k=uint8_t(k);out.anchorK=uint8_t(motion?anchorK:0);out.bytes=std::move(w.bytes);
    if(out.bytes.size()>kLayout2ChannelBytes)return {};
    return out;
}
inline std::optional<std::vector<int16_t>> decodeLayout2(std::span<const uint8_t> b,unsigned cells,bool motion,unsigned k,unsigned anchorK) {
    const unsigned sites=motion?4:3;
    if(b.size()>kLayout2ChannelBytes||anchorK>15||(!motion&&anchorK))return {};
    if(k==255u)return (b.empty()&&!anchorK)?std::optional(std::vector<int16_t>(cells*sites,0)):std::nullopt;
    const unsigned raw=motion?17:9;if(k>=(motion?16u:9u))return {};
    BitReader r(b);std::vector<int16_t> out(cells*sites,0);
    for(unsigned c=0;c<cells;++c){
        int32_t anchor=0;
        if(motion&&anchorK!=kAnchorNone){if(!getRice(r,anchorK,16,anchor))return {};out[c]=int16_t(anchor);}
        for(unsigned s=motion?1:0;s<sites;++s){
            int32_t v=0;if(!getRice(r,k,raw,v))return {};v+=anchor;
            if(v<-32768||v>32767)return {};
            out[s*cells+c]=int16_t(v);
        }
    }
    if(!r.done())return {};
    return out;
}

// UI payload: version, alpha-mode|full-coverage flag, palette count, reserved.
// Then optional 256-bit coverage, alpha codes, and packed RGB10 replacements.
inline std::optional<Bytes> encodeUi(const UiTile& t) {
    std::vector<unsigned> sites;std::vector<uint8_t> levels;
    for(unsigned i=0;i<kTilePixels;++i)if(t.alpha[i]){
        if(t.hudlessRgb10[i]&0xc0000000u)return {};
        sites.push_back(i);levels.push_back(t.alpha[i]);
    }
    if(sites.empty())return Bytes{};
    std::sort(levels.begin(),levels.end());levels.erase(std::unique(levels.begin(),levels.end()),levels.end());
    const unsigned mode=levels.size()==1?1:levels.size()<=16?2:3;
    const bool full=sites.size()==kTilePixels;
    Bytes out{1,uint8_t(mode|(full?16:0)),uint8_t(mode==3?0:levels.size()),0};
    if(!full){
        out.resize(36,0);for(auto i:sites)out[4+i/8]|=uint8_t(1u<<(i%8));
    }
    if(mode<=2){
        out.insert(out.end(),levels.begin(),levels.end());
        if(mode==2){
            BitWriter codes;const unsigned bits=widthFor(unsigned(levels.size()));
            for(auto i:sites)codes.value(uint32_t(std::lower_bound(levels.begin(),levels.end(),t.alpha[i])-levels.begin()),bits);
            out.insert(out.end(),codes.bytes.begin(),codes.bytes.end());
        }
    }else for(auto i:sites)out.push_back(t.alpha[i]);
    for(auto i:sites)put32(out,t.hudlessRgb10[i]);
    return out;
}
inline std::optional<UiTile> decodeUi(std::span<const uint8_t> b) {
    UiTile out;if(b.empty())return out;
    if(b.size()<4||b.size()>1320||b[0]!=1||b[1]&~19u||b[3])return {};
    const unsigned mode=b[1]&3u,palette=b[2];const bool full=(b[1]&16)!=0;
    if(mode<1||mode>3||(mode==1&&palette!=1)||(mode==2&&(palette<2||palette>16))||(mode==3&&palette))return {};
    size_t at=4;std::vector<unsigned> sites;
    if(full){for(unsigned i=0;i<kTilePixels;++i)sites.push_back(i);}
    else {
        if(b.size()-at<32)return {};
        for(unsigned i=0;i<kTilePixels;++i)if((b[at+i/8]>>(i%8))&1)sites.push_back(i);
        at+=32;if(sites.empty()||sites.size()==kTilePixels)return {};
    }
    if(mode<=2){
        if(b.size()-at<palette)return {};
        auto levels=b.subspan(at,palette);at+=palette;
        for(unsigned i=0;i<palette;++i)if(!levels[i]||(i&&levels[i]<=levels[i-1]))return {};
        if(mode==1){for(auto i:sites)out.alpha[i]=levels[0];}
        else {
            const unsigned bits=widthFor(palette);const size_t bytes=(sites.size()*bits+7)/8;
            if(b.size()-at<bytes)return {};
            BitReader r(b.subspan(at,bytes));at+=bytes;
            for(auto i:sites){uint32_t v;if(!r.value(bits,v)||v>=palette)return {};out.alpha[i]=levels[v];}
            if(!r.done())return {};
        }
    }else {
        if(b.size()-at<sites.size())return {};
        for(auto i:sites){if(!b[at])return {};out.alpha[i]=b[at++];}
    }
    if(b.size()-at!=sites.size()*4)return {};
    for(auto i:sites){const uint32_t rgb=get32(b,unsigned(at));at+=4;if(rgb&0xc0000000u)return {};out.hudlessRgb10[i]=rgb;}
    return out;
}
// layout2 (native encoder since the rate-control build): see kLayout2 above.
inline std::optional<Bytes> encodeTile(const Tile& tile,uint64_t sourceFrame,bool zeroChannels=false,bool layout2=false) {
    const unsigned count=unsigned(tile.detail[0].size());
    const bool fullMotion=count==128||count==256;
    if((count!=96&&count!=192&&!fullMotion)||tile.stepPower>5||(layout2&&!fullMotion))return {};
    const unsigned depthCount=fullMotion?count*3/4:count;
    std::array<Rice,3> streams;uint8_t anchorK=0;
    for(unsigned i=0;i<3;++i){
        if(tile.detail[i].size()!=(i==2?depthCount:count))return {};
        if(i==2)for(auto v:tile.detail[i])if(v < -255 || v > 255)return {};
        if(layout2){
            auto r=encodeLayout2(tile.detail[i],count/4,i<2);if(!r)return {};
            streams[i]=Rice{r->k,std::move(r->bytes)};anchorK|=uint8_t(r->anchorK<<(4*i));
            continue;
        }
        auto r=encodeRice(tile.detail[i],i==2?9:16,zeroChannels);if(!r)return {};streams[i]=std::move(*r);
    }
    Bytes ui;
    if(tile.ui){auto b=encodeUi(*tile.ui);if(!b)return {};ui=std::move(*b);}
    Bytes out;put16(out,tile.id);out.push_back(uint8_t((tile.ui?1:0)|((count==96||count==128)?2:0)|(fullMotion?4:0)|(layout2?kLayout2:0)));out.push_back(tile.stepPower);
    for(auto& r:streams)out.push_back(r.k);
    out.push_back(anchorK);
    for(auto& r:streams)put16(out,uint16_t(r.bytes.size()));
    put16(out,uint16_t(ui.size()));put32(out,0);
    for(auto& r:streams)out.insert(out.end(),r.bytes.begin(),r.bytes.end());
    out.insert(out.end(),ui.begin(),ui.end());
    if(out.size()>kMaxTileBytes)return {};
    const uint32_t check=layout2?tileHash(out,sourceFrame,tile.id):boundCrc(out,sourceFrame,tile.id);
    for(unsigned i=0;i<4;++i)out[16+i]=uint8_t(check>>(i*8));
    return out;
}
inline std::optional<Tile> decodeTile(std::span<const uint8_t> b,uint64_t sourceFrame,uint16_t expectedTile) {
    if(b.size()<kTileHeader||b.size()>kMaxTileBytes||get16(b,0)!=expectedTile||b[2]&~15u||b[3]>5)return {};
    const bool layout2=(b[2]&kLayout2)!=0;
    if(layout2?!(b[2]&4)||(b[7]&0xf0u&&b[5]==255)||(b[7]&0x0fu&&b[4]==255):b[7]!=0)return {};
    size_t total=kTileHeader;
    for(unsigned i=0;i<4;++i)total+=get16(b,8+i*2);
    if(total!=b.size()||(!(b[2]&1)&&get16(b,14)))return {};
    Bytes checked(b.begin(),b.end());const uint32_t crc=get32(b,16);
    std::fill(checked.begin()+16,checked.begin()+20,uint8_t(0));
    if((layout2?tileHash(checked,sourceFrame,expectedTile):boundCrc(checked,sourceFrame,expectedTile))!=crc)return {};
    Tile out;out.id=expectedTile;out.stepPower=b[3];
    const unsigned count=(b[2]&4)?((b[2]&2)?128:256):((b[2]&2)?96:192);
    const unsigned depthCount=(b[2]&4)?count*3/4:count;size_t at=kTileHeader;
    for(unsigned i=0;i<3;++i){
        const unsigned length=get16(b,8+i*2);
        auto v=layout2?decodeLayout2(b.subspan(at,length),count/4,i<2,b[4+i],i<2?(b[7]>>(4*i))&15u:0u)
                      :decodeRice(b.subspan(at,length),(i==2?depthCount:count),b[4+i],i==2?9:16);
        if(!v)return {};
        if(i==2)for(auto z:*v)if(z < -255 || z > 255)return {};
        out.detail[i]=std::move(*v);at+=length;
    }
    if(b[2]&1){auto ui=decodeUi(b.subspan(at,get16(b,14)));if(!ui)return {};out.ui=std::move(*ui);}
    return out;
}

struct FrameInfo {
    uint64_t sourceFrame=0;
    bool uiSourceKnown=false;
    uint64_t baseFingerprint=0;
    bool baseBound=false;
};
// Non-adversarial 64-bit association check over the canonical decoded base
// words, including V2's top-row replacement. The 8-bit transport counter alone
// aliases every 256 game frames and cannot establish this association.
inline uint64_t baseFingerprint(std::span<const uint32_t> words) {
    uint32_t lo=0,hi=0;
    for(unsigned i=0;i<words.size();++i){
        lo^=fingerprintMix(words[i]^(i*0x9e3779b9u));
        hi^=fingerprintMix(std::rotl(words[i],13)^(i*0x85ebca6bu)^0xc2b2ae35u);
    }
    return uint64_t(lo)|(uint64_t(hi)<<32);
}
inline constexpr unsigned kCols=120,kRows=68,kTiles=kCols*kRows,kFrameHeader=64;
inline constexpr unsigned kFrameCapacity=1920*1080-352;
inline void overwrite32(Bytes& b,unsigned at,uint32_t v) {
    for(unsigned i=0;i<4;++i)b[at+i]=uint8_t(v>>(i*8));
}
inline std::optional<Bytes> encodeFrame(std::span<const Tile> tiles,FrameInfo info,unsigned budget=kFrameCapacity,bool zeroChannels=false) {
    if(tiles.size()!=kTiles||budget>kFrameCapacity||budget<kFrameHeader+4*(kTiles+1))return {};
    Bytes out{'E','G','S','4',1,uint8_t(unsigned(info.uiSourceKnown)|(unsigned(info.baseBound)<<1)),3,2};
    for(unsigned i=0;i<8;++i)out.push_back(uint8_t(info.sourceFrame>>(i*8)));
    for(unsigned v:{2560u,1440u,1920u,1080u,kCols,kRows,kTiles,0u})put16(out,uint16_t(v));
    out.resize(kFrameHeader+4*(kTiles+1),0);
    if(info.baseBound){overwrite32(out,40,uint32_t(info.baseFingerprint));overwrite32(out,44,uint32_t(info.baseFingerprint>>32));}
    for(unsigned i=0;i<kTiles;++i){
        if(tiles[i].id!=i||(!info.uiSourceKnown&&tiles[i].ui))return {};
        const unsigned count=unsigned(tiles[i].detail[0].size());
        if((i/kCols==kRows-1)?(count!=96&&count!=128):(count!=192&&count!=256))return {};
        auto record=encodeTile(tiles[i],info.sourceFrame,zeroChannels);if(!record||record->size()>budget-out.size())return {};
        overwrite32(out,kFrameHeader+4*i,uint32_t(out.size()));
        out.insert(out.end(),record->begin(),record->end());
    }
    overwrite32(out,kFrameHeader+4*kTiles,uint32_t(out.size()));
    overwrite32(out,32,uint32_t(out.size()));
    // Header+directory CRC; tile CRCs permit independent base fallback.
    const uint32_t crc=boundCrc(std::span(out).first(kFrameHeader+4*(kTiles+1)),info.sourceFrame,0xffff);
    overwrite32(out,36,crc);
    return out;
}
// ---- Guaranteed fit (native rate control) ----------------------------------
// When the records exceed the wire, whole tiles are omitted (an absent tile
// reconstructs the base on the PC) in ascending priority:
//   bit 7    a depth discontinuity (silhouette) inside the tile: dropped last;
//   bits 3-6 motion error the base fallback would leave, per byte saved
//            (octaves of sum|residual| in 1/8 px over record bytes);
//   bits 0-2 a per-frame hash of the tile id, so the cut through one level
//            moves every frame instead of always hitting the same tiles.
// The cut is the smallest threshold T with header+directory+sum(len, prio>=T)
// <= capacity, found by an 8-step binary search that every native scan group
// repeats identically.
inline constexpr unsigned kEdgeDepthCodes=4,kLevelBias=6;
inline unsigned floorLog2(uint32_t v) { return 31u-unsigned(std::countl_zero(v|1u)); }
inline uint32_t tileDither(unsigned tile,uint32_t frameLo) { return ((uint32_t(tile)^(frameLo*0x9e3779b9u))*0x85ebca6bu)>>29; }
inline uint8_t tilePriority(uint32_t motionError,unsigned bytes,bool edge,unsigned tile,uint32_t frameLo) {
    int level=motionError?int(floorLog2(motionError))-int(floorLog2(bytes))+int(kLevelBias):0;
    level=std::clamp(level,0,15);
    return uint8_t((edge?128u:0u)|(unsigned(level)<<3)|tileDither(tile,frameLo));
}
inline uint8_t tilePriority(const Tile& t,unsigned bytes,uint32_t frameLo) {
    uint32_t error=0;bool edge=false;
    for(unsigned ch=0;ch<2;++ch)for(auto v:t.detail[ch])error+=uint32_t(std::abs(int32_t(v)))<<t.stepPower;
    for(auto z:t.detail[2])edge=edge||std::abs(int32_t(z))>=int32_t(kEdgeDepthCodes);
    return tilePriority(error,bytes,edge,t.id,frameLo);
}
inline unsigned fitThreshold(std::span<const uint32_t> lengths,std::span<const uint8_t> priority,unsigned capacity=kFrameCapacity) {
    const auto size=[&](unsigned t){uint64_t n=kFrameHeader+4*(kTiles+1);for(unsigned i=0;i<lengths.size();++i)if(priority[i]>=t)n+=lengths[i];return n;};
    if(size(0)<=capacity)return 0;
    unsigned lo=0,hi=256;
    while(hi-lo>1){const unsigned mid=(lo+hi)/2;if(size(mid)<=capacity)hi=mid;else lo=mid;}
    return hi;
}
struct FitFrame { Bytes packet;unsigned threshold=0,present=0,omitted=0,omittedEdge=0;uint64_t wanted=0;std::vector<uint8_t> priority;std::vector<uint8_t> kept; };
// Canonical bytes of the native pipeline: exact-zero tiles absent, layout 2,
// zero channels, priority omission only when the frame would not fit.
inline std::optional<FitFrame> encodeFrameFit(std::span<const Tile> tiles,FrameInfo info,unsigned capacity=kFrameCapacity) {
    if(tiles.size()!=kTiles||capacity>kFrameCapacity)return {};
    std::vector<Bytes> records(kTiles);std::vector<uint32_t> lengths(kTiles,0);FitFrame fit;fit.priority.assign(kTiles,0);fit.kept.assign(kTiles,0);
    for(unsigned i=0;i<kTiles;++i){
        const auto& t=tiles[i];
        if(t.id!=i||(!info.uiSourceKnown&&t.ui))return {};
        const unsigned count=unsigned(t.detail[0].size());
        if((i/kCols==kRows-1)?(count!=128):(count!=256))return {};
        bool zero=!t.ui;for(const auto& ch:t.detail)for(auto v:ch)zero=zero&&v==0;
        if(zero)continue;
        auto record=encodeTile(t,info.sourceFrame,true,true);if(!record)continue;
        lengths[i]=unsigned(record->size());fit.priority[i]=tilePriority(t,lengths[i],uint32_t(info.sourceFrame));records[i]=std::move(*record);
    }
    fit.threshold=fitThreshold(lengths,fit.priority,capacity);
    fit.wanted=kFrameHeader+4*(kTiles+1);for(auto n:lengths)fit.wanted+=n;
    Bytes out{'E','G','S','4',1,uint8_t(unsigned(info.uiSourceKnown)|(unsigned(info.baseBound)<<1)),3,2};
    for(unsigned i=0;i<8;++i)out.push_back(uint8_t(info.sourceFrame>>(i*8)));
    for(unsigned v:{2560u,1440u,1920u,1080u,kCols,kRows,kTiles,0u})put16(out,uint16_t(v));
    out.resize(kFrameHeader+4*(kTiles+1),0);
    if(info.baseBound){overwrite32(out,40,uint32_t(info.baseFingerprint));overwrite32(out,44,uint32_t(info.baseFingerprint>>32));}
    for(unsigned i=0;i<kTiles;++i){
        overwrite32(out,kFrameHeader+4*i,uint32_t(out.size()));
        if(!lengths[i])continue;
        if(fit.priority[i]<fit.threshold){++fit.omitted;fit.omittedEdge+=fit.priority[i]>=128;continue;}
        out.insert(out.end(),records[i].begin(),records[i].end());++fit.present;fit.kept[i]=1;
    }
    overwrite32(out,kFrameHeader+4*kTiles,uint32_t(out.size()));
    overwrite32(out,32,uint32_t(out.size()));
    if(out.size()>capacity)return {};
    overwrite32(out,36,boundCrc(std::span(out).first(kFrameHeader+4*(kTiles+1)),info.sourceFrame,0xffff));
    fit.packet=std::move(out);return fit;
}
struct DecodedFrame {
    FrameInfo info;
    std::vector<std::optional<Tile>> tiles;
    unsigned rejected=0;
};
inline bool validateFrameEnvelope(std::span<const uint8_t> b,FrameInfo expected) {
    constexpr unsigned directoryEnd=kFrameHeader+4*(kTiles+1);
    if(b.size()<directoryEnd||b.size()>kFrameCapacity||b[0]!='E'||b[1]!='G'||b[2]!='S'||b[3]!='4'||b[4]!=1||(b[5]&~3u)||b[6]!=3||b[7]!=2)return false;
    uint64_t frame=0;for(unsigned i=0;i<8;++i)frame|=uint64_t(b[8+i])<<(i*8);
    if(frame!=expected.sourceFrame||bool(b[5]&1u)!=expected.uiSourceKnown||bool(b[5]&2u)!=expected.baseBound)return false;
    if(get16(b,16)!=2560||get16(b,18)!=1440||get16(b,20)!=1920||get16(b,22)!=1080||get16(b,24)!=kCols||get16(b,26)!=kRows||get16(b,28)!=kTiles||get16(b,30)||get32(b,32)!=b.size())return false;
    if(expected.baseBound&&(get32(b,40)!=uint32_t(expected.baseFingerprint)||get32(b,44)!=uint32_t(expected.baseFingerprint>>32)))return false;
    for(unsigned i=expected.baseBound?48:40;i<kFrameHeader;++i)if(b[i])return false;
    Bytes header(b.begin(),b.begin()+directoryEnd);const uint32_t crc=get32(header,36);overwrite32(header,36,0);
    if(boundCrc(header,frame,0xffff)!=crc||get32(b,kFrameHeader)!=directoryEnd||get32(b,kFrameHeader+4*kTiles)!=b.size())return false;
    for(unsigned i=0;i<kTiles;++i){unsigned start=get32(b,kFrameHeader+4*i),end=get32(b,kFrameHeader+4*(i+1));
        if(start<directoryEnd||end<start||end>b.size()||end-start>kMaxTileBytes)return false;}
    return true;
}
inline std::optional<DecodedFrame> decodeFrame(std::span<const uint8_t> b,FrameInfo expected) {
    constexpr unsigned directoryEnd=kFrameHeader+4*(kTiles+1);
    if(!validateFrameEnvelope(b,expected))return {};
    const uint64_t frame=expected.sourceFrame;
    DecodedFrame out;out.info=expected;out.tiles.resize(kTiles);
    for(unsigned i=0;i<kTiles;++i){
        const unsigned start=get32(b,kFrameHeader+4*i),end=get32(b,kFrameHeader+4*(i+1));
        if(start<directoryEnd||end<start||end>b.size()||end-start>kMaxTileBytes)return {};
        auto tile=decodeTile(b.subspan(start,end-start),frame,uint16_t(i));
        if(tile){
            const unsigned count=unsigned(tile->detail[0].size());
            if((i/kCols==kRows-1)?(count!=96&&count!=128):(count!=192&&count!=256))tile.reset();
            else if(!expected.uiSourceKnown&&tile->ui)tile.reset();
        }
        if(!tile)++out.rejected;
        out.tiles[i]=std::move(tile);
    }
    return out;
}
}

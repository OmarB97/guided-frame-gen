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
inline constexpr unsigned kFrameCapacity=1920*1080-352-4096;   // the last 4,096 bytes of the data picture carry the console's camera (docs/data-format.md, "The camera")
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
struct FitFrame { Bytes packet;unsigned threshold=0,present=0,omitted=0,omittedEdge=0;uint64_t wanted=0;std::vector<uint8_t> priority;std::vector<uint8_t> kept;
    unsigned hudTiles=0,hudBytes=0;bool allInterface=false; };   // set by encodeFrame5Hud only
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

// ---- EGS5: one data picture per game frame ---------------------------------
// The base picture is not sent. Its 518,400 sample words (X12<<20|Y12<<8|D8,
// the top-row replacement included) travel in the packet: every tile record
// starts with a coarse record that holds the tile's 64 words (32 in the bottom
// row), lossless. The fine layer is the EGS4 tile record, byte for byte, right
// after it. Every tile has a coarse record; no tile needs another to decode.
//   Coarse record, a multiple of 4 bytes:
//      0      flags: kCoarse always, 2 = bottom-row tile, kCoarseHasFine
//      1      record length / 4
//      2..4   Rice parameter of the X, Y and D streams; 255 = every
//             difference is zero and the stream has no bytes
//      5..7   byte length of the X, Y and D streams
//      8..11  the first cell's word as it is
//     12..15  check (coarseHash, this field counted as zero)
//     16      X stream, Y stream, D stream, then zero bytes to a multiple of 4
//   A stream holds cells 1.. row by row: the value minus its prediction from
//   the cells to the left, above and above-left inside the tile (left alone in
//   the top row, above alone in the left column, else the median rule), as the
//   signed Rice code of the fine streams with a 13-bit (X, Y) or 9-bit (D)
//   escape. X and Y are the 12-bit codes as signed integers in the order of
//   the values (coarseSigned: +0 is 0, -0 is -1); D is the 8-bit code.
// kCoarseHasFine: the tile has a refinement. When the tile record ends with
// its coarse record all the same, the fine streams were left out because the
// packet was over the room; the tile then reads as its coarse words alone,
// like a tile without refinement. Only fine records are ever left out
// (second::tilePriority, lowest first); the coarse record of every tile goes.
inline constexpr uint8_t kCoarse=16,kCoarseHasFine=32,kCoarseHasHud=64;
inline constexpr unsigned kCoarseHeader=16,kGridW=960,kGridH=540,kBaseWords=kGridW*kGridH;
inline int32_t coarseSigned(uint32_t code) { return (code&0x800u)?-1-int32_t(code&0x7ffu):int32_t(code&0x7ffu); }
inline uint32_t coarseCode(int32_t v) { return v<0?0x800u|uint32_t(-1-v):uint32_t(v); }
inline int32_t coarseChannel(uint32_t word,unsigned ch) {
    return ch==0?coarseSigned(word>>20):ch==1?coarseSigned((word>>8)&4095u):int32_t(word&255u);
}
// left, above, above-left
inline int32_t medianPredict(int32_t a,int32_t b,int32_t c) {
    const int32_t lo=std::min(a,b),hi=std::max(a,b);return c>=hi?lo:c<=lo?hi:a+b-c;
}
inline int32_t coarsePredict(std::span<const int32_t> v,unsigned cell) {
    const unsigned x=cell&7u,y=cell>>3;
    return !y?v[cell-1]:!x?v[cell-8]:medianPredict(v[cell-1],v[cell-8],v[cell-9]);
}
inline uint32_t coarseHash(std::span<const uint8_t> b,uint64_t frame,unsigned tile) {
    const unsigned length=unsigned(b.size());uint32_t sum=0;
    const uint32_t seed=fingerprintMix(uint32_t(frame)^fingerprintMix(uint32_t(frame>>32)^(tile<<13)^length^0x43350001u));
    for(unsigned i=0;i*4<length;++i){
        uint32_t w=0;
        if(i!=3)for(unsigned j=0;j<4&&i*4+j<length;++j)w|=uint32_t(b[i*4+j])<<(8*j);
        sum+=fingerprintMix(w^seed^(i*0x9e3779b9u));
    }
    return fingerprintMix(sum^seed);
}
inline unsigned tileCells(unsigned tile) { return tile/kCols==kRows-1?32u:64u; }
// words: the tile's cells row by row (64, or 32 in the bottom row).
inline std::optional<Bytes> encodeCoarse(std::span<const uint32_t> words,unsigned tile,uint64_t frame,bool hasFine,bool hasHud=false) {
    if(tile>=kTiles||words.size()!=tileCells(tile))return {};
    const unsigned cells=unsigned(words.size());
    Bytes out(kCoarseHeader,0);std::array<Bytes,3> streams;
    out[0]=uint8_t(kCoarse|(cells==32?2u:0u)|(hasFine?kCoarseHasFine:0u)|(hasHud?kCoarseHasHud:0u));
    for(unsigned ch=0;ch<3;++ch){
        std::vector<int32_t> v(cells),r;
        for(unsigned c=0;c<cells;++c)v[c]=coarseChannel(words[c],ch);
        for(unsigned c=1;c<cells;++c)r.push_back(v[c]-coarsePredict(v,c));
        if(std::all_of(r.begin(),r.end(),[](int32_t x){return x==0;})){out[2+ch]=255;continue;}
        const unsigned raw=ch==2?9:13;uint32_t bits=0;
        const unsigned k=bestRiceK(r,raw,raw,bits);
        BitWriter w;for(auto x:r)putRice(w,x,k,raw);
        out[2+ch]=uint8_t(k);out[5+ch]=uint8_t(w.bytes.size());streams[ch]=std::move(w.bytes);
    }
    overwrite32(out,8,words[0]);
    for(auto& s:streams)out.insert(out.end(),s.begin(),s.end());
    out.resize((out.size()+3)&~size_t(3),0);out[1]=uint8_t(out.size()/4);
    overwrite32(out,12,coarseHash(out,frame,tile));
    return out;
}
struct CoarseTile { std::array<uint32_t,64> words{};unsigned cells=0,bytes=0;bool hasFine=false,hasHud=false; };
// b: the tile record from its first byte; the coarse record's own length is in byte 1.
// hudKnown: the packet's flags byte is 3, so a coarse record may carry kCoarseHasHud.
inline std::optional<CoarseTile> decodeCoarse(std::span<const uint8_t> b,uint64_t frame,unsigned tile,bool hudKnown=false) {
    if(tile>=kTiles||b.size()<kCoarseHeader)return {};
    const unsigned cells=tileCells(tile),length=unsigned(b[1])*4u;
    if(length<kCoarseHeader||length>b.size()||(b[0]&~(kCoarseHasFine|(hudKnown?kCoarseHasHud:0u)))!=(kCoarse|(cells==32?2u:0u)))return {};
    const auto record=b.first(length);
    if(coarseHash(record,frame,tile)!=get32(record,12))return {};
    CoarseTile out;out.cells=cells;out.bytes=length;out.hasFine=(b[0]&kCoarseHasFine)!=0;out.hasHud=(b[0]&kCoarseHasHud)!=0;
    const uint32_t first=get32(record,8);unsigned at=kCoarseHeader;
    std::array<std::array<int32_t,64>,3> value{};
    for(unsigned ch=0;ch<3;++ch){
        const unsigned k=record[2+ch],bytes=record[5+ch],raw=ch==2?9:13;
        if(bytes>length-at||(k==255u?bytes!=0:(k>=raw||!bytes)))return {};
        BitReader reader(record.subspan(at,bytes));at+=bytes;
        std::span<int32_t> v(value[ch].data(),cells);v[0]=coarseChannel(first,ch);
        for(unsigned c=1;c<cells;++c){
            int32_t r=0;
            if(k!=255u&&!getRice(reader,k,raw,r))return {};
            v[c]=coarsePredict(v,c)+r;
            if(ch==2?(v[c]<0||v[c]>255):(v[c]<-2048||v[c]>2047))return {};
        }
        if(!reader.done())return {};
    }
    // Canonical padding: fewer than four bytes, all zero.
    if(length-at>=4)return {};
    for(unsigned i=at;i<length;++i)if(record[i])return {};
    for(unsigned c=0;c<cells;++c)out.words[c]=(coarseCode(value[0][c])<<20)|(coarseCode(value[1][c])<<8)|uint32_t(value[2][c]);
    return out;
}
// Where cell c of a tile sits in the 960x540 grid.
inline unsigned tileCellIndex(unsigned tile,unsigned cell) { return ((tile/kCols)*8u+(cell>>3))*kGridW+(tile%kCols)*8u+(cell&7u); }
// ---- HUD records (docs/data-format.md; console/packer/hud_ref.py is the same in Python) ----
// A game frame carries the pixels (X, Y) of the game's 3840x2160 HUD picture with X + Y + frame even: the two
// pixels of every 2x2 block that pick pictures A and B take. A pick is R | G<<8 | B<<16 | A<<24, the pixel's four
// 8-bit values unchanged. A tile (32x32 pixels, 32x16 in the bottom row) has eight picks for each of its cells
// (4x4 pixels), pick j = 2r + i: row r of the cell, i = 0, 1 from the left. A tile has a HUD record when one of
// its picks has A above 0; the record then holds all its picks exactly:
//      0      kHud, | 2 in the bottom row of tiles
//      1      form (1)
//      2..3   record length in bytes: 12 + cells + 4m
//      4..5   m, the picks sent in full
//      6..7   zero
//      8..11  check (hudHash, this field counted as zero)
//     12      the map, one byte for each cell: bit j = pick j is sent in full
//     ..      the picks sent in full, cell by cell
// A pick that is not sent equals the pick two pixels to its left (hudBefore; 0 at the tile's left edge); a pick is
// sent exactly when it differs from that value, so a tile's bytes are fixed by its picks.
// In the packet the HUD record follows the tile's coarse record (kCoarseHasHud) and the fine record follows it.
// Room: the coarse records always go, then every HUD record, and the fine records take what is left. When the HUD
// records do not fit beside the coarse layer, none is sent and no fine record either (kHudAllInterface).
// Packet header: flags byte 3 = bytes 48..63 are HudFields; 2 = no HUD fields, those bytes zero.
inline constexpr uint8_t kHud=64,kHudForm=1,kHudRecords=1,kHudAllInterface=2,kHudPicksWithout=4;
inline constexpr unsigned kHudHeader=12,kHudMaxBytes=kHudHeader+64+512*4;
inline constexpr uint32_t kHudNotChecked=0xffffffffu;
using HudPicks=std::vector<uint32_t>;
inline void hudPickXY(unsigned tile,unsigned cell,unsigned j,uint64_t frame,unsigned& x,unsigned& y) {
    const unsigned r=j>>1,i=j&1u;
    x=(tile%120u)*32u+(cell&7u)*4u+2u*i+((r+unsigned(frame))&1u);y=(tile/120u)*32u+(cell>>3)*4u+r;
}
inline uint32_t hudHash(std::span<const uint8_t> b,uint64_t frame,unsigned tile) {
    const unsigned length=unsigned(b.size());uint32_t sum=0;
    const uint32_t seed=fingerprintMix(uint32_t(frame)^fingerprintMix(uint32_t(frame>>32)^(tile<<13)^length^0x48550001u));
    for(unsigned i=0;i*4<length;++i){
        uint32_t w=0;
        if(i!=2)for(unsigned j=0;j<4&&i*4+j<length;++j)w|=uint32_t(b[i*4+j])<<(8*j);
        sum+=fingerprintMix(w^seed^(i*0x9e3779b9u));
    }
    return fingerprintMix(sum^seed);
}
inline uint32_t hudBefore(std::span<const uint32_t> picks,unsigned cell,unsigned j) {
    return (j&1u)?picks[cell*8u+j-1u]:(cell&7u)?picks[(cell-1u)*8u+j+1u]:0u;
}
// picks: cells * 8 values. Empty when no pick has A above 0 (the tile has no record).
inline Bytes encodeHud(std::span<const uint32_t> picks,unsigned tile,uint64_t frame) {
    if(tile>=120u*68u||picks.size()!=(tile/120u==67u?32u:64u)*8u)return {};
    const unsigned cells=unsigned(picks.size())/8u;
    if(std::none_of(picks.begin(),picks.end(),[](uint32_t p){return (p>>24)!=0;}))return {};
    Bytes out(kHudHeader+cells,0);unsigned sent=0;
    for(unsigned c=0;c<cells;++c)for(unsigned j=0;j<8;++j)if(picks[c*8+j]!=hudBefore(picks,c,j)){
        out[kHudHeader+c]|=uint8_t(1u<<j);put32(out,picks[c*8+j]);++sent;
    }
    out[0]=uint8_t(kHud|(cells==32?2u:0u));out[1]=kHudForm;
    out[2]=uint8_t(out.size());out[3]=uint8_t(out.size()>>8);out[4]=uint8_t(sent);out[5]=uint8_t(sent>>8);
    const uint32_t check=hudHash(out,frame,tile);
    for(unsigned i=0;i<4;++i)out[8+i]=uint8_t(check>>(i*8));
    return out;
}
// The length a HUD record claims (b: from its first byte to the end of the tile record); 0 = this cannot be one.
inline unsigned hudLength(std::span<const uint8_t> b) {
    if(b.size()<kHudHeader||(b[0]&~2u)!=kHud||b[1]!=kHudForm)return 0;
    const unsigned length=get16(b,2);
    return (length>kHudHeader&&length<=b.size()&&!(length&3u))?length:0;
}
// b: the record alone. None unless it is the whole, canonical record of this tile and frame.
inline std::optional<HudPicks> decodeHud(std::span<const uint8_t> b,unsigned tile,uint64_t frame) {
    if(tile>=120u*68u)return {};
    const unsigned cells=tile/120u==67u?32u:64u;
    if(hudLength(b)!=b.size()||b[0]!=(kHud|(cells==32?2u:0u))||b[6]||b[7])return {};
    const unsigned sent=get16(b,4);
    if(!sent||b.size()!=kHudHeader+cells+4u*sent||hudHash(b,frame,tile)!=get32(b,8))return {};
    unsigned marked=0;for(unsigned c=0;c<cells;++c)marked+=unsigned(std::popcount(b[kHudHeader+c]));
    if(marked!=sent)return {};
    HudPicks picks(cells*8u,0);unsigned at=kHudHeader+cells;uint32_t seen=0;
    for(unsigned c=0;c<cells;++c)for(unsigned j=0;j<8;++j){
        uint32_t value=hudBefore(picks,c,j);
        if((b[kHudHeader+c]>>j)&1u){const uint32_t v=get32(b,at);at+=4;if(v==value)return {};value=v;}
        picks[c*8+j]=value;seen|=value>>24;
    }
    if(!seen)return {};
    return picks;
}
// Packet bytes 48..63 when the flags byte is 3.
struct HudFields {
    // rule 1: in light, finished = scene x (1 - (A/255)^e) + W x M709to2020 x (c/255)^2.2 + 0.00264 nits, as PQ codes;
    // exponent = e in ten-thousandths, brightness = W in nits. kib: the HUD records' bytes / 1024, rounded up.
    uint8_t bits=0,form=kHudForm,rule=0;uint16_t brightness=0,tiles=0;uint32_t checkCount=kHudNotChecked;uint16_t exponent=0,kib=0;
    bool operator==(const HudFields&) const = default;
};
// What the console build passes on, and whether it found the game's HUD picture for this frame.
// picksWithout: the second console build was asked for pick pictures without the HUD (switch value 11 or 12) and
// found the game's picture without the HUD as well; byte 48 then has kHudPicksWithout, but never together with
// "all interface" or with the HUD picture not found. check: bytes 56..59, the running total of the console's own
// check (31 bits), or kHudNotChecked. The defaults are the first build's packet.
struct HudSource { bool found=true;uint8_t rule=0;uint16_t brightness=0,exponent=0;bool picksWithout=false;uint32_t check=kHudNotChecked; };
// Canonical EGS5 bytes: base = the 518,400 words; tiles = the fine layer as for
// encodeFrameFit (an all-zero tile has no fine record). The fingerprint of the
// words is always written. When the packet would be over the room, fine
// records are left out by fitThreshold; fails only if the coarse layer alone
// does not fit.
inline std::optional<FitFrame> encodeFrame5(std::span<const uint32_t> base,std::span<const Tile> tiles,uint64_t sourceFrame,unsigned capacity=kFrameCapacity) {
    constexpr unsigned directoryEnd=kFrameHeader+4*(kTiles+1);
    if(base.size()!=kBaseWords||tiles.size()!=kTiles||capacity>kFrameCapacity)return {};
    std::vector<Bytes> fine(kTiles),coarse(kTiles);std::vector<uint32_t> lengths(kTiles,0);
    FitFrame fit;fit.priority.assign(kTiles,0);fit.kept.assign(kTiles,0);uint64_t coarseBytes=0;
    for(unsigned i=0;i<kTiles;++i){
        const auto& t=tiles[i];
        if(t.id!=i||t.ui||t.detail[0].size()!=tileCells(i)*4)return {};
        bool zero=true;for(const auto& ch:t.detail)for(auto v:ch)zero=zero&&v==0;
        if(!zero)if(auto record=encodeTile(t,sourceFrame,true,true)){
            lengths[i]=unsigned(record->size());fit.priority[i]=tilePriority(t,lengths[i],uint32_t(sourceFrame));fine[i]=std::move(*record);
        }
        std::array<uint32_t,64> words{};const unsigned cells=tileCells(i);
        for(unsigned c=0;c<cells;++c)words[c]=base[tileCellIndex(i,c)];
        auto record=encodeCoarse(std::span(words).first(cells),i,sourceFrame,lengths[i]!=0);
        if(!record||record->size()+lengths[i]>kMaxTileBytes)return {};
        coarseBytes+=record->size();coarse[i]=std::move(*record);
    }
    if(directoryEnd+coarseBytes>capacity)return {};
    fit.threshold=fitThreshold(lengths,fit.priority,unsigned(capacity-coarseBytes));
    fit.wanted=directoryEnd+coarseBytes;for(auto n:lengths)fit.wanted+=n;
    Bytes out{'E','G','S','5',1,2,3,2};
    for(unsigned i=0;i<8;++i)out.push_back(uint8_t(sourceFrame>>(i*8)));
    for(unsigned v:{2560u,1440u,1920u,1080u,kCols,kRows,kTiles,0u})put16(out,uint16_t(v));
    out.resize(directoryEnd,0);
    const uint64_t fingerprint=baseFingerprint(base);
    overwrite32(out,40,uint32_t(fingerprint));overwrite32(out,44,uint32_t(fingerprint>>32));
    for(unsigned i=0;i<kTiles;++i){
        overwrite32(out,kFrameHeader+4*i,uint32_t(out.size()));
        out.insert(out.end(),coarse[i].begin(),coarse[i].end());
        if(!lengths[i])continue;
        if(fit.priority[i]<fit.threshold){++fit.omitted;fit.omittedEdge+=fit.priority[i]>=128;continue;}
        out.insert(out.end(),fine[i].begin(),fine[i].end());++fit.present;fit.kept[i]=1;
    }
    overwrite32(out,kFrameHeader+4*kTiles,uint32_t(out.size()));
    overwrite32(out,32,uint32_t(out.size()));
    if(out.size()>capacity)return {};
    overwrite32(out,36,boundCrc(std::span(out).first(directoryEnd),sourceFrame,0xffff));
    fit.packet=std::move(out);return fit;
}
// encodeFrame5 with HUD records. hud: for each tile its picks of this frame (cells * 8), or empty = no pick of
// the tile has A above 0. The flags byte is 3 and bytes 48..63 are the HUD fields; apart from those and the CRC, a
// frame without any HUD is encodeFrame5's packet. A tile whose coarse, HUD and fine record together are over
// kMaxTileBytes sends no fine record (counted as left out).
inline std::optional<FitFrame> encodeFrame5Hud(std::span<const uint32_t> base,std::span<const Tile> tiles,std::span<const HudPicks> hud,
                                               uint64_t sourceFrame,HudSource source={},unsigned capacity=kFrameCapacity) {
    constexpr unsigned directoryEnd=kFrameHeader+4*(kTiles+1);
    if(base.size()!=kBaseWords||tiles.size()!=kTiles||hud.size()!=kTiles||capacity>kFrameCapacity)return {};
    std::vector<Bytes> fine(kTiles),coarse(kTiles),layer(kTiles);std::vector<uint32_t> lengths(kTiles,0);std::vector<uint8_t> tooLarge(kTiles,0);
    FitFrame fit;fit.priority.assign(kTiles,0);fit.kept.assign(kTiles,0);uint64_t coarseBytes=0,fineBytes=0;
    for(unsigned i=0;i<kTiles;++i){
        const auto& t=tiles[i];
        if(t.id!=i||t.ui||t.detail[0].size()!=tileCells(i)*4||(!hud[i].empty()&&hud[i].size()!=tileCells(i)*8))return {};
        bool zero=true;for(const auto& ch:t.detail)for(auto v:ch)zero=zero&&v==0;
        if(!zero)if(auto record=encodeTile(t,sourceFrame,true,true)){
            lengths[i]=unsigned(record->size());fit.priority[i]=tilePriority(t,lengths[i],uint32_t(sourceFrame));fine[i]=std::move(*record);
        }
        if(source.found&&!hud[i].empty())layer[i]=encodeHud(hud[i],i,sourceFrame);
        if(!layer[i].empty()){++fit.hudTiles;fit.hudBytes+=unsigned(layer[i].size());}
        std::array<uint32_t,64> words{};const unsigned cells=tileCells(i);
        for(unsigned c=0;c<cells;++c)words[c]=base[tileCellIndex(i,c)];
        auto record=encodeCoarse(std::span(words).first(cells),i,sourceFrame,lengths[i]!=0,!layer[i].empty());
        if(!record||record->size()+layer[i].size()>kMaxTileBytes)return {};
        fineBytes+=lengths[i];
        if(record->size()+layer[i].size()+lengths[i]>kMaxTileBytes){tooLarge[i]=1;lengths[i]=0;}
        coarseBytes+=record->size();coarse[i]=std::move(*record);
    }
    if(directoryEnd+coarseBytes>capacity)return {};
    fit.allInterface=directoryEnd+coarseBytes+fit.hudBytes>capacity;
    // All interface: nothing but the coarse records (the threshold is above every priority).
    fit.threshold=fit.allInterface?256u:fitThreshold(lengths,fit.priority,unsigned(capacity-coarseBytes-fit.hudBytes));
    fit.wanted=directoryEnd+coarseBytes+fit.hudBytes+fineBytes;
    Bytes out{'E','G','S','5',1,3,3,2};
    for(unsigned i=0;i<8;++i)out.push_back(uint8_t(sourceFrame>>(i*8)));
    for(unsigned v:{2560u,1440u,1920u,1080u,kCols,kRows,kTiles,0u})put16(out,uint16_t(v));
    out.resize(directoryEnd,0);
    const uint64_t fingerprint=baseFingerprint(base);
    overwrite32(out,40,uint32_t(fingerprint));overwrite32(out,44,uint32_t(fingerprint>>32));
    out[48]=!source.found?0:fit.allInterface?kHudAllInterface:uint8_t(kHudRecords|(source.picksWithout?kHudPicksWithout:0));out[49]=kHudForm;out[50]=source.rule;
    out[52]=uint8_t(source.brightness);out[53]=uint8_t(source.brightness>>8);out[54]=uint8_t(fit.hudTiles);out[55]=uint8_t(fit.hudTiles>>8);
    overwrite32(out,56,source.check);overwrite32(out,60,uint32_t(source.exponent)|(uint32_t((fit.hudBytes+1023u)/1024u)<<16));
    for(unsigned i=0;i<kTiles;++i){
        overwrite32(out,kFrameHeader+4*i,uint32_t(out.size()));
        out.insert(out.end(),coarse[i].begin(),coarse[i].end());
        if(!fit.allInterface)out.insert(out.end(),layer[i].begin(),layer[i].end());
        if(fine[i].empty())continue;
        if(tooLarge[i]||fit.priority[i]<fit.threshold){++fit.omitted;fit.omittedEdge+=fit.priority[i]>=128;continue;}
        out.insert(out.end(),fine[i].begin(),fine[i].end());++fit.present;fit.kept[i]=1;
    }
    overwrite32(out,kFrameHeader+4*kTiles,uint32_t(out.size()));
    overwrite32(out,32,uint32_t(out.size()));
    if(out.size()>capacity)return {};
    overwrite32(out,36,boundCrc(std::span(out).first(directoryEnd),sourceFrame,0xffff));
    fit.packet=std::move(out);return fit;
}
// hudState: no HUD at this frame's picks of the tile; its picks, read; a HUD record that failed (the tile keeps
// the last good HUD); a HUD record that is not in the packet (all interface); the coarse record failed.
enum : uint8_t { kHudStateNone=0,kHudStatePicks=1,kHudStateBad=2,kHudStateLeftOut=3,kHudStateNoCoarse=4 };
struct DecodedFrame5 {
    uint64_t sourceFrame=0,fingerprint=0;
    std::vector<uint32_t> base;              // 518,400 words; the cells of a tile whose coarse record failed stay 0
    std::vector<uint8_t> coarseOk;           // per tile
    std::vector<std::optional<Tile>> fine;   // per tile; none: no refinement, left out, or failed its check
    std::vector<uint8_t> fineLeftOut;        // per tile: it has a refinement and the packet had no room for it
    unsigned rejectedCoarse=0,rejectedFine=0,leftOut=0,present=0;
    // HUD. hudKnown: the flags byte is 3 and hudFields holds bytes 48..63. Per tile: hudState, and hud = its picks
    // when hudState is kHudStatePicks. What the PC does with each state is in docs/data-format.md.
    bool hudKnown=false;HudFields hudFields;
    std::vector<uint8_t> hudState;std::vector<HudPicks> hud;
    unsigned hudPresent=0,rejectedHud=0,hudLeftOut=0;
    bool baseOk=false;                       // every coarse record read and the words give the packet's fingerprint
};
// The header and directory of an EGS5 packet; the frame number is the packet's own.
inline bool validateFrameEnvelope5(std::span<const uint8_t> b) {
    constexpr unsigned directoryEnd=kFrameHeader+4*(kTiles+1);
    if(b.size()<directoryEnd||b.size()>kFrameCapacity||b[0]!='E'||b[1]!='G'||b[2]!='S'||b[3]!='5'||b[4]!=1||(b[5]!=2&&b[5]!=3)||b[6]!=3||b[7]!=2)return false;
    uint64_t frame=0;for(unsigned i=0;i<8;++i)frame|=uint64_t(b[8+i])<<(i*8);
    if(get16(b,16)!=2560||get16(b,18)!=1440||get16(b,20)!=1920||get16(b,22)!=1080||get16(b,24)!=kCols||get16(b,26)!=kRows||get16(b,28)!=kTiles||get16(b,30)||get32(b,32)!=b.size())return false;
    if(b[5]==2){for(unsigned i=48;i<kFrameHeader;++i)if(b[i])return false;}
    else if((b[48]&~7u)||(b[48]&3u)==3u||b[49]!=kHudForm||b[51]||get16(b,54)>kTiles)return false;
    Bytes header(b.begin(),b.begin()+directoryEnd);const uint32_t crc=get32(header,36);overwrite32(header,36,0);
    if(boundCrc(header,frame,0xffff)!=crc||get32(b,kFrameHeader)!=directoryEnd||get32(b,kFrameHeader+4*kTiles)!=b.size())return false;
    for(unsigned i=0;i<kTiles;++i){const unsigned start=get32(b,kFrameHeader+4*i),end=get32(b,kFrameHeader+4*(i+1));
        if(start<directoryEnd||end<start||end>b.size()||end-start<kCoarseHeader||end-start>kMaxTileBytes)return false;}
    return true;
}
inline std::optional<DecodedFrame5> decodeFrame5(std::span<const uint8_t> b) {
    if(!validateFrameEnvelope5(b))return {};
    DecodedFrame5 out;
    for(unsigned i=0;i<8;++i)out.sourceFrame|=uint64_t(b[8+i])<<(i*8);
    out.fingerprint=uint64_t(get32(b,40))|(uint64_t(get32(b,44))<<32);
    out.base.assign(kBaseWords,0);out.coarseOk.assign(kTiles,0);out.fine.resize(kTiles);out.fineLeftOut.assign(kTiles,0);
    out.hudKnown=b[5]==3;out.hudState.assign(kTiles,kHudStateNone);out.hud.resize(kTiles);
    if(out.hudKnown)out.hudFields=HudFields{b[48],b[49],b[50],get16(b,52),get16(b,54),get32(b,56),get16(b,60),get16(b,62)};
    const bool hudRecords=out.hudKnown&&(out.hudFields.bits&kHudRecords),allInterface=out.hudKnown&&(out.hudFields.bits&kHudAllInterface);
    for(unsigned i=0;i<kTiles;++i){
        const unsigned start=get32(b,kFrameHeader+4*i),end=get32(b,kFrameHeader+4*(i+1));
        const auto record=b.subspan(start,end-start);
        const auto coarse=decodeCoarse(record,out.sourceFrame,i,out.hudKnown);
        // Without its coarse record a tile has no length for it either: nothing of the tile is used.
        if(!coarse){++out.rejectedCoarse;out.hudState[i]=kHudStateNoCoarse;continue;}
        out.coarseOk[i]=1;
        for(unsigned c=0;c<coarse->cells;++c)out.base[tileCellIndex(i,c)]=coarse->words[c];
        auto rest=record.subspan(coarse->bytes);
        if(coarse->hasHud){
            // All interface: the record was left out with every fine record. Otherwise it is here, in front of the
            // fine record; when it fails, the fine record cannot be found either (its place is the HUD record's length).
            if(allInterface&&rest.empty()){out.hudState[i]=kHudStateLeftOut;++out.hudLeftOut;}
            else {
                const unsigned n=(hudRecords&&!rest.empty())?hudLength(rest):0u;
                auto picks=n?decodeHud(rest.first(n),i,out.sourceFrame):std::nullopt;
                if(!picks){out.hudState[i]=kHudStateBad;++out.rejectedHud;if(!rest.empty()&&coarse->hasFine)++out.rejectedFine;else if(coarse->hasFine){out.fineLeftOut[i]=1;++out.leftOut;}continue;}
                out.hud[i]=std::move(*picks);out.hudState[i]=kHudStatePicks;++out.hudPresent;rest=rest.subspan(n);
            }
        }
        if(rest.empty()){if(coarse->hasFine){out.fineLeftOut[i]=1;++out.leftOut;}continue;}
        auto tile=coarse->hasFine?decodeTile(rest,out.sourceFrame,uint16_t(i)):std::nullopt;
        if(tile&&(tile->ui||!(rest[2]&kLayout2)||tile->detail[0].size()!=coarse->cells*4))tile.reset();
        if(!tile){++out.rejectedFine;continue;}
        out.fine[i]=std::move(tile);++out.present;
    }
    out.baseOk=!out.rejectedCoarse&&baseFingerprint(out.base)==out.fingerprint;
    return out;
}

// ---- Data picture header, version 5 -----------------------------------------
// Top row, x = 0..95, one bit per pixel, most significant first:
// magic 8 (0xD7) | version 4 (5) | bits per pixel 4 (8) | grid 12+12 (960, 540) |
// buffers 13+13 (2560, 1440) | lead 2 (1: the data belongs to the game pictures
// that follow) | 1101 | frame counter 8 | place in the group 2 (1) | data
// pictures per group 2 (1) | mode 2 | zero 2 | CRC-8 (polynomial 0x07) over the
// 88 bits before it. Mode: 0 one game picture follows, the game's own; 1 one
// pieces picture, table picks; 2 one pieces picture, table soft; 3 two pick
// pictures, A then B.
struct HeaderV5 { uint8_t counter=0,mode=0;bool operator==(const HeaderV5&) const = default; };
inline std::array<uint8_t,96> encodeHeaderV5(HeaderV5 h) {
    std::array<uint8_t,96> bits{};unsigned at=0;
    const auto put=[&](unsigned v,unsigned n){for(unsigned i=0;i<n;++i)bits[at++]=uint8_t((v>>(n-1-i))&1u);};
    put(0xd7,8);put(5,4);put(8,4);put(960,12);put(540,12);put(2560,13);put(1440,13);put(1,2);put(13,4);
    put(h.counter,8);put(1,2);put(1,2);put(h.mode&3u,2);put(0,2);
    uint8_t crc=0;for(unsigned i=0;i<88;++i){crc^=uint8_t(bits[i]<<7);crc=(crc&128)?uint8_t((crc<<1)^7):uint8_t(crc<<1);}
    put(crc,8);return bits;
}
// The same 96 bits as the three 32-bit words the console writes (word 0 holds x = 0..31, its top bit first).
inline std::array<uint32_t,3> headerV5Words(HeaderV5 h) {
    const auto bits=encodeHeaderV5(h);std::array<uint32_t,3> words{};
    for(unsigned i=0;i<96;++i)words[i/32]|=uint32_t(bits[i])<<(31-i%32);
    return words;
}
// bits: 96 values, each 0 or 1.
inline std::optional<HeaderV5> decodeHeaderV5(std::span<const uint8_t> bits) {
    if(bits.size()!=96)return {};
    const auto num=[&](unsigned at,unsigned n){unsigned v=0;for(unsigned i=0;i<n;++i)v=(v<<1)|(bits[at+i]&1u);return v;};
    if(num(0,8)!=0xd7||num(8,4)!=5||num(12,4)!=8||num(16,12)!=960||num(28,12)!=540||num(40,13)!=2560||num(53,13)!=1440||num(66,2)!=1||num(68,4)!=13||num(80,2)!=1||num(82,2)!=1||num(86,2))return {};
    uint8_t crc=0;for(unsigned i=0;i<88;++i){crc^=uint8_t((bits[i]&1u)<<7);crc=(crc&128)?uint8_t((crc<<1)^7):uint8_t(crc<<1);}
    if(crc!=num(88,8))return {};
    return HeaderV5{uint8_t(num(72,8)),uint8_t(num(84,2))};
}
}

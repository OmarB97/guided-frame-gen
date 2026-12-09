/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// Shared restricted-C encoder core. The platform supplies bounded input loads,
// block stores/atomic OR, and a logical 64-lane reduction/prefix operation.
// Its input is quantized tile records; reading the game's images is a separate pass (slot2_gather.cl).
#define E_TILES 8160u
#define E_BLOCK_BYTES 4096u
#define E_BLOCK_START 32768u
#ifndef E_EXTRA_WORDS
#define E_EXTRA_WORDS 32u   /* the words after the directory that the encoder clears on every frame */
#endif

struct ERice { uint k; uint bits; };

E_INLINE uint e_zigzag(int v) { return v < 0 ? (uint)(-2*v-1) : (uint)(2*v); }
E_INLINE uint e_cost(int v, uint k, uint raw) {
    uint q = e_zigzag(v) >> k;
    return q < 15u ? q+1u+k : 16u+raw;
}
E_INLINE ERice e_choose(E_PARAMS uint lane, int a, int b, int c, int d,
                       uint sites, uint raw, uint live) {
    ERice best; best.k=0u; best.bits=0xffffffffu;
#ifdef E_ZERO_CHANNELS
    uint nonzero=live&&(a||b||c||(sites==4u&&d));
    if(!E_SUM(nonzero,lane)){best.k=255u;best.bits=0u;return best;}
#endif
    for (uint k=0u; k<raw; ++k) {
        uint cost=0u;
        if (live) {
            cost=e_cost(a,k,raw)+e_cost(b,k,raw)+e_cost(c,k,raw);
            if (sites==4u) cost+=e_cost(d,k,raw);
        }
        uint total=E_SUM(cost,lane);
        if (total<best.bits) { best.bits=total; best.k=k; }
    }
    return best;
}
E_INLINE void e_bits(E_PARAMS uint tile, uint at, uint value, uint count) {
    if (!count) return;
    uint word=E_BLOCK_START+tile*E_BLOCK_BYTES+(at>>5)*4u;
    uint shift=at&31u;
    E_OR(word,value<<shift);
    if (shift && count>32u-shift) E_OR(word+4u,value>>(32u-shift));
}
E_INLINE uint e_rice_word(int v, uint k) {
    uint u=e_zigzag(v), q=u>>k, prefix=min(q,15u);
    uint tail=q<15u ? u&((1u<<k)-1u) : u;
    return ((1u<<prefix)-1u) | (tail<<(prefix+1u));
}
E_INLINE void e_stream(E_PARAMS uint tile, uint lane, uint byteStart,
                       int a, int b, int c, int d, uint sites,
                       ERice rice, uint raw, uint live) {
    if(rice.k==255u)return;
    uint preceding=0u;
    for (uint site=0u; site<sites; ++site) {
        int v=site==0u?a:site==1u?b:site==2u?c:d;
        uint count=live?e_cost(v,rice.k,raw):0u;
        uint prefix=E_PREFIX(count,lane);
        uint total=E_SUM(count,lane);
        if (live) e_bits(E_ARGS tile,byteStart*8u+preceding+prefix,
                         e_rice_word(v,rice.k),count);
        preceding+=total;
    }
}
E_INLINE uint e_crc_byte(uint crc,uint value) {
    crc^=value;
    for(uint b=0u;b<8u;++b) crc=(crc>>1)^((crc&1u)?0x82f63b78u:0u);
    return crc;
}
E_INLINE uint e_crc(E_PARAMS uint tile,uint length,uint lo,uint hi) {
    uint crc=0xffffffffu;
    for(uint i=0u;i<4u;++i) crc=e_crc_byte(crc,(lo>>(8u*i))&255u);
    for(uint i=0u;i<4u;++i) crc=e_crc_byte(crc,(hi>>(8u*i))&255u);
    crc=e_crc_byte(crc,tile&255u);crc=e_crc_byte(crc,(tile>>8)&255u);
    for(uint i=0u;i<length;++i) {
        uint word=E_OUT_LOAD(E_BLOCK_START+tile*E_BLOCK_BYTES+(i&~3u));
        crc=e_crc_byte(crc,(word>>((i&3u)*8u))&255u);
    }
    return ~crc;
}

#ifdef E_LAYOUT2
// ---- Tile layout 2 (ExtGuideSecondSlot.h kLayout2), no UI ------------------
// One wave64 per tile, one cell per lane. Record byte 4 bits 4-6 carry the
// stepPower the gatherer quantized with. Exact Rice-k search, two k per
// reduction (one lane is at most 99 bits, so 64 lanes fit 16 bits). Values are
// cell-major: after one prefix sum per channel each lane writes its own run as
// whole words, with atomic OR only on the two words it may share with a
// neighbour. The check is a lane-parallel sum of mixed words (no serial loop).
// Streams 0..4: x site 0, x sites 1-3 (minus site 0), y site 0, y rest, depth.
// Output length word: bytes | priority<<16 (see second::tilePriority).
E_INLINE uint e_mix(uint v) { v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16); }
E_INLINE uint e_abs(int v) { return (uint)(v<0?-v:v); }
E_INLINE uint e_lane(int a,int b,int c,uint three,uint k,uint raw) {
    uint n=e_cost(a,k,raw);
    if(three) n+=e_cost(b,k,raw)+e_cost(c,k,raw);
    return n;
}
E_INLINE void e_encode2(E_PARAMS uint tile,uint lane,uint frameLo,uint frameHi,uint inputBytes,uint baseBound) {
    if(tile>=E_TILES) return;
    uint block=E_BLOCK_START+tile*E_BLOCK_BYTES;
    if(tile==0u && lane<E_EXTRA_WORDS) E_STORE(E_TILES*4u+lane*4u,0u);
    if(lane==0u) E_STORE(tile*4u,0u);
    E_BARRIER();
    if(tile==0u&&baseBound){
        uint lo=0u,hi=0u;
        for(uint i=lane;i<E_TILES;i+=64u){lo^=E_OFFSET(E_TILES+i*2u);hi^=E_OFFSET(E_TILES+i*2u+1u);}
        lo=E_XOR(lo,lane);hi=E_XOR(hi,lane);
        if(lane==0u){E_STORE(E_TILES*4u,lo);E_STORE(E_TILES*4u+4u,hi);}
    }
    uint source=E_OFFSET(tile);
    if(source>inputBytes || inputBytes-source<5u) return;
    uint count=E_U16(source+2u),mode=E_U8(source+4u),step=(mode>>4)&7u;
    uint cells=tile/120u==67u?32u:64u;
    uint bytes=5u+count*2u*2u+(count*3u/4u)*2u;
    if(E_U16(source)!=tile || count!=cells*4u || (mode&0x8fu) || step>5u || bytes>inputBytes-source) return;
    uint live=lane<cells;
    uint x=source+5u, y=x+count*2u, z=y+count*2u;
    int x0=0,x1=0,x2=0,x3=0,y0=0,y1=0,y2=0,y3=0,z1=0,z2=0,z3=0;
    if(live) {
        x0=E_S16(x+lane*2u); x1=E_S16(x+(cells+lane)*2u);
        x2=E_S16(x+(cells*2u+lane)*2u); x3=E_S16(x+(cells*3u+lane)*2u);
        y0=E_S16(y+lane*2u); y1=E_S16(y+(cells+lane)*2u);
        y2=E_S16(y+(cells*2u+lane)*2u); y3=E_S16(y+(cells*3u+lane)*2u);
        z1=E_S16(z+lane*2u); z2=E_S16(z+(cells+lane)*2u); z3=E_S16(z+(cells*2u+lane)*2u);
    }
    // Low byte: depth residual out of range (reject tile). Bits 8+: silhouette.
    uint flags=live?(uint)(z1 < -255 || z1 > 255 || z2 < -255 || z2 > 255 || z3 < -255 || z3 > 255)|
        ((uint)(e_abs(z1)>=4u||e_abs(z2)>=4u||e_abs(z3)>=4u)<<8):0u;
    flags=E_SUM(flags,lane);
    if(flags&255u) return;
    uint error=live?(e_abs(x0)+e_abs(x1)+e_abs(x2)+e_abs(x3)+e_abs(y0)+e_abs(y1)+e_abs(y2)+e_abs(y3))<<step:0u;
    error=E_SUM(error,lane);
    x1-=x0;x2-=x0;x3-=x0;y1-=y0;y2-=y0;y3-=y0;
    uint k0=0u,b0=0u,k1=0u,b1=0u,k2=0u,b2=0u,k3=0u,b3=0u,k4=0u,b4=0u;
    for(uint s=0u;s<5u;++s){
        uint three=(s&1u)|(uint)(s==4u),raw=s==4u?9u:(s&1u)?17u:16u,limit=s==4u?9u:(s&1u)?16u:15u;
        int a=s==0u?x0:s==1u?x1:s==2u?y0:s==3u?y1:z1;
        int b=s==1u?x2:s==3u?y2:z2,c=s==1u?x3:s==3u?y3:z3;
        uint bestK=0u,bestBits=0xffffffffu;
        for(uint k=0u;k<limit;k+=2u){
            uint lo=live?e_lane(a,b,c,three,k,raw):0u;
            uint hi=(live&&k+1u<limit)?e_lane(a,b,c,three,k+1u,raw):0u;
            uint both=E_SUM(lo|(hi<<16),lane);
            if((both&0xffffu)<bestBits){bestBits=both&0xffffu;bestK=k;}
            if(k+1u<limit&&(both>>16)<bestBits){bestBits=both>>16;bestK=k+1u;}
        }
        // Each zero costs exactly one bit at k=0 and every nonzero more, so the
        // minimum equals the value count only when every value is zero.
        if(bestBits==(three?cells*3u:cells)){bestK=three?255u:15u;bestBits=0u;}
        if(s==0u){k0=bestK;b0=bestBits;} if(s==1u){k1=bestK;b1=bestBits;}
        if(s==2u){k2=bestK;b2=bestBits;} if(s==3u){k3=bestK;b3=bestBits;}
        if(s==4u){k4=bestK;b4=bestBits;}
    }
    // Rest zero but site 0 not: the rest still needs k=0 (one bit per value).
    if(k1==255u&&k0!=15u){k1=0u;b1=cells*3u;} if(k3==255u&&k2!=15u){k3=0u;b3=cells*3u;}
    if(k1==255u)k0=0u; if(k3==255u)k2=0u;
    // An absent tile reconstructs the base: omit an exactly zero refinement.
    if(k1==255u&&k3==255u&&k4==255u) return;
    uint lx=(b0+b1+7u)/8u,ly=(b2+b3+7u)/8u,lz=(b4+7u)/8u;
    uint length=20u+lx+ly+lz;
    for(uint i=lane;i<(length+3u)/4u;i+=64u) E_STORE(block+i*4u,0u);
    E_BARRIER();
    if(lane==0u){
        E_STORE(block,tile|((12u|(cells==32u?2u:0u))<<16)|(step<<24));
        E_STORE(block+4u,k1|(k3<<8)|(k4<<16)|((k0|(k2<<4))<<24));
        E_STORE(block+8u,lx|(ly<<16));
        E_STORE(block+12u,lz);
    }
    for(uint ch=0u;ch<3u;++ch){
        uint kAnchor=ch==0u?k0:ch==1u?k2:15u,k=ch==0u?k1:ch==1u?k3:k4,raw=ch==2u?9u:17u;
        int a=ch==0u?x0:y0,b=ch==0u?x1:ch==1u?y1:z1,c=ch==0u?x2:ch==1u?y2:z2,d=ch==0u?x3:ch==1u?y3:z3;
        uint start=160u+(ch==0u?0u:ch==1u?lx*8u:(lx+ly)*8u);
        if(k==255u) continue;
        uint mine=live?(kAnchor<15u?e_cost(a,kAnchor,16u):0u)+e_lane(b,c,d,1u,k,raw):0u;
        uint at=start+E_PREFIX(mine,lane);
        if(live&&mine){
            // Own run as whole words: interior words are plain stores, the
            // first and last word (possibly shared with a neighbour) are ORed.
            uint word=at>>5,fill=at&31u,lo=0u,hi=0u,first=1u;
            // Pieces 2j, 2j+1: unary prefix and tail of value j.
            for(uint piece=kAnchor<15u?0u:2u;piece<8u;++piece){
                uint j=piece>>1;int v=j==0u?a:j==1u?b:j==2u?c:d;uint kj=j?k:kAnchor;
                uint u=e_zigzag(v),q=u>>kj,p=q<15u?q:15u,tail=piece&1u;
                uint value=tail?(q<15u?u&((1u<<kj)-1u):u):(1u<<p)-1u,n=tail?(q<15u?kj:j?raw:16u):p+1u;
                lo|=value<<fill;hi|=fill?value>>(32u-fill):0u;fill+=n;
                if(fill>=32u){
                    if(first)E_OR(block+word*4u,lo);else E_STORE(block+word*4u,lo);
                    first=0u;lo=hi;hi=0u;fill-=32u;++word;
                }
            }
            if(fill) E_OR(block+word*4u,lo);
        }
    }
    E_BARRIER();
    E_FENCE();
    uint seed=e_mix(frameLo^e_mix(frameHi^(tile<<13)^length^0x53320001u)),sum=0u;
    // Word 4 (the check itself) is still zero from the clear above.
    for(uint i=lane;i*4u<length;i+=64u) sum+=e_mix(E_OUT_LOAD(block+i*4u)^seed^(i*0x9e3779b9u));
    sum=E_SUM(sum,lane);
    if(lane==0u){
        int level=error?(int)E_LOG2(error)-(int)E_LOG2(length)+6:0;
        level=level<0?0:level>15?15:level;
        uint dither=((tile^(frameLo*0x9e3779b9u))*0x85ebca6bu)>>29;
        E_STORE(block+16u,e_mix(sum^seed));
        E_STORE(tile*4u,length|((((flags>>8)?128u:0u)|((uint)level<<3)|dither)<<16));
    }
}
#ifdef E_COARSE
// ---- The encoder of a build that can also send EGS5 -------------------------
// With baseBound bit 1 clear: e_encode2's record, byte for byte (EGS4).
// With it set (EGS5): a coarse record in front (ExtGuideSecondSlot.h
// encodeCoarse) and the same fine record after it. The coarse record holds the
// tile's base words, which slot2_gather.cl left in the last 256 bytes of the
// tile's block, one per lane: each lane codes its own cell against the cells
// to the left, above and above-left; lane 0 is the raw first word. Every tile
// gets a coarse record, also when the fine input is missing or refused.
// Streams 0..4 as in e_encode2; 5..7: coarse X, Y, D (one value per lane).
// baseBound bit 0 = the base fingerprint is wanted; tile 0 leaves baseBound
// after the fingerprint for the scan.
// Output length word: fine bytes | priority<<16 | coarse bytes / 4 << 24.
#define E_COARSE_WORDS 3840u
E_INLINE int e_code12(uint c) { return (int)((c&0x7ffu)^(uint)((int)(c<<20)>>31)); }
E_INLINE void e_encode5(E_PARAMS uint tile,uint lane,uint frameLo,uint frameHi,uint inputBytes,uint baseBound) {
    if(tile>=E_TILES) return;
    uint block=E_BLOCK_START+tile*E_BLOCK_BYTES,five=baseBound&2u;
    if(tile==0u && lane<E_EXTRA_WORDS) E_STORE(E_TILES*4u+lane*4u,0u);
    E_BARRIER();
    if(tile==0u&&baseBound){
        for(uint h=0u;h<2u;++h){
            uint v=0u;
            for(uint i=lane;i<E_TILES;i+=64u) v^=E_OFFSET(E_TILES+i*2u+h);
            v=E_XOR(v,lane);
            if(lane==0u) E_STORE(E_TILES*4u+h*4u,v);
        }
        if(lane==0u) E_STORE(E_TILES*4u+8u,baseBound);
    }
    uint cells=tile/120u==67u?32u:64u,live=lane<cells,inner=lane!=0u&&live;
    // Fine input. Not usable: every fine value stays zero and the tile gets no fine record.
    uint source=E_OFFSET(tile),step=0u,ok=source<=inputBytes&&inputBytes-source>=5u;
    if(ok){
        uint count=E_U16(source+2u),mode=E_U8(source+4u);
        step=(mode>>4)&7u;
        ok=E_U16(source)==tile&&count==cells*4u&&!(mode&0x8fu)&&step<=5u&&5u+cells*22u<=inputBytes-source;
    }
    int x0=0,x1=0,x2=0,x3=0,y0=0,y1=0,y2=0,y3=0,z1=0,z2=0,z3=0;
    if(ok&&live) {
        uint x=source+5u, y=x+cells*8u, z=y+cells*8u;
        x0=E_S16(x+lane*2u); x1=E_S16(x+(cells+lane)*2u);
        x2=E_S16(x+(cells*2u+lane)*2u); x3=E_S16(x+(cells*3u+lane)*2u);
        y0=E_S16(y+lane*2u); y1=E_S16(y+(cells+lane)*2u);
        y2=E_S16(y+(cells*2u+lane)*2u); y3=E_S16(y+(cells*3u+lane)*2u);
        z1=E_S16(z+lane*2u); z2=E_S16(z+(cells+lane)*2u); z3=E_S16(z+(cells*2u+lane)*2u);
    }
    // Low byte: depth residual out of range (no fine record). Bits 8+: silhouette.
    uint flags=(uint)(z1 < -255 || z1 > 255 || z2 < -255 || z2 > 255 || z3 < -255 || z3 > 255)|
        ((uint)(e_abs(z1)>=4u||e_abs(z2)>=4u||e_abs(z3)>=4u)<<8);
    uint error=(e_abs(x0)+e_abs(x1)+e_abs(x2)+e_abs(x3)+e_abs(y0)+e_abs(y1)+e_abs(y2)+e_abs(y3))<<step;
    for(uint j=0u;j<2u;++j){uint v=E_SUM(j?error:flags,lane);if(j)error=v;else flags=v;}
    if(flags&255u) ok=0u;
    x1-=x0;x2-=x0;x3-=x0;y1-=y0;y2-=y0;y3-=y0;
#ifdef E_HUD
    // ---- HUD record (docs/data-format.md, ExtGuideSecondSlot.h encodeHud). baseBound bit 3: the game's HUD
    // picture is bound. Each lane has its cell's eight picks of this frame, two in each of four rows; a pick is sent
    // when it differs from the pick two pixels to its left (the left cell's second pick of the row; 0 at the tile's
    // left edge). hbits: this lane's byte of the map. The tile has a record when any pick has A above 0.
    uint hudOn=(baseBound&10u)==10u&&live,hx=(tile%120u)*32u+(lane&7u)*4u,hy=(tile/120u)*32u+(lane>>3)*4u;
    uint hbits=0u,hseen=0u,hl=0u,hsent=0u,hrank=0u;
    for(uint r=0u;r<4u;++r){
        uint a=0u,b=0u,x=hx+((r+frameLo)&1u);
        if(hudOn){a=E_HUD_AT(x,hy+r);b=E_HUD_AT(x+2u,hy+r);}
        uint left=(uint)E_LEFT(b,lane);
        if(!(lane&7u))left=0u;
        hbits|=((uint)(a!=left)|((uint)(b!=a)<<1))<<(2u*r);hseen|=(a|b)>>24;
    }
    {
        uint both=E_SUM((uint)__builtin_popcount(hbits)|((uint)(hseen!=0u)<<16),lane);
        if(both>>16){
            hsent=both&0xffffu;hl=12u+cells+4u*hsent;
            hrank=E_PREFIX((uint)__builtin_popcount(hbits),lane);
        }
    }
#endif
    // Coarse values: the difference from the median prediction, per channel.
    int r0=0,r1=0,r2=0;uint first=0u;
    if(five){
        uint mine=block+E_COARSE_WORDS+lane*4u;
        uint w=E_OUT_LOAD(mine),wl=E_OUT_LOAD(mine-4u),wu=E_OUT_LOAD(mine-32u),wd=E_OUT_LOAD(mine-36u);
        first=w;
        for(uint ch=0u;ch<3u;++ch){
            uint shift=(0x0814u>>(ch*8u))&255u,mask=ch==2u?255u:4095u;
            int v=e_code12((w>>shift)&mask),a=e_code12((wl>>shift)&mask),b=e_code12((wu>>shift)&mask),c=e_code12((wd>>shift)&mask);
            int lo=a<b?a:b,hi=a<b?b:a;
            int r=inner?v-(lane<8u?a:(lane&7u)==0u?b:c>=hi?lo:c<=lo?hi:a+b-c):0;
            if(ch==0u)r0=r; if(ch==1u)r1=r; if(ch==2u)r2=r;
        }
    }
    uint k0=0u,b0=0u,k1=0u,b1=0u,k2=0u,b2=0u,k3=0u,b3=0u,k4=0u,b4=0u,ks=0u,ls=0u,coarse=0u;
    for(uint s=0u;s<(five?8u:5u);++s){
        uint fine=s<5u,three=fine&((s&1u)|(uint)(s==4u));
        uint raw=s==7u?9u:s>=5u?13u:s==4u?9u:(s&1u)?17u:16u,limit=s==4u?9u:s>=5u?raw:(s&1u)?16u:15u;
        uint on=fine?live:inner;
        int a=s==0u?x0:s==1u?x1:s==2u?y0:s==3u?y1:s==4u?z1:s==5u?r0:s==6u?r1:r2;
        int b=s==1u?x2:s==3u?y2:z2,c=s==1u?x3:s==3u?y3:z3;
        uint bestK=0u,bestBits=0xffffffffu;
        for(uint k=0u;k<limit;k+=2u){
            uint lo=on?e_lane(a,b,c,three,k,raw):0u;
            uint hi=(on&&k+1u<limit)?e_lane(a,b,c,three,k+1u,raw):0u;
            uint both=E_SUM(lo|(hi<<16),lane);
            if((both&0xffffu)<bestBits){bestBits=both&0xffffu;bestK=k;}
            if(k+1u<limit&&(both>>16)<bestBits){bestBits=both>>16;bestK=k+1u;}
        }
        // Each zero costs exactly one bit at k=0 and every nonzero more, so the
        // minimum equals the value count only when every value is zero.
        if(bestBits==(three?cells*3u:fine?cells:cells-1u)){bestK=(three|(uint)!fine)?255u:15u;bestBits=0u;}
        if(s==0u){k0=bestK;b0=bestBits;} if(s==1u){k1=bestK;b1=bestBits;}
        if(s==2u){k2=bestK;b2=bestBits;} if(s==3u){k3=bestK;b3=bestBits;}
        if(s==4u){k4=bestK;b4=bestBits;}
        if(!fine){uint bytes=(bestBits+7u)>>3,to=(s-5u)*8u;ks|=bestK<<to;ls|=bytes<<to;coarse+=bytes;}
    }
    // Rest zero but site 0 not: the rest still needs k=0 (one bit per value).
    if(k1==255u&&k0!=15u){k1=0u;b1=cells*3u;} if(k3==255u&&k2!=15u){k3=0u;b3=cells*3u;}
    if(k1==255u)k0=0u; if(k3==255u)k2=0u;
    // An absent fine record reconstructs the base: omit an exactly zero refinement.
    if(k1==255u&&k3==255u&&k4==255u) ok=0u;
    uint lx=(b0+b1+7u)/8u,ly=(b2+b3+7u)/8u,lz=(b4+7u)/8u;
    uint length=ok?20u+lx+ly+lz:0u;
    coarse=five?(16u+coarse+3u)&~3u:0u;
#ifdef E_HUD
    // Block: coarse record, HUD record, fine record. Over the block together: no fine record (its flag stays).
    uint had=ok,hudAt=block+coarse,fineAt=hudAt+hl;
    if(coarse+hl+length>E_BLOCK_BYTES){ok=0u;length=0u;}
    for(uint i=lane;i<(coarse+hl+length+3u)/4u;i+=64u) E_STORE(block+i*4u,0u);
    E_BARRIER();
    if(hl){
        if(lane==0u){E_STORE(hudAt,64u|(cells==32u?2u:0u)|(1u<<8)|(hl<<16));E_STORE(hudAt+4u,hsent);}
        if(hudOn){
            e_bits(E_ARGS tile,(coarse+12u+lane)*8u,hbits,8u);
            uint at=hudAt+12u+cells+hrank*4u;
            for(uint r=0u;r<4u;++r){
                uint x=hx+((r+frameLo)&1u),a=E_HUD_AT(x,hy+r),b=E_HUD_AT(x+2u,hy+r);
                if((hbits>>(2u*r))&1u){E_STORE(at,a);at+=4u;}
                if((hbits>>(2u*r+1u))&1u){E_STORE(at,b);at+=4u;}
            }
        }
    }
#define E_HAD had
#define E_FLAG_HUD (hl?64u:0u)
#define E_FINE_FROM (coarse+hl)
#else
    uint fineAt=block+coarse;
    for(uint i=lane;i<(coarse+length+3u)/4u;i+=64u) E_STORE(block+i*4u,0u);
    E_BARRIER();
#define E_HAD ok
#define E_FLAG_HUD 0u
#define E_FINE_FROM coarse
#endif
    if(lane==0u){
        if(five){
            E_STORE(block,16u|(cells==32u?2u:0u)|(E_HAD?32u:0u)|E_FLAG_HUD|((coarse>>2)<<8)|(ks<<16));
            E_STORE(block+4u,(ks>>16)|(ls<<8));
            E_STORE(block+8u,first);
        }
        if(ok){
            E_STORE(fineAt,tile|((12u|(cells==32u?2u:0u))<<16)|(step<<24));
            E_STORE(fineAt+4u,k1|(k3<<8)|(k4<<16)|((k0|(k2<<4))<<24));
            E_STORE(fineAt+8u,lx|(ly<<16));
            E_STORE(fineAt+12u,lz);
        }
    }
    // Channels 0..2: the fine streams at fineAt. 3..5: the coarse streams, one value each (written as a site 0 value).
    uint coarseStart=128u;
    for(uint ch=ok?0u:3u;ch<(five?6u:3u);++ch){
        uint fine=ch<3u,to=(ch-3u)*8u;
        uint kAnchor=ch==0u?k0:ch==1u?k2:ch==2u?15u:(ks>>to)&255u,k=ch==0u?k1:ch==1u?k3:ch==2u?k4:kAnchor,raw=ch==2u?9u:17u;
        uint rawAnchor=ch==5u?9u:fine?16u:13u,pieces=fine?8u:2u,on=fine?live:inner;
        int a=ch==0u?x0:ch==1u?y0:ch==3u?r0:ch==4u?r1:r2,b=ch==0u?x1:ch==1u?y1:z1,c=ch==0u?x2:ch==1u?y2:z2,d=ch==0u?x3:ch==1u?y3:z3;
        uint start=fine?E_FINE_FROM*8u+160u+(ch==0u?0u:ch==1u?lx*8u:(lx+ly)*8u):coarseStart;
        if(!fine) coarseStart+=((ls>>to)&255u)*8u;
        if(k==255u) continue;
        uint mine=on?(kAnchor<15u?e_cost(a,kAnchor,rawAnchor):0u)+(fine?e_lane(b,c,d,1u,k,raw):0u):0u;
        uint at=start+E_PREFIX(mine,lane);
        if(on&&mine){
            // Own run as whole words: interior words are plain stores, the
            // first and last word (possibly shared with a neighbour) are ORed.
            uint word=at>>5,fill=at&31u,lo=0u,hi=0u,head=1u;
            // Pieces 2j, 2j+1: unary prefix and tail of value j.
            for(uint piece=kAnchor<15u?0u:2u;piece<pieces;++piece){
                uint j=piece>>1;int v=j==0u?a:j==1u?b:j==2u?c:d;uint kj=j?k:kAnchor;
                uint u=e_zigzag(v),q=u>>kj,p=q<15u?q:15u,tail=piece&1u;
                uint value=tail?(q<15u?u&((1u<<kj)-1u):u):(1u<<p)-1u,n=tail?(q<15u?kj:j?raw:rawAnchor):p+1u;
                lo|=value<<fill;hi|=fill?value>>(32u-fill):0u;fill+=n;
                if(fill>=32u){
                    if(head)E_OR(block+word*4u,lo);else E_STORE(block+word*4u,lo);
                    head=0u;lo=hi;hi=0u;fill-=32u;++word;
                }
            }
            if(fill) E_OR(block+word*4u,lo);
        }
    }
    E_BARRIER();
    E_FENCE();
    // The checks. Pass 0: the coarse record (word 3). Pass 1: the fine record (word 4). Both words are still zero.
#ifdef E_HUD
    // Pass 2: the HUD record (word 2), also still zero.
    for(uint pass=0u;pass<3u;++pass){
        uint at=pass==1u?fineAt:pass?hudAt:block,bytes=pass==1u?length:pass?hl:coarse;
        if(!bytes) continue;
        uint seed=e_mix(frameLo^e_mix(frameHi^(tile<<13)^bytes^(pass==1u?0x53320001u:pass?0x48550001u:0x43350001u))),sum=0u;
        for(uint i=lane;i*4u<bytes;i+=64u) sum+=e_mix(E_OUT_LOAD(at+i*4u)^seed^(i*0x9e3779b9u));
        sum=E_SUM(sum,lane);
        if(lane==0u) E_STORE(at+(pass==1u?16u:pass?8u:12u),e_mix(sum^seed));
    }
#else
    for(uint pass=0u;pass<2u;++pass){
        uint at=pass?fineAt:block,bytes=pass?length:coarse;
        if(!bytes) continue;
        uint seed=e_mix(frameLo^e_mix(frameHi^(tile<<13)^bytes^(pass?0x53320001u:0x43350001u))),sum=0u;
        for(uint i=lane;i*4u<bytes;i+=64u) sum+=e_mix(E_OUT_LOAD(at+i*4u)^seed^(i*0x9e3779b9u));
        sum=E_SUM(sum,lane);
        if(lane==0u) E_STORE(at+(pass?16u:12u),e_mix(sum^seed));
    }
#endif
    if(lane==0u){
        int level=error?(int)E_LOG2(error)-(int)E_LOG2(length)+6:0;
        level=level<0?0:level>15?15:level;
        uint dither=((tile^(frameLo*0x9e3779b9u))*0x85ebca6bu)>>29;
#ifdef E_HUD
        // Bit 15: the tile has a HUD record (a fine record needs bits 0 to 12); its length is in the record.
        E_STORE(tile*4u,(ok?length|((((flags>>8)?128u:0u)|((uint)level<<3)|dither)<<16):0u)|(coarse<<22)|(hl?0x8000u:0u));
#else
        E_STORE(tile*4u,(ok?length|((((flags>>8)?128u:0u)|((uint)level<<3)|dither)<<16):0u)|(coarse<<22));
#endif
    }
}
#endif
#endif

E_INLINE void e_encode(E_PARAMS uint tile,uint lane,uint frameLo,uint frameHi,uint inputBytes,uint baseBound) {
    if(tile>=E_TILES) return;
    uint block=E_BLOCK_START+tile*E_BLOCK_BYTES;
    for(uint i=lane;i<E_BLOCK_BYTES/4u;i+=64u) E_STORE(block+i*4u,0u);
    if(tile==0u && lane<E_EXTRA_WORDS) E_STORE(E_TILES*4u+lane*4u,0u);
    if(lane==0u) E_STORE(tile*4u,0u);
    E_BARRIER();
    if(tile==0u&&baseBound){
        uint lo=0u,hi=0u;
        for(uint i=lane;i<E_TILES;i+=64u){lo^=E_OFFSET(E_TILES+i*2u);hi^=E_OFFSET(E_TILES+i*2u+1u);}
        lo=E_XOR(lo,lane);hi=E_XOR(hi,lane);
        if(lane==0u){E_STORE(E_TILES*4u,lo);E_STORE(E_TILES*4u+4u,hi);}
    }
    uint source=E_OFFSET(tile);
    if(source>inputBytes || inputBytes-source<5u) return;
    uint count=E_U16(source+2u);
#ifdef E_NO_UI
    // The console has no verified UI-alpha source, so no bandwidth or shader
    // storage is reserved for one; the PC codec still supports UI.
    uint hasUi=0u;if(E_U8(source+4u)!=0u)return;
#else
    uint hasUi=E_U8(source+4u);
#endif
    uint cells=tile/120u==67u?32u:64u;
    uint bytes=5u+count*2u*2u+(count*3u/4u)*2u+(hasUi?1280u:0u);
    if(E_U16(source)!=tile || count!=cells*4u || hasUi>1u || bytes>inputBytes-source) return;
    uint live=lane<cells;
    uint x=source+5u, y=x+count*2u, z=y+count*2u;
    int x0=0,x1=0,x2=0,x3=0,y0=0,y1=0,y2=0,y3=0,z1=0,z2=0,z3=0;
    if(live) {
        x0=E_S16(x+lane*2u); x1=E_S16(x+(cells+lane)*2u);
        x2=E_S16(x+(cells*2u+lane)*2u); x3=E_S16(x+(cells*3u+lane)*2u);
        y0=E_S16(y+lane*2u); y1=E_S16(y+(cells+lane)*2u);
        y2=E_S16(y+(cells*2u+lane)*2u); y3=E_S16(y+(cells*3u+lane)*2u);
        z1=E_S16(z+lane*2u); z2=E_S16(z+(cells+lane)*2u); z3=E_S16(z+(cells*2u+lane)*2u);
    }
    uint bad=live&&(z1 < -255 || z1 > 255 || z2 < -255 || z2 > 255 || z3 < -255 || z3 > 255);
    uint ui=z+cells*3u*2u;
    uint a0=0u,a1=0u,a2=0u,a3=0u,r0=0u,r1=0u,r2=0u,r3=0u;
    if(hasUi) {
        a0=E_U8(ui+lane);a1=E_U8(ui+64u+lane);a2=E_U8(ui+128u+lane);a3=E_U8(ui+192u+lane);
        r0=E_U32(ui+256u+lane*4u);r1=E_U32(ui+256u+(64u+lane)*4u);
        r2=E_U32(ui+256u+(128u+lane)*4u);r3=E_U32(ui+256u+(192u+lane)*4u);
        bad|=(a0&&((r0>>30)!=0u))||(a1&&((r1>>30)!=0u))||
             (a2&&((r2>>30)!=0u))||(a3&&((r3>>30)!=0u));
        if(cells==32u) bad|=(a2!=0u)||(a3!=0u);
    }
    if(E_SUM(bad,lane)) return;
#ifdef E_OMIT_ZERO_DETAILS
    // An absent tile reconstructs the base. Omit only an exactly identical
    // refinement, never a merely small residual or any tile carrying UI.
    uint nonzero=live&&(x0||x1||x2||x3||y0||y1||y2||y3||z1||z2||z3);
    if(!hasUi && !E_SUM(nonzero,lane)) return;
#endif
    ERice rx=e_choose(E_ARGS lane,x0,x1,x2,x3,4u,16u,live);
    ERice ry=e_choose(E_ARGS lane,y0,y1,y2,y3,4u,16u,live);
    ERice rz=e_choose(E_ARGS lane,z1,z2,z3,0,3u,9u,live);
    uint lx=(rx.bits+7u)/8u,ly=(ry.bits+7u)/8u,lz=(rz.bits+7u)/8u;
    uint uiStart=20u+lx+ly+lz,uiLength=0u;
    e_stream(E_ARGS tile,lane,20u,x0,x1,x2,x3,4u,rx,16u,live);
    e_stream(E_ARGS tile,lane,20u+lx,y0,y1,y2,y3,4u,ry,16u,live);
    e_stream(E_ARGS tile,lane,20u+lx+ly,z1,z2,z3,0,3u,rz,9u,live);
    if(hasUi) {
        uint n=E_SUM((uint)(a0!=0u)+(uint)(a1!=0u)+(uint)(a2!=0u)+(uint)(a3!=0u),lane);
        if(n) {
            uint levels=0u,last=0u,mine=0u,c0=0u,c1=0u,c2=0u,c3=0u;
            for(uint step=0u;step<17u;++step) {
                uint next=min(min(a0>last?a0:256u,a1>last?a1:256u),min(a2>last?a2:256u,a3>last?a3:256u));
                next=E_MIN(next,lane);
                if(next==256u) break;
                if(lane==step) mine=next;
                c0+=(uint)(a0>next);c1+=(uint)(a1>next);c2+=(uint)(a2>next);c3+=(uint)(a3>next);
                ++levels;last=next;
            }
            uint mode=levels==1u?1u:levels<=16u?2u:3u;
            uint full=n==256u,coverageBytes=full?0u:32u,palette=mode==3u?0u:levels;
            uint bits=0u;while((1u<<bits)<levels && mode==2u) ++bits;
            uint alphaBytes=mode==3u?n:mode==2u?(n*bits+7u)/8u:0u;
            uint paletteStart=uiStart+4u+coverageBytes,alphaStart=paletteStart+palette;
            uint rgbStart=alphaStart+alphaBytes;
            uiLength=rgbStart+n*4u-uiStart;
            if(lane==0u) e_bits(E_ARGS tile,uiStart*8u,1u|((mode|(full?16u:0u))<<8)|(palette<<16),32u);
            if(mode!=3u && lane<levels) e_bits(E_ARGS tile,(paletteStart+lane)*8u,mine,8u);
            uint prior=0u;
            for(uint q=0u;q<4u;++q) {
                uint a=q==0u?a0:q==1u?a1:q==2u?a2:a3;
                uint rgb=q==0u?r0:q==1u?r1:q==2u?r2:r3;
                uint code=q==0u?c0:q==1u?c1:q==2u?c2:c3;
                uint present=(uint)(a!=0u),rank=prior+E_PREFIX(present,lane);
                uint groupCount=E_SUM(present,lane);
                if(present) {
                    if(!full) e_bits(E_ARGS tile,(uiStart+4u)*8u+q*64u+lane,1u,1u);
                    if(mode==2u) e_bits(E_ARGS tile,alphaStart*8u+rank*bits,code,bits);
                    if(mode==3u) e_bits(E_ARGS tile,(alphaStart+rank)*8u,a,8u);
                    e_bits(E_ARGS tile,(rgbStart+rank*4u)*8u,rgb,32u);
                }
                prior+=groupCount;
            }
        }
    }
    uint length=uiStart+uiLength;
    E_BARRIER();
    if(lane==0u) {
        if(length>E_BLOCK_BYTES) return;
        uint flags=(hasUi?1u:0u)|(cells==32u?2u:0u)|4u;
        E_STORE(block,tile|(flags<<16));
        E_STORE(block+4u,rx.k|(ry.k<<8)|(rz.k<<16));
        E_STORE(block+8u,lx|(ly<<16));
        E_STORE(block+12u,lz|(uiLength<<16));
        E_STORE(block+16u,0u);
        E_FENCE();
        uint crc=e_crc(E_ARGS tile,length,frameLo,frameHi);
        E_STORE(block+16u,crc);
        E_STORE(tile*4u,length);
    }
}

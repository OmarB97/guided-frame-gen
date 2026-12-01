/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Shared bounded GPU frame assembly. Three dispatches with device/UAV barriers:
// scan+clear (128 waves), tile copy (8160 waves), header CRC (one wave).
#define P_TILES 8160u
#define P_HEADER 64u
#define P_DIRECTORY_END 32708u
#define P_CAPACITY 2073248u
#define P_BLOCK_START 32768u
#define P_BLOCK_BYTES 4096u
P_INLINE uint p_crc_byte(uint crc,uint v){crc^=v;for(uint i=0u;i<8u;++i)crc=(crc>>1)^((crc&1u)?0x82f63b78u:0u);return crc;}
P_INLINE uint p_shift(P_PARAMS uint crc,uint bytes){
    for(uint k=0u;bytes;++k,bytes>>=1u)if(bytes&1u){
        uint next=0u;for(uint b=0u;b<32u;++b)if(crc&(1u<<b))next^=P_SHIFT(k*32u+b);crc=next;
    }return crc;
}
// Length words are bytes|priority<<16 (second::tilePriority). If the frame
// would exceed the wire, every group repeats the same 8-step binary search for
// the smallest priority cut that fits and omits the tiles below it (absent
// tiles reconstruct the base); nothing is invalidated for size any more.
P_INLINE void p_scan(P_PARAMS uint group,uint lane,uint lo,uint hi,uint flags){
    if(group>=128u)return;
    uint tile=group*64u+lane,own=tile<P_TILES?B_LOAD(tile*4u):0u;
    uint previous=0u,total=0u,bad=0u,cut=0u,low=0u,high=256u;
    // Pass 0 measures everything (cut 0). Only if that does not fit: passes
    // 1-8 halve [low,high) and pass 9 recounts at the final cut.
    for(uint pass=0u;pass<10u;++pass){
        uint mid=pass==0u?0u:pass<9u?(low+high)>>1:high,kept=0u,prior=0u;
        for(uint i=lane;i<P_TILES;i+=64u){uint w=B_LOAD(i*4u),n=w&0xffffu;if(!pass)bad|=(n!=0u&&(n<20u||n>P_BLOCK_BYTES));
            n=(w>>16)>=mid?n:0u;kept+=n;if(i<group*64u)prior+=n;}
        kept=P_DIRECTORY_END+P_SUM(kept,lane);
        if(pass==0u){bad=P_SUM(bad,lane);if(kept<=P_CAPACITY){total=kept;previous=prior;break;}}
        else if(pass<9u){if(kept<=P_CAPACITY)high=mid;else low=mid;}
        else {cut=high;total=kept;previous=prior;}
    }
    own=(own>>16)>=cut?own&0xffffu:0u;
    uint prefix=P_PREFIX(own,lane),before=P_SUM(previous,lane);
    if(tile<P_TILES)P_STORE(P_HEADER+tile*4u,P_DIRECTORY_END+before+prefix);
    if(tile==P_TILES-1u)P_STORE(P_HEADER+P_TILES*4u,P_DIRECTORY_END+before+prefix+own);
    // Directory/header writes are disjoint from this payload clear.
    for(uint i=P_DIRECTORY_END/4u+tile;i<P_CAPACITY/4u;i+=8192u)P_STORE(i*4u,0u);
    if(group==0u&&lane==0u){
        for(uint i=0u;i<P_HEADER;i+=4u)P_STORE(i,0u);
        P_STORE(0u,(!bad&&total<=P_CAPACITY)?0x34534745u:0u);
        P_STORE(4u,1u|((flags&3u)<<8)|(3u<<16)|(2u<<24));
        P_STORE(8u,lo);P_STORE(12u,hi);
        P_STORE(16u,2560u|(1440u<<16));P_STORE(20u,1920u|(1080u<<16));
        if(flags&2u){P_STORE(40u,B_LOAD(P_TILES*4u));P_STORE(44u,B_LOAD(P_TILES*4u+4u));}
        P_STORE(24u,120u|(68u<<16));P_STORE(28u,P_TILES);P_STORE(32u,total);
    }
}
P_INLINE void p_copy(P_PARAMS uint tile,uint lane){
    if(tile>=P_TILES||P_LOAD(0u)!=0x34534745u)return;
    // The directory, not the block length, decides: omitted tiles have none.
    uint at=P_LOAD(P_HEADER+tile*4u),length=P_LOAD(P_HEADER+tile*4u+4u)-at;
    if(length>P_BLOCK_BYTES||at>P_CAPACITY||length>P_CAPACITY-at)return;
    for(uint i=lane*4u;i<length;i+=256u){
        uint n=length-i<4u?length-i:4u,v=B_LOAD(P_BLOCK_START+tile*P_BLOCK_BYTES+i);
        if(n<4u)v&=(1u<<(n*8u))-1u;
        uint dst=at+i,word=dst&~3u,shift=(dst&3u)*8u;
        P_OR(word,v<<shift);
        if(shift&&n*8u>32u-shift)P_OR(word+4u,v>>(32u-shift));
    }
}
P_INLINE void p_crc(P_PARAMS uint lane,uint lo,uint hi){
    if(P_LOAD(0u)!=0x34534745u)return;
    uint begin=lane*512u,end=begin+512u;if(end>P_DIRECTORY_END)end=P_DIRECTORY_END;
    uint crc=0u;
    // One load per word (the range bounds are multiples of four).
    for(uint i=begin;i<end;i+=4u){uint w=i==36u?0u:P_LOAD(i);for(uint b=0u;b<32u;b+=8u)crc=p_crc_byte(crc,(w>>b)&255u);}
    crc=p_shift(P_ARGS crc,P_DIRECTORY_END-end);
    crc=P_XOR(crc,lane);
    if(lane==0u){
        uint seed=0xffffffffu;
        for(uint i=0u;i<4u;++i)seed=p_crc_byte(seed,(lo>>(8u*i))&255u);
        for(uint i=0u;i<4u;++i)seed=p_crc_byte(seed,(hi>>(8u*i))&255u);
        seed=p_crc_byte(p_crc_byte(seed,255u),255u);
        P_STORE(36u,~(crc^p_shift(P_ARGS seed,P_DIRECTORY_END)));
    }
}

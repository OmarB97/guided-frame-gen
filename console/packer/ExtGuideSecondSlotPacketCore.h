/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// Shared bounded GPU frame assembly. Three dispatches with device/UAV barriers:
// scan+clear (128 waves), tile copy (8160 waves), header CRC (one wave).
#define P_TILES 8160u
#define P_HEADER 64u
#define P_DIRECTORY_END 32708u
// The wire carries P_WIRE bytes behind the header row (slot2_wire.cl sends them as they are). The last P_CAMERA of
// them are not the packet's: the console's CPU writes the game's camera there on each frame (../stub40/entry.c,
// camera40; ../../docs/data-format.md, "The camera"). No pass stores into them, clears them or counts them as room.
#define P_WIRE 2073248u
#define P_CAMERA 4096u
#define P_CAPACITY (P_WIRE-P_CAMERA)
#define P_BLOCK_START 32768u
#define P_BLOCK_BYTES 4096u
// A build that can send EGS5 defines P_EGS5. The encoder then leaves its mode
// word after the fingerprint, and bits 24-31 of a length word are the tile's
// coarse record in units of 4 bytes: it sits in front of the fine record in
// the block and is always kept, so the cut leaves out fine records only. With
// EGS4 those bits are zero and the packet is the same, byte for byte.
#ifdef P_EGS5
#define P_PRIORITY(w) (((w)>>16)&255u)
#define P_COARSE(w) (((w)>>24)<<2)
#define P_MAGIC (0x34534745u+((B_LOAD(P_TILES*4u+8u)&2u)<<23))
#define P_IS_PACKET(v) (((v)&0xfeffffffu)==0x34534745u)
#else
#define P_PRIORITY(w) ((w)>>16)
#define P_COARSE(w) 0u
#define P_MAGIC 0x34534745u
#define P_IS_PACKET(v) ((v)==0x34534745u)
#endif
P_INLINE uint p_crc_byte(uint crc,uint v){crc^=v;for(uint i=0u;i<8u;++i)crc=(crc>>1)^((crc&1u)?0x82f63b78u:0u);return crc;}
P_INLINE uint p_shift(P_PARAMS uint crc,uint bytes){
    for(uint k=0u;bytes;++k,bytes>>=1u)if(bytes&1u){
        uint next=0u;for(uint b=0u;b<32u;++b)if(crc&(1u<<b))next^=P_SHIFT(k*32u+b);crc=next;
    }return crc;
}
#ifdef P_HUD
// ---- The scan of a build that also sends HUD records (docs/data-format.md) ----
// A length word with bit 15 has a HUD record behind the coarse record in its block; its length is in the record's
// first word. The coarse records always go, then every HUD record, and the fine records take what is left (the
// search below counts the HUD records in). If coarse and HUD records alone are over the room (pass 9 at cut 256),
// pass 10 counts once more without the HUD: the packet is then coarse records only, "all interface". The mode word
// the encoder left: bit 2 = HUD fields wanted (flags byte 3, bytes 48..63), bit 3 = the HUD picture was bound.
#define P_FINE(w) ((w)&0x1fffu)
#define P_LAYER(i,w) (((w)&0x8000u)?B_LOAD(P_BLOCK_START+(i)*P_BLOCK_BYTES+P_COARSE(w))>>16:0u)
P_INLINE void p_scan(P_PARAMS uint group,uint lane,uint lo,uint hi,uint flags){
    if(group>=128u)return;
    uint tile=group*64u+lane,own=tile<P_TILES?B_LOAD(tile*4u):0u,ownLayer=P_LAYER(tile,own);
    uint previous=0u,total=0u,bad=0u,cut=0u,low=0u,high=256u,layers=0u,layerBytes=0u,all=0u;
    for(uint pass=0u;pass<11u;++pass){
        uint mid=pass==0u?0u:pass<9u?(low+high)>>1:high,kept=0u,prior=0u,count=0u,bytes=0u;
        for(uint i=lane;i<P_TILES;i+=64u){uint w=B_LOAD(i*4u),n=P_FINE(w),h=P_LAYER(i,w);
            if(!pass){bad|=(n!=0u&&(n<20u||n>P_BLOCK_BYTES));count+=(w>>15)&1u;bytes+=h;}
            n=(P_PRIORITY(w)>=mid?n:0u)+P_COARSE(w)+(pass==10u?0u:h);kept+=n;if(i<group*64u)prior+=n;}
        kept=P_DIRECTORY_END+P_SUM(kept,lane);
        if(pass==0u){bad=P_SUM(bad,lane);layers=P_SUM(count,lane);layerBytes=P_SUM(bytes,lane);if(kept<=P_CAPACITY){total=kept;previous=prior;break;}}
        else if(pass<9u){if(kept<=P_CAPACITY)high=mid;else low=mid;}
        else {cut=high;total=kept;previous=prior;if(kept<=P_CAPACITY)break;all=1u;}
    }
    own=(P_PRIORITY(own)>=cut?P_FINE(own):0u)+P_COARSE(own)+(all?0u:ownLayer);
    uint prefix=P_PREFIX(own,lane),before=P_SUM(previous,lane);
    if(tile<P_TILES)P_STORE(P_HEADER+tile*4u,P_DIRECTORY_END+before+prefix);
    if(tile==P_TILES-1u)P_STORE(P_HEADER+P_TILES*4u,P_DIRECTORY_END+before+prefix+own);
    for(uint i=P_DIRECTORY_END/4u+tile;i<P_CAPACITY/4u;i+=8192u)P_STORE(i*4u,0u);
    if(group==0u&&lane==0u){
        uint mode=B_LOAD(P_TILES*4u+8u),known=(mode>>2)&1u;
        for(uint i=0u;i<P_HEADER;i+=4u)P_STORE(i,0u);
        P_STORE(0u,(!bad&&total<=P_CAPACITY)?P_MAGIC:0u);
        P_STORE(4u,1u|(((flags&3u)|known)<<8)|(3u<<16)|(2u<<24));
        P_STORE(8u,lo);P_STORE(12u,hi);
        P_STORE(16u,2560u|(1440u<<16));P_STORE(20u,1920u|(1080u<<16));
        if(flags&2u){P_STORE(40u,B_LOAD(P_TILES*4u));P_STORE(44u,B_LOAD(P_TILES*4u+4u));}
        P_STORE(24u,120u|(68u<<16));P_STORE(28u,P_TILES);P_STORE(32u,total);
        if(known){
            // HUD present / all interface, form 1, the rule number; white in nits, tiles with a record; the check
            // was not made; the exponent, the records' bytes in units of 1,024.
            #ifdef P_SCENE
            /* Mode bits 3, 4, 5: HUD picture bound, picture without the HUD bound, pick pictures asked without the
             * HUD. The pieces pass has already run once for this frame: word 30 behind the directory is its check's
             * count of this frame alone, and the running total in word 31 includes it. Bit 2 of byte 48 only with all
             * three mode bits, never with "all interface", and only when that count is within P_CHECK_LIMIT; the
             * pieces pass runs again after the packet and puts the game's own pixels back into the pictures of a
             * frame left without the bit. Bytes 56..59: the running total, 31 bits, this frame included. */
            P_STORE(48u,((mode&8u)?1u+all:0u)|(((mode&56u)==56u&&!all&&B_LOAD(P_TILES*4u+120u)<=P_CHECK_LIMIT)?4u:0u)|(1u<<8)|((uint)P_HUD_RULE<<16));
#else
            P_STORE(48u,((mode&8u)?1u+all:0u)|(1u<<8)|((uint)P_HUD_RULE<<16));
#endif
            P_STORE(52u,(uint)P_HUD_WHITE|(layers<<16));
            #ifdef P_SCENE
            P_STORE(56u,(mode&16u)?(B_LOAD(P_TILES*4u+124u)&0x7fffffffu):0xffffffffu);
#else
            P_STORE(56u,0xffffffffu);
#endif
            P_STORE(60u,(uint)P_HUD_EXPONENT|(((layerBytes+1023u)>>10)<<16));
        }
    }
}
#else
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
            n=(P_PRIORITY(w)>=mid?n:0u)+P_COARSE(w);kept+=n;if(i<group*64u)prior+=n;}
        kept=P_DIRECTORY_END+P_SUM(kept,lane);
        if(pass==0u){bad=P_SUM(bad,lane);if(kept<=P_CAPACITY){total=kept;previous=prior;break;}}
        else if(pass<9u){if(kept<=P_CAPACITY)high=mid;else low=mid;}
        else {cut=high;total=kept;previous=prior;}
    }
    own=(P_PRIORITY(own)>=cut?own&0xffffu:0u)+P_COARSE(own);
    uint prefix=P_PREFIX(own,lane),before=P_SUM(previous,lane);
    if(tile<P_TILES)P_STORE(P_HEADER+tile*4u,P_DIRECTORY_END+before+prefix);
    if(tile==P_TILES-1u)P_STORE(P_HEADER+P_TILES*4u,P_DIRECTORY_END+before+prefix+own);
    // Directory/header writes are disjoint from this payload clear.
    for(uint i=P_DIRECTORY_END/4u+tile;i<P_CAPACITY/4u;i+=8192u)P_STORE(i*4u,0u);
    if(group==0u&&lane==0u){
        for(uint i=0u;i<P_HEADER;i+=4u)P_STORE(i,0u);
        P_STORE(0u,(!bad&&total<=P_CAPACITY)?P_MAGIC:0u);
        P_STORE(4u,1u|((flags&3u)<<8)|(3u<<16)|(2u<<24));
        P_STORE(8u,lo);P_STORE(12u,hi);
        P_STORE(16u,2560u|(1440u<<16));P_STORE(20u,1920u|(1080u<<16));
        if(flags&2u){P_STORE(40u,B_LOAD(P_TILES*4u));P_STORE(44u,B_LOAD(P_TILES*4u+4u));}
        P_STORE(24u,120u|(68u<<16));P_STORE(28u,P_TILES);P_STORE(32u,total);
    }
}
#endif
P_INLINE void p_copy(P_PARAMS uint tile,uint lane){
    if(tile>=P_TILES||!P_IS_PACKET(P_LOAD(0u)))return;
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
    if(!P_IS_PACKET(P_LOAD(0u)))return;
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

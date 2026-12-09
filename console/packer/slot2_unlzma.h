/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// Unpacker for the 40 fps sender's program bundle (../stub40/entry.c): a raw LZMA stream with
// lc 0, lp 2, pb 2, as build_slot2_blob.py writes it. Own code, written from the format's description.
// Bounded: it reads nothing outside `in` (past its end it reads zeros), writes nothing outside `out` and the
// S2_LZ_PROBS words of `probs`, and ends after at most `out_size` steps. It returns 0 when exactly `out_size`
// bytes were made; whether they are the right ones is for the caller's CRC.
// The tables: one 11-bit chance for each decision of the format, all starting at one half.
enum {S2_LZ_MATCH=0,S2_LZ_REP=S2_LZ_MATCH+(12<<4),S2_LZ_REP0=S2_LZ_REP+12,S2_LZ_REP1=S2_LZ_REP0+12,
      S2_LZ_REP2=S2_LZ_REP1+12,S2_LZ_LONG=S2_LZ_REP2+12,S2_LZ_SLOT=S2_LZ_LONG+(12<<4),S2_LZ_NEAR=S2_LZ_SLOT+(4<<6),
      S2_LZ_ALIGN=S2_LZ_NEAR+115,S2_LZ_LEN=S2_LZ_ALIGN+16,S2_LZ_REPLEN=S2_LZ_LEN+514,S2_LZ_LIT=S2_LZ_REPLEN+514,
      S2_LZ_PROBS=S2_LZ_LIT+(0x300<<2)};
typedef struct{const uint8_t*in,*end;uint16_t*probs;uint32_t range,code,spot;} S2Lz;
// Kept out of line: each is called from many places.
__attribute__((noinline)) static void s2_lz_fill(S2Lz*z){
    if(z->range<(1u<<24)){z->range<<=8;z->code=(z->code<<8)|(z->in<z->end?*z->in++:0u);}
}
__attribute__((noinline)) static unsigned s2_lz_bit(S2Lz*z,unsigned at){
    uint16_t*p=z->probs+at;s2_lz_fill(z);const uint32_t bound=(z->range>>11)**p;
    if(z->code<bound){z->range=bound;*p=(uint16_t)(*p+((2048u-*p)>>5));return 0;}
    z->range-=bound;z->code-=bound;*p=(uint16_t)(*p-(*p>>5));return 1;
}
// A tree of `bits` decisions: the value, first decision highest, or with `reverse` first decision lowest.
__attribute__((noinline)) static unsigned s2_lz_tree(S2Lz*z,unsigned at,unsigned bits,unsigned reverse){
    unsigned node=1,value=0;
    for(unsigned i=0;i<bits;++i){const unsigned b=s2_lz_bit(z,at+node);node=(node<<1)|b;value|=b<<i;}
    return reverse?value:node-(1u<<bits);
}
__attribute__((noinline)) static unsigned s2_lz_length(S2Lz*z,unsigned at){
    if(!s2_lz_bit(z,at))return 2u+s2_lz_tree(z,at+2u+(z->spot<<3),3,0);
    if(!s2_lz_bit(z,at+1u))return 10u+s2_lz_tree(z,at+130u+(z->spot<<3),3,0);
    return 18u+s2_lz_tree(z,at+258u,8,0);
}
__attribute__((noinline)) static int s2_unlzma(const uint8_t*in,uint32_t in_size,uint8_t*out,uint32_t out_size,uint16_t*probs){
    // The stream starts with a zero byte (anything else there is refused) and the first four bytes of the code word.
    if(in_size<5||in[0])return -1;
    for(unsigned i=0;i<S2_LZ_PROBS;++i)probs[i]=1024;
    S2Lz z={in+1,in+in_size,probs,0,0,0};
    for(unsigned i=0;i<4;++i){z.range=0;s2_lz_fill(&z);}
    z.range=UINT32_MAX;
    uint32_t back[4]={0,0,0,0},pos=0;unsigned state=0;   // back[0]: the distance of the last copy, less one
    while(pos<out_size){
        unsigned length=1;const unsigned was=state;z.spot=pos&3u;
        if(!s2_lz_bit(&z,S2_LZ_MATCH+(was<<4)+z.spot)){
            // One byte. After a copy, the byte the copy would have brought next steers the chances until the two differ.
            unsigned byte=1,steer=0,hint=0;
            if(was>=7){if(back[0]>=pos)return -1;steer=0x100;hint=out[pos-back[0]-1];}
            do{hint<<=1;const unsigned h=hint&steer,b=s2_lz_bit(&z,S2_LZ_LIT+0x300u*z.spot+steer+h+byte);byte=(byte<<1)|b;steer&=b?h:~h;}while(byte<0x100);
            out[pos++]=(uint8_t)byte;state=was<4?0:was<10?was-3:was-6;continue;
        }
        if(s2_lz_bit(&z,S2_LZ_REP+was)){
            // A copy from one of the last four distances.
            if(!s2_lz_bit(&z,S2_LZ_REP0+was)){
                if(!s2_lz_bit(&z,S2_LZ_LONG+(was<<4)+z.spot)){state=was<7?9:11;goto copy;}   // one byte from the last distance
            }else{
                unsigned k=1;if(s2_lz_bit(&z,S2_LZ_REP1+was))k=2+s2_lz_bit(&z,S2_LZ_REP2+was);
                const uint32_t d=back[k];for(;k;--k)back[k]=back[k-1];back[0]=d;
            }
            length=s2_lz_length(&z,S2_LZ_REPLEN);state=was<7?8:11;
        }else{
            // A copy from a new distance.
            back[3]=back[2];back[2]=back[1];back[1]=back[0];
            length=s2_lz_length(&z,S2_LZ_LEN);state=was<7?7:10;
            const unsigned slot=s2_lz_tree(&z,S2_LZ_SLOT+((length<6?length-2u:3u)<<6),6,0);back[0]=slot;
            if(slot>=4){
                unsigned more=(slot>>1)-1u;back[0]=(2u|(slot&1u))<<more;
                if(slot<14)back[0]+=s2_lz_tree(&z,S2_LZ_NEAR+back[0]-slot-1u,more,1);
                else{
                    uint32_t plain=0;
                    for(more-=4;more;--more){s2_lz_fill(&z);z.range>>=1;z.code-=z.range;const uint32_t t=0u-(z.code>>31);z.code+=z.range&t;plain=(plain<<1)+(t+1u);}
                    back[0]+=(plain<<4)+s2_lz_tree(&z,S2_LZ_ALIGN,4,1);
                }
            }
        }
copy:
        if(back[0]>=pos||length>out_size-pos)return -1;
        do{out[pos]=out[pos-back[0]-1];++pos;}while(--length);
    }
    return 0;
}

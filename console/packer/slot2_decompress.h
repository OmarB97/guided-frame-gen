/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Bounded LZ4 block decoding. Input and destination remain owned by setup.
// Decode exactly the pinned shader bundle, then CRC it before CreateShader.
static int s2_decompress(const uint8_t* input,size_t in_size,uint8_t* out,size_t out_size){
    size_t at=0,written=0;
    while(at<in_size){
        unsigned token=input[at++];size_t literal=token>>4,match=(token&15u)+4u;
        if(literal==15u){unsigned n;do{if(at>=in_size)return -1;n=input[at++];if(literal>out_size||n>out_size-literal)return -1;literal+=n;}while(n==255u);}
        if(literal>in_size-at||written>out_size||literal>out_size-written)return -1;
        for(size_t i=0;i<literal;++i)out[written++]=input[at++];
        if(at==in_size)return written==out_size?0:-1;
        if(in_size-at<2)return -1;
        unsigned distance=(unsigned)input[at]|((unsigned)input[at+1]<<8);at+=2;
        if(!distance||distance>written)return -1;
        if((token&15u)==15u){unsigned n;do{if(at>=in_size)return -1;n=input[at++];if(match>out_size||n>out_size-match)return -1;match+=n;}while(n==255u);}
        if(match>out_size-written)return -1;
        for(size_t i=0;i<match;++i){out[written]=out[written-distance];++written;}
    }
    return -1;
}

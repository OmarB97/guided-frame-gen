// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: Copyright 2026 OmarB97
// clang++ -std=c++20 -I <patched Veyra>/shaders test_output.cpp
// Optional input pairs from the HUD rule replay, RGBA8 layer and PQ RGB16 finished.
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>
namespace shader {
using float3=float __attribute__((ext_vector_type(3)));
using float4=float __attribute__((ext_vector_type(4)));
using int3=int __attribute__((ext_vector_type(3)));
using std::pow;
float min(float a,float b){return std::min(a,b);}
float max(float a,float b){return std::max(a,b);}
float saturate(float v){return std::clamp(v,0.f,1.f);}
float dot(float3 a,float3 b){return a.r*b.r+a.g*b.g+a.b*b.b;}
float3 select(int3 test,float3 a,float3 b){return test?a:b;}
// HLSL vector constructor syntax, translated for Clang.
#define float3(r,g,b) ((float3){float(r),float(g),float(b)})
#include "HdrToSdr.hlsli"
#undef float3
#include "ExtGuideHudRule.hlsli"
}
using namespace shader;
static float srgb(float n){return n<=.0031308f?n*12.92f:1.055f*std::pow(n,1.f/2.4f)-.055f;}
static void bounds(float3 c){
    for(int j=0;j<3;++j)assert(std::isfinite(c[j])&&c[j]>=-1e-5f&&c[j]<=1.00001f);
}
static void replay(const char* path,const char* ref){
    std::ifstream layer(path,std::ios::binary),finished(ref,std::ios::binary);assert(layer&&finished);
    unsigned hud=0,transparent=0,partial=0;
    for(int i=0;i<1920*1080;++i){
        uint8_t bytes[4];uint16_t codes[3];
        assert(layer.read(reinterpret_cast<char*>(bytes),4)&&finished.read(reinterpret_cast<char*>(codes),6));
        float4 overlay;float3 pq;
        for(int k=0;k<4;++k)overlay[k]=float(bytes[k])/255;
        for(int k=0;k<3;++k)pq[k]=HudNitsOfPq(float(codes[k])/1023);
        const float3 rgb={1.66049f*pq.r-.58764f*pq.g-.07285f*pq.b,-.12455f*pq.r+1.1329f*pq.g-.00835f*pq.b,
                          -.01815f*pq.r-.10058f*pq.g+1.11873f*pq.b};
        const auto mapped=HdrToSdr(rgb,1000,203);bounds(mapped);
        const float3 scene={srgb(mapped.r),srgb(mapped.g),srgb(mapped.b)};
        const auto result=HudRuleSdr(scene,overlay,.66f);bounds(result);
        if(!bytes[3]){for(int k=0;k<3;++k)assert(scene[k]==result[k]);++transparent;}
        else{++hud;partial+=bytes[3]<255;}
    }
    std::printf("PASS recorded layer stress, %u HUD, %u partial, %u untouched. Bounds only.\n",hud,partial,transparent);
}
int main(int argc,char** argv){
    assert(argc%2==1);
    for(float peak:{203.f,400.f,1000.f,4000.f,10000.f}){
        float last=0;
        for(int i=0;i<=4096;++i){
            const float n=peak*float(i)/4096;
            float3 rgb={n,n,n};const auto gray=HdrToSdr(rgb,peak,203);
            bounds(gray);assert(std::abs(gray.r-gray.g)<1e-5&&std::abs(gray.b-gray.g)<1e-5);
            // Quantized output must never reverse by more than one 8-bit code.
            const auto v=srgb(gray.r);assert(v>=last-1.f/255);last=std::max(last,v);if(i==0)assert(v==0);
            for(float3 c:{float3{1.66f,-.125f,-.018f},float3{-.588f,1.13f,-.1f},float3{-.073f,-.008f,1.119f}})
                bounds(HdrToSdr(n*c,peak,203));
        }
        assert(last>.999f);
    }
    for(int i=0;i<256;++i){
        const float u=float(i)/255;const float3 base={u,1-u,.5f};
        const float4 empty={0,0,0,0},white={1,1,1,1},black={0,0,0,1};
        const auto a=HudRuleSdr(base,empty,.66f),b=HudRuleSdr(base,white,.66f),c=HudRuleSdr(base,black,.66f);
        for(int k=0;k<3;++k)assert(a[k]==base[k]&&b[k]>.99999f&&c[k]==0);
    }
    std::puts("PASS SDR shader source, 5 peaks, 20485 gray values, 61455 saturated colors, transparent and opaque HUD");
    for(int i=1;i<argc;i+=2)replay(argv[i],argv[i+1]);
}

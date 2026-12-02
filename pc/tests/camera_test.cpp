/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Host test of the camera fit (ExtGuideCamera.h): a made scene (ground, a wall, sky) seen by a camera that turns and shifts,
// with a field of view the solver is not told, motion and depth cut to what the cable carries, and one sample in eight moving
// by itself. Checks: the field of view is found, the fitted camera reproduces the true motion of the static samples, a still
// camera gives a valid (near-identity) camera, a picture with nothing but random motion is refused, and a fit that
// starts from a camera move which throws the whole scene behind the camera is refused instead of counting as perfect
// (it once did, and then every later picture inherited it: the fitted camera froze at an error of 0.00 for the rest
// of a play session); the picture after it is fitted afresh.
// Build: any C++20 compiler with the patched tree's include directory on the include path. Exit code 0 = pass.
#include <chrono>
#include <cstdio>
#include <random>
#include "veyra/pipeline/ExtGuideCamera.h"
using namespace veyra::extguide;
static const double PI=3.14159265358979323846,Near=0.1,Far=1000.0;
static uint16_t toHalf12(float f){   // 16-bit float, kept to its top 12 bits (as the data picture carries motion)
    uint32_t x;std::memcpy(&x,&f,4);const uint32_t s=(x>>16)&0x8000u;int e=int((x>>23)&255)-127+15;uint32_t m=(x>>13)&1023u;
    uint16_t h;if(e<=0)h=uint16_t(s);else if(e>=31)h=uint16_t(s|0x7BFFu);else h=uint16_t(s|uint32_t(e<<10)|m);
    return uint16_t(std::min<uint32_t>((uint32_t(h&0x7FFFu)+8u)&0x7FF0u,0x7BF0u)|(h&0x8000u));
}
static float fromHalf(uint16_t v){const uint32_t s=(v>>15)&1u,e=(v>>10)&31u,m=v&1023u;uint32_t b=e==0?(s<<31):((s<<31)|((e+112u)<<23)|(m<<13));float f;std::memcpy(&f,&b,4);return f;}
struct Scene {uint32_t w=1280,h=720,inW=2560,inH=1440;std::vector<uint32_t> mv;std::vector<float> depth;std::vector<double> tx,ty;std::vector<uint8_t> stat;};
static double depthAt(double x,double y){if(y<200)return 1000.0;if(x>1400&&x<1900&&y<900)return 6.0;return 3.0+70.0*(1.0-(y-200.0)/1240.0)+2.0*std::sin(x*0.01);}
// true motion of buffer pixel (x,y) at depth z for a camera move: yaw, pitch (radians), shift
static void truth(double x,double y,double z,double fovDeg,double yaw,double pitch,const double sh[3],double& mx,double& my){
    const double W=2560,H=1440,asp=W/H,t=std::tan(fovDeg*PI/360.0),nx=(x+0.5)/W*2-1,ny=1-(y+0.5)/H*2;
    double X=nx*z*asp*t,Y=ny*z*t,Z=z;
    const double X1=X*std::cos(yaw)+Z*std::sin(yaw),Z1=-X*std::sin(yaw)+Z*std::cos(yaw);X=X1;Z=Z1;       // turn about the vertical axis
    const double Y1=Y*std::cos(pitch)-Z*std::sin(pitch),Z2=Y*std::sin(pitch)+Z*std::cos(pitch);Y=Y1;Z=Z2; // then about the horizontal
    X+=sh[0];Y+=sh[1];Z+=sh[2];
    mx=(X/(Z*asp*t)+1)*0.5*W-0.5-x;my=(1-Y/(Z*t))*0.5*H-0.5-y;
}
static Scene make(double fovDeg,double yaw,double pitch,const double sh[3],double outliers,std::mt19937& rng){
    Scene s;s.mv.resize(size_t(s.w)*s.h);s.depth.resize(s.mv.size());s.tx.resize(s.mv.size());s.ty.resize(s.mv.size());s.stat.resize(s.mv.size());
    std::uniform_real_distribution<double> u(0,1),v(-30,30);const double zs=Far/(Far-Near);
    for(uint32_t gy=0;gy<s.h;++gy)for(uint32_t gx=0;gx<s.w;++gx){const size_t i=size_t(gy)*s.w+gx;const double x=gx*2.0,y=gy*2.0,z=depthAt(x,y);
        double mx,my;truth(x,y,z,fovDeg,yaw,pitch,sh,mx,my);s.tx[i]=mx;s.ty[i]=my;s.stat[i]=1;
        if(u(rng)<outliers){mx=v(rng);my=v(rng);s.stat[i]=0;}
        s.mv[i]=uint32_t(toHalf12(float(mx)))|(uint32_t(toHalf12(float(my)))<<16);
        const double d=1.0-zs*(1.0-Near/z);const uint16_t dh=toHalf12(float(std::max(d,0.0)));s.depth[i]=fromHalf(uint16_t(((dh+32u)>>6<<6)&0x7FC0u));}   // depth kept to 8 bits
    return s;
}
// the motion the returned matrices imply for a static sample, the way a consumer of clipToPrevClip computes it
static double errorOf(const CameraFit& f,const Scene& s){
    const double W=2560,H=1440,pz=Far/(Far-Near),pw=-Near*pz,zs=pz;std::vector<double> e;
    for(uint32_t gy=12;gy<s.h;gy+=24)for(uint32_t gx=12;gx<s.w;gx+=24){const size_t i=size_t(gy)*s.w+gx;if(!s.stat[i])continue;
        const double x=gx*2.0,y=gy*2.0,d=s.depth[i],z=Near/std::max(1e-6,1.0-(1.0-d)/zs),nx=(x+0.5)/W*2-1,ny=1-(y+0.5)/H*2;
        const double c[4]={nx*z,ny*z,z*pz+pw,z};double o[4];for(int k=0;k<4;++k){o[k]=0;for(int r=0;r<4;++r)o[k]+=c[r]*f.cam[size_t(r*4+k)];}
        const double px=(o[0]/o[3]*0.5+0.5)*W-0.5,py=(0.5-o[1]/o[3]*0.5)*H-0.5;e.push_back(std::hypot(px-x-s.tx[i],py-y-s.ty[i]));}
    std::nth_element(e.begin(),e.begin()+e.size()/2,e.end());return e[e.size()/2];
}
int main(){
    std::mt19937 rng(20261128);CameraSolver solver;int bad=0,okLate=0,late=0;double worst=0,lastFov=0,ms=0;const double fovTrue=44.0;
    for(int k=0;k<120;++k){
        const double yaw=(1.0+0.6*std::sin(k*0.2))*PI/180.0*(k%40<20?1:-1),pitch=0.15*std::sin(k*0.13)*PI/180.0,sh[3]={0.05*std::sin(k*0.1),0.01,0.03};
        const Scene s=make(fovTrue,yaw,pitch,sh,0.125,rng);const auto t0=std::chrono::steady_clock::now();
        const CameraFit f=solver.solve(s.mv.data(),s.depth.data(),s.w,s.h,s.inW,s.inH);lastFov=f.fovDeg;
        ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();
        if(k>=60){++late;if(f.ok){++okLate;worst=std::max(worst,errorOf(f,s));}}
    }
    printf("after 60 pictures: field of view %.1f (true %.1f); usable fits %d of %d; worst median error of the implied motion %.2f px\n",lastFov,fovTrue,okLate,late,worst);
    printf("time per data picture: %.2f ms on this machine (for information)\n",ms/120.0);
    if(std::fabs(lastFov-fovTrue)>2.5||okLate<late*95/100||worst>0.8){++bad;printf("FAIL: turning camera\n");}
    {const double sh0[3]={0,0,0};const Scene s=make(fovTrue,0,0,sh0,0.05,rng);const CameraFit f=solver.solve(s.mv.data(),s.depth.data(),s.w,s.h,s.inW,s.inH);
     if(!f.ok||errorOf(f,s)>0.3){++bad;printf("FAIL: still camera (ok %d, residual %.2f)\n",int(f.ok),f.residualPx);}}
    {const double sh0[3]={0,0,0};const Scene s=make(fovTrue,0.02,0,sh0,1.0,rng);const CameraFit f=solver.solve(s.mv.data(),s.depth.data(),s.w,s.h,s.inW,s.inH);
     if(f.ok){++bad;printf("FAIL: random motion accepted (residual %.2f, explained %.2f)\n",f.residualPx,f.inlierShare);}}
    {CameraSolver cs;const double sh[3]={0.02,0.0,0.35},behind[6]={0,0,0,0,0,-5000.0};   // a drive forward; the solver starts 5000 units ahead of everything
     const Scene s=make(fovTrue,0.004,0.001,sh,0.125,rng);
     cs.reset(fovTrue);cs.startFrom(behind);
     const CameraFit locked=cs.solve(s.mv.data(),s.depth.data(),s.w,s.h,s.inW,s.inH);
     if(locked.ok){++bad;printf("FAIL: a camera with the scene behind it was accepted (residual %.2f, explained %.2f)\n",locked.residualPx,locked.inlierShare);}
     const CameraFit next=cs.solve(s.mv.data(),s.depth.data(),s.w,s.h,s.inW,s.inH);
     if(!next.ok||errorOf(next,s)>0.5){++bad;printf("FAIL: the picture after a refused fit was not fitted afresh (ok %d, residual %.2f)\n",int(next.ok),next.residualPx);}
     printf("scene behind the camera: refused (ok %d, residual %.1f); next picture ok %d, residual %.2f\n",int(locked.ok),locked.residualPx,int(next.ok),next.residualPx);}
    printf("camera fit test: %s\n",bad?"FAIL":"PASS");return bad?1:0;
}

/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
#pragma once
// Host C++ stand-ins for the OpenCL/AMDGPU constructs used by the slot2 kernels.
#include <cstdint>
#include "emu_runtime.h"
typedef unsigned int uint; typedef unsigned char uchar; typedef unsigned short ushort; typedef unsigned long ulong;
typedef float float2 __attribute__((ext_vector_type(2)));
typedef float float4 __attribute__((ext_vector_type(4)));
typedef unsigned int uint2 __attribute__((ext_vector_type(2)));
typedef unsigned int uint4 __attribute__((ext_vector_type(4)));
typedef unsigned int uint8 __attribute__((ext_vector_type(8)));
typedef _Float16 half;
static inline float2 HOST_F2(float a,float b){float2 v;v.x=a;v.y=b;return v;}
static inline uint2 HOST_U2(uint a,uint b){uint2 v;v.x=a;v.y=b;return v;}
static inline uint4 HOST_U4(uint a,uint b,uint c,uint d){uint4 v;v.x=a;v.y=b;v.z=c;v.w=d;return v;}
static inline float4 HOST_F4(float a,float b,float c,float d){float4 v;v.x=a;v.y=b;v.z=c;v.w=d;return v;}
#define __kernel
#define __global
#define __constant
#define __local
#define __builtin_amdgcn_workgroup_id_x() (emu::st().gx)
#define __builtin_amdgcn_workgroup_id_y() (emu::st().gy)
#define __builtin_amdgcn_workitem_id_x() (emu::lane()&7u)
#define __builtin_amdgcn_workitem_id_y() (emu::lane()>>3)
#define __builtin_amdgcn_ds_bpermute(addr,v) ((int)emu::bpermute((uint32_t)(addr),(uint32_t)(v)))
#define __builtin_amdgcn_fence(a,b) ((void)0)
// Hooks the harness provides (synthetic textures and the output image).
float2 emu_motion(uint2 xy); float emu_depth(uint2 xy); void emu_store(uint2 xy,uint4 v);
float4 emu_hud(uint2 xy);   // the game's HUD picture, as an image load gives it: four values 0 to 1
// The scene build's pieces pass (slot2_pick.cl): the game's screen picture (whole numbers), its HUD picture and its
// finished picture without the HUD (floats), the two pick pictures it writes, and its powers. Each hook gets the
// descriptor the program passed, so the harness can tell which entry of the list it was.
uint4 emu_pick_game(uint8 desc,uint2 xy); float4 emu_pick_hud(uint8 desc,uint2 xy); float4 emu_pick_scene(uint8 desc,uint2 xy);
void emu_pick_put(uint8 desc,uint2 xy,uint4 v); float emu_pick_pow(float x,float y);

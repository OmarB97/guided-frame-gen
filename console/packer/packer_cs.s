// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: Copyright 2026 quietsilicon
// GTA VI motion + depth packer, compute program (format: docs/data-format.md). GFX10 (llvm-mc -mcpu=gfx1013), wave64.
// Math: pack.py (ROUNDED): X12 = ((mx+8)>>4)&0xfff, Y12 = ((my+8)>>4)&0xfff, D8 = enc_depth8(z16),
//       pack = X12<<20 | Y12<<8 | D8; quadrant (qx,qy) gets byte bi = 2qy+qx, code = byte<<2, store (code,code,code,0).
// Group 8x8x1 = one wave64 (COMPUTE_NUM_THREAD 8/8/1, cloned from cs_copytexture2d_c); grid 160x90x1 over 1280x720.
// Inputs (hardware init, same convention as cs_copytexture2d_c):
//   s[0:1] = user data 0-1 = VA of our descriptor table (layout below)
//   s2 = TGID_X, s3 = TGID_Y (follow the 2 user SGPRs);  v0 = local id X (0..7), v1 = local id Y (0..7)
// Table: +0x00 T# motion (game's 16_16_FLOAT, DCC), +0x20 T# depth (game's 32_FLOAT, HTILE),
//        +0x40 T# UAV = data buffer as 2_10_10_10_UINT.
// image_load at integer (2sx, 2sy), as the game's cs_copytexture2d_c reads its source;
  s_load_dwordx8 s[4:11], s[0:1], 0x0 glc dlc            // T# motion (glc dlc: never a stale scalar-cache copy)
  s_load_dwordx8 s[12:19], s[0:1], 0x20 glc dlc          // T# depth
  s_load_dwordx8 s[20:27], s[0:1], 0x40 glc dlc          // T# UAV (data buffer A or B)
  v_lshl_add_u32 v2, s2, 3, v0                           // sx = 8*tgid.x + tid.x
  v_lshl_add_u32 v3, s3, 3, v1                           // sy = 8*tgid.y + tid.y
  v_cmp_gt_u32_e64 s[28:29], 0x500, v2                   // sx < 1280
  v_cmp_gt_u32_e64 s[30:31], 0x2d0, v3                   // sy < 720
  s_and_b64 s[28:29], s[28:29], s[30:31]
  s_and_saveexec_b64 s[30:31], s[28:29]                  // guard: lanes outside 1280x720 do nothing
  v_lshlrev_b32_e32 v4, 1, v2                            // x = 2*sx  (top-left texel of each 2x2: point decimation)
  v_lshlrev_b32_e32 v5, 1, v3                            // y = 2*sy
  s_waitcnt lgkmcnt(0)
  image_load v[6:7], v[4:5], s[4:11] dmask:0x3 dim:SQ_RSRC_IMG_2D        // motion x,y (fp16 -> f32, decompressed)
  image_load v8, v[4:5], s[12:19] dmask:0x1 dim:SQ_RSRC_IMG_2D           // depth (f32, decompressed)
  s_waitcnt vmcnt(0)
  v_cvt_f16_f32_e32 v6, v6                               // back to the fp16 bit pattern (exact for fp16 inputs)
  v_cvt_f16_f32_e32 v7, v7
  v_cvt_f16_f32_e32 v8, v8                               // depth -> fp16, round to nearest even (MODE default)
  v_and_b32_e32 v6, 0xffff, v6                           // mx (high half of a 16-bit result not relied on)
  v_and_b32_e32 v7, 0xffff, v7                           // my
  v_and_b32_e32 v8, 0xffff, v8                           // z16
  v_add_nc_u32_e32 v6, 8, v6                             // motion rounding (+8 before >>4)
  v_add_nc_u32_e32 v7, 8, v7
  v_bfe_u32 v6, v6, 4, 12                                // X12
  v_bfe_u32 v7, v7, 4, 12                                // Y12
  v_add_nc_u32_e32 v9, 0x20, v8                          // depth rounding (+0x20 before >>6)
  v_bfe_u32 v9, v9, 6, 8                                 // ((z16+0x20)>>6)&0xff
  v_and_b32_e32 v8, 0x4000, v8                           // z16 >= 2.0 ?
  v_cmp_ne_u32_e32 vcc, 0, v8
  v_cndmask_b32_e64 v9, v9, 0xff, vcc                    // D8 (clamped to 0xff)
  v_lshlrev_b32_e32 v6, 20, v6                           // X12<<20
  v_lshl_or_b32 v6, v7, 8, v6                            // | Y12<<8
  v_or_b32_e32 v6, v6, v9                                // | D8  = pack32
  v_lshrrev_b32_e32 v10, 22, v6
  v_and_b32_e32 v10, 0x3fc, v10                          // code q(0,0) = byte0<<2
  v_lshrrev_b32_e32 v14, 14, v6
  v_and_b32_e32 v14, 0x3fc, v14                          // code q(1,0) = byte1<<2
  v_lshrrev_b32_e32 v18, 6, v6
  v_and_b32_e32 v18, 0x3fc, v18                          // code q(0,1) = byte2<<2
  v_lshlrev_b32_e32 v22, 2, v9                           // code q(1,1) = byte3<<2 = D8<<2
  v_mov_b32_e32 v11, v10                                 // store data (code, code, code, 0) x4
  v_mov_b32_e32 v12, v10
  v_mov_b32_e32 v13, 0
  v_mov_b32_e32 v15, v14
  v_mov_b32_e32 v16, v14
  v_mov_b32_e32 v17, 0
  v_mov_b32_e32 v19, v18
  v_mov_b32_e32 v20, v18
  v_mov_b32_e32 v21, 0
  v_mov_b32_e32 v23, v22
  v_mov_b32_e32 v24, v22
  v_mov_b32_e32 v25, 0
  v_add_nc_u32_e32 v26, 0x500, v2                        // q(1,0) at (sx+1280, sy)
  v_mov_b32_e32 v27, v3
  v_mov_b32_e32 v28, v2                                  // q(0,1) at (sx, sy+720)
  v_add_nc_u32_e32 v29, 0x2d0, v3
  v_mov_b32_e32 v30, v26                                 // q(1,1) at (sx+1280, sy+720)
  v_mov_b32_e32 v31, v29
  image_store v[10:13], v[2:3], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  image_store v[14:17], v[26:27], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  image_store v[18:21], v[28:29], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  image_store v[22:25], v[30:31], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  s_endpgm

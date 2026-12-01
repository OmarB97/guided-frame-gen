// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: Copyright 2026 quietsilicon
// Profile-driven data-picture packer, GFX10 wave64. All dimensions, scaling,
// format flags and the 96 header bits come from the descriptor table.
// s[0:1] = table VA; s2/s3 = group x/y; v0/v1 = local x/y.
// Table: +00 motion T#, +20 depth T#, +40 output T#, +60 scale x/y,
// +68 grid w/h, +70 flags, +74 header words 0..2 (MSB first).
  s_load_dwordx8 s[4:11], s[0:1], 0x0 glc dlc
  s_load_dwordx8 s[12:19], s[0:1], 0x20 glc dlc
  s_load_dwordx8 s[20:27], s[0:1], 0x40 glc dlc
  s_load_dwordx8 s[28:35], s[0:1], 0x60 glc dlc
  v_lshl_add_u32 v2, s2, 3, v0
  v_lshl_add_u32 v3, s3, 3, v1
  s_waitcnt lgkmcnt(0)
  v_cmp_gt_u32_e64 s[36:37], s30, v2
  v_cmp_gt_u32_e64 s[38:39], s31, v3
  s_and_b64 s[36:37], s[36:37], s[38:39]
  s_and_saveexec_b64 s[38:39], s[36:37]
  v_mul_lo_u32 v4, v2, s28
  v_lshrrev_b32_e32 v4, 16, v4
  v_mul_lo_u32 v5, v3, s29
  v_lshrrev_b32_e32 v5, 16, v5
  image_load v[6:7], v[4:5], s[4:11] dmask:0x3 dim:SQ_RSRC_IMG_2D
  image_load v8, v[4:5], s[12:19] dmask:0x1 dim:SQ_RSRC_IMG_2D
  s_waitcnt vmcnt(0)
  v_cvt_f16_f32_e32 v6, v6
  v_cvt_f16_f32_e32 v7, v7
  v_cvt_f16_f32_e32 v8, v8
  v_and_b32_e32 v6, 0xffff, v6
  v_and_b32_e32 v7, 0xffff, v7
  v_and_b32_e32 v8, 0xffff, v8
  v_add_nc_u32_e32 v6, 8, v6
  v_add_nc_u32_e32 v7, 8, v7
  v_bfe_u32 v6, v6, 4, 12
  v_bfe_u32 v7, v7, 4, 12
  v_add_nc_u32_e32 v9, 0x20, v8
  v_bfe_u32 v9, v9, 6, 8
  v_and_b32_e32 v8, 0x4000, v8
  v_cmp_ne_u32_e32 vcc, 0, v8
  v_cndmask_b32_e64 v9, v9, 0xff, vcc
  v_lshlrev_b32_e32 v6, 20, v6
  v_lshl_or_b32 v6, v7, 8, v6
  v_or_b32_e32 v6, v6, v9

  // v10..v13: v1 byte codes. v54..v59: six-symbol codes.
  v_lshrrev_b32_e32 v10, 22, v6
  v_and_b32_e32 v10, 0x3fc, v10
  v_lshrrev_b32_e32 v11, 14, v6
  v_and_b32_e32 v11, 0x3fc, v11
  v_lshrrev_b32_e32 v12, 6, v6
  v_and_b32_e32 v12, 0x3fc, v12
  v_lshlrev_b32_e32 v13, 2, v9
  v_bfe_u32 v54, v6, 26, 6
  v_lshl_add_u32 v54, v54, 4, 8
  v_bfe_u32 v55, v6, 20, 6
  v_lshl_add_u32 v55, v55, 4, 8
  v_bfe_u32 v56, v6, 14, 6
  v_lshl_add_u32 v56, v56, 4, 8
  v_bfe_u32 v57, v6, 8, 6
  v_lshl_add_u32 v57, v57, 4, 8
  v_bfe_u32 v58, v6, 2, 6
  v_lshl_add_u32 v58, v58, 4, 8
  v_and_b32_e32 v59, 3, v6
  v_lshl_add_u32 v59, v59, 8, 8
  v_mov_b32_e32 v52, s32
  v_and_b32_e32 v52, 2, v52
  v_cmp_ne_u32_e32 vcc, 0, v52
  v_cndmask_b32_e64 v10, v10, v54, vcc
  v_cndmask_b32_e64 v11, v11, v55, vcc
  v_cndmask_b32_e64 v12, v12, v56, vcc
  v_cndmask_b32_e64 v13, v13, v57, vcc

  // The v2 header and calibration ramp replace plane 0's top-row code.
  v_lshrrev_b32_e32 v60, 5, v2
  v_and_b32_e32 v61, 31, v2
  v_cmp_eq_u32_e32 vcc, 0, v60
  v_mov_b32_e32 v62, s34
  v_cndmask_b32_e64 v62, v62, s33, vcc
  v_cmp_eq_u32_e32 vcc, 2, v60
  v_cndmask_b32_e64 v62, v62, s35, vcc
  v_xor_b32_e32 v61, 31, v61
  v_lshrrev_b32_e32 v62, v61, v62
  v_and_b32_e32 v62, 1, v62
  v_cmp_ne_u32_e32 vcc, 0, v62
  v_cndmask_b32_e64 v62, 0, 1020, vcc
  v_cmp_eq_u32_e64 s[36:37], 0, v3
  v_cmp_gt_u32_e64 s[38:39], 96, v2
  s_and_b64 s[36:37], s[36:37], s[38:39]
  v_mov_b32_e32 v53, s32
  v_and_b32_e32 v53, 1, v53
  v_cmp_ne_u32_e64 s[38:39], 0, v53
  s_and_b64 s[36:37], s[36:37], s[38:39]
  v_cndmask_b32_e64 v10, v10, v62, s[36:37]

  // sx=96..351: 8-bit byte ramp or four pixels per 6-bit symbol.
  v_add_nc_u32_e32 v60, 0xffffffa0, v2
  v_lshrrev_b32_e32 v61, 2, v60
  v_lshl_add_u32 v61, v61, 4, 8
  v_lshlrev_b32_e32 v60, 2, v60
  v_cmp_ne_u32_e32 vcc, 0, v52
  v_cndmask_b32_e64 v62, v60, v61, vcc
  v_cmp_gt_u32_e64 s[36:37], v2, 95
  v_cmp_gt_u32_e64 s[38:39], 352, v2
  s_and_b64 s[36:37], s[36:37], s[38:39]
  v_cmp_eq_u32_e32 vcc, 0, v3
  s_and_b64 s[36:37], s[36:37], vcc
  v_cmp_ne_u32_e32 vcc, 0, v53
  s_and_b64 s[36:37], s[36:37], vcc
  v_cndmask_b32_e64 v10, v10, v62, s[36:37]

  // Shared placement: the first four planes are always stored; two more
  // are stored only for SIX_BIT. Their coordinates span 3x2 instead of 2x2.
  v_add_nc_u32_e32 v16, s30, v2
  v_mov_b32_e32 v17, v3
  v_add_nc_u32_e32 v27, s31, v3
  v_add_nc_u32_e32 v26, s30, v16
  v_cmp_ne_u32_e32 vcc, 0, v52
  v_cndmask_b32_e64 v18, v2, v26, vcc
  v_cndmask_b32_e64 v19, v27, v3, vcc
  v_cndmask_b32_e64 v20, v16, v2, vcc
  v_mov_b32_e32 v21, v27
  v_mov_b32_e32 v22, v16
  v_mov_b32_e32 v23, v27
  v_mov_b32_e32 v24, v26
  v_mov_b32_e32 v25, v27

  v_mov_b32_e32 v28, v10
  v_mov_b32_e32 v29, v10
  v_mov_b32_e32 v30, v10
  v_mov_b32_e32 v31, 0
  v_mov_b32_e32 v32, v11
  v_mov_b32_e32 v33, v11
  v_mov_b32_e32 v34, v11
  v_mov_b32_e32 v35, 0
  v_mov_b32_e32 v36, v12
  v_mov_b32_e32 v37, v12
  v_mov_b32_e32 v38, v12
  v_mov_b32_e32 v39, 0
  v_mov_b32_e32 v40, v13
  v_mov_b32_e32 v41, v13
  v_mov_b32_e32 v42, v13
  v_mov_b32_e32 v43, 0
  v_mov_b32_e32 v44, v58
  v_mov_b32_e32 v45, v58
  v_mov_b32_e32 v46, v58
  v_mov_b32_e32 v47, 0
  v_mov_b32_e32 v48, v59
  v_mov_b32_e32 v49, v59
  v_mov_b32_e32 v50, v59
  v_mov_b32_e32 v51, 0
  image_store v[28:31], v[2:3], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  image_store v[32:35], v[16:17], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  image_store v[36:39], v[18:19], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  image_store v[40:43], v[20:21], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  v_cmp_ne_u32_e64 s[38:39], 0, v52
  s_and_saveexec_b64 s[36:37], s[38:39]
  image_store v[44:47], v[22:23], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  image_store v[48:51], v[24:25], s[20:27] dmask:0xf dim:SQ_RSRC_IMG_2D
  s_mov_b64 exec, s[36:37]
  s_endpgm

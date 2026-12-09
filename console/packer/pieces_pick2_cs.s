// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: Copyright 2026 OmarB97
// Pieces pictures, one or two from one pass. GFX10 wave64, 8 x 8 thread
// groups. Every output pixel is a weighted mix of the 2 x 2 block of the source
// picture under it, on the stored 10-bit codes. The source is only read. The
// program keeps the four source pixels and their sum, so that it can go round
// a second time.
// s[0:1] = argument block VA; s2/s3 = group x/y; v0/v1 = local x/y.
// Block: +00 source T# (twice the output size), +20 output T#, +40 weights,
// one byte each: bits 0-7 pixel (2x,2y), 8-15 (2x+1,2y), 16-23 (2x,2y+1),
// 24-31 (2x+1,2y+1). The four weights add up to 16. +44 form word, +60 second
// output T# (read only when it is asked for).
// mix = (w0*p00 + w1*p10 + w2*p01 + w3*p11 + 8) >> 4 for each colour; the
// two spare bits of an output pixel are written as 0, as in the data pictures.
// Form word, bit 0: the colour form. 0 sends the mix. 1 sends the brightness
// of the mix with the colour of the plain mean of the four pixels:
//   out = mean + Y(mix - mean),  Y(x) = (4304*xR + 11108*xG + 972*xB) / 16384
// (the three weights add up to 16384, so the brightness of out is the
// brightness of the mix and its colour is the mean's), rounded once. A pixel
// for which one of the three would leave 0..1023 gets the mix instead.
// In whole numbers: sum = p00+p10+p01+p11, m8 = 16*mix + 8 (the unshifted
// mix), e = m8 - 4*sum, D = 4304*eR + 11108*eG + 972*eB. Then
// out = (65536*sum + D) >> 18: the rounding half of the shift, 2^17, is the
// 8 of m8 times 16384, already inside D.
// Form word, bit 1: two pictures. The first is made with the weights as given
// and goes to the output at +20. The second is made with the four weights in
// the opposite order, so a pick of pixel k becomes a pick of pixel 3 - k, and
// goes to the output at +60. With bit 1 clear the program writes the one
// picture at +20 and nothing else.
  s_load_dwordx16 s[4:19], s[0:1], 0x0 glc dlc
  s_load_dwordx2 s[20:21], s[0:1], 0x40 glc dlc
  v_lshl_add_u32 v2, s2, 3, v0
  v_lshl_add_u32 v3, s3, 3, v1
  v_lshlrev_b32_e32 v4, 1, v2
  v_lshlrev_b32_e32 v5, 1, v3
  s_waitcnt lgkmcnt(0)
  image_load v[6:8], v[4:5], s[4:11] dmask:0x7 dim:SQ_RSRC_IMG_2D
  v_or_b32_e32 v4, 1, v4
  image_load v[10:12], v[4:5], s[4:11] dmask:0x7 dim:SQ_RSRC_IMG_2D
  v_or_b32_e32 v5, 1, v5
  image_load v[18:20], v[4:5], s[4:11] dmask:0x7 dim:SQ_RSRC_IMG_2D
  v_lshlrev_b32_e32 v4, 1, v2
  image_load v[14:16], v[4:5], s[4:11] dmask:0x7 dim:SQ_RSRC_IMG_2D
  s_and_b32 s22, s20, 0xff
  s_bfe_u32 s23, s20, 0x80008
  s_bfe_u32 s24, s20, 0x80010
  s_lshr_b32 s25, s20, 24
  s_waitcnt vmcnt(0)
  v_add3_u32 v21, v6, v10, v14
  v_add3_u32 v22, v7, v11, v15
  v_add3_u32 v23, v8, v12, v16
  v_add_nc_u32_e32 v21, v21, v18
  v_add_nc_u32_e32 v22, v22, v19
  v_add_nc_u32_e32 v23, v23, v20
again:
  v_mad_u32_u24 v24, v6, s22, 8
  v_mad_u32_u24 v24, v10, s23, v24
  v_mad_u32_u24 v24, v14, s24, v24
  v_mad_u32_u24 v24, v18, s25, v24
  v_mad_u32_u24 v25, v7, s22, 8
  v_mad_u32_u24 v25, v11, s23, v25
  v_mad_u32_u24 v25, v15, s24, v25
  v_mad_u32_u24 v25, v19, s25, v25
  v_mad_u32_u24 v26, v8, s22, 8
  v_mad_u32_u24 v26, v12, s23, v26
  v_mad_u32_u24 v26, v16, s24, v26
  v_mad_u32_u24 v26, v20, s25, v26
  s_bitcmp0_b32 s21, 0
  s_cbranch_scc1 mix
  v_mad_i32_i24 v28, v21, -4, v24
  v_mad_i32_i24 v29, v22, -4, v25
  v_mad_i32_i24 v30, v23, -4, v26
  v_mul_i32_i24_e32 v28, 0x10d0, v28
  v_mad_i32_i24 v28, v29, 0x2b64, v28
  v_mad_i32_i24 v28, v30, 0x3cc, v28
  v_lshl_add_u32 v29, v21, 16, v28
  v_lshl_add_u32 v30, v22, 16, v28
  v_lshl_add_u32 v31, v23, 16, v28
  v_lshrrev_b32_e32 v29, 18, v29
  v_lshrrev_b32_e32 v30, 18, v30
  v_lshrrev_b32_e32 v31, 18, v31
  v_max3_u32 v28, v29, v30, v31
  v_cmp_gt_u32_e32 vcc, 0x400, v28
mix:
  v_lshrrev_b32_e32 v24, 4, v24
  v_lshrrev_b32_e32 v25, 4, v25
  v_lshrrev_b32_e32 v26, 4, v26
  s_cbranch_scc1 store
  v_cndmask_b32_e32 v24, v24, v29, vcc
  v_cndmask_b32_e32 v25, v25, v30, vcc
  v_cndmask_b32_e32 v26, v26, v31, vcc
store:
  v_mov_b32_e32 v27, 0
  image_store v[24:27], v[2:3], s[12:19] dmask:0xf dim:SQ_RSRC_IMG_2D
  s_bitcmp0_b32 s21, 1
  s_cbranch_scc1 done
  // The store above still reads its descriptor from s[12:19]: wait for it before those registers are loaded
  // again (the wait the compiler puts in the same place for this GPU).
  s_waitcnt_depctr depctr_vm_vsrc(0)
  s_load_dwordx8 s[12:19], s[0:1], 0x60 glc dlc
  s_mov_b32 s26, s22
  s_mov_b32 s22, s25
  s_mov_b32 s25, s26
  s_mov_b32 s26, s23
  s_mov_b32 s23, s24
  s_mov_b32 s24, s26
  s_andn2_b32 s21, s21, 2
  s_waitcnt lgkmcnt(0)
  s_branch again
done:
  s_endpgm

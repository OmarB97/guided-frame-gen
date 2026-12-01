/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#include <stddef.h>
#include <stdio.h>
#define MD_FLEX_IMAGE 1
#define MD_LAYOUT_ONLY 1
#include "entry.c"
void md_hook(void) {}
#define FIELD(name) printf(#name "=%zu\n",offsetof(MdState,name))
#define PROFILE_FIELD(name) printf("profile_" #name "=%zu\n",offsetof(MdState,profile)+offsetof(MdProfile,name))
int main(void)
{
    printf("size=%zu\n",sizeof(MdState));
    printf("profile_bytes=%zu\n",sizeof(MdProfile));
    printf("code_bytes=%zu\n",sizeof(((MdState *)0)->code));
    printf("header_bytes=%zu\n",sizeof(((MdState *)0)->header));
    printf("packet_bytes=%zu\n",sizeof(((MdState *)0)->packet_a));
    FIELD(phase);FIELD(status);FIELD(rate_owned);FIELD(rate_prev_one);
    FIELD(next_index);FIELD(last_index);FIELD(flip_failed);FIELD(group_limit_reached);FIELD(since_flip);
    FIELD(setup_runs);FIELD(reg_handle);FIELD(register_rc);FIELD(unregister_rc);
    FIELD(rate_stock);FIELD(rate_stock_valid);
    FIELD(stub_max_ticks);FIELD(stub_500us_ticks);FIELD(stub_over_500us);
    FIELD(other_handle_frames);FIELD(output_read_failures);FIELD(rate_restores);
    FIELD(rate_log_word);FIELD(output_read_reason);FIELD(rate_log_started);
    FIELD(rate_log_valid);FIELD(rate_log_next);FIELD(rate_log);
    FIELD(held_raw);FIELD(held_image);
    FIELD(frames_seen);FIELD(flipped);FIELD(groups_done);FIELD(skipped_guard);
    FIELD(skipped_descriptors);FIELD(skipped_size);FIELD(skipped_cadence);
    FIELD(skipped_rate);FIELD(skipped_dcb);FIELD(api);FIELD(setup);
    FIELD(image_b);FIELD(image_c);FIELD(image_extra);FIELD(diag);
    FIELD(scatter_a);FIELD(scatter_b);FIELD(scatter_c);FIELD(scatter_extra);
    FIELD(entries);FIELD(attr);FIELD(header);FIELD(code);
    FIELD(header_detail);FIELD(code_detail_a);FIELD(code_detail_b);
    FIELD(crc_coeff_full);FIELD(crc_coeff_bottom);
    FIELD(shader_detail);FIELD(shader_detail_rc);
    FIELD(packet_a);FIELD(packet_b);FIELD(packet_c);FIELD(packet_extra);
    FIELD(pre);FIELD(post);
    FIELD(build_id);FIELD(profile);
    PROFILE_FIELD(magic);PROFILE_FIELD(size);PROFILE_FIELD(flags);
    PROFILE_FIELD(out_w);PROFILE_FIELD(out_h);PROFILE_FIELD(image_bytes);
    PROFILE_FIELD(video_format);PROFILE_FIELD(video_tiling);PROFILE_FIELD(out_desc);
    PROFILE_FIELD(in_w);PROFILE_FIELD(in_h);PROFILE_FIELD(in_d1_mask);
    PROFILE_FIELD(in_d1_value);PROFILE_FIELD(in_d2_value);
    PROFILE_FIELD(grid_w);PROFILE_FIELD(grid_h);PROFILE_FIELD(scale_x);
    PROFILE_FIELD(scale_y);PROFILE_FIELD(cadence_us);
    PROFILE_FIELD(rate_game);PROFILE_FIELD(rate_run);PROFILE_FIELD(format_byte);
    PROFILE_FIELD(screen_count);PROFILE_FIELD(mode_w);PROFILE_FIELD(mode_h);
    PROFILE_FIELD(header_static);PROFILE_FIELD(lead);
    PROFILE_FIELD(bits_per_pixel);PROFILE_FIELD(reserved);
    PROFILE_FIELD(data_count);PROFILE_FIELD(mode_count);
    PROFILE_FIELD(mode_period);PROFILE_FIELD(group_limit);
    PROFILE_FIELD(mode_words);PROFILE_FIELD(mode_table_reserved);
    PROFILE_FIELD(crc32);
    printf("setup_image_va=%zu\n",offsetof(MdState,setup)+offsetof(MdSetup,image));
    printf("setup_image_raw_va=%zu\n",offsetof(MdState,setup)+offsetof(MdSetup,image)+offsetof(MdPool,raw_va));
    printf("setup_cleanup_failed=%zu\n",offsetof(MdState,setup)+offsetof(MdSetup,cleanup_failed));
    printf("setup_raw_rc=%zu\n",offsetof(MdState,setup)+offsetof(MdSetup,raw_rc));
    printf("setup_failing_call=%zu\n",offsetof(MdState,setup)+offsetof(MdSetup,failing_call));
    printf("image_b_va=%zu\n",offsetof(MdState,image_b)+offsetof(MdPool,va));
    printf("image_b_raw_va=%zu\n",offsetof(MdState,image_b)+offsetof(MdPool,raw_va));
    printf("image_c_va=%zu\n",offsetof(MdState,image_c)+offsetof(MdPool,va));
    printf("image_c_raw_va=%zu\n",offsetof(MdState,image_c)+offsetof(MdPool,raw_va));
    printf("held_raw_c=%zu\n",offsetof(MdState,held_raw)+2*sizeof(uint64_t));
    printf("held_image_c=%zu\n",offsetof(MdState,held_image)+2*sizeof(uint64_t));
    printf("entries_c=%zu\n",offsetof(MdState,entries)+2*sizeof(MdVideoBuffer));
    printf("header_detail_a=%zu\n",offsetof(MdState,header_detail));
    printf("header_detail_b=%zu\n",offsetof(MdState,header_detail)+MD_HEADER_SIZE);
    printf("shader_detail_a=%zu\n",offsetof(MdState,shader_detail));
    printf("shader_detail_b=%zu\n",offsetof(MdState,shader_detail)+sizeof(void *));
    printf("shader_detail_rc_a=%zu\n",offsetof(MdState,shader_detail_rc));
    printf("shader_detail_rc_b=%zu\n",offsetof(MdState,shader_detail_rc)+sizeof(int32_t));
    printf("scatter_a_raw_va=%zu\n",offsetof(MdState,scatter_a)+offsetof(MdScatter,raw_va));
    printf("scatter_a_image_va=%zu\n",offsetof(MdState,scatter_a)+offsetof(MdScatter,image_va));
    printf("scatter_a_query_start=%zu\n",offsetof(MdState,scatter_a)+offsetof(MdScatter,before_start));
    printf("scatter_a_query_end=%zu\n",offsetof(MdState,scatter_a)+offsetof(MdScatter,before_end));
    printf("scatter_a_query_rc=%zu\n",offsetof(MdState,scatter_a)+offsetof(MdScatter,before_query_rc));
    printf("scatter_a_query_prot=%zu\n",offsetof(MdState,scatter_a)+offsetof(MdScatter,original_prot));
    printf("scatter_a_query_flags=%zu\n",offsetof(MdState,scatter_a)+offsetof(MdScatter,original_flags));
    printf("scatter_a_verified=%zu\n",offsetof(MdState,scatter_a)+offsetof(MdScatter,verified));
    printf("scatter_a_free_called=%zu\n",offsetof(MdState,scatter_a)+offsetof(MdScatter,free_called));
    printf("scatter_b_raw_va=%zu\n",offsetof(MdState,scatter_b)+offsetof(MdScatter,raw_va));
    printf("scatter_b_image_va=%zu\n",offsetof(MdState,scatter_b)+offsetof(MdScatter,image_va));
    printf("scatter_b_query_start=%zu\n",offsetof(MdState,scatter_b)+offsetof(MdScatter,before_start));
    printf("scatter_b_query_end=%zu\n",offsetof(MdState,scatter_b)+offsetof(MdScatter,before_end));
    printf("scatter_b_query_rc=%zu\n",offsetof(MdState,scatter_b)+offsetof(MdScatter,before_query_rc));
    printf("scatter_b_query_prot=%zu\n",offsetof(MdState,scatter_b)+offsetof(MdScatter,original_prot));
    printf("scatter_b_query_flags=%zu\n",offsetof(MdState,scatter_b)+offsetof(MdScatter,original_flags));
    printf("scatter_b_verified=%zu\n",offsetof(MdState,scatter_b)+offsetof(MdScatter,verified));
    printf("scatter_b_free_called=%zu\n",offsetof(MdState,scatter_b)+offsetof(MdScatter,free_called));
    printf("scatter_c_raw_va=%zu\n",offsetof(MdState,scatter_c)+offsetof(MdScatter,raw_va));
    printf("scatter_c_image_va=%zu\n",offsetof(MdState,scatter_c)+offsetof(MdScatter,image_va));
    printf("scatter_c_query_start=%zu\n",offsetof(MdState,scatter_c)+offsetof(MdScatter,before_start));
    printf("scatter_c_query_end=%zu\n",offsetof(MdState,scatter_c)+offsetof(MdScatter,before_end));
    printf("scatter_c_query_rc=%zu\n",offsetof(MdState,scatter_c)+offsetof(MdScatter,before_query_rc));
    printf("scatter_c_query_prot=%zu\n",offsetof(MdState,scatter_c)+offsetof(MdScatter,original_prot));
    printf("scatter_c_query_flags=%zu\n",offsetof(MdState,scatter_c)+offsetof(MdScatter,original_flags));
    printf("scatter_c_verified=%zu\n",offsetof(MdState,scatter_c)+offsetof(MdScatter,verified));
    printf("scatter_c_free_called=%zu\n",offsetof(MdState,scatter_c)+offsetof(MdScatter,free_called));
}

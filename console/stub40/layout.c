/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
#define M40_HOST 1
#include "entry.c"
#include <stdio.h>
#define FIELD(n) printf(#n "=%zu\n",offsetof(MdState,n))
#define PROFILE(n) printf("profile_" #n "=%zu\n",offsetof(MdState,profile)+offsetof(MdProfile,n))
int main(void){
 printf("size=%zu\ndynamic_size=%zu\nprofile_bytes=%zu\n",sizeof(MdState),sizeof(M40Dynamic),sizeof(MdProfile));
 FIELD(magic);FIELD(build_id);FIELD(meta_crc);FIELD(programs);FIELD(packet);FIELD(pre);FIELD(post);FIELD(blob);FIELD(profile);
 /* The pool records are in the runtime block: offsets from the block's start. */
 printf("probe_runtime=%zu\nruntime_table=%zu\nruntime_base_image=%zu\nruntime_diag=%zu\nruntime_images=%zu\n",
        offsetof(MdState,d.runtime),offsetof(M40Runtime,setup.table.va),offsetof(M40Runtime,setup.image.va),
        offsetof(M40Runtime,diag),offsetof(M40Runtime,images));
 printf("runtime_bytes=%zu\n",sizeof(M40Runtime));
#define WORK(n) printf(#n "=%zu\n",offsetof(MdState,d.n))
 WORK(phase);WORK(status);WORK(rate_stock);WORK(frames);WORK(groups);WORK(flips);WORK(dispatches);WORK(descriptor_skips);WORK(mode_skips);
 WORK(game_owned);WORK(slow_groups);WORK(slow_trips);WORK(slow_hold);WORK(slow_clear);WORK(group_ticks);
 /* a pointer: the packets are in the code pool */
 printf("runtime_packets_pointer=%zu\nruntime_stop=%zu\n",offsetof(M40Runtime,packets),offsetof(M40Runtime,stop));
 WORK(flip_index);WORK(pieces_flips);WORK(pieces_refused);WORK(pieces_reason);WORK(pieces_source);
 WORK(queue_gc);WORK(queue_pending);WORK(queue_last);WORK(queue_max);WORK(refused_gc);WORK(refused_pending);WORK(refused_run);WORK(queue_fail);
 WORK(refusals);WORK(brake_waits);WORK(brake_skips);WORK(room_skips);WORK(queue_rc);WORK(switch_frame);WORK(switch_on);
 WORK(max_gc);WORK(max_pending);WORK(pre_gc);WORK(pre_pending);WORK(queue_hist);WORK(room_run);printf("tables=%d\n",M40_TABLES);
 printf("pieces_level=%d\npieces_pictures=%d\npieces_first_index=%d\nruntime_header=%zu\n",M40_PIECES,M40_PIECE_BANKS,2+2*M40_BANKS,offsetof(M40Runtime,header));
 FIELD(weights);
 PROFILE(magic);PROFILE(size);PROFILE(flags);PROFILE(out_w);PROFILE(out_h);PROFILE(image_bytes);PROFILE(video_format);PROFILE(video_tiling);PROFILE(out_desc);
 PROFILE(in_w);PROFILE(in_h);PROFILE(in_d1_mask);PROFILE(in_d1_value);PROFILE(in_d2_value);PROFILE(grid_w);PROFILE(grid_h);
 PROFILE(scale_x);PROFILE(scale_y);PROFILE(cadence_us);PROFILE(rate_game);PROFILE(rate_run);PROFILE(format_byte);PROFILE(screen_count);
 PROFILE(mode_w);PROFILE(mode_h);PROFILE(header_static);PROFILE(lead);PROFILE(bits_per_pixel);PROFILE(reserved);PROFILE(data_count);
 PROFILE(mode_count);PROFILE(mode_period);PROFILE(group_limit);PROFILE(mode_words);PROFILE(mode_table_reserved);PROFILE(crc32);
 return 0;
}

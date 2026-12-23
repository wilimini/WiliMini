#ifndef ME_AVC_HW_H
#define ME_AVC_HW_H

#include "me_types.h"

/*
 * Emit Allegrex ME AVC register access instructions:
 *   avc_rd reg -> 0x68e20000 | reg  (reads into $v0)
 *   avc_wr reg -> 0xb0e20000 | reg  (writes from $v0)
 *   avc_wr0 reg -> 0xb0e00000 | reg (writes $zero)
 */
#define AVC_RD(reg) ({ \
    register u32 _v __asm__("$2"); \
    __asm__ volatile(".word %1" : "=r"(_v) : "i"(0x68e20000u | ((reg) & 0xffffu)) : "memory"); \
    _v; \
})

#define AVC_WR(reg, val) do { \
    register u32 _v __asm__("$2") = (u32)(val); \
    __asm__ volatile(".word %1" :: "r"(_v), "i"(0xb0e20000u | ((reg) & 0xffffu)) : "memory"); \
} while (0)

#define AVC_WR0(reg) do { \
    __asm__ volatile(".word %0" :: "i"(0xb0e00000u | ((reg) & 0xffffu)) : "memory"); \
} while (0)

typedef struct AvcPicBufs {
    u32 y_even;
    u32 c_even;
    u32 y_odd;
    u32 c_odd;
} AvcPicBufs;

typedef struct AvcDpbSizeOut {
    u32 total_bytes;
    u32 split_flag;
} AvcDpbSizeOut;

typedef struct AvcEdramPoolEntry {
    u32 id;
    u32 base_units;
    u32 step_units;
    u32 num_slots;
    u32 flags;
} AvcEdramPoolEntry;

typedef struct AvcSps {
    u8  profile_idc;
    u8  constraint_set0_flag;
    u8  constraint_set1_flag;
    u8  constraint_set2_flag;
    u8  reserved_zero_5bits;
    u8  level_idc;
    u8  seq_parameter_set_id;
    u8  log2_max_frame_num_minus4;
    u8  pic_order_cnt_type;
    u8  log2_max_pic_order_cnt_lsb_minus4;
    u8  delta_pic_order_always_zero_flag;
    u8  num_ref_frames_in_pic_order_cnt_cycle;
    s32 offset_for_non_ref_pic;
    s32 offset_for_top_to_bottom_field;
    s32 offset_for_ref_frame[256];
    u32 pic_width_in_mbs_minus1;
    u32 pic_height_in_map_units_minus1;
    u8  frame_mbs_only_flag;
    u8  mb_adaptive_frame_field_flag;
    u8  direct_8x8_inference_flag;
    u8  frame_cropping_flag;
    u32 frame_crop_left_offset;
    u32 frame_crop_right_offset;
    u32 frame_crop_top_offset;
    u32 frame_crop_bottom_offset;
    u8  num_ref_frames;
    u8  gaps_in_frame_num_value_allowed_flag;
    u8  vui_parameters_present_flag;
    u8  pad433;
    u8  vui_defaults[8];
} AvcSps;

#endif /* ME_AVC_HW_H */

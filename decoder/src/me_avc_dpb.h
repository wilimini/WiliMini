#ifndef PSP_ME_AVC_DPB_H
#define PSP_ME_AVC_DPB_H

#include <stdint.h>

/* Mode 1 (2 MiB EDRAM, 1 MiB/bank): reserve the last 64 KiB of bank 0 for
 * scratch and bank 1 for the ME stack.
 * Mode 5 (4 MiB EDRAM, 2 MiB/bank, PSP-2000+): reserve the last 128 KiB of
 * bank 0 for scratch (64 KiB) + ME stack (64 KiB, $sp = 0x80200000).
 * The first 8 KiB of each bank hold line buffers. */
#define AVC_BANK_STRIDE_MODE1 0x100000u
#define AVC_BANK_STRIDE_MODE5 0x200000u
#define AVC_BANK_STRIDE       AVC_BANK_STRIDE_MODE1
#define AVC_DPB_START         0x002000u
#define AVC_DPB_END           (AVC_BANK_STRIDE_MODE1 - 0x10000u)
#define AVC_DPB_END_MODE5     (AVC_BANK_STRIDE_MODE5 - 0x20000u)

typedef struct {
    unsigned slots;
    int full_chroma;
    uint32_t y_half;
    uint32_t c_half;
} MeAvcDpbLayout;

/* Dimensions are validated by the frame pipeline. Each bank holds every
 * other MB column. Round each row parity independently to 512 bytes per
 * bank (verified bit-exact on PSP-3000 hardware). */
static inline MeAvcDpbLayout me_avc_dpb_layout_for(unsigned mb_w, unsigned mb_h,
                                                   uint32_t dpb_end)
{
    const uint32_t bands = (mb_w + 1u) / 2u;
    const uint32_t y_half = (bands * mb_h * 128u + 511u) & ~511u;
    const uint32_t c_half = (bands * mb_h * 64u + 511u) & ~511u;
    MeAvcDpbLayout layout = {0, 0, y_half, c_half};
    if (!y_half || dpb_end <= AVC_DPB_START) return layout;
    const uint32_t usable = dpb_end - AVC_DPB_START;

    unsigned slots = usable / (2u * (y_half + c_half));
    if (slots >= 3) {
        layout.full_chroma = 1;
    } else {
        /* Luma-only fallback needs one shared dummy chroma slot. */
        if (2u * c_half >= usable) return layout;
        slots = (usable - 2u * c_half) / (2u * y_half);
        if (slots < 2) return layout;
    }
    layout.slots = slots > 8 ? 8 : slots;
    return layout;
}

static inline MeAvcDpbLayout me_avc_dpb_layout(unsigned mb_w, unsigned mb_h)
{
    return me_avc_dpb_layout_for(mb_w, mb_h, AVC_DPB_END);
}

#endif

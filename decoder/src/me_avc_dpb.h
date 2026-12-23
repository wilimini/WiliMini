#ifndef PSP_ME_AVC_DPB_H
#define PSP_ME_AVC_DPB_H

#include <stdint.h>

/* Mode 1: reserve the last 64 KiB of bank 0 for scratch and bank 1
 * for the ME stack. The first 8 KiB of each bank hold line buffers. */
#define AVC_BANK_STRIDE 0x100000u
#define AVC_DPB_START   0x002000u
#define AVC_DPB_END     (AVC_BANK_STRIDE - 0x10000u)

typedef struct {
    unsigned slots;
    int full_chroma;
    uint32_t y_half;
    uint32_t c_half;
} MeAvcDpbLayout;

/* Dimensions are validated by the frame pipeline. Each bank holds every
 * other MB column. Round each row parity independently to 512 bytes per
 * bank (firmware-derived, still needs bit-exact hardware validation). */
static inline MeAvcDpbLayout me_avc_dpb_layout(unsigned mb_w, unsigned mb_h)
{
    const uint32_t bands = (mb_w + 1u) / 2u;
    const uint32_t y_half = (bands * mb_h * 128u + 511u) & ~511u;
    const uint32_t c_half = (bands * mb_h * 64u + 511u) & ~511u;
    const uint32_t usable = AVC_DPB_END - AVC_DPB_START;
    MeAvcDpbLayout layout = {0, 0, y_half, c_half};
    if (!y_half) return layout;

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

#endif

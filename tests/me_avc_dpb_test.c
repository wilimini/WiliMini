#include <assert.h>
#include "../decoder/src/me_avc_dpb.h"

static unsigned end_offset(MeAvcDpbLayout l)
{
    return AVC_DPB_START + 2u * (l.slots * l.y_half +
           (l.full_chroma ? l.slots : 1u) * l.c_half);
}

int main(void)
{
    MeAvcDpbLayout l = me_avc_dpb_layout(54, 30);
    assert(l.slots == 3 && l.full_chroma);
    assert((l.y_half >> 3) == 0x32c0 && (l.c_half >> 3) == 0x1980);
    assert(end_offset(l) == 0xe6c00);
    l = me_avc_dpb_layout(40, 23);
    assert(l.slots == 5 && l.full_chroma);
    assert(me_avc_dpb_layout(30, 17).slots == 8);
    l = me_avc_dpb_layout(55, 31);
    assert(l.slots == 3 && !l.full_chroma);
    assert(me_avc_dpb_layout(80, 45).slots == 0);

    /* Mode 5 (4 MiB EDRAM, 2 MiB/bank, 128 KiB reserved at top of bank 0) */
    l = me_avc_dpb_layout_for(54, 30, AVC_DPB_END_MODE5);
    assert(l.slots == 6 && l.full_chroma);
    assert(end_offset(l) <= AVC_DPB_END_MODE5);
    l = me_avc_dpb_layout_for(40, 23, AVC_DPB_END_MODE5);
    assert(l.slots == 8 && l.full_chroma);
    assert(end_offset(l) <= AVC_DPB_END_MODE5);
    l = me_avc_dpb_layout_for(80, 45, AVC_DPB_END_MODE5);
    assert(l.slots == 3 && !l.full_chroma);
    assert(end_offset(l) <= AVC_DPB_END_MODE5);

    for (unsigned w = 1; w <= 64; ++w) {
        for (unsigned h = 1; w * h <= 1680; ++h) {
            l = me_avc_dpb_layout(w, h);
            assert(l.y_half >= ((w + 1) / 2) * h * 128);
            assert(l.c_half >= ((w + 1) / 2) * h * 64);
            assert(!(l.y_half % 512) && !(l.c_half % 512));
            if (!l.slots) continue;
            assert(l.slots <= 8 && l.slots >= (l.full_chroma ? 3u : 2u));
            assert(end_offset(l) <= 0xf0000);
        }
    }
    return 0;
}

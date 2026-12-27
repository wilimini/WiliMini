#pragma once
#include "psp_video.h"
#include <algorithm>
#include <cstdint>

namespace pspapp {

struct YuvViewportRect {
    int x;
    int y;
    int w;
    int h;
};

/* Computes the calibrated TV safe area inside (viewW x viewH) for independent
 * horizontal/vertical scale percentages in [80, 100], keeping dimensions even
 * for clean interlaced fields. */
inline YuvViewportRect computeTvSafeRect(int tvScaleX, int tvScaleY, int viewW = 720, int viewH = 480) {
    const int sx = std::clamp(tvScaleX, 80, 100);
    const int sy = std::clamp(tvScaleY, 80, 100);
    const int w = (sx >= 100) ? viewW : std::max(2, ((viewW * sx + 50) / 100) & ~1);
    const int h = (sy >= 100) ? viewH : std::max(2, ((viewH * sy + 50) / 100) & ~1);
    return {(viewW - w) / 2, (viewH - h) / 2, w, h};
}

/* Computes destination rectangle inside (viewW x viewH) preserving source
 * aspect ratio against the physical display aspect ratio (dispAspectW : dispAspectH).
 * On the built-in LCD (viewW=480, viewH=272, contentH=270, 480:270), 16:9 fills
 * 480x270 with 1px top/bottom bars. On anamorphic TV-out (720x480 stretched to
 * 16:9 or 4:3 by the TV), 16:9 fills 720x480 on a 16:9 TV with zero bars and
 * 4:3 pillarboxes to 540x480. */
inline YuvViewportRect computeYuvViewportRect(
    int srcW, int srcH,
    int viewW = 480, int viewH = 272,
    int contentH = 270,
    int dispAspectW = 480, int dispAspectH = 270) {
    int dstW = viewW;
    int dstH = contentH;
    const int64_t lhs = static_cast<int64_t>(srcW) * dispAspectH;
    const int64_t rhs = static_cast<int64_t>(srcH) * dispAspectW;
    if (lhs > rhs && srcW > 0 && dispAspectH > 0) {
        const int64_t denom = static_cast<int64_t>(srcW) * dispAspectH;
        dstH = static_cast<int>(std::max<int64_t>(
            2, (static_cast<int64_t>(contentH) * srcH * dispAspectW + denom / 2) / denom));
        dstH = std::min(dstH, viewH);
    } else if (lhs < rhs && srcH > 0 && dispAspectW > 0) {
        const int64_t denom = static_cast<int64_t>(srcH) * dispAspectW;
        dstW = static_cast<int>(std::max<int64_t>(
            2, (static_cast<int64_t>(viewW) * srcW * dispAspectH + denom / 2) / denom));
        dstW = std::min(dstW, viewW);
    }
    return {(viewW - dstW) / 2, (viewH - dstH) / 2, dstW, dstH};
}

/* Converts a YUV420P frame to RGBA8888 with the GE: each plane is a T8 texture
 * looked up through a CLUT (Y replaces; U and V add and subtract their
 * contributions in two passes each), drawn with bilinear scaling and
 * letterboxing into the current GU draw buffer. The planes are read from main
 * RAM, so no CPU colour conversion or RGB staging buffer is needed.
 * BT.709 limited-range coefficients, matching the former CPU converter. */
class GeYuvRenderer {
public:
    GeYuvRenderer();
    /* Call inside sceGuStart/sceGuFinish with a (viewW x viewH) viewport.
     * The planes must be in memory (not only in the CPU cache) and stay valid
     * until the GU list completes. */
    void draw(const PspVideoYuvFrame& frame,
              int viewW = 480, int viewH = 272,
              int contentH = 270,
              int dispAspectW = 480, int dispAspectH = 270,
              int tvScaleX = 100, int tvScaleY = 100) const;

private:
    alignas(16) unsigned int clut_[5][256]{};
    static void fill(int x, int y, int w, int h, unsigned color);
};
}

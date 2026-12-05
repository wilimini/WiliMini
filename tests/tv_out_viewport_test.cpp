#include "ge_yuv_renderer.hpp"
#include "wili_sys.h"
#include <cassert>

int main() {
    using pspapp::computeYuvViewportRect;

    // 1. Built-in PSP LCD (480x272, 270px content height, 16:9 pixels)
    {
        auto r169 = computeYuvViewportRect(640, 360, 480, 272, 270, 480, 270);
        assert(r169.x == 0 && r169.y == 1 && r169.w == 480 && r169.h == 270);

        auto r480p = computeYuvViewportRect(854, 480, 480, 272, 270, 480, 270);
        assert(r480p.x == 0 && r480p.y == 1 && r480p.w == 480 && r480p.h == 270);

        auto r43 = computeYuvViewportRect(640, 480, 480, 272, 270, 480, 270);
        assert(r43.x == 60 && r43.y == 1 && r43.w == 360 && r43.h == 270);
    }

    // 2. Native 720x480 TV-Out on 16:9 widescreen display (anamorphic 720x480 -> 16:9)
    {
        // 16:9 video fills 100% of 720x480 with zero black bars
        auto r169 = computeYuvViewportRect(640, 360, 720, 480, 480, 16, 9);
        assert(r169.x == 0 && r169.y == 0 && r169.w == 720 && r169.h == 480);

        auto r854 = computeYuvViewportRect(854, 480, 720, 480, 480, 16, 9);
        assert(r854.x == 0 && r854.y == 0 && r854.w == 720 && r854.h == 480);

        // 4:3 video pillarboxes to 540x480 (540/720 * 16:9 = 12:9 = 4:3)
        auto r43 = computeYuvViewportRect(640, 480, 720, 480, 480, 16, 9);
        assert(r43.x == 90 && r43.y == 0 && r43.w == 540 && r43.h == 480);

        // 21:9 cinema video (640x270) letterboxes to 720x360
        auto rWide = computeYuvViewportRect(640, 270, 720, 480, 480, 16, 9);
        assert(rWide.x == 0 && rWide.y == 60 && rWide.w == 720 && rWide.h == 360);

        // 9:16 vertical video (360x640) pillarboxes to 228x480
        auto rVert = computeYuvViewportRect(360, 640, 720, 480, 480, 16, 9);
        assert(rVert.x == 246 && rVert.y == 0 && rVert.w == 228 && rVert.h == 480);
    }

    // 3. Native 720x480 TV-Out on 4:3 CRT display (anamorphic 720x480 -> 4:3)
    {
        // 4:3 video fills 100% of 720x480 on a 4:3 CRT
        auto r43 = computeYuvViewportRect(640, 480, 720, 480, 480, 4, 3);
        assert(r43.x == 0 && r43.y == 0 && r43.w == 720 && r43.h == 480);

        // 16:9 video letterboxes to 720x360 (360/480 * 3 = 2.25; 4:2.25 = 16:9)
        auto r169 = computeYuvViewportRect(640, 360, 720, 480, 480, 4, 3);
        assert(r169.x == 0 && r169.y == 60 && r169.w == 720 && r169.h == 360);
    }

    // 4. Host fallback behavior of wili_sys TV helpers
    int muted = 1;
    assert(wiliSysGetVolume(&muted) == -1 && muted == 0);
    assert(wiliSysCheckTvCable() == WILI_TV_CABLE_NONE);
    assert(wiliSysSetTvOut(WILI_TV_OUT_COMPONENT_PROGRESSIVE) < 0);
    assert(wiliSysSetTvOut(WILI_TV_OUT_OFF) < 0);

    return 0;
}

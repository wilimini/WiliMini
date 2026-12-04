#include "wili_sys.h"

#ifdef __PSP__
#include <pspsdk.h>
#include <pspimpose_driver.h>
#endif

int wiliSysGetVolume(int *muted)
{
#ifdef __PSP__
    int k1 = pspSdkSetK1(0);
    int vol = sceImposeGetParam(PSP_IMPOSE_MAIN_VOLUME);
    if (muted) {
        int m = sceImposeGetParam(PSP_IMPOSE_MUTE);
        *muted = m > 0 ? 1 : 0;
    }
    pspSdkSetK1(k1);
    return vol;
#else
    if (muted) *muted = 0;
    return -1;
#endif
}

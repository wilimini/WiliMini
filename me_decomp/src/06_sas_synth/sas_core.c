#include "me_types.h"

extern void sas_fn_230f4(void *ctx, u32 flags);
extern void *sas_dispatch_21e3c(void *out, void *ctx);
extern void sas_flt_28380(void);
extern void sas_flt_2d7b8(void);
extern void sas_fn_25b5c(void *dst, u32 val, u32 size);
extern void sas_synth_mono(void);   /* @ 0x8832dba4 */
extern void sas_synth_stereo(void); /* @ 0x8832e980 */
extern u32  g_sas_default_const;    /* @ 0x00340000 */

// @target 0x8832440c 0x68 sas_init_defaults
u8 *sas_init_defaults(u8 *ctx)
{
    *(u32 *)(ctx + 0x40) = 2;
    *(u32 *)(ctx + 0x2c) = 9;
    *(u16 *)(ctx + 0x44) = 0x10;
    *(u32 *)(ctx + 0x8c) = g_sas_default_const;
    *(u32 *)(ctx + 0x90) = 0x40;
    *(u32 *)(ctx + 0x63f4) = 1;
    *(u32 *)(ctx + 0x04) = 1;
    return ctx;
}

// @target 0x883247a0 0x1c sas_wrap_voice_mix
void sas_wrap_voice_mix(void)
{
    sas_flt_28380();
}

// @target 0x88324810 0x1c sas_wrap_reverb_proc
void sas_wrap_reverb_proc(void)
{
    sas_flt_2d7b8();
}

// @target 0x883248ac 0x34 sas_select_synth_fn
u32 sas_select_synth_fn(u8 *ctx)
{
    void (*fn)(void) = (*(s32 *)(ctx + 0x84) == 1) ? sas_synth_mono : sas_synth_stereo;
    *(void (**)(void))(ctx + 0xa618) = fn;
    return 0;
}

#include <pspkernel.h>
#include <pspsdk.h>
#include <psputilsforkernel.h>
#include <me-core-mapper/hw-registers.h>
#include <custom_core_runtime.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

PSP_MODULE_INFO("AvcMcVerify", 0x1000, 1, 0);
PSP_MAIN_THREAD_ATTR(0);

extern int sceSysconCtrlAvcPower(int power);

#define AVC_RD(reg, dst) do { \
    register uint32_t _v __asm__("$2"); \
    __asm__ volatile(".word %1\n\t" : "=r"(_v) : "i"(0x68e20000u | ((reg) & 0xffffu)) : "memory"); \
    (dst) = _v; \
} while (0)

#define AVC_WR(reg, val) do { \
    register uint32_t _v __asm__("$2") = (uint32_t)(val); \
    __asm__ volatile(".word %0\n\t" : : "i"(0xb0e20000u | ((reg) & 0xffffu)), "r"(_v) : "memory"); \
} while (0)

static void me_delay(unsigned n) {
    for (volatile unsigned i = 0; i < n; ++i) __asm__ volatile("nop");
}

typedef struct {
    uint32_t mb_w, mb_h, mv_reg;
    uint32_t first_off, last_off, total_bytes;
    uint8_t  out_mb0[16];
    uint8_t  out_mb0_r1[16];
    uint8_t  out_mid[16];
} VerifyCase;

typedef struct __attribute__((aligned(64))) {
    volatile uint32_t op;       /* 0=verify 5 MVs, 1=bench 480x272 x50, 2=bench 640x360 x50, 3=bench copy 345KB x50 */
    volatile uint32_t done;
    volatile uint32_t ok_frames;
    volatile VerifyCase vc[5];
} VerifyJob;

static VerifyJob g_job __attribute__((aligned(64)));
static uint8_t g_main_buf[64 * 1024] __attribute__((aligned(64)));

static void avc_hw_init(uint32_t mb_w, uint32_t mb_h) {
    AVC_WR(0x0000, 1); me_delay(200); AVC_WR(0x0000, 0); me_delay(300);
    AVC_WR(0x0403, 0x0400); AVC_WR(0x0404, 0x1000);
    AVC_WR(0x0405, 0x6400); AVC_WR(0x0406, 0x0800);
    AVC_WR(0x0413, 0x0000); AVC_WR(0x0414, 0x0100);
    AVC_WR(0x0415, 0x0200); AVC_WR(0x0416, 0x0300);
    AVC_WR(0x0417, 0x3400); AVC_WR(0x0418, 0x4400);
    AVC_WR(0x0419, 0x7400); AVC_WR(0x041a, 0x7c00);
    AVC_WR(0x0430, 0); AVC_WR(0x0431, 0); AVC_WR(0x0432, 0); AVC_WR(0x0433, 0);
    AVC_WR(0x0434, 0); AVC_WR(0x0436, 0); AVC_WR(0x0437, 0); AVC_WR(0x0438, 0);
    AVC_WR(0x0400, (mb_h << 8) | mb_w);
    AVC_WR(0x0401, mb_w << 16);
    AVC_WR(0x0402, 1);
    AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0xffffffffu);
    AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0xffffffffu);
    AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0);
    AVC_WR(0x0550, 0xffffffffu); AVC_WR(0x0551, 0);
    for (int i = 0; i < 4; ++i) { AVC_WR(0x0550, 0); AVC_WR(0x0551, 0); }
    AVC_WR(0x0501, 2); AVC_WR(0x0500, 0);
}

static uint32_t run_frame_mv(uint32_t mb_w, uint32_t mb_h, uint32_t mv_val) {
    avc_hw_init(mb_w, mb_h);
    uint32_t nmb = mb_w * mb_h;
    for (uint32_t mb = 0; mb < nmb; ++mb) {
        uint32_t x = mb % mb_w, y = mb / mb_w;
        uint32_t st = 0, n = 0;
        for (n = 0; n < 8192; ++n) { AVC_RD(0x0400, st); if (st & 1u) break; }
        if (n == 8192) return 0;
        uint32_t fl = (y == 0 ? 0x11u : 0) | (y == mb_h - 1 ? 0x22u : 0) | (x == 0 ? 4u : 0) | (x == mb_w - 1 ? 8u : 0);
        AVC_WR(0x0433, 0x00500514u);
        AVC_WR(0x0480, 5);
        AVC_WR(0x0430, (fl << 16) | (y << 8) | x);
        AVC_WR(0x0432, 0); AVC_WR(0x0434, 0);
        AVC_WR(0x0436, 0); AVC_WR(0x0437, 0);
        /* Write MVs per MB (just like Sony's inter path) */
        AVC_WR(0x043f, 3);
        AVC_WR(0x0440, 0); AVC_WR(0x0441, 0x55);
        AVC_WR(0x0442, mv_val); AVC_WR(0x0443, mv_val);
        AVC_WR(0x0444, mv_val); AVC_WR(0x0445, mv_val);
        AVC_WR(0x0446, mv_val); AVC_WR(0x0447, mv_val);
        AVC_WR(0x0448, mv_val); AVC_WR(0x0449, mv_val);
        AVC_WR(0x044a, 0x0101); AVC_WR(0x044b, 0x0101); AVC_WR(0x044c, 0x0101);
        AVC_WR(0x0450, 0); AVC_WR(0x0451, 0);
        AVC_WR(0x0452, mv_val); AVC_WR(0x0453, mv_val); AVC_WR(0x0454, mv_val); AVC_WR(0x0455, mv_val);
        AVC_WR(0x0456, mv_val); AVC_WR(0x0457, mv_val); AVC_WR(0x0458, mv_val); AVC_WR(0x0459, mv_val);
        AVC_WR(0x045a, 0x0101); AVC_WR(0x045b, 0x0101); AVC_WR(0x045c, 0x0101);
        AVC_WR(0x0460, 0); AVC_WR(0x0461, 0);
        AVC_WR(0x0462, mv_val); AVC_WR(0x0463, mv_val); AVC_WR(0x0464, mv_val); AVC_WR(0x0465, mv_val);
        AVC_WR(0x0466, mv_val); AVC_WR(0x0467, mv_val); AVC_WR(0x0468, mv_val); AVC_WR(0x0469, mv_val);
        AVC_WR(0x046a, 0x0101); AVC_WR(0x046b, 0x0101); AVC_WR(0x046c, 0x0101);
        AVC_WR(0x0470, 0); AVC_WR(0x0471, 0);
        AVC_WR(0x0472, mv_val); AVC_WR(0x0473, mv_val); AVC_WR(0x0474, mv_val); AVC_WR(0x0475, mv_val);
        AVC_WR(0x0476, mv_val); AVC_WR(0x0477, mv_val); AVC_WR(0x0478, mv_val); AVC_WR(0x0479, mv_val);
        AVC_WR(0x047a, 0x0101); AVC_WR(0x047b, 0x0101); AVC_WR(0x047c, 0x0101);
        AVC_WR(0x0431, 0);
        AVC_WR(0x0481, 0);
        AVC_WR(0x04ff, 1);
    }
    uint32_t target = ((mb_h - 1u) << 8) | (mb_w - 1u), v2 = 0;
    for (uint32_t pw = 0; pw < 50000; ++pw) { AVC_RD(0x0002, v2); if (v2 == target) break; }
    return (v2 == target) ? 1u : 0u;
}

static void do_verify(VerifyJob *job) {
    volatile uint8_t *ed8 = (volatile uint8_t *)0xa0000000u;
    volatile uint32_t *ed32 = (volatile uint32_t *)0xa0000000u;
    /* Fill entire Ref Slot 0 (0x04000..0x24000, both banks!) with quadratic pattern per 16-byte row
     * Assuming 16-byte-wide columns or linear 480-byte stride: fill by (offset % 16) and (offset / 16)!
     * Wait: fill by simple f(x) = 20 + ((x&15)*(x&15))/2 + ((offset>>4)&7)*5 so we see BOTH X and Y shifts! */
    for (uint32_t i = 0; i < 0x20000u; ++i) {
        uint32_t lx = i & 15u;
        uint32_t ly = (i >> 4) & 7u;
        uint32_t v = 20u + ((lx * lx) >> 1) + ly * 7u;
        if (v > 240u) v = 240u;
        ed8[0x04000u + i] = (uint8_t)v;
    }
    const uint32_t mvs[5] = { 0x00000000u, 0x00000004u, 0x00040000u, 0x00000002u, 0x00030001u };
    for (int k = 0; k < 5; ++k) {
        for (uint32_t a = 0x34000u; a < 0x54000u; a += 4) ed32[a >> 2] = 0xAAAAAAAAu;
        __asm__ volatile("sync" ::: "memory");
        run_frame_mv(30, 17, mvs[k]);
        uint32_t first = 0xffffffffu, last = 0, cnt = 0;
        for (uint32_t i = 0; i < 0x20000u; ++i) {
            if (ed8[0x34000u + i] != 0xAAu) {
                if (first == 0xffffffffu) first = i;
                last = i;
                ++cnt;
            }
        }
        job->vc[k].mb_w = 30; job->vc[k].mb_h = 17; job->vc[k].mv_reg = mvs[k];
        job->vc[k].first_off = first; job->vc[k].last_off = last; job->vc[k].total_bytes = cnt;
        uint32_t base = (first == 0xffffffffu) ? 0u : first;
        for (int j = 0; j < 16; ++j) {
            job->vc[k].out_mb0[j]    = ed8[0x34000u + base + j];
            job->vc[k].out_mb0_r1[j] = ed8[0x34000u + base + 16u + j];
            job->vc[k].out_mid[j]    = ed8[0x34000u + base + 256u + j];
        }
    }
}

static int __attribute__((noinline)) me_worker(int op, void *arg) {
    (void)op;
    VerifyJob *job = (VerifyJob *)customCoreUncachedAddress((uintptr_t)arg);
    uint32_t old50 = hw(0xbc100050), old54 = hw(0xbc100054), old5c = hw(0xbc10005c);
    uint32_t oldbc30 = hw(0xbc000030), oldbc34 = hw(0xbc000034), oldbc38 = hw(0xbc000038);
    uint32_t oldbc40 = hw(0xbc000040), oldbc44 = hw(0xbc000044);
    uint32_t old00 = hw(0xbcc00000), old20 = hw(0xbcc00020);
    uint32_t old70 = hw(0xbcc00070), old30 = hw(0xbcc00030), old40 = hw(0xbcc00040);

    hw(0xbc000030) = 0x0300u; hw(0xbc000034) = 0x3f00u; hw(0xbc000038) = 0u;
    hw(0xbc000040) = 0u; hw(0xbc000044) = oldbc44 & ~0x3fu;
    hw(0xbcc00010) = 1;
    for (volatile int i = 0; i < 10000 && (hw(0xbcc00010) & 1); ++i) __asm__ volatile("nop");
    hw(0xbcc00020) = 0x1388u; hw(0xbcc00070) = 1; hw(0xbcc00030) = 8; hw(0xbcc00040) = 2;
    hw(0xbc10005c) = (old5c & ~3u) | 2u;
    hw(0xbc100050) = old50 | 0x90u;
    hw(0xbc100054) = old54 | 0x02u;
    __asm__ volatile("sync" ::: "memory");
    me_delay(500);

    uint32_t ok = 0;
    if (job->op == 0) {
        do_verify(job);
        ok = 5;
    } else if (job->op == 1) {
        for (int f = 0; f < 50; ++f) ok += run_frame_mv(30, 17, 0x00030001u);
    } else if (job->op == 2) {
        for (int f = 0; f < 50; ++f) ok += run_frame_mv(40, 23, 0x00030001u);
    } else if (job->op == 3) {
        volatile uint32_t *src = (volatile uint32_t *)0x80034000u;
        volatile uint32_t *dst = (volatile uint32_t *)(((uintptr_t)g_main_buf & 0x1fffffffu) | 0xa0000000u);
        for (int f = 0; f < 50; ++f) {
            for (int blk = 0; blk < 6; ++blk) { /* 6 * 64KB = 384KB (> 345.6KB) */
                for (uint32_t i = 0; i < (65536u / 4u); i += 4) {
                    uint32_t a = src[i], b = src[i+1], c = src[i+2], d = src[i+3];
                    dst[i] = a; dst[i+1] = b; dst[i+2] = c; dst[i+3] = d;
                }
            }
            ++ok;
        }
    }
    job->ok_frames = ok;

    AVC_WR(0x0000, 1); me_delay(200);
    hw(0xbc10005c) = old5c; hw(0xbc100054) = old54; hw(0xbc100050) = old50;
    hw(0xbcc00070) = old70; hw(0xbcc00030) = old30; hw(0xbcc00040) = old40;
    hw(0xbcc00020) = old20; hw(0xbcc00000) = old00;
    hw(0xbc000030) = oldbc30; hw(0xbc000034) = oldbc34; hw(0xbc000038) = oldbc38;
    hw(0xbc000040) = oldbc40; hw(0xbc000044) = oldbc44;
    __asm__ volatile("sync" ::: "memory");
    job->done = 1;
    return 0;
}

static int wait_state(unsigned state) {
    unsigned begin = sceKernelGetSystemTimeLow();
    while (customCoreStatus().state != state) {
        if (sceKernelGetSystemTimeLow() - begin > 1000000) return -2;
        sceKernelDelayThread(100);
    }
    return 0;
}

static uint32_t submit_and_time(uint32_t op, uint32_t *ok_out) {
    g_job.op = op; g_job.done = 0; g_job.ok_frames = 0;
    sceKernelDcacheWritebackInvalidateRange(&g_job, sizeof(g_job));
    uint32_t t0 = sceKernelGetSystemTimeLow();
    customCoreSubmit((MeJob *)&g_job);
    while (customCoreStatus().command != CORE_IDLE) {
        if (sceKernelGetSystemTimeLow() - t0 > 3000000) break;
        sceKernelDelayThread(50);
    }
    uint32_t dt = sceKernelGetSystemTimeLow() - t0;
    sceKernelDcacheInvalidateRange(&g_job, sizeof(g_job));
    *ok_out = g_job.ok_frames;
    return dt;
}

static int main_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    static char buf[4096];
    int len = 0;
    memset(&g_job, 0, sizeof(g_job));

    int pwr = sceSysconCtrlAvcPower(1);
    int intr = sceKernelCpuSuspendIntr();
    hw(0xbc100070) |= 0x04u; __asm__ volatile("sync" ::: "memory");
    hw(0xbc10004c) &= ~0x20u; __asm__ volatile("sync" ::: "memory");
    sceKernelCpuResumeIntr(intr);
    sceKernelDelayThread(1000);
    sceKernelDcacheWritebackInvalidateAll();

    CustomCoreBoot boot;
    int ret = customCoreStart((uint32_t)(uintptr_t)me_worker, &boot);
    int w_ready = (ret == 0) ? wait_state(CORE_READY) : -99;
    uint32_t t_v = 0, t_480 = 0, t_640 = 0, t_cp = 0;
    uint32_t ok_v = 0, ok_480 = 0, ok_640 = 0, ok_cp = 0;
    if (ret == 0 && w_ready == 0) {
        t_v   = submit_and_time(0, &ok_v);
        t_480 = submit_and_time(1, &ok_480);
        t_640 = submit_and_time(2, &ok_640);
        t_cp  = submit_and_time(3, &ok_cp);
        customCoreStop();
        wait_state(CORE_STOPPED);
        customCoreRestore();
    } else if (ret == 0) {
        customCoreRestore();
    }

    intr = sceKernelCpuSuspendIntr();
    hw(0xbc10004c) |= 0x20u; __asm__ volatile("sync" ::: "memory");
    hw(0xbc100070) &= ~0x04u; __asm__ volatile("sync" ::: "memory");
    sceKernelCpuResumeIntr(intr);
    sceSysconCtrlAvcPower(0);

    len += snprintf(buf + len, sizeof(buf) - len,
        "pwr=%d start=%d ready=%d\n"
        "BENCH 480x272 (50f qpel): %lu us total => %lu us/frame (ok=%lu/50)\n"
        "BENCH 640x360 (50f qpel): %lu us total => %lu us/frame (ok=%lu/50)\n"
        "BENCH copy 345KB (50x):   %lu us total => %lu us/frame (ok=%lu/50)\n",
        pwr, ret, w_ready,
        (unsigned long)t_480, (unsigned long)(t_480 / 50u), (unsigned long)ok_480,
        (unsigned long)t_640, (unsigned long)(t_640 / 50u), (unsigned long)ok_640,
        (unsigned long)t_cp,  (unsigned long)(t_cp  / 50u), (unsigned long)ok_cp);
    for (int k = 0; k < 5; ++k) {
        volatile VerifyCase *v = &g_job.vc[k];
        len += snprintf(buf + len, sizeof(buf) - len,
            "v%d mv=%08lx first=%05lx last=%05lx bytes=%lu\n"
            "  r0 : %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x\n"
            "  r1 : %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x\n",
            k, (unsigned long)v->mv_reg, (unsigned long)v->first_off, (unsigned long)v->last_off,
            (unsigned long)v->total_bytes,
            v->out_mb0[0], v->out_mb0[1], v->out_mb0[2], v->out_mb0[3],
            v->out_mb0[4], v->out_mb0[5], v->out_mb0[6], v->out_mb0[7],
            v->out_mb0[8], v->out_mb0[9], v->out_mb0[10], v->out_mb0[11],
            v->out_mb0[12], v->out_mb0[13], v->out_mb0[14], v->out_mb0[15],
            v->out_mb0_r1[0], v->out_mb0_r1[1], v->out_mb0_r1[2], v->out_mb0_r1[3],
            v->out_mb0_r1[4], v->out_mb0_r1[5], v->out_mb0_r1[6], v->out_mb0_r1[7],
            v->out_mb0_r1[8], v->out_mb0_r1[9], v->out_mb0_r1[10], v->out_mb0_r1[11],
            v->out_mb0_r1[12], v->out_mb0_r1[13], v->out_mb0_r1[14], v->out_mb0_r1[15]);
    }
    SceUID fd = sceIoOpen("host0:/build/avc-probe/verify_res.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd >= 0) { sceIoWrite(fd, buf, len); sceIoClose(fd); }
    sceKernelExitDeleteThread(0);
    return 0;
}

int module_start(SceSize args, void *argp) {
    (void)args; (void)argp;
    SceUID th = sceKernelCreateThread("avc_verify", main_thread, 0x18, 0x4000, 0, NULL);
    if (th >= 0) sceKernelStartThread(th, 0, NULL);
    return 0;
}
int module_stop(SceSize args, void *argp) { (void)args; (void)argp; return 0; }

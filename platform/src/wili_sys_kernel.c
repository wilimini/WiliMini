#include "wili_sys.h"

#ifdef __PSP__
#include <pspkernel.h>
#include <pspsdk.h>
#include <psploadcore.h>
#include <pspmodulemgr.h>
#include <pspsysmem_kernel.h>
#include <pspimpose_driver.h>
#include <string.h>

static int g_tv_out_active;
static int g_last_cable_raw = -999;
static char g_tv_trace_path[256];

typedef struct {
    char buf[256];
    int len;
} TvTraceBuf;

static void tb_str(TvTraceBuf *t, const char *s)
{
    if (!s) return;
    while (*s && t->len < (int)sizeof(t->buf) - 2)
        t->buf[t->len++] = *s++;
}

static void tb_int(TvTraceBuf *t, int v)
{
    char tmp[16];
    int i = 15;
    tmp[i] = '\0';
    unsigned int u = v < 0 ? (unsigned int)(-(long)v) : (unsigned int)v;
    do {
        tmp[--i] = (char)('0' + (u % 10u));
        u /= 10u;
    } while (u);
    if (v < 0) tmp[--i] = '-';
    tb_str(t, &tmp[i]);
}

static void tb_hex(TvTraceBuf *t, unsigned int v)
{
    static const char H[] = "0123456789ABCDEF";
    char tmp[11];
    tmp[0] = '0';
    tmp[1] = 'x';
    for (int i = 0; i < 8; ++i)
        tmp[2 + i] = H[(v >> (28 - i * 4)) & 0xFu];
    tmp[10] = '\0';
    tb_str(t, tmp);
}

static void tb_flush(TvTraceBuf *t)
{
    if (t->len < (int)sizeof(t->buf) - 1)
        t->buf[t->len++] = '\n';
    t->buf[t->len] = '\0';
    Kprintf("%s", t->buf);
    if (g_tv_trace_path[0] != '\0') {
        SceUID fd = sceIoOpen(g_tv_trace_path,
                              PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
        if (fd >= 0) {
            sceIoWrite(fd, t->buf, t->len);
            sceIoClose(fd);
        }
    }
}

static void tv_trace_step(const char *step, int a, int b)
{
    TvTraceBuf t;
    t.len = 0;
    tb_str(&t, "[KTV] ");
    tb_str(&t, step);
    tb_str(&t, " a=");
    tb_int(&t, a);
    tb_str(&t, " b=");
    tb_int(&t, b);
    tb_flush(&t);
}

static int tv_out_model_supported(int model)
{
    /* 1: 02g (PSP-2000), 2: 03g (PSP-3000), 3: 04g, 4: 05g (PSP Go),
     * 6: 07g, 8: 09g. Excludes 0 (01g PSP-1000) and 10 (11g PSP Street). */
    return model == 1 || model == 2 || model == 3 ||
           model == 4 || model == 6 || model == 8;
}

static void *find_export_in_module(SceModule *mod, const char *libname,
                                   const unsigned int *nids, int nid_count)
{
    if (!mod || !mod->ent_top || mod->ent_size == 0) return NULL;
    unsigned int off = 0;
    while (off + sizeof(SceLibraryEntryTable) <= mod->ent_size) {
        const SceLibraryEntryTable *entry =
            (const SceLibraryEntryTable *)((const char *)mod->ent_top + off);
        if (entry->len == 0) break;
        if (entry->libname && strcmp(entry->libname, libname) == 0 &&
            entry->entrytable && entry->stubcount > 0) {
            const unsigned int *vars = (const unsigned int *)entry->entrytable;
            const int total = (int)entry->stubcount + (int)entry->vstubcount;
            for (int n = 0; n < nid_count; ++n) {
                for (int c = 0; c < (int)entry->stubcount; ++c) {
                    if (vars[c] == nids[n])
                        return (void *)(uintptr_t)vars[c + total];
                }
            }
        }
        off += (unsigned int)entry->len * 4u;
    }
    return NULL;
}

/* Dynamically resolves a kernel library export without adding static PRX stub
 * imports (which would prevent loading on PSP-1000 / PSP Street where dve.prx
 * does not exist). Tries both 6.60/6.61 randomized NIDs and legacy NIDs. */
static void *find_kernel_export(const char *hint_modname, const char *libname,
                                const unsigned int *nids, int nid_count)
{
    if (hint_modname) {
        SceModule *mod = sceKernelFindModuleByName(hint_modname);
        void *fn = find_export_in_module(mod, libname, nids, nid_count);
        if (fn) return fn;
    }
    SceUID ids[512];
    int count = 0;
    memset(ids, 0, sizeof(ids));
    if (sceKernelGetModuleIdList(ids, 128 * (int)sizeof(SceUID), &count) >= 0) {
        if (count > 128) count = 128;
        for (int i = 0; i < count; ++i) {
            void *fn = find_export_in_module(sceKernelFindModuleByUID(ids[i]),
                                             libname, nids, nid_count);
            if (fn) return fn;
        }
    }
    /* Fallback: walk the kernel SceModule linked list from SysMem if needed. */
    SceModule *cur = sceKernelFindModuleByName("sceSystemMemoryManager");
    for (int guard = 0; cur && guard < 256; cur = cur->next, ++guard) {
        void *fn = find_export_in_module(cur, libname, nids, nid_count);
        if (fn) return fn;
    }
    return NULL;
}

static int load_start_kernel_prx(const char *path)
{
    SceUID mod = sceKernelLoadModule(path, 0, NULL);
    if (mod < 0) return mod;
    int status = 0;
    int rc = sceKernelStartModule(mod, 0, NULL, &status, NULL);
    return rc < 0 ? rc : mod;
}

static int dve_set_video_out(int u, int mode, int width, int height,
                             int x, int y, int z)
{
    static const unsigned int nids_deb2f80c[] = {0x48005974u, 0xDEB2F80Cu};
    static const unsigned int nids_impose_vo[] = {0x28B97035u, 0x116DDED6u};
    static const unsigned int nids_93828323[] = {0x77832653u, 0x93828323u};
    static const unsigned int nids_0b85524c[] = {0xED631526u, 0x0B85524Cu};
    static const unsigned int nids_a265b504[] = {0x253B69B6u, 0xA265B504u};

    int (*fn_dve1)(int) = (int (*)(int))find_kernel_export(
        "sceDisplay_Service", "sceDve_driver", nids_deb2f80c, 2);
    int (*fn_impose)(int, int, int) = (int (*)(int, int, int))find_kernel_export(
        "sceImpose_Driver", "sceImpose_driver", nids_impose_vo, 2);
    int (*fn_dve3)(int) = (int (*)(int))find_kernel_export(
        "sceDisplay_Service", "sceDve_driver", nids_93828323, 2);
    int (*fn_dve4)(int) = (int (*)(int))find_kernel_export(
        "sceDisplay_Service", "sceDve_driver", nids_0b85524c, 2);
    int (*fn_dve5)(int, int, int) = (int (*)(int, int, int))find_kernel_export(
        "sceDisplay_Service", "sceDve_driver", nids_a265b504, 2);

    {
        TvTraceBuf t;
        t.len = 0;
        tb_str(&t, "[KTV] dve_resolve d1="); tb_hex(&t, (unsigned int)(uintptr_t)fn_dve1);
        tb_str(&t, " imp="); tb_hex(&t, (unsigned int)(uintptr_t)fn_impose);
        tb_str(&t, " d3="); tb_hex(&t, (unsigned int)(uintptr_t)fn_dve3);
        tb_str(&t, " d4="); tb_hex(&t, (unsigned int)(uintptr_t)fn_dve4);
        tb_str(&t, " d5="); tb_hex(&t, (unsigned int)(uintptr_t)fn_dve5);
        tb_flush(&t);
    }

    if (!fn_dve1 || !fn_impose || !fn_dve3 || !fn_dve4 || !fn_dve5)
        return -10;

    tv_trace_step("call_dve1", u, 0);
    int r1 = fn_dve1(u);
    tv_trace_step("ret_dve1", r1, 0);
    if (r1 < 0) return -1;

    {
        TvTraceBuf t;
        t.len = 0;
        tb_str(&t, "[KTV] call_impose mode="); tb_hex(&t, (unsigned int)mode);
        tb_str(&t, " w="); tb_int(&t, width);
        tb_str(&t, " h="); tb_int(&t, height);
        tb_flush(&t);
    }
    int r2 = fn_impose(mode, width, height);
    tv_trace_step("ret_impose", r2, 0);
    if (r2 < 0) return -2;

    tv_trace_step("call_dve3", 0, 0);
    int r3 = fn_dve3(0);
    tv_trace_step("ret_dve3", r3, 0);
    if (r3 < 0) return -3;

    tv_trace_step("call_dve4", 1, 0);
    int r4 = fn_dve4(1);
    tv_trace_step("ret_dve4", r4, 0);
    if (r4 < 0) return -4;

    {
        TvTraceBuf t;
        t.len = 0;
        tb_str(&t, "[KTV] call_dve5 x="); tb_int(&t, x);
        tb_str(&t, " y="); tb_int(&t, y);
        tb_str(&t, " z="); tb_int(&t, z);
        tb_flush(&t);
    }
    int res = fn_dve5(x, y, z);
    tv_trace_step("ret_dve5", res, 0);
    if (res < 0) return -5;
    return res;
}
#endif

void wiliSysSetTvTracePath(const char *path)
{
#ifdef __PSP__
    int k1 = pspSdkSetK1(0);
    if (!path || path[0] == '\0') {
        g_tv_trace_path[0] = '\0';
    } else {
        size_t n = strlen(path);
        if (n >= sizeof(g_tv_trace_path)) n = sizeof(g_tv_trace_path) - 1;
        memcpy(g_tv_trace_path, path, n);
        g_tv_trace_path[n] = '\0';
    }
    pspSdkSetK1(k1);
#else
    (void)path;
#endif
}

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

int wiliSysCheckTvCable(void)
{
#ifdef __PSP__
    int k1 = pspSdkSetK1(0);
    int model = sceKernelGetModel();
    if (!tv_out_model_supported(model)) {
        pspSdkSetK1(k1);
        return WILI_TV_CABLE_NONE;
    }
    static const unsigned int nids_cable[] = {
        0xB2BEADB8u, /* 6.60 / 6.61 sceHprmGetCableType */
        0xC1777D84u, /* 3.71 - 6.39 sceHprmGetCableType */
        0x1528D408u  /* 3.52 / 3.60 sceHprmGetCableType */
    };
    int (*fn_cable)(void) = (int (*)(void))find_kernel_export(
        "sceHP_Remote_Driver", "sceHprm_driver", nids_cable, 3);
    int cable = WILI_TV_CABLE_NONE;
    if (fn_cable) {
        int intr = sceKernelCpuSuspendIntr();
        int raw = fn_cable();
        sceKernelCpuResumeIntrWithSync(intr);
        if (raw == 1) cable = WILI_TV_CABLE_COMPOSITE;
        else if (raw == 2) cable = WILI_TV_CABLE_COMPONENT;
        if (raw != g_last_cable_raw) {
            g_last_cable_raw = raw;
            TvTraceBuf t;
            t.len = 0;
            tb_str(&t, "[KTV] cable_change model="); tb_int(&t, model);
            tb_str(&t, " fn="); tb_hex(&t, (unsigned int)(uintptr_t)fn_cable);
            tb_str(&t, " raw="); tb_int(&t, raw);
            tb_str(&t, " cable="); tb_int(&t, cable);
            tb_flush(&t);
        }
    }
    pspSdkSetK1(k1);
    return cable;
#else
    return WILI_TV_CABLE_NONE;
#endif
}

int wiliSysSetTvOut(int tv_mode)
{
#ifdef __PSP__
    int k1 = pspSdkSetK1(0);
    int model = sceKernelGetModel();
    tv_trace_step("set_enter", tv_mode, model);
    if (!tv_out_model_supported(model)) {
        tv_trace_step("set_unsupported_model", model, -20);
        pspSdkSetK1(k1);
        return -20;
    }
    if (tv_mode == WILI_TV_OUT_OFF) {
        int rc = 0;
        if (g_tv_out_active) {
            rc = dve_set_video_out(0, 0, 480, 272, 1, 15, 0);
            g_tv_out_active = 0;
        }
        tv_trace_step("set_off_exit", rc, 0);
        pspSdkSetK1(k1);
        return rc;
    }
    if (tv_mode != WILI_TV_OUT_COMPOSITE_INTERLACED &&
        tv_mode != WILI_TV_OUT_COMPONENT_PROGRESSIVE &&
        tv_mode != WILI_TV_OUT_COMPONENT_INTERLACED) {
        tv_trace_step("set_bad_mode", tv_mode, -21);
        pspSdkSetK1(k1);
        return -21;
    }

    /* Unlock 4 MiB EDRAM on Slim/3000/Go so two 768x480x4 pages fit in VRAM. */
    static const unsigned int nids_edram[] = {0xD8633888u, 0x5BAA5439u};
    int (*fn_edram_set_size)(int) = (int (*)(int))find_kernel_export(
        "sceGE_Manager", "sceGe_driver", nids_edram, 2);
    static const unsigned int nids_edram_get[] = {0x1F6752ADu};
    unsigned int (*fn_edram_get_size)(void) = (unsigned int (*)(void))find_kernel_export(
        "sceGE_Manager", "sceGe_user", nids_edram_get, 1);
    {
        TvTraceBuf t;
        t.len = 0;
        tb_str(&t, "[KTV] edram set_fn="); tb_hex(&t, (unsigned int)(uintptr_t)fn_edram_set_size);
        tb_str(&t, " get_fn="); tb_hex(&t, (unsigned int)(uintptr_t)fn_edram_get_size);
        if (fn_edram_get_size) {
            tb_str(&t, " before="); tb_hex(&t, fn_edram_get_size());
        }
        tb_flush(&t);
    }
    if (fn_edram_set_size) {
        int erc = fn_edram_set_size(0x400000);
        TvTraceBuf t;
        t.len = 0;
        tb_str(&t, "[KTV] edram_set_4mb rc="); tb_hex(&t, (unsigned int)erc);
        tb_str(&t, " ("); tb_int(&t, erc); tb_str(&t, ")");
        if (fn_edram_get_size) {
            tb_str(&t, " after="); tb_hex(&t, fn_edram_get_size());
        }
        tb_flush(&t);
    }

    static const unsigned int nids_dve_probe[] = {0x48005974u, 0xDEB2F80Cu};
    void *dve_probe = find_kernel_export("sceDisplay_Service", "sceDve_driver", nids_dve_probe, 2);
    {
        TvTraceBuf t;
        t.len = 0;
        tb_str(&t, "[KTV] dve_probe="); tb_hex(&t, (unsigned int)(uintptr_t)dve_probe);
        tb_flush(&t);
    }
    if (!dve_probe) {
        if (model == 4) {
            tv_trace_step("load_dve_05g", model, 0);
            int lrc = load_start_kernel_prx("flash0:/kd/dve_05g.prx");
            tv_trace_step("ret_load_dve_05g", lrc, 0);
        }
        if (!find_kernel_export("sceDisplay_Service", "sceDve_driver", nids_dve_probe, 2)) {
            tv_trace_step("load_dve_prx", model, 0);
            int lrc = load_start_kernel_prx("flash0:/kd/dve.prx");
            tv_trace_step("ret_load_dve_prx", lrc, 0);
        }
    }

    int rc;
    if (tv_mode == WILI_TV_OUT_COMPOSITE_INTERLACED)
        rc = dve_set_video_out(2, 0x1d1, 720, 503, 1, 15, 0);
    else if (tv_mode == WILI_TV_OUT_COMPONENT_INTERLACED)
        rc = dve_set_video_out(0, 0x1d1, 720, 503, 1, 15, 0);
    else
        rc = dve_set_video_out(0, 0x1d2, 720, 480, 1, 15, 0);
    if (rc >= 0)
        g_tv_out_active = 1;
    tv_trace_step("set_exit", tv_mode, rc);
    pspSdkSetK1(k1);
    return rc;
#else
    (void)tv_mode;
    return -1;
#endif
}

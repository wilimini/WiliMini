#ifndef WILI_UPDATE_SWAP_POSIX_H
#define WILI_UPDATE_SWAP_POSIX_H
/* newlib/POSIX binding for wili_update_swap.h. Used by the loader, the client
 * (commit) and host tests, so the same code path runs everywhere. */
#include "wili_update_swap.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifdef __PSP__
#include <pspiofilemgr.h>
#include <stdint.h>
#include <unistd.h>
#endif

static int wili_swap_px_exists(void *ctx, const char *p) {
    struct stat st; (void)ctx;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}
#ifdef __PSP__
static int wili_swap_psp_abs(const char *p, char *out, size_t cap) {
    if (!p || !p[0] || !out || cap == 0) return -1;
    const char *colon = strchr(p, ':');
    size_t n = 0;
    if (colon) {
        int r = snprintf(out, cap, "%s", p);
        if (r <= 0 || (size_t)r >= cap) return -1;
        n = (size_t)r;
    } else {
        char cwd[256];
        if (!getcwd(cwd, sizeof cwd)) return -1;
        while (p[0] == '.' && p[1] == '/') p += 2;
        size_t clen = strlen(cwd);
        int r = snprintf(out, cap, (clen && cwd[clen - 1] == '/') ? "%s%s" : "%s/%s", cwd, p);
        if (r <= 0 || (size_t)r >= cap) return -1;
        n = (size_t)r;
    }
    colon = strchr(out, ':');
    if (!colon || colon == out || colon[1] != '/') return -1;
    size_t min_len = (size_t)(colon - out) + 2;
    while (n > min_len && out[n - 1] == '/') out[--n] = '\0';
    return 0;
}
static int wili_swap_psp_copy_fallback(const char *from, const char *to) {
    char buf[16384];
    FILE *in = fopen(from, "rb");
    if (!in) return -1;
    FILE *out = fopen(to, "wb");
    if (!out) { fclose(in); return -1; }
    int ok = 1;
    size_t n;
    while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0) ok = fwrite(buf, 1, n, out) == n;
    if (ferror(in)) ok = 0;
    fclose(in);
    ok = fflush(out) == 0 && ok;
    if (fclose(out) != 0 || !ok) {
        sceIoRemove(to);
        return -1;
    }
    return 0;
}
static int wili_swap_px_rename(void *ctx, const char *a, const char *b) {
    char abs_a[320], abs_b[320], dev[16];
    (void)ctx;
    if (wili_swap_psp_abs(a, abs_a, sizeof abs_a) < 0 ||
        wili_swap_psp_abs(b, abs_b, sizeof abs_b) < 0) return -1;
    const char *ca = strchr(abs_a, ':'), *cb = strchr(abs_b, ':');
    size_t dlen = (size_t)(ca - abs_a) + 1;
    if (dlen != (size_t)(cb - abs_b) + 1 || dlen >= sizeof dev ||
        strncmp(abs_a, abs_b, dlen) != 0) return -1;
    memcpy(dev, abs_a, dlen);
    dev[dlen] = '\0';
    const char *sa = strrchr(abs_a, '/'), *sb = strrchr(abs_b, '/');
    if (sa && sb && (sa - abs_a) == (sb - abs_b) &&
        strncmp(abs_a, abs_b, (size_t)(sa - abs_a)) == 0) {
        return sceIoRename(abs_a, abs_b) < 0 ? -1 : 0;
    }
    if (strcmp(dev, "ms0:") == 0 || strcmp(dev, "ef0:") == 0) {
        /* PSP FAT driver cross-directory rename ioctl (as used by ARK-4). */
        uint32_t data[2];
        data[0] = (uint32_t)(uintptr_t)(ca + 1);
        data[1] = (uint32_t)(uintptr_t)(cb + 1);
        int rc = sceIoDevctl(dev, 0x02415830, data, sizeof data, NULL, 0);
        if (rc >= 0) return 0;
        if ((unsigned)rc == 0x80020325u) { /* SCE_KERNEL_ERROR_UNSUP on older PPSSPP */
            if (wili_swap_psp_copy_fallback(abs_a, abs_b) == 0 && sceIoRemove(abs_a) >= 0) return 0;
        }
        return -1;
    }
    return sceIoRename(abs_a, abs_b) < 0 ? -1 : 0;
}
#else
static int wili_swap_px_rename(void *ctx, const char *a, const char *b) { (void)ctx; return rename(a, b); }
#endif
static int wili_swap_px_remove(void *ctx, const char *p) {
    (void)ctx;
    if (remove(p) == 0 || errno == ENOENT) return 0;
    return -1;
}
static int wili_swap_px_read(void *ctx, const char *p, char *buf, size_t cap) {
    (void)ctx;
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, cap, f);
    int bad = ferror(f);
    fclose(f);
    return bad ? -1 : (int)n;
}
static int wili_swap_px_write(void *ctx, const char *p, const char *d, size_t n) {
    (void)ctx;
    FILE *f = fopen(p, "wb");
    if (!f) return -1;
    int ok = fwrite(d, 1, n, f) == n;
    ok = fflush(f) == 0 && ok;
    return (fclose(f) == 0 && ok) ? 0 : -1;
}
static int wili_swap_px_mkdir_one(const char *dir) {
    if (mkdir(dir, 0777) == 0 || errno == EEXIST) return 0;
    return -1;
}
static int wili_swap_px_mkdirs(void *ctx, const char *file_path) {
    (void)ctx;
    char tmp[320];
    size_t n = strlen(file_path);
    if (n >= sizeof tmp) return -1;
    memcpy(tmp, file_path, n + 1);
    char *slash = strrchr(tmp, '/');
    if (!slash || slash == tmp || slash[-1] == ':') return 0;
    /* Fast path: try creating/checking the immediate parent directory directly (1 syscall). */
    *slash = '\0';
    if (wili_swap_px_mkdir_one(tmp) == 0) return 0;
    *slash = '/';
    /* Slow path: create missing ancestor directories top-down. */
    for (size_t i = 1; i <= (size_t)(slash - tmp); ++i) {
        if (tmp[i] != '/') continue;
        if (tmp[i - 1] == ':') continue; /* "ms0:/" */
        tmp[i] = '\0';
        if (wili_swap_px_mkdir_one(tmp) < 0) return -1;
        tmp[i] = '/';
    }
    return 0;
}
static const wili_swap_fs wili_swap_posix_fs = {
    NULL, wili_swap_px_exists, wili_swap_px_rename, wili_swap_px_remove,
    wili_swap_px_read, wili_swap_px_write, wili_swap_px_mkdirs
};
#endif

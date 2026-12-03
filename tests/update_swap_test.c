/* Crash-injection test for the loader's update swap (issue #26). */
#include "wili_update_swap.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* wili_swap_run() takes its working buffers from the heap and frees them on return. A
 * simulated power loss longjmps over that free(), so the library is compiled into this
 * test with malloc/free routed through a tracker. guarded() releases what an abandoned
 * run left behind (a real power cut loses the heap, so a device leaks nothing) and
 * asserts that a run that returned normally freed everything: LeakSanitizer stays on
 * for real leaks instead of being suppressed. */
#define MAX_LIVE 8
static void *live_allocs[MAX_LIVE];
static int live_count;
static void *track_malloc(size_t n) {
    void *p = malloc(n);
    assert(p && live_count < MAX_LIVE);
    live_allocs[live_count++] = p;
    return p;
}
static void track_free(void *p) {
    for (int i = 0; p && i < live_count; ++i)
        if (live_allocs[i] == p) { live_allocs[i] = live_allocs[--live_count]; break; }
    free(p);
}
static void release_abandoned(void) {
    while (live_count) free(live_allocs[--live_count]);
}
#define malloc track_malloc
#define free track_free
#include "../platform/src/wili_update_swap.c"
#undef malloc
#undef free

#define MAXF 96
#define MAXD 64
typedef struct { char path[160]; char data[4096]; int used; } file_t;
static file_t fsx[MAXF];
static char dirs[MAXD][160];
static int ndirs;
static int ops, crash_at, crash_after; /* crash_at<0: never */
static jmp_buf boom;

static void record_dir(const char *d) {
    for (int i = 0; i < ndirs; ++i) if (!strcmp(dirs[i], d)) return;
    if (ndirs < MAXD) strcpy(dirs[ndirs++], d);
}
static void record_parents(const char *p) {
    char tmp[160];
    strcpy(tmp, p);
    for (char *s = tmp; *s; ++s) {
        if (*s != '/' || (s > tmp && s[-1] == ':')) continue;
        *s = 0;
        record_dir(tmp);
        *s = '/';
    }
}
static int has_parent(const char *p) {
    const char *slash = strrchr(p, '/');
    if (!slash) return 1;
    char par[160];
    size_t len = (size_t)(slash - p);
    memcpy(par, p, len); par[len] = 0;
    for (int i = 0; i < ndirs; ++i) if (!strcmp(dirs[i], par)) return 1;
    return 0;
}
static file_t *find(const char *p) { for (int i = 0; i < MAXF; ++i) if (fsx[i].used && !strcmp(fsx[i].path, p)) return &fsx[i]; return NULL; }
static file_t *make(const char *p) { file_t *f = find(p); if (f) return f; for (int i = 0; i < MAXF; ++i) if (!fsx[i].used) { fsx[i].used = 1; strcpy(fsx[i].path, p); fsx[i].data[0] = 0; return &fsx[i]; } abort(); }
static void put(const char *p, const char *d) { record_parents(p); strcpy(make(p)->data, d); }
/* Power loss: before or after the mutation, then jump out. */
#define MUTATE(body) do { if (ops++ == crash_at && !crash_after) longjmp(boom, 1); body; if (ops - 1 == crash_at && crash_after) longjmp(boom, 1); } while (0)

static int t_exists(void *c, const char *p) { (void)c; return find(p) != NULL; }
static int t_rename(void *c, const char *a, const char *b) {
    (void)c; file_t *f = find(a); if (!f) return -1; if (find(b)) return -1; if (!has_parent(b)) return -1;
    MUTATE(strcpy(f->path, b)); return 0;
}
static int t_remove(void *c, const char *p) { (void)c; MUTATE({ file_t *f = find(p); if (f) f->used = 0; }); return 0; }
static int t_read(void *c, const char *p, char *buf, size_t cap) { (void)c; file_t *f = find(p); if (!f) return -1; size_t n = strlen(f->data); if (n > cap) n = cap; memcpy(buf, f->data, n); return (int)n; }
static int t_write(void *c, const char *p, const char *d, size_t n) {
    (void)c; MUTATE({ file_t *f = make(p); memcpy(f->data, d, n); f->data[n] = 0; }); return 0;
}
static int t_mkdirs(void *c, const char *p) { (void)c; MUTATE(record_parents(p)); return 0; }
static const wili_swap_fs FS = {NULL, t_exists, t_rename, t_remove, t_read, t_write, t_mkdirs};
#define R "ms0:/G"

static void setup(void) {
    memset(fsx, 0, sizeof fsx);
    memset(dirs, 0, sizeof dirs);
    ndirs = 0;
    record_dir(R);
    put(R "/EBOOT.PBP", "old-eboot"); put(R "/a.prx", "old-a"); put(R "/data/x", "old-x"); put(R "/data/z", "old-z");
    put(R "/settings.json", "user");
    put(R "/backup/a.prx", "stale-bak"); put(R "/a.prx.bak", "stale-legacy-bak");
    put(R "/pending/EBOOT.PBP", "new-eboot"); put(R "/pending/a.prx", "new-a");
    put(R "/pending/data/y", "new-y"); put(R "/pending/data/z", "new-z");
    put(R "/pending/MANIFEST", "EBOOT.PBP\na.prx\ndata/y\ndata/z\n"); /* x is not in the new version's manifest */
}
static const char *get(const char *p) { file_t *f = find(p); return f ? f->data : NULL; }
static int same(const char *p, const char *v) { const char *g = get(p); return g && !strcmp(g, v); }

static void assert_old(void) {
    assert(same(R "/EBOOT.PBP", "old-eboot") && same(R "/a.prx", "old-a"));
    assert(same(R "/data/x", "old-x") && same(R "/data/z", "old-z"));
    assert(same(R "/settings.json", "user") && !find(R "/data/y"));
}
static void assert_new(void) {
    assert(same(R "/EBOOT.PBP", "new-eboot") && same(R "/a.prx", "new-a"));
    assert(same(R "/data/y", "new-y") && same(R "/data/z", "new-z"));
    assert(same(R "/data/x", "old-x") && same(R "/settings.json", "user"));
}
/* Runs fn until it finishes without a simulated power loss. */
static int guarded(int (*fn)(void)) {
    int crashed = 0;
    if (setjmp(boom)) { crashed = 1; crash_at = -1; release_abandoned(); return -100; }
    int r = fn(); (void)crashed;
    assert(live_count == 0); /* a run that returned normally must free its buffers */
    return r;
}
static int do_run(void) { return wili_swap_run(&FS, R); }
static int do_commit(void) { return wili_swap_commit(&FS, R); }

/* Scenario 1: update succeeds and the new client commits. Returns 1 if a crash was injected. */
static int scenario_success(int at, int after) {
    setup(); ops = 0; crash_at = at; crash_after = after;
    int crashed = 0, r;
    for (int guard = 0; guard < 8; ++guard) {
        r = guarded(do_run);
        if (r == -100) { crashed = 1; continue; }
        assert(r == WILI_SWAP_APPLIED);
        assert_new();
        break;
    }
    assert(r == WILI_SWAP_APPLIED);
    for (int guard = 0; guard < 8; ++guard) {
        r = guarded(do_commit);
        if (r == -100) { crashed = 1; continue; }
        assert(r == 0);
        break;
    }
    crash_at = -1;
    assert(do_run() == WILI_SWAP_NONE && !find(R "/pending/MANIFEST") && !find(R "/update.state"));
    assert_new();
    assert(same(R "/backup/a.prx", "old-a")); /* manual rollback copy kept; stale backup replaced */
    assert(same(R "/backup/data/z", "old-z"));
    assert(!find(R "/a.prx.bak")); /* legacy .bak cleaned up before swap */
    { const char* n = get(R "/update.notice"); assert(n && !strncmp(n, "applied\n", 8) && strstr(n, "installed 4 files")); }
    return crashed;
}
/* Scenario 2: client never commits; after the trial boots the old version returns. */
static int scenario_rollback(int at, int after) {
    setup(); ops = 0; crash_at = at; crash_after = after;
    int crashed = 0, applied = 0, r = 0;
    for (int guard = 0; guard < 20; ++guard) {
        r = guarded(do_run);
        if (r == -100) { crashed = 1; continue; }
        if (r == WILI_SWAP_APPLIED) { ++applied; assert_new(); continue; }
        break;
    }
    /* Power lost right after the final cleanup op: the next launch sees a finished rollback. */
    assert(r == WILI_SWAP_ROLLED_BACK || (crashed && r == WILI_SWAP_NONE));
    /* A power loss while counting a boot can swallow that boot, never add one. */
    assert(applied == WILI_SWAP_TRIAL_BOOTS || (crashed && applied == WILI_SWAP_TRIAL_BOOTS - 1));
    assert_old();
    assert(find(R "/update.failed") && !find(R "/pending/MANIFEST") && !find(R "/update.state"));
    { const char* n = get(R "/update.notice"); assert(n && !strncmp(n, "failed\n", 7) && strstr(n, "rolled back")); }
    crash_at = -1;
    assert(do_run() == WILI_SWAP_NONE); /* does not retry the same staging */
    assert_old();
    return crashed;
}

int main(void) {
    int points = 0;
    assert(wili_swap_path_ok("a/b.prx") && !wili_swap_path_ok("../x") && !wili_swap_path_ok("a/../b"));
    assert(!wili_swap_path_ok("/x") && !wili_swap_path_ok("a\\b") && !wili_swap_path_ok("c:x") && !wili_swap_path_ok(""));
    assert(!wili_swap_path_ok("settings.json") && !wili_swap_path_ok("a.bak") && !wili_swap_path_ok("update.state"));
    assert(!wili_swap_path_ok("pending") && !wili_swap_path_ok("pending/x") && !wili_swap_path_ok("backup") && !wili_swap_path_ok("backup/x"));
    assert(!wili_swap_path_ok("a//b") && !wili_swap_path_ok(".hidden"));

    setup(); crash_at = -1; assert(wili_swap_run(&FS, R) == WILI_SWAP_APPLIED); assert_new();
    assert(wili_swap_commit(&FS, R) == 0);

    for (int after = 0; after <= 1; ++after)
        for (int at = 0;; ++at) {
            int c = scenario_success(at, after);
            if (!c) break;
            ++points;
        }
    for (int after = 0; after <= 1; ++after)
        for (int at = 0;; ++at) {
            int c = scenario_rollback(at, after);
            if (!c) break;
            ++points;
        }
    /* Staged file missing: rollback to old without ever reaching the trial. */
    setup(); crash_at = -1; ops = 0; find(R "/pending/a.prx")->used = 0;
    assert(wili_swap_run(&FS, R) == WILI_SWAP_ROLLED_BACK); assert_old();
    /* Hostile manifest is discarded without touching live files. */
    setup(); put(R "/pending/MANIFEST", "../evil\n");
    assert(wili_swap_run(&FS, R) == WILI_SWAP_NONE); assert_old(); assert(!find(R "/pending/MANIFEST"));
    /* Commit outside an update is a no-op (including relative "." root). */
    setup(); find(R "/pending/MANIFEST")->used = 0; assert(wili_swap_commit(&FS, R) == 0);
    assert(wili_swap_commit(&FS, ".") == 0);
    printf("update swap: %d crash points passed\n", points);
    return 0;
}

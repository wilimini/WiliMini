#ifndef WILIMINI_STORAGE_PATHS_H
#define WILIMINI_STORAGE_PATHS_H

#include <stdio.h>
#include <string.h>

/* Check whether `root` holds a complete package so versions cannot mix across locations. */
static inline int wili_package_complete(const char *root, int (*file_exists)(const char *), int require_me) {
    static const char *const files[] = {
        "me_bridge.prx", "me_bridge_custom_core.prx",
        "wili_mini.prx", "wili_mini_1000.prx", "cacert.pem", "wqy.bmf"
    };
    if (!root || !root[0] || !file_exists) return 0;
    for (unsigned j = 0; j < sizeof(files) / sizeof(files[0]); ++j) {
        if (j < 2 && !require_me) continue;
        char path[320];
        const int n = snprintf(path, sizeof(path), "%s/%s", root, files[j]);
        if (n <= 0 || (size_t)n >= sizeof(path) || !file_exists(path)) return 0;
    }
    return 1;
}

/* Extract the parent directory from an absolute PSP path ("<dev>:/dir/file"). */
static inline int wili_dir_from_path(const char *file_path, char *out, size_t cap) {
    if (!file_path || !out || cap == 0) return 0;
    const char *colon = strchr(file_path, ':');
    if (!colon || colon == file_path || colon[1] != '/') return 0;
    const char *slash = strrchr(file_path, '/');
    if (!slash || slash <= colon + 1) return 0;
    const size_t len = (size_t)(slash - file_path);
    if (len >= cap) return 0;
    memcpy(out, file_path, len);
    out[len] = '\0';
    return 1;
}

/* Resolve the package directory from argv[1] (explicit override), argv[0] (XMB / Game Categories /
 * ARK launcher), or standard PSPLink fallback directories when launching bootstrap.prx from build/. */
static inline const char *wili_resolve_package_root(int argc, char **argv,
                                                    int (*file_exists)(const char *),
                                                    int require_me,
                                                    char *out, size_t cap) {
    static const char *const psplink_fallbacks[] = {
        "ms0:/PSP/GAME/WiliMini",
        "ef0:/PSP/GAME/WiliMini",
        "host0:/dist/PSP/GAME/WiliMini"
    };
    if (!file_exists || !out || cap == 0) return NULL;
    if (argc > 1 && argv && argv[1] && argv[1][0]) {
        const size_t raw_len = strlen(argv[1]);
        if (raw_len < cap) {
            memcpy(out, argv[1], raw_len + 1);
            const char *colon = strchr(out, ':');
            if (colon && colon > out && colon[1] == '/') {
                size_t len = raw_len;
                while (len > (size_t)(colon - out) + 2 && out[len - 1] == '/') out[--len] = '\0';
                if (wili_package_complete(out, file_exists, require_me)) return out;
            }
        }
    }
    if (argc > 0 && argv && argv[0] &&
        wili_dir_from_path(argv[0], out, cap) &&
        wili_package_complete(out, file_exists, require_me)) {
        return out;
    }
    for (unsigned i = 0; i < sizeof(psplink_fallbacks) / sizeof(psplink_fallbacks[0]); ++i) {
        const size_t len = strlen(psplink_fallbacks[i]);
        if (len < cap && wili_package_complete(psplink_fallbacks[i], file_exists, require_me)) {
            memcpy(out, psplink_fallbacks[i], len + 1);
            return out;
        }
    }
    out[0] = '\0';
    return NULL;
}

/* The loader passes the absolute client PRX path as argv[0]. Extract both the package
 * directory and the storage device prefix ("ms0:", "ef0:", "host0:"). */
static inline int wili_client_root(const char *argv0,
                                   char *root_out, size_t root_cap,
                                   char *dev_out, size_t dev_cap) {
    if (!argv0 || !root_out || root_cap == 0 || !dev_out || dev_cap == 0) return 0;
    if (!wili_dir_from_path(argv0, root_out, root_cap)) return 0;
    const char *tail = argv0 + strlen(root_out);
    if (strcmp(tail, "/wili_mini.prx") != 0 && strcmp(tail, "/wili_mini_1000.prx") != 0) {
        root_out[0] = '\0';
        return 0;
    }
    const char *colon = strchr(root_out, ':');
    const size_t dev_len = (size_t)(colon - root_out) + 1;
    if (dev_len >= dev_cap) {
        root_out[0] = '\0';
        return 0;
    }
    memcpy(dev_out, root_out, dev_len);
    dev_out[dev_len] = '\0';
    return 1;
}

#endif

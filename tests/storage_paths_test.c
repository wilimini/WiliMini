#include "../client/storage_paths.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *active_roots[4];

static int fake_exists(const char *path) {
    for (size_t i = 0; i < sizeof(active_roots) / sizeof(active_roots[0]); ++i) {
        if (!active_roots[i]) continue;
        const size_t len = strlen(active_roots[i]);
        if (strncmp(path, active_roots[i], len) == 0 && path[len] == '/') return 1;
    }
    return 0;
}

int main(void) {
    char root[256];
    char dev[16];

    /* 1. Standard and Game Categories / renamed folders via argv[0]. */
    memset(active_roots, 0, sizeof(active_roots));
    active_roots[0] = "ms0:/PSP/GAME/CAT_Network/WiliMini";
    char *cat_argv[] = {"ms0:/PSP/GAME/CAT_Network/WiliMini/EBOOT.PBP"};
    assert(wili_resolve_package_root(1, cat_argv, fake_exists, 1, root, sizeof(root)) == root);
    assert(strcmp(root, "ms0:/PSP/GAME/CAT_Network/WiliMini") == 0);

    memset(active_roots, 0, sizeof(active_roots));
    active_roots[0] = "ef0:/PSP/GAME/CAT_Apps/MyBili";
    char *ef_argv[] = {"ef0:/PSP/GAME/CAT_Apps/MyBili/EBOOT.PBP"};
    assert(wili_resolve_package_root(1, ef_argv, fake_exists, 1, root, sizeof(root)) == root);
    assert(strcmp(root, "ef0:/PSP/GAME/CAT_Apps/MyBili") == 0);

    /* 2. PSPLink explicit argv[1] overrides argv[0] and strips trailing slash. */
    memset(active_roots, 0, sizeof(active_roots));
    active_roots[0] = "ms0:/PSP/GAME/WiliMini";
    active_roots[1] = "ms0:/PSP/GAME/CAT_Test/WiliMini";
    char *override_argv[] = {
        "host0:/build/client/loader/bootstrap.prx",
        "ms0:/PSP/GAME/CAT_Test/WiliMini/"
    };
    assert(wili_resolve_package_root(2, override_argv, fake_exists, 1, root, sizeof(root)) == root);
    assert(strcmp(root, "ms0:/PSP/GAME/CAT_Test/WiliMini") == 0);

    /* 3. PSPLink bootstrap.prx with no args falls back to standard roots when build/loader is incomplete. */
    char *psplink_argv[] = {"host0:/build/client/loader/bootstrap.prx"};
    assert(wili_resolve_package_root(1, psplink_argv, fake_exists, 1, root, sizeof(root)) == root);
    assert(strcmp(root, "ms0:/PSP/GAME/WiliMini") == 0);

    /* 4. Incomplete package returns NULL. */
    memset(active_roots, 0, sizeof(active_roots));
    assert(wili_resolve_package_root(1, cat_argv, fake_exists, 1, root, sizeof(root)) == NULL);

    /* 5. Client root + device extraction and validation. */
    assert(wili_client_root("ms0:/PSP/GAME/CAT_Network/WiliMini/wili_mini.prx",
                            root, sizeof(root), dev, sizeof(dev)) == 1);
    assert(strcmp(root, "ms0:/PSP/GAME/CAT_Network/WiliMini") == 0);
    assert(strcmp(dev, "ms0:") == 0);

    assert(wili_client_root("ef0:/PSP/GAME/CAT_Apps/MyBili/wili_mini_1000.prx",
                            root, sizeof(root), dev, sizeof(dev)) == 1);
    assert(strcmp(root, "ef0:/PSP/GAME/CAT_Apps/MyBili") == 0);
    assert(strcmp(dev, "ef0:") == 0);

    assert(wili_client_root("host0:/dist/PSP/GAME/WiliMini/wili_mini.prx",
                            root, sizeof(root), dev, sizeof(dev)) == 1);
    assert(strcmp(root, "host0:/dist/PSP/GAME/WiliMini") == 0);
    assert(strcmp(dev, "host0:") == 0);

    assert(wili_client_root(NULL, root, sizeof(root), dev, sizeof(dev)) == 0);
    assert(wili_client_root("PSP/GAME/WiliMini/wili_mini.prx", root, sizeof(root), dev, sizeof(dev)) == 0);
    assert(wili_client_root("ms0:/wili_mini.prx", root, sizeof(root), dev, sizeof(dev)) == 0);
    assert(wili_client_root("ms0:/PSP/GAME/WiliMini/other.prx", root, sizeof(root), dev, sizeof(dev)) == 0);

    puts("storage_paths: PASS");
    return 0;
}

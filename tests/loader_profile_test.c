#include "psp_device.h"
#include <assert.h>
#include <stdio.h>

static int use(PspDeviceInfo device) { return psp_device_use_extended_client(device); }

int main(void) {
    const unsigned mib = 1024u * 1024;
    // A Fat must never select the larger client, even with a misleading free count.
    assert(!use((PspDeviceInfo){0, 55 * mib, 55 * mib}));
    assert(!use((PspDeviceInfo){0, 24 * mib, 24 * mib}));
    assert(!use((PspDeviceInfo){-1, 55 * mib, 55 * mib}));
    assert(use((PspDeviceInfo){1, 55 * mib, 55 * mib}));
    assert(use((PspDeviceInfo){2, 55 * mib, 55 * mib}));
    // PSPLink or firmware can launch a Slim without enabling extended RAM.
    assert(!use((PspDeviceInfo){1, 24 * mib, 24 * mib}));
    assert(!use((PspDeviceInfo){2, 32 * mib - 1, 26 * mib}));
    assert(!use((PspDeviceInfo){2, 44 * mib, 26 * mib - 1}));
    // Fragmented 52 MiB layouts (e.g. GAME plugins) stay on the extended client.
    assert(use((PspDeviceInfo){3, 44 * mib, 28 * mib}));
    assert(use((PspDeviceInfo){2, 32 * mib, 26 * mib}));
    puts("Loader model and available-memory selection: passed");
}

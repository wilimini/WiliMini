#pragma once

// Also used by host checks, which default to the PSP-1000 profile.
#ifndef BILI_CLIENT_HEAP_KB
#define BILI_CLIENT_HEAP_KB (12 * 1024)
#endif
// When BILI_CLIENT_HEAP_KB < 0, PSPSDK allocates (max_free - threshold) for the heap.
#ifndef BILI_CLIENT_HEAP_THRESHOLD_KB
#define BILI_CLIENT_HEAP_THRESHOLD_KB 0
#endif
// Decoded frames queued for presentation unless Settings choose otherwise.
#ifndef BILI_DEFAULT_BUFFER_FRAMES
#define BILI_DEFAULT_BUFFER_FRAMES 2
#endif
// Extended runtime features (PGC multi-criteria filter/modules, playback speed).
// Disabled on the PSP-1000 profile to preserve its 12 MiB heap headroom while
// keeping UI themes (including Material Design 2) available on all models.
#ifndef BILI_EXTENDED_FEATURES
#define BILI_EXTENDED_FEATURES 1
#endif

namespace pspapp {
int defaultPlaybackBufferFrames();
int maxPlaybackQuality();
}

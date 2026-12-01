#include "memory_budget.hpp"

#ifndef BILI_MAX_PLAYBACK_QUALITY
#define BILI_MAX_PLAYBACK_QUALITY 16
#endif

namespace pspapp {
int defaultPlaybackBufferFrames() { return BILI_DEFAULT_BUFFER_FRAMES; }
int maxPlaybackQuality() { return BILI_MAX_PLAYBACK_QUALITY; }
}

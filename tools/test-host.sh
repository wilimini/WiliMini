#!/bin/sh
# Runs every host-side check (no PSP toolchain or emulator needed).
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root"
out=build/host-tests
mkdir -p "$out"
${CC:-cc} -std=c11 -Wall -Wextra -Werror tests/me_avc_dpb_test.c -o "$out/me-avc-dpb-test"
"$out/me-avc-dpb-test"
sh tools/test-memory-profiles.sh
sh tools/test-logging.sh
sh tools/test-me-bridge.sh
python3 tools/test-http-transport.py
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -Ithird_party/nlohmann \
    tests/danmaku_test.cpp client/services/danmaku.cpp -o "$out/danmaku-test"
"$out/danmaku-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -Ithird_party/nlohmann \
    tests/subtitles_test.cpp client/services/subtitles.cpp -o "$out/subtitles-test"
"$out/subtitles-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined \
    -Iclient tests/sliding_window_test.cpp -o "$out/sliding-window-test"
"$out/sliding-window-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror \
    tests/music_queue_test.cpp client/services/music_queue.cpp -o "$out/music-queue-test"
"$out/music-queue-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined \
    tests/pinyin_ime_test.cpp client/pinyin_ime.cpp -o "$out/pinyin-ime-test"
"$out/pinyin-ime-test" client/assets/ime/pinyin.dat
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined \
    tests/bitmap_font_test.cpp client/bitmap_font.cpp -o "$out/bitmap-font-test"
"$out/bitmap-font-test" client/assets/font/wqy.bmf
${CC:-cc} -std=c11 -Wall -Wextra -Werror \
    tests/psp_io_test.c client/psp_io.c -o "$out/psp-io-test"
"$out/psp-io-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -Iclient -Itests/power_stubs \
    tests/playback_power_test.cpp -o "$out/playback-power-test"
"$out/playback-power-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror \
    tests/bitmap_font_io_test.cpp client/bitmap_font.cpp \
    -Wl,--wrap=fopen -Wl,--wrap=fseek -Wl,--wrap=fread -o "$out/bitmap-font-io-test"
"$out/bitmap-font-io-test" client/assets/font/wqy.bmf
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -Ithird_party/nlohmann \
    tests/update_core_test.cpp client/services/update_core.cpp -o "$out/update-core-test"
"$out/update-core-test"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
    tests/http_buffer_test.c -o "$out/http-buffer-test"
"$out/http-buffer-test"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
    tests/http_spill_test.c -o "$out/http-spill-test"
"$out/http-spill-test"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
    tests/json_drop_test.c -o "$out/json-drop-test"
"$out/json-drop-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -Wno-null-pointer-subtraction -fsanitize=address,undefined \
    -Idecoder/include -Ithird_party/nlohmann -Ithird_party/pystring -Iclient -Iclient/api/wiliwili \
    tests/season_stream_test.cpp client/api_client.cpp client/services/network.cpp \
    client/services/pgc_index.cpp client/services/community_service.cpp client/services/stream_json.cpp \
    -o "$out/season-stream-test"
"$out/season-stream-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -Wno-null-pointer-subtraction -fsanitize=address,undefined \
    -Idecoder/include -Ithird_party/nlohmann -Ithird_party/pystring -Iclient -Iclient/api/wiliwili \
    tests/video_detail_stream_test.cpp client/services/stream_json.cpp \
    -o "$out/video-detail-stream-test"
"$out/video-detail-stream-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -Wno-null-pointer-subtraction -fsanitize=address,undefined \
    -Idecoder/include -Ithird_party/nlohmann -Ithird_party/pystring -Iclient -Iclient/api/wiliwili \
    tests/pgc_index_test.cpp client/api_client.cpp client/services/network.cpp \
    client/services/pgc_index.cpp client/services/community_service.cpp client/services/stream_json.cpp \
    -o "$out/pgc-index-test"
"$out/pgc-index-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -Wno-null-pointer-subtraction -fsanitize=address,undefined \
    -Idecoder/include -Iplatform/include -Ithird_party/nlohmann -Ithird_party/pystring -Iclient -Iclient/api/wiliwili \
    tests/video_actions_test.cpp client/api_client.cpp client/services/network.cpp \
    client/services/pgc_index.cpp client/services/community_service.cpp client/services/stream_json.cpp \
    client/services/app_error.cpp \
    -o "$out/video-actions-test"
"$out/video-actions-test"
${CC:-cc} -std=c11 -Wall -Wextra -Werror tests/playback_controls_test.c -lm -o "$out/playback-controls-test"
"$out/playback-controls-test"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined tests/audio_speed_test.c -lm -o "$out/audio-speed-test"
"$out/audio-speed-test"
sh tools/test-update-package.sh
${CC:-cc} -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
    tests/storage_paths_test.c -o "$out/storage-paths-test"
"$out/storage-paths-test"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Iplatform/include \
    tests/update_swap_test.c -o "$out/update-swap-test" # includes the library source itself
"$out/update-swap-test"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -Iplatform/include \
    tests/update_swap_posix_test.c platform/src/wili_update_swap.c -o "$out/update-swap-posix-test"
"$out/update-swap-posix-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined \
    -Iclient -Idecoder/include -Iplatform/include \
    tests/tv_out_viewport_test.cpp platform/src/wili_sys_kernel.c -o "$out/tv-out-viewport-test"
"$out/tv-out-viewport-test"
if [ -f third_party/vme2-next-level/vmegc.py ]; then
    python3 tests/test_vme_recon.py
fi
echo "All host checks passed"

cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED PSPDEV AND DEFINED ENV{PSPDEV})
    set(PSPDEV "$ENV{PSPDEV}")
endif()
if(NOT PSPDEV)
    message(FATAL_ERROR "PSPDEV is not set. Run with psp-cmake or set PSPDEV.")
endif()

project(wili_mini LANGUAGES C CXX ASM)

if(NOT PSP)
    message(FATAL_ERROR "Use psp-cmake or pass -DCMAKE_TOOLCHAIN_FILE=cmake/psp-toolchain.cmake")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

option(BILI_UI_FIXTURE "Start on a comment page with sample data for emulator UI captures (diagnostic)" OFF)
option(BILI_UI_FRAME_STATS "Log the CPU drawing time of every UI frame (diagnostic)" OFF)
option(BILI_DEVICE_OSK_TEST "Open the PSP on-screen keyboard at startup for diagnostics" OFF)
option(BILI_DEVICE_PLAYBACK_TEST "Run controlled media decoder tests without account/network APIs" OFF)
option(BILI_DEVICE_PLAYBACK_CPU_RENDER "Diagnostic SC-only H.264 reconstruction when ME firmware is unavailable" OFF)
option(BILI_PPSSPP_SCE_MPEG "Use the legacy PPSSPP sceMpeg backend instead of native ME" OFF)
option(BILI_MEMORY_PROFILE "Log large libc allocations for memory diagnostics" OFF)
option(BILI_NETWORK_DIAGNOSTICS "Log redacted HTTP connection counts and timings" OFF)
set(BILI_SKIP_FRAME "8" CACHE STRING "H.264 skip_frame AVDiscard value (8=NONREF, 0=DEFAULT)")
# The ME pipeline only takes frames without deblocking; other values send
# deblocked frames back to SC reconstruction.
set(BILI_SKIP_LOOP_FILTER "48" CACHE STRING "H.264 skip_loop_filter AVDiscard value (48=ALL, 0=DEFAULT)")
option(BILI_PACKED_CHROMA "Use exact packed H.264 chroma kernels" ON)
option(BILI_VME_INTER_RECON "Use VME2-accelerated batched H.264 Inter reconstruction on Custom Core ME" ON)
option(BILI_BENCHMARK_INTEGER_UNALIGNED "Diagnostic integer unaligned 16x16 copy" OFF)
option(BILI_BENCHMARK_UNROLLED_AVG "Diagnostic unrolled 16x16 rounded average" OFF)
if((BILI_BENCHMARK_INTEGER_UNALIGNED OR BILI_BENCHMARK_UNROLLED_AVG) AND NOT BILI_DEVICE_PLAYBACK_TEST)
    message(FATAL_ERROR "Decoder experiments require BILI_DEVICE_PLAYBACK_TEST")
endif()

set(PSP_FFMPEG_PREFIX "${CMAKE_SOURCE_DIR}/build/ffmpeg-audio-install" CACHE PATH
    "PSP FFmpeg installation prefix")
set(PSP_CURL_PREFIX "${CMAKE_SOURCE_DIR}/build/curl-install" CACHE PATH
    "PSP libcurl installation prefix")
find_file(BILI_CA_BUNDLE_DEFAULT
    NAMES cert.pem certs/ca-certificates.crt ca-bundle.crt ca-certificates.crt
          pki/tls/certs/ca-bundle.crt
    PATHS /etc/ssl /etc /etc/pki/tls/certs
    NO_DEFAULT_PATH)
if(NOT BILI_CA_BUNDLE_DEFAULT)
    set(BILI_CA_BUNDLE_DEFAULT "/etc/ssl/cert.pem")
endif()
set(BILI_CA_BUNDLE "${BILI_CA_BUNDLE_DEFAULT}" CACHE FILEPATH "CA bundle installed with the client")
set(BILI_DIST_DIR "${CMAKE_SOURCE_DIR}/dist" CACHE PATH "Packaging root")
option(BILI_BUILD_CLIENT "Configure the PSP client and packaging targets" ON)
set(BILI_FONT_FILE "" CACHE FILEPATH "Font source used by the generate-font target")

set(ROOT "${CMAKE_SOURCE_DIR}")
set(PSPSDK "${PSPDEV}/psp/sdk")
set(ME_MIST_ROOT "${ROOT}/third_party/psp-media-engine-mist")
set(ME_CORE_ROOT "${ROOT}/third_party/psp-media-engine-custom-core")
set(VME2_ROOT "${ROOT}/third_party/vme2-next-level")
find_package(Python3 COMPONENTS Interpreter REQUIRED)
# Both execution backends are built into every package as separate bridge PRXs.
# The bootstrap loads one according to settings.json; the default is Custom Core.
set(BILI_ME_BACKENDS mist custom-core)

execute_process(
    COMMAND git describe --tags --always --dirty
    WORKING_DIRECTORY "${ROOT}"
    OUTPUT_VARIABLE BILI_BUILD_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
    RESULT_VARIABLE BILI_GIT_DESCRIBE_RESULT)
if(NOT BILI_GIT_DESCRIBE_RESULT EQUAL 0 OR NOT BILI_BUILD_VERSION)
    set(BILI_BUILD_VERSION "local")
endif()
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/generated")
string(TIMESTAMP BILI_BUILD_UTC "%Y-%m-%dT%H:%M:%SZ" UTC)
configure_file("${ROOT}/cmake/build_diagnostics.h.in"
    "${CMAKE_BINARY_DIR}/generated/build_diagnostics.h" @ONLY)
configure_file("${ROOT}/cmake/build_info.hpp.in"
    "${CMAKE_BINARY_DIR}/generated/build_info.hpp" @ONLY)

include("${ROOT}/cmake/BuildDependencies.cmake")

if(BILI_BUILD_CLIENT)
foreach(required
        "${PSP_FFMPEG_PREFIX}/lib/libavformat.a"
        "${PSP_FFMPEG_PREFIX}/lib/libavcodec.a"
        "${PSP_FFMPEG_PREFIX}/lib/libavutil.a"
        "${PSP_CURL_PREFIX}/lib/libcurl.a"
        "${ME_MIST_ROOT}/me-mist.c"
        "${ME_CORE_ROOT}/me-core-mapping.c")
    if(NOT EXISTS "${required}")
        message(FATAL_ERROR "Missing dependency: ${required}")
    endif()
endforeach()

add_compile_options(-O2 -G0 -Wall -Wextra)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fexceptions>)

set(ME_INCLUDE_ROOT "${CMAKE_BINARY_DIR}/include")
file(MAKE_DIRECTORY "${ME_INCLUDE_ROOT}")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/me")
file(REMOVE_RECURSE "${ME_INCLUDE_ROOT}/me-core-mapper")
file(CREATE_LINK "${ME_CORE_ROOT}" "${ME_INCLUDE_ROOT}/me-core-mapper" SYMBOLIC)

# Native playback: SC entropy-decodes H.264, the ME pipeline reconstructs
# frames (PSP_ME_PIPELINE) and the GE presenter converts YUV420P at the audio
# clock. Remaining values are measured tuning choices.
set(DECODER_DEFINITIONS
    _POSIX_C_SOURCE=200809L
    PSP_BUILD_ID=\"${BILI_BUILD_VERSION}\"
    PSP_AUDIO_ADAPTIVE=1
    PSP_AUDIO_VIDEO_LEAD_US=800000
    PSP_INTEGER_UNALIGNED_COPY=$<BOOL:${BILI_BENCHMARK_INTEGER_UNALIGNED}>
    PSP_UNROLLED_AVG=$<BOOL:${BILI_BENCHMARK_UNROLLED_AVG}>
    PSP_SKIP_FRAME=${BILI_SKIP_FRAME}
    PSP_SKIP_LOOP_FILTER=${BILI_SKIP_LOOP_FILTER}
    PSP_PACKED_CHROMA=$<BOOL:${BILI_PACKED_CHROMA}>
    PSP_VME_INTER_RECON=$<BOOL:${BILI_VME_INTER_RECON}>)
if(BILI_DEVICE_PLAYBACK_CPU_RENDER)
    if(NOT BILI_DEVICE_PLAYBACK_TEST)
        message(FATAL_ERROR "SC-only diagnostic decoding requires BILI_DEVICE_PLAYBACK_TEST")
    endif()
    list(APPEND DECODER_DEFINITIONS PSP_ME_PIPELINE=0)
else()
    list(APPEND DECODER_DEFINITIONS PSP_ME_PIPELINE=1)
endif()

add_library(pspvideo_common OBJECT
    decoder/src/vfpu_dsp.c
    decoder/src/audio_vfpu.c
    decoder/me/me_lab.S
    decoder/me/me_entry.S
    "${ME_CORE_ROOT}/me-core-mapping.c")
if(NOT BILI_DEVICE_PLAYBACK_CPU_RENDER)
    target_sources(pspvideo_common PRIVATE decoder/src/me_frame_pipeline.c decoder/src/mefp_recon.c decoder/src/me_avc_mc.c)
    set_source_files_properties(decoder/src/me_frame_pipeline.c decoder/src/mefp_recon.c
        PROPERTIES COMPILE_OPTIONS "-O3")
    set_source_files_properties(decoder/src/me_avc_mc.c
        PROPERTIES COMPILE_OPTIONS "-O3;-fno-tree-loop-distribute-patterns;-fno-builtin")
    if(BILI_VME_INTER_RECON)
        set(H264_VME_KERNELS_VMEG "${ROOT}/decoder/vme/h264_vme_kernels.vmeg.c")
        set(H264_VME_KERNELS_C "${CMAKE_BINARY_DIR}/generated/h264_vme_kernels.c")
        add_custom_command(
            OUTPUT "${H264_VME_KERNELS_C}"
            COMMAND "${Python3_EXECUTABLE}" "${VME2_ROOT}/vmegc.py"
                --compat fat --no-cache
                "${H264_VME_KERNELS_VMEG}"
                -o "${H264_VME_KERNELS_C}"
            DEPENDS
                "${H264_VME_KERNELS_VMEG}"
                "${VME2_ROOT}/vmegc.py"
            VERBATIM
            COMMENT "Transpiling H.264 VME2 kernels with vmegc (--compat fat)")
        target_sources(pspvideo_common PRIVATE
            decoder/src/me_vme_recon.c
            "${H264_VME_KERNELS_C}")
        set_source_files_properties(
            decoder/src/me_vme_recon.c
            "${H264_VME_KERNELS_C}"
            PROPERTIES COMPILE_OPTIONS "-O3;-fno-tree-loop-distribute-patterns;-fno-builtin")
    endif()
endif()
set(PSPVIDEO_INCLUDE_DIRS
    "${CMAKE_BINARY_DIR}/generated"
    "${ROOT}/platform/include"
    "${ROOT}/decoder/include"
    "${ROOT}/decoder/src"
    "${ROOT}/decoder/me"
    "${BILI_FFMPEG_BUILD_DIR}"
    "${BILI_FFMPEG_SOURCE_DIR}"
    "${BILI_FFMPEG_SOURCE_DIR}/libavcodec"
    "${PSP_FFMPEG_PREFIX}/include"
    "${ME_INCLUDE_ROOT}"
    "${ME_CORE_ROOT}")
target_compile_definitions(pspvideo_common PRIVATE ${DECODER_DEFINITIONS} BILI_PPSSPP_SCE_MPEG=$<BOOL:${BILI_PPSSPP_SCE_MPEG}>)
target_include_directories(pspvideo_common PRIVATE ${PSPVIDEO_INCLUDE_DIRS})

foreach(video_lib pspvideo pspvideo_1000)
    add_library(${video_lib} STATIC
        decoder/src/player.c
        $<TARGET_OBJECTS:pspvideo_common>)
    target_compile_definitions(${video_lib} PRIVATE
        ${DECODER_DEFINITIONS}
        BILI_PPSSPP_SCE_MPEG=$<BOOL:${BILI_PPSSPP_SCE_MPEG}>)
    if(video_lib STREQUAL "pspvideo_1000")
        target_compile_definitions(${video_lib} PRIVATE BILI_EXTENDED_FEATURES=0)
    else()
        target_compile_definitions(${video_lib} PRIVATE BILI_EXTENDED_FEATURES=1)
    endif()
    target_include_directories(${video_lib} PRIVATE ${PSPVIDEO_INCLUDE_DIRS})
endforeach()

set(ME_EXPORTS_C "${CMAKE_BINARY_DIR}/me/exports.c")
add_custom_command(
    OUTPUT "${ME_EXPORTS_C}"
    COMMAND "${CMAKE_COMMAND}"
        "-DPSP_BUILD_EXPORTS=${PSPDEV}/bin/psp-build-exports"
        "-DEXPORTS_EXP=${ROOT}/decoder/me/exports.exp"
        "-DOUTPUT_FILE=${ME_EXPORTS_C}"
        -P "${ROOT}/cmake/BuildExports.cmake"
    DEPENDS "${ROOT}/decoder/me/exports.exp" "${ROOT}/cmake/BuildExports.cmake"
    COMMENT "Generating ME bridge exports")

# Each bridge exports me_lab (plus meLabBackend()) and wili_sys; only one is loaded.
function(add_me_bridge target output_name)
    add_executable(${target}
        "${ME_EXPORTS_C}"
        "${ME_CORE_ROOT}/me-core-mapping.c"
        platform/src/wili_sys_kernel.c
        ${ARGN})
    target_compile_options(${target} PRIVATE -ffunction-sections -fdata-sections)
    target_include_directories(${target} PRIVATE
        "${CMAKE_BINARY_DIR}/generated"
        "${ROOT}/platform/include"
        "${ROOT}/decoder/me"
        "${ME_MIST_ROOT}"
        "${ME_CORE_ROOT}"
        "${ME_INCLUDE_ROOT}")
    target_link_options(${target} PRIVATE
        -G0
        -nostartfiles
        "-Wl,-q,-T${PSPSDK}/lib/linkfile.prx"
        -Wl,-zmax-page-size=128)
    target_link_libraries(${target} PRIVATE pspkernel pspsdk)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME ${output_name}
        SUFFIX ".elf"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${PSPDEV}/bin/psp-fixup-imports" "$<TARGET_FILE:${target}>"
        COMMAND "${PSPDEV}/bin/psp-prxgen" "$<TARGET_FILE:${target}>" "${CMAKE_BINARY_DIR}/${output_name}.prx"
        COMMENT "Fixing imports and generating ${output_name}.prx")
endfunction()

add_me_bridge(me_bridge me_bridge
    decoder/me/bridge.c decoder/me/mist_backend.c "${ME_MIST_ROOT}/me-mist-utils.c")
add_me_bridge(me_bridge_custom_core me_bridge_custom_core
    decoder/me/custom_core_bridge.c decoder/me/custom_core_runtime.c decoder/me/syscon_avc_stub.S "${ME_CORE_ROOT}/me-lib.c")
# Keep PSP export roots while discarding the upstream user-mode kcall loader.
target_link_options(me_bridge_custom_core PRIVATE -Wl,--gc-sections -Wl,-u,__library_exports)
target_link_libraries(me_bridge_custom_core PRIVATE psppower)

# Shared client objects that are identical across PSP-1000 and extended profiles.
add_library(wili_client_objects OBJECT
    platform/src/psp_device.c
    platform/src/wili_sys.S
    platform/src/wili_log.c
    platform/src/wili_log_sink.c
    platform/src/wili_update_swap.c
    client/services/update_core.cpp
    client/services/update_package.cpp
    client/services/update_install.cpp
    client/services/update_curl.cpp
    client/services/update_controller.cpp
    client/preferences.cpp
    client/playback.cpp
    client/ge_yuv_renderer.cpp
    client/music_session.cpp
    client/api_client.cpp
    client/services/app_error.cpp
    client/services/playback_error.cpp
    client/services/network.cpp
    client/services/subtitles.cpp
    client/services/music_queue.cpp
    client/services/subtitle_service.cpp
    client/services/danmaku.cpp
    client/services/danmaku_service.cpp
    client/services/http_policy.c
    client/services/session_store.cpp
    client/services/auth_service.cpp
    client/services/search_service.cpp
    client/localization.cpp
    "${CMAKE_BINARY_DIR}/generated/localization.generated.cpp"
    client/third_party/qrcodegen/qrcodegen.c
    client/bitmap_font.cpp
    client/cover_cache.cpp
    client/button_icons.cpp
    client/pinyin_ime.cpp
    client/title_font.cpp
    client/bilibili.c
    client/live_stream.c
    client/json.c
    client/psp_io.c
    client/psp_clock.c
    client/psp_select.c
    client/psp_dns.c
    client/dns_packet.c)
set(LOCALIZATION_OUTPUTS
    "${CMAKE_BINARY_DIR}/generated/localization.generated.hpp"
    "${CMAKE_BINARY_DIR}/generated/localization.generated.cpp")
add_custom_command(
    OUTPUT ${LOCALIZATION_OUTPUTS}
    COMMAND "${Python3_EXECUTABLE}" "${ROOT}/scripts/generate-localization.py"
        --zh-hans "${ROOT}/resources/i18n/zh-Hans.json"
        --en-us "${ROOT}/resources/i18n/en-US.json"
        --output-dir "${CMAKE_BINARY_DIR}/generated"
    DEPENDS
        "${ROOT}/scripts/generate-localization.py"
        "${ROOT}/resources/i18n/zh-Hans.json"
        "${ROOT}/resources/i18n/en-US.json"
    VERBATIM
    COMMENT "Generating static localization tables")
add_custom_target(generate_localization DEPENDS ${LOCALIZATION_OUTPUTS})
add_dependencies(wili_client_objects generate_localization)
set(CLIENT_INCLUDE_DIRS
    "${CMAKE_BINARY_DIR}/generated"
    "${ROOT}/decoder/include"
    "${ROOT}/platform/include"
    "${ROOT}/third_party/nlohmann"
    "${ROOT}/third_party/pystring"
    "${ROOT}/client/api/wiliwili"
    "${ROOT}/client"
    "${PSP_CURL_PREFIX}/include")
target_include_directories(wili_client_objects PRIVATE ${CLIENT_INCLUDE_DIRS})
target_compile_definitions(wili_client_objects PRIVATE _POSIX_C_SOURCE=200809L)
set(BILI_UPDATE_TEST_ENDPOINT "" CACHE STRING "Test builds only: base URL replacing the update sources")
if(BILI_UPDATE_TEST_ENDPOINT)
    target_compile_definitions(wili_client_objects PRIVATE "BILI_UPDATE_TEST_ENDPOINT=\"${BILI_UPDATE_TEST_ENDPOINT}\"")
endif()
if(BILI_UI_FIXTURE)
    target_compile_definitions(wili_client_objects PRIVATE BILI_UI_FIXTURE)
endif()
if(BILI_UI_FRAME_STATS)
    target_compile_definitions(wili_client_objects PRIVATE BILI_UI_FRAME_STATS)
endif()
if(BILI_NETWORK_DIAGNOSTICS)
    target_compile_definitions(wili_client_objects PRIVATE BILI_NETWORK_DIAGNOSTICS)
endif()
target_compile_definitions(wili_client_objects PRIVATE BILI_PPSSPP_SCE_MPEG=$<BOOL:${BILI_PPSSPP_SCE_MPEG}>)
if(BILI_MEMORY_PROFILE)
    target_sources(wili_client_objects PRIVATE client/memory_profile.c)
endif()

# Profile-specific client sources: PSP-1000 builds a slim edition (BILI_EXTENDED_FEATURES=0)
# keeping UI themes (including Material Design 2) while excluding heavy runtime features
# (PGC multi-criteria filter/modules, playback speed); extended models (PSP-2000/3000/Go)
# enable all extended features.
set(CLIENT_PROFILE_SOURCES
    client/main.cpp
    client/memory_budget.cpp
    client/app.cpp
    client/app_community.cpp
    client/app_settings.cpp
    client/services/community_service.cpp
    client/services/stream_json.cpp
    client/playback_osd.cpp
    client/ui.cpp)

foreach(client_target wili_mini wili_mini_1000)
    set(_target_sources ${CLIENT_PROFILE_SOURCES})
    if(NOT client_target STREQUAL "wili_mini_1000")
        list(APPEND _target_sources client/services/pgc_index.cpp)
    endif()
    add_executable(${client_target}
        ${_target_sources}
        $<TARGET_OBJECTS:wili_client_objects>)
    add_dependencies(${client_target} generate_localization)
    if(client_target STREQUAL "wili_mini_1000")
        target_compile_definitions(${client_target} PRIVATE
            BILI_CLIENT_HEAP_KB=13312
            BILI_DEFAULT_BUFFER_FRAMES=4
            BILI_EXTENDED_FEATURES=0)
    else()
        target_compile_definitions(${client_target} PRIVATE
            BILI_CLIENT_HEAP_KB=-1
            BILI_CLIENT_HEAP_THRESHOLD_KB=6144
            BILI_DEFAULT_BUFFER_FRAMES=8
            BILI_MAX_PLAYBACK_QUALITY=32
            BILI_EXTENDED_FEATURES=1)
    endif()
    target_compile_definitions(${client_target} PRIVATE _POSIX_C_SOURCE=200809L)
    target_compile_definitions(${client_target} PRIVATE BILI_PPSSPP_SCE_MPEG=$<BOOL:${BILI_PPSSPP_SCE_MPEG}>)
    if(BILI_UI_FIXTURE)
        target_compile_definitions(${client_target} PRIVATE BILI_UI_FIXTURE)
    endif()
    if(BILI_UI_FRAME_STATS)
        target_compile_definitions(${client_target} PRIVATE BILI_UI_FRAME_STATS)
    endif()
    if(BILI_MEMORY_PROFILE)
        target_link_options(${client_target} PRIVATE -Wl,--wrap=malloc -Wl,--wrap=realloc -Wl,--wrap=memalign)
    endif()
    if(BILI_DEVICE_PLAYBACK_TEST)
        target_compile_definitions(${client_target} PRIVATE BILI_DEVICE_PLAYBACK_TEST)
    endif()
    if(BILI_DEVICE_OSK_TEST)
        target_compile_definitions(${client_target} PRIVATE BILI_DEVICE_OSK_TEST)
    endif()
    target_include_directories(${client_target} PRIVATE ${CLIENT_INCLUDE_DIRS})

    target_link_options(${client_target} PRIVATE
        -G0
        "-Wl,-Map,${CMAKE_BINARY_DIR}/${client_target}.map"
        -Wl,--wrap=_lseek
        -Wl,--wrap=gethostbyname
        -Wl,--wrap=time
        -Wl,--wrap=gettimeofday
        -Wl,--wrap=ff_h264qpel_init
        -Wl,--wrap=ff_h264chroma_init
        -Wl,--wrap=avpriv_float_dsp_alloc
        "-specs=${PSPSDK}/lib/prxspecs"
        "-Wl,-q,-T${PSPSDK}/lib/linkfile.prx"
        -Wl,-zmax-page-size=128)
    if(client_target STREQUAL "wili_mini_1000")
        set(_video_lib pspvideo_1000)
    else()
        set(_video_lib pspvideo)
    endif()
    target_link_libraries(${client_target} PRIVATE
        ${_video_lib}
        "${PSP_FFMPEG_PREFIX}/lib/libavformat.a"
        "${PSP_FFMPEG_PREFIX}/lib/libavcodec.a"
        "${PSP_FFMPEG_PREFIX}/lib/libavutil.a"
        "${PSP_CURL_PREFIX}/lib/libcurl.a"
        mbedtls mbedx509 mbedcrypto jpeg
        pspgu pspdebug m z
        -Wl,--start-group
        stdc++ supc++ pthreadglue pthread cglue c
        -Wl,--end-group
        pspge pspaudio pspdmac psppower
        pspnet_apctl pspnet_resolver pspnet_inet pspnet
        psputility psprtc pspreg pspkubridge
        pspdebug pspdisplay pspge pspctrl)
    if(BILI_PPSSPP_SCE_MPEG)
        target_link_libraries(${client_target} PRIVATE pspmpeg)
    endif()
    set_target_properties(${client_target} PROPERTIES
        OUTPUT_NAME ${client_target}
        SUFFIX ".elf"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    add_custom_command(TARGET ${client_target} POST_BUILD
        COMMAND "${PSPDEV}/bin/psp-fixup-imports" "$<TARGET_FILE:${client_target}>"
        COMMAND "${PSPDEV}/bin/psp-prxgen" "$<TARGET_FILE:${client_target}>" "${CMAKE_BINARY_DIR}/${client_target}.prx"
        COMMENT "Fixing imports and generating ${client_target}.prx")
endforeach()

add_executable(bootstrap client/bootstrap.c)
# The loader only needs the console sink; no ring buffer or lock is linked in.
target_sources(bootstrap PRIVATE platform/src/psp_device.c platform/src/wili_log.c
    platform/src/wili_update_swap.c)
target_compile_definitions(bootstrap PRIVATE BILI_PPSSPP_SCE_MPEG=$<BOOL:${BILI_PPSSPP_SCE_MPEG}> WILI_LOG_RING_LINES=0)
target_include_directories(bootstrap PRIVATE
    "${ROOT}/decoder/include"
    "${ROOT}/platform/include")
target_link_options(bootstrap PRIVATE
    -G0
    "-specs=${PSPSDK}/lib/prxspecs"
    "-Wl,-q,-T${PSPSDK}/lib/linkfile.prx"
    -Wl,-zmax-page-size=128)
target_link_libraries(bootstrap PRIVATE
    pspdebug
    -Wl,--start-group
    pthreadglue pthread cglue c
    -Wl,--end-group
    psputility
    pspdebug pspdisplay pspge pspctrl pspnet pspnet_apctl pspkubridge)
set_target_properties(bootstrap PROPERTIES
    OUTPUT_NAME bootstrap
    SUFFIX ".elf"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/loader")
add_custom_command(TARGET bootstrap POST_BUILD
    COMMAND "${PSPDEV}/bin/psp-fixup-imports" "$<TARGET_FILE:bootstrap>"
    COMMAND "${PSPDEV}/bin/psp-prxgen" "$<TARGET_FILE:bootstrap>" "${CMAKE_BINARY_DIR}/loader/bootstrap.prx"
    COMMENT "Generating loader bootstrap.prx")

set(LOADER_PARAM_SFO "${CMAKE_BINARY_DIR}/loader/PARAM.SFO")
set(LOADER_EBOOT_PBP "${CMAKE_BINARY_DIR}/loader/EBOOT.PBP")
set(ICON0_PNG "${ROOT}/assets/ICON0.png")
set(PIC1_PNG "${ROOT}/assets/PIC1.png")
add_custom_command(OUTPUT "${LOADER_EBOOT_PBP}"
    BYPRODUCTS "${LOADER_PARAM_SFO}"
    # APP_VER accepts a numeric PSP version, not git-describe suffixes.
    # Keep the full build identifier in TITLE and the build manifest instead.
    COMMAND "${PSPDEV}/bin/mksfoex" -d MEMSIZE=1 "WiliMini ${BILI_BUILD_VERSION}" "${LOADER_PARAM_SFO}"
    COMMAND "${PSPDEV}/bin/pack-pbp"
        "${LOADER_EBOOT_PBP}"
        "${LOADER_PARAM_SFO}"
        "${ICON0_PNG}"
        NULL NULL "${PIC1_PNG}" NULL
        "${CMAKE_BINARY_DIR}/loader/bootstrap.prx"
        NULL
    DEPENDS bootstrap "${ICON0_PNG}" "${PIC1_PNG}" "${CMAKE_CURRENT_LIST_FILE}"
    COMMENT "Generating loader EBOOT.PBP")
add_custom_target(eboot DEPENDS "${LOADER_EBOOT_PBP}")

set(PACKAGE_DIR "${BILI_DIST_DIR}/PSP/GAME/WiliMini")
add_custom_target(package
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${PACKAGE_DIR}/licenses"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${PACKAGE_DIR}/cache"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/LICENSE" "${PACKAGE_DIR}/licenses/wili-mini.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_BINARY_DIR}/loader/EBOOT.PBP"
        "${CMAKE_BINARY_DIR}/wili_mini.prx"
        "${CMAKE_BINARY_DIR}/wili_mini_1000.prx"
        "${CMAKE_BINARY_DIR}/me_bridge.prx"
        "${CMAKE_BINARY_DIR}/me_bridge_custom_core.prx"
        "${PACKAGE_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${BILI_CA_BUNDLE}" "${PACKAGE_DIR}/cacert.pem"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/font/wqy.bmf" "${PACKAGE_DIR}/wqy.bmf"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/font/title.bmf" "${PACKAGE_DIR}/title.bmf"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/font/lyrics.bmf" "${PACKAGE_DIR}/lyrics.bmf"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/ime/pinyin.dat" "${PACKAGE_DIR}/pinyin.dat"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/ime/LICENSE-rime-ice" "${PACKAGE_DIR}/licenses/rime-ice.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/font/LICENSE.txt" "${PACKAGE_DIR}/licenses/wqy.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/font/APACHE-2.0.txt" "${PACKAGE_DIR}/licenses/wqy-apache-2.0.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/font/SOURCE-HAN-SANS-OFL.txt" "${PACKAGE_DIR}/licenses/source-han-sans-ofl.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/font/NOTO-OFL.txt" "${PACKAGE_DIR}/licenses/noto-ofl.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/assets/wiliwili/WILIWILI-LICENSE.txt" "${PACKAGE_DIR}/licenses/wiliwili-assets.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/build/curl-source/COPYING" "${PACKAGE_DIR}/licenses/curl.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${BILI_FFMPEG_SOURCE_DIR}/COPYING.LGPLv2.1" "${PACKAGE_DIR}/licenses/ffmpeg.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/decoder/me/LICENSE.MIST.txt" "${PACKAGE_DIR}/licenses/me-mist.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ME_CORE_ROOT}/LICENSE.md" "${PACKAGE_DIR}/licenses/me-custom-core.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${VME2_ROOT}/LICENSE.md" "${PACKAGE_DIR}/licenses/vme2-next-level.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/api/wiliwili/LICENSE" "${PACKAGE_DIR}/licenses/wiliwili.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/third_party/qrcodegen/LICENSE.txt" "${PACKAGE_DIR}/licenses/qrcodegen.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/client/third_party/pspsdk/LICENSE" "${PACKAGE_DIR}/licenses/pspsdk.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ROOT}/third_party/nlohmann/LICENSE.MIT" "${PACKAGE_DIR}/licenses/nlohmann-json.txt"
    COMMAND python3 "${ROOT}/scripts/write-client-manifest.py"
        --root "${ROOT}"
        --package "${PACKAGE_DIR}"
        --ffmpeg "${PSP_FFMPEG_PREFIX}"
        --ffmpeg-source "${BILI_FFMPEG_SOURCE_DIR}"
        --curl "${PSP_CURL_PREFIX}"
        --version "${BILI_BUILD_VERSION}"
        --compiled-utc "${BILI_BUILD_UTC}"
        --build-type "${CMAKE_BUILD_TYPE}"
        --me-backends ${BILI_ME_BACKENDS}
    DEPENDS wili_mini wili_mini_1000 me_bridge me_bridge_custom_core eboot
    COMMENT "Packaging PSP/GAME/WiliMini")

endif()

add_custom_target(assets)
add_custom_target(generate-player-icons
    COMMAND "${Python3_EXECUTABLE}" "${ROOT}/scripts/generate-player-icons.py"
    WORKING_DIRECTORY "${ROOT}"
    COMMENT "Regenerating pinned wiliwili player icons (rsvg-convert and ImageMagick)")
add_dependencies(assets generate-player-icons)
if(BILI_FONT_FILE)
    add_custom_target(generate-font
        COMMAND python3 "${ROOT}/scripts/prepare-client-font.py" "${BILI_FONT_FILE}"
        COMMAND python3 "${ROOT}/scripts/prepare-title-font.py" "${BILI_FONT_FILE}"
        DEPENDS "${BILI_FONT_FILE}"
        BYPRODUCTS "${ROOT}/client/assets/font/wqy.bmf" "${ROOT}/client/assets/font/title.bmf"
        COMMENT "Generating PSP bitmap font")
    add_dependencies(assets generate-font)
endif()
if(BILI_BUILD_CLIENT)
    add_custom_target(me DEPENDS me_bridge me_bridge_custom_core)
    if(BILI_FONT_FILE)
        add_dependencies(package generate-font)
    endif()
endif()

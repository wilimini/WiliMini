#include <cstdio>
#include <cstring>
#include <string>
#include <memory>
#include <malloc.h>
#include <unistd.h>

#include <pspctrl.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <psppower.h>
#include <psputility.h>
#include <psputility_sysparam.h>

#include "app.hpp"
#include "ui.hpp"
#include "bitmap_font.hpp"
#include "cover_cache.hpp"
#include "playback_osd.hpp"
#include "playback_power.hpp"
#include "storage_paths.h"
#include <psp_device.h>
#include <psp_runtime.h>
#include <wili_log.h>
#include <wili_sys.h>
#include <wili_update_swap_posix.h>
#ifdef BILI_DEVICE_PLAYBACK_TEST
#include "../tests/psp_playback_test.hpp"
#endif

PSP_MODULE_INFO("Wiliwili PSP", PSP_MODULE_USER, 0, 1);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
// The loader selects the profile before libc initializes this heap.
PSP_HEAP_SIZE_KB(BILI_CLIENT_HEAP_KB);
#if BILI_CLIENT_HEAP_THRESHOLD_KB > 0
PSP_HEAP_THRESHOLD_SIZE_KB(BILI_CLIENT_HEAP_THRESHOLD_KB);
#endif

const char *client_storage_device = "ms0:";

namespace {
char storage_root[256];
char storage_device[16] = "ms0:";

volatile int exiting = 0;
// Set while psp_video_play owns the main thread. Its cleanup can wait on a
// stalled decoder/audio/ME worker, so a cooperative HOME exit would never run.
volatile int playbackActive = 0;
volatile int sleepRequested = 0;
bool sleepPending() { return __atomic_load_n(&sleepRequested, __ATOMIC_ACQUIRE) != 0; }
int powerCallback(int, int flags, void*) {
    if (flags & (PSP_POWER_CB_RESUMING | PSP_POWER_CB_RESUME_COMPLETE)) {
        network_set_suspended(0);
        __atomic_store_n(&sleepRequested, 0, __ATOMIC_RELEASE);
    } else if (flags & (PSP_POWER_CB_POWER_SWITCH | PSP_POWER_CB_SUSPENDING)) {
        // The player controller observes this flag and owns cancellation.
        // Do not call source callbacks or wait for workers in a power callback.
        __atomic_store_n(&sleepRequested, 1, __ATOMIC_RELEASE);
        network_set_suspended(1);
    }
    return 0;
}

constexpr uint64_t kForcedExitWaitUs = 5000000;  // unmeasured first guess

void logMemory(const char* phase) {
    const auto heap = mallinfo();
    WLOG_I(WLC_MEM, "%s heap_used=%u heap_arena_free=%u system_free=%u system_max=%u",
           phase, static_cast<unsigned>(heap.uordblks), static_cast<unsigned>(heap.fordblks),
           sceKernelTotalFreeMemSize(), sceKernelMaxFreeMemSize());
}

int exitCallback(int, int, void*) {
    exiting = 1;
    transfer_cancel = 1;
    psp_video_stop();
    if (!playbackActive) return 0;
    // This callback runs on its own thread and survives a hung playback. Give
    // the cooperative teardown (which restores the Media Engine) a chance to
    // finish, then force the exit. The limit is unmeasured; see the log line
    // and docs/playback-controls.md.
    const uint64_t begin = sceKernelGetSystemTimeWide();
    while (playbackActive && sceKernelGetSystemTimeWide() - begin < kForcedExitWaitUs)
        sceKernelDelayThread(10000);
    const unsigned waitedMs = static_cast<unsigned>((sceKernelGetSystemTimeWide() - begin) / 1000);
    if (!playbackActive) {
        WLOG_I(WLC_CLIENT, "home_exit playback_teardown_ms=%u", waitedMs);
        return 0;
    }
    WLOG_E(WLC_CLIENT, "home_exit forced after %u ms; playback teardown did not finish", waitedMs);
    ui_restore_lcd();
    sceKernelExitGame();
    return 0;
}

int callbackThread(SceSize, void*) {
    const int id = sceKernelCreateCallback("wiliwili_exit", exitCallback, nullptr);
    sceKernelRegisterExitCallback(id);
    const int powerId = sceKernelCreateCallback("wili_power", powerCallback, nullptr);
    const int slot = powerId >= 0 ? scePowerRegisterCallback(-1, powerId) : powerId;
    if (slot < 0) WLOG_E(WLC_CLIENT, "power callback registration failed: %08x", slot);
    while (!exiting) {
        sceKernelDelayThreadCB(100000);
        if (!exiting && !playbackActive) network_poll_power();
    }
    if (slot >= 0) scePowerUnregisterCallback(slot);
    if (powerId >= 0) sceKernelDeleteCallback(powerId);
    if (id >= 0) sceKernelDeleteCallback(id);
    return 0;
}

void networkDialog() {
    pspUtilityNetconfData data{};
    data.base.size = sizeof(data);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &data.base.language);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_UNKNOWN, &data.base.buttonSwap);
    data.base.graphicsThread = 17;
    data.base.accessThread = 19;
    data.base.fontThread = 18;
    data.base.soundThread = 16;
    data.action = PSP_NETCONF_ACTION_CONNECTAP;
    if (sceUtilityNetconfInitStart(&data) < 0) return;

    bool shutdown = false;
    while (!exiting) {
        ui_dialog_frame();
        const int state = sceUtilityNetconfGetStatus();
        if (state == PSP_UTILITY_DIALOG_VISIBLE) {
            sceUtilityNetconfUpdate(1);
        } else if (state == PSP_UTILITY_DIALOG_QUIT && !shutdown) {
            sceUtilityNetconfShutdownStart();
            shutdown = true;
        } else if (state == PSP_UTILITY_DIALOG_NONE) {
            break;
        }
        ui_dialog_present();
    }
    network_remember_profile();
    ui_resume();
}

}  // namespace

int main(int argc, char** argv) {
    wili_log_init();
    if (!wili_client_root(argc > 0 && argv ? argv[0] : nullptr,
                          storage_root, sizeof(storage_root),
                          storage_device, sizeof(storage_device)) ||
        chdir(storage_root) < 0) {
        WLOG_E(WLC_CLIENT, "cannot open package root; start through EBOOT.PBP");
        sceKernelDelayThread(5000000);
        sceKernelExitGame();
        return 1;
    }
    const char* root = storage_root;
    client_storage_device = storage_device;
    const PspDeviceInfo device = psp_device_query();
    WLOG_I(WLC_CLIENT, "root=%s", root);
    WLOG_I(WLC_CLIENT,
           "profile=%s model=%d devkit=%08x heap_kib=%d heap_reserve_kib=%d default_buffer_frames=%d system_free=%u system_max=%u",
           BILI_EXTENDED_FEATURES ? "extended" : "psp1000",
           device.model, sceKernelDevkitVersion(),
           BILI_CLIENT_HEAP_KB, BILI_CLIENT_HEAP_THRESHOLD_KB,
           pspapp::defaultPlaybackBufferFrames(),
           device.total_free_memory, device.max_free_memory);
#if BILI_EXTENDED_FEATURES
    bili_set_video_range_cache(2048u * 1024u);
#else
    bili_set_video_range_cache(512u * 1024u);
#endif
    const int callback = sceKernelCreateThread("wiliwili_callbacks", callbackThread, 0x11, 0x4000,
                                               PSP_THREAD_ATTR_USER, nullptr);
    const int callbackStart = callback >= 0 ? sceKernelStartThread(callback, 0, nullptr) : callback;
    if (callbackStart < 0) WLOG_E(WLC_CLIENT, "callback thread failed: %08x", callbackStart);
    scePowerSetClockFrequency(333, 333, 166);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    sceIoMkdir("cache", 0777);

#if BILI_EXTENDED_FEATURES
    bitmapFontSetCacheSets(512);
    pspapp::coverCacheSetBudget(512 * 1024, 64);
#else
    bitmapFontSetCacheSets(128);
    pspapp::coverCacheSetBudget(256 * 1024, 32);
#endif
    ui_init();
    logMemory("ui_init");
#ifdef BILI_DEVICE_PLAYBACK_TEST
    const int playbackTest = controlledPlaybackTest();
    logMemory("playback_test_complete");
    ui_resume();
    if (!playbackTestAutoExit) {
        ui_startup_status("播放测试完成 · START 退出");
        for (;;) {
            SceCtrlData pad{};
            sceCtrlReadBufferPositive(&pad, 1);
            if (pad.Buttons & PSP_CTRL_START) break;
            sceKernelDelayThreadCB(10000);
        }
    }
    ui_shutdown();
    sceKernelExitGame();
    return playbackTest;
#endif
    pspapp::App app;
    if (!(BILI_PPSSPP_SCE_MPEG && psp_runtime_detect() == PSP_RUNTIME_PPSSPP)) {
        app.setActiveMeBackend(psp_video_me_backend());
        WLOG_I(WLC_CLIENT, "me_backend=%d", app.activeMeBackend());
    }
    ui_startup_status("正在读取设置与本地缓存…");
    app.init();
    logMemory("app_init");
    app.setStatus("正在初始化网络…");
    ui_render(app);
#ifdef BILI_DEVICE_OSK_TEST
    app.setTab(pspapp::Tab::Search);
    ui_render(app);
    const std::string osk_text = ui_input_text("PSP OSK 测试", "");
    FILE* osk_result = std::fopen("osk-result.txt", "w");
    if (osk_result) {
        std::fprintf(osk_result, "%s\n", osk_text.c_str());
        std::fclose(osk_result);
    }
    ui_shutdown();
    sceKernelExitGame();
    return 0;
#endif

    const auto initError = pspapp::WifiManager{}.initialize();
    const int net = initError ? initError.rawCode : 0;
    logMemory("network_init");
    if (net < 0) {
        app.setStatus(pspapp::errorMessage(initError));
        pspapp::logError("last-error.txt", initError);
    }
    if (net >= 0 && !network_ready() && !network_has_profile()) {
        app.setStatus("请选择 Wi-Fi 连接 · " + std::string(app.preferences().backButton()) + " 返回离线首页");
        ui_render(app);
        networkDialog();
    }
    if (net >= 0) {
        app.refresh();
    }

    // The UI is up: tell the loader this version started so it is not rolled back (issue #26).
    if (wili_swap_commit(&wili_swap_posix_fs, root) < 0) {
        WLOG_W(WLC_CLIENT, "update commit failed");
    }

    app.loadUpdateNotice(); // what the loader did with a staged update, if anything

    unsigned previous = 0;
    unsigned heldDirection = 0;
    int64_t repeatAt = 0;

    while (!exiting) {
        if (sleepPending()) {
            sceKernelDelayThreadCB(10000);
            continue;
        }
        ui_poll_tv_out();
        app.poll();

        if (app.playbackReady()) {
            PlaybackPowerLock powerLock;
            if (powerLock.result() < 0) {
                WLOG_E(WLC_PLAYER, "cannot protect playback from suspend: %08x", powerLock.result());
                app.finishPlayback(powerLock.result(), 0, 0, 0, PSP_VIDEO_STAGE_SETUP, app.playbackStartMs());
                continue;
            }
            ui_render(app);
            ui_prepare_playback();
            if (pspapp::defaultPlaybackBufferFrames() <= 4) {
                logMemory("before_http_trim");
                network_trim_idle_http();
            }
            logMemory("before_playback");
            PspVideoOptions options{};
            options.path = app.playback().path;
            options.log_root = ".";
            options.source = bili_playback_source(&app.playback());
            options.audio_source = bili_playback_audio_source(&app.playback());
            options.start_ms = app.playbackStartMs();
            options.buffer_frames = app.preferences().playbackBufferFrames;
            options.skip_nonref_frames = app.preferences().skipNonRefFrames ? 1 : 0;
            options.cpu_mhz = app.preferences().cpuClockMhz;
            options.cancel_button = app.preferences().confirmWithCircle
                ? PSP_VIDEO_CANCEL_CROSS : PSP_VIDEO_CANCEL_CIRCLE;
            options.backend = BILI_PPSSPP_SCE_MPEG &&
                              psp_runtime_detect() == PSP_RUNTIME_PPSSPP
                                  ? PSP_VIDEO_BACKEND_PPSSPP_SCE_MPEG
                                  : PSP_VIDEO_BACKEND_NATIVE_ME;
            int tvOutMode = WILI_TV_OUT_OFF;
            bool tvAspect43 = false;
            if (options.backend == PSP_VIDEO_BACKEND_NATIVE_ME) {
                ui_sync_tv_out();
                tvOutMode = ui_tv_out_mode();
                tvAspect43 = ui_tv_aspect_43();
            } else {
                ui_restore_lcd();
            }
            pspapp::DetailMiniInfo miniInfo;
            const bool allowMini = (app.playbackInDetail() || app.playbackAllowMiniReturn()) &&
                                   tvOutMode == WILI_TV_OUT_OFF &&
                                   app.screen() == pspapp::Screen::Detail && app.detailReady();
            const bool startMini = app.playbackInDetail() && allowMini;
            if (allowMini) {
                const auto& d = app.detail();
                miniInfo.enabled = true;
                miniInfo.hasCollection = !d.collection.episodes.empty();
                miniInfo.isLater = app.currentIsLater();
                miniInfo.author = d.card.author;
                miniInfo.description = d.description;
                miniInfo.rcmdReason = d.card.rcmdReason;
                auto fmtCount = [](uint64_t v) -> std::string {
                    char buf[32]{};
                    if (v >= 100000000ULL) std::snprintf(buf, sizeof(buf), "%.1f亿", static_cast<double>(v) / 1e8);
                    else if (v >= 10000ULL) std::snprintf(buf, sizeof(buf), "%.1f万", static_cast<double>(v) / 1e4);
                    else std::snprintf(buf, sizeof(buf), "%llu", static_cast<unsigned long long>(v));
                    return buf;
                };
                auto fmtDur = [](int sec) -> std::string {
                    if (sec <= 0) return {};
                    char buf[24]{};
                    if (sec >= 3600) std::snprintf(buf, sizeof(buf), "%d:%02d:%02d", sec / 3600, (sec / 60) % 60, sec % 60);
                    else std::snprintf(buf, sizeof(buf), "%d:%02d", sec / 60, sec % 60);
                    return buf;
                };
                if (d.card.views > 0) miniInfo.stats = fmtCount(d.card.views) + "播放";
                if (d.danmaku > 0) {
                    if (!miniInfo.stats.empty()) miniInfo.stats += "  ";
                    miniInfo.stats += fmtCount(d.danmaku) + "弹幕";
                }
                miniInfo.likeCount = d.like;
                miniInfo.coinCount = d.coin;
                miniInfo.favCount = d.favorite;
                miniInfo.csrf = app.authCsrf();
                miniInfo.likeText = fmtCount(d.like);
                miniInfo.coinText = fmtCount(d.coin);
                miniInfo.favText = fmtCount(d.favorite);
                miniInfo.detailStats = miniInfo.likeText + "赞  " + miniInfo.coinText + "币  " + miniInfo.favText + "收藏";
                for (const auto& rel : d.related) {
                    pspapp::MiniRelatedEntry entry;
                    entry.bvid = rel.bvid;
                    entry.picture = rel.picture;
                    entry.title = rel.title;
                    entry.author = rel.author;
                    entry.duration = fmtDur(rel.duration);
                    if (rel.views > 0) entry.views = fmtCount(rel.views);
                    entry.rcmdReason = rel.rcmdReason;
                    miniInfo.related.push_back(std::move(entry));
                    if (miniInfo.related.size() >= 8) break;
                }
            }
            auto osd = std::make_unique<pspapp::PlaybackOsd>(
                app.playbackTitle(), app.preferences(),
                std::vector<pspapp::DanmakuComment>{}, std::vector<pspapp::SubtitleTrack>{},
                true, tvOutMode, tvAspect43, miniInfo);
            osd->enableNetwork(app.playbackCard().bvid, app.playbackCard().cid, app.playbackCard().aid);
            options.presenter = osd->presenter();
            options.start_paused = app.playbackPaused();
            options.start_mini = startMini ? 1 : 0;
            options.allow_mini_return = allowMini ? 1 : 0;
            options.related_count = static_cast<int>(miniInfo.related.size());
            options.has_collection = miniInfo.hasCollection ? 1 : 0;
            auto settings = app.playerSettings();
            settings.quality = app.playback().quality;
            settings.quality_count = app.playback().quality_count;
            for (int i = 0; i < settings.quality_count; ++i) settings.qualities[i] = app.playback().qualities[i];
            options.settings = &settings;
            options.cancel_requested = &sleepRequested;
            PspVideoResult result{};
            playbackActive = 1;
            const int error = psp_video_play(&options, &result);
            osd.reset();
            playbackActive = 0;
            if (result.cleanup_error < 0) {
                powerLock.retain();
                WLOG_E(WLC_PLAYER, "ME cleanup failed: %d; suspend lock retained, reboot required", result.cleanup_error);
            }
            logMemory("after_playback");
            ui_resume();
            app.setPlayerSettings(result.settings);
            if (result.quality_requested && !exiting && !sleepPending() && error >= 0)
                app.seekPlayback(result.position_ms, result.seek_paused != 0, result.quality_requested);
            else if (result.seek_requested && !exiting && !sleepPending() && error >= 0)
                app.seekPlayback(result.seek_ms, result.seek_paused != 0);
            else {
                app.finishPlayback(error, result.frames, result.eof, result.cancelled, result.error_stage, result.position_ms, !exiting && !sleepPending());
                if (!exiting && !sleepPending() && app.screen() == pspapp::Screen::Detail) {
                    if (result.exit_action == PSP_VIDEO_EXIT_RELATED && result.related_index >= 0) {
                        app.openRelatedVideo(static_cast<size_t>(result.related_index));
                    } else if (result.exit_action == PSP_VIDEO_EXIT_COMMENTS) {
                        app.requestComments();
                    } else if (result.exit_action == PSP_VIDEO_EXIT_ACTIONS) {
                        app.shoulder(-1);
                    } else if (result.exit_action == PSP_VIDEO_EXIT_LATER) {
                        app.toggleLater();
                        app.requestPlayback(false, true);
                    } else if (result.exit_action == PSP_VIDEO_EXIT_SPACE) {
                        if (app.detailReady() && !app.detail().card.mid.empty())
                            app.openBrowse({pspapp::BrowseKind::Space, app.detail().card.mid});
                    } else if (result.exit_action == PSP_VIDEO_EXIT_MUSIC) {
                        app.startMusic();
                    } else if (result.exited_from_mini && result.cancelled && !app.playbackFailed()) {
                        app.back();
                    }
                }
            }
            if (sleepPending()) {
                network_poll_power();
                ui_render(app);
                if (result.cleanup_error >= 0)
                    WLOG_I(WLC_PLAYER, "playback stopped for sleep at %lld ms", (long long)result.position_ms);
            }
            previous = ~0u;
            continue; // Release the application power lock after all teardown.
        }

        SceCtrlData pad{};
        sceCtrlPeekBufferPositive(&pad, 1);
        unsigned pressed = pad.Buttons & ~previous;
        const unsigned direction = pad.Buttons & (PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
        const int64_t now = sceKernelGetSystemTimeWide();
        if (direction != heldDirection) {
            heldDirection = direction;
            repeatAt = now + (app.preferences().slowRepeat ? 500000 : 350000);
        } else if (direction && now >= repeatAt) {
            // Repeat navigation only; held confirm/back must never activate twice.
            const bool adjustingSetting = app.screen() == pspapp::Screen::Settings &&
                app.settingSelection() < static_cast<size_t>(pspapp::SettingItem::Wifi);
            // Settings values and comment like/replies must not fire repeatedly while held.
            pressed |= (adjustingSetting || app.commentPage()) ? direction & (PSP_CTRL_UP | PSP_CTRL_DOWN) : direction;
            repeatAt = now + (app.preferences().slowRepeat ? 180000 : 90000);
        }
        previous = pad.Buttons;
        const unsigned confirmButton = app.preferences().confirmWithCircle ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
        const unsigned backButton = app.preferences().confirmWithCircle ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
        if (app.noticeVisible()) {
            // The update message waits for a button; everything else is ignored meanwhile.
            if (pressed & (confirmButton | backButton | PSP_CTRL_START)) app.dismissUpdateNotice();
            pressed = 0;
        }
        // START never exits the client. On the main screen it opens the user's online content
        // (below); everywhere else it acts as confirm.
        if ((pressed & PSP_CTRL_START) && !app.atMainScreen()) pressed = (pressed & ~PSP_CTRL_START) | confirmButton;
        if (pressed) ui_notify_input();

        if (app.utilityPage() && !app.busy()) {
            if (pressed & backButton) app.back();
            else if (pressed & confirmButton) {
                if (app.screen() == pspapp::Screen::Settings &&
                    app.settingSelection() == static_cast<size_t>(pspapp::SettingItem::Wifi)) {
                    networkDialog();
                    app.setStatus(network_ready() ? "Wi-Fi 已连接" : "已返回 · 未连接 Wi-Fi");
                    previous = ~0u;
                } else app.activate();
            } else if (pressed & PSP_CTRL_UP) {
                if (app.screen() == pspapp::Screen::LicenseText) ui_scroll_document(app, -1);
                else app.moveSelection(0, -1);
            } else if (pressed & PSP_CTRL_DOWN) {
                if (app.screen() == pspapp::Screen::LicenseText) ui_scroll_document(app, 1);
                else app.moveSelection(0, 1);
            } else if (pressed & PSP_CTRL_LEFT) app.moveSelection(-1, 0);
            else if (pressed & PSP_CTRL_RIGHT) app.moveSelection(1, 0);
        } else if (app.screen() == pspapp::Screen::Login) {
            if (pressed & backButton)
                app.back();
            else if (pressed & PSP_CTRL_TRIANGLE)
                app.refreshLogin();
            else if (!app.busy()) {
                if (pressed & confirmButton)
                    app.refreshLogin();
                else if ((pressed & PSP_CTRL_SQUARE) &&
                         (app.auth().state == pspapp::AuthState::SignedIn ||
                          app.auth().state == pspapp::AuthState::Restored))
                    app.logout();
                else if (pressed & PSP_CTRL_SELECT) {
                    networkDialog();
                    app.refreshLogin();
                    previous = ~0u;
                }
            }
        } else if (app.tileHubVisible()) {
            // Tile home: the d-pad moves the focus ring and confirm opens a tile. Moving works
            // while a background load is running; input is ignored during the launch animation.
            if (pressed & PSP_CTRL_START) app.openCloudContent();
            else if (app.tileLaunching()) {
            } else if (pressed & PSP_CTRL_SELECT) {
                networkDialog();
                app.refresh();
                previous = ~0u;
            } else if (pressed & confirmButton) app.tileActivate();
            else if (pressed & PSP_CTRL_UP) app.tileMove(0, -1);
            else if (pressed & PSP_CTRL_DOWN) app.tileMove(0, 1);
            else if (pressed & PSP_CTRL_LEFT) app.tileMove(-1, 0);
            else if (pressed & PSP_CTRL_RIGHT) app.tileMove(1, 0);
        } else if (app.screen() == pspapp::Screen::Music) {
            using Key = pspapp::App::MusicKey;
            if (pressed & backButton) app.back();
            else if (pressed & confirmButton) app.musicKey(Key::Confirm);
            else if (pressed & PSP_CTRL_LTRIGGER) app.musicKey(Key::Previous);
            else if (pressed & PSP_CTRL_RTRIGGER) app.musicKey(Key::Next);
            else if (pressed & PSP_CTRL_TRIANGLE) app.musicKey(Key::Repeat);
            else if (pressed & PSP_CTRL_SQUARE) app.musicKey(Key::Queue);
            else if (pressed & PSP_CTRL_SELECT) app.musicKey(Key::Lyrics);
            else if (pressed & PSP_CTRL_LEFT) app.musicKey(Key::SeekBack);
            else if (pressed & PSP_CTRL_RIGHT) app.musicKey(Key::SeekForward);
            else if (pressed & PSP_CTRL_UP) app.musicKey(Key::Up);
            else if (pressed & PSP_CTRL_DOWN) app.musicKey(Key::Down);
        } else if (app.busy()) {
            if (pressed & backButton) app.back();
            else if ((pressed & PSP_CTRL_RTRIGGER) && app.screen() != pspapp::Screen::Detail) {
                app.shoulder(1);
            }
        } else {
            if (app.screen() == pspapp::Screen::Detail) {
                app.updateDetailLikeHold((pad.Buttons & confirmButton) != 0, sceKernelGetSystemTimeWide());
            }
            if (pressed & PSP_CTRL_START) app.openCloudContent();
            else if (app.playbackFailed() &&
                     ((pressed & PSP_CTRL_TRIANGLE) ||
                      ((pressed & confirmButton) &&
                       (!app.preferences().shellLayout() || app.screen() != pspapp::Screen::Detail || app.detailAction() == 0)))) app.retry();
            else if (pressed & PSP_CTRL_LTRIGGER) app.shoulder(-1);
            else if (pressed & PSP_CTRL_RTRIGGER) app.shoulder(1);
            else if (app.commentPage()) {
                // Comments and reply threads: up/down move between comments, confirm expands
                // in place and enters replies on a second press, back collapses or returns,
                // triangle opens the action card (reply, like, replies, more).
                if (app.commentMenuOpen()) {
                    if (pressed & (backButton | PSP_CTRL_TRIANGLE)) app.commentMenuClose();
                    else if (pressed & confirmButton) app.commentMenuActivate();
                    else if (pressed & PSP_CTRL_LEFT) app.commentMenuMove(-1);
                    else if (pressed & PSP_CTRL_RIGHT) app.commentMenuMove(1);
                } else if (pressed & backButton) {
                    if (app.commentExpanded()) app.commentCollapse();
                    else app.back();
                } else if (pressed & confirmButton) app.commentConfirm();
                else if (pressed & PSP_CTRL_TRIANGLE) app.commentOpenMenu();
                else if (pressed & PSP_CTRL_SQUARE) app.beginComment();
                else if (pressed & PSP_CTRL_UP) ui_comment_move(app, -1);
                else if (pressed & PSP_CTRL_DOWN) ui_comment_move(app, 1);
            } else if (app.screen() == pspapp::Screen::Browse) {
                if (pressed & backButton) app.back();
                else if (pressed & confirmButton) app.activate();
                else if (pressed & PSP_CTRL_TRIANGLE) app.browseRefresh();
                else if (pressed & PSP_CTRL_SQUARE) app.communityShortcut();
                else if (pressed & PSP_CTRL_LEFT) app.browseMove(-1, 0);
                else if (pressed & PSP_CTRL_RIGHT) app.browseMove(1, 0);
                else if (pressed & PSP_CTRL_UP) ui_scroll_browse(app, -1);
                else if (pressed & PSP_CTRL_DOWN) ui_scroll_browse(app, 1);
            } else if (app.screen() == pspapp::Screen::Detail) {
                if (pressed & backButton) app.back();
                else if (pressed & confirmButton) app.activate();
                else if (pressed & PSP_CTRL_SQUARE) app.toggleLater();
                else if (pressed & PSP_CTRL_SELECT) app.startMusic();
                else if (pressed & PSP_CTRL_TRIANGLE) {
                    if (!app.detailReady()) app.retry();
                    else app.openBrowse({pspapp::BrowseKind::Space, app.detail().card.mid});
                } else if (pressed & PSP_CTRL_UP) app.moveSelection(0, -1);
                else if (pressed & PSP_CTRL_DOWN) app.moveSelection(0, 1);
                else if (pressed & PSP_CTRL_LEFT) app.moveSelection(-1, 0);
                else if (pressed & PSP_CTRL_RIGHT) app.moveSelection(1, 0);
            } else if (app.screen() == pspapp::Screen::Mine) {
                if (pressed & PSP_CTRL_SQUARE) app.communityShortcut();
                else if (pressed & backButton) app.back();
                else if (pressed & confirmButton) app.activate();
                else if (pressed & PSP_CTRL_UP) app.moveSelection(0, -1);
                else if (pressed & PSP_CTRL_DOWN) app.moveSelection(0, 1);
                else if (pressed & PSP_CTRL_LEFT) app.moveSelection(-1, 0);
                else if (pressed & PSP_CTRL_RIGHT) app.moveSelection(1, 0);
            } else {
                if (pressed & confirmButton) {
                    if (app.searchInputSelected()) {
                        const std::string keyword = ui_input_text("搜索 Bilibili", app.query());
                        if (!keyword.empty()) app.search(keyword);
                        previous = ~0u;
                    } else {
                        app.activate();
                    }
                } else if (pressed & backButton) {
                    app.back();
                } else if (pressed & PSP_CTRL_SQUARE) {
                    const std::string keyword = ui_input_text("搜索 Bilibili", app.query());
                    if (!keyword.empty()) app.search(keyword);
                    previous = ~0u;
                } else if (pressed & PSP_CTRL_TRIANGLE) {
                    if (app.tab() == pspapp::Tab::Search && app.searchView() == pspapp::SearchView::History)
                        app.removeSearchHistory();
                    else app.refresh();
                } else if (pressed & PSP_CTRL_SELECT) {
                    networkDialog();
                    app.refresh();
                    previous = ~0u;
                } else if (pressed & PSP_CTRL_LEFT) {
                    app.moveSelection(-1, 0);
                } else if (pressed & PSP_CTRL_RIGHT) {
                    app.moveSelection(1, 0);
                } else if (pressed & PSP_CTRL_UP) {
                    app.moveSelection(0, -1);
                } else if (pressed & PSP_CTRL_DOWN) {
                    app.moveSelection(0, 1);
                }
            }
        }
        if (app.communityInputPending() && !app.busy()) {
            bool confirmed = false;
            const std::string text = ui_input_text("撰写内容", app.communityDraft(), &confirmed);
            if (confirmed) app.submitCommunityInput(text);
            else app.cancelCommunityInput();
            previous = ~0u;
        }
        ui_render(app);
    }

    transfer_cancel = 1;
    app.shutdown();
    exiting = 1;
    if (callbackStart >= 0) sceKernelWaitThreadEnd(callback, nullptr);
    if (callback >= 0) sceKernelDeleteThread(callback);
    network_close();
    ui_shutdown();
    logMemory("shutdown");
    wili_log_sink_shutdown(); // writes pending lines and stops the writer thread
    wili_log_shutdown();
    sceKernelExitGame();
    return 0;
}

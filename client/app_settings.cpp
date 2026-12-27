#include "app.hpp"
#include "build_info.hpp"
#include "settings_pages.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <nlohmann/json.hpp>
#include <pspiofilemgr.h>
#include <psppower.h>
#include "services/update_curl.hpp"
#include <wili_log.h>

namespace pspapp {
namespace {
std::string readSettingsText(const char* path, size_t limit) {
    FILE* file = std::fopen(path, "rb");
    if (!file) return {};
    std::fseek(file, 0, SEEK_END);
    const long length = std::ftell(file);
    std::rewind(file);
    std::string text(length > 0 && static_cast<size_t>(length) <= limit ? length : 0, '\0');
    if (!text.empty() && std::fread(&text[0], 1, text.size(), file) != text.size()) text.clear();
    std::fclose(file);
    // Copyright files sometimes contain DOS newlines.
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    return text;
}
} // namespace

void applyLogPreferences(const Preferences& preferences) {
    // Set the base level first so a channel override is not reset by it.
    wili_log_set_files(preferences.saveLogFiles);
    if (preferences.saveLogFiles) {
        // Whole-session log, kept as wili.log and wili.log.1 (about 256 KiB each at most).
        sceIoMkdir("logs", 0777);
        wili_log_sink_start(WILI_LOG_SINK_SESSION, "logs/wili.log", 0, 256 * 1024);
    } else {
        wili_log_sink_stop(WILI_LOG_SINK_SESSION);
        wili_log_sink_stop(WILI_LOG_SINK_RUN);
    }
    wili_log_set_all(static_cast<WiliLogLevel>(preferences.logLevel));
    if (!preferences.logChannels.empty()) wili_log_configure(preferences.logChannels.c_str());
    WLOG_I(WLC_CLIENT, "log_level=%s channels=%s files=%s", logVerbosityCode(preferences.logLevel),
           preferences.logChannels.empty() ? "-" : preferences.logChannels.c_str(),
           preferences.saveLogFiles ? "on" : "off");
}

void applyCpuClockPreference(const Preferences& preferences) {
    const int cpu = validCpuClockMhz(preferences.cpuClockMhz) ? preferences.cpuClockMhz : 333;
    const int bus = cpu / 2;
    const int ret = psp_video_set_cpu_clock(cpu);
    WLOG_I(WLC_CLIENT, "cpu_clock req=%d/%d ret=%d actual=%d/%d",
           cpu, bus, ret, scePowerGetCpuClockFrequency(), scePowerGetBusClockFrequency());
}

void App::openSettings() {
    if (busy()) return;
    navigation_.push<SettingsRoute>();
    navigation_.current().focus = FocusArea::Content;
    status_ = formatText(TextId::settings_status_open, preferences_.locale,
                         {{"confirm", preferences_.confirmButton()}});
}

void App::changeSetting(int direction) {
    const size_t raw = navigation_.get<SettingsRoute>().selection;
    if (screen() != Screen::Settings || raw >= static_cast<size_t>(SettingItem::Wifi)) return;
    const auto item = static_cast<SettingItem>(raw);
    Preferences next = preferences_;
    if (!stepSettingPreference(next, item, direction)) return;
    if (!savePreferences("settings.json", next)) {
        status_ = text(TextId::settings_save_failed, preferences_.locale);
        return;
    }
    preferences_ = next;
    if (item == SettingItem::HomeStyle) {
        // Settings sits above the root, so the hub shows once this page is popped.
        hubOpen_ = preferences_.tileHome();
        hubSelection_ = 0;
    }
    if (item == SettingItem::LogLevel || item == SettingItem::LogFiles) applyLogPreferences(preferences_);
    if (item == SettingItem::CpuClock) applyCpuClockPreference(preferences_);
    status_ = item == SettingItem::PlaybackBufferFrames ? text(TextId::settings_saved_buffer, preferences_.locale)
            : item == SettingItem::SkipNonRefFrames ? text(TextId::settings_saved_skip_nonref, preferences_.locale)
            : item == SettingItem::MeBackend && activeMeBackend_ != static_cast<int>(preferences_.meBackend)
                ? text(TextId::settings_saved_me_backend, preferences_.locale)
            : item == SettingItem::CpuClock ? text(TextId::settings_saved_cpu_clock, preferences_.locale)
            : text(TextId::settings_saved, preferences_.locale);
}

bool App::setTvScale(int scaleX, int scaleY) {
    Preferences next = preferences_;
    next.tvScaleX = std::clamp(scaleX, 80, 100);
    next.tvScaleY = std::clamp(scaleY, 80, 100);
    if (!savePreferences("settings.json", next)) {
        status_ = text(TextId::settings_save_failed, preferences_.locale);
        return false;
    }
    preferences_ = next;
    status_ = text(TextId::settings_saved, preferences_.locale);
    return true;
}

namespace {
// Free bytes on the storage device that holds the package.
uint64_t packageFreeBytes() {
    struct DevInfo { unsigned maxClusters, freeClusters; int maxSectors, sectorSize, sectorCount; } info{};
    DevInfo* p = &info;
    const char* dev = client_storage_device ? client_storage_device : "ms0:";
    if (sceIoDevctl(dev, 0x02425818, &p, sizeof(p), nullptr, 0) < 0) return 0; // unknown: not enforced
    return static_cast<uint64_t>(info.freeClusters) * info.sectorCount * info.sectorSize;
}
} // namespace

void App::openUpdate() {
    if (!update_) {
        updateVersion_ = pspapp::buildVersion;
        UpdatePolicy policy;
        policy.preflight = [](std::string& reason) {
            // A power loss in the middle of the swap is what the journal is for, but do not invite it.
            if (!scePowerIsPowerOnline() && scePowerGetBatteryLifePercent() >= 0 &&
                scePowerGetBatteryLifePercent() < 30) {
                reason = "battery below 30%, connect the charger";
                return false;
            }
            return true;
        };
        policy.freeSpace = packageFreeBytes;
        update_.reset(new UpdateController(".", updateVersion_, [](const volatile bool* cancel) {
            return std::unique_ptr<UpdateTransport>(new CurlUpdateTransport("cacert.pem", cancel));
        }, policy));
    }
    update_->setSource(preferences_.updateChannel == 1 ? 1 : 0);
    navigation_.push<UpdateRoute>();
}

namespace {
struct UpdateJob { UpdateController* controller; bool install; };
UpdateJob updateJob;
} // namespace

int App::updateEntry(SceSize, void*) {
    try {
        if (updateJob.install) updateJob.controller->runInstall();
        else updateJob.controller->runCheck();
    } catch (...) {
        WLOG_E(WLC_CLIENT, "update worker threw");
    }
    return 0;
}

void App::joinUpdateThread() {
    if (updateThread_ < 0) return;
    sceKernelWaitThreadEnd(updateThread_, nullptr);
    sceKernelDeleteThread(updateThread_);
    updateThread_ = -1;
}

void App::startUpdateJob(bool install) {
    if (!update_ || updateBusy()) return;
    joinUpdateThread();
    updateJob = {update_.get(), install};
    updateThread_ = sceKernelCreateThread("wili_update", updateEntry, 0x24, 224 * 1024, PSP_THREAD_ATTR_USER, nullptr);
    if (updateThread_ < 0) { status_ = "无法启动更新线程"; return; }
    if (sceKernelStartThread(updateThread_, 0, nullptr) < 0) {
        sceKernelDeleteThread(updateThread_);
        updateThread_ = -1;
        status_ = "无法启动更新线程";
    }
}

void App::loadUpdateNotice() {
    const std::string text = readSettingsText("update.notice", 1024);
    noticeKind_.clear();
    noticeLog_.clear();
    if (text.empty()) return;
    size_t pos = 0;
    bool first = true;
    while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        const std::string line = text.substr(pos, eol - pos);
        pos = eol + 1;
        if (first) { noticeKind_ = line; first = false; }
        else if (!line.empty() && noticeLog_.size() < 4) noticeLog_.push_back(line);
    }
    if (noticeKind_ != "applied" && noticeKind_ != "failed") { // unknown or damaged: drop it
        noticeKind_.clear();
        noticeLog_.clear();
        std::remove("update.notice");
    } else {
        WLOG_I(WLC_CLIENT, "update notice: %s", noticeKind_.c_str());
    }
}

void App::dismissUpdateNotice() {
    noticeKind_.clear();
    noticeLog_.clear();
    std::remove("update.notice");
}

void App::changeUpdateChannel() {
    if (!update_ || updateBusy()) return;
    Preferences next = preferences_;
    next.updateChannel = next.updateChannel == 1 ? 0 : 1;
    if (!savePreferences("settings.json", next)) {
        status_ = text(TextId::settings_save_failed, preferences_.locale);
        return;
    }
    preferences_ = next;
    update_->setSource(preferences_.updateChannel == 1 ? 1 : 0);
}

std::string App::buildVersion() const {
    return pspapp::buildVersion;
}

// Called by App::activate for the utility pages, without changing list selection.
void App::activateUtility() {
    if (screen() == Screen::Settings) {
        if (navigation_.get<SettingsRoute>().selection < static_cast<size_t>(SettingItem::Wifi)) changeSetting();
        else if (navigation_.get<SettingsRoute>().selection == static_cast<size_t>(SettingItem::Update)) openUpdate();
        else if (navigation_.get<SettingsRoute>().selection == static_cast<size_t>(SettingItem::About)) navigation_.push<AboutRoute>();
    } else if (screen() == Screen::Update) {
        const UpdateSnapshot snap = updateSnapshot();
        if (updateBusy()) return;
        switch (snap.state) {
            case UpdateState::Available: startUpdateJob(true); break;
            case UpdateState::Ready: sceKernelExitGame(); break; // the loader swaps files on the next launch
            default:
                if (!network_ready()) { status_ = "请先连接 Wi-Fi"; return; }
                if (update_) update_->reset();
                startUpdateJob(false);
                break;
        }
    } else if (screen() == Screen::About) {
        navigation_.push<LicensesRoute>();
    } else if (screen() == Screen::Licenses) {
        const std::string path = std::string("licenses/") + settingsLicenses[navigation_.get<LicensesRoute>().selection].file;
        auto text = readSettingsText(path.c_str(), 256 * 1024);
        if (text.empty()) {
            status_ = "许可文件缺失或无法读取";
            return;
        }
        LicenseTextRoute page;
        page.text = std::move(text);
        navigation_.push(std::move(page));
    }
}
} // namespace pspapp

// Update check and self-update. The check and the download run on a background thread; the UI
// polls the job each frame. Release builds swap the new files in (Windows: the portable folder,
// renaming the running files aside; Linux: the AppImage) and restart on request.

#include "ui/app_update.h"

#include "core/app_update.h"
#include "core/changelog.h"
#include "core/log.h"
#include "core/process.h"
#include "core/storage.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#ifndef DND_APP_VERSION
#define DND_APP_VERSION "dev"
#endif

namespace MyApp {

namespace {

namespace fs = std::filesystem;

enum class Stage { Idle, Checking, UpToDate, Available, Downloading, Ready, Failed };

struct Job {
    std::atomic<bool> done{false};
    std::mutex mutex;
    std::string error;
    std::optional<dnd::AppRelease> release;
    std::vector<dnd::ChangelogEntry> changes;
    std::string restartProgram; // after an install
};

struct UpdateState {
    Stage stage = Stage::Idle;
    bool manual = false; // the user clicked "Check now": report "up to date" and errors
    std::shared_ptr<Job> job;
    dnd::AppRelease release;
    std::vector<dnd::ChangelogEntry> changes;
    std::string downloadPath; // for the progress bar
    std::string error;
    std::string restartProgram;
    bool openDialog = false;
    bool restartOnExit = false;
};

UpdateState& self() {
    static UpdateState s;
    return s;
}

long long nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string updateDir() { return dnd::userFile("update"); }

// Where this build lives and whether it can replace itself.
#ifdef DND_RELEASE_BUILD
constexpr bool kReleaseBuild = true;
#else
constexpr bool kReleaseBuild = false;
#endif

#ifndef _WIN32
std::string appImagePath() {
    const char* p = std::getenv("APPIMAGE");
    return p != nullptr ? p : "";
}
#endif

// An installed copy (#412) updates itself like the portable folder; afterwards Windows' Installed apps list should
// show the version that runs now, so the setup's uninstall entry is brought up to date on start.
void syncInstalledVersion() {
#ifdef _WIN32
    const fs::path exe = fs::u8path(dnd::executablePath());
    if (!dnd::isInstalledCopy(exe.parent_path().u8string())) return;
    HKEY key = nullptr;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, dnd::kUninstallKey, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key) != ERROR_SUCCESS)
        return;
    char current[64] = {};
    DWORD size = sizeof(current) - 1, type = 0;
    const bool read = RegQueryValueExA(key, "DisplayVersion", nullptr, &type, reinterpret_cast<BYTE*>(current),
                                       &size) == ERROR_SUCCESS;
    const std::string version = DND_APP_VERSION;
    if (!read || version != current) {
        RegSetValueExA(key, "DisplayVersion", 0, REG_SZ, reinterpret_cast<const BYTE*>(version.c_str()),
                       static_cast<DWORD>(version.size() + 1));
    }
    RegCloseKey(key);
#endif
}

bool canInstall(const dnd::AppRelease& r) {
    if (!kReleaseBuild || r.assetUrl.empty()) return false;
#ifdef _WIN32
    return !dnd::executablePath().empty();
#else
    return !appImagePath().empty();
#endif
}

void runCheck(const std::shared_ptr<Job>& job, bool testBuilds) {
    // The list of recent releases: pre-releases are taken only with Test builds on (#460).
    const std::string jsonPath = updateDir() + "/releases.json";
    std::string error = dnd::downloadFile(dnd::releasesApiUrl(), jsonPath);
    std::optional<dnd::AppRelease> release;
    std::vector<dnd::ChangelogEntry> changes;
    if (error.empty()) {
        release = dnd::parseNewestRelease(dnd::readFile(jsonPath).value_or(""), dnd::releaseAssetSuffix(), testBuilds);
        if (!release) error = "GitHub didn't list a release";
    }
    if (release && dnd::compareVersions(release->version, DND_APP_VERSION) > 0) {
        const std::string logPath = updateDir() + "/CHANGELOG.md";
        if (dnd::downloadFile(dnd::releaseChangelogUrl(release->version), logPath).empty())
            changes = dnd::changesSince(dnd::parseChangelog(dnd::readFile(logPath).value_or("")), DND_APP_VERSION,
                                        release->version);
    }
    std::lock_guard<std::mutex> lock(job->mutex);
    job->error = error;
    job->release = release;
    job->changes = std::move(changes);
    job->done = true;
}

#ifdef _WIN32
std::string installWindows(const dnd::AppRelease& r, const std::string& zip, std::string& restart) {
    const std::string extracted = updateDir() + "/extracted";
    if (auto e = dnd::extractZip(zip, extracted); !e.empty()) return e;
    // The zip holds one "DnD Toolbox" folder with the program inside.
    const fs::path exe = fs::u8path(dnd::executablePath());
    fs::path root = fs::u8path(extracted);
    std::error_code ec;
    if (!fs::exists(root / exe.filename(), ec))
        for (const auto& entry : fs::directory_iterator(root, ec))
            if (entry.is_directory(ec) && fs::exists(entry.path() / exe.filename(), ec)) root = entry.path();
    if (!fs::exists(root / exe.filename(), ec)) return "the download doesn't contain " + exe.filename().u8string();
    if (auto e = dnd::installUpdateFiles(root.u8string(), exe.parent_path().u8string(), updateDir() + "/old-files.txt");
        !e.empty())
        return e;
    fs::remove_all(fs::u8path(extracted), ec);
    fs::remove(fs::u8path(zip), ec);
    restart = exe.u8string();
    dnd::log::info("Update: installed " + r.version + " into " + exe.parent_path().u8string());
    return "";
}

#else
std::string installAppImage(const dnd::AppRelease& r, const std::string& download, std::string& restart) {
    const fs::path target = fs::u8path(appImagePath());
    std::error_code ec;
    fs::permissions(fs::u8path(download),
                    fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec | fs::perms::others_read |
                        fs::perms::others_exec,
                    ec);
    fs::rename(fs::u8path(download), target, ec); // the running AppImage keeps its old copy open
    if (ec) return "couldn't replace " + target.u8string() + " (" + ec.message() + ")";
    restart = target.u8string();
    dnd::log::info("Update: installed " + r.version + " as " + target.u8string());
    return "";
}

#endif

void runInstall(const std::shared_ptr<Job>& job, const dnd::AppRelease& r, const std::string& download) {
    std::string restart;
    std::string error = dnd::downloadFile(r.assetUrl, download);
#ifdef _WIN32
    if (error.empty()) error = installWindows(r, download, restart);
#else
    if (error.empty()) error = installAppImage(r, download, restart);
#endif
    std::lock_guard<std::mutex> lock(job->mutex);
    job->error = error;
    job->restartProgram = restart;
    job->done = true;
}

void startCheck(bool manual) {
    UpdateState& s = self();
    if (s.stage == Stage::Checking || s.stage == Stage::Downloading || s.stage == Stage::Ready) return;
    s.manual = manual;
    s.stage = Stage::Checking;
    s.job = std::make_shared<Job>();
    std::thread(runCheck, s.job, settings().testBuilds).detach();
}

void startInstall() {
    UpdateState& s = self();
    if (s.stage != Stage::Available) return;
#ifdef _WIN32
    s.downloadPath = updateDir() + "/" + s.release.assetName;
#else
    s.downloadPath = appImagePath() + ".download"; // same folder, so the swap is a rename
#endif
    s.stage = Stage::Downloading;
    s.job = std::make_shared<Job>();
    std::thread(runInstall, s.job, s.release, s.downloadPath).detach();
}

void finishJob() {
    UpdateState& s = self();
    if (!s.job || !s.job->done) return;
    const auto job = std::move(s.job);
    std::lock_guard<std::mutex> lock(job->mutex);
    if (s.stage == Stage::Checking) {
        if (!job->error.empty()) {
            s.stage = Stage::Failed;
            s.error = job->error;
            dnd::log::warning("Update check failed: " + job->error);
            if (s.manual) Toast("Couldn't check for updates: " + job->error, ToastKind::Error);
            return;
        }
        s.release = *job->release;
        s.changes = job->changes;
        if (dnd::compareVersions(s.release.version, DND_APP_VERSION) > 0) {
            s.stage = Stage::Available;
            dnd::log::info("Update available: " + s.release.version);
            if (s.manual) s.openDialog = true;
        } else {
            s.stage = Stage::UpToDate;
            if (s.manual)
                Toast(std::string("DnD Toolbox is up to date (v") + DND_APP_VERSION + ")", ToastKind::Success);
        }
        return;
    }
    if (s.stage == Stage::Downloading) {
        if (!job->error.empty()) {
            s.stage = Stage::Available; // can try again
            s.error = job->error;
            dnd::log::warning("Update failed: " + job->error);
            Toast("Couldn't install the update: " + job->error, ToastKind::Error);
            return;
        }
        s.stage = Stage::Ready;
        s.error.clear();
        s.restartProgram = job->restartProgram;
        s.openDialog = true;
    }
}

float downloadProgress() {
    const UpdateState& s = self();
    if (s.release.assetSize <= 0) return 0.0f;
    std::error_code ec;
    const auto size = fs::file_size(fs::u8path(s.downloadPath), ec);
    return ec ? 0.0f : std::min(1.0f, static_cast<float>(size) / static_cast<float>(s.release.assetSize));
}

void restartNow() {
    UpdateState& s = self();
    s.restartOnExit = true;
    RequestQuit();
}

void DrawDialog(ToolContext& ctx) {
    UpdateState& s = self();
    if (s.openDialog) {
        ImGui::OpenPopup("Update available");
        s.openDialog = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(580 * ctx.dpiScale, 480 * ctx.dpiScale), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Update available", nullptr, ImGuiWindowFlags_NoSavedSettings)) return;
    const Palette& p = palette();
    if (s.stage == Stage::Ready)
        ImGui::TextWrapped("Version %s is installed. Restart DnD Toolbox to use it.", s.release.version.c_str());
    else
        ImGui::TextWrapped("DnD Toolbox %s is out (you have v%s).", s.release.version.c_str(), DND_APP_VERSION);

    const float buttons = ImGui::GetFrameHeightWithSpacing() * 2 + ImGui::GetStyle().ItemSpacing.y;
    ui::BeginPanel("changes", ImVec2(0, -buttons));
    if (s.changes.empty())
        ui::WrapText(p.textMuted, "The list of changes couldn't be loaded; it's on the release page.");
    else
        DrawChangelog(s.changes);
    ui::EndPanel();

    const ImVec2 button(170 * ctx.dpiScale, 0);
    if (s.stage == Stage::Downloading) {
        ImGui::TextColored(p.textMuted, "Downloading %s...", s.release.assetName.c_str());
        ImGui::ProgressBar(downloadProgress(), ImVec2(-1, 0));
    } else if (s.stage == Stage::Ready) {
        ImGui::Spacing();
        if (ui::Button(ICON_FA_ROTATE "  Restart now", button)) restartNow();
        ImGui::SameLine();
        if (ui::Button("Later", button)) ImGui::CloseCurrentPopup();
    } else {
        if (!s.error.empty())
            ImGui::TextColored(p.danger, "Last try failed: %s", s.error.c_str());
        else
            ImGui::Spacing();
        if (canInstall(s.release)) {
            if (ui::Button(ICON_FA_DOWNLOAD "  Download and install", button)) startInstall();
            ui::Tooltip("Downloads the new version and swaps it in; it starts the next time you open the app.");
        } else if (ui::Button(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  Open release page", button)) {
            OpenExternal(s.release.pageUrl);
        }
        ImGui::SameLine();
        if (ui::Button("Later", button)) ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace

void AppUpdateTick(ToolContext& ctx) {
    UpdateState& s = self();
    static bool started = false;
    if (!started) {
        started = true;
        if (kReleaseBuild && !IsScreenshotMode()) {
            dnd::removeOldUpdateFiles(updateDir() + "/old-files.txt");
            syncInstalledVersion();
        }
    }
    // The daily check runs only in release builds, so development builds stay offline.
    if (kReleaseBuild && !IsScreenshotMode() && s.stage == Stage::Idle && ctx.settings.autoUpdateCheck &&
        dnd::updateCheckDue(ctx.settings.lastUpdateCheck, nowSeconds())) {
        ctx.settings.lastUpdateCheck = nowSeconds();
        saveSettings();
        startCheck(false);
    }
    finishJob();
    DrawDialog(ctx);
}

void DrawUpdateStatus() {
    UpdateState& s = self();
    const char* label = nullptr;
    if (s.stage == Stage::Available)
        label = ICON_FA_CIRCLE_UP "  Update available";
    else if (s.stage == Stage::Downloading)
        label = ICON_FA_DOWNLOAD "  Downloading update";
    else if (s.stage == Stage::Ready)
        label = ICON_FA_ROTATE "  Restart to update";
    if (label == nullptr) return;
    ImGui::SameLine(0, 24);
    ImGui::PushStyleColor(ImGuiCol_Text, palette().accent);
    if (ui::Selectable(label, false, ImGuiSelectableFlags_None, ImVec2(ImGui::CalcTextSize(label).x, 0)))
        s.openDialog = true;
    ImGui::PopStyleColor();
    ui::Tooltip(("Version " + s.release.version + ": see what's new").c_str());
}

void DrawUpdateSettings(ToolContext& ctx) {
    UpdateState& s = self();
    const Palette& p = palette();
    // Test builds (#460): release candidates before 1.0 (and later), offered only to those who ask.
    if (ImGui::Checkbox("Test builds", &ctx.settings.testBuilds)) {
        saveSettings();
        if (s.stage == Stage::UpToDate || s.stage == Stage::Available || s.stage == Stage::Failed)
            s.stage = Stage::Idle;
    }
    ui::Tooltip("Also offer release candidates (like 1.0.0-rc.1) to try new versions before they're released. They "
                "may have bugs: Report a problem helps. Turning it off waits for the next full release.");
    if (dnd::isDevelopmentBuild(DND_APP_VERSION))
        ui::WrapText(p.warning, std::string(ICON_FA_FLASK "  This is a development build (") + DND_APP_VERSION +
                                    "), made on your own computer. It doesn't update itself: Check now shows the "
                                    "newest release.");
    if (dnd::isTestBuild(DND_APP_VERSION))
        ui::WrapText(p.warning, std::string(ICON_FA_FLASK "  This is a test build (") + DND_APP_VERSION +
                                    "). Thanks for trying it!");
    if (ImGui::Checkbox("Check for updates once a day", &ctx.settings.autoUpdateCheck)) saveSettings();
    if (!kReleaseBuild) ui::Tooltip("Only release builds check automatically.");
    ImGui::SameLine();
    ImGui::BeginDisabled(s.stage == Stage::Checking || s.stage == Stage::Downloading);
    if (ui::Button(ICON_FA_ROTATE "  Check now")) startCheck(true);
    ImGui::EndDisabled();
    ImGui::SameLine();
    switch (s.stage) {
    case Stage::Checking: ImGui::TextColored(p.textMuted, "Checking..."); break;
    case Stage::UpToDate: ImGui::TextColored(p.success, "Up to date"); break;
    case Stage::Failed: ImGui::TextColored(p.warning, "Couldn't check: %s", s.error.c_str()); break;
    case Stage::Available:
    case Stage::Downloading:
    case Stage::Ready:
        if (ImGui::SmallButton(("Version " + s.release.version + " is out").c_str())) s.openDialog = true;
        break;
    case Stage::Idle: break;
    }
}

std::string TakeRestartProgram() {
    UpdateState& s = self();
    if (!s.restartOnExit) return "";
    s.restartOnExit = false;
    return s.restartProgram;
}

} // namespace MyApp

// Internet sharing: downloads cloudflared on first use (after asking), runs a quick tunnel to the
// Player View server and shows its public link. It stops with network sharing.

#include "ui/internet_share.h"

#include "core/log.h"
#include "core/process.h"
#include "core/storage.h"
#include "core/tunnel.h"
#include "core/user_paths.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

namespace MyApp {

namespace {

enum class Stage { Off, Downloading, Starting, Running };

struct Download {
    std::atomic<bool> done{false};
    std::mutex mutex;
    std::string error;
};

struct InternetState {
    Stage stage = Stage::Off;
    std::shared_ptr<Download> download;
    dnd::BackgroundProcess process;
    int port = 0;
    std::string code;
    std::string address; // https://....trycloudflare.com
    double startedAt = 0;
    double nextCheck = 0;
};

InternetState& self() {
    static InternetState s;
    return s;
}

std::string program() {
#ifdef _WIN32
    return dnd::userFile("cloudflared/cloudflared.exe");
#else
    return dnd::userFile("cloudflared/cloudflared");
#endif
}

std::string logPath() { return dnd::userFile("cloudflared/tunnel.log"); }

bool installed() {
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::u8path(program()), ec);
}

void launch(InternetState& s) {
    std::error_code ec;
    std::filesystem::remove(std::filesystem::u8path(logPath()), ec);
    if (!s.process.start(dnd::cloudflaredCommand(program(), s.port), logPath())) {
        Toast("Couldn't start cloudflared", ToastKind::Error);
        s.stage = Stage::Off;
        return;
    }
    s.stage = Stage::Starting;
    s.startedAt = ImGui::GetTime();
    dnd::log::info("Internet sharing: starting a Cloudflare quick tunnel to port " + std::to_string(s.port));
}

void startDownload(InternetState& s) {
    const std::string url = dnd::cloudflaredDownloadUrl();
    if (url.empty()) {
        Toast("Internet sharing isn't available on this system", ToastKind::Error);
        return;
    }
    auto job = std::make_shared<Download>();
    s.download = job;
    s.stage = Stage::Downloading;
    std::thread([job, url, target = program()] {
        const std::string temp = target + ".part";
        std::string error = dnd::downloadFile(url, temp);
        std::error_code ec;
        if (error.empty()) {
            std::filesystem::rename(std::filesystem::u8path(temp), std::filesystem::u8path(target), ec);
            if (ec) error = ec.message();
#ifndef _WIN32
            std::filesystem::permissions(std::filesystem::u8path(target), std::filesystem::perms::owner_exec,
                                         std::filesystem::perm_options::add, ec);
#endif
        }
        {
            const std::lock_guard<std::mutex> lock(job->mutex);
            job->error = error;
        }
        job->done = true;
    }).detach();
}

void turnOn(int port, const std::string& code) {
    InternetState& s = self();
    s.port = port;
    s.code = code;
    s.address.clear();
    if (installed()) {
        launch(s);
        return;
    }
    ui::RequestConfirm("Download cloudflared?",
                       "Internet sharing uses Cloudflare's free cloudflared tool (about 40 MB, from Cloudflare's "
                       "GitHub releases). It's saved in the app's settings folder and only runs while you share.",
                       "Download", [] { startDownload(self()); });
}

} // namespace

void StopInternetSharing() {
    InternetState& s = self();
    if (s.stage == Stage::Off) return;
    s.process.stop();
    if (s.stage == Stage::Running) dnd::log::info("Internet sharing stopped");
    s.stage = Stage::Off;
    s.address.clear();
}

void InternetSharingTick() {
    InternetState& s = self();
    if (s.stage == Stage::Downloading && s.download && s.download->done) {
        std::string error;
        {
            const std::lock_guard<std::mutex> lock(s.download->mutex);
            error = s.download->error;
        }
        s.download.reset();
        if (!error.empty()) {
            Toast("Couldn't download cloudflared: " + error, ToastKind::Error);
            s.stage = Stage::Off;
        } else {
            launch(s);
        }
    }
    if (s.stage != Stage::Starting && s.stage != Stage::Running) return;
    const double now = ImGui::GetTime();
    if (now < s.nextCheck) return;
    s.nextCheck = now + 0.5;
    if (!s.process.running()) {
        const std::string reason = dnd::tunnelFailureFromLog(dnd::readFile(logPath()).value_or(""));
        Toast("Internet sharing stopped: " + (reason.empty() ? "cloudflared closed (see " + logPath() + ")" : reason),
              ToastKind::Error);
        s.stage = Stage::Off;
        s.address.clear();
        return;
    }
    if (s.stage == Stage::Starting) {
        if (const auto log = dnd::readFile(logPath()))
            if (const auto address = dnd::tunnelAddressFromLog(*log)) {
                s.address = *address;
                s.stage = Stage::Running;
                dnd::log::info("Internet sharing on " + s.address);
                Toast("The Player View is online: copy the link for your players", ToastKind::Success);
            }
        if (s.stage == Stage::Starting && now - s.startedAt > 45.0) {
            Toast("Cloudflare didn't give a link in time: try again", ToastKind::Error);
            StopInternetSharing();
        }
    }
}

void DrawInternetSharing(int port, const std::string& code) {
    InternetState& s = self();
    const Palette& p = palette();
    bool on = s.stage != Stage::Off;
    if (ImGui::Checkbox("Also share over the internet", &on)) {
        if (on)
            turnOn(port, code);
        else
            StopInternetSharing();
    }
    ui::Tooltip("For players at home: Cloudflare gives a random public link (no account needed). Anyone with the "
                "link can see the Player View. It stops when you stop sharing or close the app; each session gets "
                "a new link.");
    if (s.stage == Stage::Running && (s.port != port || s.code != code)) StopInternetSharing(); // sharing restarted
    switch (s.stage) {
    case Stage::Off: break;
    case Stage::Downloading: ImGui::TextColored(p.textMuted, "Downloading cloudflared..."); break;
    case Stage::Starting: ImGui::TextColored(p.textMuted, "Asking Cloudflare for a link..."); break;
    case Stage::Running: {
        const std::string url = s.address + "/" + s.code + "/";
        ImGui::TextColored(p.accent, "%s", url.c_str());
        ImGui::SameLine();
        ui::CopyButton("copy_internet", url, "Copy the internet link");
        ImGui::TextColored(p.textMuted, "Send this link to players at home (e.g. in Discord).");
        break;
    }
    }
}

std::string InternetSharingBaseUrl() {
    const InternetState& s = self();
    return s.stage == Stage::Running && !s.address.empty() ? s.address + "/" : "";
}

} // namespace MyApp

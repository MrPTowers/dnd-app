// TaleSpire Symbiote link: the per-session switch, pairing code, install button and event
// dispatch. The protocol and server are in core/symbiote_link.

#include "ui/symbiote.h"

#include "core/calendar.h"
#include "core/config.h"
#include "core/log.h"
#include "core/storage.h"
#include "core/symbiote_link.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <cstdlib>
#include <filesystem>
#include <map>
#include <vector>

namespace MyApp {

static void StartSymbioteLink(); // this session only
static void StopSymbioteLink();
static void DispatchSymbioteEvent(const std::string& json); // runs the handlers for one event

namespace {

struct SymbioteState {
    dnd::SymbioteLink link;
    std::map<std::string, std::vector<std::function<void(const nlohmann::json&)>>> handlers;
    std::vector<std::pair<std::string, std::function<nlohmann::json()>>> state;
    double nextState = 0;
    bool wasConnected = false;
};

SymbioteState& self() {
    static SymbioteState s;
    return s;
}

const std::string& token() {
    if (settings().symbioteToken.empty()) {
        settings().symbioteToken = dnd::newSymbioteToken();
        saveSettings();
    }
    return settings().symbioteToken;
}

// Where TaleSpire looks for Symbiotes ("" when not on Windows or TaleSpire isn't installed).
std::filesystem::path taleSpireSymbiotesDir() {
#ifdef _WIN32
    const char* profile = std::getenv("USERPROFILE");
    if (!profile) return {};
    const auto dir =
        std::filesystem::u8path(profile) / "AppData" / "LocalLow" / "BouncyRock Entertainment" / "TaleSpire";
    std::error_code ec;
    return std::filesystem::is_directory(dir, ec) ? dir / "Symbiotes" : std::filesystem::path();
#else
    return {};
#endif
}

std::filesystem::path bundledSymbiote() { return std::filesystem::u8path(dnd::resolveAssetPath("talespire-symbiote")); }
std::filesystem::path bundledPlayerSymbiote() {
    return std::filesystem::u8path(dnd::resolveAssetPath("talespire-player-symbiote"));
}

void install(const std::filesystem::path& source = bundledSymbiote(), const char* name = "DnD Toolbox") {
    const auto target = taleSpireSymbiotesDir() / name;
    std::error_code ec;
    std::filesystem::create_directories(target, ec);
    if (!ec)
        std::filesystem::copy(
            source, target,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        Toast("Couldn't install the Symbiote: " + ec.message(), ToastKind::Error);
        return;
    }
    dnd::log::info("Installed the TaleSpire Symbiote in " + target.u8string());
    Toast(std::string("Symbiote installed. Open \"") + name + "\" from TaleSpire's Symbiotes panel.",
          ToastKind::Success);
}

} // namespace

bool SymbioteListening() { return self().link.running(); }

bool SymbioteConnected() {
    const double since = self().link.secondsSinceContact();
    return self().link.running() && since >= 0 && since < 5.0;
}

void StartSymbioteLink() {
    std::string error;
    if (!self().link.start(token(), error)) Toast("Couldn't start the Symbiote link: " + error, ToastKind::Error);
}

void StopSymbioteLink() { self().link.stop(); }

void SetSymbioteMapPicture(std::string png) { self().link.setMapPicture(std::move(png)); }

void OnSymbioteEvent(const std::string& type, std::function<void(const nlohmann::json&)> handler) {
    self().handlers[type].push_back(std::move(handler));
}

void AddSymbioteState(const std::string& key, std::function<nlohmann::json()> build) {
    self().state.emplace_back(key, std::move(build));
}

void DispatchSymbioteEvent(const std::string& text) {
    const nlohmann::json event = nlohmann::json::parse(text, nullptr, false);
    if (!event.is_object() || !event.contains("type") || !event["type"].is_string()) return;
    const auto found = self().handlers.find(event["type"].get<std::string>());
    if (found == self().handlers.end()) return;
    for (const auto& handler : found->second) handler(event);
}

void SymbioteTick() {
    SymbioteState& s = self();
    if (!s.link.running()) return;
    for (const std::string& text : s.link.takeEvents()) DispatchSymbioteEvent(text);
    const bool connected = SymbioteConnected();
    if (connected != s.wasConnected) {
        s.wasConnected = connected;
        Toast(connected ? "TaleSpire Symbiote connected" : "TaleSpire Symbiote disconnected",
              connected ? ToastKind::Success : ToastKind::Info);
    }
    const double now = ImGui::GetTime();
    if (now < s.nextState) return;
    s.nextState = now + 0.5;
    nlohmann::json state = {{"app", "DnD Toolbox"}, {"version", DND_APP_VERSION}};
    // The Symbiote the app ships (#458): an older one installed in TaleSpire says so.
    static const std::string shipped = [] {
        const auto text = dnd::readFile((bundledSymbiote() / "manifest.json").u8string());
        if (!text) return std::string();
        const auto j = nlohmann::json::parse(*text, nullptr, false);
        return j.is_object() ? j.value("version", std::string()) : std::string();
    }();
    if (!shipped.empty()) state["symbioteVersion"] = shipped;
    // The campaign's in-game date and time for the Symbiote's header (#458).
    if (WorldCalendar().valid() && campaigns().active())
        state["gameDate"] = dnd::formatGameTime(CampaignGameTime(), WorldCalendar());
    for (const auto& [key, build] : s.state) state[key] = build();
    s.link.setState(state.dump());
}

void DrawSymbioteStatus() {
    if (!SymbioteListening()) return;
    const Palette& p = palette();
    const bool connected = SymbioteConnected();
    ImGui::TextColored(connected ? p.success : p.textMuted, ICON_FA_DICE_D20 "  %s",
                       connected ? "TaleSpire connected" : "Waiting for TaleSpire");
    ui::Tooltip("The DnD Toolbox Symbiote (Settings, TaleSpire Symbiote)");
}

void DrawSymbioteSettings() {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("The DnD Toolbox Symbiote runs inside TaleSpire and talks to this app. Only programs on this "
                       "computer can reach it, and only with the pairing code.");
    ImGui::PopStyleColor();
    ImGui::Spacing();

    bool on = SymbioteListening();
    if (ImGui::Checkbox("Connect to the Symbiote this session", &on)) {
        if (on)
            StartSymbioteLink();
        else
            StopSymbioteLink();
    }
    if (SymbioteListening()) {
        ImGui::SameLine(0, 16);
        const double since = self().link.secondsSinceContact();
        if (SymbioteConnected())
            ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK "  Connected");
        else if (since < 0)
            ui::WrapText(p.textMuted, "Waiting: open DnD Toolbox in TaleSpire's Symbiotes panel");
        else
            ImGui::TextColored(p.warning, ICON_FA_TRIANGLE_EXCLAMATION "  Last heard from %.0f s ago", since);
    }

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Pairing code");
    ImGui::SameLine();
    ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.15f);
    ImGui::TextColored(p.accent, "%s", token().c_str());
    ImGui::PopFont();
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_COPY, "##copy_token")) {
        ImGui::SetClipboardText(token().c_str());
        Toast("Pairing code copied", ToastKind::Success);
    }
    ui::Tooltip("Paste this into the Symbiote the first time you open it");
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_ROTATE, "##new_token"))
        ui::RequestConfirm("Make a new pairing code?", "The Symbiote will need the new code before it can connect.",
                           "New code", [] {
                               settings().symbioteToken = dnd::newSymbioteToken();
                               saveSettings();
                               if (SymbioteListening()) {
                                   StopSymbioteLink();
                                   StartSymbioteLink();
                               }
                           });
    ui::Tooltip("Make a new pairing code (the old one stops working)");

    ImGui::Spacing();
    const auto target = taleSpireSymbiotesDir();
    ImGui::BeginDisabled(target.empty());
    if (ui::Button(ICON_FA_DOWNLOAD "  Install in TaleSpire")) install();
    ImGui::EndDisabled();
    if (target.empty())
        ui::Tooltip("TaleSpire wasn't found on this computer: copy the Symbiote folder by hand");
    else
        ui::Tooltip(("Copies the Symbiote to " + (target / "DnD Toolbox").u8string()).c_str());
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FOLDER_OPEN "  Show the Symbiote folder"));
    if (ui::Button(ICON_FA_FOLDER_OPEN "  Show the Symbiote folder")) OpenExternal(bundledSymbiote().u8string());
    ui::Tooltip("To install by hand, copy this folder into TaleSpire's Symbiotes folder");
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("In TaleSpire, turn Symbiotes on in the settings, then open DnD Toolbox from the Symbiotes "
                       "panel. Reinstall after updating the app.");
    ImGui::PopStyleColor();

    ImGui::Spacing();
    ImGui::SeparatorText("For players");
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("The DnD Toolbox Player Symbiote shows a player's sheet inside TaleSpire, and rolls made on it "
                       "land in TaleSpire's dice tray as that player. Players download it from the release page (no "
                       "app needed), put it in their Symbiotes folder and paste their player link once.");
    ImGui::PopStyleColor();
    if (ui::Button(ICON_FA_COPY "  Copy the download link")) {
        ImGui::SetClipboardText("https://github.com/MrPTowers/dnd-app/releases/latest");
        Toast("Download link copied: players want the DnD-Toolbox-Player-Symbiote zip", ToastKind::Success);
    }
    ui::Tooltip("The latest release page; the Player Symbiote is the zip named DnD-Toolbox-Player-Symbiote");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FOLDER_OPEN "  Show the player Symbiote folder"));
    if (ui::Button(ICON_FA_FOLDER_OPEN "  Show the player Symbiote folder"))
        OpenExternal(bundledPlayerSymbiote().u8string());
    ui::Tooltip("To send it yourself, zip this folder");
    if (!target.empty()) {
        ImGui::SameLine();
        if (ui::Button(ICON_FA_DOWNLOAD "  Install it here")) install(bundledPlayerSymbiote(), "DnD Toolbox Player");
        ui::Tooltip("Installs the player Symbiote in your TaleSpire too, to try it");
    }
}

} // namespace MyApp

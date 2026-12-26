// "New campaign" (#440): a campaign in the same world, made from the Campaign page's campaign lists.

#include "core/calendar.h"
#include "core/new_campaign.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace MyApp {

namespace {
struct NewCampaignState {
    bool open = false;
    std::string name;
    std::string parent; // where it goes ("Sagar/Campaigns")
    std::string from;   // the open campaign ("" = none)
    bool copySettings = true;
    bool sameWorld = true;
    std::vector<std::pair<std::string, bool>> characters; // the open campaign's, picked or not
};
NewCampaignState& st() {
    static NewCampaignState s;
    return s;
}
} // namespace

std::vector<std::string> CampaignCharacterFiles() {
    std::vector<std::string> out;
    if (!campaigns().active()) return out;
    std::error_code ec;
    const std::filesystem::path dir = std::filesystem::u8path(campaigns().campaign->dataDir()) / "Characters";
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.is_regular_file() && e.path().extension() == ".json") out.push_back(e.path().stem().u8string());
    std::sort(out.begin(), out.end());
    return out;
}

void OpenNewCampaignDialog(const std::string& parent) {
    NewCampaignState& s = st();
    CampaignStore& store = campaigns();
    s = {};
    s.open = true;
    s.from = store.active() ? store.campaign->folder() : "";
    // Its world: the open campaign's, else the first campaign found's.
    const std::string ref = !s.from.empty() ? s.from : store.campaignFolders.empty() ? "" : store.campaignFolders[0];
    s.parent = ref.empty() ? "Campaigns" : dnd::campaignsFolderOf(ref);
    if (!parent.empty()) {
        s.sameWorld = s.from.empty() || s.parent == parent;
        s.parent = parent;
    }
    for (auto& name : CampaignCharacterFiles()) s.characters.emplace_back(std::move(name), false);
}

void DrawNewCampaignDialog() {
    NewCampaignState& s = st();
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    static const char* kId = "New campaign";
    if (s.open) {
        ImGui::OpenPopup(kId);
        s.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(vp->WorkSize.x * 0.9f, em * 30), 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(kId, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    const std::string world = dnd::worldNameOf(s.parent);
    ui::WrapText(p.textMuted, "A new campaign" + (world.empty() ? std::string() : " in " + world) +
                                  ". The world's calendar, timeline, factions, homebrew and shared notes are shared "
                                  "with it already.");
    ImGui::Spacing();
    ui::FitTextColored(p.textMuted, "Name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    const bool enter =
        ImGui::InputTextWithHint("##name", "The Next Adventure", &s.name, ImGuiInputTextFlags_EnterReturnsTrue);
    std::string why;
    const bool valid = dnd::validCampaignName(s.name, &why);
    const std::string folder = s.parent.empty() ? s.name : s.parent + "/" + s.name;
    const bool taken = valid && std::filesystem::exists(std::filesystem::u8path(settings().vaultPath) /
                                                        std::filesystem::u8path(folder));
    if (!s.name.empty() && !valid)
        ui::WrapText(p.danger, why + ".");
    else if (taken)
        ui::WrapText(p.danger, "There's already a folder called \"" + s.name + "\" there.");
    else
        ui::WrapText(p.textMuted, "Made in " + (s.parent.empty() ? std::string("the vault") : s.parent) +
                                      ", with PCs, Sessions and Misc Docs folders and Session Prep and Future Plans "
                                      "notes.");
    if (!s.from.empty()) {
        ImGui::Spacing();
        ui::SectionLabel(("From " + campaigns().campaign->name()).c_str());
        ImGui::Checkbox("Campaign settings", &s.copySettings);
        ui::Tooltip("Crit rule, leveling, encumbrance, downtime, weather, note folders, dice macros and the player "
                    "page's house rules and links");
        if (!s.characters.empty()) {
            ui::FitTextColored(p.textMuted, "Characters to bring along (each gets a new player link)");
            for (auto& [name, picked] : s.characters) {
                ui::FlowSameLine(ImGui::GetFrameHeight() + ImGui::CalcTextSize(name.c_str()).x + em * 1.5f);
                ImGui::Checkbox(name.c_str(), &picked);
            }
        }
    }
    ImGui::Spacing();
    bool close = false;
    ImGui::BeginDisabled(!valid || taken);
    if (ui::PrimaryButton(ICON_FA_PLUS "  Create and open") || (enter && valid && !taken)) {
        dnd::NewCampaign spec;
        spec.parent = s.parent;
        spec.name = s.name;
        spec.from = s.from;
        spec.copySettings = s.copySettings && !s.from.empty();
        for (const auto& [name, picked] : s.characters)
            if (picked) spec.characters.push_back(name);
        if (s.sameWorld && !s.from.empty() && !campaigns().campaign->property("game-date").empty())
            spec.gameDate = dnd::gameTimeToString(CampaignGameTime()); // the world's date carries on
        std::string error;
        const std::string made = dnd::createCampaign(settings().vaultPath, spec, &error);
        if (made.empty()) {
            Toast("Couldn't make the campaign: " + error, ToastKind::Error);
        } else {
            close = true;
            if (campaigns().open(made, true)) Toast("Made and opened " + s.name, ToastKind::Success);
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) close = true;
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace MyApp

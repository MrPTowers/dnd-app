// "New world" (#441): a world folder with its folders, a timeline, a calendar when wanted, and its first campaign.

#include "core/new_campaign.h"
#include "core/new_world.h"
#include "core/world_homebrew.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace MyApp {

namespace {
struct NewWorldState {
    bool open = false;
    dnd::NewWorld world;
    bool nameMonths = false; // open the calendar editor afterwards
    std::string campaign;    // "" = none yet
    std::string from;        // the open campaign ("" = none)
    bool copySettings = true;
    std::vector<std::pair<std::string, bool>> characters;
};
NewWorldState& st() {
    static NewWorldState s;
    return s;
}

void number(const char* label, int* value, int most) {
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding(); // keeps the three level
    ui::FitTextColored(palette().textMuted, label);
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::PushID(label);
    if (ui::InputInt("##n", value)) *value = std::clamp(*value, 1, most);
    ImGui::PopID();
}

void create(ToolContext& ctx, NewWorldState& s, bool& close) {
    std::string error;
    const std::string& root = settings().vaultPath;
    if (!dnd::createWorld(root, s.world, &error)) {
        Toast("Couldn't make the world: " + error, ToastKind::Error);
        return;
    }
    close = true;
    std::string made;
    if (!s.campaign.empty()) {
        dnd::NewCampaign spec;
        spec.parent = s.world.name + "/Campaigns";
        spec.name = s.campaign;
        spec.from = s.from;
        spec.copySettings = s.copySettings && !s.from.empty();
        for (const auto& [name, picked] : s.characters)
            if (picked) spec.characters.push_back(name);
        made = dnd::createCampaign(root, spec, &error);
        if (made.empty()) Toast("Made " + s.world.name + ", but not its campaign: " + error, ToastKind::Error);
    }
    campaigns().refreshVault();
    vaultStore().refreshSoon();
    if (made.empty()) {
        if (s.campaign.empty()) Toast("Made " + s.world.name, ToastKind::Success);
        return;
    }
    if (!campaigns().open(made, true)) return;
    Toast("Made " + s.world.name + " and opened " + s.campaign, ToastKind::Success);
    if (s.world.withCalendar && s.nameMonths) {
        OpenCalendarEditor();
        ctx.navigate("world");
    }
}
} // namespace

void DrawNewWorldCalendar(dnd::NewWorld& world) {
    ImGui::Checkbox("Make a calendar", &world.withCalendar);
    ui::Tooltip("Without one, the in-game date, the calendar and the timeline's dates stay off until you add one");
    if (world.withCalendar) {
        dnd::NewWorldCalendar& c = world.calendar;
        if (ImGui::BeginTable("##numbers", 3, ImGuiTableFlags_SizingStretchSame)) {
            number("Months", &c.months, dnd::kMostNewMonths);
            number("Days each", &c.daysPerMonth, dnd::kMostNewMonthDays);
            number("Days a week", &c.weekdays, dnd::kMostNewWeekdays);
            ImGui::EndTable();
        }
        ui::WrapText(palette().textMuted, "They start as \"Month 1\" and \"Day 1\". Name them in the calendar editor.");
    }
}

void OpenNewWorldDialog() {
    NewWorldState& s = st();
    const CampaignStore& store = campaigns();
    s = {};
    s.open = true;
    s.world.withCalendar = true;
    if (!store.active()) return;
    s.from = store.campaign->folder();
    for (auto& name : CampaignCharacterFiles()) s.characters.emplace_back(std::move(name), false);
}

void DrawNewWorldDialog(ToolContext& ctx) {
    NewWorldState& s = st();
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    static const char* kId = "New world";
    if (s.open) {
        ImGui::OpenPopup(kId);
        s.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    const float width = std::min(vp->WorkSize.x * 0.9f, em * 32);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, vp->WorkSize.y * 0.9f));
    if (!ImGui::BeginPopupModal(kId, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ui::WrapText(p.textMuted, "A new world folder in this vault, with its own calendar, timeline, characters, places, "
                              "lore and maps. Your other worlds stay as they are.");
    ImGui::Spacing();
    ui::FitTextColored(p.textMuted, "Name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    bool enter = ImGui::InputTextWithHint("##name", "My World", &s.world.name, ImGuiInputTextFlags_EnterReturnsTrue);
    std::string why;
    const auto exists = [](const std::string& rel) {
        std::error_code ec;
        return std::filesystem::exists(std::filesystem::u8path(settings().vaultPath) / std::filesystem::u8path(rel),
                                       ec);
    };
    bool valid = dnd::validWorldName(s.world.name, &why);
    if (valid && exists(s.world.name)) {
        valid = false;
        why = "There's already a folder called \"" + s.world.name + "\"";
    }
    if (!s.world.name.empty() && !valid) ui::WrapText(p.danger, why + ".");

    ImGui::Spacing();
    ui::SectionLabel("Calendar");
    DrawNewWorldCalendar(s.world);

    ImGui::Spacing();
    ui::SectionLabel("First campaign");
    ImGui::SetNextItemWidth(-FLT_MIN);
    enter |= ImGui::InputTextWithHint("##campaign", "Its name, or leave it empty to add one later", &s.campaign,
                                      ImGuiInputTextFlags_EnterReturnsTrue);
    const bool campaign = !s.campaign.empty();
    const bool campaignValid = !campaign || dnd::validCampaignName(s.campaign, &why);
    if (!campaignValid) ui::WrapText(p.danger, why + ".");
    if (campaign && s.world.withCalendar) {
        ImGui::Checkbox("Open the calendar editor next", &s.nameMonths);
        ui::Tooltip("To name the months and weekdays");
    }

    s.world.homebrewFrom = CurrentWorldFolder();
    const bool homebrew =
        !s.from.empty() &&
        RecentFileStamp(settings().vaultPath + "/" + dnd::worldHomebrewPath(s.world.homebrewFrom)).exists;
    if (!s.from.empty() && (campaign || homebrew)) {
        ImGui::Spacing();
        ui::SectionLabel(("Bring along from " + campaigns().campaign->name()).c_str());
        if (homebrew) {
            ImGui::Checkbox("World homebrew", &s.world.copyHomebrew);
            ui::Tooltip("A copy of the homebrew made in the workshop. Changing one world's leaves the other's alone.");
        }
        if (campaign) {
            ImGui::Checkbox("Campaign settings", &s.copySettings);
            ui::Tooltip("Crit rule, leveling, encumbrance, downtime, weather, dice macros and the player page's house "
                        "rules and links");
            if (!s.characters.empty()) {
                ui::FitTextColored(p.textMuted, "Characters (each gets a new player link)");
                bool first = true;
                for (auto& [name, picked] : s.characters) {
                    if (!first) ui::FlowSameLine(ui::CheckboxWidth(name.c_str()));
                    first = false;
                    ImGui::Checkbox(name.c_str(), &picked);
                }
            }
        }
    }

    ImGui::Spacing();
    bool close = false;
    const bool ready = valid && campaignValid;
    ImGui::BeginDisabled(!ready);
    if (ui::PrimaryButton(campaign ? ICON_FA_PLUS "  Create and open" : ICON_FA_PLUS "  Create") || (enter && ready))
        create(ctx, s, close);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) close = true;
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace MyApp

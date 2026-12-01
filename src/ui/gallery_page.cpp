// Hidden developer page (--page gallery) showing every shared widget, for visual checks.

#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <string>

namespace MyApp {

void DrawGalleryPage(ToolContext&) {
    const Palette& p = palette();
    static int segment = 1;
    static std::string query;
    static int hp = 17;

    ui::BeginCard("cards", "Card with title", ICON_FA_LAYER_GROUP);
    ui::SectionLabel("Buttons");
    ui::PrimaryButton(ICON_FA_DICE_D20 "  Primary");
    ImGui::SameLine();
    ImGui::Button("Default");
    ImGui::SameLine();
    if (ui::DangerButton(ICON_FA_TRASH "  Danger"))
        ui::RequestConfirm("Clear everything?", "This removes all combatants.", "Clear", [] {});
    ImGui::SameLine();
    ui::IconButton(ICON_FA_STAR, "Icon button", true);
    ImGui::SameLine();
    ui::CopyButton("copy", "copied text");
    ImGui::SameLine();
    ui::HelpMarker("Help marker tooltip");

    ui::SectionLabel("Segmented control");
    const char* labels[] = {"Easy", "Medium", "Hard", "Deadly"};
    ui::SegmentedControl("seg", labels, 4, &segment);
    ui::SegmentedControl("seg_full", labels, 4, &segment, -1.0f);

    ui::SectionLabel("Chips");
    bool closed = false;
    ui::Chip(ICON_FA_EYE_SLASH " Blinded", p.warning, true, &closed);
    ImGui::SameLine();
    ui::Chip("uncommon", ui::RarityColor("uncommon"));
    ImGui::SameLine();
    ui::Chip("very rare", ui::RarityColor("very rare"));
    ImGui::SameLine();
    ui::Chip("legendary", ui::RarityColor("legendary"));
    ui::EndCard();

    ImGui::Spacing();
    ui::BeginCard("display", "Display", ICON_FA_EYE);
    ui::BigResult("big", 14, "DC ", 3.0f, &p.accent);
    const char* names[] = {"STR", "DEX", "CON"};
    for (int i = 0; i < 3; ++i) {
        if (i) ImGui::SameLine();
        ui::StatTile(names[i], names[i], std::to_string(10 + i * 3).c_str(), i == 2 ? "+3" : "+1",
                     ImVec2(ImGui::GetFontSize() * 6, ImGui::GetFontSize() * 6.5f), i == 0);
    }
    hp += ui::HpBar("hp", hp, 30, ImGui::GetFontSize() * 10);
    ui::SearchBox("##search", query, "Search spells", ImGui::GetFontSize() * 16);
    ui::EmptyState(ICON_FA_SCROLL, "Nothing here yet. Press the button to roll.", "Roll now");
    if (ImGui::Button("Show toasts")) {
        Toast("Saved 11 spells", ToastKind::Success);
        Toast("Removed Goblin 2", ToastKind::Info, [] {});
        Toast("Couldn't open data/list.txt", ToastKind::Error);
    }
    ui::EndCard();
}

} // namespace MyApp

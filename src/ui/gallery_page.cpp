// Hidden developer page (--page gallery): the style guide (#328). Every design token and shared widget, for visual
// checks in each theme.

#include "ui/fonts.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <string>
#include <utility>

namespace MyApp {

namespace {

// One color token: a swatch and its name.
void Swatch(const char* name, const ImVec4& color) {
    const float w = Px(132), h = Px(44);
    ImGui::BeginGroup();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, ImVec2(at.x + w, at.y + h), ImGui::GetColorU32(color), Px(ds::kRadiusMd));
    draw->AddRect(at, ImVec2(at.x + w, at.y + h), ImGui::GetColorU32(palette().border), Px(ds::kRadiusMd));
    ImGui::Dummy(ImVec2(w, h));
    ui::FitTextColored(palette().textMuted, name, w);
    ImGui::EndGroup();
}

void DrawTokens() {
    const Palette& p = palette();
    ui::BeginCard("tokens_color", "Color", ICON_FA_PALETTE);
    const std::pair<const char*, const ImVec4*> colors[] = {{"background", &p.background},
                                                            {"surface", &p.surface},
                                                            {"surfaceRaised", &p.surfaceRaised},
                                                            {"surfaceHover", &p.surfaceHover},
                                                            {"surfaceSunken", &p.surfaceSunken},
                                                            {"border", &p.border},
                                                            {"borderStrong", &p.borderStrong},
                                                            {"accent", &p.accent},
                                                            {"accentMuted", &p.accentMuted},
                                                            {"onAccent", &p.onAccent},
                                                            {"text", &p.text},
                                                            {"textMuted", &p.textMuted},
                                                            {"success", &p.success},
                                                            {"warning", &p.warning},
                                                            {"danger", &p.danger},
                                                            {"info", &p.info},
                                                            {"focus", &p.focus}};
    bool first = true;
    for (const auto& [name, color] : colors) {
        if (!first) ui::FlowSameLine(Px(132));
        first = false;
        Swatch(name, *color);
    }
    ui::EndCard();

    ui::BeginCard("tokens_type", "Type", ICON_FA_FONT);
    const std::pair<const char*, float> titles[] = {
        {"Display", ds::kDisplay}, {"Title", ds::kTitle}, {"Title small", ds::kTitleSmall}};
    for (const auto& [name, size] : titles) {
        ScopedFont font(fonts().heading, size);
        ImGui::TextUnformatted(name);
    }
    const std::pair<const char*, float> texts[] = {{"Lead: the party reaches the ruined keep", ds::kTextLead},
                                                   {"Body: roll initiative and track every turn", ds::kTextBody},
                                                   {"Small: 3 of 5 hit dice left", ds::kTextSmall},
                                                   {"Caption: last saved 2 minutes ago", ds::kTextCaption}};
    for (const auto& [name, size] : texts) {
        ScopedFont font(fonts().ui, size);
        ImGui::TextUnformatted(name);
    }
    ui::EndCard();

    ui::BeginCard("tokens_space", "Spacing and radius", ICON_FA_RULER_COMBINED);
    const float spaces[] = {ds::kSpace1, ds::kSpace2, ds::kSpace3, ds::kSpace4, ds::kSpace5, ds::kSpace6};
    for (float space : spaces) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + Px(space), at.y + Px(12)),
                                                  ImGui::GetColorU32(p.accent), Px(2));
        ImGui::Dummy(ImVec2(Px(ds::kSpace6), Px(12)));
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%.0f px", space);
    }
    const std::pair<const char*, float> radii[] = {
        {"Small", ds::kRadiusSm}, {"Medium", ds::kRadiusMd}, {"Large", ds::kRadiusLg}};
    first = true;
    for (const auto& [name, radius] : radii) {
        if (!first) ImGui::SameLine();
        first = false;
        ImGui::BeginGroup();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + Px(72), at.y + Px(44)),
                                                  ImGui::GetColorU32(p.surfaceRaised), Px(radius));
        ImGui::GetWindowDrawList()->AddRect(at, ImVec2(at.x + Px(72), at.y + Px(44)),
                                            ImGui::GetColorU32(p.borderStrong), Px(radius));
        ImGui::Dummy(ImVec2(Px(72), Px(44)));
        ImGui::TextColored(p.textMuted, "%s", name);
        ImGui::EndGroup();
    }
    ui::EndCard();
    ImGui::Spacing();
}

} // namespace

void DrawGalleryPage(ToolContext&) {
    DrawTokens();
    const Palette& p = palette();
    static int segment = 1;
    static std::string query;
    static int hp = 17;

    ui::BeginCard("cards", "Card with title", ICON_FA_LAYER_GROUP);
    ui::SectionLabel("Buttons");
    ui::PrimaryButton(ICON_FA_DICE_D20 "  Primary");
    ImGui::SameLine();
    ui::Button("Default");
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

    ui::SectionLabel("Sliders");
    static float brush = 100, share = 35;
    static int volume = 80, layer = 10;
    const float w = ImGui::GetFontSize() * 11;
    ImGui::SetNextItemWidth(w);
    ui::Slider("Brush size", &brush, 8, 600, "%.0f px", ImGuiSliderFlags_Logarithmic);
    ui::FlowSameLine(w, Px(ds::kSpace5));
    ImGui::SetNextItemWidth(w);
    ui::Slider("Volume", &volume, 0, 100, "%d%%");
    ui::FlowSameLine(w, Px(ds::kSpace5));
    ImGui::BeginDisabled();
    ImGui::SetNextItemWidth(w);
    ui::Slider("Layer", &layer, 1, 20);
    ImGui::EndDisabled();
    ui::FlowSameLine(w, Px(ds::kSpace5));
    ImGui::SetNextItemWidth(w);
    ui::Slider("A name that is too long for it", &share, 0, 100, "%.0f%%");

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
    if (ui::Button("Show toasts")) {
        Toast("Saved 11 spells", ToastKind::Success);
        Toast("Removed Goblin 2", ToastKind::Info, [] {});
        Toast("Couldn't open data/list.txt", ToastKind::Error);
    }
    ui::EndCard();
}

} // namespace MyApp

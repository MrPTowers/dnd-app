#include "core/config.h"
#include "core/names.h"
#include "core/spells.h" // line-list load/save helpers
#include "core/user_paths.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <string>
#include <vector>

namespace MyApp {

namespace {
struct NamePageState {
    bool initialized = false;
    std::vector<dnd::NameTable> tables;
    int ancestry = 0; // index into tables; tables.size() = invented names
    int gender = 0;   // dnd::NameGender
    int count = 6;
    std::vector<std::string> results;
    std::vector<std::string> favorites;
};

std::string favoritesPath() { return dnd::userFile("favorite_names.txt"); }

NamePageState& state() {
    static NamePageState s;
    if (!s.initialized) {
        s.initialized = true;
        s.tables = dnd::loadNameTables(dnd::assetPath("data/names.txt"));
        s.favorites = dnd::loadSpellList(favoritesPath()).value_or(std::vector<std::string>{});
    }
    return s;
}

bool isFavorite(const NamePageState& s, const std::string& name) {
    return std::find(s.favorites.begin(), s.favorites.end(), name) != s.favorites.end();
}

void toggleFavorite(NamePageState& s, const std::string& name) {
    const auto it = std::find(s.favorites.begin(), s.favorites.end(), name);
    if (it == s.favorites.end()) {
        s.favorites.push_back(name);
        Toast("Saved \"" + name + "\" to favourites", ToastKind::Success);
    } else {
        const auto index = it - s.favorites.begin();
        s.favorites.erase(it);
        Toast("Removed \"" + name + "\" from favourites", ToastKind::Info, [&s, name, index] {
            s.favorites.insert(s.favorites.begin() +
                                   std::min<std::ptrdiff_t>(index, static_cast<std::ptrdiff_t>(s.favorites.size())),
                               name);
            dnd::saveSpellList(favoritesPath(), s.favorites);
        });
    }
    dnd::saveSpellList(favoritesPath(), s.favorites);
}

std::string ancestryLabel(const NamePageState& s, int index) {
    return index < static_cast<int>(s.tables.size()) ? s.tables[static_cast<std::size_t>(index)].ancestry : "Invented";
}

void generate(ToolContext& ctx, NamePageState& s) {
    s.results.clear();
    const int invented = static_cast<int>(s.tables.size());
    for (int i = 0; i < s.count; ++i) {
        std::string name = s.ancestry < invented
                               ? dnd::generateName(s.tables[static_cast<std::size_t>(s.ancestry)],
                                                   static_cast<dnd::NameGender>(s.gender), ctx.rng)
                               : dnd::generateSyllableName(ctx.rng) + " " + dnd::generateSyllableName(ctx.rng);
        if (!name.empty()) s.results.push_back(std::move(name));
    }
    if (!s.results.empty())
        PushHistory("names", ICON_FA_SIGNATURE, "Names",
                    ancestryLabel(s, s.ancestry) + ": " + s.results.front() +
                        (s.results.size() > 1 ? " and " + std::to_string(s.results.size() - 1) + " more" : ""));
}

std::string joinLines(const std::vector<std::string>& v) {
    std::string out;
    for (const auto& line : v) out += line + "\n";
    return out;
}

void DrawGenerator(ToolContext& ctx, NamePageState& s) {
    const Palette& p = palette();
    ui::SectionLabel("Ancestry");
    const int options = static_cast<int>(s.tables.size()) + 1;
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (int i = 0; i < options; ++i) {
        const std::string label =
            (i == options - 1 ? std::string(ICON_FA_FEATHER_POINTED " ") : std::string()) + ancestryLabel(s, i);
        if (i > 0) {
            ImGui::SameLine();
            const float width = ImGui::CalcTextSize(label.c_str()).x + ImGui::GetFontSize() * 1.4f;
            if (ImGui::GetCursorScreenPos().x + width > right) ImGui::NewLine();
        }
        if (ui::Chip(label.c_str(), s.ancestry == i ? p.accent : p.textMuted)) s.ancestry = i;
    }
    if (s.tables.empty()) ImGui::TextColored(p.warning, "assets/data/names.txt not found - only invented names.");

    ImGui::Spacing();
    const bool invented = s.ancestry == static_cast<int>(s.tables.size());
    ImGui::BeginDisabled(invented);
    ui::SectionLabel("Gender");
    const char* genders[] = {"Any", "Masculine", "Feminine"};
    ui::SegmentedControl("gender", genders, 3, &s.gender);
    ImGui::EndDisabled();
    ImGui::SameLine(0, 24);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ImGui::InputInt("How many", &s.count);
    s.count = std::clamp(s.count, 1, 30);

    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_FEATHER_POINTED "  Generate names", ImVec2(ImGui::GetFontSize() * 13, 0)))
        generate(ctx, s);
}

void DrawResults(NamePageState& s) {
    if (s.results.empty()) {
        ui::EmptyState(ICON_FA_SIGNATURE, "Generated names will appear here.");
        return;
    }
    ui::SectionLabel("Results");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight());
    ui::CopyButton("copy_all", joinLines(s.results), "Copy all names");

    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float avail = ImGui::GetContentRegionAvail().x;
    const int columns = std::max(1, static_cast<int>(avail / (ImGui::GetFontSize() * 15)));
    const float cardW = (avail - spacing * (columns - 1)) / columns;
    const Palette& p = palette();
    for (std::size_t i = 0; i < s.results.size(); ++i) {
        if (i % static_cast<std::size_t>(columns) != 0) ImGui::SameLine();
        const std::string& name = s.results[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::Mix(p.surfaceRaised, p.border, 0.2f));
        ImGui::BeginChild("##name", ImVec2(cardW, ImGui::GetFontSize() * 3.2f), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_NoScrollbar);
        ImGui::PopStyleColor();
        {
            ScopedFont font(fonts().heading, 1.1f);
            ImGui::SetCursorPosY((ImGui::GetWindowHeight() - ImGui::GetFontSize()) * 0.5f);
            ImGui::TextUnformatted(name.c_str());
        }
        const float buttons = ImGui::GetFrameHeight() * 2 + spacing;
        ImGui::SameLine(ImGui::GetWindowWidth() - buttons - 10.0f);
        ImGui::SetCursorPosY((ImGui::GetWindowHeight() - ImGui::GetFrameHeight()) * 0.5f);
        const bool fav = isFavorite(s, name);
        if (ui::IconButton(ICON_FA_STAR, fav ? "Remove from favourites" : "Save to favourites", fav))
            toggleFavorite(s, name);
        ImGui::SameLine();
        ui::CopyButton("copy", name);
        ImGui::EndChild();
        ImGui::PopID();
    }
}

void DrawFavorites(NamePageState& s) {
    if (s.favorites.empty()) {
        ImGui::TextColored(palette().textMuted, "Star a name to keep it here.");
        return;
    }
    std::string toRemove;
    for (const auto& name : s.favorites) {
        ImGui::PushID(name.c_str());
        if (ui::IconButton(ICON_FA_XMARK, "Remove")) toRemove = name;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Selectable(name.c_str());
        if (ImGui::IsItemClicked()) {
            ImGui::SetClipboardText(name.c_str());
            Toast("Copied \"" + name + "\"", ToastKind::Success);
        }
        ui::Tooltip("Click to copy");
        ImGui::PopID();
    }
    if (!toRemove.empty()) toggleFavorite(s, toRemove);
    ImGui::Spacing();
    ui::CopyButton("copy_favs", joinLines(s.favorites), "Copy all favourites");
}
} // namespace

void QuickGenerateNames(ToolContext& ctx) { generate(ctx, state()); }

void DrawNamePage(ToolContext& ctx) {
    NamePageState& s = state();
    const float avail = ImGui::GetContentRegionAvail().x;
    const bool twoColumns = avail > ImGui::GetFontSize() * 44;
    const float sideWidth = ImGui::GetFontSize() * 15;

    ImGui::BeginGroup();
    if (twoColumns) ImGui::PushItemWidth(-1);
    ImGui::BeginChild("##names_main", ImVec2(twoColumns ? avail - sideWidth - ImGui::GetStyle().ItemSpacing.x : 0, 0),
                      ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("generator");
    DrawGenerator(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("results");
    DrawResults(s);
    ui::EndCard();
    ImGui::EndChild();
    if (twoColumns) ImGui::PopItemWidth();
    ImGui::EndGroup();

    if (twoColumns) ImGui::SameLine();
    ImGui::BeginGroup();
    ui::BeginCard("favorites", "Favourites", ICON_FA_STAR);
    DrawFavorites(s);
    ui::EndCard();
    ImGui::EndGroup();
}

} // namespace MyApp

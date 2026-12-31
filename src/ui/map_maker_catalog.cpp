// The map maker's catalog (#544): everything there is to choose from in large pictures, over the whole window.

#include "core/recents.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui_internal.h> // the root window's focus

#include <algorithm>
#include <cmath>
#include <utility>

namespace MyApp::mm {

namespace {

// A star in the corner of a picture; it shows on what's a favorite, and on the one under the mouse. The cursor stays
// there.
bool star(const ImVec2& end, float top, bool on, bool over) {
    const float side = ImGui::GetFontSize() * 1.6f, in = Px(ds::kSpace1);
    const ImVec2 a(end.x - side - in, top + in), b(end.x - in, top + in + side);
    ImGui::SetCursorScreenPos(a);
    const bool clicked = ImGui::InvisibleButton("##star", ImVec2(side, side));
    const bool hot = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    if (on || over || hot) {
        const Palette& p = palette();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, b, ImGui::GetColorU32(ui::WithAlpha(p.surfaceSunken, hot ? 1.0f : 0.8f)),
                          Px(ds::kRadiusSm));
        ui::DrawCenteredIcon(ICON_FA_STAR, a, b, ImGui::GetColorU32(on ? p.accent : hot ? p.text : p.textMuted));
    }
    ui::Tooltip(on ? "Not a favorite any more" : "Add to favorites");
    return clicked;
}

void toggleFavorite(const Catalog& c, const std::string& key) {
    dnd::toggleKey(settings().*c.favorites, key);
    saveSettings();
}

// The ones of a list that this catalog has.
std::vector<std::string> known(const Catalog& c, const std::string& line) {
    std::vector<std::string> out;
    for (const std::string& key : dnd::keyList(line))
        if (std::any_of(c.groups.begin(), c.groups.end(),
                        [&](const auto& g) { return std::find(g.keys.begin(), g.keys.end(), key) != g.keys.end(); }))
            out.push_back(key);
    return out;
}

// Tiles in as many columns as fit. The one that's clicked, or "".
std::string tiles(const Catalog& c, const std::vector<std::string>& keys, float least) {
    const Palette& p = palette();
    const float gap = Px(ds::kSpace3), room = ImGui::GetContentRegionAvail().x, line = ImGui::GetTextLineHeight();
    const int columns = std::max(1, static_cast<int>((room + gap) / (least + gap)));
    const float w = std::floor((room - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns));
    const float h = std::floor(w / c.aspect);
    std::string picked;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (i % static_cast<std::size_t>(columns)) ImGui::SameLine(0, gap);
        const std::string& key = keys[i];
        const std::string name = c.nameOf(key);
        ImGui::PushID(key.c_str());
        ImGui::BeginGroup();
        const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + w, at.y + h);
        const ImVec2 size(w, h + line + Px(ds::kSpace1) * 2);
        ImGui::SetNextItemAllowOverlap();
        if (ImGui::InvisibleButton("##tile", size)) picked = key;
        const bool over = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem) || ImGui::IsItemFocused();
        if (ImGui::IsItemVisible()) {
            const bool on = c.chosen == key;
            const float lift = ui::Ease(ImGui::GetItemID(), over ? 1.0f : 0.0f);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            c.draw(key, at, end);
            dl->AddRect(at, end, ImGui::GetColorU32(on ? p.accent : ui::Mix(p.border, p.accentHover, lift)),
                        Px(ds::kRadiusMd), 0, on ? 3.0f : 1.0f + lift);
            const float wide = std::min(w, ImGui::CalcTextSize(name.c_str()).x);
            if (ui::DrawFittedText(dl, ImVec2(at.x + (w - wide) / 2, end.y + Px(ds::kSpace1)), end.x,
                                   ImGui::GetColorU32(on || over ? p.text : p.textMuted), name.c_str()))
                ui::Tooltip(name.c_str());
            if (star(end, at.y, dnd::hasKey(settings().*c.favorites, key), over)) toggleFavorite(c, key);
            ImGui::SetCursorScreenPos(at);
            ImGui::Dummy(size);
        }
        ImGui::EndGroup();
        ImGui::PopID();
    }
    return picked;
}

bool category(const char* icon, const char* name, std::size_t count, bool on) {
    const Palette& p = palette();
    const float h = ImGui::GetFontSize() * 2, w = ImGui::GetContentRegionAvail().x, pad = Px(ds::kSpace2);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::PushID(name);
    const bool clicked = ui::Selectable("##category", on, 0, ImVec2(w, h));
    const std::string n = std::to_string(count);
    const float y = at.y + (h - ImGui::GetTextLineHeight()) / 2, right = at.x + w - pad;
    const float number = right - ImGui::CalcTextSize(n.c_str()).x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float x = at.x + pad;
    const ImU32 color = ImGui::GetColorU32(on ? p.accent : p.text);
    if (*icon) {
        dl->AddText(ImVec2(x, y), color, icon);
        x += ImGui::GetFontSize() * 1.6f;
    }
    if (ui::DrawFittedText(dl, ImVec2(x, y), number - pad, color, name)) ui::Tooltip(name);
    dl->AddText(ImVec2(number, y), ImGui::GetColorU32(p.textMuted), n.c_str());
    ImGui::PopID();
    return clicked;
}
} // namespace

void openCatalog(State& s) {
    s.catalog = true;
    s.catalogSearch.clear();
}

std::string drawCatalog(State& s, const Catalog& c) {
    const Palette& p = palette();
    const float side = ImGui::GetFontSize() * 14;
    // The top: what it's for, the search and the way out.
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * ds::kTextLead);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(c.title);
    ImGui::PopFont();
    ImGui::SameLine(side + ImGui::GetStyle().ItemSpacing.x + ImGui::GetStyle().WindowPadding.x);
    const float close = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
    if (s.catalogFrame != ImGui::GetFrameCount() - 1) { // it just opened
        ImGui::SetKeyboardFocusHere();
        s.catalogTop = true;
    }
    s.catalogFrame = ImGui::GetFrameCount();
    if (ui::SearchBox("##find", s.catalogSearch, c.hint,
                      std::min(ImGui::GetFontSize() * 26, ImGui::GetContentRegionAvail().x - close)))
        s.catalogTop = true;
    ImGui::SameLine();
    ui::BeginRightAligned("##catalog", ImGui::GetCursorPosX());
    if (ui::IconButton(ICON_FA_XMARK, "Back to the map (Esc)")) s.catalog = false;
    ui::EndRightAligned();
    ImGui::Spacing();

    const std::vector<std::string> recent = known(c, settings().*c.recent),
                                   favorites = known(c, settings().*c.favorites);
    const std::string query = dnd::toLower(dnd::trim(s.catalogSearch));
    std::size_t all = 0;
    for (const auto& g : c.groups) all += g.keys.size();
    const auto here = [&](const std::string& name) { return query.empty() && s.catalogGroup == name; };
    if (s.catalogGroup != "Recent" && s.catalogGroup != "Favorites" &&
        std::none_of(c.groups.begin(), c.groups.end(), [&](const auto& g) { return s.catalogGroup == g.name; }))
        s.catalogGroup = "Everything"; // another kind of map has other groups

    ImGui::BeginChild("##categories", ImVec2(side, 0), ImGuiChildFlags_Borders);
    const auto choose = [&](const char* icon, const char* name, std::size_t count) {
        if (!category(icon, name, count, here(name))) return;
        s.catalogGroup = name;
        s.catalogSearch.clear();
        s.catalogTop = true;
    };
    choose(ICON_FA_BORDER_ALL, "Everything", all);
    choose(ICON_FA_CLOCK_ROTATE_LEFT, "Recent", recent.size());
    choose(ICON_FA_STAR, "Favorites", favorites.size());
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    for (const auto& g : c.groups) choose("", g.name, g.keys.size());
    ImGui::EndChild();
    ImGui::SameLine();

    std::string picked;
    ImGui::BeginChild("##shown", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
    if (std::exchange(s.catalogTop, false)) ImGui::SetScrollY(0);
    const auto show = [&](const std::vector<std::string>& keys) {
        if (const std::string key = tiles(c, keys, ImGui::GetFontSize() * c.tile); !key.empty()) picked = key;
    };
    if (!query.empty()) {
        std::vector<std::string> found;
        for (const auto& g : c.groups)
            for (const std::string& key : g.keys)
                if (dnd::toLower(c.nameOf(key)).find(query) != std::string::npos ||
                    dnd::toLower(g.name).find(query) != std::string::npos)
                    found.push_back(key);
        if (found.empty()) ui::WrapText(p.textMuted, c.none);
        show(found);
        if (!found.empty() && ImGui::IsKeyPressed(ImGuiKey_Enter, false) && ImGui::GetIO().WantTextInput)
            picked = found.front();
    } else if (s.catalogGroup == "Recent") {
        if (recent.empty()) ui::WrapText(p.textMuted, "What you use shows up here.");
        show(recent);
    } else if (s.catalogGroup == "Favorites") {
        if (favorites.empty()) ui::WrapText(p.textMuted, "Click the star on a picture to keep it here.");
        show(favorites);
    } else
        for (const auto& g : c.groups) {
            if (s.catalogGroup != "Everything" && s.catalogGroup != g.name) continue;
            if (s.catalogGroup == "Everything") ui::SectionLabel(g.name);
            ImGui::PushID(g.name);
            show(g.keys);
            ImGui::PopID();
        }
    ImGui::EndChild();
    if (!picked.empty()) s.catalog = false;
    // Esc takes a search away first.
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) {
        if (s.catalogSearch.empty()) s.catalog = false;
        s.catalogSearch.clear();
        s.escFrame = ImGui::GetFrameCount();
    }
    return picked;
}

std::string drawPicks(const Catalog& c) {
    std::string picked;
    const auto row = [&](const char* name, std::vector<std::string> keys, std::size_t most) {
        if (keys.empty()) return;
        if (keys.size() > most) keys.resize(most);
        ui::SectionLabel(name);
        ImGui::PushID(name);
        const float three = ImGui::GetFontSize() * 4.5f;
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * ds::kTextCaption);
        if (const std::string key = tiles(c, keys, three); !key.empty()) picked = key;
        ImGui::PopFont();
        ImGui::PopID();
    };
    row("Recent", known(c, settings().*c.recent), kRecentShown);
    row("Favorites", known(c, settings().*c.favorites), 100);
    return picked;
}

bool drawChosen(const Catalog& c, const std::string& key) {
    const Palette& p = palette();
    const float w = ImGui::GetContentRegionAvail().x, h = std::floor(w / c.aspect), pad = Px(ds::kSpace2);
    const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + w, at.y + h);
    ImGui::PushID("chosen");
    ImGui::SetNextItemAllowOverlap();
    const bool clicked = ImGui::InvisibleButton("##open", ImVec2(w, h));
    const bool over = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem) || ImGui::IsItemFocused();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    c.draw(key, at, end);
    // Its name on a strip below, and where a click goes.
    const std::string name = c.nameOf(key), more = std::string(c.all) + " (F)";
    const float strip = end.y - ImGui::GetTextLineHeight() - pad * 1.5f;
    dl->AddRectFilled(ImVec2(at.x, strip), end, ImGui::GetColorU32(ui::WithAlpha(p.surfaceSunken, 0.88f)),
                      Px(ds::kRadiusMd), ImDrawFlags_RoundCornersBottom);
    const float right = end.x - pad - ImGui::CalcTextSize(more.c_str()).x;
    const bool cut = ui::DrawFittedText(dl, ImVec2(at.x + pad, strip + pad * 0.75f), right - pad,
                                        ImGui::GetColorU32(p.text), name.c_str());
    dl->AddText(ImVec2(right, strip + pad * 0.75f), ImGui::GetColorU32(over ? p.accent : p.textMuted), more.c_str());
    dl->AddRect(at, end, ImGui::GetColorU32(over ? p.accent : p.borderStrong), Px(ds::kRadiusMd), 0, 1.5f);
    if (cut) ui::Tooltip(name.c_str());
    if (star(end, at.y, dnd::hasKey(settings().*c.favorites, key), over)) toggleFavorite(c, key);
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy(ImVec2(w, h));
    ImGui::PopID();
    return clicked;
}

void used(const Catalog& c, const std::string& key) {
    if (dnd::useKey(settings().*c.recent, key, kRecentShown, kRecentKept)) saveSettings();
}

} // namespace MyApp::mm

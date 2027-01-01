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
#include <cstddef>
#include <utility>

namespace MyApp::mm {

namespace {

// A small button on a picture. The cursor stays there.
bool onPicture(const char* id, const char* icon, const ImVec2& at, bool on, bool shown, const char* tip) {
    const float side = ImGui::GetFontSize() * 1.6f;
    const ImVec2 end(at.x + side, at.y + side);
    ImGui::SetCursorScreenPos(at);
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(side, side));
    const bool hot = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    if (on || shown || hot) {
        const Palette& p = palette();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(at, end, ImGui::GetColorU32(ui::WithAlpha(p.surfaceSunken, hot ? 1.0f : 0.8f)),
                          Px(ds::kRadiusSm));
        ui::DrawCenteredIcon(icon, at, end, ImGui::GetColorU32(on ? p.accent : hot ? p.text : p.textMuted));
    }
    ui::Tooltip(tip);
    return clicked;
}

// The star in the corner shows on what's a favorite, and on the one under the mouse.
bool star(const ImVec2& end, float top, bool on, bool over) {
    const float side = ImGui::GetFontSize() * 1.6f, in = Px(ds::kSpace1);
    return onPicture("##star", ICON_FA_STAR, ImVec2(end.x - side - in, top + in), on, over,
                     on ? "Not a favorite any more" : "Add to favorites");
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

// One picture. True when it's clicked.
bool picture(const Catalog& c, const std::string& key, int drawing, const ImVec2& size, bool on) {
    const Palette& p = palette();
    const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + size.x, at.y + size.y);
    const bool clicked = ImGui::InvisibleButton("##drawing", size);
    const bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    if (!ImGui::IsItemVisible()) return clicked;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (drawing >= 0)
        c.draw(key, drawing, at, end);
    else {
        dl->AddRectFilled(at, end, ImGui::GetColorU32(p.surfaceRaised), Px(ds::kRadiusMd));
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 2.4f);
        ui::DrawCenteredIcon(ICON_FA_DICE, at, end, ImGui::GetColorU32(over ? p.accent : p.text));
        ImGui::PopFont();
    }
    dl->AddRect(at, end,
                ImGui::GetColorU32(on     ? p.accent
                                   : over ? p.accentHover
                                          : p.border),
                Px(ds::kRadiusMd), 0, on ? 3.0f : 1.5f);
    if (drawing < 0) ui::Tooltip("Another one each time");
    return clicked;
}

// The drawings of one, across the whole width below its row. One more click picks one.
void unfold(const Catalog& c, const std::string& key) {
    const Palette& p = palette();
    const int count = c.count(key), from = !c.usual || c.usual(key) < 0 ? -1 : 0, all = count - from;
    const float gap = Px(ds::kSpace2), pad = Px(ds::kSpace3), room = ImGui::GetContentRegionAvail().x;
    const float w = std::min(ImGui::GetFontSize() * 9, room - pad * 2);
    const int columns = std::max(1, static_cast<int>((room - pad * 2 + gap) / (w + gap))),
              rows = (all + columns - 1) / columns;
    const float h = std::floor(w / c.aspect), line = ImGui::GetTextLineHeight() + gap;
    const ImVec2 at = ImGui::GetCursorScreenPos(),
                 size(room, pad * 2 + line + static_cast<float>(rows) * (h + gap) - gap);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), ImGui::GetColorU32(p.surfaceSunken), Px(ds::kRadiusMd));
    dl->AddRect(at, ImVec2(at.x + size.x, at.y + size.y), ImGui::GetColorU32(p.accent), Px(ds::kRadiusMd));
    ui::DrawFittedText(dl, ImVec2(at.x + pad, at.y + pad), at.x + size.x - pad, ImGui::GetColorU32(p.text),
                       (c.nameOf(key) + ": pick a drawing").c_str());
    ImGui::PushID("unfolded");
    for (int i = 0; i < all; ++i) {
        const int row = i / columns;
        ImGui::SetCursorScreenPos(ImVec2(at.x + pad + static_cast<float>(i % columns) * (w + gap),
                                         at.y + pad + line + static_cast<float>(row) * (h + gap)));
        ImGui::PushID(i);
        if (picture(c, key, i + from, ImVec2(w, h), false)) c.pick(key, i + from);
        ImGui::PopID();
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy(size);
}

// Tiles in as many columns as fit. In the catalog, one with several drawings unfolds below its row; in the options
// it's picked at once. True when one was picked.
bool tiles(State& s, const Catalog& c, const std::vector<std::string>& keys, float least, bool catalog) {
    const Palette& p = palette();
    const float gap = Px(ds::kSpace3), room = ImGui::GetContentRegionAvail().x, line = ImGui::GetTextLineHeight();
    const auto columns = static_cast<std::size_t>(std::max(1.0f, std::floor((room + gap) / (least + gap))));
    const float w = std::floor((room - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns));
    const float h = std::floor(w / c.aspect), in = Px(ds::kSpace1);
    bool picked = false, below = false; // the one that's unfolded is in this row
    const std::string open = catalog ? s.unfolded : "";
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (i % columns) ImGui::SameLine(0, gap);
        const std::string& key = keys[i];
        const std::string name = c.nameOf(key);
        const int count = c.count(key);
        ImGui::PushID(key.c_str());
        ImGui::BeginGroup();
        const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + w, at.y + h);
        const ImVec2 size(w, h + line + in * 2);
        ImGui::SetNextItemAllowOverlap();
        const bool clicked = ImGui::InvisibleButton("##tile", size);
        const bool over = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem) || ImGui::IsItemFocused();
        if (ImGui::IsItemVisible()) {
            const bool on = c.mixing ? c.mixed(key) : c.chosen == key;
            const float lift = ui::Ease(ImGui::GetItemID(), over ? 1.0f : 0.0f);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            c.draw(key, 0, at, end);
            dl->AddRect(at, end,
                        ImGui::GetColorU32(on || key == open ? p.accent : ui::Mix(p.border, p.accentHover, lift)),
                        Px(ds::kRadiusMd), 0, on ? 3.0f : 1.0f + lift);
            const float wide = std::min(w, ImGui::CalcTextSize(name.c_str()).x);
            if (ui::DrawFittedText(dl, ImVec2(at.x + (w - wide) / 2, end.y + in), end.x,
                                   ImGui::GetColorU32(on || over ? p.text : p.textMuted), name.c_str()))
                ui::Tooltip(name.c_str());
            if (c.mixing) { // a tick box
                const float side = ImGui::GetFontSize() * 1.3f;
                const ImVec2 a(at.x + in, at.y + in), b(a.x + side, a.y + side);
                dl->AddRectFilled(a, b, ImGui::GetColorU32(on ? p.accent : p.surfaceSunken), Px(ds::kRadiusSm));
                dl->AddRect(a, b, ImGui::GetColorU32(p.borderStrong), Px(ds::kRadiusSm));
                if (on) ui::DrawCenteredIcon(ICON_FA_CHECK, a, b, ImGui::GetColorU32(p.onAccent));
            }
            if (count > 1 && catalog) { // how many drawings
                const std::string n = std::to_string(count);
                const ImVec2 text = ImGui::CalcTextSize(n.c_str()), pad(Px(6), Px(2));
                const ImVec2 b(end.x - in, end.y - in), a(b.x - text.x - pad.x * 2, b.y - text.y - pad.y * 2);
                dl->AddRectFilled(a, b, ImGui::GetColorU32(ui::WithAlpha(p.surfaceSunken, 0.88f)), Px(ds::kRadiusSm));
                dl->AddText(ImVec2(a.x + pad.x, a.y + pad.y), ImGui::GetColorU32(p.text), n.c_str());
            }
            if (star(end, at.y, dnd::hasKey(settings().*c.favorites, key), over)) toggleFavorite(c, key);
            ImGui::SetCursorScreenPos(at);
            ImGui::Dummy(size);
        }
        ImGui::EndGroup();
        ImGui::PopID();
        if (clicked && count > 1 && catalog)
            s.unfolded = open == key ? "" : key;
        else if (clicked) {
            c.pickUsual(key);
            picked = true;
        }
        below |= key == open && count > 1;
        if (below && (i % columns == columns - 1 || i + 1 == keys.size())) {
            unfold(c, open);
            below = false;
        }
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
    s.unfolded.clear();
}

void openButton(State& s, const Catalog& c) {
    const std::string label = std::string(ICON_FA_BORDER_ALL "  ") + c.all + " (F)";
    if (ui::FitButton(label.c_str(), ImGui::GetContentRegionAvail().x)) openCatalog(s);
}

std::optional<Catalog> catalogNow(State& s) {
    switch (s.tool) {
    case Tool::Terrain: return groundCatalog(s);
    case Tool::Stamps: return stampCatalog(s);
    case Tool::Buildings:
        if (s.build == State::Build::Single) return buildingCatalog(s);
        if (s.build == State::Build::List) return std::nullopt;
        return rowCatalog(s);
    case Tool::Lights: return s.lightHand ? lightCatalog(s) : streetLightCatalog(s);
    default: return std::nullopt;
    }
}

void mixInto(Catalog& c, const std::vector<std::string>& mix, std::function<void(std::vector<std::string>)> keep) {
    c.mixing = true;
    c.mix = mix;
    c.clear = [keep] { keep({}); };
    c.pick = [mix, keep = std::move(keep)](const std::string& key, int) {
        auto now = mix;
        if (const auto at = std::find(now.begin(), now.end(), key); at != now.end())
            now.erase(at);
        else
            now.push_back(key);
        keep(std::move(now));
    };
}

namespace {
// What's ticked: a click takes one out. Then Done.
void mixBar(State& s, const Catalog& c, float side) {
    const Palette& p = palette();
    ImGui::Spacing();
    const ImVec2 from = ImGui::GetCursorScreenPos();
    const float gap = Px(ds::kSpace2), done = ui::ButtonWidth("Done"), clear = ui::ButtonWidth("Clear");
    const float right = from.x + ImGui::GetContentRegionAvail().x, down = (side - ImGui::GetFrameHeight()) / 2;
    const float room = right - done - clear - gap * 3;
    float x = from.x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const std::string label = c.mix.empty() ? "Tick what to mix" : "In the mix: " + std::to_string(c.mix.size());
    const float middle = from.y + (side - ImGui::GetTextLineHeight()) / 2;
    dl->AddText(ImVec2(x, middle), ImGui::GetColorU32(c.mix.empty() ? p.textMuted : p.text), label.c_str());
    x += ImGui::CalcTextSize(label.c_str()).x + gap * 2;
    const std::vector<std::string> mix = c.mix; // a click changes it
    ImGui::PushID("mix");
    for (std::size_t i = 0; i < mix.size(); ++i) {
        const std::string more = "+" + std::to_string(mix.size() - i);
        const bool last = i + 1 == mix.size();
        if (x + side + (last ? 0 : gap + ImGui::CalcTextSize(more.c_str()).x) > room) {
            dl->AddText(ImVec2(x, middle), ImGui::GetColorU32(p.textMuted), more.c_str());
            break;
        }
        ImGui::SetCursorScreenPos(ImVec2(x, from.y));
        ImGui::PushID(mix[i].c_str());
        if (picture(c, mix[i], 0, ImVec2(side, side), false)) c.pick(mix[i], 0);
        ui::Tooltip((c.nameOf(mix[i]) + ": take it out").c_str());
        ImGui::PopID();
        x += side + gap;
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(right - done - gap - clear, from.y + down));
    ImGui::BeginDisabled(mix.empty());
    if (ui::Button("Clear")) c.clear();
    ImGui::EndDisabled();
    ImGui::SetCursorScreenPos(ImVec2(right - done, from.y + down));
    if (ui::PrimaryButton("Done")) s.catalog = false;
}
} // namespace

void drawCatalog(State& s, const Catalog& c) {
    const Palette& p = palette();
    const float side = std::min(ImGui::GetFontSize() * 17, ImGui::GetContentRegionAvail().x * 0.32f);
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
                      std::min(ImGui::GetFontSize() * 26, ImGui::GetContentRegionAvail().x - close))) {
        s.catalogTop = true;
        s.unfolded.clear();
    }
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

    // What's ticked, at the bottom (#545).
    const float thumb = ImGui::GetFrameHeight() * 1.5f;
    const float bar = c.mixing ? thumb + ImGui::GetStyle().ItemSpacing.y * 2 : 0;
    const float high = std::max(ImGui::GetFontSize() * 8, ImGui::GetContentRegionAvail().y - bar);
    ImGui::BeginChild("##categories", ImVec2(side, high), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
    const auto choose = [&](const char* icon, const char* name, std::size_t count) {
        if (!category(icon, name, count, here(name))) return;
        s.catalogGroup = name;
        s.catalogSearch.clear();
        s.catalogTop = true;
        s.unfolded.clear();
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

    bool picked = false;
    const std::string was = s.unfolded;
    ImGui::BeginChild("##shown", ImVec2(0, high),
                      ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
    if (std::exchange(s.catalogTop, false)) ImGui::SetScrollY(0);
    // At least two beside each other, however small the window is.
    const float least =
        std::min(ImGui::GetFontSize() * c.tile, (ImGui::GetContentRegionAvail().x - Px(ds::kSpace3)) / 2 - 1);
    const auto show = [&](const std::vector<std::string>& keys) { picked |= tiles(s, c, keys, least, true); };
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
            c.pickUsual(found.front());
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
            if (g.head) g.head();
            show(g.keys);
            ImGui::PopID();
        }
    ImGui::EndChild();
    if (c.mixing) mixBar(s, c, thumb);
    // Esc folds the drawings up first, then takes a search away.
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) {
        if (!was.empty())
            s.unfolded.clear();
        else if (!s.catalogSearch.empty())
            s.catalogSearch.clear();
        else
            s.catalog = false;
        s.escFrame = ImGui::GetFrameCount();
    }
}

namespace {
float threeColumns() { return ImGui::GetFontSize() * 4; }

void smallTiles(State& s, const Catalog& c, const char* name, const std::vector<std::string>& keys) {
    if (keys.empty()) return;
    ui::SectionLabel(name);
    ImGui::PushID(name);
    const float least = threeColumns();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * ds::kTextCaption);
    tiles(s, c, keys, least, false);
    ImGui::PopFont();
    ImGui::PopID();
}
} // namespace

void drawPicks(State& s, const Catalog& c) {
    std::vector<std::string> recent = known(c, settings().*c.recent);
    if (recent.size() > kRecentShown) recent.resize(kRecentShown);
    smallTiles(s, c, "Recent", recent);
    smallTiles(s, c, "Favorites", known(c, settings().*c.favorites));
}

void drawMix(State& s, const Catalog& c) {
    openButton(s, c);
    smallTiles(s, c, "In the mix", c.mix);
}

bool drawChosen(State& s, const Catalog& c, const std::string& key, int* variant, bool any, int next) {
    const Palette& p = palette();
    const float w = ImGui::GetContentRegionAvail().x, h = std::floor(w / std::max(c.aspect, 1.5f)),
                pad = Px(ds::kSpace2);
    const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + w, at.y + h);
    const int count = variant && c.drawings ? c.drawings(key) : 1;
    const int now = !variant ? 0 : *variant >= 0 ? *variant : next % count;
    ImGui::PushID("chosen");
    ImGui::SetNextItemAllowOverlap();
    if (ImGui::InvisibleButton("##open", ImVec2(w, h))) openCatalog(s);
    const bool over = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem) || ImGui::IsItemFocused();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Its name on a strip below, and where a click goes.
    const std::string name = c.nameOf(key), more = std::string(c.all) + " (F)";
    const float strip = end.y - ImGui::GetTextLineHeight() - pad * 1.5f;
    c.draw(key, now, at, c.aspect > 1 ? end : ImVec2(end.x, strip));
    dl->AddRectFilled(ImVec2(at.x, strip), end, ImGui::GetColorU32(ui::WithAlpha(p.surfaceSunken, 0.88f)),
                      Px(ds::kRadiusMd), ImDrawFlags_RoundCornersBottom);
    const float right = end.x - pad - ImGui::CalcTextSize(more.c_str()).x;
    const bool cut = ui::DrawFittedText(dl, ImVec2(at.x + pad, strip + pad * 0.75f), right - pad,
                                        ImGui::GetColorU32(p.text), name.c_str());
    dl->AddText(ImVec2(right, strip + pad * 0.75f), ImGui::GetColorU32(over ? p.accent : p.textMuted), more.c_str());
    dl->AddRect(at, end, ImGui::GetColorU32(over ? p.accent : p.borderStrong), Px(ds::kRadiusMd), 0, 1.5f);
    if (cut) ui::Tooltip(name.c_str());
    if (star(end, at.y, dnd::hasKey(settings().*c.favorites, key), over)) toggleFavorite(c, key);
    bool changed = false;
    if (count > 1) { // through its drawings
        const float side = ImGui::GetFontSize() * 1.6f, in = Px(ds::kSpace1), y = at.y + (strip - at.y - side) / 2;
        const auto turn = [&](int by) {
            *variant = (now + by + count) % count;
            changed = true;
        };
        if (onPicture("##before", ICON_FA_CHEVRON_LEFT, ImVec2(at.x + in, y), false, true, "The drawing before"))
            turn(-1);
        if (onPicture("##after", ICON_FA_CHEVRON_RIGHT, ImVec2(end.x - in - side, y), false, true, "The next drawing"))
            turn(1);
        if (any && onPicture("##any", ICON_FA_DICE, ImVec2(at.x + in, at.y + in), *variant < 0, true,
                             *variant < 0 ? "Another drawing each time: click for always this one"
                                          : "Another drawing each time")) {
            *variant = *variant < 0 ? now : -1;
            changed = true;
        }
        const std::string n = std::to_string(now + 1) + " of " + std::to_string(count);
        const ImVec2 text = ImGui::CalcTextSize(n.c_str());
        const ImVec2 b(at.x + (w + text.x) / 2 + in * 1.5f, strip - in), a(b.x - text.x - in * 3, b.y - text.y - in);
        dl->AddRectFilled(a, b, ImGui::GetColorU32(ui::WithAlpha(p.surfaceSunken, 0.8f)), Px(ds::kRadiusSm));
        dl->AddText(ImVec2(a.x + in * 1.5f, a.y + in / 2), ImGui::GetColorU32(p.text), n.c_str());
    }
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy(ImVec2(w, h));
    ImGui::PopID();
    return changed;
}

void used(std::string dnd::Settings::*recent, const std::string& key) {
    if (dnd::useKey(settings().*recent, key, kRecentShown, kRecentKept)) saveSettings();
}

} // namespace MyApp::mm

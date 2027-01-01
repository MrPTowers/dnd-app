// The map maker's stamp options and the list of stamps (#261).

#include "core/city_lights.h"
#include "core/stamp_city_lights.h"
#include "core/text.h"
#include "ui/application.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>

namespace MyApp::mm {

namespace {

constexpr float kDegrees = 57.2957795f;

std::string nameOf(const std::string& id) {
    if (id == dnd::kNumberList) return "List of numbers";
    if (id == dnd::kDoorLanterns) return "At doors";
    if (const auto* kind = dnd::findStamp(id)) return kind->name;
    std::string name = id.substr(std::min(id.size(), std::char_traits<char>::length(dnd::kOwnStamp)));
    return name.size() > 4 ? name.substr(0, name.size() - 4) : name;
}

// Its picture, whole, in the middle of a box.
void drawIn(State& s, const ImVec2& at, const ImVec2& end, const std::string& id, int variant, std::uint32_t color) {
    dnd::MapStamp m;
    const bool door = id == dnd::kDoorLanterns; // on a house
    m.id = door ? "citytownhouse" : id;
    m.variant = variant;
    m.color = door ? 0xa8482a : color;
    if (door) m.lantern = dnd::stamps::kFireLight;
    const float w = end.x - at.x, h = end.y - at.y;
    const dnd::WorldPaint& map = s.ed.map.paint;
    double pixels = static_cast<double>(w) / 110 > 1.05 ? 2 : 1, edge = 0; // what's left out all around, in units
    if (m.building()) {                                                    // drawn with much room for its shade
        edge = dnd::shadeRoom(m.id) * 0.8;
        dnd::measureBuilding(m, map.above);
        pixels = static_cast<double>(std::min(w, h)) / (std::max(m.wide, m.tall) - 2 * edge);
    }
    const StampTexture* t = stampTexture(s, dnd::stampKey(m, map.look, map.above, {}, pixels));
    if (!t || !t->texture.valid()) return;
    const auto wide = static_cast<float>(t->wide - 2 * edge), tall = static_cast<float>(t->tall - 2 * edge);
    const float k = std::min(w / wide, h / tall), tw = wide * k, th = tall * k;
    const ImVec2 a(at.x + (w - tw) / 2, at.y + (h - th) / 2);
    const auto u = static_cast<float>(edge / t->wide), q = static_cast<float>(edge / t->tall);
    ImGui::GetWindowDrawList()->AddImage(ImTextureRef(t->texture.id), a, ImVec2(a.x + tw, a.y + th), ImVec2(u, q),
                                         ImVec2(1 - u, 1 - q));
}

std::uint32_t colorOf(const State& s, const std::string& id) {
    const auto it = s.stampColors.find(id);
    if (it != s.stampColors.end()) return it->second;
    const auto* kind = dnd::findStamp(id);
    return kind ? kind->color : 0;
}

bool colored(const std::string& id) { return !dnd::isLight(id) || dnd::isMagicLight(id); } // a fire is a fire

ImU32 paper(const State& s) { // what the pictures are drawn to stand on
    return s.ed.map.paint.look == dnd::PaintLook::Ink ? IM_COL32(226, 206, 166, 255) : IM_COL32(158, 170, 112, 255);
}

int drawingsOf(const std::string& id) {
    const auto* kind = dnd::findStamp(id);
    return kind ? kind->variants : 1;
}
// A lock: the pieces of a canal aren't each other's likes.
int usualDrawing(const std::string& id) { return id == "citycanal" ? 3 : -1; }

Catalog kinds(State& s, const std::vector<dnd::StampGroup>& groups) {
    Catalog c;
    for (const auto& g : groups) {
        CatalogGroup& out = c.groups.emplace_back();
        out.name = g.name;
        for (const auto* kind : g.all) out.keys.emplace_back(kind->id);
    }
    c.nameOf = nameOf;
    c.draw = [&s](const std::string& id, int variant, const ImVec2& at, const ImVec2& end) {
        ImGui::GetWindowDrawList()->AddRectFilled(at, end, paper(s), Px(ds::kRadiusMd));
        const float in = Px(ds::kSpace1);
        drawIn(s, ImVec2(at.x + in, at.y + in), ImVec2(end.x - in, end.y - in), id, variant, colorOf(s, id));
    };
    c.drawings = drawingsOf;
    c.usual = usualDrawing;
    c.tile = 11;
    c.chosen = s.stampId;
    return c;
}

void place(State& s, const std::string& id, int variant) {
    s.ed.chosen.clear();
    s.stampId = id;
    s.stampVariant = variant;
    s.catalog = false;
}

void ownHead(State& s) {
    ui::WrapText(palette().textMuted, "PNG pictures in the vault's Stamps folder, for all your worlds.");
    if (ui::Button(ICON_FA_PLUS "  Add a PNG")) {
        if (FilePicker::available())
            s.stampPicker.openFile("A picture for a stamp", "", {"PNG pictures", "*.png"});
        else
            Toast("This system has no file dialog", ToastKind::Error);
    }
    ImGui::Spacing();
}

bool layerSlider(int* layer) {
    auto shown = static_cast<float>(*layer);
    const bool moved = slider("Layer", "##layer", &shown, dnd::kLowestLayer, dnd::kHighestLayer, "%.0f");
    ui::Tooltip("Higher layers cover lower ones. Within a layer, what's lower on the map stands in front");
    if (moved) *layer = static_cast<int>(std::lround(shown));
    return moved;
}

bool opacitySlider(float* opacity) {
    float shown = *opacity * 100;
    const bool moved =
        slider("Opacity", "##opacity", &shown, static_cast<float>(dnd::kFaintestStamp * 100), 100, "%.0f%%");
    ui::Tooltip("Lower lets the map show through, and its shadow fades with it");
    if (moved) *opacity = shown / 100;
    return moved;
}

// `shadow`: as in MapStamp::Shadow, -1 when several differ.
bool shadowChoice(int* shadow) {
    static const char* const kNames[] = {"Usual", "None", "Soft", "Long"};
    ImGui::TextColored(palette().textMuted, "Shadow");
    const bool changed = ui::SegmentedControl("##shadow", kNames, 4, shadow, ImGui::GetContentRegionAvail().x);
    ui::Tooltip("Usual is a little shade at the foot of mountains, trees and buildings. Flat drawings and your own "
                "pictures have none");
    return changed && *shadow >= 0;
}

void fadeOptions(State& s) { // of what's placed next
    opacitySlider(&s.stampOpacity);
    int shadow = static_cast<int>(s.stampShadow);
    if (shadowChoice(&shadow)) s.stampShadow = static_cast<dnd::MapStamp::Shadow>(shadow);
}

} // namespace

bool sizeSlider(float* size, const char* tip) {
    float shown = *size * 100;
    const bool moved = slider("Size", "##size", &shown, static_cast<float>(dnd::kSmallestStamp * 100),
                              static_cast<float>(dnd::kLargestStamp * 100), "%.0f%%", ImGuiSliderFlags_Logarithmic);
    if (tip) ui::Tooltip(tip);
    if (moved) *size = shown / 100;
    return moved;
}

namespace {

void placeOptions(State& s, const Catalog& c) {
    const auto* kind = dnd::findStamp(s.stampId);
    drawChosen(s, c, s.stampId, &s.stampVariant, usualDrawing(s.stampId) < 0, s.nextVariant);
    if (kind) {
        std::uint32_t color = colorOf(s, kind->id);
        if (colored(kind->id) && colorChoice(s, "##color", color, kind->color, "Color", dnd::isLight(kind->id)))
            s.stampColors[kind->id] = color;
    }
    dnd::MapStamp m;
    m.id = s.stampId;
    if (m.building()) {
        sizeSlider(&s.buildSize, "100% is as large as the map's scale says. [ and ] make it smaller and larger");
        slider("Turn", "##turn", &s.buildTurn, -180, 180, "%.0f°");
        ui::Tooltip("R turns it on, Shift+R back");
        fadeOptions(s);
        if (s.stampId == "citycanal")
            ui::WrapText(palette().textMuted, "Near a drawn canal the basin goes to its end and the lock onto it, as "
                                              "wide as it is. Hold Alt to stop that.");
        ui::HelpMarker("Click on the map to place it, as often as you like. Esc lets go of it, and then clicks select "
                       "buildings on the map. Right-drag moves the map.");
        return;
    }
    sizeSlider(&s.stampSize, "[ and ] make it smaller and larger");
    slider("Turn", "##turn", &s.stampTurn, -180, 180, "%.0f°");
    layerSlider(&s.stampLayer);
    fadeOptions(s);
    ImGui::Checkbox("Flipped", &s.stampFlip);
    ImGui::SameLine();
    ui::HelpMarker("Click on the map to place it, as often as you like. Esc lets go of it, and then clicks select "
                   "stamps on the map. Alt+click picks the stamp under the mouse. Right-drag moves the map.");
}

void scatterOptions(State& s) {
    dnd::ScatterBrush& b = s.scatterBrush;
    auto radius = static_cast<float>(b.radius), spacing = static_cast<float>(b.spacing * 100),
         vary = static_cast<float>(b.sizeVary * 100);
    if (slider("Brush size", "##radius", &radius, 20, 1200, "%.0f px", ImGuiSliderFlags_Logarithmic))
        b.radius = static_cast<double>(radius);
    ui::Tooltip("[ and ] make the brush smaller and larger");
    if (slider("Spacing", "##spacing", &spacing, 20, 300, "%.0f%%", ImGuiSliderFlags_Logarithmic))
        b.spacing = static_cast<double>(spacing) / 100;
    ui::Tooltip("How far apart they stand. Below 100% they overlap");
    sizeSlider(&s.stampSize);
    if (slider("Vary the size", "##vary", &vary, 0, 80, "%.0f%%")) b.sizeVary = static_cast<double>(vary) / 100;
    layerSlider(&s.stampLayer);
    fadeOptions(s);
    ui::CheckboxWrapped("Keep to land or sea", &b.keepHome, ImGui::GetFrameHeight());
    ui::Tooltip("Trees, houses and mountains only on land, ships and storms only on the sea");
    ImGui::SameLine();
    ui::HelpMarker(
        "Choose what to mix, then drag over the map. Shift takes the kinds in the mix away again. Right-drag "
        "moves the map.");
}

void windowOptions(State& s) { // of the buildings that are chosen (#264)
    Editor& e = s.ed;
    ui::SectionLabel("Its windows at night");
    static const char* const kNames[] = {"As map", "Dark", "All lit"};
    const auto first = e.map.stamps[e.chosen.front()].windows;
    const bool same =
        std::all_of(e.chosen.begin(), e.chosen.end(), [&](std::size_t i) { return e.map.stamps[i].windows == first; });
    int now = same ? static_cast<int>(first) : -1;
    if (ui::SegmentedControl("##windows", kNames, 3, &now, ImGui::GetContentRegionAvail().x) && now >= 0)
        forEachChosen(e, [&](dnd::MapStamp& m) { m.windows = static_cast<dnd::MapStamp::Windows>(now); });
}

void chosenOptions(State& s, const Catalog& c) {
    Editor& e = s.ed;
    const std::size_t count = e.chosen.size();
    const dnd::MapStamp first = e.map.stamps[e.chosen.front()];
    if (count == 1 && dnd::isNumberList(first)) {
        numberListOptions(s, e.chosen.front());
        return;
    }
    const auto all = [&](const auto& test) {
        return std::all_of(e.chosen.begin(), e.chosen.end(), [&](std::size_t i) { return test(e.map.stamps[i]); });
    };
    const bool same = all([&](const dnd::MapStamp& m) { return m.id == first.id; });
    const bool mine = all([](const dnd::MapStamp& m) { return m.own(); });
    if (count > 1)
        ui::FitText(std::to_string(count) +
                    (same ? " x " + nameOf(first.id) : std::string(s.tool == Tool::Buildings ? " chosen" : " stamps")));
    if (same) {
        int variant = first.variant;
        if (drawChosen(s, c, first.id, &variant))
            forEachChosen(e, [&](dnd::MapStamp& m) {
                m.variant = variant;
                measure(s, m);
            });
    }
    const dnd::StampBox box = dnd::solidBox(e.map.stamps, e.chosen);
    const bool light = all([](const dnd::MapStamp& m) { return dnd::isLight(m.id); });
    if (count == 1 && first.building() && isCity(s) && !light) nameOptions(s);
    if (!light && isCity(s) && all([](const dnd::MapStamp& m) { return m.building(); })) windowOptions(s);
    if (count == 1 && isTown(first) && !isCity(s)) townOptions(s);
    if (!mine && all([](const dnd::MapStamp& m) { return colored(m.id); })) {
        std::uint32_t color = first.color;
        for (const std::size_t i : e.chosen)
            if (!e.map.stamps[i].own()) {
                color = e.map.stamps[i].color;
                break;
            }
        const auto* kind = dnd::findStamp(first.id);
        if (colorChoice(s, "##chosen", color, same && kind ? kind->color : color, "Color", dnd::isLight(first.id)))
            forEachChosen(e, [&](dnd::MapStamp& m) {
                if (!m.own()) m.color = color;
            });
    }
    if (count == 1 && dnd::takesText(first.id)) {
        dnd::MapStamp& m = e.map.stamps[e.chosen.front()];
        ui::SectionLabel("Text on it");
        ImGui::PushID(static_cast<int>(e.chosen.front()));
        ImGui::SetNextItemWidth(-FLT_MIN);
        const bool edited =
            m.id == "scroll"
                ? ImGui::InputTextMultiline("##text", &m.text, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 3.6f))
                : ImGui::InputTextWithHint("##text", "Sagar", &m.text);
        // The text has changed by now: the step begins with what was there.
        if (ImGui::IsItemActivated() || (edited && !e.changing)) {
            const std::string now = std::exchange(m.text, first.text);
            beginChange(e);
            m.text = now;
        }
        if (ImGui::IsItemDeactivated()) endChange(e);
        ImGui::PopID();
        std::string font = m.font.empty() ? "cinzel-decorative" : m.font;
        if (fontChoice(s, "##textfont", font)) forEachChosen(e, [&](dnd::MapStamp& c) { c.font = font; });
        const auto letters = dnd::stampLetters(m, e.map.paint.look, e.map.scale);
        if (!letters.empty()) {
            std::uint32_t color = letters.front().color;
            if (colorChoice(s, "##textcolor", color, m.textColor ? 0x1000000 : color, "Text color"))
                forEachChosen(e, [&](dnd::MapStamp& c) {
                    c.textColor.reset();
                    if (color != 0x1000000) c.textColor = color;
                });
        }
    }
    asOneStep(e, [&] {
        // Of a building, how much larger than the map's scale says.
        const double unit = first.building() && isCity(s) ? e.map.paint.townUnit : 1;
        auto size = static_cast<float>(first.size / unit);
        if (sizeSlider(&size)) {
            beginChange(e);
            // Always from how they were when the slider was grabbed.
            const auto [midX, midY] = middleOf(e.before, e.chosen);
            const double by = static_cast<double>(size) * unit / e.before[e.chosen.front()].size;
            for (const std::size_t i : e.chosen) {
                e.map.stamps[i] = e.before[i];
                dnd::growStamp(e.map.stamps[i], by, midX, midY);
            }
        }
    });
    asOneStep(e, [&] {
        float turn = static_cast<float>(first.turn) * kDegrees;
        if (slider("Turn", "##turn", &turn, -180, 180, "%.0f°")) {
            beginChange(e);
            const auto [midX, midY] = middleOf(e.before, e.chosen);
            const double by = static_cast<double>(turn / kDegrees) - e.before[e.chosen.front()].turn;
            for (const std::size_t i : e.chosen) {
                e.map.stamps[i] = e.before[i];
                dnd::turnStamp(e.map.stamps[i], by, midX, midY, turnsOnGround(e));
            }
        }
    });
    asOneStep(e, [&] {
        int layer = first.layer;
        dnd::MapStamp there;
        there.layer = layer;
        if (layerSlider(&there.layer) && e.map.view.free(there)) { // not onto one that's hidden or locked
            layer = there.layer;
            beginChange(e);
            for (const std::size_t i : e.chosen) e.map.stamps[i].layer = layer;
        }
    });
    asOneStep(e, [&] {
        auto opacity = static_cast<float>(first.opacity);
        if (opacitySlider(&opacity)) {
            beginChange(e);
            for (const std::size_t i : e.chosen) e.map.stamps[i].opacity = static_cast<double>(opacity);
        }
    });
    int shadow =
        all([&](const dnd::MapStamp& m) { return m.shadow == first.shadow; }) ? static_cast<int>(first.shadow) : -1;
    if (shadowChoice(&shadow))
        forEachChosen(e, [&](dnd::MapStamp& m) { m.shadow = static_cast<dnd::MapStamp::Shadow>(shadow); });
    if (!all([](const dnd::MapStamp& m) { return !m.own(); }) && e.map.paint.look == dnd::PaintLook::Ink) {
        bool keep = all([](const dnd::MapStamp& m) { return !m.own() || m.ownColors; });
        if (ui::CheckboxWrapped("Keep its own colors", &keep))
            forEachChosen(e, [&](dnd::MapStamp& m) { m.ownColors = keep && m.own(); });
        ui::Tooltip("Otherwise it's turned sepia, as the rest of an ink map");
    }
    const auto button = [](const char* icon, const char* tip) {
        ui::FlowSameLine(ImGui::GetFrameHeight(), Px(ds::kSpace1));
        return ui::IconButton(icon, tip);
    };
    const bool flips = !all([](const dnd::MapStamp& m) { return m.building(); });
    if (flips && ui::IconButton(ICON_FA_LEFT_RIGHT, "Flip"))
        forEachChosen(e, [&](dnd::MapStamp& m) { dnd::flipStamp(m, box.midX()); });
    if (flips) ui::FlowSameLine(ImGui::GetFrameHeight(), Px(ds::kSpace1));
    if (ui::IconButton(ICON_FA_ANGLES_UP, "In front of everything it touches")) {
        const int layer = dnd::layerPast(e.map.stamps, e.chosen, true);
        forEachChosen(e, [&](dnd::MapStamp& m) { m.layer = layer; });
    }
    if (button(ICON_FA_ANGLES_DOWN, "Behind everything it touches")) {
        const int layer = dnd::layerPast(e.map.stamps, e.chosen, false);
        forEachChosen(e, [&](dnd::MapStamp& m) { m.layer = layer; });
    }
    if (button(ICON_FA_CLONE, "Another one like it (Ctrl+D)")) {
        copyChosen(s);
        pasteStamps(s, 40, 40);
    }
    if (button(ICON_FA_TRASH, "Delete (Del)")) deleteChosen(e);
    ui::FlowSameLine(ImGui::GetFontSize(), Px(ds::kSpace1));
    ui::HelpMarker("Drag a stamp to move it, a corner to resize it, or the round handle to turn it (Shift: in steps). "
                   "Shift+click or a box dragged over empty ground selects several. Ctrl+C and Ctrl+V copy.");
}

} // namespace

bool colorChoice(State& s, const char* id, std::uint32_t& color, std::uint32_t usual, const char* label, bool shining) {
    static constexpr std::array<std::uint32_t, 6> kLights = {0xff6a4a, 0xffd060, 0x6fe08a,
                                                             0x5fb4ff, 0xb98cff, 0xff8ad0};
    static constexpr std::array<std::uint32_t, 6> kColors = {0xa8482a, 0xc08a3a, 0x5c7330,
                                                             0x2f6c8c, 0x7a4a78, 0x4a3426};
    static ImGuiID whose = 0; // the one a color is being chosen for
    ImGui::PushID(id);
    const ImGuiID me = ImGui::GetID("##own");
    const auto parts = [](std::uint32_t c) {
        return std::array<float, 3>{static_cast<float>(c >> 16 & 255) / 255, static_cast<float>(c >> 8 & 255) / 255,
                                    static_cast<float>(c & 255) / 255};
    };
    std::uint32_t chosen = color;
    auto rgb = parts(whose == me && s.newColor ? *s.newColor : color == kEachItsOwn ? 0xffffffu : color);
    ui::SectionLabel(label);
    if (ImGui::ColorEdit3("##own", rgb.data(), ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
        std::uint32_t c = 0;
        for (const float v : rgb) c = c << 8 | static_cast<std::uint32_t>(std::lround(v * 255));
        s.newColor = c;
        whose = me;
    }
    // Every color is a picture to draw, so only the one the mouse stops at counts.
    if (whose == me && s.newColor && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        chosen = *s.newColor;
        s.newColor.reset();
    }
    const float side = ImGui::GetFrameHeight() * 0.65f;
    for (const std::uint32_t c : shining ? kLights : kColors) {
        ui::FlowSameLine(side, Px(ds::kSpace1));
        const auto q = parts(c);
        ImGui::PushID(static_cast<int>(c));
        if (ImGui::ColorButton("##swatch", ImVec4(q[0], q[1], q[2], 1), ImGuiColorEditFlags_NoTooltip,
                               ImVec2(side, side)))
            chosen = c;
        ImGui::PopID();
    }
    if (color != usual) {
        ui::FlowSameLine(ImGui::GetFrameHeight());
        if (ui::IconButton(ICON_FA_ROTATE_LEFT, "Its usual color")) chosen = usual;
    }
    ImGui::PopID();
    const bool changed = chosen != color;
    color = chosen;
    return changed;
}

void keepChosen(Editor& e) { // those that are still there, and may be changed
    e.chosen.erase(
        std::remove_if(e.chosen.begin(), e.chosen.end(),
                       [&](std::size_t i) { return i >= e.map.stamps.size() || !e.map.view.free(e.map.stamps[i]); }),
        e.chosen.end());
}

Catalog buildingCatalog(State& s) {
    Catalog c = kinds(s, dnd::buildingGroups());
    c.title = "Buildings";
    c.hint = "Search buildings...";
    c.none = "No building by that name.";
    c.all = "All buildings";
    c.recent = &dnd::Settings::buildingRecent;
    c.favorites = &dnd::Settings::buildingFavorites;
    c.pick = [&s](const std::string& id, int variant) {
        place(s, id, variant);
        used(&dnd::Settings::buildingRecent, id);
    };
    return c;
}

Catalog lightCatalog(State& s) {
    Catalog c = kinds(s, {});
    c.title = "Lights";
    c.hint = "Search lights...";
    c.none = "No light by that name.";
    c.all = "All lights";
    CatalogGroup ordinary{"Ordinary", {}}, magical{"Magical", {}};
    for (const auto* kind : dnd::lightKinds())
        (dnd::isMagicLight(kind->id) ? magical : ordinary).keys.emplace_back(kind->id);
    c.groups = {ordinary, magical};
    c.recent = &dnd::Settings::lightRecent;
    c.favorites = &dnd::Settings::lightFavorites;
    c.pick = [&s](const std::string& id, int variant) {
        place(s, id, variant);
        used(&dnd::Settings::lightRecent, id);
    };
    return c;
}

Catalog stampCatalog(State& s) {
    Catalog c = kinds(s, dnd::stampGroups());
    c.title = s.scatter ? "Stamps to scatter" : "Stamps";
    c.hint = "Search stamps...";
    c.none = "No stamp by that name.";
    c.all = s.scatter ? "Choose stamps" : "All stamps";
    c.groups.push_back({"Your own", s.ownStamps, [&s] { ownHead(s); }});
    c.recent = &dnd::Settings::stampRecent;
    c.favorites = &dnd::Settings::stampFavorites;
    if (s.scatter)
        mixInto(c, s.stampMix, [&s](std::vector<std::string> now) { s.stampMix = std::move(now); });
    else
        c.pick = [&s](const std::string& id, int variant) {
            place(s, id, variant);
            used(&dnd::Settings::stampRecent, id);
        };
    return c;
}

namespace {
// What's placed next, or what's selected on the map, or `hint`; then the last ones and the favorites.
void singleOptions(State& s, const Catalog& c, const char* hint) {
    if (!s.stampId.empty())
        placeOptions(s, c);
    else if (!s.ed.chosen.empty())
        chosenOptions(s, c);
    else {
        openButton(s, c);
        ui::WrapText(palette().textMuted, hint);
    }
    ImGui::Spacing();
    drawPicks(s, c);
}
} // namespace

void drawSingleBuilding(State& s) {
    keepChosen(s.ed);
    singleOptions(s, buildingCatalog(s),
                  "Choose a building to place it, or click one on the map to change it. Drag a box to select several.");
}

void drawSingleLight(State& s) {
    singleOptions(s, lightCatalog(s),
                  "Choose a light and click where it goes. Click one on the map to move it or take it away, also one "
                  "that stands there by itself.");
}

void drawStampPanel(State& s) {
    Editor& e = s.ed;
    keepChosen(e);
    ui::SectionLabel("Stamps");
    static const char* const kModes[] = {"Place", "Scatter"};
    int mode = s.scatter ? 1 : 0;
    if (ui::SegmentedControl("##mode", kModes, 2, &mode, ImGui::GetContentRegionAvail().x)) {
        s.scatter = mode == 1;
        e.chosen.clear();
    }
    const Catalog c = stampCatalog(s);
    if (s.scatter) {
        drawMix(s, c);
        ImGui::Spacing();
        scatterOptions(s);
        drawPicks(s, c);
        return;
    }
    singleOptions(s, c,
                  "Choose a stamp to place it, or click one on the map to change it. Drag a box to select several.");
}

} // namespace MyApp::mm

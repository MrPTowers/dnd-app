// The lights of a city map (#264): what stands along its streets by itself, what one street or square has of its own,
// and single lights placed, moved and taken away by hand. core/city_lights.h says where the automatic ones stand.

#include "core/city_lights.h"
#include "core/stamp_city_lights.h"
#include "ui/application.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace MyApp::mm {

namespace {

// What a choice can hold, in the order it's offered.
const std::vector<std::string>& ordinary() {
    static const std::vector<std::string> all = {"citylamp", "citytorch", "citybasket", dnd::kDoorLanterns};
    return all;
}
const std::vector<std::string>& magical() {
    static const std::vector<std::string> all = {"cityglobe", "citycrystals", "cityrunes", "cityflame"};
    return all;
}

bool takesOwn(const dnd::MapPath& p) { return dnd::isSquare(p.kind) || dnd::isWay(p.kind); }

// The street or square under the mouse; a street that lies on a square is what's meant.
int streetAt(const Editor& e, double x, double y, double slack) {
    const auto& paths = e.map.paint.paths;
    int best = -1;
    double least = slack;
    for (std::size_t i = 0; i < paths.size(); ++i) {
        if (!takesOwn(paths[i])) continue;
        if (const double d = dnd::besidePath(paths[i], x, y); d < least) least = d, best = static_cast<int>(i);
    }
    return best;
}

void outline(const View& v, const dnd::MapPath& p, ImU32 color, float wide) {
    std::vector<ImVec2> at;
    for (const dnd::PathSpot& s : dnd::pathLine(p))
        at.push_back(v.at(static_cast<double>(s.x), static_cast<double>(s.y)));
    ImGui::GetWindowDrawList()->AddPolyline(at.data(), static_cast<int>(at.size()), color, 0, wide);
}

// The automatic light under the mouse, or -1.
int lightAt(const Editor& e, double x, double y, double slack) {
    int best = -1;
    double least = 1e18;
    for (std::size_t i = 0; i < e.lights.size(); ++i) {
        const dnd::MapStamp& m = e.lights[i].stamp;
        if (!e.map.view.free(m)) continue;
        const dnd::StampBox b = dnd::solidBox(m);
        if (x < b.x0 - slack || y < b.y0 - slack || x > b.x1 + slack || y > b.y1 + slack) continue;
        if (const double d = std::hypot(x - b.midX(), y - b.midY()); d < least) least = d, best = static_cast<int>(i);
    }
    return best;
}

dnd::MapPath* chosenStreet(Editor& e) {
    auto& paths = e.map.paint.paths;
    if (e.line < 0 || e.line >= static_cast<int>(paths.size())) return nullptr;
    dnd::MapPath& p = paths[static_cast<std::size_t>(e.line)];
    return takesOwn(p) ? &p : nullptr;
}

const dnd::StreetLight* chosenLight(Editor& e) {
    if (e.light >= static_cast<int>(e.lights.size())) e.light = -1;
    return e.light < 0 ? nullptr : &e.lights[static_cast<std::size_t>(e.light)];
}

void takeAway(Editor& e, const dnd::StreetLight& l) {
    if (l.path < e.map.paint.paths.size()) e.map.paint.paths[l.path].dark.emplace_back(l.stamp.x, l.stamp.y);
}

// The mix and the color of one choice. True when the color changed; the mix is kept by its catalog.
bool choiceOptions(State& s, dnd::LightChoice& c) {
    const dnd::LightChoice was = c;
    if (const auto mix = streetLightCatalog(s)) drawMix(s, *mix);
    if (std::any_of(c.kinds.begin(), c.kinds.end(), dnd::isMagicLight)) {
        std::uint32_t color = c.color.value_or(kEachItsOwn);
        if (colorChoice(s, "##lightcolor", color, kEachItsOwn, "Color of the magical ones", true))
            c.color = color == kEachItsOwn ? std::nullopt : std::optional(color);
        if (!c.color) ui::WrapText(palette().textMuted, "Each kind has its own color.");
    }
    return !(was == c);
}

void drawStreet(State& s, dnd::MapPath& p) {
    Editor& e = s.ed;
    ImGui::PushID(e.line);
    const auto change = [&](const auto& how) {
        beginChange(e);
        how();
        endChange(e);
    };
    ui::SectionLabel(dnd::isSquare(p.kind) ? "This square" : "This street");
    ImGui::TextUnformatted(dnd::pathKind(p.kind).name);
    const bool alley =
        !dnd::isSquare(p.kind) && p.kind != dnd::PathKind::PavedStreet && p.kind != dnd::PathKind::DirtStreet;
    int own = !p.lights ? 0 : p.lights->kinds.empty() && !e.ownLights ? 1 : 2;
    bool changed = ImGui::RadioButton("As the whole map", &own, 0);
    if (alley) ui::Tooltip("Alleys and trails only get lights when you give them their own");
    changed |= ImGui::RadioButton("No lights", &own, 1);
    changed |= ImGui::RadioButton("Its own", &own, 2);
    if (changed) {
        e.ownLights = own == 2;
        change([&] {
            if (own == 0)
                p.lights.reset();
            else if (own == 1)
                p.lights = dnd::LightChoice{};
            else // begins with what it has now
                p.lights = e.map.lights.streets;
        });
    }
    if (own == 2 && p.lights) {
        dnd::LightChoice c = *p.lights;
        if (c.kinds.empty()) ui::WrapText(palette().textMuted, "Choose one or more. Several take turns.");
        if (choiceOptions(s, c)) change([&] { p.lights->color = c.color; });
    }
    if (!p.dark.empty()) {
        ImGui::Spacing();
        const std::string label = ICON_FA_ROTATE_LEFT "  Put back " + std::to_string(p.dark.size()) + " taken away";
        if (ui::Button(label.c_str())) change([&] { p.dark.clear(); });
        ui::Tooltip("The lights you removed or moved by hand here");
    }
    ImGui::Spacing();
    if (ui::Button(ICON_FA_ARROW_LEFT "  The whole map")) chooseLine(s, -1);
    ImGui::PopID();
}

void drawWhole(State& s) {
    Editor& e = s.ed;
    const Palette& p = palette();
    ui::WrapText(p.textMuted,
                 "Choose what stands along the streets and around the squares. Several take turns. Click a "
                 "street or a square on the map to give it others, or none.");
    dnd::LightChoice c = e.map.lights.streets;
    if (choiceOptions(s, c)) {
        e.map.lights.streets.color = c.color;
        touch(e);
    }
    ui::SectionLabel("Candles in windows at night");
    static constexpr std::array<double, 4> kShares = {dnd::CityLights::kNoWindows, dnd::CityLights::kFewWindows,
                                                      dnd::CityLights::kMostWindows, dnd::CityLights::kAllWindows};
    static const char* const kNames[] = {"None", "A few", "Most", "All"};
    int now = 0;
    for (int i = 1; i < 4; ++i)
        if (std::abs(kShares[static_cast<std::size_t>(i)] - e.map.lights.windows) <
            std::abs(kShares[static_cast<std::size_t>(now)] - e.map.lights.windows))
            now = i;
    if (ui::SegmentedControl("##windows", kNames, 4, &now, ImGui::GetContentRegionAvail().x)) {
        e.map.lights.windows = kShares[static_cast<std::size_t>(now)];
        touch(e);
    }
    ui::Tooltip("How many windows are lit in the pictures of the night. A single building can be dark or all lit: "
                "choose it with the Buildings tool");
}

void drawByHand(State& s) {
    Editor& e = s.ed;
    keepChosen(e);
    if (s.stampId.empty() && e.chosen.empty())
        if (const dnd::StreetLight* l = chosenLight(e)) {
            const auto* kind = dnd::findStamp(l->stamp.id);
            ui::FitText(kind ? kind->name : "Light");
            ui::WrapText(palette().textMuted, "It stands there by itself. Drag it elsewhere, or take it away.");
            if (ui::Button(ICON_FA_TRASH "  Take it away")) removeLight(s);
            ui::Tooltip("Del does the same. Its street can put it back");
            ImGui::Spacing();
        }
    drawSingleLight(s);
}

} // namespace

std::optional<Catalog> streetLightCatalog(State& s) {
    Editor& e = s.ed;
    const dnd::MapPath* own = chosenStreet(e);
    if (own && (!own->lights || (own->lights->kinds.empty() && !e.ownLights)))
        return std::nullopt; // as the map, or none
    Catalog c = lightCatalog(s);
    c.title = own ? "Lights of this street" : "Lights along the streets";
    c.all = "Choose lights";
    c.groups = {{"Ordinary", ordinary()}, {"Magical", magical()}};
    mixInto(c, own ? own->lights->kinds : e.map.lights.streets.kinds, [&s](std::vector<std::string> now) {
        Editor& ed = s.ed;
        if (dnd::MapPath* p = chosenStreet(ed); p && p->lights) {
            ed.ownLights = true;
            beginChange(ed);
            p->lights->kinds = std::move(now);
            endChange(ed);
        } else if (!p) {
            ed.map.lights.streets.kinds = std::move(now);
            touch(ed);
        }
    });
    return c;
}

void refreshLights(State& s) {
    Editor& e = s.ed;
    if (!isCity(s)) {
        e.lights.clear();
        e.lanterns.clear();
        return;
    }
    // While buildings are dragged the lights wait; a street takes its own along.
    if (e.lightsOf == e.serial && (!e.changing || e.lightPaths == e.map.paint.paths)) return;
    e.lightsOf = e.serial;
    e.lightPaths = e.map.paint.paths;
    e.lanterns = dnd::houseLanterns(e.map.paint, e.map.stamps, e.map.lights);
    e.lights = dnd::streetLights(e.map.paint, e.map.stamps, e.map.lights);
}

void removeLight(State& s) {
    Editor& e = s.ed;
    if (const dnd::StreetLight* l = chosenLight(e)) {
        beginChange(e);
        takeAway(e, *l);
        endChange(e);
    }
    e.light = -1;
}

void lightsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const double x = v.x(mouse.x), y = v.y(mouse.y);
    const ImU32 accent = ImGui::GetColorU32(palette().accent);
    if (!s.lightHand) {
        letGo(e);
        const int over = hovered ? streetAt(e, x, y, static_cast<double>(6 / v.k)) : -1;
        if (over >= 0 && over != e.line)
            outline(v, e.map.paint.paths[static_cast<std::size_t>(over)], IM_COL32(255, 255, 255, 190), 2);
        if (pressed) {
            chooseLine(s, over);
            e.ownLights = false;
        }
        if (const dnd::MapPath* p = chosenStreet(e)) {
            outline(v, *p, IM_COL32(0, 0, 0, 170), 5);
            outline(v, *p, accent, 2.5f);
        }
        return;
    }
    if (e.lightGrab) { // the automatic one goes with the mouse, from now on as one placed by hand
        const bool moved = e.changing;
        if (down) {
            if (!moved && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3))
                if (const dnd::StreetLight* l = chosenLight(e)) {
                    const dnd::StreetLight was = *l;
                    beginChange(e);
                    takeAway(e, was);
                    e.map.stamps.push_back(was.stamp);
                    e.chosen = {e.map.stamps.size() - 1};
                    e.light = -1;
                }
            if (e.changing) e.map.stamps.back().x = x + e.offX, e.map.stamps.back().y = y + e.offY;
            return;
        }
        e.lightGrab = false;
        endChange(e);
    }
    const int over = hovered && s.stampId.empty() && e.grab == Editor::Grab::None && !ImGui::GetIO().KeyShift
                         ? lightAt(e, x, y, static_cast<double>(4 / v.k))
                         : -1;
    if (over >= 0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (pressed && over >= 0) {
        e.chosen.clear();
        e.light = over;
        e.lightGrab = true;
        const dnd::MapStamp& m = e.lights[static_cast<std::size_t>(over)].stamp;
        e.offX = m.x - x, e.offY = m.y - y;
        return;
    }
    if (pressed) e.light = -1;
    stampsWithMouse(s, v, hovered, pressed, down);
    if (const dnd::StreetLight* l = chosenLight(e)) {
        const dnd::StampBox b = dnd::solidBox(l->stamp);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRect(v.at(b.x0, b.y0), v.at(b.x1, b.y1), IM_COL32(0, 0, 0, 150), 0, 0, 3.5f);
        dl->AddRect(v.at(b.x0, b.y0), v.at(b.x1, b.y1), accent, 0, 0, 1.5f);
    }
}

bool lightKeys(State& s) {
    Editor& e = s.ed;
    if (s.lightHand) {
        if (e.light >= 0 && !e.lightGrab) {
            if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) {
                removeLight(s);
                return false;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                e.light = -1;
                return true;
            }
        }
        return e.lightGrab ? false : stampKeys(s);
    }
    if (e.line < 0 || !ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return false;
    chooseLine(s, -1);
    return true;
}

void drawLightPanel(State& s) {
    Editor& e = s.ed;
    ui::SectionLabel("Lights");
    static const char* const kModes[] = {"Streets", "One by one"};
    int mode = s.lightHand ? 1 : 0;
    if (ui::SegmentedControl("##lights", kModes, 2, &mode, ImGui::GetContentRegionAvail().x)) {
        s.lightHand = mode == 1;
        s.stampId.clear();
        e.chosen.clear();
        e.light = -1;
        chooseLine(s, -1);
    }
    if (s.lightHand)
        drawByHand(s);
    else if (dnd::MapPath* p = chosenStreet(e))
        drawStreet(s, *p);
    else
        drawWhole(s);
}

} // namespace MyApp::mm

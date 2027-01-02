// The map maker's stamps on the map (#261): shows them and the border, places, scatters, selects and changes them.

#include "ui/application.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace MyApp::mm {

namespace {

using Grab = Editor::Grab;

constexpr double kPi = 3.14159265358979;
constexpr float kHandle = 6, kReach = 11, kTurnAway = 30; // in screen pixels
constexpr std::size_t kTextureBytes = 512u << 20, kPictureBytes = 384u << 20;

bool isChosen(const Editor& e, std::size_t i) {
    return std::find(e.chosen.begin(), e.chosen.end(), i) != e.chosen.end();
}

// Its picture at the wanted size, or meanwhile at whatever size there is.
const StampTexture* bestTexture(State& s, dnd::StampKey key) {
    // While the land under it is being painted, one that shows its ground stays as it was until the new picture is
    // there.
    static std::unordered_map<std::string, std::string> before;
    std::string* last = nullptr;
    if (key.ground != 0) {
        dnd::StampKey any = key;
        any.ground = 0;
        last = &before[any.text()];
    }
    if (const StampTexture* t = stampTexture(s, key, true)) {
        if (last) *last = key.text();
        return t;
    }
    if (last && !last->empty())
        if (const auto it = s.stampTextures.find(*last); it != s.stampTextures.end()) {
            it->second.used = ImGui::GetFrameCount();
            return &it->second;
        }
    const int wanted = key.scale;
    for (const int scale : {4, 2, 1, 8, 16}) {
        if (scale == wanted) continue;
        key.scale = scale;
        if (const auto it = s.stampTextures.find(key.text()); it != s.stampTextures.end()) {
            it->second.used = ImGui::GetFrameCount();
            return &it->second;
        }
    }
    return nullptr;
}

void drawOne(State& s, const View& v, dnd::MapStamp m, ImU32 tint = IM_COL32_WHITE) {
    const dnd::WorldMapFile& map = s.ed.map;
    const double pixels = m.size * static_cast<double>(v.k);
    const auto alpha = static_cast<ImU32>(std::lround((tint >> IM_COL32_A_SHIFT & 255) * m.opacity));
    tint = (tint & ~IM_COL32_A_MASK) | alpha << IM_COL32_A_SHIFT;
    if (const auto key = dnd::shadowKey(m, map.paint.look, map.paint.above, map.scale, pixels))
        if (const StampTexture* t = bestTexture(s, *key); t && t->texture.valid()) {
            const auto c = dnd::shadowCorners(dnd::shadowed(m, t->wide, t->tall), dnd::shadowRoom(m), map.paint.above);
            const auto at = [&](std::size_t i) { return v.at(c[i].first, c[i].second); };
            ImGui::GetWindowDrawList()->AddImageQuad(ImTextureRef(t->texture.id), at(0), at(1), at(2), at(3),
                                                     ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1),
                                                     IM_COL32(255, 255, 255, alpha));
        }
    const StampTexture* t =
        bestTexture(s, dnd::stampKey(m, map.paint.look, map.paint.above, map.scale, pixels, &map.paint));
    if (!t || !t->texture.valid()) return;
    dnd::fitPicture(m, t->wide, t->tall, t->corner);
    const auto corner = [&](double x, double y) {
        const auto [mx, my] = dnd::toMap(m, x, y);
        return v.at(mx, my);
    };
    ImGui::GetWindowDrawList()->AddImageQuad(ImTextureRef(t->texture.id), corner(0, 0), corner(m.wide, 0),
                                             corner(m.wide, m.tall), corner(0, m.tall), ImVec2(0, 0), ImVec2(1, 0),
                                             ImVec2(1, 1), ImVec2(0, 1), tint);
}

void drawBorder(State& s, const View& v) {
    Editor& e = s.ed;
    const dnd::WorldPaint& m = e.map.paint;
    const dnd::MapBorder border = e.map.border;
    const std::string wanted = border.style < 0 ? ""
                                                : std::to_string(border.style) + "|" + std::to_string(border.color) +
                                                      (m.look == dnd::PaintLook::Ink ? "|ink" : "|painted");
    static std::string drawing;
    if (e.bordering.valid() &&
        (IsScreenshotMode() || e.bordering.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
        const auto parts = e.bordering.get();
        if (drawing == wanted) { // or another one was chosen meanwhile
            freeStampPictures(s);
            for (const auto& p : parts) {
                const auto picture = dnd::stampPicture(p.rgba, p.rect.w, p.rect.h, 1);
                const int levels = std::min(5, static_cast<int>(picture.level.size()));
                const Texture t = CreateDrawnTexture(p.rect.w, p.rect.h, levels);
                for (int l = 0; l < levels; ++l)
                    UpdateDrawnTexture(t, l, 0, 0, std::max(1, p.rect.w >> l), std::max(1, p.rect.h >> l),
                                       picture.level[static_cast<std::size_t>(l)].data());
                e.borderParts.emplace_back(p.rect, t);
            }
            e.borderShown = wanted;
        }
    }
    if (wanted.empty()) {
        if (!e.borderParts.empty()) freeStampPictures(s);
        return;
    }
    if (e.borderShown != wanted && !e.bordering.valid()) {
        drawing = wanted;
        e.bordering = std::async(std::launch::async, dnd::drawMapBorder, m.width, m.height, m.look, border);
    }
    for (const auto& [r, t] : e.borderParts)
        ImGui::GetWindowDrawList()->AddImage(ImTextureRef(t.id), v.at(r.x, r.y), v.at(r.x + r.w, r.y + r.h));
}

// Whether the open tool selects such a one: the Lights tool only lights.
bool takes(const State& s, const dnd::MapStamp& m) {
    return (s.tool != Tool::Lights || dnd::isLight(m.id)) && s.ed.map.view.free(m);
}

// The frontmost one with something to see there, or -1. `slack`: how far beside it still counts, in map pixels.
int stampAt(State& s, double x, double y, double slack) {
    const Editor& e = s.ed;
    auto order = dnd::stampOrder(e.map.stamps);
    order.erase(std::remove_if(order.begin(), order.end(), [&](std::size_t i) { return !takes(s, e.map.stamps[i]); }),
                order.end());
    for (auto it = order.rbegin(); it != order.rend(); ++it) { // a list of numbers lies over everything
        const dnd::MapStamp& m = e.map.stamps[*it];
        if (!dnd::isNumberList(m)) continue;
        const auto [u, w] = dnd::toDrawing(m, x, y);
        if (u >= 0 && w >= 0 && u <= m.wide && w <= m.tall) return static_cast<int>(*it);
    }
    for (const double far : {0.0, slack})
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            dnd::MapStamp m = e.map.stamps[*it];
            if (dnd::isNumberList(m)) continue;
            const dnd::StampBox box = dnd::stampBox(m);
            if (x < box.x0 - far || y < box.y0 - far || x > box.x1 + far || y > box.y1 + far) continue;
            // Buildings turned just now may have no picture yet; small ones are drawn at once.
            const auto key = dnd::stampKey(m, e.map.paint.look, e.map.paint.above, e.map.scale, 1);
            const auto p = m.building() ? s.pictures->get(key) : s.pictures->ready(key, true);
            if (!p || p->w <= 0) continue;
            dnd::fitPicture(m, p->wide(), p->tall(), p->corner);
            for (const auto& [dx, dy] : {std::pair{0.0, 0.0}, {far, 0.0}, {-far, 0.0}, {0.0, far}, {0.0, -far}}) {
                const auto [u, w] = dnd::toDrawing(m, x + dx, y + dy);
                const int px = static_cast<int>(std::floor(u * p->scale)),
                          py = static_cast<int>(std::floor(w * p->scale));
                if (px < 0 || py < 0 || px >= p->w || py >= p->h) continue;
                if (p->level[0][(static_cast<std::size_t>(py) * static_cast<std::size_t>(p->w) +
                                 static_cast<std::size_t>(px)) *
                                    4 +
                                3] > (m.building() ? 150 : 60)) // not on a building's shade
                    return static_cast<int>(*it);
            }
        }
    return -1;
}

// The next one, as it'd be placed there.
dnd::MapStamp nextAt(State& s, const View& v, double x, double y) {
    dnd::MapStamp m = newStamp(s, s.stampId, s.stampVariant >= 0 ? s.stampVariant : s.nextVariant);
    m.x = x;
    m.y = y;
    if (!ImGui::GetIO().KeyAlt)
        dnd::snapToCanal(m, s.ed.map.paint.paths, s.ed.map.paint.above, static_cast<double>(16 / v.k));
    return m;
}

void placeOne(State& s, const dnd::MapStamp& m) {
    Editor& e = s.ed;
    beginChange(e);
    e.map.stamps.push_back(m);
    endChange(e);
    ++s.nextVariant;
}

void placeWithMouse(State& s, const View& v, bool hovered, bool pressed) {
    if (!hovered) return;
    const ImGuiIO& io = ImGui::GetIO();
    const double x = v.x(io.MousePos.x), y = v.y(io.MousePos.y);
    const dnd::WorldPaint& map = s.ed.map.paint;
    if (x < 0 || y < 0 || x > map.width || y > map.height) return;
    if (pressed) placeOne(s, nextAt(s, v, x, y));
    const dnd::MapStamp m = nextAt(s, v, x, y);
    drawOne(s, v, m, IM_COL32(255, 255, 255, 190));
    if (m.id == "scalebar") drawLetters(s, v, dnd::stampLetters(m, map.look, s.ed.map.scale), 190);
}

void scatterDab(State& s, double x, double y, bool erase) {
    Editor& e = s.ed;
    auto& all = e.map.stamps;
    if (erase) { // of the kinds that are ticked
        const auto gone = [&](const dnd::MapStamp& m) {
            return e.map.view.free(m) && std::find(s.stampMix.begin(), s.stampMix.end(), m.id) != s.stampMix.end() &&
                   std::hypot(m.x - x, m.foot() - y) < s.scatterBrush.radius;
        };
        all.erase(std::remove_if(all.begin(), all.end(), gone), all.end());
        return;
    }
    std::vector<std::vector<dnd::MapStamp>> mix;
    for (const std::string& id : s.stampMix) {
        const auto* kind = dnd::findStamp(id);
        auto& variants = mix.emplace_back();
        for (int i = 0; i < (kind ? kind->variants : 1); ++i) variants.push_back(newStamp(s, id, i));
    }
    const auto more = dnd::scatterStamps(e.map.paint, all, mix, s.scatterBrush, x, y, s.scatterSeed);
    all.insert(all.end(), more.begin(), more.end());
}

void scatterWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    const ImGuiIO& io = ImGui::GetIO();
    const double x = v.x(io.MousePos.x), y = v.y(io.MousePos.y);
    if (pressed && !s.stampMix.empty()) {
        e.chosen.clear();
        beginChange(e);
        e.grab = Grab::Scatter;
        e.lastX = x, e.lastY = y;
        scatterDab(s, x, y, io.KeyShift);
    } else if (e.grab == Grab::Scatter && down) {
        const double far = std::hypot(x - e.lastX, y - e.lastY), step = std::max(4.0, s.scatterBrush.radius * 0.3);
        const int n = static_cast<int>(far / step);
        const double fromX = e.lastX, fromY = e.lastY;
        for (int i = 1; i <= n; ++i) {
            e.lastX = fromX + (x - fromX) * i * step / far;
            e.lastY = fromY + (y - fromY) * i * step / far;
            scatterDab(s, e.lastX, e.lastY, io.KeyShift);
        }
    } else if (e.grab == Grab::Scatter)
        letGo(e);
    if (!hovered && e.grab != Grab::Scatter) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float r = static_cast<float>(s.scatterBrush.radius) * v.k;
    dl->AddCircle(io.MousePos, r + 1, IM_COL32(0, 0, 0, 140), 0, 3.0f);
    dl->AddCircle(io.MousePos, r + 1,
                  s.stampMix.empty() ? IM_COL32(150, 150, 150, 200)
                  : io.KeyShift      ? IM_COL32(255, 120, 100, 255)
                                     : IM_COL32(255, 255, 255, 255),
                  0, 1.5f);
    if (s.stampMix.empty() && hovered) ui::ShowTooltip("Choose one or more stamps to scatter (F)");
}

struct Frame {
    ImVec2 corner[4], top, turn; // the handle that turns stands off the middle of the top
};
// Around what's chosen: turned with a single one, straight around several.
Frame frameOf(const Editor& e, const View& v) {
    dnd::MapStamp m;
    const bool building = e.chosen.size() == 1 && e.map.stamps[e.chosen.front()].building();
    if (e.chosen.size() == 1 && !building)
        m = e.map.stamps[e.chosen.front()];
    else {
        const dnd::StampBox box = dnd::solidBox(e.map.stamps, e.chosen);
        m.x = box.midX(), m.y = box.midY();
        const double least = static_cast<double>(kHandle * 8 / v.k); // the handles leave room for a small one
        m.wide = std::max(box.x1 - box.x0, least), m.tall = std::max(box.y1 - box.y0, least);
    }
    m.flip = false;
    Frame f;
    const auto corner = [&](double x, double y) {
        const auto [mx, my] = dnd::toMap(m, x, y);
        return v.at(mx, my);
    };
    f.corner[0] = corner(0, 0), f.corner[1] = corner(m.wide, 0);
    f.corner[2] = corner(m.wide, m.tall), f.corner[3] = corner(0, m.tall);
    f.top = corner(m.wide / 2, 0);
    f.turn = ImVec2(f.top.x + kTurnAway * static_cast<float>(std::sin(m.turn)),
                    f.top.y - kTurnAway * static_cast<float>(std::cos(m.turn)));
    if (building) { // before its door
        const dnd::MapStamp& b = e.map.stamps[e.chosen.front()];
        const auto [x, y] = dnd::toPicture(-std::sin(b.turn), std::cos(b.turn), e.map.paint.above);
        const double off = std::hypot(m.wide, m.tall) / 2 + static_cast<double>(kTurnAway / v.k), l = std::hypot(x, y);
        f.top = v.at(b.x, b.y);
        f.turn = v.at(b.x + x / l * off, b.y + y / l * off);
    }
    return f;
}

void drawFrame(const Frame& f) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 accent = ImGui::GetColorU32(palette().accent), dark = IM_COL32(0, 0, 0, 150);
    dl->AddPolyline(f.corner, 4, dark, ImDrawFlags_Closed, 3.5f);
    dl->AddPolyline(f.corner, 4, accent, ImDrawFlags_Closed, 1.5f);
    dl->AddLine(f.top, f.turn, dark, 3.5f);
    dl->AddLine(f.top, f.turn, accent, 1.5f);
    for (const ImVec2& c : f.corner) {
        dl->AddRectFilled(ImVec2(c.x - kHandle, c.y - kHandle), ImVec2(c.x + kHandle, c.y + kHandle), accent, 2);
        dl->AddRect(ImVec2(c.x - kHandle, c.y - kHandle), ImVec2(c.x + kHandle, c.y + kHandle), dark, 2);
    }
    dl->AddCircleFilled(f.turn, kHandle + 1, accent);
    dl->AddCircle(f.turn, kHandle + 1, dark);
}

// Moves, resizes or turns what's chosen from how it was when the drag began.
void dragChosen(Editor& e, double x, double y, bool shift, double slack) {
    if (e.before.size() != e.map.stamps.size()) return;
    double by = 1, turn = 0;
    if (e.grab == Grab::Size) {
        const double from = std::hypot(e.fromX - e.aroundX, e.fromY - e.aroundY);
        // Along the line it was grabbed on, so that it follows the mouse and never turns inside out.
        const double along = ((x - e.aroundX) * (e.fromX - e.aroundX) + (y - e.aroundY) * (e.fromY - e.aroundY)) /
                             std::max(1.0, from * from);
        double lo = 0, hi = 1e9; // all of them stay within what a stamp can be
        for (const std::size_t i : e.chosen) {
            lo = std::max(lo, dnd::kSmallestStamp / e.before[i].size);
            hi = std::min(hi, dnd::kLargestStamp / e.before[i].size);
        }
        by = std::clamp(along, std::min(lo, 1.0), std::max(hi, 1.0));
    } else if (e.grab == Grab::Turn) {
        const auto angle = [&](double px, double py) {
            const auto [gx, gy] = dnd::toGround(px - e.aroundX, py - e.aroundY, !turnsOnGround(e));
            return std::atan2(gy, gx);
        };
        turn = angle(x, y) - angle(e.fromX, e.fromY);
        if (shift) { // in steps of 15 degrees; a single one to straight ones
            const double now = e.chosen.size() == 1 ? e.before[e.chosen.front()].turn : 0;
            turn = std::round((now + turn) / (kPi / 12)) * (kPi / 12) - now;
        }
    }
    for (const std::size_t i : e.chosen) {
        dnd::MapStamp m = e.before[i];
        if (e.grab == Grab::Move) {
            m.x += x - e.fromX;
            m.y += y - e.fromY;
            if (e.chosen.size() == 1 && !ImGui::GetIO().KeyAlt)
                dnd::snapToCanal(m, e.map.paint.paths, e.map.paint.above, slack);
        } else if (e.grab == Grab::Size)
            dnd::growStamp(m, by, e.aroundX, e.aroundY);
        else
            dnd::turnStamp(m, turn, e.aroundX, e.aroundY, turnsOnGround(e));
        e.map.stamps[i] = m;
    }
}

// The box that was dragged open: what has its middle in it.
void chooseInBox(State& s, double x, double y) {
    Editor& e = s.ed;
    const double x0 = std::min(x, e.fromX), x1 = std::max(x, e.fromX), y0 = std::min(y, e.fromY),
                 y1 = std::max(y, e.fromY);
    for (std::size_t i = 0; i < e.map.stamps.size(); ++i) {
        const dnd::MapStamp& m = e.map.stamps[i];
        if (takes(s, m) && m.x >= x0 && m.x <= x1 && m.y >= y0 && m.y <= y1 && !isChosen(e, i)) e.chosen.push_back(i);
    }
}

void selectWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mouse = io.MousePos;
    const double x = v.x(mouse.x), y = v.y(mouse.y);
    const auto near = [&](const ImVec2& at) { return std::hypot(at.x - mouse.x, at.y - mouse.y) < kReach; };
    Frame f;
    int over = 0; // 1-4 a corner, 5 the turning handle
    if (!e.chosen.empty()) {
        f = frameOf(e, v);
        for (int i = 0; i < 4 && hovered; ++i)
            if (near(f.corner[i])) over = i + 1;
        if (hovered && near(f.turn)) over = 5;
    }
    if (e.grab == Grab::None && hovered && over) {
        const ImVec2 mid((f.corner[0].x + f.corner[2].x) / 2, (f.corner[0].y + f.corner[2].y) / 2);
        ImGui::SetMouseCursor(over == 5                                   ? ImGuiMouseCursor_Hand
                              : (mouse.x - mid.x) * (mouse.y - mid.y) > 0 ? ImGuiMouseCursor_ResizeNWSE
                                                                          : ImGuiMouseCursor_ResizeNESW);
    }
    if (pressed) {
        e.fromX = x, e.fromY = y;
        e.toggled = false;
        if (over) {
            e.grab = over == 5 ? Grab::Turn : Grab::Size;
            // The opposite corner stays, or the middle.
            const ImVec2 a = f.corner[over == 5 ? 0 : (over + 1) % 4], b = over == 5 ? f.corner[2] : a;
            e.aroundX = v.x((a.x + b.x) / 2), e.aroundY = v.y((a.y + b.y) / 2);
            if (const dnd::MapStamp& m = e.map.stamps[e.chosen.front()];
                over == 5 && e.chosen.size() == 1 && m.building())
                e.aroundX = m.x, e.aroundY = m.y;
            beginChange(e);
        } else {
            const int hit = stampAt(s, x, y, 4.0 / static_cast<double>(v.k));
            if (hit < 0) {
                if (!io.KeyShift) e.chosen.clear();
                e.grab = Grab::Box;
            } else {
                const auto i = static_cast<std::size_t>(hit);
                if (io.KeyShift && isChosen(e, i)) {
                    e.chosen.erase(std::remove(e.chosen.begin(), e.chosen.end(), i), e.chosen.end());
                    e.toggled = true;
                } else if (!isChosen(e, i)) {
                    if (!io.KeyShift) e.chosen.clear();
                    e.chosen.push_back(i);
                }
                if (!e.toggled) {
                    e.grab = Grab::Move;
                    beginChange(e);
                }
            }
        }
    } else if (e.grab != Grab::None && down) {
        if (e.grab == Grab::Box) {
            const ImVec2 a = v.at(e.fromX, e.fromY);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 lo(std::min(a.x, mouse.x), std::min(a.y, mouse.y)),
                hi(std::max(a.x, mouse.x), std::max(a.y, mouse.y));
            dl->AddRectFilled(lo, hi, (ImGui::GetColorU32(palette().accent) & 0x00ffffff) | 0x30000000);
            dl->AddRect(lo, hi, ImGui::GetColorU32(palette().accent), 0, 0, 1.5f);
        } else if (e.grab != Grab::Move || ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3)) // not by a mere click
            dragChosen(e, x, y, io.KeyShift, static_cast<double>(16 / v.k));
    } else if (e.grab == Grab::Box) {
        e.grab = Grab::None;
        chooseInBox(s, x, y);
    } else
        letGo(e);
    if (!e.chosen.empty()) drawFrame(frameOf(e, v));
}

} // namespace

// Buildings are turned on the ground, which a city seen at a corner shows at a slant.
bool turnsOnGround(const Editor& e) {
    const dnd::WorldPaint& m = e.map.paint;
    return m.townUnit > 0 && !m.above &&
           std::any_of(e.chosen.begin(), e.chosen.end(), [&](std::size_t i) { return e.map.stamps[i].building(); });
}

std::pair<double, double> middleOf(const std::vector<dnd::MapStamp>& all, const std::vector<std::size_t>& chosen) {
    if (chosen.size() == 1 && all[chosen.front()].building()) // where it stands
        return {all[chosen.front()].x, all[chosen.front()].y};
    const dnd::StampBox box = dnd::solidBox(all, chosen);
    return {box.midX(), box.midY()};
}

void drawStamp(State& s, const View& v, dnd::MapStamp m, int alpha) {
    drawOne(s, v, std::move(m), IM_COL32(255, 255, 255, alpha));
}

const StampTexture* stampTexture(State& s, const dnd::StampKey& key, bool first) {
    const std::string name = key.text();
    if (const auto it = s.stampTextures.find(name); it != s.stampTextures.end()) {
        it->second.used = ImGui::GetFrameCount();
        return &it->second;
    }
    const auto p = IsScreenshotMode() ? s.pictures->get(key) : s.pictures->ready(key, first);
    if (!p) return nullptr;
    StampTexture t;
    t.used = ImGui::GetFrameCount();
    if (p->w > 0) {
        t.wide = p->wide(), t.tall = p->tall(), t.corner = p->corner;
        t.texture = CreateDrawnTexture(p->w, p->h, static_cast<int>(p->level.size()));
        for (std::size_t l = 0; l < p->level.size(); ++l)
            UpdateDrawnTexture(t.texture, static_cast<int>(l), 0, 0, std::max(1, p->w >> l), std::max(1, p->h >> l),
                               p->level[l].data());
        s.stampBytes += p->bytes();
    }
    return &s.stampTextures.emplace(name, t).first->second;
}

dnd::MapStamp newStamp(State& s, const std::string& id, int variant) {
    dnd::MapStamp m;
    m.id = id;
    m.size = s.stampSize;
    m.turn = static_cast<double>(s.stampTurn) * kPi / 180;
    m.flip = s.stampFlip;
    m.layer = s.stampLayer;
    m.opacity = static_cast<double>(s.stampOpacity);
    m.shadow = s.stampShadow;
    if (const auto* kind = dnd::findStamp(id)) {
        m.variant = variant % kind->variants;
        const auto it = s.stampColors.find(id);
        m.color = it == s.stampColors.end() ? kind->color : it->second;
    }
    if (m.building()) {
        const double unit = isCity(s) ? s.ed.map.paint.townUnit : 1;
        m.size = std::clamp(unit * static_cast<double>(s.buildSize), dnd::kSmallestStamp, dnd::kLargestStamp);
        m.turn = static_cast<double>(s.buildTurn) * kPi / 180;
        m.flip = false;
        m.layer = dnd::usualLayer(id);
    }
    measure(s, m);
    return m;
}

void measure(State& s, dnd::MapStamp& m) {
    const Editor& e = s.ed;
    if (m.building()) {
        dnd::measureBuilding(m, e.map.paint.above);
        return;
    }
    // Its own color has nothing to do with it, so one picture serves all.
    dnd::MapStamp usual = m;
    if (const auto* kind = dnd::findStamp(m.id)) usual.color = kind->color;
    static std::map<std::string, std::pair<double, double>> known;
    const auto key = dnd::stampKey(usual, dnd::PaintLook::Painted, e.map.paint.above, e.map.scale, 1);
    const std::string name = key.text();
    auto it = known.find(name);
    if (it == known.end() || m.own()) {
        const auto p = s.pictures->get(key);
        if (p->w <= 0) return;
        it = known.insert_or_assign(name, std::pair{p->wide(), p->tall()}).first;
    }
    m.wide = it->second.first, m.tall = it->second.second;
}

void beginChange(Editor& e) {
    if (e.changing) return;
    e.before = e.map.stamps;
    e.beforeLabels = e.map.labels;
    e.beforePaths = e.map.paint.paths;
    e.beforeRegions = e.map.paint.regions;
    e.changing = true;
}

void endChange(Editor& e) {
    if (!e.changing) return;
    e.changing = false;
    dnd::tidyNumbers(e.map.stamps, e.map.paint);
    dnd::WorldPaint& m = e.map.paint;
    const bool stamps = e.before != e.map.stamps, paths = e.beforePaths != m.paths || e.beforeRegions != m.regions;
    if (stamps && !paths) {
        e.undo.stamps(std::move(e.before));
        touch(e);
    }
    if (e.beforeLabels != e.map.labels) {
        e.undo.labels(std::move(e.beforeLabels));
        touch(e);
    }
    if (paths) {
        dnd::followCrossings(m.paths);
        if (stamps)
            e.undo.together(std::move(e.before), std::move(e.beforePaths), std::move(e.beforeRegions));
        else
            e.undo.paths(std::move(e.beforePaths), std::move(e.beforeRegions));
        touch(e);
    }
    e.before.clear();
    e.beforeLabels.clear();
    e.beforePaths.clear();
    e.beforeRegions.clear();
}

void drawLetters(State& s, const View& v, const std::vector<dnd::Letter>& letters, int alpha) {
    for (const dnd::Letter& l : letters)
        drawOne(s, v, l.at,
                IM_COL32(l.color >> 16 & 255, l.color >> 8 & 255, l.color & 255, static_cast<unsigned>(alpha)));
}

void letGo(Editor& e) {
    if (e.grab == Grab::None) return;
    e.grab = Grab::None;
    endChange(e);
}

void forEachChosen(Editor& e, const std::function<void(dnd::MapStamp&)>& change) {
    const bool within = e.changing; // a slider's: its end is the step's end
    beginChange(e);
    for (const std::size_t i : e.chosen) change(e.map.stamps[i]);
    if (!within) endChange(e);
}

void deleteChosen(Editor& e) {
    if (e.chosen.empty()) return;
    letGo(e);
    beginChange(e);
    std::vector<dnd::MapStamp> left;
    for (std::size_t i = 0; i < e.map.stamps.size(); ++i)
        if (!isChosen(e, i)) left.push_back(e.map.stamps[i]);
    e.map.stamps = std::move(left);
    e.chosen.clear();
    endChange(e);
}

void copyChosen(State& s) {
    if (s.ed.chosen.empty()) return;
    s.copied.clear();
    for (const std::size_t i : s.ed.chosen) s.copied.push_back(s.ed.map.stamps[i]);
}

void pasteStamps(State& s, double dx, double dy) {
    Editor& e = s.ed;
    if (s.copied.empty()) return;
    letGo(e);
    s.stampId.clear();
    s.scatter = false;
    beginChange(e);
    e.chosen.clear();
    for (dnd::MapStamp m : s.copied) {
        if (!e.map.view.free(m)) continue;
        m.x = std::clamp(m.x + dx, 0.0, static_cast<double>(e.map.paint.width));
        m.y = std::clamp(m.y + dy, 0.0, static_cast<double>(e.map.paint.height));
        if (m.building()) {
            measure(s, m);                  // it may come from a map that's seen another way
            m.name.clear(), m.note.clear(); // another house, not the same one twice
            m.showName = m.hidden = false;
            m.number = 0;
            m.battles.clear();
        } else
            m.note.clear(), m.city.clear(); // and another town
        e.chosen.push_back(e.map.stamps.size());
        e.map.stamps.push_back(m);
    }
    endChange(e);
}

void freeStampPictures(State& s) {
    for (auto& [rect, texture] : s.ed.borderParts) FreeDrawnTexture(texture);
    s.ed.borderParts.clear();
    s.ed.borderShown.clear();
}

void drawStamps(State& s, const View& v, const ImVec2& from, const ImVec2& to) {
    Editor& e = s.ed;
    refreshOwnStamps(s);
    // A slider that went away while it was held.
    if (e.changing && e.grab == Grab::None && e.labelGrab == Editor::LabelGrab::None && !ImGui::IsAnyItemActive())
        endChange(e);
    if (s.stampBytes > kTextureBytes) { // those not seen for longest go; they come back when they're needed
        const int now = ImGui::GetFrameCount();
        for (auto it = s.stampTextures.begin(); it != s.stampTextures.end();) {
            if (now - it->second.used < 120) {
                ++it;
                continue;
            }
            FreeDrawnTexture(it->second.texture);
            it = s.stampTextures.erase(it);
        }
        s.stampBytes = 0;
        for (const auto& [name, t] : s.stampTextures)
            s.stampBytes +=
                static_cast<std::size_t>(t.texture.width) * static_cast<std::size_t>(t.texture.height) * 16 / 3;
    }
    if (ImGui::GetFrameCount() % 256 == 0) s.pictures->trim(kPictureBytes);
    const ImVec2 low = v.at(e.map.paint.width, e.map.paint.height);
    const ImVec2 a(std::max(from.x, v.min.x), std::max(from.y, v.min.y)),
        b(std::min(to.x, low.x), std::min(to.y, low.y));
    if (a.x >= b.x || a.y >= b.y) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(a, b, true);
    refreshLights(s);
    const auto order = dnd::stampOrder(e.map.stamps);
    // The lights that stand there by themselves come in between.
    std::vector<const dnd::MapStamp*> shown;
    shown.reserve(order.size() + e.lights.size());
    for (const std::size_t i : order) shown.push_back(&e.map.stamps[i]);
    const auto before = [](const dnd::MapStamp* l, const dnd::MapStamp* r) {
        return l->layer != r->layer ? l->layer < r->layer : l->foot() < r->foot();
    };
    for (const dnd::StreetLight& l : e.lights) shown.push_back(&l.stamp);
    if (!e.lights.empty()) std::stable_sort(shown.begin(), shown.end(), before);
    const dnd::LayerView& view = e.map.view;
    for (const dnd::MapStamp* one : shown) {
        const dnd::MapStamp& m = *one;
        if (dnd::isNumberList(m) || !view.shows(m)) continue;
        dnd::StampBox box = dnd::stampBox(m);
        if (m.shadow >= dnd::MapStamp::Shadow::Soft) { // it may reach where the stamp doesn't
            const double far = (box.y1 - box.y0) * 1.3 + 20 * m.size;
            box = {box.x0 - far, box.y0 - far, box.x1 + far, box.y1 + far};
        }
        const ImVec2 lo = v.at(box.x0, box.y0), hi = v.at(box.x1, box.y1);
        if (hi.x < a.x || hi.y < a.y || lo.x > b.x || lo.y > b.y) continue;
        const auto at = static_cast<std::size_t>(one - e.map.stamps.data());
        const bool own = !e.map.stamps.empty() && one >= e.map.stamps.data() && at < e.map.stamps.size();
        if (own && at < e.lanterns.size() && e.lanterns[at] != 0) {
            dnd::MapStamp hung = m;
            hung.lantern = e.lanterns[at];
            drawOne(s, v, hung);
        } else
            drawOne(s, v, m);
        if (m.id == "scalebar" || !m.text.empty())
            drawLetters(s, v, dnd::stampLetters(m, e.map.paint.look, e.map.scale),
                        static_cast<int>(std::lround(m.opacity * 255)));
    }
    for (const std::size_t i : order)
        if (view.shows(e.map.stamps[i]))
            drawLetters(s, v, dnd::nameLetters(e.map.stamps[i], e.map.paint.townUnit, e.map.paint.look));
    if (view.shows(dnd::MapLayer::Labels)) drawLabels(s, v);
    for (const std::size_t i : order)
        if (const dnd::MapStamp& m = e.map.stamps[i]; dnd::isNumberList(m) && view.shows(m)) {
            drawOne(s, v, m);
            drawLetters(s, v, dnd::listLetters(m, e.map.stamps, e.map.paint.look));
        }
    if (view.shows(dnd::MapLayer::Border)) drawBorder(s, v);
    dl->PopClipRect();
}

void stampsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyAlt && e.grab == Grab::None &&
        s.stampId != "citycanal") { // the stamp under the mouse becomes the one to place
        letGo(e);
        const int hit = hovered ? stampAt(s, v.x(io.MousePos.x), v.y(io.MousePos.y), 0) : -1;
        if (hit >= 0) {
            const dnd::MapStamp m = e.map.stamps[static_cast<std::size_t>(hit)];
            const auto* kind = dnd::findStamp(m.id);
            ui::ShowTooltip(kind ? kind->name.c_str() : "Your picture");
            if (pressed) {
                s.scatter = false;
                s.stampId = m.id;
                used(m.building() ? dnd::isLight(m.id) ? &dnd::Settings::lightRecent : &dnd::Settings::buildingRecent
                                  : &dnd::Settings::stampRecent,
                     m.id);
                if (!m.own()) {
                    s.stampColors[m.id] = m.color;
                    s.stampVariant = m.variant;
                }
                if (m.building()) {
                    s.tool = dnd::isLight(m.id) ? Tool::Lights : Tool::Buildings;
                    s.lightHand = s.tool == Tool::Lights;
                    s.build = State::Build::Single;
                    s.buildSize = static_cast<float>(m.size / (isCity(s) ? e.map.paint.townUnit : 1));
                    s.buildTurn = static_cast<float>(m.turn * 180 / kPi);
                } else {
                    s.tool = Tool::Stamps;
                    s.stampSize = static_cast<float>(m.size);
                    s.stampTurn = static_cast<float>(m.turn * 180 / kPi);
                    s.stampFlip = m.flip;
                    s.stampLayer = m.layer;
                }
                s.stampOpacity = static_cast<float>(m.opacity);
                s.stampShadow = m.shadow;
                e.chosen.clear();
            }
        }
        return;
    }
    if (s.scatter)
        scatterWithMouse(s, v, hovered, pressed, down);
    else if (!s.stampId.empty()) {
        letGo(e);
        placeWithMouse(s, v, hovered, pressed);
    } else
        selectWithMouse(s, v, hovered, pressed, down);
}

bool stampKeys(State& s) {
    Editor& e = s.ed;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket) || ImGui::IsKeyPressed(ImGuiKey_RightBracket)) {
        const double by = ImGui::IsKeyPressed(ImGuiKey_LeftBracket) ? 1 / 1.1 : 1.1;
        if (s.scatter)
            s.scatterBrush.radius = std::clamp(s.scatterBrush.radius * by, 20.0, 1200.0);
        else if ((s.tool == Tool::Buildings || s.tool == Tool::Lights) && (!s.stampId.empty() || e.chosen.empty()))
            s.buildSize = std::clamp(s.buildSize * static_cast<float>(by), 0.25f, 4.0f);
        else if (!s.stampId.empty() || e.chosen.empty())
            s.stampSize = static_cast<float>(
                std::clamp(static_cast<double>(s.stampSize) * by, dnd::kSmallestStamp, dnd::kLargestStamp));
        else {
            const auto [x, y] = middleOf(e.map.stamps, e.chosen);
            const double midX = x, midY = y;
            forEachChosen(e, [&](dnd::MapStamp& m) { dnd::growStamp(m, by, midX, midY); });
        }
    }
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A)) {
        s.stampId.clear();
        s.scatter = false;
        letGo(e);
        e.chosen.clear();
        for (std::size_t i = 0; i < e.map.stamps.size(); ++i)
            if (takes(s, e.map.stamps[i])) e.chosen.push_back(i);
    }
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C)) copyChosen(s);
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) pasteStamps(s, 40, 40);
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D) && !e.chosen.empty()) {
        copyChosen(s);
        pasteStamps(s, 40, 40);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) deleteChosen(e);
    if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return false;
    if (e.grab == Grab::Move || e.grab == Grab::Size || e.grab == Grab::Turn) { // back to how it was
        e.map.stamps = e.before;
        letGo(e);
    } else if (!s.scatter && !s.stampId.empty())
        s.stampId.clear();
    else if (s.scatter)
        s.scatter = false;
    else if (!e.chosen.empty())
        e.chosen.clear();
    else
        return false;
    return true;
}

} // namespace MyApp::mm

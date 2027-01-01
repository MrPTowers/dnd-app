// The map maker's shortcut bar (#543): what the keys and the mouse do with the tool at hand, under the map.

#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <cmath>
#include <string>
#include <vector>

namespace MyApp::mm {

namespace {
struct Key {
    const char *key, *does;
};

void stampKeysShown(const State& s, std::vector<Key>& out) {
    const bool city = s.tool != Tool::Stamps; // buildings and lights
    if (s.scatter && !city) {
        out.push_back({"Shift", "Take them away"});
        out.push_back({"[  ]", "Brush size"});
        out.push_back({"Esc", "Stop scattering"});
        return;
    }
    const bool placing = !s.stampId.empty(), chosen = !placing && !s.ed.chosen.empty();
    if (s.tool == Tool::Buildings && (placing || chosen)) out.push_back({"R", "Turn it"});
    if (placing || chosen) out.push_back({"[  ]", "Size"});
    if (placing) out.push_back({"Esc", "Let go of it"});
    if (chosen) {
        out.push_back({"Shift+click", "Select more"});
        out.push_back({"Ctrl+D", "Another one"});
        out.push_back({"Del", "Delete"});
        out.push_back({"Esc", "Select none"});
    } else if (!placing)
        out.push_back({"Ctrl+A", "Select all"});
    out.push_back({"Alt+click", "Place one like it"});
}

void lineKeysShown(const State& s, std::vector<Key>& out) {
    const Editor& e = s.ed;
    if (s.addGate) {
        out.push_back({"Esc", "No gate"});
    } else if (s.lineKind >= 0) {
        if (!e.draft.empty()) {
            out.push_back({"Enter", "End it"});
            out.push_back({"Backspace", "Take back a part"});
        }
        if (s.lineKind < dnd::kPathKinds)
            if (const auto kind = static_cast<dnd::PathKind>(s.lineKind);
                kind == dnd::PathKind::River || kind == dnd::PathKind::Canal || dnd::isWay(kind))
                out.push_back({"Alt", "Don't join others"});
        out.push_back({"Esc", e.draft.empty() ? "Stop drawing" : "Start over"});
    } else if (e.line >= 0 || e.region >= 0) {
        if (e.line >= 0) out.push_back({"[  ]", "Width"});
        out.push_back({"Del", "Delete"});
        out.push_back({"Esc", "Select none"});
    }
}

std::vector<Key> keysNow(const State& s) {
    const Editor& e = s.ed;
    std::vector<Key> out;
    if (s.tool == Tool::Terrain || s.tool == Tool::Stamps || s.tool == Tool::Lights ||
        (s.tool == Tool::Buildings && s.build != State::Build::List))
        out.push_back({"F", "Catalog"});
    switch (s.tool) {
    case Tool::Land:
    case Tool::Terrain:
        out.push_back({"Shift", s.tool == Tool::Land ? "Back to sea" : "Erase"});
        out.push_back({"[  ]", "Brush size"});
        out.push_back({"Alt+click", "Pick the terrain there"});
        break;
    case Tool::Outline:
        if (!e.outline.empty()) out.push_back({"Enter", "Close it"});
        out.push_back({"Shift", "Cut a lake"});
        if (!e.outline.empty()) out.push_back({"Esc", "Start over"});
        break;
    case Tool::Paths:
    case Tool::Streets: lineKeysShown(s, out); break;
    case Tool::Buildings:
        if (s.build == State::Build::Single || s.build == State::Build::List) {
            stampKeysShown(s, out);
            break;
        }
        if (!e.draft.empty()) {
            out.push_back({"Enter", "End it"});
            out.push_back({"Backspace", "Take back a part"});
        }
        out.push_back({"R", "Another mix"});
        if (s.build == State::Build::Rows && s.rowLine) out.push_back({"X", "Other side"});
        out.push_back({"[  ]", "Size"});
        out.push_back({"Esc", e.draft.empty() && e.rowPath < 0 ? "Single buildings" : "Start over"});
        break;
    case Tool::Lights:
        if (s.lightHand)
            stampKeysShown(s, out);
        else if (e.line >= 0)
            out.push_back({"Esc", "Select none"});
        break;
    case Tool::Stamps: stampKeysShown(s, out); break;
    case Tool::Labels:
        if (!s.labelStyle.empty())
            out.push_back({"Esc", "Let go of it"});
        else if (e.label >= 0) {
            out.push_back({"[  ]", "Size"});
            out.push_back({"Ctrl+D", "Another one"});
            out.push_back({"Del", "Delete"});
            out.push_back({"Esc", "Select none"});
        }
        break;
    case Tool::Parts:
        if (e.part) out.push_back({"Esc", "No box"});
        break;
    case Tool::Guide:
    case Tool::Settings: break;
    }
    out.push_back({"Wheel", "Zoom"});
    out.push_back({"Right-drag", "Move the map"});
    return out;
}

float capPad() { return Px(6); }
float keyWidth(const Key& k) {
    return ImGui::CalcTextSize(k.key).x + capPad() * 2 + Px(6) + ImGui::CalcTextSize(k.does).x;
}

} // namespace

// Always one row: a second one now and then would move the map under the mouse.
float keyBarHeight() { return ImGui::GetTextLineHeight() + Px(10); }

void drawKeyBar(const State& s, float width) {
    const Palette& p = palette();
    const auto keys = keysNow(s);
    const ImVec2 from = ImGui::GetCursorScreenPos();
    const float gap = Px(18), dots = ImGui::CalcTextSize("...").x;
    float all = -gap;
    for (const Key& k : keys) all += keyWidth(k) + gap;
    const bool cut = all > width;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight(), y = from.y + std::floor((keyBarHeight() - line) / 2);
    float x = from.x;
    for (const Key& k : keys) {
        if (cut && x + keyWidth(k) + gap + dots > from.x + width) {
            dl->AddText(ImVec2(x, y), ImGui::GetColorU32(p.textMuted), "...");
            break;
        }
        const float cap = x + ImGui::CalcTextSize(k.key).x + capPad() * 2;
        const ImVec2 a(x, y - Px(2)), b(cap, y + line + Px(2));
        dl->AddRectFilled(a, b, ImGui::GetColorU32(p.surfaceRaised), Px(ds::kRadiusSm));
        dl->AddRect(a, b, ImGui::GetColorU32(p.borderStrong), Px(ds::kRadiusSm));
        dl->AddText(ImVec2(x + capPad(), y), ImGui::GetColorU32(p.text), k.key);
        dl->AddText(ImVec2(cap + Px(6), y), ImGui::GetColorU32(p.textMuted), k.does);
        x += keyWidth(k) + gap;
    }
    ImGui::Dummy(ImVec2(width, keyBarHeight()));
    if (!cut) return;
    std::string text; // the ones that don't fit too
    for (const Key& k : keys) text += std::string(text.empty() ? "" : "\n") + k.key + ": " + k.does;
    ui::Tooltip(text.c_str());
}

} // namespace MyApp::mm

#include "ui/shortcuts.h"

#include "core/shortcuts.h"
#include "ui/app_state.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace MyApp {

namespace {

std::string g_capturing; // action being rebound ("" = none); shortcuts are off meanwhile

const std::map<std::string, std::string>& overrides() {
    static std::string text = "\x01";
    static std::map<std::string, std::string> parsed;
    if (text != settings().shortcuts) {
        text = settings().shortcuts;
        parsed = dnd::parseShortcutOverrides(text);
    }
    return parsed;
}

ImGuiKey keyNamed(const std::string& name) {
    static std::map<std::string, ImGuiKey> keys;
    if (keys.empty())
        for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k)
            keys[ImGui::GetKeyName(static_cast<ImGuiKey>(k))] = static_cast<ImGuiKey>(k);
    const auto it = keys.find(name);
    return it == keys.end() ? ImGuiKey_None : it->second;
}

bool isModifierOrMouse(int k) {
    return (k >= ImGuiKey_LeftCtrl && k <= ImGuiKey_RightSuper) ||
           (k >= ImGuiKey_GamepadStart && k <= ImGuiKey_GamepadRStickDown) ||
           (k >= ImGuiKey_MouseLeft && k <= ImGuiKey_MouseWheelY) || k == ImGuiKey_ReservedForModCtrl ||
           k == ImGuiKey_ReservedForModShift || k == ImGuiKey_ReservedForModAlt || k == ImGuiKey_ReservedForModSuper;
}

void setOverride(const std::string& id, const std::string& chord) {
    auto o = overrides();
    std::string defaults;
    for (const auto& a : dnd::shortcutActions())
        if (a.id == id) defaults = dnd::chordText(dnd::parseChord(a.defaults));
    if (chord == defaults)
        o.erase(id);
    else
        o[id] = chord;
    settings().shortcuts = dnd::serializeShortcutOverrides(o);
    saveSettings();
}

// While rebinding: the next key pressed (with modifiers) becomes the shortcut.
void capture() {
    const ImGuiIO& io = ImGui::GetIO();
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
        if (isModifierOrMouse(k) || !ImGui::IsKeyPressed(static_cast<ImGuiKey>(k), false)) continue;
        const bool plain = !io.KeyCtrl && !io.KeyShift && !io.KeyAlt;
        if (k == ImGuiKey_Escape && plain) {
            g_capturing.clear();
        } else if ((k == ImGuiKey_Backspace || k == ImGuiKey_Delete) && plain) {
            setOverride(g_capturing, "none");
            g_capturing.clear();
        } else {
            dnd::KeyChord c;
            c.ctrl = io.KeyCtrl;
            c.shift = io.KeyShift;
            c.alt = io.KeyAlt;
            c.key = ImGui::GetKeyName(static_cast<ImGuiKey>(k));
            setOverride(g_capturing, dnd::chordText(c));
            g_capturing.clear();
        }
        return;
    }
}

} // namespace

bool ShortcutPressed(const char* id, ImGuiInputFlags flags) {
    if (!g_capturing.empty()) return false;
    const dnd::KeyChord c = dnd::shortcutFor(id, overrides());
    const ImGuiKey key = c.bound() ? keyNamed(c.key) : ImGuiKey_None;
    if (key == ImGuiKey_None) return false;
    ImGuiKeyChord chord = key;
    if (c.ctrl) chord |= ImGuiMod_Ctrl;
    if (c.shift) chord |= ImGuiMod_Shift;
    if (c.alt) chord |= ImGuiMod_Alt;
    return ImGui::Shortcut(chord, flags);
}

bool ShortcutKeyPressed(const char* id, bool repeat) {
    if (!g_capturing.empty()) return false;
    const dnd::KeyChord c = dnd::shortcutFor(id, overrides());
    const ImGuiKey key = c.bound() ? keyNamed(c.key) : ImGuiKey_None;
    if (key == ImGuiKey_None) return false;
    const ImGuiIO& io = ImGui::GetIO();
    return io.KeyCtrl == c.ctrl && io.KeyShift == c.shift && io.KeyAlt == c.alt && ImGui::IsKeyPressed(key, repeat);
}

std::string ShortcutActionLabel(const std::string& id, const std::string& label) {
    if (id.rfind("page", 0) != 0) return label;
    const std::string name = SidebarPageLabel(std::atoi(id.c_str() + 4));
    return name.empty() ? label : label + " (" + name + ")";
}

std::string ShortcutLabel(const char* id) {
    const dnd::KeyChord c = dnd::shortcutFor(id, overrides());
    return c.bound() ? dnd::chordLabel(c) : "";
}

void DrawShortcutSettings() {
    const Palette& p = palette();
    if (!g_capturing.empty()) capture();
    ImGui::TextColored(p.textMuted, "Click a key to change it: press the new keys, Backspace to clear, Esc to cancel.");
    const auto conflicts = dnd::conflictingShortcuts(overrides());
    std::string group;
    if (!ImGui::BeginTable("##shortcut_settings", 3,
                           ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX))
        return;
    ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Keys", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 11);
    ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
    for (const auto& a : dnd::shortcutActions()) {
        if (a.group != group) {
            group = a.group;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ui::SectionLabel(group.c_str());
        }
        ImGui::PushID(a.id.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(ShortcutActionLabel(a.id, a.label).c_str());
        const bool clash = std::find(conflicts.begin(), conflicts.end(), a.id) != conflicts.end();
        if (clash) {
            ImGui::SameLine();
            ImGui::TextColored(p.warning, ICON_FA_TRIANGLE_EXCLAMATION);
            ui::Tooltip("Another shortcut uses the same keys");
        }
        ImGui::TableNextColumn();
        const bool capturing = g_capturing == a.id;
        const std::string label = capturing ? "Press keys..." : dnd::chordLabel(dnd::shortcutFor(a.id, overrides()));
        if (capturing) ImGui::PushStyleColor(ImGuiCol_Button, p.accent);
        if (ImGui::Button(label.c_str(), ImVec2(-FLT_MIN, 0))) g_capturing = capturing ? "" : a.id;
        if (capturing) ImGui::PopStyleColor();
        ImGui::TableNextColumn();
        if (overrides().count(a.id)) {
            if (ui::SmallIconButton(ICON_FA_ROTATE_LEFT, "##reset"))
                setOverride(a.id, dnd::chordText(dnd::parseChord(a.defaults)));
            ui::Tooltip(("Back to " + dnd::chordLabel(dnd::parseChord(a.defaults))).c_str());
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    ImGui::BeginDisabled(overrides().empty());
    if (ImGui::Button(ICON_FA_ROTATE_LEFT "  Reset all shortcuts")) {
        settings().shortcuts.clear();
        saveSettings();
        g_capturing.clear();
    }
    ImGui::EndDisabled();
}

} // namespace MyApp

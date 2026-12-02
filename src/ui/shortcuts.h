#pragma once

// Rebindable keyboard shortcuts (actions and defaults in core/shortcuts.h, overrides in Settings).

#include <imgui.h>

#include <string>

namespace MyApp {

// The action's chord through ImGui::Shortcut (routing as given).
bool ShortcutPressed(const char* id, ImGuiInputFlags flags = ImGuiInputFlags_RouteGlobal);
// For page keys checked while the page has focus: the key was pressed with exactly the chord's modifiers.
bool ShortcutKeyPressed(const char* id, bool repeat = false);
// The action's name for lists ("Sidebar page 2 (Campaign)").
std::string ShortcutActionLabel(const std::string& id, const std::string& label);
// Name of the n-th sidebar page with a shortcut (1-based), "" if none (application.cpp).
std::string SidebarPageLabel(int n);
// "Ctrl+K", or "" when the action has no key.
std::string ShortcutLabel(const char* id);
// Settings card: every action with its key, click to rebind, reset one or all.
void DrawShortcutSettings();

} // namespace MyApp

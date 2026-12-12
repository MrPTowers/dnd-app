#pragma once

// Shell-level features shared between the application shell and pages:
// command palette, roll history drawer, keyboard shortcut sheet and layout reset.

#include "ui/tools.h"

#include <functional>
#include <string>
#include <vector>

namespace MyApp {

struct Command {
    std::string label;    // "Roll Hard DC"
    std::string shortcut; // "Ctrl+2" (display only)
    std::function<void()> run;
};

void RequestWorkspaceReset();
void OpenCommandPalette();
void OpenShortcutSheet();
bool& HistoryDrawerOpen();

// Drawing, called by the shell once per frame.
// `lookup` finds things for a query (notes, characters, reference entries; #456), shown after the matching commands;
// a prefix ("n:", "c:", "s:", ...) shows only those.
void DrawCommandPalette(const std::vector<Command>& commands,
                        const std::function<std::vector<Command>(const std::string& query)>& lookup = {});
void DrawShortcutSheet();
void DrawHistoryDrawer(ToolContext& ctx, float top, float bottom);

// The table of keyboard shortcuts (used by the sheet and the Settings page).
void DrawShortcutTable();

} // namespace MyApp

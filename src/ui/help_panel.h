#pragma once

// The help pages (#228, core/help.h), in a panel at the right of the page or in their own window.

#include <string>

namespace MyApp {

// "vault" or "encounter#plan-ahead"; "" shows the list of pages.
void OpenHelp(const std::string& link);
// For an app page's ? button and F1: opens its help, or closes the help when that's what it shows.
void ToggleHelpFor(const std::string& appPage);
bool HelpOpen();
void CloseHelp();
// The width the panel takes from the page beside it; 0 while it's closed, in its own window, or over the page (too
// little room).
float HelpPanelWidth(float room);
void DrawHelpPanel(float left, float top, float right, float bottom); // the area beside the sidebar

} // namespace MyApp

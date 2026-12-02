#pragma once

// Update check: looks for a newer release on GitHub once a day, shows an "Update available" item
// in the status bar and a dialog with the changes, and downloads and swaps in the new build.

#include <string>

namespace MyApp {

struct ToolContext;

void AppUpdateTick(ToolContext& ctx);      // once per frame: the daily check, finished jobs, the dialog
void DrawUpdateStatus();                   // status bar item (draws nothing when there's no update)
void DrawUpdateSettings(ToolContext& ctx); // Settings > About: automatic check, "Check now"
std::string TakeRestartProgram();          // the program to start after the app closes ("" = none)

} // namespace MyApp

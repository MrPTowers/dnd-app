#pragma once

#include <string>

namespace MyApp {

struct LaunchOptions {
    bool openAllTools = false;
    bool screenshotMode = false;
    std::string page; // tool to show first, by id (e.g. "encounter")
};

// Called once after ImGui is initialised.
void Configure(const LaunchOptions& options, float dpiScale);

// Draws the whole application for one frame.
void RenderUI();

} // namespace MyApp

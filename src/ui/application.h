#pragma once

#include <string>

namespace MyApp {

struct LaunchOptions {
    bool openAllTools = false;
    bool screenshotMode = false;
    bool demo = false; // fill tools with sample results (for screenshots / demos)
    std::string show;  // overlay to open at start: "history", "palette" or "shortcuts"
    std::string page; // tool to show first, by id (e.g. "encounter")
};

// Called once after ImGui is initialised.
void Configure(const LaunchOptions& options, float dpiScale);

// Fullscreen is owned by main.cpp (it needs the GLFW window); the UI only asks for it.
void RequestFullscreenToggle();
bool ConsumeFullscreenRequest(); // true once per request
void SetFullscreenActive(bool active);
bool IsFullscreen();

// Draws the whole application for one frame.
void RenderUI();

} // namespace MyApp

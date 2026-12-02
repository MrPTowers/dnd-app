#pragma once

#include <functional>
#include <string>

namespace MyApp {

struct LaunchOptions {
    bool openAllTools = false;
    bool screenshotMode = false;
    bool demo = false; // fill tools with sample results (for screenshots / demos)
    std::string show;  // overlay to open at start: "history", "palette" or "shortcuts"
    std::string note;  // vault note to show on the Notes page
    std::string page;  // tool to show first, by id (e.g. "encounter")
};

// True when rendering --screenshot images (background loads are waited for).
bool IsScreenshotMode();

// Called once after ImGui is initialised.
void Configure(const LaunchOptions& options, float dpiScale);

// Fullscreen is owned by main.cpp (it needs the GLFW window); the UI only asks for it.
void RequestFullscreenToggle();
bool ConsumeFullscreenRequest(); // true once per request
void SetFullscreenActive(bool active);
bool IsFullscreen();

// Window operations the shell needs for its app-drawn title bar (provided by main.cpp).
struct WindowControls {
    std::function<void()> minimize;
    std::function<void()> toggleMaximize;
    std::function<void()> close;
    std::function<bool()> isMaximized;
    std::function<void()> beginMove;
    std::function<void(int edge)> beginResize; // ResizeEdge value
    std::function<void(bool)> setCustomFrame;  // switch frames at runtime
};
void SetWindowControls(WindowControls controls);
// True while the app draws its own title bar and border instead of the system frame.
bool CustomFrameActive();
void SetCustomFrameActive(bool active);
void RequestCustomFrame(bool custom); // switches the frame through WindowControls
// Resolves the frame setting (0 auto / 1 app-drawn / 2 system) for this platform.
bool WantsCustomFrame(int frameStyle);

void RequestQuit(); // closes the app as if the window were closed

// Draws the whole application for one frame.
void RenderUI();

} // namespace MyApp

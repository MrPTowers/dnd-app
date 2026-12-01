#pragma once

#include <string>

struct GLFWwindow;

namespace MyApp {

// Sets a procedurally drawn d20-style icon on the window (no image files needed).
void SetAppIcon(GLFWwindow* window);

// Before glfwInit(): prefer X11 when both X11 and Wayland are available. Under WSLg (and
// most desktops) X11 windows get the system's native frame, snapping and window icons,
// while GLFW's Wayland windows draw their own plain decorations and can't host ImGui's
// extra viewports. DND_APP_PLATFORM=wayland|x11 overrides the choice.
void ChoosePlatform();

// True when the running GLFW platform can position windows (needed for ImGui viewports).
bool PlatformSupportsViewports();

// Borderless fullscreen on the monitor the window is on, and back to the previous size.
class Fullscreen {
public:
    void toggle(GLFWwindow* window);
    bool active() const { return active_; }

private:
    bool active_ = false;
    bool wasMaximized_ = false;
    int x_ = 100, y_ = 100, width_ = 1280, height_ = 800;
};

// Writes the current framebuffer to a PNG file. Returns false on failure.
bool SaveFramebufferPng(GLFWwindow* window, const std::string& path);

} // namespace MyApp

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

// ---- App-drawn window frame (used where the system frame is unthemeable, e.g. WSLg) ----

// Edge or corner being resized; values match _NET_WM_MOVERESIZE directions.
enum class ResizeEdge {
    None = -1,
    TopLeft = 0,
    Top = 1,
    TopRight = 2,
    Right = 3,
    BottomRight = 4,
    Bottom = 5,
    BottomLeft = 6,
    Left = 7
};

// Moves/resizes an undecorated window while the left mouse button is held. Prefers handing
// the operation to the window manager (_NET_WM_MOVERESIZE on X11), which gives native
// behaviour such as edge snapping; otherwise moves the window itself every frame.
class WindowDragger {
public:
    void beginMove(GLFWwindow* window);
    void beginResize(GLFWwindow* window, ResizeEdge edge);
    void update(GLFWwindow* window); // call once per frame
    bool active() const { return mode_ != Mode::None; }

private:
    enum class Mode { None, Move, Resize };
    bool trySystem(GLFWwindow* window, int direction);
    void startManual(GLFWwindow* window, Mode mode, ResizeEdge edge);

    Mode mode_ = Mode::None;
    ResizeEdge edge_ = ResizeEdge::None;
    double startCursorX_ = 0, startCursorY_ = 0; // screen coordinates
    int startX_ = 0, startY_ = 0, startW_ = 0, startH_ = 0;
};

// Windows: colours the native title bar, caption text and border from the current theme
// (Windows 11; Windows 10 gets a dark or light title bar). No-op elsewhere.
void ApplyNativeFrameTheme(GLFWwindow* window);

// Writes the app icon as a PNG (one size) or an ICO (16-256 px, PNG-compressed) file.
bool ExportAppIcon(const std::string& path, int size = 256, bool tile = false); // tile: the player page's icon

// Opens a URL or custom URI (e.g. obsidian://open?...) with the system's handler. Under WSL
// the Windows side handles it, so Windows apps like Obsidian open.
bool OpenExternal(const std::string& uri);

// Shows a blocking native message box (MessageBox on Windows, zenity/kdialog elsewhere),
// falling back to stderr. Used for errors that stop the app from starting or running.
void ShowFatalError(const std::string& title, const std::string& message);

// Name of the window system in use ("Win32", "X11", "Wayland", ...), for logs.
std::string WindowSystemName();

// Writes the current framebuffer to a PNG file. Returns false on failure.
bool SaveFramebufferPng(GLFWwindow* window, const std::string& path);
// After a frame is drawn: takes the picture for a problem report when one was asked for (#461).
void CaptureProblemReportPicture(GLFWwindow* window);

} // namespace MyApp

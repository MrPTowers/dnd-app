#include "ui/window_utils.h"

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>

#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <dwmapi.h>
#endif

#include "ui/theme.h"

#include <portable-file-dialogs.h>

#if defined(_WIN32)
#include <shellapi.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <cstdio>

#if defined(__linux__) && defined(DND_HAVE_X11)
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#undef None // Xlib macro; clashes with enum members below
#endif

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace MyApp {

// True when running inside WSL (WSLg draws a plain white frame around X11/Wayland windows).
#if !defined(_WIN32)
static bool RunningUnderWsl(); // only OpenExternal uses it, off Windows
#endif

namespace {
constexpr float kPi = 3.14159265f;

struct Pt {
    float x, y;
};

bool insidePolygon(const std::vector<Pt>& poly, float x, float y) {
    bool inside = false;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        if ((poly[i].y > y) != (poly[j].y > y) &&
            x < (poly[j].x - poly[i].x) * (y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x)
            inside = !inside;
    }
    return inside;
}

float distanceToSegment(Pt p, Pt a, Pt b) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    const float cx = a.x + t * dx - p.x, cy = a.y + t * dy - p.y;
    return std::sqrt(cx * cx + cy * cy);
}

// Gold hexagon (a d20 silhouette) with the inner triangle face outlined. `tile`: smaller, on the player page's
// charcoal, for home-screen icons (inside the safe zone that Android's round masks keep).
std::vector<unsigned char> drawIcon(int size, bool tile = false) {
    std::vector<unsigned char> px(static_cast<std::size_t>(size * size * 4), 0);
    const float c = size / 2.0f, r = size * (tile ? 0.34f : 0.46f);
    std::vector<Pt> hex;
    for (int i = 0; i < 6; ++i) {
        const float a = kPi / 3.0f * i - kPi / 2.0f;
        hex.push_back({c + r * std::cos(a), c + r * std::sin(a)});
    }
    const Pt tri[3] = {{c, c - r * 0.55f}, {c - r * 0.62f, c + r * 0.42f}, {c + r * 0.62f, c + r * 0.42f}};
    const float line = std::max(1.0f, r / 12.88f); // size / 28 for the app icon
    // Edges from the hexagon corners to the triangle corners, like a d20's facets.
    static const int links[][2] = {{0, 0}, {1, 0}, {1, 2}, {2, 2}, {3, 1}, {3, 2}, {4, 1}, {5, 0}, {5, 1}};
    constexpr int kSamples = 4; // 4x4 supersampling for smooth edges
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float r = 0, g = 0, b = 0, coverage = 0;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const Pt p{x + (sx + 0.5f) / kSamples, y + (sy + 0.5f) / kSamples};
                    if (!insidePolygon(hex, p.x, p.y)) continue;
                    float d = 1e9f;
                    for (int i = 0; i < 3; ++i) d = std::min(d, distanceToSegment(p, tri[i], tri[(i + 1) % 3]));
                    for (const auto& l : links) d = std::min(d, distanceToSegment(p, hex[l[0]], tri[l[1]]));
                    const float t = p.y / size; // vertical gold gradient
                    if (d < line) {
                        r += 60, g += 40, b += 24;
                    } else {
                        r += 222 - 50 * t, g += 178 - 60 * t, b += 96 - 40 * t;
                    }
                    coverage += 1;
                }
            }
            unsigned char* o = &px[(static_cast<std::size_t>(y) * size + x) * 4];
            if (tile) { // over the page's background (#101215)
                const float k = kSamples * kSamples - coverage;
                o[0] = static_cast<unsigned char>((r + 16 * k) / (kSamples * kSamples));
                o[1] = static_cast<unsigned char>((g + 18 * k) / (kSamples * kSamples));
                o[2] = static_cast<unsigned char>((b + 21 * k) / (kSamples * kSamples));
                o[3] = 255;
                continue;
            }
            if (coverage == 0) continue;
            o[0] = static_cast<unsigned char>(r / coverage);
            o[1] = static_cast<unsigned char>(g / coverage);
            o[2] = static_cast<unsigned char>(b / coverage);
            o[3] = static_cast<unsigned char>(255.0f * coverage / (kSamples * kSamples));
        }
    }
    return px;
}
} // namespace

#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
#define DND_GLFW_HAS_PLATFORMS 1
#endif

void ChoosePlatform() {
#ifdef DND_GLFW_HAS_PLATFORMS
    const char* requested = std::getenv("DND_APP_PLATFORM");
    if (requested && std::strcmp(requested, "wayland") == 0) {
        if (glfwPlatformSupported(GLFW_PLATFORM_WAYLAND)) glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);
        return;
    }
    if (glfwPlatformSupported(GLFW_PLATFORM_X11) && std::getenv("DISPLAY"))
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#endif
}

bool PlatformSupportsViewports() {
#ifdef DND_GLFW_HAS_PLATFORMS
    return glfwGetPlatform() != GLFW_PLATFORM_WAYLAND;
#else
    return true;
#endif
}

void Fullscreen::toggle(GLFWwindow* window) {
    if (!active_) {
        wasMaximized_ = glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != 0;
        glfwGetWindowPos(window, &x_, &y_);
        glfwGetWindowSize(window, &width_, &height_);
        // Use the monitor that contains the window's centre.
        int count = 0;
        GLFWmonitor** monitors = glfwGetMonitors(&count);
        GLFWmonitor* target = glfwGetPrimaryMonitor();
        const int cx = x_ + width_ / 2, cy = y_ + height_ / 2;
        for (int i = 0; i < count; ++i) {
            int mx = 0, my = 0;
            glfwGetMonitorPos(monitors[i], &mx, &my);
            const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
            if (mode && cx >= mx && cx < mx + mode->width && cy >= my && cy < my + mode->height) target = monitors[i];
        }
        const GLFWvidmode* mode = glfwGetVideoMode(target);
        if (!mode) return;
        // Matching the desktop video mode gives "borderless windowed" fullscreen (no mode switch).
        glfwSetWindowMonitor(window, target, 0, 0, mode->width, mode->height, mode->refreshRate);
        active_ = true;
    } else {
        glfwSetWindowMonitor(window, nullptr, x_, y_, width_, height_, 0);
        if (wasMaximized_) glfwMaximizeWindow(window);
        active_ = false;
    }
}

#if !defined(_WIN32)
bool RunningUnderWsl() {
#if defined(__linux__)
    static const bool wsl = [] {
        if (std::getenv("WSL_DISTRO_NAME") || std::getenv("WSL_INTEROP")) return true;
        std::ifstream version("/proc/sys/kernel/osrelease");
        std::string text;
        std::getline(version, text);
        return text.find("microsoft") != std::string::npos || text.find("Microsoft") != std::string::npos;
    }();
    return wsl;
#else
    return false;
#endif
}
#endif

namespace {
void screenCursor(GLFWwindow* window, double& x, double& y) {
    int wx = 0, wy = 0;
    glfwGetWindowPos(window, &wx, &wy);
    glfwGetCursorPos(window, &x, &y);
    x += wx;
    y += wy;
}
} // namespace

bool WindowDragger::trySystem(GLFWwindow* window, int direction) {
#if defined(__linux__) && defined(DND_HAVE_X11) && defined(DND_GLFW_HAS_PLATFORMS)
    if (glfwGetPlatform() != GLFW_PLATFORM_X11) return false;
    Display* display = glfwGetX11Display();
    const Window xwindow = glfwGetX11Window(window);
    if (!display || !xwindow) return false;
    const Window root = DefaultRootWindow(display);

    // Only use it if the window manager advertises _NET_WM_MOVERESIZE.
    const Atom moveResize = XInternAtom(display, "_NET_WM_MOVERESIZE", False);
    const Atom supported = XInternAtom(display, "_NET_SUPPORTED", False);
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, remaining = 0;
    unsigned char* data = nullptr;
    bool advertised = false;
    if (XGetWindowProperty(display, root, supported, 0, 4096, False, XA_ATOM, &type, &format, &count, &remaining,
                           &data) == Success &&
        data) {
        const Atom* atoms = reinterpret_cast<const Atom*>(data);
        for (unsigned long i = 0; i < count; ++i) advertised |= atoms[i] == moveResize;
        XFree(data);
    }
    if (!advertised) return false;

    double cx = 0, cy = 0;
    screenCursor(window, cx, cy);
    XUngrabPointer(display, CurrentTime);
    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.window = xwindow;
    event.xclient.message_type = moveResize;
    event.xclient.format = 32;
    event.xclient.data.l[0] = static_cast<long>(cx);
    event.xclient.data.l[1] = static_cast<long>(cy);
    event.xclient.data.l[2] = direction; // 8 = move, 0..7 = resize edges
    event.xclient.data.l[3] = Button1;
    event.xclient.data.l[4] = 1; // source: normal application
    XSendEvent(display, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &event);
    XFlush(display);
    return true;
#else
    (void)window;
    (void)direction;
    return false;
#endif
}

void WindowDragger::startManual(GLFWwindow* window, Mode mode, ResizeEdge edge) {
    mode_ = mode;
    edge_ = edge;
    screenCursor(window, startCursorX_, startCursorY_);
    glfwGetWindowPos(window, &startX_, &startY_);
    glfwGetWindowSize(window, &startW_, &startH_);
}

void WindowDragger::beginMove(GLFWwindow* window) {
    if (glfwGetWindowAttrib(window, GLFW_MAXIMIZED)) {
        // Dragging a maximized window restores it under the cursor, like native frames do.
        double cx = 0, cy = 0;
        screenCursor(window, cx, cy);
        int w = 0, mx = 0;
        glfwGetWindowSize(window, &w, nullptr);
        glfwGetWindowPos(window, &mx, nullptr);
        const double fraction = w > 0 ? (cx - mx) / w : 0.5;
        glfwRestoreWindow(window);
        int rw = 0;
        glfwGetWindowSize(window, &rw, nullptr);
        int wx = 0, wy = 0;
        glfwGetWindowPos(window, &wx, &wy);
        glfwSetWindowPos(window, static_cast<int>(cx - rw * std::clamp(fraction, 0.1, 0.9)), wy);
    }
    if (!trySystem(window, 8)) startManual(window, Mode::Move, ResizeEdge::None);
}

void WindowDragger::beginResize(GLFWwindow* window, ResizeEdge edge) {
    if (edge == ResizeEdge::None || glfwGetWindowAttrib(window, GLFW_MAXIMIZED)) return;
    if (!trySystem(window, static_cast<int>(edge))) startManual(window, Mode::Resize, edge);
}

void WindowDragger::update(GLFWwindow* window) {
    if (mode_ == Mode::None) return;
    if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) != GLFW_PRESS) {
        mode_ = Mode::None;
        return;
    }
    double cx = 0, cy = 0;
    screenCursor(window, cx, cy);
    const int dx = static_cast<int>(cx - startCursorX_), dy = static_cast<int>(cy - startCursorY_);
    if (mode_ == Mode::Move) {
        glfwSetWindowPos(window, startX_ + dx, startY_ + dy);
        return;
    }
    int x = startX_, y = startY_, w = startW_, h = startH_;
    const int e = static_cast<int>(edge_);
    const bool left = e == 0 || e == 6 || e == 7, right = e == 2 || e == 3 || e == 4;
    const bool top = e == 0 || e == 1 || e == 2, bottom = e == 4 || e == 5 || e == 6;
    if (right) w = startW_ + dx;
    if (bottom) h = startH_ + dy;
    if (left) {
        w = startW_ - dx;
        x = startX_ + dx;
    }
    if (top) {
        h = startH_ - dy;
        y = startY_ + dy;
    }
    w = std::max(w, 800);
    h = std::max(h, 500);
    if (left) x = startX_ + startW_ - w;
    if (top) y = startY_ + startH_ - h;
    glfwSetWindowMonitor(window, nullptr, x, y, w, h, 0);
}

void ApplyNativeFrameTheme(GLFWwindow* window) {
#if defined(_WIN32)
    HWND hwnd = glfwGetWin32Window(window);
    if (!hwnd) return;
    // Attribute ids (not all MinGW headers define the Windows 11 ones).
    constexpr DWORD kUseImmersiveDarkMode = 20, kBorderColor = 34, kCaptionColor = 35, kTextColor = 36;
    const Palette& p = palette();
    auto colorRef = [](const ImVec4& c) {
        auto byte = [](float v) { return static_cast<DWORD>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
        return static_cast<COLORREF>(byte(c.x) | (byte(c.y) << 8) | (byte(c.z) << 16));
    };
    const float luminance = 0.299f * p.background.x + 0.587f * p.background.y + 0.114f * p.background.z;
    const BOOL dark = luminance < 0.5f ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, kUseImmersiveDarkMode, &dark, sizeof(dark));
    const COLORREF caption = colorRef(p.background), text = colorRef(p.textMuted), border = colorRef(p.border);
    DwmSetWindowAttribute(hwnd, kCaptionColor, &caption, sizeof(caption)); // ignored before Windows 11
    DwmSetWindowAttribute(hwnd, kTextColor, &text, sizeof(text));
    DwmSetWindowAttribute(hwnd, kBorderColor, &border, sizeof(border));
#else
    (void)window;
#endif
}

bool OpenExternal(const std::string& uri) {
#if defined(_WIN32)
    const int length = MultiByteToWideChar(CP_UTF8, 0, uri.c_str(), -1, nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, uri.c_str(), -1, wide.data(), length);
    return reinterpret_cast<std::intptr_t>(
               ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
#else
    // No shell involved: the URI is passed as a single argument.
    const char* program = RunningUnderWsl() ? "explorer.exe" : "xdg-open";
    // Double fork so the launcher is reaped right away and never lingers as a zombie.
    const pid_t pid = fork();
    if (pid == 0) {
        if (fork() == 0) {
            execlp(program, program, uri.c_str(), static_cast<char*>(nullptr));
            _exit(127);
        }
        _exit(0);
    }
    if (pid < 0) return false;
    int status = 0;
    waitpid(pid, &status, 0);
    return true;
#endif
}

bool ExportAppIcon(const std::string& path, int size, bool tile) {
    const bool ico = path.size() > 4 && path.compare(path.size() - 4, 4, ".ico") == 0;
    if (!ico) {
        const auto pixels = drawIcon(size, tile);
        return stbi_write_png(path.c_str(), size, size, 4, pixels.data(), size * 4) != 0;
    }
    // ICO with PNG-compressed entries (supported since Windows Vista).
    const int sizes[] = {16, 24, 32, 48, 64, 128, 256};
    std::vector<std::vector<unsigned char>> pngs;
    for (int s : sizes) {
        const auto pixels = drawIcon(s);
        int length = 0;
        unsigned char* png = stbi_write_png_to_mem(pixels.data(), s * 4, s, s, 4, &length);
        if (!png) return false;
        pngs.emplace_back(png, png + length);
        STBIW_FREE(png);
    }
    std::FILE* out = std::fopen(path.c_str(), "wb");
    if (!out) return false;
    auto u16 = [&](unsigned v) {
        std::fputc(static_cast<int>(v & 0xFF), out), std::fputc(static_cast<int>((v >> 8) & 0xFF), out);
    };
    auto u32 = [&](unsigned v) { u16(v & 0xFFFF), u16(v >> 16); };
    const unsigned count = static_cast<unsigned>(std::size(sizes));
    u16(0), u16(1), u16(count); // header: reserved, type = icon, image count
    unsigned offset = 6 + 16 * count;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned dim = static_cast<unsigned>(sizes[i]) >= 256 ? 0 : static_cast<unsigned>(sizes[i]);
        std::fputc(static_cast<int>(dim), out), std::fputc(static_cast<int>(dim), out); // width, height (0 = 256)
        std::fputc(0, out), std::fputc(0, out);                                         // palette, reserved
        u16(1), u16(32);                                                                // planes, bits per pixel
        u32(static_cast<unsigned>(pngs[i].size())), u32(offset);
        offset += static_cast<unsigned>(pngs[i].size());
    }
    for (const auto& png : pngs) std::fwrite(png.data(), 1, png.size(), out);
    return std::fclose(out) == 0;
}

void ShowFatalError(const std::string& title, const std::string& message) {
    std::fprintf(stderr, "%s: %s\n", title.c_str(), message.c_str());
    if (pfd::settings::available()) pfd::message(title, message, pfd::choice::ok, pfd::icon::error).result();
}

std::string WindowSystemName() {
#if defined(_WIN32)
    return "Win32";
#elif defined(DND_GLFW_HAS_PLATFORMS)
    switch (glfwGetPlatform()) {
    case GLFW_PLATFORM_X11: return "X11";
    case GLFW_PLATFORM_WAYLAND: return "Wayland";
    case GLFW_PLATFORM_COCOA: return "Cocoa";
    default: return "unknown";
    }
#else
    return "unknown";
#endif
}

void SetAppIcon(GLFWwindow* window) {
#ifdef DND_GLFW_HAS_PLATFORMS
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) return; // Wayland doesn't support window icons
#endif
    std::vector<unsigned char> icon32 = drawIcon(32), icon64 = drawIcon(64);
    GLFWimage images[2] = {{32, 32, icon32.data()}, {64, 64, icon64.data()}};
    glfwSetWindowIcon(window, 2, images);
}

bool SaveFramebufferPng(GLFWwindow* window, const std::string& path) {
    int w = 0, h = 0;
    glfwGetFramebufferSize(window, &w, &h);
    if (w <= 0 || h <= 0) return false;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(w * h * 4));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    stbi_flip_vertically_on_write(1);
    return stbi_write_png(path.c_str(), w, h, 4, pixels.data(), w * 4) != 0;
}

} // namespace MyApp

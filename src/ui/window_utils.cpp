#include "ui/window_utils.h"

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace MyApp {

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

// Gold hexagon (a d20 silhouette) with the inner triangle face outlined.
std::vector<unsigned char> drawIcon(int size) {
    std::vector<unsigned char> px(static_cast<std::size_t>(size * size * 4), 0);
    const float c = size / 2.0f, r = size * 0.46f;
    std::vector<Pt> hex;
    for (int i = 0; i < 6; ++i) {
        const float a = kPi / 3.0f * i - kPi / 2.0f;
        hex.push_back({c + r * std::cos(a), c + r * std::sin(a)});
    }
    const Pt tri[3] = {{c, c - r * 0.55f}, {c - r * 0.62f, c + r * 0.42f}, {c + r * 0.62f, c + r * 0.42f}};
    const float line = size / 28.0f;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const Pt p{x + 0.5f, y + 0.5f};
            if (!insidePolygon(hex, p.x, p.y)) continue;
            unsigned char* o = &px[static_cast<std::size_t>((y * size + x) * 4)];
            // Vertical gradient gold.
            const float t = static_cast<float>(y) / size;
            o[0] = static_cast<unsigned char>(222 - 50 * t);
            o[1] = static_cast<unsigned char>(178 - 60 * t);
            o[2] = static_cast<unsigned char>(96 - 40 * t);
            o[3] = 255;
            float d = 1e9f;
            for (int i = 0; i < 3; ++i) d = std::min(d, distanceToSegment(p, tri[i], tri[(i + 1) % 3]));
            // Edges from the hexagon corners to the triangle corners, like a d20's facets.
            static const int links[][2] = {{0, 0}, {1, 0}, {1, 2}, {2, 2}, {3, 1}, {3, 2}, {4, 1}, {5, 0}, {5, 1}};
            for (const auto& l : links) d = std::min(d, distanceToSegment(p, hex[l[0]], tri[l[1]]));
            if (d < line) {
                o[0] = 60;
                o[1] = 40;
                o[2] = 24;
            }
        }
    }
    return px;
}
} // namespace

void SetAppIcon(GLFWwindow* window) {
#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) return; // Wayland doesn't support window icons
#endif
    std::vector<unsigned char> small = drawIcon(32), large = drawIcon(64);
    GLFWimage images[2] = {{32, 32, small.data()}, {64, 64, large.data()}};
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

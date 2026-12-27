#include "core/map_weather.h"

#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>
#include <future>
#include <thread>

namespace dnd {

namespace {

// A small copy of one channel of the light, spread out over `reach` pixels of the picture.
struct Glow {
    int w = 0, h = 0, cell = 1;
    std::vector<float> at;
    Glow(const std::vector<std::uint8_t>& light, std::size_t channel, int width, int height, double reach) {
        cell = std::max(1, static_cast<int>(reach / 8));
        w = width / cell + 2, h = height / cell + 2;
        at.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0.0f);
        const float share = 1.0f / (255.0f * static_cast<float>(cell * cell));
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                at[index(x / cell, y / cell)] +=
                    share * static_cast<float>(light[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                                      static_cast<std::size_t>(x)) *
                                                         4 +
                                                     channel]);
        const int r = std::max(1, static_cast<int>(std::lround(reach / cell / 2)));
        for (int pass = 0; pass < 3; ++pass) blur(r);
    }
    float of(int x, int y) const {
        const float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(cell) - 0.5f,
                    fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(cell) - 0.5f;
        const int ix = std::clamp(static_cast<int>(fx), 0, w - 2), iy = std::clamp(static_cast<int>(fy), 0, h - 2);
        const float tx = std::clamp(fx - static_cast<float>(ix), 0.0f, 1.0f),
                    ty = std::clamp(fy - static_cast<float>(iy), 0.0f, 1.0f);
        return (at[index(ix, iy)] * (1 - tx) + at[index(ix + 1, iy)] * tx) * (1 - ty) +
               (at[index(ix, iy + 1)] * (1 - tx) + at[index(ix + 1, iy + 1)] * tx) * ty;
    }

private:
    std::size_t index(int x, int y) const {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
    }
    void blur(int r) {
        std::vector<float> line;
        const float share = 1 / static_cast<float>(2 * r + 1);
        const auto run = [&](int count, const auto& of) {
            line.resize(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i) line[static_cast<std::size_t>(i)] = of(i);
            float sum = 0;
            for (int i = -r; i <= r; ++i)
                if (i >= 0 && i < count) sum += line[static_cast<std::size_t>(i)];
            for (int i = 0; i < count; ++i) {
                of(i) = sum * share;
                if (i - r >= 0) sum -= line[static_cast<std::size_t>(i - r)];
                if (const int next = i + r + 1; next < count) sum += line[static_cast<std::size_t>(next)];
            }
        };
        for (int y = 0; y < h; ++y) run(w, [&](int i) -> float& { return at[index(i, y)]; });
        for (int x = 0; x < w; ++x) run(h, [&](int i) -> float& { return at[index(x, i)]; });
    }
};

// Thin slanting strokes, thinner at both ends.
float fallingRain(float x, float y, double unit) {
    const auto size = static_cast<float>(std::max(1.0, unit / 3));
    const float u = (x + y * 0.22f) / (5 * size), column = std::floor(u);
    const float shift = paint::unitOf(paint::hashOf(701, static_cast<int>(column), 0)), v = y / (74 * size) + shift * 9,
                row = std::floor(v);
    const std::uint32_t h = paint::hashOf(702, static_cast<int>(column), static_cast<int>(row));
    if (paint::unitOf(h) > 0.34f) return 0;
    const float along = (v - row) / (0.22f + 0.2f * paint::unitOf(h >> 9)),
                across = std::abs(u - column - 0.5f) * 5 * size;
    if (along >= 1) return 0;
    return std::clamp(1.0f - across, 0.0f, 1.0f) * 4 * along * (1 - along);
}

} // namespace

void weatherOver(std::vector<std::uint8_t>& rgba, const std::vector<std::uint8_t>& shining,
                 const std::vector<std::uint8_t>& falling, int width, int height, double unit, Weather weather,
                 bool night, bool parchment, bool above) {
    const bool rain = weather == Weather::Rain, snow = weather == Weather::Winter;
    if (!rain && !night) return;
    const bool lights = night && shining.size() == rgba.size() && falling.size() == rgba.size();
    std::vector<Glow> near, far, spill; // for each color
    if (lights) {
        const auto spread = [&](const std::vector<std::uint8_t>& light, double reach) {
            return std::async(std::launch::async, [&light, reach, width, height] {
                std::vector<Glow> out;
                for (std::size_t k = 0; k < 3; ++k) out.emplace_back(light, k, width, height, reach);
                return out;
            });
        };
        auto a = spread(shining, unit * 9), b = spread(shining, unit * 26), c = spread(falling, unit * 3);
        near = a.get(), far = b.get(), spill = c.get();
    }
    const auto rows = [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < width; ++x) {
                const std::size_t i =
                    (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4;
                float c[3] = {static_cast<float>(rgba[i]) / 255, static_cast<float>(rgba[i + 1]) / 255,
                              static_cast<float>(rgba[i + 2]) / 255};
                if (rain) { // a gray light, and everything darker for being wet
                    const float g = c[0] * 0.3f + c[1] * 0.59f + c[2] * 0.11f;
                    constexpr float kPainted[3] = {0.74f, 0.80f, 0.86f}, kPaper[3] = {0.80f, 0.84f, 0.88f};
                    for (int k = 0; k < 3; ++k)
                        c[k] = (c[k] + (g - c[k]) * (parchment ? 0.22f : 0.34f)) * (parchment ? kPaper : kPainted)[k];
                }
                if (night) {
                    const float g = c[0] * 0.3f + c[1] * 0.59f + c[2] * 0.11f;
                    constexpr float kMoon[3] = {0.31f, 0.40f, 0.58f}, kPaperMoon[3] = {0.34f, 0.41f, 0.55f},
                                    kSnowy[3] = {1.0f, 0.92f, 0.80f};
                    float falls[3] = {}, shine[3] = {}, most = 0;
                    for (std::size_t k = 0; lights && k < 3; ++k) {
                        shine[k] = static_cast<float>(shining[i + k]) / 255;
                        most = std::max(most, shine[k]);
                        // The running sums of the blur can end a hair below nothing.
                        falls[k] =
                            std::max(0.0f, near[k].of(x, y) * 9.0f + far[k].of(x, y) * 44.0f + spill[k].of(x, y));
                    }
                    // What it falls on gets its color, and never more light than by day.
                    const float all = std::max({falls[0], falls[1], falls[2], 1e-4f}),
                                strong = 1 - std::exp(-all * (rain ? 1.35f : 1.1f));
                    for (std::size_t k = 0; k < 3; ++k) {
                        const float gray = c[k] + (g - c[k]) * 0.45f, tint = falls[k] / all;
                        float out = gray * (parchment ? kPaperMoon : kMoon)[k] *
                                    (snow   ? kSnowy[k]
                                     : rain ? 1.12f
                                            : 1.0f);
                        out += c[k] * (0.2f + 0.8f * tint) * strong * 1.05f;
                        // The thing itself: its color, nearly white where it's brightest.
                        if (most > 0) {
                            const float own = shine[k] / most, bright = own + (1 - own) * 0.2f * most;
                            out += (bright - out) * most;
                        }
                        c[k] = out;
                    }
                }
                if (rain && !above) {
                    const float a =
                        fallingRain(static_cast<float>(x), static_cast<float>(y), unit) * (night ? 0.13f : 0.26f);
                    constexpr float kDrop[3] = {0.86f, 0.91f, 0.95f}, kPenned[3] = {0.30f, 0.33f, 0.36f};
                    for (int k = 0; k < 3; ++k) c[k] += ((parchment && !night ? kPenned : kDrop)[k] - c[k]) * a;
                }
                for (std::size_t k = 0; k < 3; ++k)
                    rgba[i + k] = static_cast<std::uint8_t>(std::clamp(c[k] * 255 + 0.5f, 0.0f, 255.0f));
            }
    };
    const int bands = std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, std::max(1, height / 64));
    std::vector<std::thread> workers;
    for (int i = 1; i < bands; ++i) workers.emplace_back(rows, height * i / bands, height * (i + 1) / bands);
    rows(0, height / bands);
    for (auto& w : workers) w.join();
}

} // namespace dnd

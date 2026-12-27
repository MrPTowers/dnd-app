#include "core/map_furniture.h"

#include <cmath>
#include <functional>
#include <map>

namespace dnd {

namespace {

const std::vector<FurnitureKind> kKinds = {
    // Rooms and halls.
    {"table", "Table", 2, 1, true, false, false},
    {"roundtable", "Round table", 2, 2, true, false, false},
    {"chair", "Chair", 1, 1, false, false, true},
    {"stool", "Stool", 1, 1, false, false, false},
    {"bench", "Bench", 2, 1, true, false, false},
    {"desk", "Desk", 2, 1, true, false, false},
    {"bookshelf", "Bookshelf", 2, 1, true, true, false},
    {"bookpile", "Pile of books", 1, 1, false, false, true},
    {"lectern", "Lectern", 1, 1, true, false, false},
    {"wardrobe", "Wardrobe", 2, 1, true, true, false},
    {"bed", "Bed", 1, 2, true, false, false},
    {"doublebed", "Double bed", 2, 2, true, false, false},
    {"bunk", "Bunk", 1, 2, true, false, false},
    {"bedroll", "Bedroll", 1, 2, false, false, false},
    {"hammock", "Hammock", 1, 2, false, false, false},
    {"rug", "Rug", 2, 3, false, false, false},
    {"carpet", "Carpet", 1, 3, false, false, false},
    {"dais", "Dais", 3, 2, false, false, false},
    {"chest", "Chest", 1, 1, true, false, false},
    {"throne", "Throne", 1, 1, true, false, false},
    {"candelabra", "Candelabra", 1, 1, false, false, false},
    {"stairs", "Stairs", 1, 2, false, false, false},
    // Kitchens, stores, cellars.
    {"oven", "Oven", 2, 1, true, true, false},
    {"cauldron", "Cauldron", 1, 1, true, false, false},
    {"shelf", "Shelves", 2, 1, true, true, false},
    {"keg", "Keg", 1, 1, true, false, false},
    {"sacks", "Sacks", 1, 1, false, false, true},
    {"workbench", "Workbench", 2, 1, true, false, false},
    {"anvil", "Anvil", 1, 1, true, false, false},
    {"forge", "Forge", 2, 1, true, true, false},
    {"bathtub", "Bathtub", 2, 1, true, false, false},
    {"trough", "Trough", 2, 1, true, false, false},
    {"hay", "Hay", 1, 1, false, false, true},
    // Guards, prisons, armories.
    {"weaponrack", "Weapon rack", 2, 1, true, false, false},
    {"armorstand", "Armor stand", 1, 1, true, false, false},
    {"bars", "Cell bars", 1, 1, true, false, false},
    {"shackles", "Shackles", 1, 1, false, false, false},
    {"torturerack", "Torture rack", 2, 1, true, false, false},
    {"cage", "Cage", 1, 1, true, false, false},
    {"target", "Practice target", 1, 1, true, false, false},
    // Temples and crypts.
    {"pew", "Pew", 3, 1, true, false, false},
    {"coffin", "Coffin", 1, 2, true, false, false},
    {"ritualcircle", "Ritual circle", 3, 3, false, false, false},
    {"bonepile", "Bones", 1, 1, false, false, true},
    {"font", "Font", 1, 1, true, false, false},
    // Caves and the wild.
    {"mushrooms", "Mushrooms", 1, 1, false, false, true},
    {"nest", "Nest", 2, 2, false, false, true},
    {"stalagmite", "Stalagmite", 1, 1, true, true, false},
    {"crystals", "Crystals", 1, 1, true, false, true},
    {"webs", "Webs", 1, 1, false, false, true},
    {"puddle", "Puddle", 1, 1, false, false, true},
    {"logs", "Logs", 2, 1, true, false, false},
    {"stump", "Stump", 1, 1, true, false, false},
    // Ships, mines, docks.
    {"cannon", "Cannon", 1, 2, true, false, false},
    {"cargo", "Cargo", 2, 2, true, true, false},
    {"minecart", "Mine cart", 1, 1, true, false, false},
    {"ropecoil", "Coil of rope", 1, 1, false, false, true},
    {"helm", "Ship's wheel", 2, 1, true, false, false},
    {"rowboat", "Rowing boat", 2, 4, false, false, false},
};

constexpr std::uint32_t kPen = 0x1c1712, kPaper = 0xf2e8d0;
constexpr std::uint32_t kWood = 0x8a5f35, kDarkWood = 0x5e4128, kStone = 0xa29c92, kIron = 0x4a4a50, kCloth = 0x8a4b3a,
                        kStraw = 0xc9a94e, kBone = 0xe6dcc3, kGold = 0xd4a73a, kPage = 0xe8dfc8;

double noise(std::uint32_t seed, int a, int b) {
    std::uint32_t h =
        seed * 0x9E3779B1u ^ static_cast<std::uint32_t>(a) * 0x85EBCA77u ^ static_cast<std::uint32_t>(b) * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return (h & 0xffffff) / 16777216.0;
}

// Draws in the piece's own frame: (u, v) from its unrotated top-left, in pixels; turned into the picture's.
struct Painter {
    Canvas& c;
    double x, y, W, H; // the box on the picture
    double lw, lh;     // the piece's own size (unrotated)
    int rot;
    bool ink;
    double pen; // the line width

    std::pair<double, double> at(double u, double v) const {
        switch (rot & 3) {
        case 1: return {x + (lh - v), y + u};
        case 2: return {x + (lw - u), y + (lh - v)};
        case 3: return {x + v, y + (lw - u)};
        default: return {x + u, y + v};
        }
    }
    void rect(double u0, double v0, double u1, double v1, std::uint32_t col, double a = 1) const {
        const auto [ax, ay] = at(u0, v0);
        const auto [bx, by] = at(u1, v1);
        c.rect(std::min(ax, bx), std::min(ay, by), std::max(ax, bx), std::max(ay, by), col, a);
    }
    void frame(double u0, double v0, double u1, double v1, double t, std::uint32_t col) const {
        rect(u0, v0, u1, v0 + t, col);
        rect(u0, v1 - t, u1, v1, col);
        rect(u0, v0, u0 + t, v1, col);
        rect(u1 - t, v0, u1, v1, col);
    }
    void disc(double u, double v, double r, std::uint32_t col, double a = 1, double width = 0) const {
        const auto [px, py] = at(u, v);
        c.disc(px, py, r, col, a, width);
    }
    void line(double u0, double v0, double u1, double v1, double width, std::uint32_t col, double a = 1) const {
        const double len = std::hypot(u1 - u0, v1 - v0);
        const int steps = std::max(1, static_cast<int>(len / std::max(0.5, width * 0.4)));
        for (int i = 0; i <= steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            disc(u0 + (u1 - u0) * t, v0 + (v1 - v0) * t, width / 2, col, a);
        }
    }
    // A solid piece: ink is paper with an outline; painted is the color with a dark rim and a lit top edge.
    void body(double u0, double v0, double u1, double v1, std::uint32_t col) const {
        if (ink) {
            rect(u0, v0, u1, v1, kPaper);
            frame(u0, v0, u1, v1, pen, kPen);
        } else {
            rect(u0, v0, u1, v1, shade(col, 0.62));
            rect(u0 + pen, v0 + pen, u1 - pen, v1 - pen, col);
            rect(u0 + pen, v0 + pen, u1 - pen, v0 + pen * 2, shade(col, 1.25), 0.6);
        }
    }
    void round(double u, double v, double r, std::uint32_t col) const {
        if (ink) {
            disc(u, v, r, kPaper);
            disc(u, v, r, kPen, 1, pen);
        } else {
            disc(u, v, r, shade(col, 0.62));
            disc(u - r * 0.08, v - r * 0.08, r * 0.82, col);
        }
    }
    // Lines across a piece: planks (along u) every `gap` pixels.
    void planks(double u0, double v0, double u1, double v1, double gap, std::uint32_t col) const {
        for (double v = v0 + gap; v < v1 - gap * 0.4; v += gap)
            rect(u0 + pen, v, u1 - pen, v + std::max(1.0, pen * 0.45), ink ? kPen : shade(col, 0.72), ink ? 0.55 : 1);
    }
    std::uint32_t detail(std::uint32_t col) const { return ink ? kPen : col; }
};

using Draw = std::function<void(const Painter&, std::uint32_t seed)>;

const std::map<std::string, Draw>& drawings() {
    static const std::map<std::string, Draw> d = {
        {"table",
         [](const Painter& p, std::uint32_t) {
             const double m = p.lh * 0.12;
             p.body(m, m, p.lw - m, p.lh - m, kWood);
             p.planks(m, m, p.lw - m, p.lh - m, (p.lh - 2 * m) / 3, kWood);
         }},
        {"roundtable",
         [](const Painter& p, std::uint32_t) {
             const double r = p.lw * 0.3;
             p.round(p.lw / 2, p.lh / 2, r, kWood);
             for (int k = 0; k < 6; ++k) { // stools round it
                 const double a = k * 1.0472;
                 p.round(p.lw / 2 + std::cos(a) * r * 1.3, p.lh / 2 + std::sin(a) * r * 1.3, r * 0.2, kDarkWood);
             }
         }},
        {"chair",
         [](const Painter& p, std::uint32_t) {
             const double m = p.lw * 0.22;
             p.body(m, m * 1.4, p.lw - m, p.lh - m, kWood);
             p.rect(m, m, p.lw - m, m * 1.6, p.detail(kDarkWood)); // its back
         }},
        {"stool", [](const Painter& p, std::uint32_t) { p.round(p.lw / 2, p.lh / 2, p.lw * 0.22, kWood); }},
        {"bench",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.04, p.lh * 0.3, p.lw * 0.96, p.lh * 0.7, kWood);
             p.planks(p.lw * 0.04, p.lh * 0.3, p.lw * 0.96, p.lh * 0.7, p.lh * 0.2, kWood);
         }},
        {"desk",
         [](const Painter& p, std::uint32_t seed) {
             const double m = p.lh * 0.12;
             p.body(m, m, p.lw - m, p.lh * 0.75, kDarkWood);
             p.rect(p.lw * 0.2, p.lh * 0.22, p.lw * 0.42, p.lh * 0.5, kPage); // papers
             p.frame(p.lw * 0.2, p.lh * 0.22, p.lw * 0.42, p.lh * 0.5, std::max(1.0, p.pen * 0.5), p.detail(0x9a8a70));
             p.disc(p.lw * (0.62 + 0.1 * noise(seed, 1, 1)), p.lh * 0.38, p.lh * 0.08, p.detail(0x202020)); // ink
             p.round(p.lw / 2, p.lh * 0.88, p.lh * 0.13, kWood);                                            // chair
         }},
        {"bookshelf",
         [](const Painter& p, std::uint32_t seed) {
             const double d = p.lh * 0.45;
             p.body(0, 0, p.lw, d, kDarkWood);
             static const std::uint32_t kSpines[] = {0x7a2e2a, 0x2e4a6a, 0x3f5e2f, 0x8a6a2a, 0x5a3a5a};
             double u = p.pen * 1.5;
             int k = 0;
             while (u < p.lw - p.pen * 2) { // spines of every width and color
                 const double wdt = p.lw * (0.035 + 0.03 * noise(seed, k, 3));
                 const double top = d * (0.15 + 0.2 * noise(seed, k, 5));
                 p.rect(u, top, std::min(u + wdt, p.lw - p.pen * 1.5), d - p.pen,
                        p.ink ? kPen : kSpines[static_cast<int>(noise(seed, k, 7) * 5) % 5], p.ink ? 0.35 : 1);
                 u += wdt + p.pen * 0.4;
                 ++k;
             }
         }},
        {"bookpile",
         [](const Painter& p, std::uint32_t seed) {
             for (int k = 0; k < 4; ++k) {
                 const double u = p.lw * (0.2 + 0.45 * noise(seed, k, 1)), v = p.lh * (0.2 + 0.45 * noise(seed, k, 2));
                 p.body(u, v, u + p.lw * 0.3, v + p.lh * 0.2, k % 2 ? 0x2e4a6a : 0x7a2e2a);
             }
         }},
        {"lectern",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.2, p.lh * 0.25, p.lw * 0.8, p.lh * 0.75, kDarkWood);
             p.rect(p.lw * 0.27, p.lh * 0.32, p.lw * 0.73, p.lh * 0.6, kPage);
             p.rect(p.lw * 0.495, p.lh * 0.32, p.lw * 0.505 + p.pen * 0.3, p.lh * 0.6, p.detail(0x9a8a70));
         }},
        {"wardrobe",
         [](const Painter& p, std::uint32_t) {
             p.body(0, 0, p.lw, p.lh * 0.6, kDarkWood);
             p.rect(p.lw / 2 - p.pen * 0.3, p.pen, p.lw / 2 + p.pen * 0.3, p.lh * 0.6 - p.pen, p.detail(0x3a2818));
             p.disc(p.lw * 0.45, p.lh * 0.3, p.pen * 0.8, p.detail(kGold));
             p.disc(p.lw * 0.55, p.lh * 0.3, p.pen * 0.8, p.detail(kGold));
         }},
        {"bed",
         [](const Painter& p, std::uint32_t) {
             const double m = p.lw * 0.08;
             p.body(m, m, p.lw - m, p.lh - m, kDarkWood);
             p.rect(m + p.pen, p.lh * 0.28, p.lw - m - p.pen, p.lh - m - p.pen, p.ink ? kPaper : kCloth); // blanket
             p.planks(m, p.lh * 0.28, p.lw - m, p.lh - m, p.lh * 0.12, kCloth);
             p.body(p.lw * 0.2, m * 1.6, p.lw * 0.8, p.lh * 0.22, kPage); // pillow
         }},
        {"doublebed",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.04, p.lh * 0.03, p.lw * 0.96, p.lh * 0.97, kCloth);
             p.rect(p.lw * 0.04, p.lh * 0.03, p.lw * 0.96, p.lh * 0.12, p.detail(kDarkWood)); // the headboard
             for (const double u : {0.1, 0.54}) p.body(p.lw * u, p.lh * 0.15, p.lw * (u + 0.36), p.lh * 0.33, kPage);
             p.rect(p.lw * 0.04, p.lh * 0.42, p.lw * 0.96, p.lh * 0.42 + p.pen, p.detail(shade(kCloth, 0.7)));
         }},
        {"bunk",
         [](const Painter& p, std::uint32_t) {
             const double m = p.lw * 0.1;
             p.body(m, m, p.lw - m, p.lh - m, kWood);
             p.rect(m + p.pen, p.lh * 0.22, p.lw - m - p.pen, p.lh - m - p.pen, p.ink ? kPaper : 0x6e6a5a);
             p.body(p.lw * 0.22, m * 1.5, p.lw * 0.78, p.lh * 0.18, kPage);
             p.line(m, p.lh * 0.5, p.lw - m, p.lh * 0.5, p.pen, p.detail(kDarkWood)); // the frame of the top bunk
         }},
        {"bedroll",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.2, p.lh * 0.1, p.lw * 0.8, p.lh * 0.9, 0x6a5a3a);
             p.round(p.lw / 2, p.lh * 0.2, p.lw * 0.18, 0x8a7a5a);
         }},
        {"hammock",
         [](const Painter& p, std::uint32_t) {
             p.line(p.lw / 2, 0, p.lw / 2, p.lh, p.pen, p.detail(0x6a5a3a));
             p.body(p.lw * 0.25, p.lh * 0.18, p.lw * 0.75, p.lh * 0.82, 0xb8a888);
         }},
        {"rug",
         [](const Painter& p, std::uint32_t) {
             const double m = p.lw * 0.06;
             if (p.ink) {
                 p.frame(m, m, p.lw - m, p.lh - m, p.pen, kPen);
                 p.frame(m * 2.5, m * 2.5, p.lw - m * 2.5, p.lh - m * 2.5, std::max(1.0, p.pen * 0.5), kPen);
             } else {
                 p.rect(m, m, p.lw - m, p.lh - m, 0x7a2e2a, 0.85);
                 p.frame(m * 2, m * 2, p.lw - m * 2, p.lh - m * 2, p.pen * 1.2, kGold);
                 p.disc(p.lw / 2, p.lh / 2, p.lw * 0.15, 0x2e4a6a, 0.8);
             }
         }},
        {"carpet",
         [](const Painter& p, std::uint32_t) {
             const double e = p.lw * 0.08;
             if (!p.ink) p.rect(e, 0, p.lw - e, p.lh, 0x7a2e2a, 0.9);
             for (const double u : {e, p.lw - e - p.pen}) p.rect(u, 0, u + p.pen, p.lh, p.ink ? kPen : kGold);
         }},
        {"dais",
         [](const Painter& p, std::uint32_t) {
             if (!p.ink) p.rect(0, 0, p.lw, p.lh, 0xb8b0a2, 0.75);
             p.frame(0, 0, p.lw, p.lh, p.pen, p.ink ? kPen : kStone); // two steps up
             p.frame(p.pen * 3, p.pen * 3, p.lw - p.pen * 3, p.lh - p.pen * 3, p.pen * 0.6, p.ink ? kPen : kStone);
         }},
        {"chest",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.15, p.lh * 0.25, p.lw * 0.85, p.lh * 0.75, kWood);
             p.rect(p.lw * 0.15, p.lh * 0.36, p.lw * 0.85, p.lh * 0.4, p.detail(kIron));
             p.rect(p.lw * 0.15, p.lh * 0.6, p.lw * 0.85, p.lh * 0.64, p.detail(kIron));
             p.rect(p.lw * 0.45, p.lh * 0.45, p.lw * 0.55, p.lh * 0.56, p.detail(kGold));
         }},
        {"throne",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.12, p.lh * 0.1, p.lw * 0.88, p.lh * 0.9, kGold);
             p.rect(p.lw * 0.12, p.lh * 0.1, p.lw * 0.88, p.lh * 0.3, p.detail(shade(kGold, 0.7)));
             p.body(p.lw * 0.25, p.lh * 0.35, p.lw * 0.75, p.lh * 0.82, 0x7a2e2a); // the cushion
         }},
        {"candelabra",
         [](const Painter& p, std::uint32_t) {
             p.round(p.lw / 2, p.lh / 2, p.lw * 0.16, kGold);
             for (int k = 0; k < 3; ++k) {
                 const double a = k * 2.094 - 1.57;
                 const double u = p.lw / 2 + std::cos(a) * p.lw * 0.25, v = p.lh / 2 + std::sin(a) * p.lh * 0.25;
                 p.disc(u, v, p.lw * 0.07, p.ink ? kPen : 0xf3ead0);
                 if (!p.ink) p.disc(u, v, p.lw * 0.14, 0xffc860, 0.35);
             }
         }},
        {"stairs", // up towards the top, each step a little shorter
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.05, 0, p.lw * 0.95, p.lh, kWood);
             for (int k = 1; k < 8; ++k) {
                 const double v = p.lh * k / 8;
                 p.line(p.lw * 0.05, v, p.lw * 0.95, v, p.pen, p.detail(kDarkWood));
             }
             p.line(p.lw / 2, p.lh * 0.88, p.lw / 2, p.lh * 0.14, p.pen, p.detail(kDarkWood)); // an arrow up
             p.line(p.lw * 0.32, p.lh * 0.26, p.lw / 2, p.lh * 0.12, p.pen, p.detail(kDarkWood));
             p.line(p.lw * 0.68, p.lh * 0.26, p.lw / 2, p.lh * 0.12, p.pen, p.detail(kDarkWood));
         }},
        {"oven",
         [](const Painter& p, std::uint32_t) {
             p.body(0, 0, p.lw, p.lh * 0.8, kStone);
             for (double u = p.lw * 0.1; u < p.lw * 0.9; u += p.lw * 0.2) // bricks
                 p.rect(u, p.pen, u + p.pen * 0.5, p.lh * 0.8 - p.pen, p.detail(shade(kStone, 0.75)), p.ink ? 0.4 : 1);
             p.rect(p.lw * 0.3, p.lh * 0.45, p.lw * 0.7, p.lh * 0.8, p.ink ? kPen : 0x3a2a1c);
             if (!p.ink) p.rect(p.lw * 0.35, p.lh * 0.55, p.lw * 0.65, p.lh * 0.8, 0xe0782e, 0.8);
         }},
        {"cauldron",
         [](const Painter& p, std::uint32_t) {
             p.round(p.lw / 2, p.lh / 2, p.lw * 0.36, kIron);
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.26, p.ink ? 0xd5e1e3 : 0x5a7a3a);
             if (!p.ink) p.disc(p.lw * 0.45, p.lh * 0.45, p.lw * 0.06, 0x8aaa5a);
         }},
        {"shelf",
         [](const Painter& p, std::uint32_t seed) {
             p.body(0, 0, p.lw, p.lh * 0.4, kWood);
             for (int k = 0; k < 6; ++k) { // jars and pots
                 const double u = p.lw * (0.1 + k * 0.15);
                 p.round(u, p.lh * 0.2, p.lh * (0.07 + 0.04 * noise(seed, k, 2)), k % 2 ? 0x9a6a4a : 0x6a7a8a);
             }
         }},
        {"keg",
         [](const Painter& p, std::uint32_t) {
             p.round(p.lw / 2, p.lh / 2, p.lw * 0.38, kWood);
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.28, p.detail(kIron), 1, std::max(1.0, p.pen * 0.6));
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.06, p.detail(kDarkWood));
         }},
        {"sacks",
         [](const Painter& p, std::uint32_t seed) {
             for (int k = 0; k < 3; ++k) { // fat sacks, each tied at the top
                 const double u = p.lw * (0.3 + 0.4 * noise(seed, k, 1)), v = p.lh * (0.32 + 0.36 * noise(seed, k, 2));
                 p.round(u, v, p.lw * 0.2, 0xb09a6a);
                 p.disc(u, v - p.lh * 0.12, p.lw * 0.05, p.detail(0x6a5a3a));
             }
         }},
        {"workbench",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.02, p.lh * 0.12, p.lw * 0.98, p.lh * 0.8, kWood);
             p.rect(p.lw * 0.15, p.lh * 0.3, p.lw * 0.4, p.lh * 0.38, p.detail(kIron)); // a saw
             p.line(p.lw * 0.6, p.lh * 0.3, p.lw * 0.8, p.lh * 0.55, p.pen, p.detail(kIron));
         }},
        {"anvil",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.2, p.lh * 0.35, p.lw * 0.8, p.lh * 0.65, kIron);
             p.body(p.lw * 0.05, p.lh * 0.42, p.lw * 0.25, p.lh * 0.58, kIron); // the horn
         }},
        {"forge",
         [](const Painter& p, std::uint32_t) {
             p.body(0, 0, p.lw, p.lh * 0.85, kStone);
             p.disc(p.lw / 2, p.lh * 0.42, p.lh * 0.28, p.ink ? kPen : 0x3a2a1c);
             if (!p.ink) {
                 p.disc(p.lw / 2, p.lh * 0.42, p.lh * 0.2, 0xe0782e);
                 p.disc(p.lw / 2, p.lh * 0.42, p.lh * 0.4, 0xffb347, 0.15);
             }
         }},
        {"bathtub",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.05, p.lh * 0.15, p.lw * 0.95, p.lh * 0.85, kWood);
             p.rect(p.lw * 0.12, p.lh * 0.28, p.lw * 0.88, p.lh * 0.72, p.ink ? 0xd5e1e3 : 0x6a9aaa);
         }},
        {"trough",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.05, p.lh * 0.3, p.lw * 0.95, p.lh * 0.7, kWood);
             p.rect(p.lw * 0.1, p.lh * 0.38, p.lw * 0.9, p.lh * 0.62, p.ink ? 0xd5e1e3 : 0x4a7a8a);
         }},
        {"hay",
         [](const Painter& p, std::uint32_t seed) {
             if (!p.ink) p.disc(p.lw / 2, p.lh / 2, p.lw * 0.42, kStraw, 0.9);
             for (int k = 0; k < 14; ++k) {
                 const double u = p.lw * (0.15 + 0.7 * noise(seed, k, 1)), v = p.lh * (0.15 + 0.7 * noise(seed, k, 2));
                 p.line(u, v, u + p.lw * 0.15, v + p.lh * (0.1 * noise(seed, k, 3) - 0.05), std::max(1.0, p.pen * 0.5),
                        p.ink ? kPen : shade(kStraw, 0.75));
             }
         }},
        {"weaponrack",
         [](const Painter& p, std::uint32_t) {
             p.body(0, p.lh * 0.05, p.lw, p.lh * 0.3, kDarkWood);
             for (int k = 0; k < 5; ++k) { // spears and swords leaning in it
                 const double u = p.lw * (0.12 + k * 0.19);
                 p.line(u, p.lh * 0.1, u, p.lh * 0.85, p.pen, p.detail(kIron));
                 p.disc(u, p.lh * 0.85, p.pen * 1.3, p.detail(0xc8c8d0));
             }
         }},
        {"armorstand",
         [](const Painter& p, std::uint32_t) {
             p.round(p.lw / 2, p.lh / 2, p.lw * 0.3, kIron);
             p.rect(p.lw * 0.22, p.lh * 0.45, p.lw * 0.78, p.lh * 0.55, p.detail(0xb8b8c0)); // shoulders
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.12, p.detail(0xc8c8d0));                    // helm
         }},
        {"bars",
         [](const Painter& p, std::uint32_t) {
             p.rect(0, p.lh * 0.45, p.lw, p.lh * 0.55, p.detail(kIron));
             for (double u = p.lw * 0.1; u < p.lw; u += p.lw * 0.2) p.disc(u, p.lh / 2, p.pen * 1.2, p.detail(kIron));
         }},
        {"shackles",
         [](const Painter& p, std::uint32_t) {
             p.line(p.lw * 0.5, 0, p.lw * 0.5, p.lh * 0.45, std::max(1.0, p.pen * 0.6), p.detail(kIron));
             p.disc(p.lw * 0.38, p.lh * 0.55, p.lw * 0.1, p.detail(kIron), 1, p.pen * 0.8);
             p.disc(p.lw * 0.62, p.lh * 0.55, p.lw * 0.1, p.detail(kIron), 1, p.pen * 0.8);
         }},
        {"torturerack",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.05, p.lh * 0.2, p.lw * 0.95, p.lh * 0.8, kDarkWood);
             p.round(p.lw * 0.13, p.lh / 2, p.lh * 0.22, kWood);
             p.round(p.lw * 0.87, p.lh / 2, p.lh * 0.22, kWood);
             p.line(p.lw * 0.15, p.lh * 0.4, p.lw * 0.85, p.lh * 0.4, std::max(1.0, p.pen * 0.5), p.detail(0x8a7a5a));
             p.line(p.lw * 0.15, p.lh * 0.6, p.lw * 0.85, p.lh * 0.6, std::max(1.0, p.pen * 0.5), p.detail(0x8a7a5a));
         }},
        {"cage",
         [](const Painter& p, std::uint32_t) {
             const double m = p.lw * 0.12;
             if (!p.ink) p.rect(m, m, p.lw - m, p.lh - m, 0x000000, 0.15);
             p.frame(m, m, p.lw - m, p.lh - m, p.pen, p.detail(kIron));
             for (double u = m + p.lw * 0.15; u < p.lw - m; u += p.lw * 0.15)
                 p.rect(u, m, u + p.pen * 0.6, p.lh - m, p.detail(kIron));
         }},
        {"target",
         [](const Painter& p, std::uint32_t) {
             p.round(p.lw / 2, p.lh / 2, p.lw * 0.36, kStraw);
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.24, p.detail(0xa03030), 1, p.pen);
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.08, p.detail(0xa03030));
         }},
        {"pew",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.02, p.lh * 0.25, p.lw * 0.98, p.lh * 0.75, kDarkWood);
             p.rect(p.lw * 0.02, p.lh * 0.25, p.lw * 0.98, p.lh * 0.38, p.detail(shade(kDarkWood, 0.7)));
         }},
        {"coffin",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.15, p.lh * 0.06, p.lw * 0.85, p.lh * 0.94, kDarkWood);
             p.line(p.lw / 2, p.lh * 0.2, p.lw / 2, p.lh * 0.55, p.pen, p.detail(kGold)); // a cross
             p.line(p.lw * 0.35, p.lh * 0.3, p.lw * 0.65, p.lh * 0.3, p.pen, p.detail(kGold));
         }},
        {"ritualcircle",
         [](const Painter& p, std::uint32_t) {
             const std::uint32_t col = p.ink ? kPen : 0xb03a3a;
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.45, col, 0.85, p.pen);
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.38, col, 0.85, std::max(1.0, p.pen * 0.6));
             for (int k = 0; k < 5; ++k) { // a star
                 const double a0 = k * 2.513 - 1.57, a1 = (k + 2) * 2.513 - 1.57;
                 p.line(p.lw / 2 + std::cos(a0) * p.lw * 0.38, p.lh / 2 + std::sin(a0) * p.lh * 0.38,
                        p.lw / 2 + std::cos(a1) * p.lw * 0.38, p.lh / 2 + std::sin(a1) * p.lh * 0.38,
                        std::max(1.0, p.pen * 0.6), col, 0.85);
             }
             for (int k = 0; k < 5; ++k) { // candles
                 const double a = k * 1.2566 - 1.57;
                 p.disc(p.lw / 2 + std::cos(a) * p.lw * 0.45, p.lh / 2 + std::sin(a) * p.lh * 0.45, p.lw * 0.03,
                        p.ink ? kPen : 0xf3ead0);
             }
         }},
        {"bonepile",
         [](const Painter& p, std::uint32_t seed) {
             for (int k = 0; k < 6; ++k) {
                 const double u = p.lw * (0.2 + 0.6 * noise(seed, k, 1)), v = p.lh * (0.2 + 0.6 * noise(seed, k, 2));
                 const double a = noise(seed, k, 3) * 3.14;
                 p.line(u, v, u + std::cos(a) * p.lw * 0.2, v + std::sin(a) * p.lh * 0.2, p.pen, p.ink ? kPen : kBone);
             }
             p.round(p.lw * 0.45, p.lh * 0.45, p.lw * 0.12, kBone); // a skull
         }},
        {"font",
         [](const Painter& p, std::uint32_t) {
             p.round(p.lw / 2, p.lh / 2, p.lw * 0.38, kStone);
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.26, p.ink ? 0xd5e1e3 : 0x6a9aaa);
         }},
        {"mushrooms",
         [](const Painter& p, std::uint32_t seed) {
             for (int k = 0; k < 5; ++k)
                 p.round(p.lw * (0.25 + 0.5 * noise(seed, k, 1)), p.lh * (0.25 + 0.5 * noise(seed, k, 2)),
                         p.lw * (0.1 + 0.08 * noise(seed, k, 3)), k % 2 ? 0x8a5aa0 : 0x5aa0a0);
             if (!p.ink) p.disc(p.lw / 2, p.lh / 2, p.lw * 0.5, 0x7ad0c0, 0.12);
         }},
        {"nest",
         [](const Painter& p, std::uint32_t seed) {
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.42, p.ink ? kPaper : 0x6a5a3a);
             for (int k = 0; k < 24; ++k) {
                 const double a = noise(seed, k, 1) * 6.283, r = p.lw * (0.3 + 0.12 * noise(seed, k, 2));
                 p.line(p.lw / 2 + std::cos(a) * r, p.lh / 2 + std::sin(a) * r, p.lw / 2 + std::cos(a + 0.5) * r,
                        p.lh / 2 + std::sin(a + 0.5) * r, std::max(1.0, p.pen * 0.6), p.ink ? kPen : 0x4a3a22);
             }
             for (int k = 0; k < 3; ++k)
                 p.round(p.lw * (0.42 + 0.08 * k), p.lh * (0.45 + 0.05 * (k % 2)), p.lw * 0.07, 0xe8e0c8); // eggs
         }},
        {"stalagmite",
         [](const Painter& p, std::uint32_t) {
             p.round(p.lw / 2, p.lh / 2, p.lw * 0.4, 0x8f897e);
             p.round(p.lw * 0.47, p.lh * 0.47, p.lw * 0.22, 0xa8a296);
             p.disc(p.lw * 0.45, p.lh * 0.45, p.lw * 0.06, p.detail(0xc8c2b6));
         }},
        {"crystals",
         [](const Painter& p, std::uint32_t seed) {
             for (int k = 0; k < 4; ++k) {
                 const double u = p.lw * (0.25 + 0.5 * noise(seed, k, 1)), v = p.lh * (0.25 + 0.5 * noise(seed, k, 2));
                 p.line(u, v, u + p.lw * 0.1, v - p.lh * 0.2, p.pen * 3, p.ink ? kPen : 0x5a90c0);
                 p.line(u, v, u + p.lw * 0.1, v - p.lh * 0.2, p.pen * 1.4, p.ink ? kPaper : 0xa8d8ff);
                 if (!p.ink) p.disc(u, v, p.lw * 0.2, 0x9ad0ff, 0.15);
             }
         }},
        {"webs",
         [](const Painter& p, std::uint32_t) {
             const std::uint32_t col = p.ink ? kPen : 0xe8e8e8;
             for (int k = 0; k < 8; ++k) {
                 const double a = k * 0.785;
                 p.line(p.lw / 2, p.lh / 2, p.lw / 2 + std::cos(a) * p.lw * 0.48, p.lh / 2 + std::sin(a) * p.lh * 0.48,
                        std::max(1.0, p.pen * 0.35), col, 0.7);
             }
             for (double r = p.lw * 0.12; r < p.lw * 0.48; r += p.lw * 0.12)
                 p.disc(p.lw / 2, p.lh / 2, r, col, 0.6, std::max(1.0, p.pen * 0.35));
         }},
        {"puddle",
         [](const Painter& p, std::uint32_t seed) {
             const std::uint32_t col = p.ink ? 0xd5e1e3 : 0x3a5a6a;
             for (int k = 0; k < 3; ++k) {
                 const double u = p.lw * (0.35 + 0.3 * noise(seed, k, 1)), v = p.lh * (0.35 + 0.3 * noise(seed, k, 2));
                 if (p.ink) p.disc(u, v, p.lw * 0.22, kPen, 1, std::max(1.0, p.pen * 0.5));
                 p.disc(u, v, p.lw * (p.ink ? 0.2 : 0.22), col, p.ink ? 1 : 0.7);
             }
         }},
        {"logs",
         [](const Painter& p, std::uint32_t) {
             for (int k = 0; k < 3; ++k) {
                 const double v = p.lh * (0.22 + k * 0.28);
                 p.body(p.lw * 0.05, v - p.lh * 0.12, p.lw * 0.95, v + p.lh * 0.12, kDarkWood);
                 p.round(p.lw * 0.07, v, p.lh * 0.12, 0xb08a5a);
             }
         }},
        {"stump",
         [](const Painter& p, std::uint32_t) {
             p.round(p.lw / 2, p.lh / 2, p.lw * 0.32, 0xb08a5a);
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.2, p.detail(shade(0xb08a5a, 0.75)), 1, std::max(1.0, p.pen * 0.5));
             p.disc(p.lw / 2, p.lh / 2, p.lw * 0.1, p.detail(shade(0xb08a5a, 0.75)), 1, std::max(1.0, p.pen * 0.5));
         }},
        {"cannon",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.15, p.lh * 0.45, p.lw * 0.85, p.lh * 0.95, kDarkWood); // the carriage
             p.body(p.lw * 0.3, p.lh * 0.05, p.lw * 0.7, p.lh * 0.8, kIron);        // the barrel
             p.disc(p.lw / 2, p.lh * 0.08, p.lw * 0.12, p.ink ? kPen : 0x202024);
         }},
        {"cargo",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.05, p.lh * 0.05, p.lw * 0.52, p.lh * 0.52, 0xa07848);
             p.body(p.lw * 0.5, p.lh * 0.1, p.lw * 0.95, p.lh * 0.55, 0x8a6a40);
             p.round(p.lw * 0.3, p.lh * 0.75, p.lw * 0.2, kWood);
             p.body(p.lw * 0.55, p.lh * 0.6, p.lw * 0.92, p.lh * 0.92, 0xa07848);
             p.line(p.lw * 0.05, p.lh * 0.05, p.lw * 0.52, p.lh * 0.52, p.pen * 0.7, p.detail(0x6a4a28));
             p.line(p.lw * 0.52, p.lh * 0.05, p.lw * 0.05, p.lh * 0.52, p.pen * 0.7, p.detail(0x6a4a28));
         }},
        {"minecart",
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.15, p.lh * 0.2, p.lw * 0.85, p.lh * 0.8, kIron);
             p.rect(p.lw * 0.22, p.lh * 0.28, p.lw * 0.78, p.lh * 0.72, p.ink ? kPaper : 0x5a5048);
             if (!p.ink)
                 for (int k = 0; k < 4; ++k)
                     p.disc(p.lw * (0.35 + 0.1 * k), p.lh * (0.4 + 0.08 * (k % 2)), p.lw * 0.08, 0x8a8276);
         }},
        {"ropecoil",
         [](const Painter& p, std::uint32_t) {
             for (double r = p.lw * 0.08; r < p.lw * 0.36; r += p.lw * 0.08)
                 p.disc(p.lw / 2, p.lh / 2, r, p.ink ? kPen : 0xb09a6a, 1, std::max(1.0, p.pen * 0.7));
         }},
        {"helm", // from above: the wheel edge on, its spokes past the rim, and the post it turns on
         [](const Painter& p, std::uint32_t) {
             p.body(p.lw * 0.4, p.lh * 0.45, p.lw * 0.6, p.lh * 0.95, kDarkWood);
             p.body(p.lw * 0.12, p.lh * 0.26, p.lw * 0.88, p.lh * 0.48, kWood);
             for (const double u : {0.06, 0.28, 0.5, 0.72, 0.94})
                 p.line(p.lw * u, p.lh * 0.16, p.lw * u, p.lh * 0.58, p.pen, p.ink ? kPen : kDarkWood);
         }},
        {"rowboat", // its bow at the top
         [](const Painter& p, std::uint32_t) {
             const auto half = [&](double v) { // how wide it is there
                 return p.lw * 0.42 * (v < 0.4 ? std::sqrt(std::max(0.0, 1 - std::pow((0.4 - v) / 0.38, 2))) : 1.0);
             };
             for (double v = 0.03; v < 0.96; v += 0.004) {
                 p.rect(p.lw / 2 - half(v), p.lh * v, p.lw / 2 + half(v), p.lh * (v + 0.005), p.ink ? kPen : kDarkWood);
                 const double in = half(v) - p.pen * 1.6;
                 if (in > 0 && v > 0.05 && v < 0.945)
                     p.rect(p.lw / 2 - in, p.lh * v, p.lw / 2 + in, p.lh * (v + 0.005), p.ink ? kPaper : kWood);
             }
             for (const double v : {0.35, 0.58, 0.8}) // the seats
                 p.body(p.lw * 0.12, p.lh * v, p.lw * 0.88, p.lh * (v + 0.07), kDarkWood);
         }},
    };
    return d;
}

} // namespace

const std::vector<FurnitureKind>& furnitureKinds() { return kKinds; }

const FurnitureKind* furnitureKind(const std::string& id) {
    for (const auto& k : kKinds)
        if (id == k.id) return &k;
    return nullptr;
}

bool drawFurniture(Canvas& c, const std::string& kind, double x, double y, double w, double h, int rot, bool ink,
                   std::uint32_t seed) {
    const auto& all = drawings();
    const auto it = all.find(kind);
    if (it == all.end()) return false;
    // A piece placed without a turn in a box that runs the other way (older maps' beds and tables): turn it to fit.
    if (const FurnitureKind* k = furnitureKind(kind); k && rot == 0 && k->w != k->h && (w > h) != (k->w > k->h))
        rot = 1;
    const bool turned = (rot & 1) != 0;
    const double lw = turned ? h : w, lh = turned ? w : h;
    const Painter p{c, x, y, w, h, lw, lh, rot, ink, std::max(1.5, std::min(lw, lh) * 0.05)};
    it->second(p, seed);
    return true;
}

} // namespace dnd

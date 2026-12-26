#pragma once

// Inside the map maker's painting (world_paint.h): drawing one piece of a map. The terrains' own art is in the
// world_paint_*.cpp files beside this.

#include "core/map_canvas.h"
#include "core/world_paint.h"
#include "core/world_paint_paths.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace dnd::paint {

constexpr float kCell = static_cast<float>(kPaintCell);

inline std::uint32_t hashOf(std::uint32_t seed, int x, int y) {
    std::uint32_t h =
        seed * 374761393u + static_cast<std::uint32_t>(x) * 668265263u + static_cast<std::uint32_t>(y) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float unitOf(std::uint32_t h) { return static_cast<float>(h & 0xffff) / 65536.0f; }

inline int floorOf(float v) {
    const int i = static_cast<int>(v);
    return v < static_cast<float>(i) ? i - 1 : i;
}

inline float noise(std::uint32_t seed, float x, float y) { // 0..1
    const int ix = floorOf(x), iy = floorOf(y);
    const float fx = x - static_cast<float>(ix), fy = y - static_cast<float>(iy);
    const float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const float a = unitOf(hashOf(seed, ix, iy)), b = unitOf(hashOf(seed, ix + 1, iy)),
                c = unitOf(hashOf(seed, ix, iy + 1)), d = unitOf(hashOf(seed, ix + 1, iy + 1));
    const float top = a + (b - a) * sx, bottom = c + (d - c) * sx;
    return top + (bottom - top) * sy;
}
inline float fbm(std::uint32_t seed, float x, float y) { // three octaves, 0..1
    return (noise(seed, x, y) * 4 + noise(seed + 1, x * 2.03f, y * 2.03f) * 2 + noise(seed + 2, x * 4.1f, y * 4.1f)) /
           7;
}

// Cells of a jittered grid: how far to the nearest border between two, and which cell it is.
struct Cells {
    float edge = 0;
    std::uint32_t id = 0;
};
inline Cells cells(std::uint32_t seed, float x, float y) {
    const int ix = floorOf(x), iy = floorOf(y);
    float first = 9, second = 9;
    Cells out;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const std::uint32_t h = hashOf(seed, ix + i, iy + j);
            const float dx = static_cast<float>(ix + i) + 0.15f + 0.7f * unitOf(h) - x;
            const float dy = static_cast<float>(iy + j) + 0.15f + 0.7f * unitOf(h >> 16) - y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < first) {
                second = first;
                first = d;
                out.id = h;
            } else if (d < second) {
                second = d;
            }
        }
    out.edge = second - first;
    return out;
}

struct Rgb {
    float r = 0, g = 0, b = 0;
};
constexpr Rgb rgb(std::uint32_t c) {
    return {static_cast<float>(c >> 16 & 255), static_cast<float>(c >> 8 & 255), static_cast<float>(c & 255)};
}
inline std::uint32_t packed(const Rgb& c) {
    const auto part = [](float v) { return static_cast<std::uint32_t>(std::clamp(v + 0.5f, 0.0f, 255.0f)); };
    return part(c.r) << 16 | part(c.g) << 8 | part(c.b);
}
inline Rgb mix(const Rgb& a, const Rgb& b, float k) {
    return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k};
}
inline Rgb lit(const Rgb& a, float k) { return {a.r * k, a.g * k, a.b * k}; }
inline float ramp(float from, float to, float v) { // 0 at `from`, 1 at `to`, smooth
    const float t = std::clamp((v - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// How light a slope is, lit from the top left, for a height made of noise.
inline float relief(std::uint32_t seed, float x, float y, float step) {
    return fbm(seed, x, y) - fbm(seed, x + step, y + step);
}

inline Cells fieldAt(PaintLook look, std::uint32_t seed, float x, float y) {
    if (look == PaintLook::Ink) return cells(seed + 16, x / 46, y / 46);
    const float wx = x + 14 * noise(seed + 14, x / 50, y / 50), wy = y + 14 * noise(seed + 15, x / 50, y / 50);
    return cells(seed + 16, wx / 46, wy / 46);
}

// A place on painted ground: `amount` is how much of the terrain is there, 1 away from its borders.
struct Spot {
    std::uint32_t seed;
    float x, y, amount;
    float broad, fine; // noise: 0..1 over a wide stretch, and -0.5..0.5 from pixel to pixel
    float water = 1;   // 0 where a swamp's puddle is too small to draw
    float shore = 0;   // sea terrains: how far the coast is, in pixels
    Rgb under{};       // and the open sea's color here
    float sea = 0;     // and how much of all sea terrains together is there
    Rgb base(std::uint32_t dark, std::uint32_t light, float grain) const {
        return lit(mix(rgb(dark), rgb(light), ramp(0.25f, 0.75f, broad)), 1 + fine * grain);
    }
};

// How far a place is inside a swamp's water, in pixels, under 0 on land.
float swampWater(std::uint32_t seed, float x, float y, float amount);
Spot spotAt(std::uint32_t seed, float x, float y, float amount);
// The painted ground at a pixel.
Rgb paintedGround(Ground ground, std::uint32_t seed, float x, float y, float amount, float water = 1);
// The parchment at a pixel, a terrain's tint on it, and what of it is drawn as a texture instead of little pictures
// (0..1 ink).
constexpr std::uint32_t kInk = 0x3b2b1c;
Rgb parchment(std::uint32_t seed, float x, float y);
Rgb inkTint(Ground ground);
float inkTexture(Ground ground, std::uint32_t seed, float x, float y);

// A piece of the map being drawn: the distance to the coast around it, and what covers each spot.
class Piece {
public:
    Piece(const WorldPaint& m, const PaintRect& r) : m_(m), r_(r), paths_(m, r) {
        // The data around the piece, as far as anything drawn on it can come from.
        c0_ = r.x / kPaintCell - kPad;
        r0_ = r.y / kPaintCell - kPad;
        w_ = (r.w + kPaintCell - 1) / kPaintCell + 2 * kPad + 2;
        h_ = (r.h + kPaintCell - 1) / kPaintCell + 2 * kPad + 2;
        measureCoast();
        for (int g = 0; g < kGroundCount; ++g) {
            const bool sea = groundInfo(static_cast<Ground>(g)).sea;
            const bool painted = !m.covers[static_cast<std::size_t>(g)].empty() && covered(g);
            if (painted) spread(g);
            // Grass and open sea are what's left between the others.
            if (painted || static_cast<Ground>(g) == restOf(sea)) (sea ? seaHere_ : landHere_).push_back(g);
        }
    }

    Canvas draw();

    static constexpr int kPad = 46;       // cells
    static constexpr int kSpread = 8;     // cells, three times over
    static constexpr int kMarkReach = 48; // pixels a little picture can reach from its middle

    // The data at a spot in cells, smoothly between its values.
    static float sample(const std::vector<std::uint8_t>& data, int cols, int rows, float cx, float cy);

    bool covered(int g) const;
    static constexpr Ground restOf(bool sea) { return sea ? Ground::OpenSea : Ground::Grass; }

    // Data around the piece, averaged over `reach` cells three times, which is close to a bell curve. Whole numbers
    // until the end, so that every piece gets exactly the same.
    std::vector<float> averaged(std::vector<std::uint64_t> v, int reach) const;

    // A terrain's cover around the piece, spread out so it fades into its neighbours whatever brush laid it.
    void spread(int g);

    // Squared distances along one line (Felzenszwalb and Huttenlocher), in cells.
    static void distanceLine(std::vector<float>& f, std::vector<float>& d, std::vector<int>& v, std::vector<float>& z);

    std::vector<float> distances(const std::vector<std::uint8_t>& land, std::uint8_t to) const;

    // How far each cell is from the coast, in pixels: over 0 on land.
    void measureCoast();

    float coastAt(float x, float y) const { return around(coast_, x, y); }

    // A value of the cells around the piece at a pixel, smoothly between them.
    // Which cell and how far into it come from the place on the map, not in the piece, or rounding would differ
    // between pieces.
    float around(const std::vector<float>& v, float x, float y) const;

    // How painted terrains give way at a border, when fading alone won't do. Each gets its smooth amount there (0..1)
    // and the weight it would have, and returns the weight to use: the highest weights at a place are what shows.
    float grassBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float savannaBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float farmlandBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    // Swamp water keeps away from the sea, so the beach never crosses it.
    float inland(float x, float y) const { return ramp(6, 34, coastAt(x, y)); }
    float swampAt(float x, float y) const { // the smooth amount of swamp, as `weightsAt` has it
        const auto& near = near_[static_cast<std::size_t>(Ground::Swamp)];
        return near.empty() ? 0
                            : around(near, x + (fbm(m_.seed + 71, x / 46, y / 46) - 0.5f) * 44,
                                     y + (fbm(m_.seed + 81, x / 46, y / 46) - 0.5f) * 44);
    }
    float waterAt(float x, float y) const { return swampWater(m_.seed, x, y, swampAt(x, y) * inland(x, y)); }
    // 0 where the water around a place is only a leftover puddle, 1 for a real pool. `in`: the water at the place.
    float poolStands(float x, float y, float in) const;
    float swampBorder(float amount, float w, float x, float y) const { // its water is whole, never half see-through
        if (amount >= 0.99f) return w;
        const float in = swampWater(m_.seed, x, y, amount * inland(x, y));
        return in < -1.8f ? w : w + ramp(-1.8f, -0.8f, in) * poolStands(x, y, in);
    }
    float desertBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { // blown sand fades out slowly
        return w + (0.5f - w) * 0.2f * static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
    }
    float badlandsBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    float tundraBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { return w; }
    // Snow and ice lie or don't lie: whole patches with a short soft edge, not a haze over the ground. `other`: the one
    // of the two it may lie beside; the ground gives way to both together, and between them they fade.
    float coldBorder(float amount, float w, float x, float y, Ground other) const;
    // How far a border has wandered at a spot, as in weightsAt.
    float wander(std::uint32_t salt, float x, float y) const;
    float snowBorder(float amount, float w, float x, float y) const { return coldBorder(amount, w, x, y, Ground::Ice); }
    float iceBorder(float amount, float w, float x, float y) const { return coldBorder(amount, w, x, y, Ground::Snow); }
    float volcanicBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { // ash fades out slowly
        return w + (0.5f - w) * 0.35f * static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
    }
    float wastelandBorder(float /*amount*/, float w, float /*x*/, float /*y*/) const { // dust fades out slowly
        return w + (0.5f - w) * 0.35f * static_cast<float>(std::clamp(m_.blend, 0.0, 1.0));
    }
    // The smooth amount of any terrain at a place, 0..1, as in `Spot`. Good within 80 pixels of what's being drawn.
    float amountAt(Ground ground, float x, float y) const {
        const auto& near = near_[static_cast<std::size_t>(ground)];
        return near.empty() ? 0 : around(near, x + wander(71, x, y), y + wander(81, x, y));
    }
    float ownBorder(Ground ground, float amount, float w, float x, float y) const;

    // How much of each terrain is at a spot. Borders wander a little, so a brush's edge doesn't show.
    using Weights = std::array<float, kGroundCount>;
    // `plain` is without that: a smooth fade, for how thick trees and rocks stand.
    // Of the sea's terrains or of the land's; the others are 0.
    void weightsAt(float x, float y, Weights& out, Weights& plain, bool sea = false) const;

    Rgb pixel(float x, float y) const;
    float shoreAt(float x, float y) const; // the coast with its fine teeth

    Rgb land(float x, float y, float shore) const;

    Rgb sea(float x, float y, float shore) const;

    // ---- Little pictures: trees, hills, tufts ------------------------------------------------------

    struct Mark {
        float x, y;
        Ground ground;
        std::uint32_t h;
        float size; // 1 for its full size
    };
    static bool isWoods(Ground g);
    // More chances from one spot's number, each its own.
    static float rollOf(std::uint32_t h, int which) { return unitOf(hashOf(h, which, 77)); }
    static constexpr float kFieldGap = 5; // farmland's spots; a few of them draw the fields
    // How far apart a terrain's little pictures are, and how many of the spots have one.
    static std::pair<float, float> spacing(Ground ground, bool ink);

    void drawMarks(Canvas& out) const;

    // Shapes, given on the map.
    void shape(Canvas& c, float x0, float y0, float x1, float y1, std::uint32_t color,
               const std::function<float(float, float)>& cover) const;
    void line(Canvas& c, float x0, float y0, float x1, float y1, float width, std::uint32_t color, float a) const;
    // `soft`: fades from the middle.
    void oval(Canvas& c, float cx, float cy, float rx, float ry, std::uint32_t color, float a, bool soft = false) const;
    // The part of a triangle's height from its foot at y to its top.
    void triangle(Canvas& c, float x0, float x1, float topX, float topY, float foot, std::uint32_t color,
                  float a) const;

    // Each pixel of a shape with its own shade of one color: `look` gives how much it covers and how light it is.
    void shaded(Canvas& c, float x0, float y0, float x1, float y1, std::uint32_t color,
                const std::function<std::pair<float, float>(float, float)>& look) const;

    // How painted trees are drawn: standing up, seen from the side, with a thin dark edge around each shape, lit from
    // the top left. They stand on (x, y).
    static constexpr float kEdgeLight = 0.36f;
    void footShadow(Canvas& c, float x, float y, float w) const;
    void trunk(Canvas& c, float x, float y, float height, float width) const;

    // A mass of leaves around (x, y). `egg`: how much narrower its top is. `ragged`: how uneven its edge.
    void foliage(Canvas& c, float x, float y, float rx, float ry, std::uint32_t leaf, std::uint32_t h, float ragged,
                 float egg = 0) const;

    // The greens stay close together, so a wood reads as one; what differs is the trees' shapes and sizes.
    std::uint32_t leafOf(const Mark& k, std::uint32_t dark, std::uint32_t light, std::uint32_t rare) const;

    void bush(Canvas& c, float x, float y, float w, std::uint32_t leaf, std::uint32_t h) const;

    void leafyTree(Canvas& c, const Mark& k) const;

    // A conifer: hanging boughs in tiers that widen to the foot.
    void conifer(Canvas& c, const Mark& k) const;

    // A palm: a bent trunk with drooping fronds.
    void palm(Canvas& c, const Mark& k, std::uint32_t leaf) const;

    // Rainforest: tall crowns close together, palms and undergrowth between.
    void jungleTree(Canvas& c, const Mark& k) const;

    // The savanna's tree: a flat top on a forked stem.
    void flatTree(Canvas& c, const Mark& k) const;

    // A mountain: one to three peaks, ridges running down from the highest, its left side lit and its foot lost in the
    // ground.
    void mountain(Canvas& c, const Mark& k) const;

    // A hill: a low round back or two, grass on it, with a few strokes down its shaded side.
    void hill(Canvas& c, const Mark& k) const;

    // Groves of one and of the other, with some of each among them.
    bool isConifer(const Mark& k, float stray) const;

    // Blades of grass or reeds from one foot, spreading to the top. `spread`: how far the outer ones lean.
    void blades(Canvas& c, float x, float y, int count, float wide, float high, float spread, std::uint32_t color,
                float a, std::uint32_t h) const;

    // Mostly tufts, close together in some places and none in others; seldom a bush or a stone.
    void grassMark(Canvas& c, const Mark& k) const;

    // Things of the dry lands: a shadow on light ground, a stone, a bare shrub, a clump of dry grass.
    void dryShadow(Canvas& c, float x, float y, float w) const;
    void dryStone(Canvas& c, float x, float y, float w, float h, std::uint32_t rock, std::uint32_t salt) const;
    void dryShrub(Canvas& c, float x, float y, float r, std::uint32_t twig, std::uint32_t h) const;
    // Blades fan out from the foot, the middle ones taller; dark ones behind, light ones on the left in front.
    void dryGrass(Canvas& c, float x, float y, float r, std::uint32_t h) const;
    // Baked earth heaped up by termites: a few steep lobes leaning on each other.
    void termiteMound(Canvas& c, float x, float y, float w, float h, std::uint32_t salt) const;

    // Trees stand in loose groups, with grass and little else between.
    void savannaMark(Canvas& c, const Mark& k) const;

    // ---- Farmland: blocks of land cut into fields of all sizes, bent so that nothing lines up.
    struct Vec {
        float x, y;
    };
    // A field by its place in its block. `h`: its own number.
    struct Plot {
        float x0, y0, x1, y1;
        std::uint32_t h;
    };
    struct Plots {
        std::array<Plot, 48> all;
        std::size_t count = 0;
        void add(const Plot& p) {
            if (count < all.size()) all[count++] = p;
        }
    };
    static constexpr float kBlockWide = 112, kBlockHigh = 88;
    static constexpr float kLongest = 1.8f, kNarrowest = 21; // a field's length by its width, and its least width

    // Cuts a block in two again and again, until no field is too long to be drawn from its middle.
    static Plots plotsOf(std::uint32_t h);

    // From the straight plan of the blocks to the map: turned, and bent gently, so no field is stretched.
    static constexpr float kNear = 66; // how far a spot and a field it draws can be apart on the plan
    static constexpr float kPlanCos = 0.940f, kPlanSin = 0.342f;
    Vec fromPlan(float u, float v) const;

    struct Field {
        std::array<Vec, 4> at; // its corners, clockwise from the top left
        std::uint32_t h;
        Vec spot(float u, float v) const { // a place in it, 0..1 across and down
            const float tx = at[0].x + (at[1].x - at[0].x) * u, ty = at[0].y + (at[1].y - at[0].y) * u;
            const float bx = at[3].x + (at[2].x - at[3].x) * u, by = at[3].y + (at[2].y - at[3].y) * u;
            return {tx + (bx - tx) * v, ty + (by - ty) * v};
        }
        // How far a place is inside one of its sides, in pixels.
        float inside(std::size_t side, float x, float y) const {
            const Vec a = at[side], b = at[(side + 1) % 4];
            const float dx = b.x - a.x, dy = b.y - a.y;
            return (dx * (y - a.y) - dy * (x - a.x)) / std::sqrt(dx * dx + dy * dy);
        }
        float side(std::size_t i) const {
            const Vec a = at[i], b = at[(i + 1) % 4];
            return std::hypot(b.x - a.x, b.y - a.y);
        }
    };

    // Whether the whole field lies on open farmland: off the beach, and clear of what stands on other terrains.
    bool hasRoom(const Field& f) const;

    void drawField(Canvas& c, const Field& f) const;

    // A small stack of hay: a steep dome, its straw hanging down.
    void haystack(Canvas& c, float x, float y, std::uint32_t h) const;

    // A small barn with its gable to the left and a thatched roof.
    void barn(Canvas& c, float x, float y, std::uint32_t h) const;

    // The spots of drawMarks go missing one by one toward a border, in this order: the lowest last.
    static float lateness(std::uint32_t h) { return unitOf(h * 48271u >> 7); }
    // Whether it's this spot that draws the field with this middle: of the nine around it, the last to go missing. So
    // whether there is a field is left to `plot`.
    bool drawsFieldAt(const Mark& k, const Vec& mid) const;

    void farmlandMark(Canvas& c, const Mark& k) const;

    // One plot of land: a field, or left as meadow, and what stands on it. Meadow only away from the borders, where
    // fields get fewer anyway.
    void plot(Canvas& c, const Field& f) const;

    // Reeds, some with brown heads: a dark clump behind and lighter stems before it.
    void reeds(Canvas& c, float x, float y, float s, std::uint32_t h) const;

    // A crooked stem with bare boughs, wider at its foot. Returns where it ends.
    std::pair<float, float> gnarled(Canvas& c, float x, float y, float high, float wide, bool bare,
                                    std::uint32_t h) const;

    // A swamp's tree: bare, or with leaves hanging down in strands.
    void swampTree(Canvas& c, float x, float y, const Mark& k) const;

    // A swamp too small for the ground to have water gets one pond, drawn whole, where there is most of the swamp.
    std::optional<Mark> pondNear(float x, float y) const;

    // The pond lies behind its spot, so that what stands before it is drawn over it.
    void smallPond(Canvas& c, const Mark& k) const;

    void swampMark(Canvas& c, const Mark& k) const;

    // A dune: a long back up from the left, a sharp crest winding down toward the viewer, and shade behind it.
    void dune(Canvas& c, float x, float y, float W, float H, std::uint32_t h) const;

    void cactus(Canvas& c, float x, float y, float h, std::uint32_t salt) const;

    // Toward a border the dunes are smaller and give way to stones and shrubs.
    void desertMark(Canvas& c, const Mark& k) const;

    // A rock tower with a flat top seen a little from above, steep layered walls and a skirt of scree. `W` is half its
    // top, `H` how high the top is.
    void tower(Canvas& c, float x, float y, float W, float H, std::uint32_t h) const;

    // A spire: a leaning column with narrow waists, and often a wider stone left on top.
    void spire(Canvas& c, float x, float y, float W, float H, std::uint32_t h) const;

    // Toward a border the towers get lower and give way to stones and shrubs.
    void badlandsMark(Canvas& c, const Mark& k) const;

    static constexpr std::uint32_t kColdShadow = 0x4d6f8c;
    // Whether a terrain really covers a spot, now that borders have wandered.
    bool lies(Ground ground, float x, float y) const;

    // A boulder with a lit top left and a dark right face; `snow` is how much of its top is covered (0..1).
    void boulder(Canvas& c, float x, float y, float r, std::uint32_t rock, std::uint32_t h, float snow,
                 std::uint32_t shadow) const;

    // A conifer of the cold: narrow, with gaps between its boughs, bent by the wind, and with snow lying on it or not.
    void coldConifer(Canvas& c, const Mark& k, float w, float h, float bend, bool snow) const;

    // A low shrub that the wind has pressed down toward the right: lumps of leaves, each lower than the last.
    void shrub(Canvas& c, float x, float y, float w, std::uint32_t leaf, std::uint32_t h) const;

    void tundraMark(Canvas& c, const Mark& k) const;

    // A drift: a long low back of snow, its right side in blue shade and its foot lost in the snow.
    void snowDrift(Canvas& c, const Mark& k) const;

    void snowMark(Canvas& c, const Mark& k) const;

    // A flat face with corners in order, lit by `light`, a little uneven.
    template <std::size_t N>
    void face(Canvas& c, const std::array<std::pair<float, float>, N>& at, std::uint32_t color, float light,
              std::uint32_t h) const {
        float x0 = at[0].first, x1 = x0, y0 = at[0].second, y1 = y0;
        for (const auto& [px, py] : at) {
            x0 = std::min(x0, px);
            x1 = std::max(x1, px);
            y0 = std::min(y0, py);
            y1 = std::max(y1, py);
        }
        shaded(c, x0 - 1, y0 - 1, x1 + 1, y1 + 1, color, [&](float px, float py) {
            float in = 9;
            for (std::size_t i = 0; i < N; ++i) {
                const auto& [ax, ay] = at[i];
                const auto& [bx, by] = at[(i + 1) % N];
                const float ex = bx - ax, ey = by - ay;
                in = std::min(in, (ex * (py - ay) - ey * (px - ax)) / std::max(0.001f, std::sqrt(ex * ex + ey * ey)));
            }
            const float low = (py - y0) / std::max(1.0f, y1 - y0); // darker toward its foot
            return std::pair{std::clamp(in + 0.6f, 0.0f, 1.0f),
                             light - 0.10f * low + (noise(h, px / 2.6f, py / 5) - 0.5f) * 0.12f};
        });
    }

    // A standing block of ice: a lit left face, a blue right one, a white broken top and a thin dark-blue edge.
    void iceBlock(Canvas& c, float x, float y, float w, float h, std::uint32_t id) const;

    void iceMark(Canvas& c, const Mark& k) const;

    // The middle of a small patch: little of the terrain a short way off on every side. It gets the one picture that
    // tells what the terrain is.
    bool aloneIn(const Mark& k) const;

    // Lava creeping down from (x, y), a dark crust along a dull glow. `foot`: where the slope ends and it turns aside,
    // `way`: to the left (-1) or right. It runs thinner as it goes and dries up before the terrain does.
    void lava(Canvas& c, const Mark& k, float x, float y, float foot, float way, float width, float length) const;

    // A volcano standing on (x, y): hollow sides up to an open crater, seen a little from above, its left side lit.
    void volcano(Canvas& c, const Mark& k, float W, float H, float mouth, bool hot) const;

    // A thin thread of smoke, drifting off with the wind.
    void smoke(Canvas& c, const Mark& k, float x, float y, float height) const;

    // A splinter of rock on (x, y): straight sides up to a broken tip, one face to the light and one away from it.
    void shard(Canvas& c, float x, float y, float w, float h, float lean, std::uint32_t rock, std::uint32_t salt) const;
    // One to three of them, leaning apart.
    void shards(Canvas& c, const Mark& k, float w, float h, std::uint32_t rock) const;

    // What fire or drought left of a tree: a short stem, splintered where it broke.
    void stump(Canvas& c, const Mark& k, float w, float h, std::uint32_t wood) const;

    void volcanicMark(Canvas& c, const Mark& k) const;

    // A dead tree: a crooked bare stem and a few broken boughs.
    void deadTree(Canvas& c, const Mark& k) const;

    // A boulder, or two halves of one: flat faces, the upper left ones lit.
    void boulder(Canvas& c, float x, float y, float rx, float ry, std::uint32_t rock, std::uint32_t salt) const;

    // The ribs of something big, half sunk in the dust.
    void ribs(Canvas& c, const Mark& k) const;

    void wastelandMark(Canvas& c, const Mark& k) const;

    // ---- Seen from straight above (world_paint_above.cpp): used when the map's `above` is set.
    static bool heightOf(Ground g); // hills and mountains, drawn all together by `heights`
    static std::pair<float, float> aboveSpacing(Ground ground, bool ink);
    void heights(Canvas& c, const std::vector<Mark>& marks) const;
    void crownShadow(Canvas& c, float x, float y, float r) const;
    void crown(Canvas& c, float x, float y, float r, std::uint32_t leaf, std::uint32_t h) const;
    void coniferCrown(Canvas& c, float x, float y, float r, std::uint32_t leaf, std::uint32_t h, float snow = 0) const;
    void palmCrown(Canvas& c, float x, float y, float r, std::uint32_t leaf, std::uint32_t h) const;
    void bareCrown(Canvas& c, float x, float y, float r, std::uint32_t wood, std::uint32_t shadow,
                   std::uint32_t h) const;
    void treetop(Canvas& c, const Mark& k, std::uint32_t leaf, float bushes) const;
    void inkCrown(Canvas& c, float x, float y, float r, std::uint32_t paper, std::uint32_t h) const;
    void inkConifer(Canvas& c, float x, float y, float r, std::uint32_t paper, std::uint32_t h) const;
    // The rest of what stands on the ground (world_paint_above_things.cpp), each around its middle (x, y).
    void topShadow(Canvas& c, float x, float y, float r, float tall, std::uint32_t color, float a) const;
    struct Stone {
        float flat = 0.3f;   // how much of it is a flat top, 0..1
        float tall = 0;      // pixels its shadow falls farther
        bool layers = false; // its sides are stepped
        float snow = 0;      // 0..1
        std::uint32_t shadow = 0x2a2014;
    };
    void topStone(Canvas& c, float x, float y, float r, std::uint32_t rock, std::uint32_t h, const Stone& of) const;
    void topHeap(Canvas& c, float x, float y, float r, std::uint32_t color, std::uint32_t h, float straw) const;
    void topVolcano(Canvas& c, float x, float y, float r, float mouth, std::uint32_t rock, bool hot,
                    std::uint32_t h) const;
    void topLava(Canvas& c, float x, float y, float turn, float width, float length, std::uint32_t h) const;
    void topDune(Canvas& c, float x, float y, float W, std::uint32_t sand, std::uint32_t dark, std::uint32_t h) const;
    void topTuft(Canvas& c, float x, float y, float r, std::uint32_t dark, std::uint32_t light, std::uint32_t h) const;
    void topStump(Canvas& c, float x, float y, float r, std::uint32_t wood, std::uint32_t h) const;
    void topCap(Canvas& c, float x, float y, float r, std::uint32_t color, std::uint32_t h, float peak,
                bool spots) const;
    void topShards(Canvas& c, float x, float y, float r, std::uint32_t rock, std::uint32_t h) const;
    void topSmoke(Canvas& c, float x, float y, float length, float wide, std::uint32_t color, float a,
                  std::uint32_t h) const;
    void inkTuft(Canvas& c, float x, float y, float r, std::uint32_t h, float a = 0.85f) const;
    void inkStone(Canvas& c, float x, float y, float r, float flat, std::uint32_t paper, std::uint32_t h) const;
    void inkVolcano(Canvas& c, float x, float y, float r, float mouth, std::uint32_t paper, std::uint32_t h) const;
    void inkPalm(Canvas& c, float x, float y, float r, std::uint32_t paper, std::uint32_t h) const;
    void inkBare(Canvas& c, float x, float y, float r, std::uint32_t h) const;
    void inkDune(Canvas& c, float x, float y, float W, std::uint32_t h) const;
    bool aboveInk(Canvas& c, const Mark& k) const; // false when the pen drawing is the same from there

    void paintedMark(Canvas& c, const Mark& k) const;

    void inkMark(Canvas& c, const Mark& k) const;

    const WorldPaint& m_;
    PaintRect r_;
    PathArt paths_;
    int c0_ = 0, r0_ = 0, w_ = 0, h_ = 0; // the cells around the piece
    std::vector<float> coast_;
    std::vector<int> landHere_, seaHere_;               // terrains near it
    std::array<std::vector<float>, kGroundCount> near_; // and how much of each, spread out
};

} // namespace dnd::paint

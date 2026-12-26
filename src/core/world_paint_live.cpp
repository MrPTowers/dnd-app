#include "core/world_paint_live.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace dnd {

PaintPatch paintPatch(const WorldPaint& map, const PaintRect& rect) {
    PaintPatch p;
    p.col = std::clamp(rect.x / kPaintCell, 0, map.cols);
    p.row = std::clamp(rect.y / kPaintCell, 0, map.rows);
    p.cols = std::clamp((rect.x + rect.w + kPaintCell - 1) / kPaintCell, p.col, map.cols) - p.col;
    p.rows = std::clamp((rect.y + rect.h + kPaintCell - 1) / kPaintCell, p.row, map.rows) - p.row;
    if (p.cols <= 0 || p.rows <= 0) return p;
    const auto cut = [&](int layer, const std::vector<std::uint8_t>& data) {
        std::vector<std::uint8_t> out;
        out.reserve(static_cast<std::size_t>(p.cols) * static_cast<std::size_t>(p.rows));
        for (int r = p.row; r < p.row + p.rows; ++r) {
            const auto from = data.begin() + static_cast<std::ptrdiff_t>(r) * map.cols + p.col;
            out.insert(out.end(), from, from + p.cols);
        }
        p.layers.emplace_back(layer, std::move(out));
    };
    cut(-1, map.land);
    for (int g = 0; g < kGroundCount; ++g)
        if (const auto& cover = map.covers[static_cast<std::size_t>(g)]; !cover.empty()) cut(g, cover);
    return p;
}

void applyPaintPatch(WorldPaint& map, const PaintPatch& p) {
    for (const auto& [layer, data] : p.layers) {
        auto& to = layer < 0 ? map.land : map.covers[static_cast<std::size_t>(layer)];
        if (to.empty()) to.assign(map.land.size(), 0);
        for (int r = 0; r < p.rows; ++r)
            std::copy_n(data.begin() + static_cast<std::ptrdiff_t>(r) * p.cols, p.cols,
                        to.begin() + static_cast<std::ptrdiff_t>(p.row + r) * map.cols + p.col);
    }
}

namespace {

// Half the size, each pixel the middle of four.
std::vector<std::uint8_t> halved(const std::vector<std::uint8_t>& from, int w, int h) {
    const int W = std::max(1, w / 2), H = std::max(1, h / 2);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(W) * static_cast<std::size_t>(H) * 4);
    const auto at = [&](int x, int y, int c) {
        return static_cast<unsigned>(from[(static_cast<std::size_t>(std::min(y, h - 1)) * static_cast<std::size_t>(w) +
                                           static_cast<std::size_t>(std::min(x, w - 1))) *
                                              4 +
                                          static_cast<std::size_t>(c)]);
    };
    std::size_t i = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            for (int c = 0; c < 4; ++c)
                out[i++] = static_cast<std::uint8_t>((at(2 * x, 2 * y, c) + at(2 * x + 1, 2 * y, c) +
                                                      at(2 * x, 2 * y + 1, c) + at(2 * x + 1, 2 * y + 1, c) + 2) /
                                                     4);
    return out;
}

} // namespace

LivePaint::LivePaint(const WorldPaint& map)
    : map_(map), cols_((map.width + kTile - 1) / kTile), rows_((map.height + kTile - 1) / kTile),
      dirty_(static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_), true), x_(map.width / 2.0),
      y_(map.height / 2.0) {
    thread_ = std::thread([this] { run(); });
}

LivePaint::~LivePaint() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

void LivePaint::changed(const WorldPaint& map, const PaintRect& rect) {
    if (rect.empty()) return;
    PaintPatch patch = paintPatch(map, rect);
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        patches_.push_back(std::move(patch));
        mark(rect);
    }
    wake_.notify_all();
}

void LivePaint::mark(const PaintRect& rect) {
    const int c1 = std::min(cols_ - 1, (rect.x + rect.w - 1) / kTile),
              r1 = std::min(rows_ - 1, (rect.y + rect.h - 1) / kTile);
    for (int r = std::max(0, rect.y / kTile); r <= r1; ++r)
        for (int c = std::max(0, rect.x / kTile); c <= c1; ++c)
            dirty_[static_cast<std::size_t>(r) * static_cast<std::size_t>(cols_) + static_cast<std::size_t>(c)] = true;
}

void LivePaint::repath(const WorldPaint& map, const std::vector<PaintRect>& where) {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        paths_ = {map.paths, map.regions};
        for (const PaintRect& r : where) mark(r);
    }
    wake_.notify_all();
}

void LivePaint::restyle(const WorldPaint& map) {
    WorldPaint style;
    style.look = map.look;
    style.coast = map.coast;
    style.rough = map.rough;
    style.blend = map.blend;
    style.townUnit = map.townUnit;
    style.above = map.above;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        style_ = std::move(style);
        dirty_.assign(dirty_.size(), true);
    }
    wake_.notify_all();
}

void LivePaint::lookAt(double x, double y) {
    const std::lock_guard<std::mutex> lock(mutex_);
    x_ = x;
    y_ = y;
}

std::vector<LivePaint::Tile> LivePaint::take() {
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(done_, {});
}

int LivePaint::waiting() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<int>(std::count(dirty_.begin(), dirty_.end(), true)) + (drawing_ ? 1 : 0);
}

int LivePaint::nearest() const {
    int best = -1;
    double least = 0;
    for (std::size_t i = 0; i < dirty_.size(); ++i) {
        if (!dirty_[i]) continue;
        const int n = static_cast<int>(i), row = n / cols_, col = n % cols_;
        const double dx = (col + 0.5) * kTile - x_, dy = (row + 0.5) * kTile - y_, d = dx * dx + dy * dy;
        if (best >= 0 && d >= least) continue;
        best = n;
        least = d;
    }
    return best;
}

void LivePaint::run() {
    std::unique_lock<std::mutex> lock(mutex_);
    for (;;) {
        wake_.wait(lock, [&] { return stop_ || nearest() >= 0; });
        if (stop_) return;
        const int tile = nearest();
        dirty_[static_cast<std::size_t>(tile)] = false;
        const auto patches = std::exchange(patches_, {});
        const auto style = std::exchange(style_, std::nullopt);
        auto paths = std::exchange(paths_, std::nullopt);
        drawing_ = true;
        lock.unlock();
        for (const auto& p : patches) applyPaintPatch(map_, p);
        if (paths) std::tie(map_.paths, map_.regions) = std::move(*paths);
        if (style) {
            map_.look = style->look;
            map_.coast = style->coast;
            map_.rough = style->rough;
            map_.blend = style->blend;
            map_.townUnit = style->townUnit;
            map_.above = style->above;
        }
        Tile t;
        t.rect = {tile % cols_ * kTile, tile / cols_ * kTile, kTile, kTile};
        t.rect.w = std::min(kTile, map_.width - t.rect.x);
        t.rect.h = std::min(kTile, map_.height - t.rect.y);
        t.level[0] = drawWorldPaint(map_, t.rect);
        for (std::size_t l = 1; l < t.level.size(); ++l)
            t.level[l] = halved(t.level[l - 1], std::max(1, t.rect.w >> (l - 1)), std::max(1, t.rect.h >> (l - 1)));
        lock.lock();
        drawing_ = false;
        done_.push_back(std::move(t));
    }
}

} // namespace dnd

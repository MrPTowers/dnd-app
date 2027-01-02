#include "core/stamp_pictures.h"

#include "core/city_lights.h"
#include "core/stamp_decoration.h"
#include "core/storage.h"
#include "core/world_map_file.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace dnd {

namespace {

std::size_t at(int x, int y, int w) {
    return (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4;
}

void toSepia(std::vector<std::uint8_t>& rgba) {
    const auto mix = [](double a, double b, double t) { return a + (b - a) * t; };
    for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) {
        const double g = std::pow((rgba[i] * 0.3 + rgba[i + 1] * 0.59 + rgba[i + 2] * 0.11) / 255, 0.8);
        constexpr double kDark[3] = {75, 44, 25}, kMid[3] = {160, 138, 114}, kLight[3] = {240, 223, 184};
        for (std::size_t c = 0; c < 3; ++c) {
            const double s = g < 0.5 ? mix(kDark[c], kMid[c], g * 2) : mix(kMid[c], kLight[c], g * 2 - 1);
            rgba[i + c] = static_cast<std::uint8_t>(std::lround(mix(s, rgba[i + c], 0.15)));
        }
    }
}

StampPicture drawUsual(const StampKey& key, const std::string& folder) {
    if (key.id.rfind(kOwnStamp, 0) == 0) {
        if (key.id.find("..") != std::string::npos) return {}; // only what's in the folder
        const auto bytes = readFile(folder + "/" + key.id.substr(std::char_traits<char>::length(kOwnStamp)));
        auto png = bytes ? decodePng(*bytes) : stamps::Model::Picture{};
        if (png.w <= 0) return {};
        if (key.ink) toSepia(png.rgba);
        StampPicture p = stampPicture(std::move(png.rgba), png.w, png.h, png.w / 100.0);
        while (p.level.size() > 1 && std::max(p.w, p.h) > 2048) { // larger than it's ever shown
            p.level.erase(p.level.begin());
            p.w = std::max(1, p.w / 2), p.h = std::max(1, p.h / 2);
            p.scale = p.w / 100.0;
        }
        return p;
    }
    if (key.id.rfind(kLetter, 0) == 0) {
        auto p = drawLetter(key.id, key.variant, key.scale);
        return stampPicture(std::move(p.rgba), p.w, p.h, key.scale);
    }
    if (key.id == kNumberList) {
        if (key.variant != 0 || key.tall <= 0) return {}; // only its text
        auto p =
            stamps::listPanel(key.length, static_cast<float>(key.tall)).draw(static_cast<float>(key.scale), key.ink);
        return stampPicture(std::move(p.rgba), p.w, p.h, key.scale);
    }
    const stamps::Stamp* s = findStamp(key.id);
    if (!s) return {};
    const auto scale = static_cast<float>(key.scale);
    stamps::Dress dress;
    dress.weather = key.weather;
    dress.night = key.night;
    dress.light = static_cast<stamps::Model::Finish::Light>(key.light);
    dress.windows = static_cast<float>(key.windows) / 100;
    dress.lantern = key.lantern;
    dress.bare = key.bare;
    dress.ground = key.ground;
    stamps::Model::Picture p =
        key.parts > 0 ? stamps::scaleBar(key.length, key.parts, key.color, key.variant).draw(scale, key.ink)
                      : s->draw(scale, key.ink, key.color, std::clamp(key.variant, 0, s->variants - 1), key.above,
                                static_cast<float>(key.turn) * 6.2831853f / kTurnSteps, dress);
    const PictureCorner corner{{static_cast<double>(p.left), static_cast<double>(p.top)}};
    StampPicture out = stampPicture(std::move(p.rgba), p.w, p.h, key.scale);
    if (key.lantern || key.light || key.night) out.corner = corner;
    return out;
}

constexpr double kSoftRoom = 15, kLongRoom = 6; // units around a shadow's picture, for its blurred edge

// What the stamp covers, blurred and in the color of shade.
StampPicture drawCast(const StampKey& key, const std::string& folder) {
    const StampPicture from = drawUsual(key, folder);
    if (from.w <= 0) return {};
    std::size_t l = 0; // a blurred one needs few pixels
    while (l + 1 < from.level.size() && from.scale / static_cast<double>(1 << l) > 2.5) ++l;
    const int fw = std::max(1, from.w >> l), fh = std::max(1, from.h >> l);
    const double scale = fw / from.wide(), room = key.cast == 1 ? kSoftRoom : kLongRoom;
    const int pad = static_cast<int>(std::lround(room * scale)), w = fw + 2 * pad, h = fh + 2 * pad;
    const auto spot = [](int x, int y, int wide) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(x);
    };
    std::vector<float> a(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0.0f), b(a.size());
    for (int y = 0; y < fh; ++y)
        for (int x = 0; x < fw; ++x)
            a[spot(x + pad, y + pad, w)] = static_cast<float>(from.level[l][at(x, y, fw) + 3]) / 255;
    // Three passes each way come close to a round blur, and together they don't reach past the room.
    const int reach = std::max(1, static_cast<int>(room * scale / 3.2));
    const auto blur = [&](std::vector<float>& in, std::vector<float>& out, int lines, int length, auto index) {
        for (int i = 0; i < lines; ++i) {
            float sum = 0;
            for (int n = 0; n < std::min(reach, length); ++n) sum += in[index(i, n)];
            for (int n = 0; n < length; ++n) {
                if (n + reach < length) sum += in[index(i, n + reach)];
                if (n - reach - 1 >= 0) sum -= in[index(i, n - reach - 1)];
                out[index(i, n)] = std::max(0.0f, sum) / static_cast<float>(2 * reach + 1);
            }
        }
        in.swap(out);
    };
    for (int pass = 0; pass < 3; ++pass) {
        blur(a, b, h, w, [&](int i, int n) { return spot(n, i, w); });
        blur(a, b, w, h, [&](int i, int n) { return spot(i, n, w); });
    }
    const std::uint32_t color = key.ink ? 0x5a3a22 : 0x17110c;
    const float strength = key.cast == 1 ? 0.85f : 0.5f;
    std::vector<std::uint8_t> rgba(a.size() * 4);
    for (std::size_t i = 0; i < a.size(); ++i) {
        for (std::size_t c = 0; c < 3; ++c) rgba[i * 4 + c] = static_cast<std::uint8_t>(color >> (16 - 8 * c) & 255);
        rgba[i * 4 + 3] = static_cast<std::uint8_t>(std::lround(std::min(1.0f, a[i]) * 255 * strength));
    }
    return stampPicture(std::move(rgba), w, h, scale);
}

StampPicture drawStamp(const StampKey& key, const std::string& folder) {
    if (key.cast > 0) return drawCast(key, folder);
    StampPicture p = drawUsual(key, folder);
    const auto* kind = findStamp(key.id);
    if (key.light > 0 && !(kind && (kind->build || kind->dressed))) // a flat one doesn't shine, but hides what does
        for (auto& level : p.level)
            for (std::size_t i = 0; i + 3 < level.size(); i += 4) level[i] = level[i + 1] = level[i + 2] = 0;
    return p;
}

void lay(std::uint8_t* to, const float* premultiplied) {
    const float a = premultiplied[3];
    for (int c = 0; c < 3; ++c)
        to[c] = static_cast<std::uint8_t>(
            std::clamp(premultiplied[c] * 255 + static_cast<float>(to[c]) * (1 - a) + 0.5f, 0.0f, 255.0f));
    to[3] = static_cast<std::uint8_t>(std::clamp(a * 255 + static_cast<float>(to[3]) * (1 - a) + 0.5f, 0.0f, 255.0f));
}

} // namespace

std::size_t StampPicture::bytes() const {
    std::size_t n = 0;
    for (const auto& l : level) n += l.size();
    return n;
}

std::string StampKey::text() const {
    std::string t = id;
    for (const long long v :
         {static_cast<long long>(variant), static_cast<long long>(color), static_cast<long long>(ink),
          static_cast<long long>(scale), static_cast<long long>(std::lround(length * 10)),
          static_cast<long long>(parts), static_cast<long long>(above), static_cast<long long>(turn),
          static_cast<long long>(tall)})
        t.append("|").append(std::to_string(v));
    for (const long long v :
         {static_cast<long long>(weather), static_cast<long long>(night), static_cast<long long>(light),
          static_cast<long long>(light > 0 ? windows : 0), static_cast<long long>(lantern),
          static_cast<long long>(bare), static_cast<long long>(cast), static_cast<long long>(ground)})
        t.append("|").append(std::to_string(v));
    return t;
}

namespace {
// The land under a stamp's lower half, in coarse steps so that stamps close together share a picture.
std::uint32_t landUnder(const MapStamp& s, const WorldPaint& land) {
    std::array<std::uint32_t, 3> sum{};
    std::uint32_t n = 0;
    for (const auto& [u, v] : {std::pair{0.2, 0.9}, {0.5, 0.9}, {0.8, 0.9}, {0.35, 0.65}, {0.65, 0.65}}) {
        const auto [x, y] = toMap(s, u * s.wide, v * s.tall);
        const std::uint32_t c = landColor(land, x, y);
        if (c == 0) continue;
        sum[0] += c >> 16 & 255, sum[1] += c >> 8 & 255, sum[2] += c & 255;
        ++n;
    }
    if (n == 0) return 0;
    std::uint32_t out = 0;
    for (const std::uint32_t q : sum) out = out << 8 | std::min(255u, (q / n + 6) / 12 * 12);
    return std::max(out, 1u);
}
} // namespace

StampKey stampKey(const MapStamp& s, PaintLook look, bool above, const MapScale& scale, double pixels,
                  const WorldPaint* land) {
    StampKey k;
    k.id = s.id;
    k.ink = look == PaintLook::Ink;
    if (s.own()) { // always at its own size
        k.ink = k.ink && !s.ownColors;
        return k;
    }
    k.variant = s.variant;
    const int most = isLight(s.id) ? 16 : 8; // those are tiny
    while (k.scale < most && k.scale < pixels * 0.95) k.scale *= 2;
    if (s.id.rfind(kLetter, 0) == 0) { // the same on every map
        k.ink = false;
        return k;
    }
    if (isNumberList(s)) {
        k.length = static_cast<float>(s.wide);
        k.tall = static_cast<int>(std::lround(s.tall));
        return k;
    }
    k.color = s.color;
    if (const auto* kind = findStamp(s.id); kind && kind->build) { // drawings stay as they are
        k.above = above;
        k.bare = s.shadow != MapStamp::Shadow::Usual;
    }
    if (const auto* kind = findStamp(s.id); kind && kind->onGround && land && !k.ink) k.ground = landUnder(s, *land);
    if (s.building()) k.turn = turnStep(s.turn);
    k.lantern = s.lantern;
    if (s.id == "scalebar") { // as long as round numbers make it
        k.parts = 4;
        k.length = 120;
        if (const auto bar = stamps::scaleBarFor(scale.unitsPerPixel, 120 * s.size); bar.parts > 0) {
            k.parts = bar.parts;
            k.length = static_cast<float>(bar.pixels / s.size);
        }
    }
    return k;
}

std::optional<StampKey> shadowKey(const MapStamp& s, PaintLook look, bool above, const MapScale& scale, double pixels) {
    if (s.shadow != MapStamp::Shadow::Soft && s.shadow != MapStamp::Shadow::Long) return std::nullopt;
    StampKey k = stampKey(s, look, above, scale, pixels);
    k.cast = s.shadow == MapStamp::Shadow::Soft ? 1 : 2;
    k.color = 0; // one serves all colors
    k.lantern = 0;
    k.scale = std::min(k.scale, 2);
    return k;
}

double shadowRoom(const MapStamp& s) { return s.shadow == MapStamp::Shadow::Soft ? kSoftRoom : kLongRoom; }

MapStamp shadowed(MapStamp s, double wide, double tall) {
    const double room = shadowRoom(s);
    fitPicture(s, wide - 2 * room, tall - 2 * room);
    return s;
}

StampPictures::StampPictures(int threads) {
    if (threads <= 0) threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 4);
    for (int i = 0; i < threads; ++i) threads_.emplace_back([this] { run(); });
}

StampPictures::~StampPictures() {
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    for (auto& t : threads_) t.join();
}

void StampPictures::setFolder(const std::string& path) {
    const std::lock_guard lock(mutex_);
    folder_ = path;
    ++era_;
    for (auto it = all_.begin(); it != all_.end();)
        it = it->first.rfind(kOwnStamp, 0) == 0 && it->second.picture ? all_.erase(it) : std::next(it);
}

std::shared_ptr<const StampPicture> StampPictures::ready(const StampKey& key, bool first) {
    const std::string name = key.text();
    const std::lock_guard lock(mutex_);
    auto [it, added] = all_.try_emplace(name);
    Entry& e = it->second;
    e.used = ++clock_;
    if (added) {
        e.key = key;
        queue_.insert(first ? queue_.end() : queue_.begin(), name);
        wake_.notify_one();
    } else if (first && !e.picture && !e.drawing && !queue_.empty() && queue_.back() != name) {
        if (const auto q = std::find(queue_.begin(), queue_.end(), name); q != queue_.end()) {
            queue_.erase(q);
            queue_.push_back(name);
        }
    }
    return e.picture;
}

std::shared_ptr<const StampPicture> StampPictures::get(const StampKey& key) {
    const std::string name = key.text();
    std::unique_lock lock(mutex_);
    for (;;) {
        Entry& e = all_[name];
        e.used = ++clock_;
        if (e.picture) return e.picture;
        if (!e.drawing) {
            e.key = key;
            e.drawing = true;
            queue_.erase(std::remove(queue_.begin(), queue_.end(), name), queue_.end());
            break;
        }
        done_.wait(lock);
    }
    const std::string folder = folder_;
    const int era = era_;
    lock.unlock();
    auto picture = std::make_shared<const StampPicture>(drawStamp(key, folder));
    lock.lock();
    finish(name, era, picture);
    return picture;
}

void StampPictures::finish(const std::string& name, int era, std::shared_ptr<const StampPicture> picture) {
    if (era != era_ && name.rfind(kOwnStamp, 0) == 0)
        all_.erase(name); // the file may be another one by now
    else {
        Entry& e = all_[name];
        e.picture = std::move(picture);
        e.drawing = false;
    }
    done_.notify_all();
}

int StampPictures::waiting() const {
    const std::lock_guard lock(mutex_);
    return static_cast<int>(std::count_if(all_.begin(), all_.end(), [](const auto& e) { return !e.second.picture; }));
}

void StampPictures::trim(std::size_t bytes) {
    const std::lock_guard lock(mutex_);
    std::size_t kept = 0;
    std::vector<std::pair<std::uint64_t, std::string>> old;
    for (const auto& [name, e] : all_)
        if (e.picture) {
            kept += e.picture->bytes();
            old.emplace_back(e.used, name);
        }
    if (kept <= bytes) return;
    std::sort(old.begin(), old.end());
    for (const auto& [used, name] : old) {
        const auto it = all_.find(name);
        kept -= it->second.picture->bytes();
        all_.erase(it);
        if (kept <= bytes * 3 / 4) return;
    }
}

void StampPictures::run() {
    std::unique_lock lock(mutex_);
    for (;;) {
        wake_.wait(lock, [this] { return stop_ || !queue_.empty(); });
        if (stop_) return;
        const std::string name = queue_.back();
        queue_.pop_back();
        Entry& e = all_[name];
        if (e.picture || e.drawing) continue;
        e.drawing = true;
        const StampKey key = e.key;
        const std::string folder = folder_;
        const int era = era_;
        lock.unlock();
        auto picture = std::make_shared<const StampPicture>(drawStamp(key, folder));
        lock.lock();
        finish(name, era, std::move(picture));
    }
}

StampPicture stampPicture(std::vector<std::uint8_t> rgba, int w, int h, double scale) {
    StampPicture p;
    if (w <= 0 || h <= 0) return p;
    p.w = w, p.h = h, p.scale = scale;
    p.level.push_back(std::move(rgba));
    while (w > 1 || h > 1) {
        const auto& from = p.level.back();
        const int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
        std::vector<std::uint8_t> to(static_cast<std::size_t>(nw) * static_cast<std::size_t>(nh) * 4);
        for (int y = 0; y < nh; ++y)
            for (int x = 0; x < nw; ++x) {
                unsigned sum[4] = {}; // colors weigh as much as they cover
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        const std::uint8_t* q = &from[at(std::min(w - 1, x * 2 + i), std::min(h - 1, y * 2 + j), w)];
                        for (int c = 0; c < 3; ++c) sum[c] += static_cast<unsigned>(q[c]) * q[3];
                        sum[3] += q[3];
                    }
                std::uint8_t* q = &to[at(x, y, nw)];
                if (sum[3] > 0)
                    for (int c = 0; c < 3; ++c) q[c] = static_cast<std::uint8_t>((sum[c] + sum[3] / 2) / sum[3]);
                q[3] = static_cast<std::uint8_t>((sum[3] + 2) / 4);
            }
        p.level.push_back(std::move(to));
        w = nw, h = nh;
    }
    // What can't be seen takes the color of what's beside it, or a dark line would show around it on the screen.
    for (std::size_t l = p.level.size() - 1; l-- > 0;) {
        auto& fine = p.level[l];
        const auto& coarse = p.level[l + 1];
        const int fw = std::max(1, p.w >> l), fh = std::max(1, p.h >> l), cw = std::max(1, p.w >> (l + 1)),
                  ch = std::max(1, p.h >> (l + 1));
        for (int y = 0; y < fh; ++y)
            for (int x = 0; x < fw; ++x)
                if (std::uint8_t* q = &fine[at(x, y, fw)]; q[3] == 0)
                    std::copy_n(&coarse[at(std::min(cw - 1, x / 2), std::min(ch - 1, y / 2), cw)], 3, q);
    }
    return p;
}

namespace {

// Lays a picture on a part of the map's. `spot`: where a place on the map lies in it, each way from 0 to 1; `shrink`:
// how many of its pixels go in one.
template <typename Spot>
void layPicture(std::vector<std::uint8_t>& rgba, const PaintRect& part, double k, const StampBox& box,
                const StampPicture& picture, double shrink, float opacity, const std::uint32_t* color,
                const Spot& spot) {
    const int x0 = std::max(part.x, static_cast<int>(std::floor(box.x0 * k)) - 1),
              x1 = std::min(part.x + part.w, static_cast<int>(std::ceil(box.x1 * k)) + 1),
              y0 = std::max(part.y, static_cast<int>(std::floor(box.y0 * k)) - 1),
              y1 = std::min(part.y + part.h, static_cast<int>(std::ceil(box.y1 * k)) + 1);
    if (x0 >= x1 || y0 >= y1) return;
    // The copy nearest to the size it's wanted at, never much smaller.
    const std::size_t l = std::min(picture.level.size() - 1,
                                   static_cast<std::size_t>(std::max(0.0, std::floor(std::log2(shrink) + 0.35))));
    const int w = std::max(1, picture.w >> l), h = std::max(1, picture.h >> l);
    const auto& from = picture.level[l];
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const auto [u, v] = spot((x + 0.5) / k, (y + 0.5) / k);
            const double px = u * w - 0.5, py = v * h - 0.5;
            if (px <= -1 || py <= -1 || px >= w || py >= h) continue;
            const int ix = static_cast<int>(std::floor(px)), iy = static_cast<int>(std::floor(py));
            const auto fx = static_cast<float>(px - ix), fy = static_cast<float>(py - iy);
            float sum[4] = {};
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 2; ++i) {
                    if (ix + i < 0 || iy + j < 0 || ix + i >= w || iy + j >= h) continue;
                    const std::uint8_t* q = &from[at(ix + i, iy + j, w)];
                    const float share = (i ? fx : 1 - fx) * (j ? fy : 1 - fy) * static_cast<float>(q[3]) / 255;
                    for (int c = 0; c < 3; ++c) sum[c] += share * static_cast<float>(q[c]) / 255;
                    sum[3] += share;
                }
            if (color)
                for (int c = 0; c < 3; ++c) sum[c] = sum[3] * static_cast<float>(*color >> (16 - 8 * c) & 255) / 255;
            if (opacity < 1)
                for (float& c : sum) c *= opacity;
            if (sum[3] > 0.002f) lay(&rgba[at(x - part.x, y - part.y, part.w)], sum);
        }
}

} // namespace

void placeStamp(std::vector<std::uint8_t>& rgba, const PaintRect& part, double k, const MapStamp& s,
                const StampPicture& picture, const std::uint32_t* color) {
    if (picture.w <= 0) return;
    MapStamp m = s; // as large as its picture says
    fitPicture(m, picture.wide(), picture.tall(), picture.corner);
    layPicture(rgba, part, k, stampBox(m), picture, picture.scale / (s.size * k), static_cast<float>(s.opacity), color,
               [&](double x, double y) {
                   const auto [u, v] = toDrawing(m, x, y);
                   return std::pair{u / m.wide, v / m.tall};
               });
}

void placeShadow(std::vector<std::uint8_t>& rgba, const PaintRect& part, double k, const MapStamp& s,
                 const StampPicture& picture, bool above) {
    if (picture.w <= 0) return;
    const auto c = shadowCorners(shadowed(s, picture.wide(), picture.tall()), shadowRoom(s), above);
    StampBox box{c[0].first, c[0].second, c[0].first, c[0].second};
    for (const auto& [x, y] : c) {
        box.x0 = std::min(box.x0, x), box.x1 = std::max(box.x1, x);
        box.y0 = std::min(box.y0, y), box.y1 = std::max(box.y1, y);
    }
    // Along its top and down its side.
    const double ax = c[1].first - c[0].first, ay = c[1].second - c[0].second, bx = c[3].first - c[0].first,
                 by = c[3].second - c[0].second, area = ax * by - ay * bx;
    if (std::fabs(area) < 1e-9) return;
    layPicture(rgba, part, k, box, picture, picture.scale / (s.size * k), static_cast<float>(s.opacity), nullptr,
               [&](double x, double y) {
                   const double dx = x - c[0].first, dy = y - c[0].second;
                   return std::pair{(dx * by - dy * bx) / area, (ax * dy - ay * dx) / area};
               });
}

std::vector<BorderPart> drawMapBorder(int width, int height, PaintLook look, const MapBorder& border) {
    std::vector<BorderPart> out;
    if (border.style < 0 || border.style >= stamps::kBorders) return out;
    const float unit = static_cast<float>(std::min(width, height)) / 300;
    const stamps::Sheet sheet = stamps::mapBorder(static_cast<float>(width) / unit, static_cast<float>(height) / unit,
                                                  border.color, border.style);
    const auto pixels = [&](float units) { return static_cast<int>(std::ceil(units * unit)); };
    // The corners are deeper than the sides, and belong to the strips above and below.
    const int deep = pixels(border.style == 1 ? 34.0f : 14.0f), side = pixels(stamps::kBorderWide + 1.5f);
    for (const PaintRect& r :
         {PaintRect{0, 0, width, deep}, PaintRect{0, height - deep, width, deep},
          PaintRect{0, deep, side, height - 2 * deep}, PaintRect{width - side, deep, side, height - 2 * deep}})
        out.push_back({r, sheet.draw(unit, look == PaintLook::Ink, {r.x, r.y, r.w, r.h}).rgba});
    return out;
}

void drawOverPaint(std::vector<std::uint8_t>& rgba, int width, int height, double k, const WorldPaint& map,
                   const std::vector<MapStamp>& all, const std::vector<MapLabel>& labels, const MapBorder& border,
                   const MapScale& scale, StampPictures& pictures, const MapDress& dress) {
    const PaintRect whole{0, 0, width, height};
    struct Laid {
        MapStamp at;
        std::optional<std::uint32_t> color;
    };
    std::vector<Laid> city, over; // what the weather and the night change, and what's written over it
    const auto letters = [](std::vector<Laid>& to, std::vector<Letter> more) {
        for (Letter& l : more) to.push_back({std::move(l.at), l.color});
    };
    const bool plain = dress.weather == Weather::Plain && !dress.night;
    const auto order = stampOrder(all);
    for (const std::size_t i : order) {
        const MapStamp& s = all[i];
        if (isNumberList(s)) continue;
        // A scale bar belongs to the map, not to the city.
        const bool drawing = s.id == "scalebar" || s.id == "compass" || takesText(s.id);
        auto& to = !plain && drawing ? over : city;
        to.push_back({s, {}});
        const std::size_t first = to.size();
        letters(to, stampLetters(s, map.look, scale));
        for (std::size_t n = first; n < to.size(); ++n) to[n].at.opacity = s.opacity;
    }
    for (const std::size_t i : order) letters(over, nameLetters(all[i], map.townUnit, map.look));
    for (const MapLabel& l : labels) letters(over, labelLetters(l, map.look));
    for (const std::size_t i : order)
        if (isNumberList(all[i])) {
            over.push_back({all[i], {}});
            letters(over, listLetters(all[i], all, map.look));
        }
    const auto keyOf = [&](const Laid& l, int light) {
        StampKey key = stampKey(l.at, map.look, map.above, scale, l.at.size * k, &map);
        if (key.id.rfind(kLetter, 0) == 0) return key;
        key.weather = dress.weather;
        key.light = light;
        key.night = dress.night && (isLight(key.id) || key.lantern != 0 || light > 0);
        if (light > 0) {
            key.weather = Weather::Plain; // it changes nothing about the light
            const double share = l.at.windows == MapStamp::Windows::Lit    ? 1
                                 : l.at.windows == MapStamp::Windows::Dark ? 0
                                                                           : dress.windows;
            key.windows = static_cast<int>(std::lround(share * 100));
        }
        return key;
    };
    const auto shadow = [&](std::vector<std::uint8_t>& to, const MapStamp& s) {
        if (const auto key = shadowKey(s, map.look, map.above, scale, s.size * k))
            placeShadow(to, whole, k, s, *pictures.get(*key), map.above);
    };
    const auto lay = [&](std::vector<std::uint8_t>& to, const std::vector<Laid>& laid, int light) {
        for (const Laid& l : laid) pictures.ready(keyOf(l, light)); // all threads draw
        for (const Laid& l : laid) {
            if (light == 0) shadow(to, l.at);
            placeStamp(to, whole, k, l.at, *pictures.get(keyOf(l, light)), l.color ? &*l.color : nullptr);
        }
    };
    lay(rgba, city, 0);
    if (!plain) {
        std::vector<std::uint8_t> shining, falling;
        if (dress.night) {
            shining.assign(rgba.size(), 0);
            falling.assign(rgba.size(), 0);
            lay(shining, city, 1);
            lay(falling, city, 2);
        }
        const double unit = (map.townUnit > 0 ? map.townUnit : 3) * k;
        weatherOver(rgba, shining, falling, width, height, unit, dress.weather, dress.night, map.look == PaintLook::Ink,
                    map.above);
    }
    const auto usual = [&](const Laid& l) { return stampKey(l.at, map.look, map.above, scale, l.at.size * k, &map); };
    for (const Laid& l : over) pictures.ready(usual(l));
    for (const Laid& l : over) {
        shadow(rgba, l.at);
        placeStamp(rgba, whole, k, l.at, *pictures.get(usual(l)), l.color ? &*l.color : nullptr);
    }
    for (const BorderPart& part : drawMapBorder(width, height, map.look, border))
        for (int y = 0; y < part.rect.h; ++y)
            for (int x = 0; x < part.rect.w; ++x) {
                const std::uint8_t* q = &part.rgba[at(x, y, part.rect.w)];
                if (q[3] == 0) continue;
                const float a = static_cast<float>(q[3]) / 255;
                const float c[4] = {static_cast<float>(q[0]) / 255 * a, static_cast<float>(q[1]) / 255 * a,
                                    static_cast<float>(q[2]) / 255 * a, a};
                dnd::lay(&rgba[at(part.rect.x + x, part.rect.y + y, width)], c);
            }
}

} // namespace dnd

#include "core/map_names.h"

#include "core/stamps.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace dnd {

namespace {

constexpr std::uint32_t kInk = 0x3a2216, kPaper = 0xf2e4c0;
constexpr const char *kFont = "fell-caps", *kNumberFont = "cinzel";

// The list, in units: its letters are 10 high.
constexpr double kText = 10, kRow = 13, kTitle = 13, kEdge = 11, kDisc = 5.4, kToName = 4, kBetween = 12;

double wideOf(const std::string& text, const std::string& font, double size) {
    if (trim(text).empty()) return 0;
    MapLabel l;
    l.text = text, l.font = font, l.size = size;
    return labelLine(l).long_;
}

void write(std::vector<Letter>& out, const std::string& text, const std::string& font, double size, double midX,
           double midY, std::uint32_t color, std::optional<std::uint32_t> outline = {}) {
    MapLabel l;
    l.text = text, l.font = font, l.size = size;
    l.x = midX, l.y = midY;
    l.color = color;
    l.outlineWide = outline ? 9 : 0;
    l.outline = outline;
    auto more = labelLetters(l, PaintLook::Painted);
    std::move(more.begin(), more.end(), std::back_inserter(out));
}

void disc(std::vector<Letter>& out, int number, double x, double y, double r) {
    out.push_back(discLetter(x, y, r, kInk));
    out.push_back(discLetter(x, y, r * 0.86, kPaper));
    const std::string text = std::to_string(number);
    write(out, text, kNumberFont, r * (text.size() < 2 ? 1.35 : text.size() < 3 ? 1.12 : 0.82), x, y, kInk);
}

struct Listed {
    std::vector<std::string> names; // in the order of their numbers
    std::vector<double> wide;       // of each column
    std::size_t rows = 0;
    double title = 0, top = 0; // how wide the title is; where the rows begin
};
Listed listed(const MapStamp& list, const std::vector<MapStamp>& all) {
    Listed out;
    for (const std::size_t i : numbered(all)) out.names.push_back(buildingName(all[i]));
    const std::size_t columns = std::min(static_cast<std::size_t>(std::clamp(list.columns, 1, kMostColumns)),
                                         std::max<std::size_t>(1, out.names.size()));
    out.rows = (out.names.size() + columns - 1) / columns;
    for (std::size_t i = 0; i < out.names.size(); ++i) {
        if (i % out.rows == 0) out.wide.push_back(0);
        out.wide.back() = std::max(out.wide.back(), 2 * kDisc + kToName + wideOf(out.names[i], kFont, kText));
    }
    out.title = wideOf(list.text, kNumberFont, kTitle);
    out.top = kEdge + (out.title > 0 ? kTitle * 1.5 : 0);
    return out;
}

} // namespace

std::string buildingName(const MapStamp& s) {
    if (std::string name = trim(s.name); !name.empty()) return name;
    const auto* kind = findStamp(s.id);
    return kind ? kind->name : "Building";
}

std::vector<std::size_t> numbered(const std::vector<MapStamp>& all) {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].number > 0) out.push_back(i);
    std::stable_sort(out.begin(), out.end(),
                     [&](std::size_t a, std::size_t b) { return all[a].number < all[b].number; });
    return out;
}

void giveNumber(std::vector<MapStamp>& all, std::size_t which, const WorldPaint& map) {
    int last = 0;
    for (const MapStamp& s : all) last = std::max(last, s.number);
    all[which].number = last + 1;
    tidyNumbers(all, map);
}

std::pair<double, double> listCorner(const MapStamp& list, const WorldPaint& map) {
    const StampBox b = stampBox(list);
    return {b.midX() > map.width / 2.0 ? b.x1 : b.x0, b.midY() > map.height / 2.0 ? b.y1 : b.y0};
}

void tidyNumbers(std::vector<MapStamp>& all, const WorldPaint& map) {
    auto order = numbered(all);
    std::stable_partition(order.begin(), order.end(), [&](std::size_t i) { return !all[i].hidden; });
    for (std::size_t n = 0; n < order.size(); ++n) all[order[n]].number = static_cast<int>(n) + 1;
    for (MapStamp& s : all) {
        if (!isNumberList(s)) continue;
        const Listed l = listed(s, all);
        double wide = l.title;
        if (!l.wide.empty()) {
            double columns = kBetween * static_cast<double>(l.wide.size() - 1);
            for (const double w : l.wide) columns += w;
            wide = std::max(wide, columns);
        }
        // Whole units, as its picture is drawn.
        const double w = std::ceil(std::max(wide, 40.0) + 2 * kEdge),
                     h = std::ceil(l.top + kRow * static_cast<double>(std::max<std::size_t>(1, l.rows)) + kEdge - 3);
        const auto corner = listCorner(s, map);
        s.wide = w, s.tall = h;
        s.x = corner.first + (corner.first > s.x ? -w : w) / 2 * s.size;
        s.y = corner.second + (corner.second > s.y ? -h : h) / 2 * s.size;
    }
}

void moveNumber(std::vector<MapStamp>& all, int from, int to, const WorldPaint& map) {
    auto order = numbered(all);
    const int count = static_cast<int>(order.size());
    if (from < 1 || from > count) return;
    to = std::clamp(to, 1, count);
    const std::size_t moved = order[static_cast<std::size_t>(from - 1)];
    order.erase(order.begin() + (from - 1));
    order.insert(order.begin() + (to - 1), moved);
    for (std::size_t n = 0; n < order.size(); ++n) all[order[n]].number = static_cast<int>(n) + 1;
    tidyNumbers(all, map);
}

MapStamp newNumberList(const std::vector<MapStamp>& all, const WorldPaint& map) {
    MapStamp s;
    s.id = kNumberList;
    s.layer = kHighestLayer;
    s.wide = s.tall = 0;
    s.size = std::clamp((map.townUnit > 0 ? map.townUnit : 3) * 1.5, kSmallestStamp, kLargestStamp);
    std::vector<MapStamp> with = all;
    with.push_back(s);
    for (;;) { // as many columns as it takes to fit
        tidyNumbers(with, map);
        s = with.back();
        if (s.columns >= kMostColumns || s.tall * s.size < map.height * 0.8) break;
        ++with.back().columns;
    }
    const double room = std::min(map.width, map.height) * 0.03;
    s.size =
        std::max(kSmallestStamp, std::min({s.size, (map.height - 2 * room) / s.tall, (map.width - 2 * room) / s.wide}));
    s.x = map.width - room - s.wide / 2 * s.size;
    s.y = room + s.tall / 2 * s.size;
    return s;
}

double numberDisc(double townUnit) { return std::clamp(townUnit * 6.5, 10.0, 60.0); }

std::vector<Letter> nameLetters(const MapStamp& s, double townUnit, PaintLook look) {
    std::vector<Letter> out;
    if (!s.building() || (!s.showName && s.number <= 0)) return out;
    const double unit = townUnit > 0 ? townUnit : s.size;
    const StampBox box = solidBox(s);
    if (s.showName && !trim(s.name).empty()) {
        MapLabel l = newLabel("town");
        l.text = trim(s.name);
        l.size = std::clamp(unit * 9, 14.0, 90.0);
        l.outlineWide = 7;
        l.x = box.midX(), l.y = box.y1 + l.size * 0.45;
        out = labelLetters(l, look);
    }
    if (s.number > 0) disc(out, s.number, box.midX(), box.midY(), numberDisc(unit));
    return out;
}

std::vector<Letter> listLetters(const MapStamp& list, const std::vector<MapStamp>& all, PaintLook look) {
    std::vector<Letter> out;
    const Listed l = listed(list, all);
    const bool bare = list.variant != 0;
    const LabelStyle style = labelStyle("town");
    const bool ink = look == PaintLook::Ink;
    const std::uint32_t color = bare ? (ink ? style.inkColor : style.color) : kInk;
    std::optional<std::uint32_t> outline;
    if (bare) outline = ink ? style.inkOutline : style.outline;
    if (l.title > 0)
        write(out, trim(list.text), kNumberFont, kTitle, list.wide / 2, kEdge + kTitle * 0.45, color, outline);
    double x = kEdge;
    for (std::size_t c = 0; c < l.wide.size(); ++c) {
        for (std::size_t r = 0; r < l.rows; ++r) {
            const std::size_t i = c * l.rows + r;
            if (i >= l.names.size()) break;
            const double y = l.top + kRow * (static_cast<double>(r) + 0.5) - 1.5;
            disc(out, static_cast<int>(i) + 1, x + kDisc, y, kDisc);
            const double wide = wideOf(l.names[i], kFont, kText);
            write(out, l.names[i], kFont, kText, x + 2 * kDisc + kToName + wide / 2, y, color, outline);
        }
        x += l.wide[c] + kBetween;
    }
    for (Letter& n : out) { // from the box to the map
        const auto [mx, my] = toMap(list, n.at.x, n.at.y);
        n.at.x = mx, n.at.y = my;
        n.at.size *= list.size;
        n.at.turn += list.turn;
    }
    return out;
}

bool anyHidden(const std::vector<MapStamp>& all) {
    return std::any_of(all.begin(), all.end(),
                       [](const MapStamp& s) { return s.hidden && (s.number > 0 || (s.showName && !s.name.empty())); });
}

std::vector<MapStamp> forPlayers(std::vector<MapStamp> all, const WorldPaint& map) {
    for (MapStamp& s : all)
        if (s.hidden) {
            s.name.clear(), s.note.clear();
            s.showName = false;
            s.number = 0;
        }
    tidyNumbers(all, map);
    return all;
}

std::vector<MapPlace> buildingPlaces(const std::vector<MapStamp>& all) {
    std::vector<MapPlace> out;
    // A building that's there for its battle map alone and has no name takes the battle map's.
    const auto battleName = [&](const MapStamp& s) {
        const std::string file = s.battles.front().substr(s.battles.front().rfind('/') + 1);
        const std::string base = file.substr(0, file.rfind('.'));
        std::string name = base;
        const auto taken = [&](const MapPlace& p) { return p.name == name; };
        for (int n = 2; std::any_of(out.begin(), out.end(), taken); ++n)
            name = std::string(base).append(" ").append(std::to_string(n));
        return name;
    };
    const auto add = [&](const MapStamp& s) {
        const StampBox box = solidBox(s);
        MapPlace p;
        const bool battleOnly = s.number <= 0 && (s.note.empty() || trim(s.name).empty());
        p.name = battleOnly && trim(s.name).empty() ? battleName(s) : buildingName(s);
        std::replace(p.name.begin(), p.name.end(), '|', '/'); // it parts the block's fields
        p.at = {box.midX(), box.midY()};
        p.note = s.note;
        p.number = s.number;
        p.hidden = s.hidden || battleOnly;
        p.battles = s.battles;
        out.push_back(std::move(p));
    };
    for (const std::size_t i : numbered(all)) add(all[i]);
    for (const MapStamp& s : all)
        if (s.number <= 0 && ((!s.note.empty() && !trim(s.name).empty()) || (s.building() && !s.battles.empty())))
            add(s);
    return out;
}

} // namespace dnd

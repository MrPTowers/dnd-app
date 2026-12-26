#include "core/city_scale.h"

#include "core/text.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dnd {

bool isTownStamp(const std::string& id) {
    static constexpr std::array kTowns = {"village", "town", "city", "castle", "port"};
    return std::any_of(kTowns.begin(), kTowns.end(), [&](const char* t) { return id == t; });
}

std::vector<TownStamp> townStamps(const WorldMapFile& map) {
    std::vector<TownStamp> out;
    if (map.paint.townUnit > 0) return out;
    std::vector<const MapStamp*> stamps;
    for (const MapStamp& s : map.stamps)
        if (isTownStamp(s.id) || !s.note.empty()) out.push_back({s.note, s.wide * s.size}), stamps.push_back(&s);
    for (const MapLabel& l : map.labels) {
        if (l.note.empty()) continue;
        const std::string note = toLower(l.note);
        if (std::any_of(out.begin(), out.end(), [&](const TownStamp& t) { return toLower(t.note) == note; })) continue;
        std::size_t best = stamps.size();
        double least = 0;
        for (std::size_t i = 0; i < stamps.size(); ++i) {
            const double far = std::hypot(stamps[i]->x - l.x, stamps[i]->y - l.y);
            if (!out[i].note.empty() || far > out[i].wide * 1.5 || (best < stamps.size() && far >= least)) continue;
            best = i, least = far;
        }
        if (best < stamps.size())
            out[best].note = l.note;
        else
            out.push_back({l.note, 0});
    }
    return out;
}

double townShare(const std::vector<TownStamp>& towns, const std::string& note) {
    const std::string wanted = toLower(note);
    double own = 0;
    std::vector<double> others;
    for (const TownStamp& t : towns) {
        if (t.wide <= 0) continue;
        if (own <= 0 && !wanted.empty() && toLower(t.note) == wanted)
            own = t.wide;
        else
            others.push_back(t.wide);
    }
    if (own <= 0 || others.empty()) return 1;
    std::sort(others.begin(), others.end());
    const std::size_t half = others.size() / 2;
    const double middle = others.size() % 2 ? others[half] : (others[half - 1] + others[half]) / 2;
    return std::clamp(own / middle, 0.5, 1.5);
}

double cityFeet(Settlement kind, double share) {
    static constexpr std::array kFeet = {1500.0, 3000.0, 6000.0, 10000.0}; // village, town, city, capital
    return std::round(kFeet[static_cast<std::size_t>(kind)] * share / 100) * 100;
}

} // namespace dnd

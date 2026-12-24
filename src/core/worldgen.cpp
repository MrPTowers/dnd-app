#include "core/worldgen.h"

#include <sstream>

#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace dnd {

// ---- Encounters ------------------------------------------------------------------------------

std::vector<const Monster*> monstersForBiome(const std::vector<const Monster*>& pool, const std::string& biome) {
    std::vector<const Monster*> out;
    for (const auto* m : pool) {
        if (m->xp <= 0) continue;
        if (biome.empty()) {
            out.push_back(m);
            continue;
        }
        if (std::any_of(m->environments.begin(), m->environments.end(),
                        [&biome](const std::string& e) { return e == biome || e == "any"; }))
            out.push_back(m);
    }
    return out;
}

GeneratedEncounter generateEncounter(const std::vector<const Monster*>& pool, const EncounterRequest& request,
                                     Rng& rng) {
    GeneratedEncounter best;
    const auto candidates = monstersForBiome(pool, request.biome);
    if (candidates.empty() || request.partyLevels.empty()) return best;
    const auto empty = rateEncounter(request.partyLevels, {}, request.edition);
    const auto& t = empty.thresholds;
    const int tier = std::clamp(request.difficulty, 0, static_cast<int>(t.size()) - 1);
    const int low = t[static_cast<std::size_t>(tier)];
    const int high = tier + 1 < static_cast<int>(t.size()) ? t[static_cast<std::size_t>(tier) + 1] - 1 : low * 3 / 2;
    const int target = (low + high) / 2;

    double bestDistance = 1e18;
    for (int attempt = 0; attempt < 300; ++attempt) {
        // Leader: anything whose XP alone doesn't blow the budget.
        std::vector<const Monster*> leaders;
        for (const auto* m : candidates)
            if (m->xp <= high) leaders.push_back(m);
        if (leaders.empty()) break;
        const Monster* leader = leaders[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(leaders.size()) - 1))];
        GeneratedEncounter e;
        e.groups.push_back({leader, 1});
        // Sometimes a group of the same monster, sometimes minions of a lower CR.
        const int style = rng.uniform(0, 2);
        if (style == 1) {
            e.groups[0].count = rng.uniform(2, 6);
        } else if (style == 2) {
            std::vector<const Monster*> minions;
            for (const auto* m : candidates)
                if (m != leader && m->xp * 4 <= leader->xp) minions.push_back(m);
            if (!minions.empty())
                e.groups.push_back(
                    {minions[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(minions.size()) - 1))],
                     rng.uniform(2, 6)});
        }
        std::vector<int> xp;
        for (const auto& g : e.groups)
            for (int i = 0; i < g.count; ++i) xp.push_back(g.monster->xp);
        e.rating = rateEncounter(request.partyLevels, xp, request.edition);
        const int adjusted = e.rating.adjustedXp;
        const double distance = adjusted >= low && adjusted <= high ? std::abs(adjusted - target) * 0.001
                                                                    : 1000.0 + std::abs(adjusted - target);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = e;
            if (distance < 1000.0 && rng.uniform(0, 2) == 0) break; // in range: good enough, keep variety
        }
    }
    return best;
}

// ---- Weather -----------------------------------------------------------------------------------

namespace {

int seasonIndex(const std::string& season) {
    const std::string s = toLower(season);
    if (s.find("winter") != std::string::npos) return 0;
    if (s.find("spring") != std::string::npos) return 1;
    if (s.find("summer") != std::string::npos) return 2;
    if (s.find("monsoon") != std::string::npos || s.find("rain") != std::string::npos) return 3;
    if (s.find("fall") != std::string::npos || s.find("autumn") != std::string::npos) return 4;
    return 1;
}

int climateIndex(const std::string& climate) {
    for (std::size_t i = 0; i < kClimates.size(); ++i)
        if (equalsIgnoreCase(kClimates[i], climate)) return static_cast<int>(i);
    return 0;
}

// Typical temperature (0..6) and chance of rain (0..100) per climate and season
// (winter, spring, summer, monsoon, fall).
struct Norm {
    int temperature;
    int rain;
};
constexpr Norm kNorms[7][5] = {
    {{1, 30}, {3, 40}, {4, 30}, {3, 70}, {2, 40}}, // temperate
    {{0, 20}, {0, 25}, {1, 30}, {1, 40}, {0, 25}}, // arctic
    {{4, 30}, {5, 40}, {5, 50}, {5, 85}, {4, 50}}, // tropical
    {{3, 3}, {4, 5}, {6, 2}, {5, 15}, {4, 5}},     // desert
    {{0, 35}, {2, 40}, {3, 35}, {2, 60}, {1, 40}}, // mountain
    {{2, 45}, {3, 45}, {4, 35}, {3, 80}, {3, 50}}, // coastal
    {{2, 50}, {3, 55}, {5, 50}, {4, 90}, {3, 60}}, // swamp
};

int drift(int value, int target, int lo, int hi, Rng& rng) {
    const int roll = rng.uniform(1, 6);
    int next = value;
    if (roll <= 2)
        next += target > value ? 1 : target < value ? -1 : 0; // pull toward normal
    else if (roll == 3)
        next -= 1;
    else if (roll == 4)
        next += 1;
    return std::clamp(next, lo, hi);
}

} // namespace

std::string Weather::summary() const {
    static const char* temps[] = {"Frigid", "Cold", "Cool", "Mild", "Warm", "Hot", "Scorching"};
    static const char* winds[] = {"calm", "light wind", "strong wind", "gale"};
    const bool snow = temperature <= 1;
    static const char* rain[] = {"no rain", "light rain", "heavy rain", "thunderstorm"};
    static const char* snowfall[] = {"no snow", "light snow", "heavy snow", "blizzard"};
    // Clamped on its own line: inside the brackets of (snow ? snowfall : rain)[...], GCC reads an unset index.
    const int fall = std::clamp(precipitation, 0, 3);
    std::string s = std::string(temps[std::clamp(temperature, 0, 6)]) + ", " + winds[std::clamp(wind, 0, 3)] + ", " +
                    (snow ? snowfall : rain)[fall];
    if (fog) s += ", fog";
    return s;
}

std::vector<std::string> Weather::effects() const {
    std::vector<std::string> out;
    if (temperature == 0)
        out.emplace_back("Extreme cold: without cold-weather gear, DC 10 CON save each hour or gain exhaustion.");
    if (temperature == 6)
        out.emplace_back("Extreme heat: without water, DC 5 CON save each hour (+1 per hour) or gain exhaustion.");
    if (wind >= 2)
        out.emplace_back("Strong wind: disadvantage on ranged weapon attacks and Perception checks relying on hearing; "
                         "open flames go out.");
    if (wind == 3) out.emplace_back("Gale: flying creatures must land; travel by sail or air is dangerous.");
    if (precipitation >= 2)
        out.emplace_back("Heavy precipitation: lightly obscured; disadvantage on Perception checks relying on sight; "
                         "fires are extinguished.");
    if (precipitation == 3)
        out.emplace_back(temperature <= 1 ? "Blizzard: heavily obscured beyond 30 ft.; travel at half speed."
                                          : "Thunderstorm: lightning risk on high ground; travel at half speed.");
    if (fog) out.emplace_back("Fog: heavily obscured beyond 60 ft. (lightly obscured within).");
    if (out.empty()) out.emplace_back("No mechanical effects.");
    return out;
}

Weather startWeather(const std::string& climate, const std::string& season, Rng& rng) {
    const Norm n = kNorms[climateIndex(climate)][seasonIndex(season)];
    Weather w;
    w.temperature = std::clamp(n.temperature + rng.uniform(-1, 1), 0, 6);
    w.wind = rng.uniform(0, 3) == 0 ? 2 : rng.uniform(0, 1);
    w.precipitation = rng.uniform(1, 100) <= n.rain ? rng.uniform(1, 2) : 0;
    w.fog = w.precipitation <= 1 && w.wind == 0 && rng.uniform(1, 6) == 1;
    return w;
}

Weather nextWeather(const Weather& previous, const std::string& climate, const std::string& season, Rng& rng) {
    const Norm n = kNorms[climateIndex(climate)][seasonIndex(season)];
    Weather w;
    w.temperature = drift(previous.temperature, n.temperature, 0, 6, rng);
    w.wind = drift(previous.wind, 1, 0, 3, rng);
    const bool wet = rng.uniform(1, 100) <= n.rain;
    w.precipitation =
        wet ? std::clamp(previous.precipitation + rng.uniform(0, 1), 1, 3) : std::max(0, previous.precipitation - 2);
    if (w.precipitation == 3 && rng.uniform(1, 2) == 1) w.precipitation = 2; // storms don't last
    w.fog = w.precipitation <= 1 && w.wind == 0 && rng.uniform(1, 6) <= 2;
    return w;
}

// ---- Names, hooks, rumors ------------------------------------------------------------------------

const std::string& WorldLists::pick(const std::string& list, Rng& rng) const {
    static const std::string empty;
    const auto it = lists.find(list);
    if (it == lists.end() || it->second.empty()) return empty;
    return it->second[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(it->second.size()) - 1))];
}

WorldLists parseWorldLists(std::istream& in) {
    WorldLists out;
    std::string line, section;
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#') continue;
        if (t.front() == '[' && t.back() == ']') {
            section = toLower(t.substr(1, t.size() - 2));
            continue;
        }
        if (!section.empty()) out.lists[section].push_back(t);
    }
    return out;
}

WorldLists loadWorldLists(const std::string& path) {
    std::ifstream in(path);
    return in ? parseWorldLists(in) : WorldLists{};
}

std::string tavernName(const WorldLists& lists, Rng& rng) {
    return "The " + lists.pick("tavern adjective", rng) + " " + lists.pick("tavern noun", rng);
}

std::string settlementName(const WorldLists& lists, Rng& rng) {
    return lists.pick("settlement prefix", rng) + lists.pick("settlement suffix", rng);
}

PlotHook plotHook(const WorldLists& lists, Rng& rng) {
    return {lists.pick("hook patron", rng), lists.pick("hook task", rng), lists.pick("hook twist", rng)};
}

std::string weatherToString(const Weather& w) {
    return std::to_string(w.temperature) + "," + std::to_string(w.wind) + "," + std::to_string(w.precipitation) + "," +
           (w.fog ? "1" : "0");
}

std::optional<Weather> weatherFromString(const std::string& text) {
    int v[4];
    char c1 = 0, c2 = 0, c3 = 0;
    std::istringstream in(text);
    if (!(in >> v[0] >> c1 >> v[1] >> c2 >> v[2] >> c3 >> v[3]) || c1 != ',' || c2 != ',' || c3 != ',')
        return std::nullopt;
    if (v[0] < 0 || v[0] > 6 || v[1] < 0 || v[1] > 3 || v[2] < 0 || v[2] > 3 || v[3] < 0 || v[3] > 1)
        return std::nullopt;
    Weather w;
    w.temperature = v[0];
    w.wind = v[1];
    w.precipitation = v[2];
    w.fog = v[3] == 1;
    return w;
}

} // namespace dnd

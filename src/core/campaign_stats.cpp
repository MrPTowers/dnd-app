#include "core/campaign_stats.h"

#include "core/character.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>

namespace dnd {

using json = nlohmann::json;

std::string statsToJson(const CampaignStats& stats) {
    json chars = json::object();
    for (const auto& [name, s] : stats)
        chars[name] = {{"rolls", s.rolls},           {"nat20", s.nat20}, {"nat1", s.nat1},    {"damage", s.damage},
                       {"biggestHit", s.biggestHit}, {"kills", s.kills}, {"goldCp", s.goldCp}};
    return json{{"version", 1}, {"characters", chars}}.dump(2);
}

CampaignStats statsFromJson(const std::string& text) {
    CampaignStats out;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("characters") || !j["characters"].is_object()) return out;
    for (const auto& [name, v] : j["characters"].items()) {
        if (!v.is_object()) continue;
        CharacterStats s;
        const auto num = [&v](const char* key) {
            return v.contains(key) && v[key].is_number() ? v[key].get<long long>() : 0LL;
        };
        s.rolls = static_cast<int>(num("rolls"));
        s.nat20 = static_cast<int>(num("nat20"));
        s.nat1 = static_cast<int>(num("nat1"));
        s.damage = static_cast<int>(num("damage"));
        s.biggestHit = static_cast<int>(num("biggestHit"));
        s.kills = static_cast<int>(num("kills"));
        s.goldCp = num("goldCp");
        out[name] = s;
    }
    return out;
}

bool recordRoll(CampaignStats& stats, const std::string& rollText, const std::vector<std::string>& characters) {
    const auto colon = rollText.find(": ");
    if (colon == std::string::npos) return false;
    const std::string who = rollText.substr(0, colon);
    if (std::find(characters.begin(), characters.end(), who) == characters.end()) return false;
    const std::string rest = rollText.substr(colon + 2);
    const auto labelEnd = rest.find(": ");
    const std::string label = labelEnd == std::string::npos ? "" : rest.substr(0, labelEnd);
    const auto eq = rest.rfind(" = ");
    if (eq == std::string::npos) return false; // no result yet (a roll sent to TaleSpire)
    CharacterStats& s = stats[who];
    bool counted = false;
    if (rest.find("d20") != std::string::npos) {
        ++s.rolls;
        const int nat = naturalD20(rest);
        if (nat == 20) ++s.nat20;
        if (nat == 1) ++s.nat1;
        counted = true;
    }
    if (rollKind(label) == "damage") {
        const int total = std::atoi(rest.c_str() + eq + 3);
        if (total > 0) {
            s.damage += total;
            s.biggestHit = std::max(s.biggestHit, total);
            counted = true;
        }
    }
    return counted;
}

long long coinsInCopper(int cp, int sp, int ep, int gp, int pp) {
    return cp + 10LL * sp + 50LL * ep + 100LL * gp + 1000LL * pp;
}

std::string statsPageJson(const CampaignStats& stats) {
    json out = json::array();
    for (const auto& [name, s] : stats)
        out.push_back({{"name", name},
                       {"nat20", s.nat20},
                       {"nat1", s.nat1},
                       {"damage", s.damage},
                       {"biggestHit", s.biggestHit},
                       {"kills", s.kills},
                       {"gold", s.goldCp / 100}});
    return out.dump();
}

} // namespace dnd

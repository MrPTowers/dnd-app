#include "core/player_view.h"

#include <nlohmann/json.hpp>

namespace dnd {

int healthLevel(int hp, int maxHp) {
    if (hp <= 0) return 4;
    if (maxHp <= 0 || hp >= maxHp) return 0;
    if (hp * 4 <= maxHp) return 3;
    if (hp * 2 <= maxHp) return 2;
    return 1;
}

std::string healthDescriptor(int hp, int maxHp) {
    static const char* names[] = {"Healthy", "Wounded", "Bloodied", "Near death", "Down"};
    return names[healthLevel(hp, maxHp)];
}

std::string playerFacingName(const Combatant& c) { return c.playerName.empty() ? c.name : c.playerName; }

PlayerView buildPlayerView(const Encounter& encounter) {
    PlayerView view;
    view.combat = encounter.started();
    view.round = encounter.round();
    const auto& all = encounter.combatants();
    view.entries.reserve(all.size());
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Combatant& c = all[i];
        if (!c.isPlayer && c.companionOf.empty() && c.visibility == 2) continue; // hidden from the players
        PlayerViewEntry e;
        e.id = c.id;
        e.name = playerFacingName(c);
        e.current = view.combat && static_cast<int>(i) == encounter.activeIndex();
        e.player = c.isPlayer || !c.companionOf.empty(); // the party's side: companions aren't targets
        e.lair = c.isLair;
        if (!c.isLair && (c.isPlayer || !c.companionOf.empty() || c.visibility == 0)) {
            e.healthLevel = healthLevel(c.hp, c.maxHp);
            e.health = healthDescriptor(c.hp, c.maxHp);
            e.down = c.hp <= 0;
            if (c.isPlayer && e.down) {
                e.deathSuccesses = c.deathSuccesses;
                e.deathFailures = c.deathFailures;
            }
            for (std::size_t k = 0; k < kConditionNames.size(); ++k)
                if (c.hasCondition(k)) e.conditions.emplace_back(kConditionNames[k]);
        }
        if (e.current) view.current = e.name;
        view.entries.push_back(std::move(e));
    }
    // Up next: the next combatant after the current one that still takes turns.
    if (view.combat && !all.empty()) {
        const int n = static_cast<int>(all.size());
        for (int step = 1; step < n; ++step) {
            const Combatant& c = all[static_cast<std::size_t>((encounter.activeIndex() + step) % n)];
            if (!c.isDefeated() && (c.isPlayer || c.visibility != 2)) {
                view.upNext = playerFacingName(c);
                break;
            }
        }
    }
    return view;
}

std::string playerViewJson(const PlayerView& view, const std::string& handoutUrl) {
    nlohmann::json j;
    j["combat"] = view.combat;
    j["round"] = view.round;
    j["current"] = view.current;
    j["upNext"] = view.upNext;
    if (view.handoutTitle.empty())
        j["handout"] = nullptr;
    else if (!view.handoutText.empty())
        j["handout"] = {{"title", view.handoutTitle}, {"url", ""}, {"text", view.handoutText}};
    else
        j["handout"] = {{"title", view.handoutTitle}, {"url", handoutUrl}};
    if (view.journeyShown) {
        nlohmann::json path = nlohmann::json::array();
        for (const auto& [x, y] : view.journey.path) path.push_back({x, y});
        j["journey"] = {{"title", view.journey.title},
                        {"url", handoutUrl},
                        {"path", path},
                        {"party", {view.journey.partyX, view.journey.partyY}}};
    } else {
        j["journey"] = nullptr;
    }
    j["entries"] = nlohmann::json::array();
    for (const auto& e : view.entries)
        j["entries"].push_back({{"id", e.id},
                                {"name", e.name},
                                {"current", e.current},
                                {"player", e.player},
                                {"lair", e.lair},
                                {"down", e.down},
                                {"health", e.health},
                                {"level", e.healthLevel},
                                {"conditions", e.conditions},
                                {"deathSaves", {e.deathSuccesses, e.deathFailures}}});
    return j.dump();
}

} // namespace dnd

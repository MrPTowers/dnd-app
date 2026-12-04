#include "core/session.h"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace dnd {

using nlohmann::json;

namespace {
json combatantJson(const Combatant& c) {
    json timers = json::array();
    for (const auto& t : c.timers)
        timers.push_back(
            {{"condition", t.condition}, {"rounds", t.rounds}, {"anchor", t.anchorId}, {"atEnd", t.atEnd}});
    return {{"id", c.id},
            {"tempHp", c.tempHp},
            {"concentrating", c.concentrating},
            {"concentrationNote", c.concentrationNote},
            {"conSave", c.conSave},
            {"reactionUsed", c.reactionUsed},
            {"legendaryActions", c.legendaryActions},
            {"legendaryActionsUsed", c.legendaryActionsUsed},
            {"legendaryResistances", c.legendaryResistances},
            {"legendaryResistancesUsed", c.legendaryResistancesUsed},
            {"isLair", c.isLair},
            {"playerName", c.playerName},
            {"visibility", c.visibility},
            {"companionOf", c.companionOf},
            {"companionName", c.companionName},
            {"deathSuccesses", c.deathSuccesses},
            {"deathFailures", c.deathFailures},
            {"taleSpireId", c.taleSpireId},
            {"hpTracked", c.hpTracked},
            {"timers", timers},
            {"effects", effectsJson(c.effects)},
            {"name", c.name},
            {"initiativeModifier", c.initiativeModifier},
            {"initiative", c.initiative},
            {"tieBreak", c.tieBreak},
            {"maxHp", c.maxHp},
            {"hp", c.hp},
            {"armorClass", c.armorClass},
            {"isPlayer", c.isPlayer},
            {"conditions", c.conditions},
            {"monster", c.monster},
            {"xp", c.xp}};
}

Combatant combatantFrom(const json& j) {
    Combatant c;
    c.id = j.value("id", 0);
    c.name = j.value("name", std::string("?"));
    c.initiativeModifier = j.value("initiativeModifier", 0);
    c.initiative = j.value("initiative", 0);
    c.tieBreak = j.value("tieBreak", 0);
    c.maxHp = std::max(1, j.value("maxHp", 1));
    c.hp = std::clamp(j.value("hp", c.maxHp), 0, c.maxHp);
    c.armorClass = j.value("armorClass", 10);
    c.isPlayer = j.value("isPlayer", false);
    c.conditions = j.value("conditions", 0u);
    c.monster = j.value("monster", std::string());
    c.xp = std::max(0, j.value("xp", 0));
    c.tempHp = std::max(0, j.value("tempHp", 0));
    c.concentrating = j.value("concentrating", false);
    c.concentrationNote = j.value("concentrationNote", std::string());
    c.conSave = j.value("conSave", 0);
    c.taleSpireId = j.value("taleSpireId", std::string());
    c.hpTracked = j.value("hpTracked", true);
    c.reactionUsed = j.value("reactionUsed", false);
    c.legendaryActions = std::max(0, j.value("legendaryActions", 0));
    c.legendaryActionsUsed = std::clamp(j.value("legendaryActionsUsed", 0), 0, c.legendaryActions);
    c.legendaryResistances = std::max(0, j.value("legendaryResistances", 0));
    c.legendaryResistancesUsed = std::clamp(j.value("legendaryResistancesUsed", 0), 0, c.legendaryResistances);
    c.isLair = j.value("isLair", false);
    c.playerName = j.value("playerName", std::string());
    c.visibility = std::clamp(j.value("visibility", 0), 0, 2);
    c.companionOf = j.value("companionOf", std::string());
    c.companionName = j.value("companionName", std::string());
    c.deathSuccesses = std::clamp(j.value("deathSuccesses", 0), 0, 3);
    c.deathFailures = std::clamp(j.value("deathFailures", 0), 0, 3);
    if (j.contains("effects")) c.effects = effectsFromJson(j["effects"]);
    if (j.contains("timers") && j["timers"].is_array())
        for (const auto& t : j["timers"]) {
            if (!t.is_object()) continue;
            ConditionTimer timer;
            timer.condition = t.value("condition", std::size_t{0});
            timer.rounds = std::max(1, t.value("rounds", 1));
            timer.anchorId = t.value("anchor", 0);
            timer.atEnd = t.value("atEnd", true);
            if (timer.condition < kConditionNames.size()) c.timers.push_back(timer);
        }
    return c;
}
} // namespace

std::string combatantsToJson(const std::vector<Combatant>& combatants) {
    json list = json::array();
    for (const Combatant& c : combatants) list.push_back(combatantJson(c));
    return list.dump();
}

std::string sessionToJson(const SessionState& state) {
    json history = json::array();
    for (const HistoryRecord& h : state.history)
        history.push_back({{"time", h.time},
                           {"icon", h.icon},
                           {"tool", h.tool},
                           {"text", h.text},
                           {"page", h.pageId},
                           {"hidden", h.hidden}});
    json combatants = json::array();
    for (const Combatant& c : state.encounter.combatants()) combatants.push_back(combatantJson(c));
    const json j = {
        {"version", kSessionFormatVersion},
        {"history", history},
        {"encounter",
         {{"combatants", combatants}, {"round", state.encounter.round()}, {"active", state.encounter.activeIndex()}}}};
    return j.dump(2);
}

std::optional<SessionState> sessionFromJson(const std::string& text) {
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return std::nullopt;
    SessionState state;
    try {
        for (const json& h : j.value("history", json::array()))
            state.history.push_back({h.value("time", ""), h.value("icon", ""), h.value("tool", ""), h.value("text", ""),
                                     h.value("page", "home"), h.value("hidden", false)});
        if (j.contains("encounter") && j["encounter"].is_object()) {
            const json& e = j["encounter"];
            std::vector<Combatant> combatants;
            for (const json& c : e.value("combatants", json::array()))
                if (c.is_object()) combatants.push_back(combatantFrom(c));
            state.encounter.restore(std::move(combatants), e.value("round", 0), e.value("active", -1));
        }
    } catch (const json::exception&) {
        return std::nullopt;
    }
    return state;
}

} // namespace dnd

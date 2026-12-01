#include "core/session.h"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace dnd {

using nlohmann::json;

namespace {
json combatantJson(const Combatant& c) {
    return {{"id", c.id},
            {"name", c.name},
            {"initiativeModifier", c.initiativeModifier},
            {"initiative", c.initiative},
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
    c.maxHp = std::max(1, j.value("maxHp", 1));
    c.hp = std::clamp(j.value("hp", c.maxHp), 0, c.maxHp);
    c.armorClass = j.value("armorClass", 10);
    c.isPlayer = j.value("isPlayer", false);
    c.conditions = j.value("conditions", 0u);
    c.monster = j.value("monster", std::string());
    c.xp = std::max(0, j.value("xp", 0));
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

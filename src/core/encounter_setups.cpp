#include "core/encounter_setups.h"

#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <set>

namespace dnd {

using json = nlohmann::json;

int EncounterSetup::monsterCount() const {
    int n = 0;
    for (const auto& m : monsters) n += m.count;
    return n;
}

std::vector<int> EncounterSetup::monsterXp() const {
    std::vector<int> out;
    for (const auto& m : monsters) out.insert(out.end(), static_cast<std::size_t>(std::max(0, m.count)), m.xp);
    return out;
}

bool EncounterSetup::add(const SetupMonster& m, int count) {
    if (m.key.empty() || count <= 0) return false;
    for (auto& existing : monsters)
        if (existing.key == m.key) {
            existing.count = std::min(99, existing.count + count);
            return true;
        }
    SetupMonster added = m;
    added.count = std::clamp(count, 1, 99);
    monsters.push_back(added);
    return true;
}

std::string encounterSetupsPath(const std::string& folder) {
    return (folder.empty() ? std::string() : folder + "/") + "DnD Toolbox/Encounter setups.json";
}

std::string newSetupId(const std::vector<EncounterSetup>& setups) {
    std::set<std::string> used;
    for (const auto& s : setups) used.insert(s.id);
    for (int n = 1;; ++n)
        if (!used.count("s" + std::to_string(n))) return "s" + std::to_string(n);
}

std::string uniqueSetupName(const std::vector<EncounterSetup>& setups, const std::string& name) {
    const std::string base = trim(name).empty() ? std::string("Encounter") : trim(name);
    const auto taken = [&setups](const std::string& n) {
        return std::any_of(setups.begin(), setups.end(),
                           [&n](const EncounterSetup& s) { return toLower(s.name) == toLower(n); });
    };
    if (!taken(base)) return base;
    for (int n = 2;; ++n)
        if (!taken(base + " " + std::to_string(n))) return base + " " + std::to_string(n);
}

std::vector<EncounterSetup> parseEncounterSetups(const std::string& text, std::string* error) {
    std::vector<EncounterSetup> out;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("setups") || !j["setups"].is_array()) {
        if (error) *error = "not an encounter setups file";
        return out;
    }
    try {
        for (const auto& s : j["setups"]) {
            if (!s.is_object()) continue;
            EncounterSetup setup;
            setup.id = s.value("id", std::string());
            setup.name = trim(s.value("name", std::string()));
            setup.notes = s.value("notes", std::string());
            for (const auto& m : s.value("monsters", json::array())) {
                if (!m.is_object()) continue;
                SetupMonster monster;
                monster.key = m.value("key", std::string());
                monster.name = m.value("name", std::string());
                monster.challenge = m.value("cr", std::string());
                monster.xp = std::max(0, m.value("xp", 0));
                const int count = std::clamp(m.value("count", 1), 1, 99);
                if (monster.name.empty()) monster.name = monster.key.substr(0, monster.key.find('|'));
                setup.add(monster, count);
            }
            if (setup.name.empty()) continue;
            if (setup.id.empty() ||
                std::any_of(out.begin(), out.end(), [&setup](const EncounterSetup& o) { return o.id == setup.id; }))
                setup.id = newSetupId(out);
            out.push_back(std::move(setup));
        }
    } catch (const json::exception& e) {
        if (error) *error = e.what();
        return {};
    }
    return out;
}

std::string encounterSetupsJson(const std::vector<EncounterSetup>& setups) {
    json list = json::array();
    for (const auto& s : setups) {
        json monsters = json::array();
        for (const auto& m : s.monsters)
            monsters.push_back(
                {{"key", m.key}, {"name", m.name}, {"cr", m.challenge}, {"xp", m.xp}, {"count", m.count}});
        list.push_back({{"id", s.id}, {"name", s.name}, {"notes", s.notes}, {"monsters", monsters}});
    }
    return json{{"version", 1}, {"setups", list}}.dump(1);
}

int mergeEncounterSetups(std::vector<EncounterSetup>& into, const std::vector<EncounterSetup>& incoming) {
    int added = 0;
    for (EncounterSetup s : incoming) {
        s.id = newSetupId(into);
        s.name = uniqueSetupName(into, s.name);
        into.push_back(std::move(s));
        ++added;
    }
    return added;
}

} // namespace dnd

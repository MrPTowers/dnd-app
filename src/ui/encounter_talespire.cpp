// Encounter page: following TaleSpire's initiative through the Symbiote (matching minis to monsters, the turn queue)
// and the creature data the Symbiote is sent.

#include "ui/encounter_page_internal.h"

#include "core/ability_scores.h"
#include "core/bestiary.h"
#include "core/campaign.h"
#include "core/dice_roller.h"
#include "core/difficulty.h"
#include "core/effect_table.h"
#include "core/encounter.h"
#include "core/loot.h"
#include "core/note.h"
#include "core/player_view.h"
#include "core/reorganize.h" // detectWorldFolder
#include "core/statblock.h"
#include "core/storage.h"
#include "core/talespire.h"
#include "core/talespire_follow.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/markdown_view.h"
#include "ui/monsters.h"
#include "ui/shortcuts.h"
#include "ui/symbiote.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace MyApp {

namespace enc {

std::string matchesPath() { return dnd::userFile("talespire_matches.txt"); }

std::string lowerName(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Monster picked for a TaleSpire name (lowercase base name -> monster key), remembered across runs.
std::map<std::string, std::string>& taleSpireMatches() {
    static std::map<std::string, std::string> matches = [] {
        std::map<std::string, std::string> m;
        if (const auto text = dnd::readTextFile(matchesPath())) {
            std::istringstream in(*text);
            std::string line;
            while (std::getline(in, line)) {
                const auto tab = line.find('\t');
                if (tab != std::string::npos && tab > 0) m[line.substr(0, tab)] = dnd::trim(line.substr(tab + 1));
            }
        }
        return m;
    }();
    return matches;
}

void rememberMatch(const std::string& name, const std::string& key) {
    auto& matches = taleSpireMatches();
    matches[lowerName(dnd::baseCreatureName(name))] = key;
    std::string text;
    for (const auto& [n, k] : matches) text.append(n).append("\t").append(k).append("\n");
    dnd::writeFileAtomic(matchesPath(), text);
}

bool needsMonster(const dnd::Combatant& c) {
    return !c.taleSpireId.empty() && !c.isPlayer && c.monster.empty() && !c.hpTracked;
}

dnd::Rng& followRng() {
    static dnd::Rng rng;
    return rng;
}

// Gives a combatant a monster's stats: HP average or rolled (the Add monster setting), AC, XP...
void applyMonster(EncounterPageState& s, dnd::Combatant& c, const dnd::Monster& m) {
    c.monster = m.key();
    c.maxHp = m.hitPoints;
    if (s.rollHp)
        if (const auto dice = dnd::DiceExpression::parse(m.hitDice))
            c.maxHp = std::max(1, dice->roll(followRng()).total);
    c.hp = c.maxHp;
    c.hpTracked = true;
    c.initiativeModifier = m.initiativeBonus;
    c.armorClass = m.armorClass;
    c.xp = m.xp;
    c.conSave = MonsterSaveBonus(m, 2);
    c.legendaryActions = m.legendaryActions;
    c.legendaryResistances = m.legendaryResistances;
}

// The monster for a TaleSpire name: remembered pick, else a monster with that (base) name.
const dnd::Monster* monsterForName(const std::string& name) {
    const std::string base = dnd::baseCreatureName(name);
    const auto& matches = taleSpireMatches();
    if (const auto it = matches.find(lowerName(base)); it != matches.end())
        if (const dnd::Monster* m = FindMonster(it->second)) return m;
    if (const dnd::Monster* m = FindMonsterByName(base)) return m;
    return base != name ? FindMonsterByName(name) : nullptr;
}

const dnd::PartyMember* partyMemberForName(const std::string& name) {
    const std::string wanted = lowerName(name);
    for (const auto& m : campaigns().party)
        if (lowerName(m.name) == wanted) return &m;
    for (const auto& m : campaigns().party) { // "Elara" for "Elara Moonwhisper", or the reverse
        const std::string full = lowerName(m.name);
        if (full.rfind(wanted + " ", 0) == 0 || wanted.rfind(full + " ", 0) == 0) return &m;
    }
    return nullptr;
}

dnd::Combatant combatantForTurn(EncounterPageState& s, const dnd::TaleSpireTurn& turn) {
    dnd::Combatant c;
    c.name = turn.name;
    c.taleSpireId = turn.id;
    if (turn.pc) {
        c.isPlayer = true;
        if (const dnd::PartyMember* m = partyMemberForName(turn.name)) {
            c.maxHp = c.hp = m->maxHp;
            c.armorClass = m->armorClass;
            c.initiativeModifier = m->initiativeModifier;
        } else {
            c.hpTracked = false; // a PC that isn't in the party: TaleSpire only
        }
        return c;
    }
    if (const dnd::Monster* m = monsterForName(turn.name))
        applyMonster(s, c, *m);
    else
        c.hpTracked = false; // "Pick monster" on the Encounter page or in the Symbiote
    return c;
}

// TaleSpire's initiative changed: add new minis, reorder, and move the turn to match.
void applyTaleSpireQueue(EncounterPageState& s, const std::vector<dnd::TaleSpireTurn>& queue, int activeItem) {
    dnd::Encounter& e = s.encounter;
    std::vector<dnd::Combatant> combatants = e.combatants();
    const int activeId = e.activeIndex() >= 0 ? combatants[static_cast<std::size_t>(e.activeIndex())].id : 0;
    auto result = dnd::followTaleSpire(combatants, queue, activeItem);
    if (!result.missing.empty()) {
        std::vector<std::string> added;
        for (const std::size_t q : result.missing) {
            const int id = e.add(combatantForTurn(s, queue[q]));
            if (const dnd::Combatant* c = e.find(id)) added.push_back(c->name);
        }
        combatants = e.combatants();
        result = dnd::followTaleSpire(combatants, queue, activeItem);
        std::string names;
        for (const auto& n : added) names += (names.empty() ? "" : ", ") + n;
        logEvent(s, "From TaleSpire: " + names);
    }
    // Keep the current turn while reordering, then step to TaleSpire's turn.
    int keep = -1;
    for (std::size_t i = 0; i < combatants.size(); ++i)
        if (combatants[i].id == activeId) keep = static_cast<int>(i);
    e.restore(combatants, e.started() ? e.round() : 0, keep);
    if (result.activeIndex < 0) return; // TaleSpire's current turn isn't a creature we follow
    if (!e.started()) {
        e.restore(e.combatants(), 1, result.activeIndex);
        s.summary.reset();
        logEvent(s, "Combat starts (following TaleSpire)");
        logTurn(s);
        return;
    }
    if (e.activeIndex() == result.activeIndex) return;
    // One step forward or back goes through the normal turn change (timers, reactions, rounds).
    dnd::Encounter probe = e;
    probe.nextTurn();
    if (probe.activeIndex() == result.activeIndex) {
        advanceTurn(s);
        return;
    }
    probe = e;
    probe.previousTurn();
    if (probe.activeIndex() == result.activeIndex) {
        e.previousTurn();
        return;
    }
    // A jump (TaleSpire skipped ahead or a defeated creature's turn): wrapping counts a round.
    const int round = e.round() + (result.activeIndex < e.activeIndex() ? 1 : 0);
    e.restore(e.combatants(), round, result.activeIndex);
    logTurn(s);
}

void pickMonsterFor(EncounterPageState& s, int id, const dnd::Monster& m) {
    dnd::Combatant* c = s.encounter.find(id);
    if (!c) return;
    rememberMatch(c->name, m.key());
    // Every unmatched mini with the same base name gets it too ("Big Bad 1", "Big Bad 2").
    const std::string base = lowerName(dnd::baseCreatureName(c->name));
    for (auto& other : s.encounter.combatants())
        if (needsMonster(other) && lowerName(dnd::baseCreatureName(other.name)) == base) applyMonster(s, other, m);
    Toast(c->name + " is a " + m.name + " (remembered for next time)", ToastKind::Success);
}

std::vector<const dnd::Monster*> searchMonsters(const std::string& query, std::size_t limit) {
    std::vector<const dnd::Monster*> found;
    const std::string q = lowerName(dnd::trim(query));
    if (q.empty()) return found;
    for (const dnd::Monster* m : MonstersForEdition())
        if (lowerName(m->name).find(q) != std::string::npos) {
            found.push_back(m);
            if (found.size() >= limit) break;
        }
    return found;
}

void DrawPickMonsterPopup(EncounterPageState& s) {
    if (s.pickFor && !ImGui::IsPopupOpen("##pick_monster")) ImGui::OpenPopup("##pick_monster");
    if (!ImGui::BeginPopup("##pick_monster")) {
        s.pickFor = 0;
        return;
    }
    const dnd::Combatant* c = s.encounter.find(s.pickFor);
    if (!c) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    ImGui::Text("Which monster is \"%s\"?", c->name.c_str());
    if (ImGui::IsWindowAppearing()) {
        s.pickSearch = dnd::baseCreatureName(c->name);
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
    ImGui::InputTextWithHint("##pick_search", "Search monsters", &s.pickSearch);
    ImGui::BeginChild("##pick_list", ImVec2(ImGui::GetFontSize() * 18, ImGui::GetFontSize() * 12));
    for (const dnd::Monster* m : searchMonsters(s.pickSearch, 60)) {
        const std::string label = m->name + "  (CR " + m->challenge + ", " + m->source + ")##" + m->key();
        if (ui::Selectable(label.c_str())) {
            pickMonsterFor(s, s.pickFor, *m);
            s.pickFor = 0;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

void DrawFollowToggle(EncounterPageState& s) {
    if (!SymbioteConnected() && !s.followTaleSpire) return;
    if (ImGui::Checkbox(ICON_FA_DICE_D20 "  Follow TaleSpire", &s.followTaleSpire) && s.followTaleSpire)
        Toast("Following TaleSpire's initiative: turns move when they move in TaleSpire", ToastKind::Info);
    ui::Tooltip("TaleSpire's initiative list sets the order and whose turn it is; HP, conditions and the rest stay "
                "in the app. New minis are matched to monsters by name.");
    if (s.followTaleSpire && !SymbioteConnected()) {
        ImGui::SameLine();
        ImGui::TextColored(palette().warning, ICON_FA_TRIANGLE_EXCLAMATION "  The Symbiote isn't connected");
    }
}

nlohmann::json segmentsJson(const std::string& text) {
    nlohmann::json out = nlohmann::json::array();
    for (const auto& seg : dnd::monsterTextSegments(text)) {
        nlohmann::json j = {{"t", seg.text}};
        if (!seg.roll.empty()) j["roll"] = seg.roll;
        if (seg.bold) j["b"] = true;
        out.push_back(j);
    }
    return out;
}

// "1d6 + 2" -> "1d6+2" (TaleSpire roll strings have no spaces).
std::string compactRoll(std::string roll) {
    roll.erase(std::remove(roll.begin(), roll.end(), ' '), roll.end());
    return roll;
}

nlohmann::json monsterJson(const dnd::Monster& m) {
    nlohmann::json sections = nlohmann::json::array();
    nlohmann::json attacks = nlohmann::json::array();
    auto section = [&](const char* title, const std::vector<dnd::MonsterFeature>& features, bool isActions) {
        if (features.empty()) return;
        nlohmann::json list = nlohmann::json::array();
        for (const auto& f : features) {
            nlohmann::json paragraphs = nlohmann::json::array();
            std::string hit, damage;
            for (const auto& text : f.text) {
                paragraphs.push_back(segmentsJson(text));
                for (const auto& seg : dnd::monsterTextSegments(text)) {
                    if (seg.roll.empty()) continue;
                    if (seg.roll.rfind("1d20", 0) == 0) {
                        if (hit.empty()) hit = compactRoll(seg.roll);
                    } else if (!hit.empty()) {
                        damage += (damage.empty() ? "" : "+") + compactRoll(seg.roll);
                    }
                }
            }
            list.push_back({{"name", dnd::monsterPlainText(f.name)}, {"text", paragraphs}});
            if (isActions && !hit.empty())
                attacks.push_back({{"name", dnd::monsterPlainText(f.name)}, {"hit", hit}, {"damage", damage}});
        }
        sections.push_back({{"title", title}, {"features", list}});
    };
    section("Traits", m.traits, false);
    section("Actions", m.actions, true);
    section("Bonus actions", m.bonusActions, true);
    section("Reactions", m.reactions, false);
    section("Legendary actions", m.legendary, true);
    return {{"name", m.name},
            {"source", m.source},
            {"sizeType", m.sizeType},
            {"ac", m.armorClass},
            {"armorNote", m.armorNote},
            {"hitDice", m.hitDice},
            {"speed", m.speed},
            {"stats", m.stats},
            {"saves", m.saves},
            {"skills", m.skills},
            {"senses", m.senses},
            {"languages", m.languages},
            {"resist", m.resistText},
            {"immune", m.immuneText},
            {"vulnerable", m.vulnerableText},
            {"conditionImmune", m.conditionImmune},
            {"challenge", m.challenge},
            {"sections", sections},
            {"attacks", attacks}};
}

// The creature for the Symbiote's Creature tab: the selected mini, else whoever's turn it is.
const dnd::Combatant* symbioteCreature(const EncounterPageState& s) {
    const dnd::Encounter& e = s.encounter;
    if (!s.selectedMini.empty())
        for (const auto& c : e.combatants())
            if (c.taleSpireId == s.selectedMini) return &c;
    if (e.activeIndex() >= 0) return &e.combatants()[static_cast<std::size_t>(e.activeIndex())];
    return nullptr;
}

nlohmann::json creatureJson(const EncounterPageState& s) {
    const dnd::Combatant* c = symbioteCreature(s);
    if (!c) return nullptr;
    nlohmann::json conditions = nlohmann::json::array();
    for (std::size_t i = 0; i < dnd::kConditionNames.size(); ++i)
        if (c->hasCondition(i)) conditions.push_back(static_cast<int>(i));
    int checkDc = 0;
    for (const auto& check : s.checks)
        if (check.id == c->id) checkDc = check.dc;
    nlohmann::json j = {{"id", c->id},
                        {"taleSpireId", c->taleSpireId},
                        {"selected", !s.selectedMini.empty() && c->taleSpireId == s.selectedMini},
                        {"name", c->name},
                        {"pc", c->isPlayer},
                        {"hp", c->hp},
                        {"maxHp", c->maxHp},
                        {"tempHp", c->tempHp},
                        {"hpTracked", c->hpTracked},
                        {"ac", c->armorClass},
                        {"defeated", c->isDefeated()},
                        {"needsMonster", needsMonster(*c)},
                        {"conditions", conditions},
                        {"concentrating", c->concentrating},
                        {"concentrationNote", c->concentrationNote},
                        {"concentrationDc", checkDc},
                        {"dying", c->isPlayer && c->hp <= 0 && c->hpTracked},
                        {"deathSuccesses", c->deathSuccesses},
                        {"deathFailures", c->deathFailures}};
    if (const dnd::Monster* m = FindMonster(c->monster)) j["monster"] = monsterJson(*m);
    return j;
}

dnd::Combatant* eventCombatant(EncounterPageState& s, const nlohmann::json& event) {
    return s.encounter.find(event.value("id", 0));
}

} // namespace enc

using namespace enc;

void RegisterTaleSpireFollow() {
    OnSymbioteEvent("initiative", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        if (!s.followTaleSpire || !event.contains("items") || !event["items"].is_array()) return;
        std::vector<dnd::TaleSpireTurn> queue;
        for (const auto& item : event["items"]) {
            if (!item.is_object()) continue;
            dnd::TaleSpireTurn turn;
            turn.id = item.value("id", std::string());
            turn.name = dnd::cleanCreatureName(item.value("name", std::string()));
            turn.pc = item.value("pc", false);
            if (!turn.id.empty() && !turn.name.empty()) queue.push_back(turn);
        }
        applyTaleSpireQueue(s, queue, event.value("active", -1));
    });
    OnSymbioteEvent("searchMonsters",
                    [](const nlohmann::json& event) { state().symbioteQuery = event.value("query", std::string()); });
    OnSymbioteEvent("pickMonster", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        const std::string id = event.value("id", std::string());
        const dnd::Monster* m = FindMonster(event.value("monster", std::string()));
        if (!m) return;
        for (const auto& c : s.encounter.combatants())
            if (c.taleSpireId == id) {
                pickMonsterFor(s, c.id, *m);
                return;
            }
    });
    AddSymbioteState("encounter", [] {
        const EncounterPageState& s = state();
        const dnd::Encounter& e = s.encounter;
        nlohmann::json entries = nlohmann::json::array();
        for (std::size_t i = 0; i < e.combatants().size(); ++i) {
            const dnd::Combatant& c = e.combatants()[i];
            entries.push_back({{"id", c.id},
                               {"taleSpireId", c.taleSpireId},
                               {"name", c.name},
                               {"pc", c.isPlayer},
                               {"hp", c.hp},
                               {"maxHp", c.maxHp},
                               {"tempHp", c.tempHp},
                               {"hpTracked", c.hpTracked},
                               {"defeated", c.isDefeated()},
                               {"needsMonster", needsMonster(c)},
                               {"monster", c.monster},
                               {"active", static_cast<int>(i) == e.activeIndex()}});
        }
        return nlohmann::json{{"follow", s.followTaleSpire}, {"round", e.round()}, {"entries", entries}};
    });
    // TaleSpire rolls: the roll history, and the combat log while combat runs (never hidden rolls).
    OnSymbioteEvent("roll", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        const std::string rollId = event.value("rollId", std::string());
        const std::string who = event.value("who", std::string());
        const bool hidden = event.value("gmOnly", false);
        std::string body;
        std::string firstName;
        if (event.contains("groups") && event["groups"].is_array())
            for (const auto& g : event["groups"]) {
                const std::string name = g.value("name", std::string());
                if (firstName.empty()) firstName = name;
                if (!body.empty()) body += "; ";
                body += (name.empty() ? "" : name + ": ") + std::to_string(g.value("total", 0));
                const std::string detail = g.value("detail", std::string());
                if (!detail.empty()) body += " (" + detail + ")";
            }
        if (body.empty()) return;
        const std::string text = (who.empty() ? "" : who + ": ") + body + (hidden ? " (hidden)" : "");
        if (!FillTaleSpireResult(firstName, "TaleSpire: " + text, rollId)) PushTaleSpireRoll(text, rollId, hidden);
        if (!hidden && s.encounter.started()) s.log.push_back({s.encounter.round(), "Roll: " + text, rollId});
    });
    OnSymbioteEvent("rollRemoved", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        const std::string rollId = event.value("rollId", std::string());
        if (rollId.empty()) return;
        RemoveTaleSpireRoll(rollId);
        s.log.erase(std::remove_if(s.log.begin(), s.log.end(),
                                   [&](const EncounterPageState::LogLine& l) { return l.taleSpireRoll == rollId; }),
                    s.log.end());
    });
    OnSymbioteEvent("select",
                    [](const nlohmann::json& event) { state().selectedMini = event.value("id", std::string()); });
    OnSymbioteEvent("damage", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        if (dnd::Combatant* c = eventCombatant(s, event); c && c->hpTracked)
            dealDamage(s, *c, std::max(0, event.value("amount", 0)), event.value("damageType", std::string()));
    });
    OnSymbioteEvent("heal", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        dnd::Combatant* c = eventCombatant(s, event);
        const int amount = std::max(0, event.value("amount", 0));
        if (!c || !c->hpTracked || amount == 0) return;
        s.encounter.heal(c->id, amount);
        logEvent(s, c->name + " heals " + std::to_string(amount) + " (from TaleSpire)");
    });
    OnSymbioteEvent("tempHp", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        if (dnd::Combatant* c = eventCombatant(s, event); c && c->hpTracked)
            s.encounter.grantTempHp(c->id, std::max(0, event.value("amount", 0)));
    });
    OnSymbioteEvent("condition", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        dnd::Combatant* c = eventCombatant(s, event);
        const int index = event.value("index", -1);
        if (!c || index < 0 || index >= static_cast<int>(dnd::kConditionNames.size())) return;
        const auto i = static_cast<std::size_t>(index);
        const bool on = event.value("on", false);
        if (on == c->hasCondition(i)) return;
        if (on)
            c->toggleCondition(i);
        else
            c->clearCondition(i);
        logEvent(s, c->name + (on ? " is " : " is no longer ") + dnd::toLower(dnd::kConditionNames[i]));
    });
    OnSymbioteEvent("concentration", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        dnd::Combatant* c = eventCombatant(s, event);
        if (!c) return;
        c->concentrating = event.value("on", false);
        if (event.contains("note")) c->concentrationNote = event.value("note", std::string());
        logEvent(s, c->name + (c->concentrating ? " concentrates" : " stops concentrating") +
                        (c->concentrationNote.empty() ? "" : " on " + c->concentrationNote));
    });
    OnSymbioteEvent("concentrationCheck", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        dnd::Combatant* c = eventCombatant(s, event);
        if (!c) return;
        const bool passed = event.value("passed", true);
        logEvent(s, c->name + (passed ? " keeps concentration" : " loses concentration") +
                        (c->concentrationNote.empty() ? "" : " on " + c->concentrationNote));
        if (!passed) c->concentrating = false;
        s.checks.erase(std::remove_if(s.checks.begin(), s.checks.end(),
                                      [&](const EncounterPageState::PendingCheck& k) { return k.id == c->id; }),
                       s.checks.end());
    });
    OnSymbioteEvent("deathSaves", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        if (dnd::Combatant* c = eventCombatant(s, event))
            s.encounter.setDeathSaves(c->id, event.value("successes", 0), event.value("failures", 0));
    });
    AddSymbioteState("creature", [] { return creatureJson(state()); });
    AddSymbioteState("mapRef", [] { return BattleMapSymbioteReference(); }); // the open generated map (#510)
    AddSymbioteState("conditionNames", [] { return dnd::kConditionNames; });
    AddSymbioteState("monsterSearch", [] {
        const std::string& query = state().symbioteQuery;
        nlohmann::json results = nlohmann::json::array();
        for (const dnd::Monster* m : searchMonsters(query, 20))
            results.push_back({{"key", m->key()}, {"name", m->name}, {"cr", m->challenge}, {"source", m->source}});
        return nlohmann::json{{"query", query}, {"results", results}};
    });
}

} // namespace MyApp

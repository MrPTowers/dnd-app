#include "core/encounter.h"

#include "core/text.h"

#include <algorithm>
#include <random>

namespace dnd {

void Combatant::clearCondition(std::size_t index) {
    conditions &= ~(1u << index);
    timers.erase(
        std::remove_if(timers.begin(), timers.end(), [index](const ConditionTimer& t) { return t.condition == index; }),
        timers.end());
}

const ConditionTimer* Combatant::timerFor(std::size_t index) const {
    for (const auto& t : timers)
        if (t.condition == index) return &t;
    return nullptr;
}

int Encounter::add(Combatant combatant) {
    combatant.id = nextId_++;
    if (combatant.tieBreak == 0) {
        static std::mt19937 gen{std::random_device{}()};
        combatant.tieBreak = std::uniform_int_distribution<int>(1, 20)(gen);
    }
    combatant.maxHp = std::max(1, combatant.maxHp);
    combatant.hp = std::clamp(combatant.hp, 0, combatant.maxHp);
    combatants_.push_back(std::move(combatant));
    return combatants_.back().id;
}

void Encounter::remove(int id) {
    const auto it =
        std::find_if(combatants_.begin(), combatants_.end(), [id](const Combatant& c) { return c.id == id; });
    if (it == combatants_.end()) return;
    const int index = static_cast<int>(it - combatants_.begin());
    const bool wasActive = index == active_;
    combatants_.erase(it);

    if (combatants_.empty()) {
        end();
        return;
    }
    if (!started()) return;
    if (index < active_) {
        --active_;
    } else if (wasActive) {
        // The next combatant slides into this slot; step back so advancing lands on it.
        active_ = index - 1;
        const int n = static_cast<int>(combatants_.size());
        for (int step = 0; step < n; ++step) {
            if (++active_ >= n) {
                active_ = 0;
                ++round_;
            }
            if (!combatants_[static_cast<std::size_t>(active_)].isDefeated()) break;
        }
    }
}

void Encounter::move(int from, int to) {
    const int n = static_cast<int>(combatants_.size());
    if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;
    const int keepId = activeId();
    Combatant c = std::move(combatants_[static_cast<std::size_t>(from)]);
    combatants_.erase(combatants_.begin() + from);
    combatants_.insert(combatants_.begin() + to, std::move(c));
    setActiveById(keepId);
}

void Encounter::restore(std::vector<Combatant> combatants, int round, int activeIndex) {
    combatants_ = std::move(combatants);
    nextId_ = 1;
    for (const Combatant& c : combatants_) nextId_ = std::max(nextId_, c.id + 1);
    const int n = static_cast<int>(combatants_.size());
    if (n == 0 || round <= 0 || activeIndex < 0 || activeIndex >= n) {
        end();
        return;
    }
    round_ = round;
    active_ = activeIndex;
}

int Encounter::indexOf(int id) const {
    for (int i = 0; i < static_cast<int>(combatants_.size()); ++i)
        if (combatants_[static_cast<std::size_t>(i)].id == id) return i;
    return -1;
}

void Encounter::clear() {
    combatants_.clear();
    end();
}

void Encounter::rollInitiative(Rng& rng, bool includePlayers) {
    for (Combatant& c : combatants_)
        if (!c.isLair && (includePlayers || !c.isPlayer)) c.initiative = rng.die(20) + c.initiativeModifier;
    sortByInitiative();
}

void Encounter::sortByInitiative() {
    const int keepId = activeId();
    std::stable_sort(combatants_.begin(), combatants_.end(), [](const Combatant& a, const Combatant& b) {
        if (a.initiative != b.initiative) return a.initiative > b.initiative;
        if (a.isLair != b.isLair) return b.isLair; // lair actions lose initiative ties
        if (a.initiativeModifier != b.initiativeModifier) return a.initiativeModifier > b.initiativeModifier;
        if (a.tieBreak != b.tieBreak) return a.tieBreak > b.tieBreak; // the roll-off
        return a.name < b.name;
    });
    setActiveById(keepId);
}

void Encounter::start() {
    if (combatants_.empty()) return;
    round_ = 1;
    active_ = -1;
    // Find the first combatant able to act; if nobody can, start on the first.
    active_ = 0;
    for (int i = 0; i < static_cast<int>(combatants_.size()); ++i)
        if (!combatants_[static_cast<std::size_t>(i)].isDefeated()) {
            active_ = i;
            break;
        }
    std::vector<std::string> ignored;
    beginTurn(combatants_[static_cast<std::size_t>(active_)], ignored,
              false); // effects cast before the fight keep their rounds
}

void Encounter::end() {
    round_ = 0;
    active_ = -1;
}

std::vector<std::string> Encounter::nextTurn() {
    std::vector<std::string> messages;
    if (!started() || combatants_.empty()) return messages;
    if (active_ >= 0 && active_ < static_cast<int>(combatants_.size()))
        endTurn(combatants_[static_cast<std::size_t>(active_)], messages);
    const int n = static_cast<int>(combatants_.size());
    for (int step = 0; step < n; ++step) {
        ++active_;
        if (active_ >= n) {
            active_ = 0;
            ++round_;
        }
        if (!combatants_[static_cast<std::size_t>(active_)].isDefeated()) break;
    }
    beginTurn(combatants_[static_cast<std::size_t>(active_)], messages);
    return messages;
}

void Encounter::tickTimers(int anchorId, bool atEnd, std::vector<std::string>& messages) {
    for (Combatant& c : combatants_) {
        for (std::size_t i = 0; i < c.timers.size();) {
            ConditionTimer& t = c.timers[i];
            // A timer whose anchor left the fight counts at the end of the affected creature's turn.
            const int anchor = t.anchorId != 0 && find(t.anchorId) ? t.anchorId : c.id;
            const bool end = anchor == t.anchorId ? t.atEnd : true;
            if (anchor != anchorId || end != atEnd || --t.rounds > 0) {
                ++i;
                continue;
            }
            const std::size_t condition = t.condition;
            c.timers.erase(c.timers.begin() + static_cast<std::ptrdiff_t>(i));
            if (condition < kConditionNames.size() && c.hasCondition(condition)) {
                c.conditions &= ~(1u << condition);
                messages.push_back(c.name + " is no longer " + toLower(kConditionNames[condition]));
            }
        }
    }
}

void Encounter::beginTurn(Combatant& c, std::vector<std::string>& messages, bool tickEffectRounds) {
    c.reactionUsed = false;
    c.legendaryActionsUsed = 0;
    tickTimers(c.id, false, messages);
    // Effects count down at the start of the creature's turn: Shield ends then, a 1-minute spell lasts 10 of its turns.
    if (tickEffectRounds)
        for (const auto& name : tickEffects(c.effects, 1)) messages.push_back(c.name + ": " + name + " ended");
}

void Encounter::endTurn(Combatant& c, std::vector<std::string>& messages) { tickTimers(c.id, true, messages); }

void Encounter::previousTurn() {
    if (!started() || combatants_.empty()) return;
    const int n = static_cast<int>(combatants_.size());
    for (int step = 0; step < n; ++step) {
        --active_;
        if (active_ < 0) {
            if (round_ == 1) { // can't go before the first turn of combat
                start();
                return;
            }
            active_ = n - 1;
            --round_;
        }
        if (!combatants_[active_].isDefeated()) return;
    }
}

Encounter::DamageResult Encounter::applyDamage(int id, int amount) {
    DamageResult r;
    Combatant* c = find(id);
    if (!c || c->isLair) return r;
    amount = std::max(0, amount);
    r.absorbed = std::min(c->tempHp, amount);
    c->tempHp -= r.absorbed;
    const int before = c->hp;
    c->hp = std::clamp(c->hp - (amount - r.absorbed), 0, c->maxHp);
    r.dealt = before - c->hp;
    if (c->isPlayer && c->hp <= 0 && amount - r.absorbed > 0) {
        // Massive damage: what's left after dropping to 0 is at least the HP maximum -> dead.
        // Otherwise a hit while already at 0 HP is a failed death save (and ends stability).
        const int left = amount - r.absorbed - before;
        const int failures = left >= c->maxHp ? 3 : before <= 0 ? 1 : 0;
        if (failures > 0) {
            const int was = c->deathFailures;
            c->deathFailures = std::min(3, c->deathFailures + failures);
            r.deathFailures = c->deathFailures - was;
            if (c->deathSuccesses >= 3) c->deathSuccesses = 0;
        }
    }
    if (c->concentrating && amount > 0) {
        if (c->hp <= 0 && !c->isPlayer) {
            c->concentrating = false; // a defeated monster loses concentration outright
        } else {
            r.concentrationDc = concentrationDc(amount);
        }
    }
    return r;
}

void Encounter::grantTempHp(int id, int amount) {
    if (Combatant* c = find(id)) c->tempHp = std::max(c->tempHp, std::max(0, amount));
}

int Encounter::addLair(const std::string& name) {
    for (const Combatant& c : combatants_)
        if (c.isLair) return c.id;
    Combatant lair;
    lair.name = name;
    lair.isLair = true;
    lair.initiative = 20;
    lair.maxHp = lair.hp = 1;
    lair.armorClass = 0;
    const int id = add(lair);
    sortByInitiative();
    return id;
}

int adjustDamage(int amount, const std::string& type, const std::vector<std::string>& resist,
                 const std::vector<std::string>& immune, const std::vector<std::string>& vulnerable) {
    amount = std::max(0, amount);
    if (type.empty()) return amount;
    auto has = [&type](const std::vector<std::string>& list) {
        return std::any_of(list.begin(), list.end(),
                           [&type](const std::string& t) { return equalsIgnoreCase(t, type); });
    };
    if (has(immune)) return 0;
    if (has(resist)) amount /= 2;
    if (has(vulnerable)) amount *= 2;
    return amount;
}

std::vector<Combatant> templateCombatants(const std::vector<Combatant>& combatants) {
    std::vector<Combatant> out;
    for (Combatant c : combatants) {
        if (c.isPlayer) continue;
        c.hp = c.maxHp;
        c.initiative = c.isLair ? 20 : 0;
        c.conditions = 0;
        c.timers.clear();
        c.tempHp = 0;
        c.concentrating = false;
        c.concentrationNote.clear();
        c.reactionUsed = false;
        c.legendaryActionsUsed = c.legendaryResistancesUsed = 0;
        out.push_back(std::move(c));
    }
    return out;
}

CombatSummary summarizeCombat(const Encounter& encounter, int partySize) {
    CombatSummary s;
    s.rounds = encounter.round();
    for (const Combatant& c : encounter.combatants()) {
        if (c.isPlayer) ++s.pcs;
        if (!c.isDefeated()) continue;
        s.defeated.push_back(c.name);
        s.xpTotal += c.xp;
        s.topXp = std::max(s.topXp, c.xp);
    }
    if (s.pcs == 0) s.pcs = std::max(0, partySize);
    s.xpEach = s.pcs > 0 ? s.xpTotal / s.pcs : 0;
    return s;
}

int concentrationDc(int damage) { return std::clamp(damage / 2, 10, 30); }

void Encounter::heal(int id, int amount) {
    Combatant* c = find(id);
    if (!c) return;
    c->hp = std::clamp(c->hp + std::max(0, amount), 0, c->maxHp);
    if (c->hp > 0) c->deathSuccesses = c->deathFailures = 0;
}

void Encounter::setDeathSaves(int id, int successes, int failures) {
    if (Combatant* c = find(id)) {
        c->deathSuccesses = std::clamp(successes, 0, 3);
        c->deathFailures = std::clamp(failures, 0, 3);
    }
}

void Encounter::deathSaveNatural20(int id) {
    Combatant* c = find(id);
    if (!c || c->hp > 0) return;
    c->deathSuccesses = c->deathFailures = 0;
    c->hp = std::min(1, c->maxHp);
}

void Encounter::deathSaveNatural1(int id) {
    if (Combatant* c = find(id); c && c->hp <= 0) c->deathFailures = std::min(3, c->deathFailures + 2);
}

Combatant* Encounter::find(int id) {
    for (Combatant& c : combatants_)
        if (c.id == id) return &c;
    return nullptr;
}

int Encounter::activeId() const {
    return active_ >= 0 && active_ < static_cast<int>(combatants_.size()) ? combatants_[active_].id : 0;
}

void Encounter::setActiveById(int id) {
    if (id == 0) return;
    for (int i = 0; i < static_cast<int>(combatants_.size()); ++i)
        if (combatants_[i].id == id) active_ = i;
}

} // namespace dnd

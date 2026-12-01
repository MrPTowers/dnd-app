#include "core/encounter.h"

#include <algorithm>

namespace dnd {

int Encounter::add(Combatant combatant) {
    combatant.id = nextId_++;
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
        // The next combatant slides into this slot; step back so nextTurn() lands on it.
        active_ = index - 1;
        nextTurn();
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
        if (includePlayers || !c.isPlayer) c.initiative = rng.die(20) + c.initiativeModifier;
    sortByInitiative();
}

void Encounter::sortByInitiative() {
    const int keepId = activeId();
    std::stable_sort(combatants_.begin(), combatants_.end(), [](const Combatant& a, const Combatant& b) {
        if (a.initiative != b.initiative) return a.initiative > b.initiative;
        if (a.initiativeModifier != b.initiativeModifier) return a.initiativeModifier > b.initiativeModifier;
        return a.name < b.name;
    });
    setActiveById(keepId);
}

void Encounter::start() {
    if (combatants_.empty()) return;
    round_ = 1;
    active_ = -1;
    // Find the first combatant able to act; if nobody can, start on the first.
    for (int i = 0; i < static_cast<int>(combatants_.size()); ++i)
        if (!combatants_[i].isDefeated()) {
            active_ = i;
            return;
        }
    active_ = 0;
}

void Encounter::end() {
    round_ = 0;
    active_ = -1;
}

void Encounter::nextTurn() {
    if (!started() || combatants_.empty()) return;
    const int n = static_cast<int>(combatants_.size());
    for (int step = 0; step < n; ++step) {
        ++active_;
        if (active_ >= n) {
            active_ = 0;
            ++round_;
        }
        if (!combatants_[active_].isDefeated()) return;
    }
}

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

void Encounter::applyDamage(int id, int amount) {
    if (Combatant* c = find(id)) c->hp = std::clamp(c->hp - std::max(0, amount), 0, c->maxHp);
}

void Encounter::heal(int id, int amount) {
    if (Combatant* c = find(id)) c->hp = std::clamp(c->hp + std::max(0, amount), 0, c->maxHp);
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

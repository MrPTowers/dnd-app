#include "test_framework.h"

#include "core/party_sync.h"

namespace {

dnd::Character pc(const std::string& name, int hp, int maxHp) {
    dnd::Character c;
    c.name = name;
    c.maxHp = maxHp;
    c.hp = hp;
    c.armorClass = 15;
    return c;
}

int addPc(dnd::Encounter& e, const std::string& name) {
    dnd::Combatant c;
    c.name = name;
    c.isPlayer = true;
    c.maxHp = c.hp = 10; // what the party roster added
    return e.add(c);
}

} // namespace

TEST(party_sync_first_link_takes_the_character) {
    std::vector<dnd::Character> chars{pc("Leif", 12, 30)};
    chars[0].conditions = {"Poisoned", "Concentrating"};
    dnd::Encounter e;
    const int id = addPc(e, "Leif");
    std::map<std::string, dnd::CombatState> last;
    CHECK(dnd::syncPartyWithEncounter(chars, e, last).empty());
    const dnd::Combatant* c = e.find(id);
    CHECK(c->hp == 12 && c->maxHp == 30 && c->armorClass == 15);
    CHECK(c->hasCondition(10) && !c->hasCondition(11)); // Poisoned, not Prone
}

TEST(party_sync_both_ways) {
    std::vector<dnd::Character> chars{pc("Leif", 20, 30), pc("Brin", 25, 25)};
    chars[0].conditions = {"Concentrating"};
    dnd::Encounter e;
    const int id = addPc(e, "Leif");
    std::map<std::string, dnd::CombatState> last;
    dnd::syncPartyWithEncounter(chars, e, last);

    // The tracker deals damage and knocks Leif prone: the character follows.
    e.applyDamage(id, 7);
    e.find(id)->toggleCondition(11);
    auto changed = dnd::syncPartyWithEncounter(chars, e, last);
    CHECK(changed.size() == 1 && changed[0] == 0);
    CHECK(chars[0].hp == 13 && chars[0].conditions.size() == 2 && chars[0].conditions[0] == "Concentrating" &&
          chars[0].conditions[1] == "Prone");

    // The player heals on their page: the combatant follows, nothing to save from the tracker.
    chars[0].hp = 18;
    chars[0].conditions = {"Concentrating"};
    changed = dnd::syncPartyWithEncounter(chars, e, last);
    CHECK(changed.empty() && e.find(id)->hp == 18 && !e.find(id)->hasCondition(11));

    // Nothing changed: nothing happens. Brin isn't in the encounter and is left alone.
    CHECK(dnd::syncPartyWithEncounter(chars, e, last).empty());
    CHECK(chars[1].hp == 25 && last.count("Brin") == 0);
}

TEST(party_sync_forgets_removed_combatants) {
    std::vector<dnd::Character> chars{pc("Leif", 20, 30)};
    dnd::Encounter e;
    const int id = addPc(e, "Leif");
    std::map<std::string, dnd::CombatState> last;
    dnd::syncPartyWithEncounter(chars, e, last);
    e.remove(id);
    dnd::syncPartyWithEncounter(chars, e, last);
    CHECK(last.empty());
    chars[0].hp = 5;
    const int again = addPc(e, "Leif"); // added back at full roster HP: the character wins again
    dnd::syncPartyWithEncounter(chars, e, last);
    CHECK(e.find(again)->hp == 5 && chars[0].hp == 5);
}

#include "test_framework.h"

#include "core/companion.h"

#include <nlohmann/json.hpp>

TEST(companion_from_monster) {
    dnd::Monster m;
    m.name = "Wolf";
    m.source = "MM";
    m.armorClass = 13;
    m.hitPoints = 11;
    m.speed = "40 ft.";
    m.stats = {12, 15, 12, 3, 12, 6};
    m.traits.push_back({"Pack Tactics", {"Advantage on attacks when an ally is near."}});
    m.actions.push_back({"Bite",
                         {"{@atk mw} {@hit 4} to hit, reach 5 ft., one target. {@h}7 ({@damage 2d4 + 2}) "
                          "piercing damage. If the target is a creature, it must succeed on a {@dc 11} save."}});
    const auto c = dnd::companionFromMonster(m, "Companion");
    CHECK(c.name == "Wolf" && c.monster == "Wolf|MM" && c.armorClass == 13 && c.maxHp == 11 && c.hp == 11);
    CHECK(c.attacks.size() == 1 && c.attacks[0].toHit == "+4" && c.attacks[0].damage == "2d4+2 piercing" &&
          c.attacks[0].range == "5 ft.");
    CHECK(c.notes.find("Pack Tactics.") == 0);
}

TEST(class_companions_scale) {
    dnd::Character owner;
    owner.classes.push_back({"Artificer", "Battle Smith", 3, 8});
    owner.abilities[dnd::Int] = 16;
    auto defender = dnd::classCompanion("Steel Defender", owner);
    CHECK(defender && defender->maxHp == 2 + 3 + 15 && defender->armorClass == 15 &&
          defender->attacks[0].toHit == "+5" && defender->attacks[0].damage == "1d8+2 force");
    // A homebrew upgrade (edited AC) stays until the DM or player rescales.
    defender->armorClass = 17;
    defender->hp = 15;
    CHECK(dnd::companionNeedsRescale(*defender, owner));
    owner.classes[0].level = 5; // proficiency +3
    dnd::rescaleCompanion(*defender, owner);
    CHECK(defender->maxHp == 30 && defender->hp == 25 && defender->armorClass == 15 &&
          defender->attacks[0].toHit == "+6" && !dnd::companionNeedsRescale(*defender, owner));
    // Primal Companion: Tasha's uses the proficiency bonus, 2024 Wisdom.
    dnd::Character ranger;
    ranger.classes.push_back({"Ranger", "Beast Master", 3, 10});
    ranger.abilities[dnd::Wis] = 14;
    CHECK(dnd::classCompanion("Beast of the Land", ranger)->armorClass == 15);
    ranger.edition = 2024;
    CHECK(dnd::classCompanion("Beast of the Land", ranger)->armorClass == 15 &&
          dnd::classCompanion("Beast of the Sky", ranger)->maxHp == 16);
    CHECK(!dnd::classCompanion("Tarrasque", ranger));
    // Saved with the character.
    owner.companions.push_back(*defender);
    const auto back = dnd::characterFromJson(dnd::characterToJson(owner));
    CHECK(back && back->companions.size() == 1 && back->companions[0].scaling == "Steel Defender" &&
          back->companions[0].hp == 25 && back->companions[0].attacks.size() == 1);
}

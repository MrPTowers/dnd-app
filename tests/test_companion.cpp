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

TEST(wild_shape) {
    dnd::Monster bear;
    bear.name = "Brown Bear";
    bear.source = "MM";
    bear.sizeType = "Large beast";
    bear.challenge = "1";
    bear.armorClass = 11;
    bear.hitPoints = 34;
    bear.speed = "40 ft., climb 30 ft.";
    bear.stats = {19, 10, 16, 2, 13, 7};
    dnd::Monster hawk = bear;
    hawk.name = "Hawk";
    hawk.challenge = "0";
    hawk.speed = "10 ft., fly 60 ft.";
    dnd::Monster wolf = bear;
    wolf.name = "Wolf";
    wolf.challenge = "1/4";
    wolf.speed = "40 ft.";
    dnd::Character c;
    c.classes.push_back({"Druid", "Circle of the Land", 2, 8});
    c.abilities = {8, 14, 12, 10, 16, 10};
    c.armorClass = 13;
    c.speed = 30;
    c.hp = c.maxHp = 17;
    c.resources.push_back({"Wild Shape", 2, 0, true});
    std::string why;
    CHECK(dnd::canWildShapeInto(c, wolf) && !dnd::canWildShapeInto(c, bear, &why) && why.find("CR 1") == 0);
    CHECK(!dnd::canWildShapeInto(c, hawk, &why) && why.find("Flying") == 0);
    c.classes[0].subclass = "Circle of the Moon";
    CHECK(dnd::canWildShapeInto(c, bear) && dnd::wildShapeLimit(c).find("CR 1 or lower") == 0);
    // 2014: the form's STR, DEX, CON, AC, speed and its own HP; damage past 0 carries over.
    CHECK(dnd::startWildShape(c, dnd::wildShapeFrom(bear)) && c.resources[0].used == 1);
    CHECK(c.score(dnd::Str) == 19 && c.score(dnd::Wis) == 16 && dnd::effectiveArmorClass(c) == 11 &&
          dnd::currentSpeed(c) == 40 && c.wildShape->ownHp && c.wildShape->hp == 34);
    CHECK(dnd::damageCharacter(c, 30) == 0 && c.wildShape->hp == 4 && c.hp == 17);
    CHECK(dnd::damageCharacter(c, 10) == 6 && !c.wildShape && c.hp == 11 && c.score(dnd::Str) == 8);
    // Saved with the character; a long rest ends it.
    CHECK(dnd::startWildShape(c, dnd::wildShapeFrom(wolf)));
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->wildShape && back->wildShape->name == "Wolf" && back->wildShape->physical[0] == 19);
    CHECK(!dnd::startWildShape(c, dnd::wildShapeFrom(wolf))); // no uses left
    dnd::longRest(c);
    CHECK(!c.wildShape);
    // 2024: keeps its own HP and gains temp HP equal to the Druid level.
    c.edition = 2024;
    CHECK(dnd::startWildShape(c, dnd::wildShapeFrom(bear)) && !c.wildShape->ownHp && c.tempHp == 2);
    CHECK(dnd::damageCharacter(c, 5) == 3 && c.wildShape);
}

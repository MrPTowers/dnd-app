#include "core/cr_calc.h"
#include "test_framework.h"

TEST(cr_calc_table) {
    // A goblin-like creature: 7 HP, AC 15, 5 damage at +4 -> CR 1/4 (DMG worked example style).
    dnd::CrInput g;
    g.hitPoints = 7;
    g.armorClass = 15;
    g.damagePerRound = 5;
    g.attackBonus = 4;
    const auto r = dnd::calculateCr(g);
    CHECK(r.defensive == "1/4"); // 1/8 by HP, +1 step for AC 15 vs 13
    CHECK(r.offensive == "1/4");
    CHECK(r.final == "1/4");
    // An ogre-like creature: 59 HP, AC 11, 13 damage at +6.
    dnd::CrInput o{59, 11, dnd::DamageDefenses::None, 13, 6, false};
    const auto ro = dnd::calculateCr(o);
    CHECK(ro.defensive == "1/4"); // 1/2 by HP, -1 step for AC 11 (2 below 13)
    CHECK(ro.offensive == "2");   // CR 1 by damage, +1 step for +6 vs +3
    CHECK(ro.final == "1");
    // Resistances double low-CR hit points.
    dnd::CrInput res{40, 13, dnd::DamageDefenses::Resistant, 0, 3, false};
    CHECK(dnd::calculateCr(res).effectiveHp == 80);
    CHECK(dnd::crText(0) == "0");
    CHECK(dnd::crText(3) == "1/2");
    CHECK(dnd::crText(33) == "30");
    CHECK(dnd::crIndex("1/4") == 2);
    CHECK(dnd::crIndex("10") == 13);
}

TEST(cr_calc_estimates) {
    CHECK(dnd::averageDamage("{@damage 2d6 + 3} slashing plus 7 (2d6) fire") == 10 + 7);
    dnd::Monster m;
    m.actions.push_back({"Multiattack", {"The ogre makes two attacks."}});
    m.actions.push_back({"Club", {"{@atk mw} {@hit 6} to hit, reach 5 ft. {@h}13 ({@damage 2d8 + 4}) bludgeoning."}});
    m.actions.push_back({"Breath", {"Each creature must make a {@dc 13} Dexterity saving throw."}});
    CHECK(dnd::estimateAttackBonus(m) == 6);
    CHECK(dnd::estimateSaveDc(m) == 13);
    CHECK(dnd::estimateDamagePerRound(m) == 26);
    m.name = "Ogre";
    const auto sb = dnd::statblockFromMonster(m);
    CHECK(sb.actions.size() == 3);
    CHECK(sb.actions[1].second.find("{@") == std::string::npos);
}

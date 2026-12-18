#include "test_framework.h"

#include "core/campaign.h"
#include "core/character.h"
#include "core/note.h"
#include "core/player_sheet.h"

#include <filesystem>
#include <fstream>

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

namespace fs = std::filesystem;

namespace {
dnd::Character sampleCharacter() {
    dnd::Character c;
    c.name = "Leif";
    c.player = "Sam";
    c.species = "Aarakocra";
    c.classes = {{"Warlock", "The Fathomless", 4, 8, 1}, {"Fighter", "", 1, 10, 0}};
    c.abilities = {8, 14, 13, 10, 12, 17};
    c.saveProficient[dnd::Wis] = c.saveProficient[dnd::Cha] = true;
    c.skills = {{"Perception", 1}, {"Deception", 2}};
    c.armorClass = 13;
    c.maxHp = 38;
    c.hp = 20;
    c.pcNote = "Leif";
    c.attacks = {{"Eldritch Blast", "+6", "1d10+3 force", "120 ft.", "", ""}};
    c.spells = {{"Hex", 1, true, false, "Warlock", "", 0, 0, false, "", 0, "", ""}};
    c.items = {{"Rope", 1,  10, false, false, "hempen", 0, false, std::nullopt, "", "", "", "", "",
                "",     "", 0,  false, "",    false,    0, 0,     "",           ""}};
    c.coins = {0, 5, 0, 42, 1};
    c.slotsMax[0] = 2;
    c.conditions = {"Poisoned"};
    return c;
}
} // namespace

TEST(character_derived_values) {
    const dnd::Character c = sampleCharacter();
    CHECK(c.level() == 5 && c.proficiencyBonus() == 3);
    CHECK(c.modifier(dnd::Str) == -1 && c.modifier(dnd::Cha) == 3);
    CHECK(c.saveBonus(dnd::Cha) == 6 && c.saveBonus(dnd::Str) == -1);
    CHECK(c.skillBonus("Perception") == 4 && c.skillBonus("Deception") == 9 && c.skillBonus("Stealth") == 2);
    CHECK(c.initiative() == 2 && c.passivePerception() == 14);
    CHECK(c.classLine() == "Warlock (The Fathomless) 4 / Fighter 1");
    CHECK(dnd::characterSkills().size() == 18);
}

TEST(character_json_round_trip) {
    const dnd::Character c = sampleCharacter();
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back.has_value());
    if (!back) return;
    CHECK(back->name == "Leif" && back->classes.size() == 2 && back->classes[0].subclass == "The Fathomless");
    CHECK(back->abilities == c.abilities && back->saveProficient == c.saveProficient);
    CHECK(back->skillLevel("Deception") == 2 && back->hp == 20 && back->maxHp == 38);
    CHECK(back->attacks.size() == 1 && back->attacks[0].damage == "1d10+3 force");
    CHECK(back->spells[0].prepared && back->items[0].notes == "hempen" && back->coins[3] == 42);
    CHECK(back->slotsMax[0] == 2 && back->conditions.size() == 1 && !back->initiativeOverride);
    CHECK(!dnd::characterFromJson("{}") && !dnd::characterFromJson("nope"));
    // Missing fields keep defaults; HP starts full.
    const auto bare = dnd::characterFromJson(R"({"format":"dnd-toolbox-character","name":"X","maxHp":12})");
    CHECK(bare && bare->hp == 12 && bare->armorClass == 10);
}

TEST(character_party_member_view) {
    dnd::Character c = sampleCharacter();
    dnd::PartyMember m = dnd::toPartyMember(c);
    CHECK(m.level == 5 && m.initiativeModifier == 2 && m.passivePerception == 14 && m.maxHp == 38);
    // Editing the member's AC and initiative folds back into the character.
    m.armorClass = 15;
    m.initiativeModifier = 4;
    dnd::applyPartyMember(c, m);
    CHECK(c.armorClass == 15 && c.initiative() == 4 && c.classes.size() == 2 && c.hp == 20);
    // Old party notes: class line with levels.
    dnd::PartyMember old;
    old.name = "Elm";
    old.className = "Warlock, The Fathomless (4)";
    old.level = 4;
    old.maxHp = 30;
    const dnd::Character migrated = dnd::characterFromPartyMember(old);
    CHECK(migrated.classes.size() == 1 && migrated.classes[0].name == "Warlock" &&
          migrated.classes[0].subclass == "The Fathomless" && migrated.classes[0].level == 4);
    CHECK(migrated.hp == 30 && !dnd::characterHasSheet(migrated));
}

TEST(character_pc_note_summary) {
    const dnd::Character c = sampleCharacter();
    const std::string note = "---\ntags: [pc]\nmood: calm\n---\n# Leif\n\n## Backstory\n\nBorn at sea.\n";
    const std::string once = dnd::pcNoteWithSummary(note, c);
    CHECK(once.find("mood: calm") != std::string::npos && once.find("Born at sea.") != std::string::npos);
    CHECK(once.find("## Sheet (DnD Toolbox)") != std::string::npos && once.find("cha: 17") != std::string::npos);
    CHECK(once.find("Eldritch Blast") != std::string::npos);
    // Updating replaces the section in place and keeps what follows it.
    dnd::Character changed = c;
    changed.armorClass = 18;
    const std::string withAfter = once + "\n## Connections\n\nMarcus\n";
    const std::string twice = dnd::pcNoteWithSummary(withAfter, changed);
    CHECK(twice.find("AC 18") != std::string::npos && twice.find("AC 13") == std::string::npos);
    CHECK(twice.find("## Connections\n\nMarcus") != std::string::npos);
    CHECK(twice.find("## Sheet (DnD Toolbox)") == twice.rfind("## Sheet (DnD Toolbox)"));
    CHECK(dnd::pcNoteWithSummary(twice, changed) == twice);
}

TEST(character_campaign_migration_and_pc_note) {
    const std::string vault = "test_vault_characters";
    fs::remove_all(vault);
    fs::copy(std::string(DND_TEST_FIXTURES) + "/vault", vault, fs::copy_options::recursive);
    auto campaign = dnd::Campaign::open(vault, "World/Campaigns/The Test", true);
    CHECK(campaign.has_value());
    if (!campaign) return;
    // An old party note becomes a character, and the note is archived.
    fs::create_directories(campaign->dataDir() + "/Party");
    {
        std::ofstream(campaign->dataDir() + "/Party/Elm.md")
            << "---\nclass: Ranger\nlevel: 3\nmax-hp: 25\nac: 14\n---\n";
    }
    const auto party = campaign->loadParty();
    CHECK(party.size() == 1 && party[0].className == "Ranger" && party[0].level == 3 && party[0].maxHp == 25);
    CHECK(fs::exists(campaign->dataDir() + "/Characters/Elm.json"));
    // The old note is kept in the vault's hidden backups folder (out of Obsidian's graph).
    CHECK(fs::exists(fs::u8path(campaign->vaultRoot()) / dnd::kVaultBackupFolder / campaign->folder() /
                     "Archive/Party/Elm.md"));
    CHECK(!fs::exists(campaign->dataDir() + "/Archive") && !fs::exists(campaign->dataDir() + "/Party"));

    // A character with a sheet writes its summary into the PC note.
    dnd::Character leif = sampleCharacter();
    dnd::FileStamp stamp;
    CHECK(campaign->saveCharacter(leif, stamp) == dnd::SaveResult::Saved);
    const auto pcNote = dnd::readFile(vault + "/World/Characters/PCs/Leif.md").value_or("");
    CHECK(pcNote.find("## Sheet (DnD Toolbox)") != std::string::npos && pcNote.find("# Leif") != std::string::npos);
    CHECK(campaign->loadCharacters().size() == 2);
    fs::remove_all(vault);
}

TEST(character_activation_from_text) {
    using dnd::Activation;
    CHECK(dnd::activationOf("1 bonus action") == Activation::BonusAction);
    CHECK(dnd::activationOf("1 action") == Activation::Action);
    CHECK(dnd::activationOf("1 reaction, which you take when you are hit") == Activation::Reaction);
    CHECK(dnd::activationOf("As a bonus action, you can enter a rage. As an action...") == Activation::BonusAction);
    CHECK(dnd::activationOf("You can use your action to channel divinity.") == Activation::Action);
    CHECK(dnd::activationOf("When a creature hits you, you can use your reaction to halve it.") ==
          Activation::Reaction);
    CHECK(dnd::activationOf("You have darkvision.") == Activation::None);
}

TEST(character_feature_groups) {
    dnd::Character c;
    c.classes = {{"Artificer", "Battle Smith", 3, 8, 0}};
    c.species = "Metallic Dragonborn";
    c.background = "Hermit";
    using G = dnd::FeatureGroup;
    CHECK(dnd::featureGroup(c, {"Magical Tinkering", "Artificer 1", ""}) == G::Class);
    CHECK(dnd::featureGroup(c, {"Steel Defender", "Battle Smith 3", ""}) == G::Class);
    CHECK(dnd::featureGroup(c, {"Breath Weapon", "Metallic Dragonborn", ""}) == G::Species);
    CHECK(dnd::featureGroup(c, {"Alert", "Feat", ""}) == G::Feat);
    CHECK(dnd::featureGroup(c, {"Discovery", "Hermit", ""}) == G::Background);
    CHECK(dnd::featureGroup(c, {"Blessing", "", ""}) == G::Other);
}

TEST(character_portraits) {
    const std::string url = "https://www.dndbeyond.com/avatars/19/100/6363.jpeg?width=350&height=350&auto=webp";
    CHECK(dnd::isWebPortrait(url) && !dnd::isWebPortrait("portraits/a.png"));
    CHECK(dnd::portraitDownloadUrl(url) == "https://www.dndbeyond.com/avatars/19/100/6363.jpeg?width=350&height=350");
    CHECK(dnd::portraitDownloadUrl("https://x/a.png?auto=webp") == "https://x/a.png");
    CHECK(dnd::portraitFileFor("Icarus Vale", url) == "portraits/Icarus_Vale.jpeg");
    CHECK(dnd::portraitFileFor("Brin", "https://x/a.PNG") == "portraits/Brin.png");
    CHECK(dnd::portraitFileFor("Brin", "https://x/avatar") == "portraits/Brin.jpeg");
    dnd::Character c;
    c.file = "/v/Characters/Brin.json";
    c.portrait = url;
    CHECK(dnd::portraitPath(c).empty());
    c.portrait = "portraits/Brin.png";
    CHECK(std::filesystem::u8path(dnd::portraitPath(c)) == std::filesystem::u8path("/v/Characters/portraits/Brin.png"));
}

TEST(long_rest_hit_dice_half_or_all) {
    dnd::Character c;
    c.classes = {{"Fighter", "", 6, 10, 6}};
    dnd::longRest(c);
    CHECK(c.classes[0].hitDiceUsed == 3); // 2014: half the level back
    c.classes[0].hitDiceUsed = 6;
    dnd::longRest(c, true);
    CHECK(c.classes[0].hitDiceUsed == 0); // 2024: all of them
}

TEST(temporary_max_hp_change) {
    dnd::Character c;
    c.maxHp = 30;
    c.hp = 20;
    dnd::setMaxHpChange(c, 5); // Aid: the maximum and the current HP go up
    CHECK(c.currentMaxHp() == 35 && c.hp == 25);
    dnd::setMaxHpChange(c, -12); // a reduction caps the current HP
    CHECK(c.currentMaxHp() == 18 && c.hp == 18);
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->maxHpChange == -12 && back->hp == 18);
    dnd::longRest(c); // ends it
    CHECK(c.maxHpChange == 0 && c.hp == 30);
    dnd::applyPlayerAction(c, R"({"op":"maxHpChange","value":5})");
    CHECK(c.currentMaxHp() == 35 && c.hp == 35);
    dnd::applyPlayerAction(c, R"({"op":"heal","amount":100})");
    CHECK(c.hp == 35);
}

TEST(xp_leveling_thresholds) {
    CHECK(dnd::xpForLevel(1) == 0 && dnd::xpForLevel(2) == 300 && dnd::xpForLevel(20) == 355000);
    CHECK(dnd::xpForLevel(21) == -1);
    CHECK(dnd::levelForXp(0) == 1 && dnd::levelForXp(299) == 1 && dnd::levelForXp(300) == 2);
    CHECK(dnd::levelForXp(2700) == 4 && dnd::levelForXp(9999999) == 20);
}

TEST(manage_spells_actions) {
    dnd::Character c;
    dnd::applyPlayerAction(c, R"({"op":"prepare","name":"Shield","level":1,"source":"Wizard","prepared":true})");
    CHECK(c.spells.size() == 1 && c.spells[0].prepared && c.spells[0].level == 1 && c.spells[0].source == "Wizard");
    dnd::applyPlayerAction(c, R"({"op":"prepare","name":"shield","prepared":false})");
    CHECK(c.spells.size() == 1 && !c.spells[0].prepared);
    // Cantrips come only with level-ups (#364): the page can't learn or delete one.
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"prepare","name":"Light","level":0,"source":"Wizard","prepared":true})")
               .valid);
    dnd::CharacterSpell light;
    light.name = "Light";
    c.spells.push_back(light);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"removeSpell","name":"Light"})").valid);
    dnd::applyPlayerAction(c, R"({"op":"removeSpell","name":"Shield"})");
    CHECK(c.spells.size() == 1 && c.spells[0].name == "Light");
    // A known caster's spells change only on a level-up.
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"prepare","name":"Hex","level":1,"source":"Warlock","prepared":true})")
               .valid);
}

TEST(duplicate_spells_from_one_source_load_once) {
    const auto c = dnd::characterFromJson(
        R"({"format":"dnd-toolbox-character","name":"T","spells":[{"name":"Levitate","level":2,"source":"Race"},{"name":"Levitate","level":2,"source":"Race"},
            {"name":"Levitate","level":2,"source":"Wizard"}]})");
    CHECK(c && c->spells.size() == 2);
}

TEST(concentration_starts_and_ends) {
    dnd::Character c;
    c.maxHp = c.hp = 20;
    c.slotsMax[0] = 2;
    c.spells.push_back({"Bless", 1, true, false, "Cleric", "", 0, 0, false, "", 0, "", ""});
    auto r = dnd::applyPlayerAction(c, R"({"op":"cast","index":0,"level":1,"concentration":true})");
    CHECK(c.concentration == "Bless" && c.slotsUsed[0] == 1);
    r = dnd::applyPlayerAction(c, R"({"op":"damage","amount":24})"); // drops to 0: it ends
    CHECK(c.concentration.empty() && r.summary.find("lost concentration") != std::string::npos);
    c.hp = 20;
    dnd::applyPlayerAction(c, R"({"op":"concentrate","name":"Bless"})");
    r = dnd::applyPlayerAction(c, R"({"op":"damage","amount":5})");
    CHECK(c.concentration == "Bless" && r.summary.find("DC 10") != std::string::npos);
    dnd::applyPlayerAction(c, R"({"op":"condition","name":"Stunned","add":true})");
    CHECK(c.concentration.empty());
}

TEST(new_pc_note_text) {
    dnd::Character c;
    c.name = "Leif";
    c.classes = {{"Sorcerer", "", 5, 6, 0}};
    c.armorClass = 12;
    std::string text = dnd::newPcNoteText("", c);
    CHECK(text.find("  - pc") != std::string::npos && text.find("# Leif") != std::string::npos);
    // A template without the tag gets it.
    text = dnd::newPcNoteText("---\ntags:\n  - character\n---\n# Leif\n\n## Character Info\n", c);
    CHECK(text.find("  - pc") != std::string::npos && text.find("## Character Info") != std::string::npos);
}

TEST(exhaustion_levels_and_rest) {
    dnd::Character c;
    c.speed = 30;
    c.edition = 2024;
    auto r = dnd::applyPlayerAction(c, R"({"op":"exhaustion","level":2})");
    CHECK(r.changed && c.exhaustion == 2 && dnd::exhaustionD20Penalty(c) == 4 && dnd::currentSpeed(c) == 20);
    dnd::applyPlayerAction(c, R"({"op":"exhaustion","level":9})");
    CHECK(c.exhaustion == 6);
    c.edition = 2014;
    c.exhaustion = 2;
    CHECK(dnd::exhaustionD20Penalty(c) == 0 && dnd::currentSpeed(c) == 15);
    CHECK(dnd::exhaustionEffects(c).find("Speed halved") != std::string::npos);
    dnd::longRest(c);
    CHECK(c.exhaustion == 1);
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->exhaustion == 1);
}

TEST(ammunition_use_undo_and_recover) {
    dnd::Character c;
    c.attacks.push_back({"Longbow", "+5", "1d8+3 piercing", "150/600 ft.", "Ammunition, Heavy, Two-Handed", ""});
    c.attacks.push_back({"Hand Crossbow", "+5", "1d6+3 piercing", "30/120 ft.", "Ammunition, Light, Loading", ""});
    c.attacks.push_back({"Dagger", "+5", "1d4+3 piercing", "20/60 ft.", "Finesse, Light, Thrown", ""});
    c.items.push_back({"Crossbow Bolts",
                       0,
                       0,
                       false,
                       false,
                       "",
                       0,
                       false,
                       std::nullopt,
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       0,
                       false,
                       "",
                       false,
                       0,
                       0,
                       "",
                       ""});
    c.items.push_back({"Arrows", 20, 0, false, false, "",    0, false, std::nullopt, "", "", "", "", "",
                       "",       "", 0, false, "",    false, 0, 0,     "",           ""});
    c.items.push_back({"Crossbow Bolts",
                       10,
                       0,
                       false,
                       false,
                       "",
                       0,
                       false,
                       std::nullopt,
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       "",
                       0,
                       false,
                       "",
                       false,
                       0,
                       0,
                       "",
                       ""});
    CHECK(dnd::ammunitionFor(c, c.attacks[0]) == 1);
    CHECK(dnd::ammunitionFor(c, c.attacks[1]) == 2); // the one with bolts left
    CHECK(dnd::ammunitionFor(c, c.attacks[2]) == -1 && !dnd::usesAmmunition(c.attacks[2]));
    for (int i = 0; i < 5; ++i) dnd::applyPlayerAction(c, R"({"op":"ammo","index":1,"delta":-1})");
    CHECK(c.items[1].quantity == 15 && c.items[1].spent == 5);
    dnd::applyPlayerAction(c, R"({"op":"ammo","index":1,"delta":1})"); // undo one
    CHECK(c.items[1].quantity == 16 && c.items[1].spent == 4);
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"ammo","index":0,"delta":-1})").changed); // none left
    dnd::applyPlayerAction(c, R"({"op":"recoverAmmo","index":1})");
    CHECK(c.items[1].quantity == 18 && c.items[1].spent == 0);
    dnd::applyPlayerAction(c, R"({"op":"trackAmmo","on":true})");
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->trackAmmo);
}

TEST(coins_split_evenly) {
    const auto split = dnd::splitCoins({7, 0, 0, 100, 1}, 3); // cp, sp, ep, gp, pp
    CHECK(split.share[0] == 2 && split.remainder[0] == 1);
    CHECK(split.share[3] == 33 && split.remainder[3] == 1);
    CHECK(split.share[4] == 0 && split.remainder[4] == 1);
    CHECK(dnd::splitCoins({5, 0, 0, 0, 0}, 0).remainder[0] == 5);
}

TEST(party_recap_lines) {
    dnd::Character a;
    a.name = "Leif";
    a.classes = {{"Sorcerer", "", 4, 6, 0}};
    a.maxHp = 30;
    a.hp = 12;
    a.conditions = {"Poisoned"};
    a.exhaustion = 1;
    dnd::Character b;
    b.name = "Brin";
    b.maxHp = b.hp = 20;
    const auto lines =
        dnd::partyRecap({a, b}, {{"Leif", 3}, {"Brin", 1}}, {"Leif took a long rest", "Brin took a short rest"},
                        {"Leif: Fire Bolt attack: 1d20 [20] + 5 = 25", "Leif: Fire Bolt damage: 2d10 [9, 8] = 17",
                         "Leif: Fireball damage: 8d6 [6, 5, 4, 3, 2, 1, 6, 5] = 32",
                         "Leif: Stealth: 2d20kh1 [1, (1)] + 1 = 2", "Brin: Athletics: 1d20 [12] + 4 = 16"});
    std::string text;
    for (const auto& l : lines) text += l + "\n";
    CHECK(text.find("**Leif** (level 4): HP 12/30, Poisoned, exhaustion 1") != std::string::npos);
    CHECK(text.find("Gained a level (3 → 4)") != std::string::npos);
    CHECK(text.find("    - took a long rest") != std::string::npos);
    CHECK(text.find("Natural 20s: 1, natural 1s: 1") != std::string::npos);
    CHECK(text.find("Biggest hit: 32 damage (Fireball)") != std::string::npos);
    CHECK(text.find("**Brin** (level 1): HP 20/20\n    - took a short rest\n") != std::string::npos);
    CHECK(dnd::naturalD20("2d20kl1 [~20~, 1]") == 1 && dnd::naturalD20("1d8 [1]") == 0);
}

TEST(arcane_recovery_on_a_short_rest) {
    dnd::Character c;
    c.classes = {{"Wizard", "", 5, 6, 0}};
    c.features.push_back({"Arcane Recovery", "Wizard 1", ""});
    c.resources.push_back({"Arcane Recovery", 1, 0, false});
    c.slotsMax = {4, 3, 2};
    c.slotsUsed = {2, 2, 1};
    auto rule = dnd::slotRecovery(c);
    CHECK(rule.available() && rule.budget == 3 && rule.feature == "Arcane Recovery" && rule.resource == 0);
    CHECK(!dnd::recoverSlots(c, {2, 2})); // 4 levels: over the budget
    CHECK(!dnd::recoverSlots(c, {3, 1}));
    CHECK(dnd::recoverSlots(c, {1, 2}));
    CHECK(c.slotsUsed[0] == 1 && c.slotsUsed[1] == 1 && c.resources[0].used == 1);
    CHECK(!dnd::slotRecovery(c).available()); // once per long rest
    dnd::Character fighter;
    fighter.classes = {{"Fighter", "", 5, 10, 0}};
    CHECK(!dnd::slotRecovery(fighter).available());
}

TEST(critical_damage_rules) {
    CHECK(dnd::critFormula("1d8+3", true) == "2d8+3");
    CHECK(dnd::critFormula("1d8+3", false) == "8+1d8+3");
    CHECK(dnd::critFormula("2d6+1d4+2", false) == "12+2d6+4+1d4+2");
    CHECK(dnd::critFormula("d10", true) == "2d10");
    const std::vector<std::string> rolls = {"Longbow attack: 1d20 [20] + 5 = 25", "Longbow damage: 1d8 [3] + 3 = 6"};
    CHECK(dnd::critDue(rolls, "Longbow") && !dnd::critDue(rolls, "Dagger"));
    CHECK(!dnd::critDue({"Longbow damage (critical): 2d8 [5, 6] + 3 = 14", rolls[0]}, "Longbow")); // already rolled
    CHECK(!dnd::critDue({"Dagger attack: 1d20 [9] + 5 = 14", rolls[0]}, "Longbow")); // attacked again since
    CHECK(dnd::critDue({"Stealth: 1d20 [4] + 2 = 6", rolls[0]}, "Longbow"));
    CHECK(dnd::critDue({"Fire Bolt attack: 2d20kh1 [20, (3)] + 5 = 25"}, "Fire Bolt"));
    CHECK(!dnd::critDue({"Fire Bolt: 2d10 [3, 4] = 7", "Fire Bolt attack: 1d20 [20] + 5 = 25"}, "Fire Bolt"));
}

TEST(caster_kinds_and_prepared_counts) {
    CHECK(dnd::casterKind("Druid") == "prepared" && dnd::casterKind("cleric") == "prepared");
    CHECK(dnd::casterKind("Sorcerer") == "known" && dnd::casterKind("Warlock") == "known");
    CHECK(dnd::casterKind("Wizard") == "spellbook" && dnd::casterKind("Fighter").empty());
    dnd::Character c;
    c.classes.push_back({"Sorcerer", "", 3});
    dnd::CharacterSpell spell;
    spell.name = "Shield";
    CHECK(dnd::spellCasterKind(c, spell) == "known");
    spell.source = "Druid";
    CHECK(dnd::spellCasterKind(c, spell) == "prepared");
    CHECK(dnd::preparedSpellCount("Druid", 5, 3) == 8);
    CHECK(dnd::preparedSpellCount("Paladin", 5, 2) == 4);
    CHECK(dnd::preparedSpellCount("Artificer", 5, 2) == 5);
    CHECK(dnd::preparedSpellCount("Paladin", 1, -1) == 1);
}

TEST(feature_resources_and_summaries) {
    dnd::Character c;
    c.resources.push_back({"Channel Divinity", 2, 0, true});
    c.resources.push_back({"Wild Shape", 2, 0, true});
    dnd::CharacterFeature f;
    f.name = "Channel Divinity: Turn Undead";
    CHECK(dnd::featureResource(c, f) == 0);
    f.name = "wild shape";
    CHECK(dnd::featureResource(c, f) == 1);
    f.name = "Fighting Style";
    CHECK(dnd::featureResource(c, f) == -1);
    CHECK(dnd::featureSummary("**You** can use your action to change shape. More here.") ==
          "You can use your action to change shape.");
    CHECK(dnd::featureSummary("Short.\n| a | b |\n|---|---|") == "Short.");
    CHECK(dnd::featureSummary(std::string(300, 'x')).size() == 160);
}

TEST(sheet_rules_explain_with_the_characters_numbers) {
    dnd::Character c;
    c.abilities = {10, 14, 12, 16, 10, 8};
    c.skills.emplace_back("Arcana", 1);
    const auto rules = dnd::sheetRules(c);
    CHECK(rules.count("Armor Class") && rules.count("Initiative") && rules.count("Passive Perception"));
    CHECK(rules.at("Skill:Arcana").find("Arcana +5") != std::string::npos);
    CHECK(rules.at("Skill:Arcana").find("An Intelligence check") != std::string::npos);
    CHECK(rules.at("Save:DEX").find("+2") != std::string::npos);
    CHECK(rules.at("Ability:INT").find("Intelligence 16 (+3)") != std::string::npos);
    CHECK(rules.count("Passive Investigation") && rules.count("Passive Insight"));
    CHECK(rules.size() == 10 + 12 + 18);
}

TEST(character_item_details_round_trip) {
    dnd::Character c;
    c.name = "Caelum";
    dnd::CharacterItem sword{"Magic-Stone Sword",
                             1,
                             2,
                             false,
                             false,
                             "",
                             0,
                             true,
                             std::nullopt,
                             "",
                             "",
                             "",
                             "",
                             "",
                             "",
                             "",
                             0,
                             false,
                             "",
                             false,
                             0,
                             0,
                             "",
                             ""};
    sword.type = "Weapon (shortsword)";
    sword.rarity = "Rare";
    sword.properties = "Finesse, Light, Vex";
    sword.cost = "10 gp";
    sword.attunementNote = "by an artificer";
    sword.description = "A runic dial.";
    c.items.push_back(sword);
    c.items.push_back({"Rope", 1,  10, false, false, "",    0, false, std::nullopt, "", "", "", "", "",
                       "",     "", 0,  false, "",    false, 0, 0,     "",           ""});
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->items.size() == 2);
    const auto& i = back->items[0];
    CHECK(i.needsAttunement && i.type == "Weapon (shortsword)" && i.rarity == "Rare" &&
          i.properties == "Finesse, Light, Vex" && i.cost == "10 gp" && i.attunementNote == "by an artificer" &&
          i.description == "A runic dial.");
    CHECK(back->items[1].type.empty() && !back->items[1].needsAttunement);
    // Items without details don't write empty fields.
    CHECK(dnd::characterToJson(c).find("\"rarity\"") == dnd::characterToJson(c).rfind("\"rarity\""));
}

TEST(character_coins_change_with_conversion) {
    std::array<int, 5> w{0, 0, 0, 5, 0};
    std::string note;
    CHECK(dnd::changeCoins(w, 1, -3, &note) && w == (std::array<int, 5>{0, 7, 0, 4, 0}) &&
          note == "broke 1 gp into 10 sp");
    CHECK(dnd::changeCoins(w, 0, 12) && w[0] == 12);
    w = {0, 0, 0, 0, 2}; // pp into gp
    CHECK(dnd::changeCoins(w, 3, -15) && w == (std::array<int, 5>{0, 0, 0, 5, 0}));
    w = {30, 25, 0, 0, 0}; // gold paid in silver, then copper
    CHECK(dnd::changeCoins(w, 3, -2, &note) && w == (std::array<int, 5>{30, 5, 0, 0, 0}) && note == "paid with 20 sp");
    CHECK(!dnd::changeCoins(w, 3, -1) && w == (std::array<int, 5>{30, 5, 0, 0, 0})); // 80 cp of 100: no change
    w = {0, 0, 1, 0, 0};                                                             // electrum breaks into silver
    CHECK(dnd::changeCoins(w, 1, -2) && w == (std::array<int, 5>{0, 3, 0, 0, 0}));
    // The player page's op, with its feed line.
    dnd::Character c;
    c.coins = {0, 0, 0, 1, 0};
    const auto r = dnd::applyPlayerAction(c, R"({"op":"money","index":1,"amount":-4})");
    CHECK(r.valid && c.coins[1] == 6 && c.coins[3] == 0 && r.summary == "spent 4 sp (broke 1 gp into 10 sp)");
    CHECK(!dnd::applyPlayerAction(c, R"({"op":"money","index":4,"amount":-1})").valid);
}

TEST(character_defenses_apply_to_damage) {
    dnd::Character c;
    c.maxHp = c.hp = 30;
    c.resistances = {"Lightning"};
    c.immunities = {"Poison", "Poisoned"};
    c.vulnerabilities = {"Fire"};
    std::string note;
    CHECK(dnd::damageAfterDefenses(c, 9, "lightning", &note) == 4 && note == "resisted");
    CHECK(dnd::damageAfterDefenses(c, 9, "Poison", &note) == 0 && note == "immune");
    CHECK(dnd::damageAfterDefenses(c, 3, "Fire", &note) == 6 && note == "vulnerable");
    CHECK(dnd::damageAfterDefenses(c, 7, "", &note) == 7 && note.empty());
    // Effects and equipped items add resistances.
    dnd::CharacterEffect rage;
    rage.name = "Rage";
    rage.resist = "bludgeoning, piercing, slashing";
    c.effects.push_back(rage);
    CHECK(dnd::damageAfterDefenses(c, 11, "Slashing") == 5);
    CHECK(dnd::characterDefenses(c, 0).size() == 4 && dnd::characterDefenses(c, 0)[1] == "Bludgeoning");
    // Saved, and the page's damage op with a type.
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->immunities.size() == 2 && back->vulnerabilities[0] == "Fire");
    const auto r = dnd::applyPlayerAction(c, R"({"op":"damage","amount":10,"type":"Lightning"})");
    CHECK(r.valid && c.hp == 25 && r.summary.find("took 5 lightning damage (10, resisted)") == 0);
}

TEST(character_spell_scaling) {
    const auto fireball = dnd::spellScaling("When you cast this spell using a spell slot of 4th level or higher, the "
                                            "damage increases by 1d6 for each slot level above 3rd.");
    CHECK(fireball.perSlot == "1d6" && !fireball.cantrip);
    CHECK(dnd::scaledSpellDice("8d6", fireball, 3, 4, 5) == "9d6" &&
          dnd::scaledSpellDice("8d6", fireball, 3, 3, 5) == "8d6");
    const auto bolt = dnd::spellScaling("Cantrip Upgrade. The damage increases by 1d10 when you reach levels 5 (2d10), "
                                        "11 (3d10), and 17 (4d10).");
    CHECK(bolt.cantrip && bolt.perSlot.empty());
    CHECK(dnd::scaledSpellDice("1d10", bolt, 0, 0, 4) == "1d10" &&
          dnd::scaledSpellDice("1d10", bolt, 0, 0, 5) == "2d10" &&
          dnd::scaledSpellDice("1d10", bolt, 0, 0, 17) == "4d10");
    // A modifier stays; another die is added as its own term.
    CHECK(dnd::scaledSpellDice("2d8+3", {"2d8", false, true, ""}, 1, 3, 1) == "6d8+3");
    CHECK(dnd::scaledSpellDice("1d8", {"1d6", false, true, ""}, 1, 2, 1) == "1d8+1d6");
    CHECK(dnd::scaledSpellDice("", fireball, 3, 5, 5).empty());
    // Upcasting (#495): the higher-level rule, from both editions' headings or the 2014 sentence, as plain text.
    CHECK(fireball.upcast && fireball.higher.rfind("When you cast this spell using a spell slot of 4th", 0) == 0);
    const auto bless = dnd::spellScaling("You bless up to three creatures.\n\n## Using a Higher-Level Spell Slot\n\n"
                                         "You can target one additional creature for each spell slot level above 1."
                                         "\n\n*Source: XPHB p. 247*");
    CHECK(bless.upcast && bless.perSlot.empty() &&
          bless.higher == "You can target one additional creature for each spell slot level above 1.");
    const auto missile = dnd::spellScaling("Darts.\n\n**At Higher Levels.** The spell creates one more {@b dart} for "
                                           "each slot level above 1st.");
    CHECK(missile.upcast && missile.higher == "The spell creates one more dart for each slot level above 1st.");
    CHECK(!dnd::spellScaling("An invisible barrier of magical force appears. Until the start of your next turn, "
                             "you have a +5 bonus to AC.")
               .upcast);
    CHECK(!bolt.upcast);
}

TEST(character_save_notes) {
    dnd::Character c;
    c.saveNotes = {"Advantage on Dexterity saving throws against effects you can see",
                   "Advantage on saving throws against being frightened", "Disadvantage on CON saves"};
    CHECK(dnd::saveNotesFor(c, dnd::Dex).size() == 2 && dnd::saveNotesFor(c, dnd::Con).size() == 2 &&
          dnd::saveNotesFor(c, dnd::Wis).size() == 1);
    // War Caster's note names no ability: it's for concentration saves, which are Constitution saves (#498).
    c.saveNotes.push_back(
        "Advantage on saving throws made to maintain your concentration on a spell when you take damage");
    CHECK(dnd::saveNotesFor(c, dnd::Con).size() == 3 && dnd::saveNotesFor(c, dnd::Wis).size() == 1 &&
          dnd::saveNotesFor(c, dnd::Dex).size() == 2);
    c.saveNotes.pop_back();
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->saveNotes.size() == 3);
}

TEST(character_artificer_infusions) {
    dnd::Character c;
    CHECK(dnd::infusionLimits(c) == std::make_pair(0, 0));
    c.classes = {{"Artificer", "", 6, 8, 0}};
    CHECK(dnd::infusionLimits(c) == std::make_pair(6, 3));
    c.classes[0].level = 18;
    CHECK(dnd::infusionLimits(c) == std::make_pair(12, 6));
    c.classes[0].level = 2;
    c.items = {{"Shield", 1,  6, true,  false, "",    0, false, std::nullopt, "", "", "", "", "",
                "",       "", 0, false, "",    false, 0, 0,     "",           ""},
               {"Dagger", 1,  1, false, false, "",    0, false, std::nullopt, "", "", "", "", "",
                "",       "", 0, false, "",    false, 0, 0,     "",           ""},
               {"Rope", 1,  10, false, false, "",    0, false, std::nullopt, "", "", "", "", "",
                "",     "", 0,  false, "",    false, 0, 0,     "",           ""}};
    const auto ok = [&](const char* body) { return dnd::applyPlayerAction(c, body).valid; };
    CHECK(ok(R"({"op":"infusion","learn":"Enhanced Defense"})") &&
          ok(R"({"op":"infusion","learn":"Enhanced Weapon"})") && ok(R"({"op":"infusion","learn":"Repeating Shot"})") &&
          ok(R"({"op":"infusion","learn":"Homunculus Servant"})"));
    CHECK(!ok(R"({"op":"infusion","learn":"Mind Sharpener"})")); // 4 known at level 2
    CHECK(ok(R"({"op":"infusion","index":0,"item":"Shield"})") &&
          !ok(R"({"op":"infusion","index":1,"item":"Shield"})"));
    CHECK(ok(R"({"op":"infusion","index":1,"item":"Dagger"})") && !ok(R"({"op":"infusion","index":2,"item":"Rope"})"));
    CHECK(!ok(R"({"op":"infusion","index":2,"item":"Nope"})"));
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->infusions.size() == 4 && back->infusions[0].item == "Shield");
    CHECK(ok(R"({"op":"removeItem","index":0})") && c.infusions[0].item.empty());
    CHECK(ok(R"({"op":"infusion","forget":3})") && c.infusions.size() == 3);
}

TEST(character_weapon_mastery) {
    dnd::Character c;
    c.edition = 2024;
    c.classes = {{"Fighter", "", 4, 10, 0}, {"Rogue", "", 1, 8, 0}};
    CHECK(dnd::masteryLimit(c) == 6);
    CHECK(dnd::weaponMasteryProperty("longsword") == "Sap" && dnd::weaponMasteryProperty("Torch").empty());
    CHECK(dnd::attackWeapon("+1 Longsword") == "Longsword");
    CHECK(dnd::attackWeapon("Crossbow, Light") == "Light Crossbow");
    CHECK(dnd::attackWeapon("Light Hammer") == "Light Hammer" && dnd::attackWeapon("Spiked Armor").empty());
    CHECK(!dnd::masteryRule("Topple").empty());
    const auto ok = [&](const char* body) { return dnd::applyPlayerAction(c, body).valid; };
    CHECK(ok(R"({"op":"masteries","list":["longsword","Light Crossbow"]})"));
    CHECK(c.masteries.size() == 2 && c.masteries[0] == "Longsword");
    CHECK(!ok(R"({"op":"masteries","list":["Torch"]})") && !ok(R"({"op":"masteries","list":["Dagger","dagger"]})"));
    CHECK(!ok(R"({"op":"masteries","list":["Club","Dagger","Mace","Sickle","Spear","Dart","Whip"]})"));
    const dnd::CharacterAttack sword{"Longsword, +1", "+7", "1d8+5 slashing", "5 ft.", "", ""};
    CHECK(dnd::attackMastery(c, sword) == "Sap");
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->masteries == c.masteries);
    c.masteries.clear();
    c.features = {{"Weapon Mastery choices", "Fighter 1", "Greatsword, Handaxe, Longbow"}};
    const auto old = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(old && old->masteries.size() == 3 && old->masteries[2] == "Longbow" && old->features.empty());
    c.edition = 2014;
    CHECK(dnd::masteryLimit(c) == 0 && dnd::attackMastery(c, sword).empty());
}

TEST(character_containers) {
    dnd::Character c;
    const auto item = [](const char* name, double weight, int qty) {
        dnd::CharacterItem it;
        it.name = name;
        it.weight = weight;
        it.quantity = qty;
        return it;
    };
    c.items = {item("Backpack", 5, 1), item("Bag of Holding", 15, 1), item("Rope", 10, 1), item("Torch", 1, 10),
               item("Gold bar", 50, 2)};
    CHECK(dnd::containerRule(c.items[0]) && dnd::containerRule(c.items[0])->capacity == 30);
    CHECK(dnd::containerRule(c.items[1])->weightless && !dnd::containerRule(c.items[2]));
    CHECK(dnd::carriedWeight(c) == 5 + 15 + 10 + 10 + 100);
    const auto ok = [&](const char* body) { return dnd::applyPlayerAction(c, body).valid; };
    CHECK(ok(R"({"op":"item","index":2,"container":"Backpack"})") &&
          ok(R"({"op":"item","index":3,"container":"Backpack"})"));
    CHECK(ok(R"({"op":"item","index":4,"container":"Bag of Holding"})"));
    CHECK(!ok(R"({"op":"item","index":0,"container":"Rope"})") &&
          !ok(R"({"op":"item","index":0,"container":"Backpack"})"));
    CHECK(dnd::containerContentsWeight(c, "Backpack") == 20 && dnd::containerItemCount(c, "Backpack") == 2);
    CHECK(dnd::carriedWeight(c) == 5 + 15 + 10 + 10); // the gold weighs nothing in the bag
    CHECK(ok(R"({"op":"item","index":0,"container":"Bag of Holding"})"));
    CHECK(dnd::carriedWeight(c) == 15);                              // the backpack and its contents are in the bag too
    CHECK(!ok(R"({"op":"item","index":1,"container":"Backpack"})")); // no loops
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->items[2].container == "Backpack");
    CHECK(ok(R"({"op":"removeItem","index":0})") && c.items[1].container.empty() && c.items[2].container.empty());
}

TEST(character_settings) {
    dnd::Character c;
    CHECK(dnd::encumbranceMode(c, false) == 0 && dnd::encumbranceMode(c, true) == 1);
    c.settings.encumbrance = "variant";
    CHECK(dnd::encumbranceMode(c, false) == 2);
    c.settings.encumbrance = "off";
    CHECK(dnd::encumbranceMode(c, true) == 0);
    c.coins = {0, 0, 0, 100, 0};
    CHECK(dnd::carriedWeight(c) == 0);
    c.settings.coinWeight = true;
    CHECK(dnd::carriedWeight(c) == 2);
    c.abilities = {14, 12, 10, 13, 10, 8};
    c.settings.multiclassRules = true;
    CHECK(dnd::meetsMulticlassRequirements(c, "Wizard") && dnd::meetsMulticlassRequirements(c, "Fighter"));
    CHECK(!dnd::meetsMulticlassRequirements(c, "Monk") && dnd::multiclassRequirements("Monk").size() == 2);
    c.settings.hpType = "rolled";
    c.settings.abilityCap = 24;
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->settings == c.settings);
    CHECK(dnd::characterToJson(dnd::Character{}).find("\"settings\"") == std::string::npos);
}

TEST(character_roll_kinds) {
    CHECK(dnd::rollKind("Longsword attack") == "attack" && dnd::rollKind("Longsword damage") == "damage");
    CHECK(dnd::rollKind("Fire Bolt damage (critical)") == "damage" && dnd::rollKind("Dexterity save") == "save");
    CHECK(dnd::rollKind("Death save") == "save" && dnd::rollKind("Stealth (advantage)") == "check");
    CHECK(dnd::rollKind("Initiative") == "check" && dnd::rollKind("Wisdom") == "check");
    CHECK(dnd::rollKind("Thieves' Tools check") == "check" && dnd::rollKind("Sneak Attack dice") == "damage");
    CHECK(dnd::rollKind("2d6") == "other");
}

TEST(feature_for_attack) {
    dnd::Character c;
    c.features.push_back({});
    c.features.back().name = "Psychic Blades";
    c.features.push_back({});
    c.features.back().name = "Channel Divinity: Preserve Life";
    c.features.push_back({});
    c.features.back().name = "Elemental Disciplines";
    c.features.back().text = "You learn Fist of Unbroken Air and one more.";
    CHECK(dnd::featureForAttack(c, "Psychic Blades: Attack (DEX)") == &c.features[0]);
    CHECK(dnd::featureForAttack(c, "psychic blades") == &c.features[0]);
    CHECK(dnd::featureForAttack(c, "Channel Divinity") == &c.features[1]);
    CHECK(dnd::featureForAttack(c, "Fist of Unbroken Air") == &c.features[2]);
    CHECK(dnd::featureForAttack(c, "Longsword") == nullptr);
}

// Feats that change numbers on the sheet (#372).
TEST(feats_change_sheet_numbers) {
    dnd::Character c;
    c.edition = 2014;
    c.abilities = {10, 14, 10, 10, 12, 10};
    c.classes.push_back({"Wizard", "", 5, 6, 0});
    CHECK(c.initiative() == 2 && c.passivePerception() == 11 && c.passiveInvestigation() == 10);
    CHECK(dnd::spellRangeWithFeats(c, "120 feet", true) == "120 feet");
    c.features.push_back({"Spell Sniper", "Feat", ""});
    c.features.push_back({"Alert", "Feat", ""});
    c.features.push_back({"Observant", "Feat", ""});
    // 2014: range doubled for attack spells only, initiative +5, passives +5.
    CHECK(dnd::spellRangeWithFeats(c, "120 feet", true) == "240 feet");
    CHECK(dnd::spellRangeWithFeats(c, "120 feet", false) == "120 feet");
    CHECK(dnd::spellRangeWithFeats(c, "Touch", true) == "Touch");
    CHECK(dnd::spellRangeWithFeats(c, "Self (15-foot cone)", true) == "Self (15-foot cone)");
    CHECK(c.initiative() == 7 && c.passivePerception() == 16 && c.passiveInvestigation() == 15);
    // An import's override already has them.
    c.initiativeOverride = 7;
    c.passivePerceptionOverride = 16;
    CHECK(c.initiative() == 7 && c.passivePerception() == 16);
    c.initiativeOverride.reset();
    c.passivePerceptionOverride.reset();
    // 2024: 60 ft more (10 ft or more), initiative + proficiency, no passive bonus.
    c.edition = 2024;
    CHECK(dnd::spellRangeWithFeats(c, "120 feet", true) == "180 feet");
    CHECK(dnd::spellRangeWithFeats(c, "5 feet", true) == "5 feet");
    CHECK(c.initiative() == 2 + 3 && c.passivePerception() == 11);
}

// The DM records what an unrecorded improvement level was (#376), as Manage character reads it.
TEST(record_asi_levels) {
    CHECK((dnd::asiLevels("Fighter", 2014) == std::vector<int>{4, 6, 8, 12, 14, 16, 19}));
    CHECK((dnd::asiLevels("Rogue", 2024) == std::vector<int>{4, 8, 10, 12, 16, 19}));
    dnd::Character c;
    c.classes.push_back({"Sorcerer", "", 5, 6, 0});
    c.abilities = {8, 14, 14, 10, 12, 17};
    c.features.push_back({"Ability Score Improvement", "Sorcerer 4", "Raise your scores."}); // an import's, unlabelled
    c.features.push_back({"Spell Sniper", "Feat", "Your range doubles."});
    CHECK(!dnd::asiRecord(c, "Sorcerer", 4).known);
    // A feat on the sheet: labelled for the level, nothing added to the scores.
    dnd::recordAsi(c, "Sorcerer", 4, "Spell Sniper", {0, 0, 0, 0, 0, 1}, false);
    const auto r = dnd::asiRecord(c, "Sorcerer", 4);
    CHECK(r.known && r.feat == "Spell Sniper" && r.increase[5] == 1 && c.abilities[5] == 17);
    CHECK(c.features.size() == 1 && c.features[0].source == "Feat, Sorcerer 4" &&
          c.features[0].text == "Your range doubles.\n\nChosen: CHA +1");
    // An increase, applied to the scores.
    dnd::recordAsi(c, "Sorcerer", 8, "", {0, 1, 1, 0, 0, 0}, true);
    const auto r8 = dnd::asiRecord(c, "Sorcerer", 8);
    CHECK(r8.known && r8.feat.empty() && r8.increase[1] == 1 && r8.increase[2] == 1 && c.abilities[1] == 15);
    // A missing feat is added with its text.
    dnd::recordAsi(c, "Sorcerer", 12, "Alert", {}, false, "Always on the lookout.");
    CHECK(dnd::asiRecord(c, "Sorcerer", 12).feat == "Alert" && c.features.back().text == "Always on the lookout.");
}

// D&D Beyond's Other modifier adds to a score; an Override is the score whatever else applies (#379).
TEST(ability_other_modifier_and_override) {
    dnd::Character c;
    c.abilities = {10, 14, 12, 8, 13, 15};
    c.abilityOther[1] = 2;
    CHECK(c.score(dnd::Dex) == 16);
    dnd::CharacterEffect belt;
    belt.abilityBonus[1] = 1;
    c.effects.push_back(belt);
    CHECK(c.score(dnd::Dex) == 17);
    c.abilityOverride[1] = 12;
    CHECK(c.score(dnd::Dex) == 12 && c.modifier(dnd::Dex) == 1);
    c.abilityOverride[1] = 0;
    CHECK(c.score(dnd::Dex) == 17);
    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->abilityOther[1] == 2 && back->abilityOverride[1] == 0);
    c.abilityOverride[5] = 19;
    const auto back2 = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back2 && back2->abilityOverride[5] == 19 && back2->score(dnd::Cha) == 19);
}

TEST(character_unarmed_strike) {
    // Every sheet has an Unarmed Strike, like D&D Beyond's (#490): 1 + STR, proficient.
    dnd::Character c;
    c.classes = {{"Fighter", "", 4, 10, 0}};
    c.abilities = {16, 12, 10, 10, 10, 10};
    auto d = dnd::derivedAttacks(c);
    CHECK(d.size() == 1 && d[0].name == "Unarmed Strike" && d[0].toHit == "+5" && d[0].damage == "4 bludgeoning");
    c.abilities[0] = 6; // never below 0 damage
    CHECK(dnd::derivedAttacks(c)[0].damage == "0 bludgeoning");
    // A Monk: Martial Arts, the better of STR and DEX and the Martial Arts die (2014 d6 at 5, 2024 d8 at 5).
    c.classes = {{"Monk", "", 5, 8, 0}};
    c.abilities = {10, 18, 10, 10, 16, 10};
    d = dnd::derivedAttacks(c);
    CHECK(dnd::martialArtsDie(c) == 6 && d[0].toHit == "+7" && d[0].damage == "1d6+4 bludgeoning");
    c.edition = 2024;
    CHECK(dnd::martialArtsDie(c) == 8 && dnd::derivedAttacks(c)[0].damage == "1d8+4 bludgeoning");
    c.classes[0].level = 17;
    CHECK(dnd::martialArtsDie(c) == 12);
    c.classes[0].level = 1;
    c.edition = 2014;
    CHECK(dnd::martialArtsDie(c) == 4);
    // One the character lists already (by hand, or from an import) isn't added twice.
    c.attacks.push_back({"Unarmed strike", "+9", "1d10+4 bludgeoning", "5 ft.", "", ""});
    CHECK(dnd::derivedAttacks(c).empty() && dnd::sheetAttacks(c).size() == 1);
    // Its damage roll takes damage effects, like a weapon's.
    c.attacks.clear();
    c.effects.push_back({"Rage", "Feature", 0, 0, 100, "", "+2", "", "", "", "", "", "", 0, "", false, {}, {}});
    CHECK(dnd::withEffects(c, "Unarmed Strike damage", "1d4+4") == "1d4+4+2");
    CHECK(dnd::playerSheetJson(c, {}, {}).find(R"("derivedAttacks":[{"damage":"1d4+4 bludgeoning")") !=
          std::string::npos);
}

TEST(character_deflect_missiles) {
    // Deflect Missiles: its stored row (from D&D Beyond) is a damage reduction; the throw back is worked out (#489).
    dnd::Character c;
    c.classes = {{"Monk", "", 5, 8, 0}};
    c.abilities = {10, 18, 10, 10, 16, 10};
    c.features = {{"Deflect Missiles", "Monk 3",
                   "When you do so, the damage you take from the attack is reduced by 1d10 + your Dexterity modifier "
                   "+ your monk level. If you catch a missile, you can spend 1 ki point to make a ranged attack."}};
    c.attacks = {{"Deflect Missiles", "", "1d10 + 9", "", "Reaction", ""}};
    CHECK(dnd::reducesDamage(c, c.attacks[0]));
    CHECK(!dnd::reducesDamage(c, {"Dart", "+7", "1d4+4 piercing", "20/60 ft.", "", ""}));
    const auto d = dnd::derivedAttacks(c);
    CHECK(d.size() == 2 && d[1].name == "Deflect Missiles: throw back" && d[1].toHit == "+7" &&
          d[1].damage == "1d6+4" && d[1].range == "20/60 ft.");
    // A reduction takes no damage effects; the throw back does.
    c.effects.push_back({"Bless?", "Custom", 0, 0, 100, "", "+2", "", "", "", "", "", "", 0, "", false, {}, {}});
    CHECK(dnd::withEffects(c, "Deflect Missiles reduction", "1d10+9") == "1d10+9");
    CHECK(dnd::withEffects(c, "Deflect Missiles: throw back damage", "1d6+4") == "1d6+4+2");
    const std::string j = dnd::playerSheetJson(c, {}, {});
    CHECK(j.find(R"("name":"Deflect Missiles","notes":"Reaction","range":"","reduction":true)") != std::string::npos);
    // 2024: Deflect Attacks' redirect, a DEX save against two Martial Arts dice.
    c.edition = 2024;
    c.features = {{"Deflect Attacks", "Monk 3", "Reduce the damage..."}};
    const auto r = dnd::derivedAttacks(c);
    CHECK(r.size() == 2 && r[1].name == "Deflect Attacks: redirect" && r[1].toHit == "DC 15 DEX" &&
          r[1].damage == "2d8+4");
}

TEST(character_actions_per_action_and_json) {
    dnd::Character c;
    c.name = "Tenzin";
    c.classes = {{"Monk", "", 5, 8, 0}};
    c.abilities = {10, 18, 12, 10, 16, 8};
    c.spellcastingAbility = "wis";
    CHECK(dnd::attacksPerAction(c) == 1);
    c.features.push_back({"Extra Attack", "Monk 5", "Attack twice."});
    CHECK(dnd::attacksPerAction(c) == 2);
    c.classes = {{"Fighter", "", 11, 10, 0}};
    c.features.clear();
    CHECK(dnd::attacksPerAction(c) == 3);
    c.classes[0].level = 20;
    CHECK(dnd::attacksPerAction(c) == 4);

    c.attacks = {{"Quarterstaff", "+7", "1d6+4 bludgeoning", "5 ft.", "Versatile", "1d8+4 bludgeoning"},
                 {"Flurry of Blows", "+7", "1d6+4 bludgeoning", "5 ft.", "Bonus action", ""}};
    CHECK(dnd::attackActivation(c.attacks[0]) == 1 && dnd::attackActivation(c.attacks[1]) == 2);
    // An unequipped weapon in the inventory has no attack row; one not in the inventory keeps it.
    dnd::CharacterItem staff;
    staff.name = "Quarterstaff";
    c.items = {staff};
    CHECK(dnd::weaponUnequipped(c, c.attacks[0]) && !dnd::weaponUnequipped(c, c.attacks[1]));
    c.items[0].equipped = true;
    CHECK(!dnd::weaponUnequipped(c, c.attacks[0]));
    c.items.clear();
    c.actions = {{"Patient Defense", "Class", "Spend 1 ki to Dodge.", 2},
                 {"Ki Points", "Class", "You have 5 points.", 0}};
    dnd::CharacterSpell sp;
    sp.name = "Shocking Grasp";
    sp.ability = "con";
    c.spells = {sp};
    // Spell attack uses its own ability (CON +1 + prof +6 at level 20 = +7) rather than WIS (+3 + 6 = +9).
    CHECK(dnd::spellAttackBonusFor(c, c.spells[0]) == 7);

    const auto back = dnd::characterFromJson(dnd::characterToJson(c));
    CHECK(back && back->attacks[0].versatile == "1d8+4 bludgeoning" && back->actions.size() == 2 &&
          back->actions[0].activation == 2 && back->spells[0].ability == "con");
}

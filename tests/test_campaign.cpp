#include "test_framework.h"

#include "core/campaign.h"
#include "core/note.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

namespace fs = std::filesystem;

namespace {
// Fresh writable copy of the fixture vault for each test.
std::string copyVault(const std::string& name) {
    const std::string dir = "test_vault_" + name;
    fs::remove_all(dir);
    fs::copy(std::string(DND_TEST_FIXTURES) + "/vault", dir, fs::copy_options::recursive);
    return dir;
}
} // namespace

TEST(campaign_vault_discovery) {
    const std::string vault = copyVault("discovery");
    CHECK(dnd::isObsidianVault(vault));
    CHECK(!dnd::isObsidianVault(vault + "/World"));
    CHECK((dnd::findCampaignFolders(vault) ==
           std::vector<std::string>{"World/Campaigns/Second Arc", "World/Campaigns/The Test"}));
    const auto pcs = dnd::findNotesWithTag(vault, "pc");
    CHECK(pcs.size() == 2 && pcs[0].title == "Elm" && pcs[0].relativePath == "World/Characters/PCs/Elm.md");
    CHECK(pcs[1].title == "Leif"); // flow-style tags list
    fs::remove_all(vault);
}

TEST(campaign_helpers) {
    CHECK(dnd::safeNoteName("Goblin: ambush/at the [bridge]?") == "Goblin ambushat the bridge");
    CHECK(dnd::safeNoteName("  ...  ") == "Untitled");
    CHECK(dnd::wikilinkTarget("[[Elm]]") == "Elm");
    CHECK(dnd::wikilinkTarget("[[Elm|the elf]]") == "Elm");
    CHECK(dnd::wikilinkTarget(" Plain ") == "Plain");
}

TEST(campaign_party_round_trip_and_conflicts) {
    const std::string vault = copyVault("party");
    auto campaign = dnd::Campaign::open(vault, "World/Campaigns/The Test", true);
    CHECK(campaign.has_value());
    if (!campaign) return;
    CHECK(fs::exists(campaign->dataDir() + "/Campaign.md"));
    CHECK(campaign->name() == "The Test");

    dnd::PartyMember elm;
    elm.name = "Elm";
    elm.player = "Sam";
    elm.className = "Ranger";
    elm.level = 5;
    elm.armorClass = 15;
    elm.maxHp = 44;
    elm.initiativeModifier = 3;
    elm.passivePerception = 15;
    elm.pcNote = "Elm";
    CHECK(campaign->saveMember(elm) == dnd::SaveResult::Saved);

    const auto party = campaign->loadParty();
    CHECK(party.size() == 1);
    if (party.empty()) return;
    CHECK(party[0].className == "Ranger" && party[0].maxHp == 44 && party[0].pcNote == "Elm");
    CHECK(fs::u8path(party[0].file).filename() == "Elm.json" &&
          fs::u8path(party[0].file).parent_path().filename() == "Characters");
    CHECK(dnd::readFile(party[0].file)->find("\"dnd-toolbox-character\"") != std::string::npos);

    // Changed on disk since it was loaded: a conflict, until reloaded.
    { std::ofstream(party[0].file, std::ios::app) << "\n"; }
    dnd::PartyMember stale = party[0];
    stale.armorClass = 16;
    CHECK(campaign->saveMember(stale) == dnd::SaveResult::Conflict);
    dnd::PartyMember fresh = campaign->loadParty()[0];
    fresh.armorClass = 16;
    CHECK(campaign->saveMember(fresh) == dnd::SaveResult::Saved);
    CHECK(campaign->loadParty()[0].armorClass == 16);

    // Rename moves the file.
    fresh.name = "Elm the Ranger";
    CHECK(campaign->saveMember(fresh) == dnd::SaveResult::Saved);
    CHECK(fs::exists(campaign->dataDir() + "/Characters/Elm the Ranger.json"));
    CHECK(!fs::exists(campaign->dataDir() + "/Characters/Elm.json"));
    CHECK(campaign->removeMember(fresh) && campaign->loadParty().empty());
    fs::remove_all(vault);
}

TEST(campaign_encounter_table_round_trip) {
    dnd::SavedEncounter e;
    e.name = "Goblin ambush";
    e.status = "in-progress";
    e.round = 2;
    e.activeIndex = 1;
    dnd::Combatant a;
    a.name = "Goblin | boss";
    a.initiativeModifier = 2;
    a.initiative = 17;
    a.maxHp = 21;
    a.hp = 9;
    a.armorClass = 17;
    a.toggleCondition(11); // prone
    a.toggleCondition(10); // poisoned
    dnd::Combatant b;
    b.name = "Elm";
    b.isPlayer = true;
    b.initiativeModifier = -1;
    b.initiative = 12;
    b.maxHp = b.hp = 44;
    b.armorClass = 15;
    e.combatants = {a, b};
    e.notes = "## Notes\n\nThey parley if the boss drops below half.\n";

    const std::string text = dnd::encounterNoteText(e);
    CHECK(text.find("| Goblin \\| boss | NPC | +2 | 17 | 9 | 21 | 17 | Poisoned, Prone |") != std::string::npos);
    const auto back = dnd::parseEncounterNote(text, "Goblin ambush");
    CHECK(back.status == "in-progress" && back.round == 2 && back.activeIndex == 1);
    CHECK(back.combatants.size() == 2);
    if (back.combatants.size() != 2) return;
    CHECK(back.combatants[0].name == "Goblin | boss" && back.combatants[0].hp == 9);
    CHECK(back.combatants[0].hasCondition(10) && back.combatants[0].hasCondition(11));
    CHECK(back.combatants[1].isPlayer && back.combatants[1].initiativeModifier == -1);
    CHECK(back.notes == e.notes);
    CHECK(back.map.empty() && text.find("map:") == std::string::npos);
    // The battle map it's fought on (#513), and taken off again.
    e.map = "Crypt: lower level";
    const std::string withMap = dnd::encounterNoteText(e);
    CHECK(dnd::parseEncounterNote(withMap, "Goblin ambush").map == "Crypt: lower level");
    e.map.clear();
    CHECK(dnd::parseEncounterNote(dnd::encounterNoteText(e, withMap), "Goblin ambush").map.empty());

    // Monster reference, XP and the lair entry survive a round trip.
    dnd::SavedEncounter t;
    t.name = "Dragon";
    t.status = "template";
    dnd::Combatant d;
    d.name = "Adult Red Dragon";
    d.monster = "Adult Red Dragon|MM";
    d.xp = 18000;
    dnd::Combatant lair;
    lair.name = "Lair actions";
    lair.isLair = true;
    lair.initiative = 20;
    t.combatants = {d, lair};
    const auto tb = dnd::parseEncounterNote(dnd::encounterNoteText(t), "Dragon");
    CHECK(tb.status == "template" && tb.combatants.size() == 2);
    if (tb.combatants.size() == 2) {
        CHECK(tb.combatants[0].monster == "Adult Red Dragon|MM" && tb.combatants[0].xp == 18000);
        CHECK(tb.combatants[1].isLair && tb.combatants[1].initiative == 20 && tb.combatants[1].monster.empty());
    }

    // A table edited by hand in Obsidian: reordered columns, a [[link]], missing columns.
    const auto hand =
        dnd::parseEncounterNote("# X\n\n| Name | AC | HP |\n|---|---|---|\n| [[Medire Thorne]] | 13 | 30 |\n", "X");
    CHECK(hand.combatants.size() == 1 && hand.combatants[0].name == "Medire Thorne");
    CHECK(hand.combatants[0].armorClass == 13 && hand.combatants[0].maxHp == 30 && !hand.combatants[0].isPlayer);
}

TEST(campaign_encounters_and_loot_log_files) {
    const std::string vault = copyVault("files");
    auto campaign = dnd::Campaign::open(vault, "World/Campaigns/The Test", true);
    if (!campaign) return;
    dnd::SavedEncounter e;
    e.name = "Bridge: trolls?";
    dnd::Combatant troll;
    troll.name = "Troll";
    troll.maxHp = troll.hp = 84;
    e.combatants = {troll};
    CHECK(campaign->saveEncounter(e) == dnd::SaveResult::Saved);
    CHECK(fs::exists(campaign->dataDir() + "/Encounters/Bridge trolls.md"));
    const auto loaded = campaign->loadEncounters();
    CHECK(loaded.size() == 1 && loaded[0].combatants.size() == 1 && loaded[0].combatants[0].maxHp == 84);

    CHECK(campaign->appendLoot("2026-12-01", "Hoard CR 5-10 (4,509 gp)", {"2,000 gp", "Potion of Healing [common]"}));
    CHECK(campaign->appendLoot("2026-12-08", "Individual CR 0-4 (12 gp)", {"12 gp"}));
    const auto log = campaign->loadLootLog();
    CHECK(log.size() == 2 && log[0].heading == "2026-12-01 - Hoard CR 5-10 (4,509 gp)" && log[0].lines.size() == 2);
    CHECK(dnd::Note::parse(*dnd::readFile(campaign->dataDir() + "/Loot Log.md")).get("dnd-toolbox", "") == "loot-log");

    // Linked campaigns are discovered even outside a "Campaigns" folder.
    fs::create_directories(vault + "/Side Quests/Heist");
    CHECK(dnd::Campaign::open(vault, "Side Quests/Heist", true).has_value());
    const auto folders = dnd::findCampaignFolders(vault);
    CHECK(std::find(folders.begin(), folders.end(), "Side Quests/Heist") != folders.end());
    CHECK(!dnd::Campaign::open(vault, "Nope", false).has_value());
    fs::remove_all(vault);
}

TEST(campaign_obsidian_config) {
    CHECK(dnd::windowsPathToWsl("C:\\Users\\User\\LORE DOCS\\DND\\DND") == "/mnt/c/Users/User/LORE DOCS/DND/DND");
    CHECK(dnd::windowsPathToWsl("/home/me/vault") == "/home/me/vault");
    const auto vaults = dnd::parseObsidianConfig(
        R"({"vaults":{"a1":{"path":"C:\\Vaults\\DND","ts":1,"open":true},"b2":{"path":"/home/me/notes"}}})");
    CHECK(vaults.size() == 2);
    CHECK(std::find(vaults.begin(), vaults.end(), "C:\\Vaults\\DND") != vaults.end());
    CHECK(dnd::parseObsidianConfig("nope").empty());
}

TEST(campaign_party_spell_slots_round_trip) {
    dnd::PartyMember m;
    m.name = "Elara";
    m.className = "Warlock";
    m.slotsMax = {4, 3, 2};
    m.slotsUsed = {1, 0, 2};
    m.pactSlots = 2;
    m.pactLevel = 3;
    m.pactUsed = 1;
    m.resources = {{"Channel Divinity", 2, 1, true}, {"Rage", 3, 0, false}};
    m.spellList = "Elara";
    const std::string text = dnd::partyMemberNoteText(m, "");
    CHECK(text.find("spell-slots: 4, 3, 2") != std::string::npos);
    CHECK(text.find("Channel Divinity: 1/2 short") != std::string::npos);
    const auto back = dnd::parsePartyMemberNote(text, "Elara");
    CHECK(back.slotsMax == m.slotsMax && back.slotsUsed == m.slotsUsed);
    CHECK(back.pactSlots == 2 && back.pactLevel == 3 && back.pactUsed == 1);
    CHECK(back.resources == m.resources && back.spellList == "Elara");

    auto rested = back;
    rested.shortRest();
    CHECK(rested.pactUsed == 0 && rested.resources[0].used == 0 && rested.slotsUsed[0] == 1);
    rested.longRest();
    CHECK(rested.slotsUsed[0] == 0 && rested.slotsUsed[2] == 0);

    // Members without spellcasting don't get the extra properties.
    dnd::PartyMember fighter;
    fighter.name = "Brom";
    const std::string plain = dnd::partyMemberNoteText(fighter, "");
    CHECK(plain.find("spell-slots") == std::string::npos && plain.find("resources") == std::string::npos);
}

TEST(campaign_standard_spell_slots) {
    using Slots = std::array<int, 9>;
    CHECK((dnd::standardSlots("Wizard", 5, 2014).slots == Slots{4, 3, 2, 0, 0, 0, 0, 0, 0}));
    CHECK(dnd::standardSlots("Cleric", 20, 2014).slots[8] == 1);
    CHECK((dnd::standardSlots("Paladin", 5, 2014).slots == Slots{4, 2, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(dnd::standardSlots("Paladin", 1, 2014).slots[0] == 0);
    CHECK(dnd::standardSlots("Ranger", 1, 2024).slots[0] == 2);
    CHECK((dnd::standardSlots("Fighter (Eldritch Knight)", 7, 2014).slots == Slots{4, 2, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(dnd::standardSlots("Fighter", 7, 2014).slots[0] == 0);
    const auto w = dnd::standardSlots("Warlock", 11, 2014);
    CHECK(w.pactSlots == 3 && w.pactLevel == 5 && w.slots[0] == 0);
    CHECK(dnd::standardSlots("Warlock", 3, 2014).pactLevel == 2);
}

TEST(campaign_level_from_class_line) {
    CHECK(dnd::levelFromClassLine("Warlock, The Fathomless (4)") == 4);
    CHECK(dnd::levelFromClassLine("Fighter (3), Wizard ( 2 )") == 5);
    CHECK(dnd::levelFromClassLine("Rogue") == 0);
    CHECK(dnd::levelFromClassLine("Cleric (Life domain)") == 0);
    CHECK(dnd::levelFromClassLine("Bard (15) / Paladin (9)") == 20);
}

TEST(campaign_player_page_sections) {
    dnd::PlayerPageInfo info{"A war-torn coast.", "- Flanking gives advantage\n- Potions: bonus action", "Fridays 7 pm",
                             "[World map](https://example.com/map)"};
    const std::string text = dnd::playerPageText(info);
    const auto back = dnd::parsePlayerPage(text);
    CHECK(back.description == info.description && back.rules == info.rules && back.schedule == info.schedule &&
          back.links == info.links);
    CHECK(dnd::parsePlayerPage("# Title\n## House Rules\nNo crits\n## Other\nx").rules == "No crits");
    CHECK(dnd::parsePlayerPage("").empty());
}

TEST(campaign_backups_out_of_graph) {
    const std::string vault = copyVault("backups");
    const fs::path root(vault);
    const auto write = [&](const std::string& rel, const std::string& text) {
        fs::create_directories((root / rel).parent_path());
        dnd::writeFileAtomic((root / rel).string(), text);
    };
    write("DnD Toolbox Backups/Templates/Template, NPC (2026-12-01).md", "old npc");
    write("World/Campaigns/The Test/DnD Toolbox/Archive/Party/Leif.md", "old leif");
    write("World/Campaigns/The Test/DnD Toolbox/Campaign.md", "---\ndnd-toolbox: campaign\n---\n");
    // Already moved once with the same text (dropped), and a different copy (kept as " (2)").
    write(".dnd-toolbox/backups/World/Campaigns/The Test/Archive/Party/Leif.md", "old leif");
    write("World/Campaigns/The Test/DnD Toolbox/Archive/Party/Oddvar.md", "new oddvar");
    write(".dnd-toolbox/backups/World/Campaigns/The Test/Archive/Party/Oddvar.md", "older oddvar");
    CHECK(dnd::moveBackupsOutOfGraph(vault) == 2);
    const fs::path b = root / ".dnd-toolbox/backups";
    CHECK(dnd::readFile((b / "Templates/Template, NPC (2026-12-01).md").string()).value_or("") == "old npc");
    CHECK(dnd::readFile((b / "World/Campaigns/The Test/Archive/Party/Leif.md").string()).value_or("") == "old leif");
    CHECK(dnd::readFile((b / "World/Campaigns/The Test/Archive/Party/Oddvar (2).md").string()).value_or("") ==
          "new oddvar");
    CHECK(!fs::exists(root / "DnD Toolbox Backups") &&
          !fs::exists(root / "World/Campaigns/The Test/DnD Toolbox/Archive"));
    CHECK(fs::exists(root / "World/Campaigns/The Test/DnD Toolbox/Campaign.md")); // the rest stays
    CHECK(dnd::moveBackupsOutOfGraph(vault) == 0);                                // nothing left to move
    fs::remove_all(vault);
}

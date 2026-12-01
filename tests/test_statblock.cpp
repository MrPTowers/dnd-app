#include "test_framework.h"

#include "core/statblock.h"

#include <filesystem>
#include <fstream>

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

TEST(statblock_parse_fantasy_statblocks_yaml) {
    const auto s = dnd::parseStatblock("name: Thorne Enforcer\nsize: Medium\ntype: humanoid\nac: 16 (chain shirt)\n"
                                       "hp: 52\nhit_dice: 8d8 + 16\nstats: [16, 14, 14, 10, 12, 10]\ncr: 3\n");
    CHECK(s.has_value());
    if (!s) return;
    CHECK(s->name == "Thorne Enforcer" && s->armorClass == 16 && s->hitPoints == 52 && s->hitDice == "8d8 + 16");
    CHECK(s->initiativeModifier == 2 && s->stats[0] == 16 && s->challenge == "3" && s->sizeType == "Medium humanoid");
    const auto low = dnd::parseStatblock(
        "name: Rat\nhp: 1 (1d4 - 1)\nstats:\n  - 2\n  - 11\n  - 9\n  - 2\n  - 10\n  - 4\nmodifier: -1\n");
    CHECK(low && low->hitPoints == 1 && low->initiativeModifier == -1 && low->stats[1] == 11);
    CHECK(!dnd::parseStatblock("ac: 12\n").has_value()); // no name
}

TEST(statblock_round_trip_block) {
    dnd::Statblock s;
    s.name = "Goblin Boss";
    s.armorClass = 17;
    s.hitPoints = 21;
    s.hitDice = "6d6";
    s.initiativeModifier = 2;
    s.stats = {10, 14, 10, 10, 8, 10};
    s.challenge = "1";
    const std::string block = dnd::statblockBlock(s);
    CHECK(block.rfind("```statblock\n", 0) == 0);
    const auto inner = block.substr(13, block.size() - 13 - 4);
    const auto back = dnd::parseStatblock(inner);
    CHECK(back && back->name == "Goblin Boss" && back->hitPoints == 21 && back->armorClass == 17 &&
          back->initiativeModifier == 2 && back->stats[1] == 14);
}

TEST(statblock_find_in_vault_and_templates) {
    namespace fs = std::filesystem;
    const std::string root = "test_statblocks";
    fs::remove_all(root);
    fs::copy(std::string(DND_TEST_FIXTURES) + "/vault", root, fs::copy_options::recursive);
    std::ofstream(root + "/World/Characters/NPCs/Enforcer.md")
        << "---\ntags: [npc]\n---\n# Enforcer\n\n```statblock\nname: Enforcer\nac: 15\nhp: 30\n```\n";
    dnd::VaultIndex vault;
    vault.open(root);
    const auto blocks = dnd::findStatblocks(vault);
    CHECK(blocks.size() == 1 && blocks[0].statblock.hitPoints == 30 &&
          blocks[0].notePath == "World/Characters/NPCs/Enforcer.md");
    CHECK(dnd::folderForTag(vault, "npc") == "World/Characters/NPCs");
    CHECK(dnd::folderForTag(vault, "nothing").empty());
    fs::remove_all(root);

    const std::string tpl =
        "---\ntags:\n  - npc\n---\n# <% tp.file.title %>\nCreated <% tp.date.now(\"YYYY-MM-DD\") %>\n"
        "<%* tR += 'x' %>Race: \n";
    CHECK(dnd::applyTemplate(tpl, "Hugo", "2026-12-01") ==
          "---\ntags:\n  - npc\n---\n# Hugo\nCreated 2026-12-01\nRace: \n");
}

TEST(statblock_improve_character_templates) {
    const std::string npc = "---\ntags:\n  - npc\n---\n# <% tp.file.title %>\n\n## Character Info\n\nRace: \nAge: \n"
                            "Gender: \nDescription: \nVoice: \n\n## Backstory\n";
    const std::string improved = dnd::improveCharacterTemplate(npc, false);
    CHECK(dnd::isImprovedTemplate(improved) && !dnd::isImprovedTemplate(npc));
    CHECK(improved.find("tags:\n  - npc\n") != std::string::npos); // original property kept verbatim
    CHECK(improved.find("race:\n") != std::string::npos && improved.find("status: alive\n") != std::string::npos);
    CHECK(improved.find("first-seen:\n") != std::string::npos);
    CHECK(improved.find("> [!summary] Quick reference\n> **Voice:**") != std::string::npos);
    CHECK(improved.find("Race: \n") == std::string::npos && improved.find("Voice: \n") == std::string::npos);
    CHECK(improved.find("Description: \n") != std::string::npos && improved.find("## Backstory") != std::string::npos);
    CHECK(improved.find("# <% tp.file.title %>\n\n> [!summary]") != std::string::npos); // right under the title
    CHECK(dnd::improveCharacterTemplate(improved, false) == improved);                  // idempotent
    const std::string pc =
        dnd::improveCharacterTemplate("---\ntags: [pc]\n---\n# T\n\nPlayer: \nClass: \nRace: Elf\n", true);
    CHECK(pc.find("player:\n") != std::string::npos && pc.find("level: 1\n") != std::string::npos);
    CHECK(pc.find("Player: \n") == std::string::npos &&
          pc.find("Race: Elf\n") != std::string::npos); // filled lines stay
    CHECK(pc.find("**Personality:**") != std::string::npos);
}

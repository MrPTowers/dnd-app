#include "test_framework.h"

#include "core/ability_scores.h"
#include "core/bestiary.h"

namespace {

const char* kMM = R"json({"monster": [
  {"name": "Goblin", "source": "MM", "reprintedAs": ["Goblin Warrior|XMM"], "size": ["S"],
   "type": {"type": "humanoid", "tags": ["goblinoid"]}, "alignment": ["N", "E"],
   "ac": [{"ac": 15, "from": ["{@item leather armor|phb}", "{@item shield|phb}"]}],
   "hp": {"average": 7, "formula": "2d6"}, "speed": {"walk": 30},
   "str": 8, "dex": 14, "con": 10, "int": 10, "wis": 8, "cha": 8,
   "skill": {"stealth": "+6"}, "senses": ["darkvision 60 ft."], "passive": 9,
   "languages": ["Common", "Goblin"], "cr": "1/4",
   "trait": [{"name": "Nimble Escape", "entries": ["The goblin can take the {@action Disengage} action."]}],
   "action": [{"name": "Scimitar", "entries": ["{@atk mw} {@hit 4} to hit, reach 5 ft., one target. {@h}5 ({@damage 1d6 + 2}) slashing damage."]}]},
  {"name": "Adult Red Dragon", "source": "MM", "size": ["H"], "type": "dragon", "alignment": ["C", "E"],
   "ac": [{"ac": 19, "from": ["natural armor"]}], "hp": {"average": 256, "formula": "19d12 + 133"},
   "speed": {"walk": 40, "climb": 40, "fly": 80}, "str": 27, "dex": 10, "con": 25, "int": 16, "wis": 13, "cha": 21,
   "immune": ["fire"], "cr": {"cr": "17", "lair": "18"}, "legendaryGroup": {"name": "Red Dragon", "source": "MM"},
   "trait": [{"name": "Legendary Resistance (3/Day)", "entries": ["If the dragon fails a saving throw, it can choose to succeed instead."]}],
   "legendary": [{"name": "Tail Attack", "entries": ["The dragon makes a tail attack."]}]},
  {"name": "Werewolf", "source": "MM", "size": ["M"], "type": "humanoid", "alignment": ["C", "E"], "ac": [11],
   "hp": {"average": 58, "formula": "9d8 + 18"}, "speed": {"walk": 30}, "str": 15, "dex": 13, "con": 14, "int": 10, "wis": 11, "cha": 10,
   "immune": [{"immune": ["bludgeoning", "piercing", "slashing"], "note": "from nonmagical attacks that aren't silvered", "cond": true}],
   "cr": "3"}
]})json";

const char* kOther = R"json({"monster": [
  {"name": "Goblin Warrior", "source": "XMM", "size": ["S"], "type": {"type": "fey", "tags": ["goblinoid"]},
   "alignment": ["C", "N"], "ac": [15], "hp": {"average": 10, "formula": "3d6"}, "speed": {"walk": 30},
   "str": 8, "dex": 15, "con": 10, "int": 10, "wis": 8, "cha": 8, "cr": "1/4", "initiative": {"proficiency": 1},
   "action": [{"name": "Scimitar", "entries": ["{@atkr m} {@hit 4}, reach 5 ft. {@h}5 ({@damage 1d6 + 2}) Slashing damage."]}]},
  {"name": "Snaggle", "source": "HOME", "_copy": {"name": "Goblin", "source": "MM", "_mod": {
     "*": {"mode": "replaceTxt", "replace": "the goblin", "with": "Snaggle", "flags": "i"},
     "action": {"mode": "appendArr", "items": {"name": "Bite", "entries": ["{@atk mw} {@hit 2} to hit. {@h}1 ({@damage 1d4}) piercing damage."]}}}},
   "hp": {"average": 12, "formula": "3d6 + 2"}},
  {"name": "Orphan", "source": "HOME", "_copy": {"name": "Missing", "source": "MM"}}
]})json";

const dnd::Monster* find(const std::vector<dnd::Monster>& list, const std::string& name) {
    for (const auto& m : list)
        if (m.name == name) return &m;
    return nullptr;
}

} // namespace

TEST(bestiary_parses_core_fields) {
    std::vector<std::string> warnings;
    const auto monsters = dnd::parseBestiary({kMM, kOther, "not json"}, &warnings);
    CHECK(warnings.size() == 1);
    CHECK(monsters.size() == 5); // the orphan copy is skipped
    const auto* g = find(monsters, "Goblin");
    CHECK(g != nullptr);
    CHECK(g->sizeType == "Small humanoid (goblinoid)");
    CHECK(g->alignment == "neutral evil");
    CHECK(g->armorClass == 15 && g->armorNote == "leather armor, shield");
    CHECK(g->hitPoints == 7 && g->hitDice == "2d6");
    CHECK(g->initiativeBonus == 2);
    CHECK(g->skills == "Stealth +6");
    CHECK(g->challenge == "1/4" && g->xp == 50);
    CHECK(g->actions.size() == 1 && g->traits.size() == 1);
    CHECK(g->reprintedAs == "Goblin Warrior|XMM");
}

TEST(bestiary_legendary_and_damage) {
    const auto monsters = dnd::parseBestiary({kMM});
    const auto* d = find(monsters, "Adult Red Dragon");
    CHECK(d->speed == "40 ft., climb 40 ft., fly 80 ft.");
    CHECK(d->immune == std::vector<std::string>{"fire"});
    CHECK(d->xp == 18000);
    CHECK(d->legendaryActions == 3 && d->legendaryResistances == 3 && d->hasLair);
    const auto* w = find(monsters, "Werewolf");
    CHECK(w->immune.empty()); // conditional immunity isn't applied automatically
    CHECK(w->immuneText.find("nonmagical") != std::string::npos);
}

TEST(bestiary_2024_initiative_and_copies) {
    const auto monsters = dnd::parseBestiary({kMM, kOther});
    const auto* gw = find(monsters, "Goblin Warrior");
    CHECK(gw->initiativeBonus == 4); // DEX +2, proficiency 2
    const auto* s = find(monsters, "Snaggle");
    CHECK(s != nullptr && s->hitPoints == 12 && s->armorClass == 15);
    CHECK(s->actions.size() == 2 && s->actions[1].name == "Bite");
    CHECK(s->traits[0].text[0].find("Snaggle can take") != std::string::npos);
    CHECK(s->reprintedAs.empty());
}

TEST(bestiary_editions) {
    const auto monsters = dnd::parseBestiary({kMM, kOther});
    const auto* g = find(monsters, "Goblin");
    const auto* gw = find(monsters, "Goblin Warrior");
    CHECK(dnd::monsterInEdition(*g, 2014) && !dnd::monsterInEdition(*g, 2024));
    CHECK(!dnd::monsterInEdition(*gw, 2014) && dnd::monsterInEdition(*gw, 2024));
    const auto* w = find(monsters, "Werewolf");
    CHECK(dnd::monsterInEdition(*w, 2014) && dnd::monsterInEdition(*w, 2024));
}

TEST(bestiary_challenge_and_xp) {
    CHECK(dnd::challengeValue("1/8") == 0.125);
    CHECK(dnd::challengeValue("") < 0);
    CHECK(dnd::xpForChallenge("0") == 10);
    CHECK(dnd::xpForChallenge("5") == 1800);
    CHECK(dnd::xpForChallenge("30") == 155000);
    CHECK(dnd::xpForChallenge("31") == 0);
    CHECK(dnd::abilityModifier(9) == -1 && dnd::abilityModifier(10) == 0 && dnd::abilityModifier(27) == 8);
}

TEST(bestiary_text_segments) {
    const auto segs = dnd::monsterTextSegments(
        "{@atk mw} {@hit 4} to hit. {@h}5 ({@damage 1d6 + 2}) slashing. {@dc 13} {@recharge 5}");
    CHECK(segs.size() >= 5);
    CHECK(segs[0].bold && segs[0].text == "Melee Weapon Attack:");
    CHECK(segs[2].text == "+4" && segs[2].roll == "1d20+4");
    bool damage = false, dc = false;
    for (const auto& s : segs) {
        if (s.roll == "1d6+2" && s.text == "1d6 + 2") damage = true;
        if (s.roll.empty() && s.text.find("DC 13 (Recharge 5–6)") != std::string::npos) dc = true;
    }
    CHECK(damage && dc);
    const auto save = dnd::monsterTextSegments("{@actSave dex} {@dc 15}. {@actSaveFail} 10 damage.");
    CHECK(save[0].bold && save[0].text == "Dexterity Saving Throw:");
}

TEST(bestiary_text_links_and_styles) {
    const auto segs = dnd::monsterTextSegments("Cast {@spell Fireball|XPHB|fireball} on {@condition prone} foes, {@b "
                                               "bold} {@i soft}, {@filter a feat|feats|category=FS}.");
    bool link = false, cond = false, bold = false, italic = false, filter = false;
    for (const auto& s : segs) {
        if (s.link == "spell:Fireball|XPHB" && s.text == "fireball") link = true;
        if (s.link == "condition:prone|" && s.text == "prone") cond = true;
        if (s.bold && s.text == "bold") bold = true;
        if (s.italic && s.text == "soft") italic = true;
        if (s.link.empty() && s.text.find("a feat") != std::string::npos &&
            s.text.find("category") == std::string::npos)
            filter = true;
    }
    CHECK(link && cond && bold && italic && filter);
}

TEST(bestiary_edition_field) {
    // The 5etools "edition" field wins over the book; without it the book decides.
    CHECK(dnd::editionOf("one", "EFA") == 2024 && dnd::editionOf("classic", "XPHB") == 2014);
    CHECK(dnd::editionOf("", "XMM") == 2024 && dnd::editionOf("", "MM") == 2014);
    const auto monsters = dnd::parseBestiary(
        {R"({"monster":[{"name":"New Imp","source":"HB","edition":"one","size":["T"],"type":"fiend","cr":"1"},
                        {"name":"Old Imp","source":"HB","size":["T"],"type":"fiend","cr":"1"}]})"});
    const auto* n = find(monsters, "New Imp");
    const auto* o = find(monsters, "Old Imp");
    CHECK(n && n->edition == "one" && !dnd::monsterInEdition(*n, 2014) && dnd::monsterInEdition(*n, 2024));
    CHECK(o && dnd::monsterInEdition(*o, 2014));
}

TEST(bestiary_stat_block_markdown) {
    const auto monsters = dnd::parseBestiary({kMM});
    const std::string md = dnd::monsterStatBlockMarkdown(*find(monsters, "Goblin"));
    CHECK(md.rfind("*Small humanoid (goblinoid), neutral evil*", 0) == 0);
    CHECK(md.find("**Armor Class** 15 (leather armor, shield)") != std::string::npos);
    CHECK(md.find("**Hit Points** 7 (2d6)") != std::string::npos &&
          md.find("| 8 (-1) | 14 (+2) |") != std::string::npos);
    CHECK(md.find("**Senses** darkvision 60 ft., passive Perception 9") != std::string::npos);
    CHECK(md.find("**Challenge** 1/4 (50 XP)") != std::string::npos);
    CHECK(md.find("**Nimble Escape.** The goblin can take the Disengage action.") != std::string::npos);
    CHECK(md.find("### Actions") != std::string::npos &&
          md.find("**Scimitar.** Melee Weapon Attack: +4 to hit") != std::string::npos);
    CHECK(md.find("### Reactions") == std::string::npos);
}

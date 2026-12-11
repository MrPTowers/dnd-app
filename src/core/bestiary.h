#pragma once

// Monsters from the 5etools bestiary (bestiary/bestiary-*.json), plus the bits of text
// handling the encounter tracker's stat block card needs (rollable attacks and damage).

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

struct MonsterFeature {
    std::string name;              // "Scimitar", "Legendary Resistance (3/Day)"
    std::vector<std::string> text; // paragraphs, 5etools tags kept (see monsterTextSegments)
};

struct Monster {
    std::string name;
    std::string source;    // "MM", "XMM", ...
    std::string sizeType;  // "Small humanoid (goblinoid)"
    std::string alignment; // "neutral evil"
    int armorClass = 10;
    std::string armorNote; // "leather armor, shield"
    int hitPoints = 1;     // average
    std::string hitDice;   // "2d6", "" if none
    std::string speed;     // "30 ft., fly 60 ft."
    std::array<int, 6> stats{10, 10, 10, 10, 10, 10};
    int initiativeBonus = 0;
    std::string saves, skills, senses, languages;
    int passivePerception = 10;
    std::vector<std::string> resist, immune, vulnerable; // lower-case damage types ("fire")
    std::string resistText, immuneText, vulnerableText;  // as printed, with conditions
    std::string conditionImmune;
    std::string challenge = "0"; // "1/4", "10"
    int xp = 0;
    std::vector<MonsterFeature> traits, actions, bonusActions, reactions, legendary;
    int legendaryActions = 0;     // per round (0 if none)
    int legendaryResistances = 0; // per day (from "Legendary Resistance (3/Day)")
    bool hasLair = false;
    std::string reprintedAs;               // "Goblin Warrior|XMM" if a newer version exists
    std::string edition;                   // 5etools "edition": "one" (2024), "classic" (2014) or ""
    std::vector<std::string> environments; // "forest", "underdark", "planar" ... (lower case)

    std::string key() const { return name + "|" + source; }
};

// Parses every bestiary file's text together, so "_copy" monsters can be resolved across
// files. Files that fail to parse are reported in `warnings`.
std::vector<Monster> parseBestiary(const std::vector<std::string>& jsonTexts,
                                   std::vector<std::string>* warnings = nullptr);

// Monsters for one rules edition: 2014 hides the 2024 Monster Manual (XMM) and other 2024
// books; 2024 hides monsters that were reprinted in a 2024 book.
bool monsterInEdition(const Monster& m, int edition);
// True for the 2024 core books (XMM, XPHB, XDMG). Prefer editionOf when the entry is at hand.
bool is2024Source(const std::string& source);
// An entry's rules edition (2014 or 2024): its 5etools "edition" field when set ("one" = 2024,
// "classic" = 2014), else from its book (is2024Source).
int editionOf(const std::string& editionField, const std::string& source);

// "1/4" -> 0.25, "10" -> 10. -1 when unknown.
double challengeValue(const std::string& cr);
// XP for a challenge rating (the same in both editions). 0 when unknown.
int xpForChallenge(const std::string& cr);
// The highest whole CR worth at most `xp` (0 for CR 0 to 1/2 and below).
int challengeForXp(int xp);

// A piece of stat block text: plain text, or a roll ("+4" to hit, "1d6 + 2" damage).
struct TextSegment {
    std::string text;
    std::string roll;    // dice formula to roll on click ("" for plain text)
    bool bold = false;   // headings such as "Melee Weapon Attack:" / "Hit:", {@b ...}
    bool italic = false; // {@i ...}
    std::string link;    // reference link "spell:Fireball|XPHB" ({@spell ...}, {@condition ...}, ...)

    TextSegment() = default;
    TextSegment(std::string text_, std::string roll_ = "", bool bold_ = false)
        : text(std::move(text_)), roll(std::move(roll_)), bold(bold_) {}
};

// Turns 5etools-tagged text into segments: {@hit 4} -> "+4" (roll 1d20+4),
// {@damage 1d6 + 2} -> "1d6 + 2" (roll), {@dc 13} -> "DC 13", {@atk mw} -> "Melee Weapon
// Attack:", {@h} -> "Hit:", {@recharge 5} -> "(Recharge 5-6)", other tags -> their text.
std::vector<TextSegment> monsterTextSegments(const std::string& text);
// The segments' text joined: "Fire Breath {@recharge 5}" -> "Fire Breath (Recharge 5-6)".
std::string monsterPlainText(const std::string& text);
// The full stat block as markdown (the player page's details panel, #360): type, AC, HP, speed, the ability table,
// saves to challenge, then traits, actions, bonus actions, reactions and legendary actions.
std::string monsterStatBlockMarkdown(const Monster& m);

} // namespace dnd

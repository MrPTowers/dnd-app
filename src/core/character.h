#pragma once

// Characters: everything a character sheet holds, stored as JSON in the campaign
// ("<campaign>/DnD Toolbox/Characters/<Name>.json"), with a short summary written into the
// character's PC note. Characters are the party: the encounter tracker and the party card see
// them as PartyMembers (see toPartyMember).

#include <algorithm>
#include <array>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct PartyMember;

enum Ability { Str, Dex, Con, Int, Wis, Cha };
inline constexpr std::array<const char*, 6> kAbilityKeys{"str", "dex", "con", "int", "wis", "cha"};

struct SkillInfo {
    const char* name; // "Sleight of Hand"
    Ability ability;
};
const std::vector<SkillInfo>& characterSkills(); // the 18 skills, alphabetical

struct CharacterClass {
    std::string name;     // "Warlock"
    std::string subclass; // "The Fathomless"
    int level = 1;
    int hitDie = 8; // d8
    int hitDiceUsed = 0;
};

struct CharacterAttack {
    std::string name;   // "Longsword"
    std::string toHit;  // "+5" (or a save: "DC 13 DEX")
    std::string damage; // "1d8+3 slashing"
    std::string range;  // "5 ft." / "80/320 ft."
    std::string notes;
    std::string versatile; // a versatile weapon's two-handed damage ("1d8+4 bludgeoning"; "" = none) (#492)
};

// A saved roll ("Sneak Attack", "3d6").
struct CharacterRoll {
    std::string name;
    std::string formula;
};

struct CharacterSpell {
    std::string name;
    int level = 0; // 0 = cantrip
    bool prepared = false;
    bool alwaysPrepared = false;
    std::string source; // class or feature that grants it ("Warlock", "Fey Touched")
    std::string notes;
    // Casting it without a slot (from a feat or species): its own uses (0 = none) back on a short or
    // long rest, or a resource on the sheet several spells share ("Fey Touched"). Neither: unlimited.
    int uses = 0;
    int used = 0;
    bool shortRest = false;
    std::string resource;
    int edition = 0; // the rules it's from: 2014 ("Legacy") or 2024; 0 = the character's edition
    // D&D Beyond's own details (school, casting time, range, components, duration, description) as markdown, for a
    // spell 5etools has no entry for (homebrew); "" otherwise.
    std::string text;
    // Its own spellcasting ability ("con": an Air Genasi's Shocking Grasp) when it isn't the character's (#492).
    std::string ability;
};

// An active effect on the character (Bless, Rage, a custom one): what it changes and how long it lasts.
struct CharacterEffect {
    std::string name;                        // "Bless"
    std::string source;                      // "Spell", "Feature", "Item", "Condition", "Custom"
    int ac = 0;                              // added to the armor class
    int speed = 0;                           // added to the speed (ft.)
    int speedPercent = 100;                  // Haste 200, Slow 50 (after `speed`)
    std::string attack, damage, save, check; // roll terms added: "+1d4", "+2", "-1d4"
    std::string advantage, disadvantage;     // roll kinds: "attacks, saves, checks, dex saves"
    std::string resist;                      // "bludgeoning, piercing, slashing"
    std::string notes;
    int rounds = 0;                    // rounds left (0 = not counted)
    std::string until;                 // "short" or "long": ends on that rest ("" = no)
    bool concentration = false;        // ends when concentration on `name` ends
    std::array<int, 6> abilitySet{};   // a score becomes at least this (Belt of Hill Giant Strength: STR 21); 0 = no
    std::array<int, 6> abilityBonus{}; // added to a score
};

struct CharacterItem {
    std::string name;
    int quantity = 1;
    double weight = 0; // lb, each
    bool equipped = false;
    bool attuned = false;
    std::string notes;
    int spent = 0;                         // ammunition used since the last "Recover half"
    bool needsAttunement = false;          // its effect applies only while attuned
    std::optional<CharacterEffect> effect; // always on while equipped (Ring of Protection: AC +1, saves +1)
    // What D&D Beyond knows about it (empty for items added by hand):
    std::string type;           // "Weapon (shortsword)", "Wondrous item"
    std::string rarity;         // "Rare"
    std::string properties;     // "Finesse, Light, Vex"
    std::string cost;           // "25 gp"
    std::string attunementNote; // "by a wizard"
    std::string description;    // plain text
    // Containers, like D&D Beyond's: the container this item is in (its name; "" = carried), and for a
    // container from D&D Beyond its capacity (lb) and whether its contents weigh nothing (Bag of Holding).
    // Hand-added containers use containerRule's built-in table.
    std::string container;
    double capacity = 0;
    bool weightless = false;
    std::string tags;      // D&D Beyond's tags: "Damage, Utility"
    bool homebrew = false; // a homebrew item in D&D Beyond
    // Charges (Wand of Magic Missiles, a Sending Stone): how many and how many are spent, when they come back
    // ("short", "long", "dawn" or "" for by hand) and how (D&D Beyond's "regains 1d4 charges daily at dawn").
    int charges = 0;
    int chargesUsed = 0;
    std::string chargesReset;
    std::string chargesNote;
};

// What a container holds: its capacity in lb (0 = no weight limit) and whether its contents count toward
// the carried weight. Empty when the item isn't a container (from D&D Beyond, or by name: Backpack 30 lb,
// Bag of Holding 500 lb weightless, Pouch 6 lb, Sack 30 lb, Chest 300 lb...).
struct ContainerRule {
    double capacity = 0;
    bool weightless = false;
};
std::optional<ContainerRule> containerRule(const CharacterItem& item);

// Adds `amount` coins of one type (0 cp, 1 sp, 2 ep, 3 gp, 4 pp), or removes them when negative. Removing
// more than the wallet holds of that coin breaks larger coins first (3 sp from a wallet of gold: one gp
// becomes 10 sp, 7 are kept), then pays with smaller coins. False (and no change) when the wallet's total
// isn't enough. `note` gets what was broken or used ("broke 1 gp into 10 sp").
bool changeCoins(std::array<int, 5>& coins, int index, int amount, std::string* note = nullptr);

// How a spell's damage grows, read from its text: the dice added per slot level above its level
// ("increases by 1d6 for each slot level above 3rd" -> "1d6") and whether it's a cantrip that grows at
// character levels 5, 11 and 17.
struct SpellScaling {
    std::string perSlot;
    bool cantrip = false;
    // It gets stronger with a higher slot ("At Higher Levels", "Using a Higher-Level Spell Slot"): D&D Beyond lists it
    // again under each higher slot level (#495). `higher` is that rule, as plain text.
    bool upcast = false;
    std::string higher;
};
SpellScaling spellScaling(const std::string& text);
// The spell's dice when cast: a cantrip's first dice times its tier (Fire Bolt 1d10 -> 2d10 at level 5);
// a leveled spell cast with a higher slot adds perSlot for each level above (Fireball 8d6 at 4th: 9d6).
std::string scaledSpellDice(const std::string& dice, const SpellScaling& scaling, int spellLevel, int castLevel,
                            int characterLevel);

// An Artificer infusion the character knows (5etools optional feature, type "AI") and the item it's in.
struct CharacterInfusion {
    std::string name; // "Enhanced Defense"
    std::string item; // the infused item's name, "" = not in an item
};

struct CharacterFeature {
    std::string name;
    std::string source; // "Warlock 1", "Aarakocra", "Feat"
    std::string text;
};

// One of D&D Beyond's actions that isn't an attack row (Patient Defense, Slow Fall, Ki Points), as the Actions tab
// lists it under its activation (#492): its short text with the numbers filled in ("your Ki save DC is 14").
struct CharacterAction {
    std::string name;
    std::string source; // "Class", "Species", "Feat", "Item"
    std::string text;
    int activation = 0; // 1 action, 2 bonus action, 3 reaction, 0 other (the Activation values)
};

// The Background tab, like D&D Beyond's: characteristics, personality and connections. Lists (traits,
// ideals, bonds, flaws) are one entry per line.
struct CharacterDetails {
    std::string gender, eyes, size, height, faith, hair, skin, age, weight, lifestyle;
    std::string traits, ideals, bonds, flaws;
    std::string appearance, organizations, allies, enemies, backstory;
    // The fields by key ("eyes", "traits"...), for the pages and the player's edits.
    static const std::vector<std::pair<const char*, std::string CharacterDetails::*>>& fields();
    bool empty() const;
};

// Per-character optional rules, like D&D Beyond's character settings (the DM sets them in the app; the
// player page follows them).
struct CharacterSettings {
    std::string hpType;           // level-up hit points: "" = the player picks, "fixed" (average), "rolled"
    bool coinWeight = false;      // coins weigh 1 lb per 50 in the carried weight
    std::string encumbrance;      // "" = the campaign's choice, "off", "on" (capacity), "variant" (5x / 10x STR)
    bool multiclassRules = false; // a new class needs 13 in its abilities (and in the current classes')
    int abilityCap = 20;          // the highest an ability score goes with Ability Score Improvements
    // Ability score methods Manage character offers ("pointbuy", "array", "roll", "manual"); empty = the builder
    // rules' methods for a built character, else all four (see scoreMethods()).
    std::vector<std::string> scoreMethods;
    bool operator==(const CharacterSettings& o) const {
        return hpType == o.hpType && coinWeight == o.coinWeight && encumbrance == o.encumbrance &&
               multiclassRules == o.multiclassRules && abilityCap == o.abilityCap && scoreMethods == o.scoreMethods;
    }
};

struct CharacterResource {
    std::string name; // "Rage"
    int max = 1;
    int used = 0;
    bool shortRest = false; // recharges on a short rest (else long rest)
};

// A creature attached to the character (familiar, beast companion, summon, mount): a mini sheet.
struct Companion {
    std::string name;    // "Steel Defender", "Owl"
    std::string kind;    // "Familiar", "Companion", "Summon", "Mount"
    std::string monster; // 5etools bestiary key ("Owl|MM") for the stat block, or ""
    std::string scaling; // a class companion that scales with the owner ("Steel Defender"), or ""
    int armorClass = 10;
    int maxHp = 1, hp = 1, tempHp = 0;
    std::string speed = "30 ft.";
    std::array<int, 6> abilities{10, 10, 10, 10, 10, 10};
    std::vector<CharacterAttack> attacks;
    std::vector<std::string> conditions;
    std::string notes; // traits and actions as text
};

// A Druid's Wild Shape form: the beast's physical side (STR, DEX, CON, AC, speed, attacks); the
// character keeps its mental scores, proficiencies and features. `ownHp`: 2014 rules, the form has
// its own hit points (excess damage carries over when it drops to 0); 2024 keeps the character's.
struct WildShape {
    std::string name;    // "Brown Bear"
    std::string monster; // bestiary key
    int armorClass = 10;
    std::string speed = "30 ft.";
    std::array<int, 3> physical{10, 10, 10}; // STR, DEX, CON
    std::vector<CharacterAttack> attacks;
    bool ownHp = false;
    int maxHp = 1, hp = 1;
};

// A dated entry in the player's journal (their page's Notes tab; never shown to other players).
struct JournalEntry {
    std::string date; // "2026-12-04", the player's day
    std::string title;
    std::string text; // markdown
    bool operator==(const JournalEntry& o) const { return date == o.date && title == o.title && text == o.text; }
};

// A change a player made to their own sheet (edit mode or level-up), for the DM's list and Undo.
struct CharacterChange {
    std::string time;    // "2026-12-02 21:40"
    std::string summary; // "Max HP 24 -> 31; added the spell Fireball"
    std::string before;  // JSON object: the changed character file keys as they were
};

// A saved copy of a character (before a level up or a big change), in "<DnD Toolbox>/Snapshots/<Name>/".
struct CharacterSnapshot {
    std::string file;    // absolute path
    std::string time;    // "2026-12-05 21:40"
    std::string label;   // "Before level 5"
    std::string changes; // what changed since: "Wizard 4 -> 5; max HP 24 -> 31" ("" = nothing)
    // A level-up snapshot's ("Before level N") class-related parts as JSON, for Manage character's level down:
    // {"level":N,"classes":[...],"maxHp","abilities","features":[{"name","source"}],"spells":[names],
    // "resources":[{"name","max"}],"slotsMax","pactSlots","pactLevel"} ("" for other snapshots).
    std::string before;
    bool manage = false; // taken by Manage character or level up on the player page, before a change
};

struct Character {
    int currentMaxHp() const { return std::max(1, maxHp + maxHpChange); } // with the temporary change
    static constexpr int kFormatVersion = 1;

    // Identity
    std::string name;
    std::string player;
    std::string species; // race / species
    std::string background;
    std::string alignment;
    int edition = 2014; // rules the character was built with (2014 or 2024)
    std::vector<CharacterClass> classes;
    int experience = 0;
    std::string pcNote;      // linked vault note title (without [[ ]])
    std::string ddbId;       // D&D Beyond character id, when imported
    std::string portrait;    // image URL, a file next to the character ("portraits/Icarus.jpeg") or an absolute path
    std::string playerToken; // secret part of the player's web page link ("" = no link yet)
    // Character builder: "building" while the player makes it on their page, "pending" until the DM
    // approves it, "" for a finished sheet.
    std::string buildState;
    std::string buildNote;  // the DM's note when sending it back
    std::string buildRules; // JSON: builderRules() below
    std::string buildDraft; // JSON: the builder page's progress
    // JSON: what the species and the background gave, so changing either takes it back (Manage character):
    // {"species":{"name","skills":[],"tools":[],"languages":[],"weapons":[],"bonus":{"dex":2},"features":[names],
    // "spells":[names],"feat","speed","darkvision"},"background":{...},"base":[6 base scores],
    // "method":"pointbuy","rolls":[6 rolled once],"improvements":{"bonus":{...}} (D&D Beyond ASIs)} ("" = not
    // recorded).
    std::string origin;

    // Scores and proficiencies
    std::array<int, 6> abilities{10, 10, 10, 10, 10, 10};
    // D&D Beyond's per-ability "Other Modifier" (added to the score) and "Override Score" (the score, whatever
    // else applies; 0 = none) (#379).
    std::array<int, 6> abilityOther{};
    std::array<int, 6> abilityOverride{};
    std::array<bool, 6> saveProficient{};
    std::vector<std::pair<std::string, int>> skills; // skill name -> 1 proficient, 2 expertise
    bool jackOfAllTrades = false;                    // half proficiency on other ability checks
    // Half proficiency on one skill (D&D Beyond: a feature's "half proficiency" on a skill or an ability's checks):
    // skill name -> 1 rounded down, 2 rounded up. Only for skills without proficiency.
    std::vector<std::pair<std::string, int>> halfSkills;
    std::vector<std::string> armorProficiencies, weaponProficiencies, toolProficiencies, languages;
    std::vector<std::string> senses; // "Darkvision 60 ft."
    // Defenses: damage types ("Lightning") and, for immunities, conditions too ("Poisoned").
    std::vector<std::string> resistances, immunities, vulnerabilities;
    // Saving throw modifiers: "Advantage on Dexterity saving throws against effects you can see" (Danger Sense).
    std::vector<std::string> saveNotes;

    // Combat numbers (as on the sheet; an import fills them in)
    int armorClass = 10;
    int maxHp = 10;
    int exhaustion = 0;     // 0-6
    bool trackAmmo = false; // attack rolls with Ammunition weapons use up the matching item
    std::string diceColor;  // the player's 3D dice color ("#c0392b"; "" = the default)
    // How the sheet looks (#425), the player's choice, saved with the character: a theme id (core/themes.h; "" = the
    // viewer's own theme) and custom accent and background colors on top ("#rrggbb"; "" = the theme's).
    std::string lookTheme, lookAccent, lookBackground;
    std::string lookFrame;       // the boxes' frame style (#426; core/themes.h frames(); "" = chamfered)
    std::string lookImage;       // the background picture behind the sheet (#427): a bundled id ("" = none)
    std::string concentration;   // the spell being concentrated on ("" = none)
    int concentrationSaveDc = 0; // a hit while concentrating: the CON save the page asks for (#390); 0 = none
    int maxHpChange = 0;         // temporary: Aid (+5) or a reduction (-8); a long rest clears it
    int speed = 30;
    std::optional<int> initiativeOverride;        // else DEX modifier (+ bonuses the import folded in)
    std::optional<int> passivePerceptionOverride; // else 10 + Perception

    // Live play state
    int hp = 10;
    int tempHp = 0;
    int deathSaveSuccesses = 0, deathSaveFailures = 0;
    std::vector<std::string> conditions;
    bool inspiration = false;
    std::array<int, 9> slotsMax{}, slotsUsed{};
    int pactSlots = 0, pactLevel = 0, pactUsed = 0;
    std::vector<CharacterResource> resources;
    std::vector<CharacterEffect> effects;
    std::vector<Companion> companions;
    std::optional<WildShape> wildShape; // transformed (Druid)

    // Sheet contents
    std::vector<CharacterAttack> attacks;
    std::vector<CharacterAction> actions;   // D&D Beyond's other actions, by activation (#492)
    std::vector<CharacterRoll> customRolls; // the player's saved dice rolls
    std::vector<CharacterSpell> spells;
    std::string spellcastingAbility; // "cha" ("" = none)
    std::string spellList;           // linked Spells page list name
    std::vector<CharacterItem> items;
    std::vector<CharacterInfusion> infusions;
    std::vector<std::string> masteries; // 2024 Weapon Mastery: the weapons picked ("Longsword")
    CharacterSettings settings;
    CharacterDetails details;
    std::array<int, 5> coins{}; // cp, sp, ep, gp, pp
    std::vector<CharacterFeature> features;
    // Long descriptions from D&D Beyond (species, classes, subclasses; homebrew ones have no 5etools entry):
    // title -> markdown, shown in the details sidebar from the header's class line.
    std::vector<std::pair<std::string, std::string>> descriptions;
    std::string notes;                 // the player's notes / backstory (markdown)
    std::string dmNotes;               // the DM's private notes (secrets, hooks): never sent to the player pages
    std::vector<JournalEntry> journal; // the player's journal, oldest first
    std::vector<CharacterChange> playerChanges; // newest last, at most kMaxPlayerChanges
    static constexpr std::size_t kMaxPlayerChanges = 30;

    std::string file;                         // absolute path once loaded or saved (not stored)
    std::vector<CharacterSnapshot> snapshots; // not stored: the app lists them (newest first) for the pages

    // Derived values
    int level() const;             // total of all classes (at least 1)
    std::string classLine() const; // "Warlock (The Fathomless) 4 / Fighter 1"
    int proficiencyBonus() const;
    int score(Ability a) const; // with the active effects and items that set or raise it
    int modifier(Ability a) const;
    int saveBonus(Ability a) const;
    int skillLevel(const std::string& skill) const; // 0, 1 or 2
    int skillHalf(const std::string& skill) const;  // without proficiency: 0, 1 half (down) or 2 half (up)
    int skillBonus(const std::string& skill) const;
    int initiative() const;           // with Alert (#372) unless an override (an import) already has it
    int passivePerception() const;    // with Observant (2014) unless an override already has it
    int passiveInvestigation() const; // 10 + Investigation, with Observant (2014)
    int spellAttackBonus() const;     // proficiency + spellcasting ability modifier
    int spellSaveDc() const;          // 8 + spellAttackBonus()
};

// Active effects. The armor class and speed with them; a roll's formula with their terms and
// advantage or disadvantage, by the roll's label ("Longsword attack", "Dexterity save", "STR save",
// "Stealth", "Wisdom check"; a named attack's other rolls count as damage).
int effectiveArmorClass(const Character& c);
// Everything in effect: the character's own effects, equipped (and attuned, when needed) items'
// effects, and the roll effects of its conditions (and of 2014 exhaustion).
std::vector<CharacterEffect> allEffects(const Character& c);
// A condition's roll effects ("Poisoned": disadvantage on attacks and checks), by edition; nullopt
// for none. 2014 exhaustion is "Exhaustion 1" to "Exhaustion 3" (each with the levels below).
std::optional<CharacterEffect> conditionEffect(const std::string& condition, int edition);
std::string withEffects(const Character& c, const std::string& label, const std::string& formula);
// Counts down effects with a duration (`rounds` > 0) and removes the ones that run out; returns their
// names. passTime does it for a character (10 rounds a minute; rests pass an hour or eight), ending
// concentration when its spell runs out. The encounter tracker passes one round per turn.
std::vector<std::string> tickEffects(std::vector<CharacterEffect>& effects, int rounds);
std::vector<std::string> passTime(Character& c, int rounds);
// Ends concentration: clears it and removes the effects that depended on it.
void endConcentration(Character& c);
// Effects as JSON (the player page and the cloud) and back.
nlohmann::json effectsJson(const std::vector<CharacterEffect>& effects);
std::vector<CharacterEffect> effectsFromJson(const nlohmann::json& list);
// Damage and healing that respect temp HP and a 2014 Wild Shape form's own hit points (damage that
// drops the form to 0 ends it and carries over). Returns the HP the character itself lost or gained.
int damageCharacter(Character& c, int amount);
// Defenses in effect: 0 resistances, 1 immunities, 2 vulnerabilities. Resistances add active effects' and
// equipped items' ("bludgeoning, piercing, slashing" while raging).
std::vector<std::string> characterDefenses(const Character& c, int which);
// The saving throw notes that can apply to a save of `ability`: those naming it ("Dexterity", "DEX") and
// those naming no ability ("saving throws against being frightened").
std::vector<std::string> saveNotesFor(const Character& c, int ability);
// Damage of a type after the defenses: immune 0, resistant half (rounded down), vulnerable double. An empty
// type is untyped (unchanged). `note` gets "resisted", "immune" or "vulnerable" when one applied.
int damageAfterDefenses(const Character& c, int amount, const std::string& type, std::string* note = nullptr);
int healCharacter(Character& c, int amount);
// Wild Shape: start (2024: temp HP equal to the Druid level; spends a use of a "Wild Shape"
// resource when there is one, false when none are left) and end.
bool startWildShape(Character& c, WildShape form);
void endWildShape(Character& c);
nlohmann::json wildShapeJson(const WildShape& w);
std::optional<WildShape> wildShapeFromJson(const nlohmann::json& j);
// Companions as JSON (the character file, the player page) and back (at most 20, values clamped).
nlohmann::json companionsJson(const std::vector<Companion>& companions);

// Casting at `level` (1-9): a regular slot first, then a pact slot of that level or higher.
// False (nothing spent) if none is left.
// The limited-use resource that goes with a feature, by name ("Channel Divinity" and "Channel Divinity:
// Turn Undead"), or -1.
int featureResource(const Character& c, const CharacterFeature& feature);
// The character's feature that explains an attack, for its details: the same name, the name before a ":" or "("
// ("Psychic Blades: Attack (DEX)" -> "Psychic Blades"), a feature named "<attack>: ..." ("Channel Divinity:
// Preserve Life"), or else one whose text mentions the attack. nullptr if none.
const CharacterFeature* featureForAttack(const Character& c, const std::string& attack);
// A feature's first sentence as plain text (markdown and tables dropped), at most 160 characters.
std::string featureSummary(const std::string& text);
// The sheet's rules explained for the details sidebar, as markdown with this character's numbers:
// "Armor Class", "Initiative", "Speed", "Proficiency Bonus", "Passive Perception", "Hit Points",
// "Inspiration", "Exhaustion", "Ability:STR".., "Save:STR".., "Skill:Arcana"...
std::map<std::string, std::string> sheetRules(const Character& c);
// The rules edition a spell on the sheet is from: its own, or the character's.
int spellEdition(const Character& c, const CharacterSpell& spell);
// How a class gets its spells, as on D&D Beyond (both editions): "prepared" (Cleric, Druid, Paladin,
// Artificer: prepare from the whole class list), "known" (Bard, Sorcerer, Warlock, Ranger: a set number,
// all castable), "spellbook" (Wizard) or "" for anything else.
std::string casterKind(const std::string& className);
// The caster kind for one spell on the sheet: by its class (source), or the only class when there is one.
std::string spellCasterKind(const Character& c, const CharacterSpell& spell);
// How many spells a 2014 prepared caster prepares: ability mod + level (Paladin half, rounded down;
// Artificer half, rounded up), at least 1.
int preparedSpellCount(const std::string& className, int classLevel, int abilityModifier);

// Ability score improvement levels (#376): 4, 8, 12, 16 and 19 (2024: the Epic Boon), Fighters 6 and 14 too,
// Rogues 10.
std::vector<int> asiLevels(const std::string& className, int edition);
// What a class level's improvement was, as the page's Manage character reads it: an "Ability Score Improvement"
// (or "Epic Boon") from "<Class> <level>" whose text starts "STR +2", or a feat from "Feat, <Class> <level>" (its
// increase in "Chosen: CHA +1"). `known` false: the sheet doesn't say.
struct AsiRecord {
    bool known = false;
    std::string feat;              // empty for an ability score increase
    std::array<int, 6> increase{}; // by ability
};
AsiRecord asiRecord(const Character& c, const std::string& className, int level);
// The DM records what a level was (#376): a feat (empty: an increase) with its increase. A feat on the sheet is
// labelled for that level; a missing one is added with `featText`. `apply` adds the increase to the scores (for
// what wasn't on the sheet yet). An unlabelled "Ability Score Improvement" from that level is replaced.
void recordAsi(Character& c, const std::string& className, int level, const std::string& feat,
               const std::array<int, 6>& increase, bool apply, const std::string& featText = "");
// "STR +2, DEX +1".
std::string increaseText(const std::array<int, 6>& increase);

// Feats that change numbers on the sheet (#372). The character has a feature named `feat` ("Spell Sniper").
bool hasFeat(const Character& c, const std::string& feat);
// Alert: +5 initiative (2014) or + proficiency bonus (2024).
int featInitiativeBonus(const Character& c);
// Observant (2014): +5 passive Perception and Investigation.
int featPassiveBonus(const Character& c);
// A spell's range with Spell Sniper, for spells with a spell attack and a range in feet: doubled (2014) or
// 60 ft more (2024, ranges of 10 ft or more). "120 feet" -> "240 feet"; anything else unchanged.
std::string spellRangeWithFeats(const Character& c, const std::string& range, bool attack);
// Artificer infusions: {known, infused items at once} by Artificer level (2: 4/2 ... 18: 12/6); {0, 0} without.
std::pair<int, int> infusionLimits(const Character& c);
// The weight the character carries: every item except what's inside a weightless container (at any depth),
// plus the coins at 50 per lb when the character's settings count them.
double carriedWeight(const Character& c);
// Encumbrance under the character's settings (`campaignOn`: the campaign tracks it): 0 = not tracked, 1 =
// carrying capacity only (15 x STR), 2 = variant (encumbered over 5 x STR, heavily over 10 x STR).
int encumbranceMode(const Character& c, bool campaignOn);
// Multiclassing requirements (13 in the ability; "str|dex" = either): "Wizard" -> {"int"}, "Fighter" ->
// {"str|dex"}, "Monk" -> {"dex", "wis"}; empty for an unknown class.
std::vector<std::string> multiclassRequirements(const std::string& className);
bool meetsMulticlassRequirements(const Character& c, const std::string& className);
// The weight inside a container (by name; nested containers count their contents unless weightless), and the
// number of items in it.
double containerContentsWeight(const Character& c, const std::string& container);
int containerItemCount(const Character& c, const std::string& container);
// Whether `item` (an index) can go into `container` ("" = carried): it's a container item, not the item
// itself, and not inside the item (no loops).
bool canPutInContainer(const Character& c, std::size_t item, const std::string& container);
// After an item is removed or renamed: what was in a container called `oldName` goes to `newName` ("" =
// carried), unless another item still has that name.
void renameContainer(Character& c, const std::string& oldName, const std::string& newName);
// 2024 Weapon Mastery. The mastery property of a weapon ("Longsword" -> "Sap"; "" = not a weapon with one),
// the property's rule, and how many weapons the character's classes let it master (Fighter 3-6, Barbarian
// 2-4, Paladin, Ranger and Rogue 2; 0 under the 2014 rules).
std::string weaponMasteryProperty(const std::string& weapon);
std::string masteryRule(const std::string& property);
int masteryLimit(const Character& c);
// The weapon an attack is made with ("+1 Longsword", "Crossbow, Light" -> "Light Crossbow"; "" = none known).
std::string attackWeapon(const std::string& attackName);
// The mastery property the character uses with an attack: the weapon is one it mastered (2024 rules only).
std::string attackMastery(const Character& c, const CharacterAttack& attack);
// The Martial Arts die's size by Monk level (2014: d4 to d10, 2024: d6 to d12); 0 without Monk levels.
int martialArtsDie(const Character& c);
// Attacks every sheet shows, worked out from the character like D&D Beyond's (#489, #490): Unarmed Strike (with
// Martial Arts for a Monk), Deflect Missiles' throw back (2014) or Deflect Attacks' redirect (2024). One the
// character already lists by name is left out. Never stored: they follow the scores and levels.
std::vector<CharacterAttack> derivedAttacks(const Character& c);
// The attacks with the derived ones after them, as the sheets list them.
std::vector<CharacterAttack> sheetAttacks(const Character& c);
// A reaction that reduces the damage taken (Deflect Missiles): its dice roll as a reduction, not damage (#489).
bool reducesDamage(const Character& c, const CharacterAttack& attack);
// What an attack row takes, from its notes ("Bonus action", "Reaction, 1 ki"): an action otherwise (#492).
int attackActivation(const CharacterAttack& attack); // 1 action, 2 bonus action, 3 reaction
// A weapon in the inventory that isn't equipped: D&D Beyond lists no attack row for it (#492).
bool weaponUnequipped(const Character& c, const CharacterAttack& attack);
// D&D Beyond's "Attacks per Action": 2 with Extra Attack, 3 and 4 for a Fighter at 11 and 20 (#492).
int attacksPerAction(const Character& c);
// A spell's attack bonus and save DC, with its own ability when it has one (#492).
int spellAttackBonusFor(const Character& c, const CharacterSpell& spell);
bool spendSpellSlot(Character& c, int level);
// The resource a spell's slotless casts spend from (by name), or nullptr.
const CharacterResource* spellResource(const Character& c, const CharacterSpell& spell);
// Slotless casts left: its own uses or its linked resource's; -1 when unlimited.
int spellUsesLeft(const Character& c, const CharacterSpell& spell);
// Casts spell `index` without a slot, spending one of its uses or one from its resource; false
// (and no change) when none are left.
bool castWithoutSlot(Character& c, std::size_t index);
void shortRest(Character& c); // pact slots and short-rest resources
// A temporary change to max HP (Aid +5, a reduction -8, 0 to end it). Raising the maximum raises
// the current HP by as much; lowering it caps them.
void setMaxHpChange(Character& c, int change);
// Concentration ends at 0 HP or with a condition that incapacitates (Incapacitated, Paralyzed,
// Petrified, Stunned, Unconscious). Returns true when it just ended.
bool checkConcentration(Character& c);
// Exhaustion: 2024 rules take 2 per level off d20 tests and 5 ft per level off speed; 2014 rules
// halve speed from level 2 and stop it at 5 (the other effects are disadvantage, shown as text).
int exhaustionD20Penalty(const Character& c);
int currentSpeed(const Character& c);
std::string exhaustionEffects(const Character& c); // "" at level 0

// Ammunition: an attack with the Ammunition property (or a bow, crossbow, sling, blowgun or
// firearm) and the item it uses ("Arrows" for a bow, "Crossbow Bolts", "Sling Bullets"...): the
// first one with some left, else the first match; -1 when there's none.
bool usesAmmunition(const CharacterAttack& a);

// Coins split evenly between `people` (cp, sp, ep, gp, pp like Character::coins): each gets
// `share`, and `remainder` is what's left over for one of them.
struct CoinSplit {
    std::array<int, 5> share{}, remainder{};
};
CoinSplit splitCoins(const std::array<int, 5>& coins, int people);

// Short-rest slot recovery (Arcane Recovery for wizards, Natural Recovery for Circle of the Land
// druids): slot levels worth up to `budget` (half the class level, rounded up), none above level 5,
// once per long rest (`resource` is the matching limited-use feature, -1 when there's none).
struct SlotRecovery {
    std::string feature; // "Arcane Recovery"
    int budget = 0;
    int maxLevel = 5;
    int resource = -1;
    bool available() const { return budget > 0; }
};
SlotRecovery slotRecovery(const Character& c);
// Recovers the given slot levels ([1, 1, 2]); false (and no change) when they don't fit the rules.
bool recoverSlots(Character& c, const std::vector<int>& levels);

// Critical hit damage: "double" rolls twice the dice (2d8+3 for 1d8+3); otherwise "max + roll":
// the dice count as their maximum plus one more set rolled (8+1d8+3).
std::string critFormula(const std::string& formula, bool doubleDice);

// Whether the newest of a character's attack and damage rolls for `name` (roll texts, newest first,
// like "Longsword attack: 1d20 [20] + 5 = 25") is a natural 20 attack: its crit damage is due.
// A later attack with something else, or its damage already rolled, means no.
bool critDue(const std::vector<std::string>& rollsNewestFirst, const std::string& name);

// A natural 20 or 1 in a roll's text ("1d20 [20] + 5 = 25", "2d20kh1 [20, (4)]"): 20, 1 or 0.
int naturalD20(const std::string& rollText);

// The session's party recap, as markdown bullets for the session note: each character's state at
// the end (HP, conditions, exhaustion), levels gained since `levelsAtStart`, the `events` that
// start with their name ("Icarus took a long rest"), natural 20s and 1s and the biggest damage roll
// among `rolls` (roll texts: "Icarus: Longsword damage: 1d8 [6] + 3 = 9").
std::vector<std::string> partyRecap(const std::vector<Character>& party,
                                    const std::map<std::string, int>& levelsAtStart,
                                    const std::vector<std::string>& events, const std::vector<std::string>& rolls);
int ammunitionFor(const Character& c, const CharacterAttack& a);
// XP leveling: the experience needed to reach `level` (0 for level 1; -1 past 20), and the level an
// amount of experience reaches.
int xpForLevel(int level);
int levelForXp(int xp);
void longRest(Character& c,
              bool allHitDice = false); // HP, slots, resources, death saves and half the hit dice (2014) or all (2024)

// The kind of a roll by its label, for the roll feed filters: "attack" ("Longsword attack"), "damage"
// ("Longsword damage", "... (critical)"), "save" ("Dexterity save", "Death save"), "check" (an ability, a
// skill, initiative, "Thieves' Tools check") or "other".
std::string rollKind(const std::string& label);

// What a feature or spell takes to use, read from its text or casting time ("1 bonus action",
// "As a reaction...", "you can use your action to..."): the first one the text mentions.
enum class Activation { None, Action, BonusAction, Reaction };
Activation activationOf(const std::string& text);

// Where a feature comes from, by its source: "Artificer 2" or "Battle Smith 3" (a class or
// subclass), the species, "Feat", the background, or something else.
enum class FeatureGroup { Class, Species, Feat, Background, Other };
FeatureGroup featureGroup(const Character& c, const CharacterFeature& f);

// Portraits. A web address (from a D&D Beyond import) is downloaded once into a "portraits" folder
// next to the character files, so pages never fetch it from the web.
bool isWebPortrait(const std::string& portrait);
// Where that download goes, relative to the characters folder: "portraits/Icarus.jpeg".
std::string portraitFileFor(const std::string& name, const std::string& url);
// The address to download: without D&D Beyond's "auto=webp" (a format the app can't show).
std::string portraitDownloadUrl(const std::string& url);
// The portrait's file on disk, "" for none or a web address.
std::string portraitPath(const Character& c);

// True once the character has more than party-member numbers (imported or filled in), so its
// PC note summary is worth writing.
bool characterHasSheet(const Character& c);

std::string characterToJson(const Character& c);
// Unknown fields are ignored; missing ones keep their defaults. nullopt if it isn't a character.
std::optional<Character> characterFromJson(const std::string& json);

// The party-member view of a character, and folding party-member edits back into it.
PartyMember toPartyMember(const Character& c);
void applyPartyMember(Character& c, const PartyMember& m);
Character characterFromPartyMember(const PartyMember& m); // migrating old party notes

// The PC note summary: properties (level, class, ac, max-hp, ability scores) and a managed
// "## Sheet (DnD Toolbox)" section, replaced in place or added at the end. The rest of the note
// is kept exactly as it was.
std::string pcNoteWithSummary(const std::string& noteText, const Character& c);
// A new PC note for the character: the vault's PC template (already filled in for the title and
// date, or "" for none) tagged "pc", with the summary.
std::string newPcNoteText(const std::string& filledTemplate, const Character& c);

} // namespace dnd

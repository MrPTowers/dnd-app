#pragma once

// The player page, served by the network sharing server (on the LAN and through the internet
// link): one page with a Table tab (initiative, handouts, the party's rolls) and a tab per party
// member. At /<code>/ every sheet is read-only; at /c/<token>/ (a player's own link) that
// character's sheet is editable: live play numbers, inventory, money, notes and rolls, plus an edit
// mode for the rest of the sheet (each edit is logged for the DM's Undo). Other
// players' sheets leave out notes, inventory and money. The server thread only queues what the
// player did; the app applies it to the character on the UI thread.

#include "core/character.h"
#include "core/lan_server.h"

#include <nlohmann/json.hpp>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

struct Character;

// The player page itself (HTML), for serving it elsewhere (the cloud pages).
const char* playerPageHtml();

// A new secret for a player link: 16 letters and digits.
std::string newPlayerToken();

// The ability score methods the character builder knows ("pointbuy", "array", "roll", "manual").
const std::vector<std::string>& builderMethods();
// A builder slot's rules (Character::buildRules) with the defaults filled in:
// {"level": 1, "methods": [...], "books": "all" | "core", "worldHomebrew": true, "otherHomebrew": true}.
nlohmann::json builderRules(const Character& c);
// "Level 1, 2024 rules, point buy or standard array, core books and world homebrew".
std::string builderRulesText(const Character& c);

// The sheet as the player page reads it: the character (without file paths or links) plus the
// derived numbers. `spellText` maps a spell name to its details (markdown); `rolls` are the
// player's latest rolls, most recent first. The public version (for the rest of the party) leaves
// out notes, inventory, money, saved rolls and latest rolls. `xpLeveling`: the campaign levels by XP
// (the page shows progress to the next level), else by milestone. `conditionText` maps a condition
// to its rules (shown when a player taps the chip). `encumbrance`: the campaign tracks carried weight.
// `itemData`: item name -> its effect from the 5etools data and whether it needs attunement,
// offered for items that have none. `wildShapes`: the beasts a Druid may become now (owner only).
std::string playerSheetJson(const Character& c, const std::map<std::string, std::string>& spellText,
                            const std::vector<std::string>& rolls, bool owner = true, bool xpLeveling = false,
                            const std::map<std::string, std::string>& conditionText = {}, bool encumbrance = false,
                            bool critDouble = false,
                            const std::map<std::string, std::pair<CharacterEffect, bool>>& itemData = {},
                            const std::vector<WildShape>& wildShapes = {});

// One roll in the party's roll feed (shown on every player page).
struct FeedRoll {
    std::string time; // "21:42"
    std::string who;  // "DM", or "" when the text already says who ("Icarus: Stealth ...")
    std::string text;
};
std::string rollFeedJson(const std::vector<FeedRoll>& rolls); // most recent first

struct PlayerActionResult {
    bool valid = false;   // a known action with sensible values
    bool changed = false; // the character changed: save it
    std::string summary;  // for the DM: "took 5 damage" ("" = nothing worth a toast)
    // Done by the app (they need the dice and the spell text):
    std::string rollFormula, rollLabel; // a roll ("1d20+5", "Stealth")
    bool rollInTaleSpire = false;       // the player rolled it in TaleSpire themselves
    int rollTarget = 0;                 // an encounter combatant's id: an attack against it, or damage to it
    bool rollDamage = false;            // ...damage (sent to the DM), else an attack roll (checked against AC)
    std::string rollDamageType;         // "slashing" ("" = unknown)
    std::string castSpell;              // cast this spell ("" = none)...
    int castLevel = 0;                  // ...at this level (0 = cantrip); the slot is already spent
    std::optional<int> initiative;      // the player entered their initiative (for the encounter)
    bool rollWithoutEffects = false;    // a companion's roll: the character's active effects don't apply
    std::string questTitle, questNote;  // a note for the party's quest board (core/quests.h)
    bool rollHeals = false;             // hit dice on a short rest: the total heals the character
    std::string snapshotLabel;          // save a snapshot of the character with this label ("" = no)
    std::optional<std::pair<int, int>> moveToken; // move the character's battle map token to this cell
};

// Snapshots (CharacterSnapshot): the folder for a character's snapshots ("" before it has a file), saving
// one (the file name is the time and label; an empty time is now), listing them newest first with what changed since
// each, and reading one back. compareCharacters says what differs: "Wizard 4 -> 5; added the spell Fireball".
std::string snapshotFolder(const Character& c);
bool saveSnapshot(const Character& c, const std::string& label, const std::string& time, std::string* error = nullptr);
std::vector<CharacterSnapshot> listSnapshots(const Character& c);
std::optional<Character> loadSnapshot(const std::string& file);
std::string compareCharacters(const Character& before, const Character& after);
// Restoring: the snapshot's sheet, keeping what belongs to the current file (its path, the player's link and
// note, the change log).
Character restoredFromSnapshot(const Character& current, const Character& snapshot);

// A player's change to their sheet: records what differs from `before` in c.playerChanges (with the
// old values, for Undo). False when nothing changed. `summary` gets "max HP 24 -> 31; ...".
bool recordPlayerChange(Character& c, const Character& before, std::string* summary = nullptr);
// Puts the fields of c.playerChanges[index] back as they were and drops that entry.
bool undoPlayerChange(Character& c, std::size_t index);

// Applies a player's action to their character: live play state, inventory, coins and notes, or
// {"op":"edit","character":{...}} for the rest of the sheet (only the fields it has; recorded in
// c.playerChanges). The name, notes and links can't change this way. Unknown actions: valid = false.
PlayerActionResult applyPlayerAction(Character& c, const std::string& body);

// What the player page serves: the party's sheets, the Player View (initiative, handout) and the
// party's roll feed.
// The characters' portraits for the pages: {"<name>":"data:image/jpeg;base64,..."} from their
// files (portraitPath); web addresses and files over 1 MB are left out.
std::string portraitsJson(const std::vector<Character>& party);

struct PlayerSheetSite {
    std::vector<PartySheet> party;
    std::string viewJson = "{}"; // the Player View state
    std::string feedJson = "[]";
    std::string handoutPath;                          // the handout image ("" = none)
    std::shared_ptr<const std::string> levelUpJson;   // core/level_up.h (null = none yet)
    std::shared_ptr<const std::string> spellsJson;    // its "spellInfo" part: spell details for Manage spells
    std::shared_ptr<const std::string> builderJson;   // its "builder" part (null = no slot being built)
    std::shared_ptr<const std::string> portraitsJson; // portraitsJson() (null = none)
    std::map<std::string, std::string> handoutImages; // revealed image handouts: id -> file
    std::string inviteJson;                           // core/invite.h invitePageJson() ("" = invites off)
};

// Answers one request. Under /<code>/ (read-only) and /c/<token>/ (a player's own link): the page,
// live.json (the party's sheets, the roll feed and the Player View in one) and the handout image.
// /<code>/state.json is the Player View state, which other pages (a TaleSpire Symbiote) may read
// cross-origin. POST /c/<token>/action queues the player's action in `actions` (a TaleSpire roll's
// reply carries its talespire:// link and dice). /j/... is the invite's join page (core/invite.h).
HttpResponse handlePlayerSiteRequest(const std::string& request, const std::string& code, const PlayerSheetSite& site,
                                     std::vector<PlayerAction>& actions);

} // namespace dnd

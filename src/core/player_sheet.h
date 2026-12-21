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
// Installing the page as an app (#334): its home-screen icon (PNG bytes) and web app manifest, named after the
// view's "appName" (the campaign; "DnD Toolbox" without one). The Worker builds the same manifest.
std::string playerPageIcon();
std::string playerPageIconBase64(); // for the Worker, which serves it from storage
// The bundled sheet backgrounds (#427) for the Worker: {"tavern": "<JPEG, base64>", ...}, sent with the page.
std::string playerPageBackgroundsJson();
std::string playerPageManifest(const std::string& viewJson);

// The biggest action a player link may send (a builder draft fits), but for pictures (lookUpload, report). The
// Worker's MAX_ACTION_BYTES is the same (#462).
inline constexpr std::size_t kMaxPlayerActionBytes = 300 * 1024;

// A new secret for a player link: 16 letters and digits.
std::string newPlayerToken();

// The ability score methods the character builder knows ("pointbuy", "array", "roll", "manual").
const std::vector<std::string>& builderMethods();
// A builder slot's rules (Character::buildRules) with the defaults filled in:
// {"level": 1, "methods": [...], "books": "all" | "core", "worldHomebrew": true, "otherHomebrew": true}.
nlohmann::json builderRules(const Character& c);
// "Level 1, 2024 rules, point buy or standard array, core books and world homebrew".
std::string builderRulesText(const Character& c);
// The ability score methods Manage character offers: the character setting, else the builder rules' methods for a
// built character, else all four.
std::vector<std::string> scoreMethods(const Character& c);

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
    std::string refusal;  // not valid: why, for the player's page ("no Wild Shape uses left")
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
    bool snapshotManage = false;        // ... taken before a Manage character change (CharacterSnapshot::manage)
    std::optional<std::pair<int, int>> moveToken;  // move the character's battle map token to this cell
    std::optional<std::pair<double, double>> door; // open or close the battle map door with its middle here (#504)
};

// Actions the app refused, kept a while per player link so their page can say so (#380). The id is the time it
// was refused (ms since 1970), so the page shows each once and across app restarts.
struct PlayerRefusal {
    long long id = 0;
    std::string op, reason;
};
// Adds one (ids rise even within the same millisecond) and keeps the last 5.
void notePlayerRefusal(std::vector<PlayerRefusal>& list, const std::string& op, const std::string& reason,
                       long long nowMs);
// The owner sheet's "refused" list: [{"id":..,"op":"wildShape","reason":"..."}], those under 60 s old.
std::string playerRefusalsJson(const std::vector<PlayerRefusal>& list, long long nowMs);

bool saveSnapshot(const Character& c, const std::string& label, const std::string& time, std::string* error = nullptr,
                  bool manage = false);
std::vector<CharacterSnapshot> listSnapshots(const Character& c);
// How many Manage character changes (level ups included) were made since the last D&D Beyond reimport, or
// since the start when there was none: the Manage snapshots newer than the newest "Before reimport" one.
int manageChangesSinceImport(const Character& c);
// The reimport prompts' line about them: "It undoes 3 Manage character changes made since ...".
std::string manageChangesWarning(int count);
std::optional<Character> loadSnapshot(const std::string& file);
// Restoring: the snapshot's sheet, keeping what belongs to the current file (its path, the player's link and
// note, the change log).
Character restoredFromSnapshot(const Character& current, const Character& snapshot);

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
    std::map<std::string, std::string> groupFeeds;    // the roll feed of each campaign that isn't open (#469)
};

// Answers one request. Under /<code>/ (read-only) and /c/<token>/ (a player's own link): the page,
// live.json (the party's sheets, the roll feed and the Player View in one) and the handout image.
// /<code>/state.json is the Player View state, which other pages (a TaleSpire Symbiote) may read
// cross-origin. POST /c/<token>/action queues the player's action in `actions` (a TaleSpire roll's
// reply carries its talespire:// link and dice). /j/... is the invite's join page (core/invite.h).
HttpResponse handlePlayerSiteRequest(const std::string& request, const std::string& code, const PlayerSheetSite& site,
                                     std::vector<PlayerAction>& actions);

} // namespace dnd

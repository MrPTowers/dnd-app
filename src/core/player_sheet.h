#pragma once

// Players' own sheet pages. A character with a player link is served by the network sharing
// server at /c/<token>/ (on the LAN and through the internet link): the player sees the sheet and
// can change live play numbers, inventory, money and notes, and roll. The server thread only
// queues what the player did; the app applies it to the character on the UI thread.

#include "core/lan_server.h"

#include <map>
#include <string>
#include <vector>

namespace dnd {

struct Character;

// A new secret for a player link: 16 letters and digits.
std::string newPlayerToken();

// The sheet as the player page reads it: the character (without file paths or links) plus the
// derived numbers. `spellText` maps a spell name to its details (markdown); `rolls` are the
// player's latest rolls, most recent first.
std::string playerSheetJson(const Character& c, const std::map<std::string, std::string>& spellText,
                            const std::vector<std::string>& rolls);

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
    std::string castSpell;              // cast this spell ("" = none)...
    int castLevel = 0;                  // ...at this level (0 = cantrip); the slot is already spent
};

// Applies a player's action to their character. Only live play state, inventory, coins and notes
// can change; anything else is ignored (valid = false).
PlayerActionResult applyPlayerAction(Character& c, const std::string& body);

// What the player pages serve: sheets by token, and the Player View (initiative, handout).
struct PlayerSheetSite {
    std::map<std::string, std::string> sheets; // token -> playerSheetJson
    std::string viewJson = "{}";
    std::string feedJson = "[]";
    std::string handoutPath;
};

// Answers a request under /c/<token>/: the page, sheet.json, view.json, feed.json, the handout image, and
// POST action (queued in `actions`; a TaleSpire roll's reply carries its talespire:// link).
// nullopt-like 404 for unknown tokens.
HttpResponse handlePlayerSheetRequest(const std::string& request, const PlayerSheetSite& site,
                                      std::vector<PlayerAction>& actions);

} // namespace dnd

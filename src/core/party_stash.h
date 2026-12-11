#pragma once

// The party stash (#223): the campaign's shared items and party purse, like D&D Beyond's Party Inventory.
// Anyone in the party takes or puts items and coins (no DM approval); each move is a line in the party feed
// and the DM's log. Its weight counts against no one.

#include "core/character.h"
#include "core/player_sheet.h"

#include <array>
#include <string>
#include <vector>

namespace dnd {

struct PartyStash {
    std::vector<CharacterItem> items;
    std::array<int, 5> coins{}; // cp, sp, ep, gp, pp
    bool operator==(const PartyStash& o) const;
};

// Stored as DnD Toolbox/Party stash.json: {"version":1,"coins":[cp,sp,ep,gp,pp],"items":[...]}, the items as a
// character file has them.
std::string partyStashToJson(const PartyStash& stash);
PartyStash partyStashFromJson(const std::string& json);

// The total weight (lb) of what's in it.
double partyStashWeight(const PartyStash& stash);

// For the player pages: {"coins":[...],"weight":12.5,"items":[{"name","quantity","weight","type","rarity",
// "cost","needsAttunement","attunementNote","description","charges","chargesUsed"}]}.
// With the party (#386): each item that needs attunement also gets "attuners":[{"name":"Leif","free":2}], the members
// who meet its requirement and their free attunement slots (of 3). Information only: nobody attunes in the stash.
std::string partyStashPageJson(const PartyStash& stash);
std::string partyStashPageJson(const PartyStash& stash, const std::vector<Character>& party);

// Whether a character meets an attunement requirement ("by a wizard", "by a cleric or paladin of good alignment",
// "by a spellcaster", "by a dwarf", "by a creature of non-evil alignment"): every kind named (class, species,
// alignment, spellcaster) must match, any one of each kind. A requirement it can't read counts as met.
bool meetsAttunementNote(const Character& c, const std::string& note);

// A player's stash action (the "stash..." ops), on their character and the stash:
//   {"op":"stashTake","index":2,"name":"Potion of Healing","quantity":1}  an item (some of a stack) to the character
//   {"op":"stashPut","index":5,"quantity":1}                                one of the character's items into the stash
//   {"op":"stashCoins","coin":3,"amount":-10}                               take (negative) or put (positive) coins
// The item's name must match (the list may have changed since the page drew it). changed: both changed.
bool isStashAction(const std::string& body);

// Giving an item straight to another party member (#387): {"op":"giveItem","index":3,"name":"Rope","quantity":1,
// "to":"Tenzin"}. It moves at once (no accepting), coming off the giver like an item put in the stash. `to` must be
// the receiver's name. changed: both characters changed.
bool isGiveAction(const std::string& body);
std::string giveActionTarget(const std::string& body); // its "to"
PlayerActionResult applyGiveAction(Character& from, Character& to, const std::string& body);

// Split (#382): the purse's value shared by custom shares (one per character, 0 = left out), each part paid
// in gp, sp and cp (coins converted as needed). What doesn't divide evenly stays in the purse, which keeps its
// coins when nothing is shared. Returns each character's coins.
std::vector<std::array<int, 5>> splitPurse(std::array<int, 5>& purse, const std::vector<int>& shares);
PlayerActionResult applyStashAction(Character& c, PartyStash& stash, const std::string& body);

} // namespace dnd

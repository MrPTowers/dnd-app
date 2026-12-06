#pragma once

// Importing a D&D Beyond character. DDB has no official export: its web app reads the
// character from character-service.dndbeyond.com, which answers for characters set to Public.
// The JSON holds the choices (base scores, picked options, items) rather than final numbers,
// so the sheet values are computed here the way DDB shows them.

#include "core/character.h"

#include <optional>
#include <string>

namespace dnd {

// "https://www.dndbeyond.com/characters/109440866" (or "…/109440866/abc", or just the number)
// -> "109440866". nullopt if there's no character id.
std::optional<std::string> ddbCharacterId(const std::string& linkOrId);
std::string ddbCharacterApiUrl(const std::string& id);

// Builds a character from DDB's character JSON (the whole response or just its "data").
// nullopt with `error` set if it isn't a DDB character.
std::optional<Character> characterFromDdb(const std::string& json, std::string* error = nullptr);

// Reimporting a character (#300): the fresh D&D Beyond sheet (rules, items, spells, HP, slots, conditions...),
// keeping what only the app has: the name and file, the player's link, PC note and saved rolls, the portrait,
// "played by" and notes (unless empty), the journal, DM notes, dice color, companions, infusions, weapon masteries,
// linked spell list, character settings and the player change log. Active effects, concentration, exhaustion
// and Wild Shape reset with the rest of the play state.
Character reimportedFromDdb(const Character& current, const Character& fresh);

// HTML from DDB descriptions as plain text with paragraphs and list items kept.
std::string ddbHtmlToText(const std::string& html);

} // namespace dnd

#pragma once

// Printable cards (#253): spells and items as 2.5x3.5 in cards, nine to a Letter page with cut lines. A card's
// text that doesn't fit continues on the next card, with the same title marked "(cont.)".

#include "core/character.h"
#include "core/reference.h"

#include <string>
#include <utility>
#include <vector>

namespace dnd {

struct CardParagraph {
    std::string heading; // shown in bold before the text ("At Higher Levels.")
    std::string text;    // plain text
    bool bullet = false; // a list item
};

struct PrintCard {
    std::string title;                                      // "Fireball"
    std::string subtitle;                                   // "3rd-level evocation"
    std::vector<std::pair<std::string, std::string>> facts; // "Casting Time" -> "1 action"
    std::vector<CardParagraph> body;
    std::string footer; // "PHB p. 241", "Icarus - Wizard"
};

// The 5etools entry body as card paragraphs: sections give their first paragraph a bold heading, list items
// become bullets, table rows "a - b" lines.
std::vector<CardParagraph> cardParagraphs(const std::vector<EntryNode>& nodes);
// Markdown-ish text (a sheet item's description, a spell's notes) as card paragraphs.
std::vector<CardParagraph> cardParagraphs(const std::string& markdown);

// A Reference spell or item.
PrintCard cardFromReference(const RefEntry& entry);
// A character's spell, with its Reference entry when there is one (the facts and text come from it).
PrintCard cardFromCharacterSpell(const Character& c, const CharacterSpell& spell, const RefEntry* ref);
// A character's item: what the sheet knows (type, rarity, weight, cost, properties, attunement, description),
// the Reference entry's text when the sheet has none.
PrintCard cardFromCharacterItem(const Character& c, const CharacterItem& item, const RefEntry* ref);

// How many printed cards a card takes (1 + its continuation cards).
int printedCardCount(const PrintCard& card);
// The PDF of card sheets.
std::string cardsPdf(const std::vector<PrintCard>& cards);

} // namespace dnd

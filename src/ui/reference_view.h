#pragma once

// Rendering of 5etools entries (sections, lists, tables, insets, quotes) with clickable
// rolls and reference links, shared by the Reference page and the item/monster cards.

#include "core/books.h"
#include "core/reference.h"
#include "ui/tools.h"

#include <optional>
#include <string>
#include <vector>

namespace MyApp {

// Name, source, subtitle, facts and text of an entry (not monsters: they have a stat block card).
void DrawReferenceEntry(ToolContext& ctx, const dnd::RefEntry& e);

// Draws entry nodes. `who` names the roller in roll toasts.
void DrawEntryNodes(ToolContext& ctx, const std::vector<dnd::EntryNode>& nodes, const std::string& who = "");

struct ReferenceLink {
    dnd::RefKind kind = dnd::RefKind::Spell;
    std::string name;
    std::string source; // "" = any
};

// "spell:Fireball|XPHB" -> {Spell, "Fireball", "XPHB"}; "creature:Goblin|" -> monster. nullopt if invalid.
std::optional<ReferenceLink> parseReferenceLink(const std::string& link);

// The link waiting to be shown on the Reference page (set by OpenReferenceLink), consumed once.
std::optional<ReferenceLink> TakePendingReferenceLink();
// The same for a book link ("book:PHB|2|Header", {@book} tags): the place to open in the book reader.
std::optional<dnd::BookPlace> TakePendingBookPlace();

// One entry node (a block of the book reader), at heading depth `depth`.
void DrawEntryNode(ToolContext& ctx, const dnd::EntryNode& node, const std::string& who, int depth);

// The card shown when hovering a link in any text: the entry (or monster stat block), or where a book link goes.
void ShowReferenceHoverCard(ToolContext& ctx, const std::string& link);

// ---- Book reader (the Reference's Books tab, reference_books.cpp) ----
// Where the reader is: the book, its chapter and the block at the top, for the Reference's Back button.
struct BookMark {
    std::string id;
    int chapter = 0;
    int block = -1;     // -1: use `header` (or the chapter's top)
    std::string header; // a heading to find once the book is loaded
};
std::optional<BookMark> CurrentBookMark(); // nullopt when no book is open
void OpenBookMark(const BookMark& mark);   // downloads the book first if needed
// The two halves of the Books tab: the book list / contents, and the text.
void DrawBooksPanel(ToolContext& ctx);
void DrawBookReader(ToolContext& ctx);

// ---- Collections (the Reference's Collections tab, reference_collections.cpp) ----
bool CollectionsAvailable(); // the vault is connected (collections live in the world folder)
// "A collection" submenu for the Add to... menu: the collections (a tick on the ones that have it) and New.
void DrawAddToCollectionMenu(const dnd::RefEntry& e);
void DrawCollectionsPanel(ToolContext& ctx); // the list
void DrawCollectionView(ToolContext& ctx);   // the one picked
void DrawCollectionDialogs();                // the "New collection" dialog, once per frame

} // namespace MyApp

#pragma once

// Rendering of 5etools entries (sections, lists, tables, insets, quotes) with clickable
// rolls and reference links, shared by the Reference page and the item/monster cards.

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

} // namespace MyApp

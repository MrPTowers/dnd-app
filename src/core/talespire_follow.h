#pragma once

// Following TaleSpire's initiative list in the encounter: TaleSpire decides the order and whose
// turn it is; the app keeps HP and everything else.

#include "core/encounter.h"

#include <string>
#include <vector>

namespace dnd {

struct TaleSpireTurn {
    std::string id;   // TaleSpire creature id
    std::string name; // as shown in TaleSpire (rich text removed)
    bool pc = false;  // owned by a player
};

// "<color=red>Goblin</color> " -> "Goblin": TaleSpire rich-text tags removed, trimmed.
std::string cleanCreatureName(const std::string& name);
// The name without a trailing number: "Goblin 2", "Goblin #2", "Goblin (2)" -> "Goblin".
std::string baseCreatureName(const std::string& name);

struct FollowResult {
    std::vector<std::size_t> missing; // queue items with no combatant yet (indices into the queue)
    int activeIndex = -1;             // combatant whose turn it is after reordering (-1 = none)
};

// Links combatants to the queue (by TaleSpire id, else an unlinked combatant with the same name,
// ignoring case) and reorders them: the queue's order first, everyone else after, in their old
// order. `activeItem` is TaleSpire's current turn (an index into `queue`).
FollowResult followTaleSpire(std::vector<Combatant>& combatants, const std::vector<TaleSpireTurn>& queue,
                             int activeItem);

} // namespace dnd

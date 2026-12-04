#pragma once

// What the player page's Level up needs from the DM's 5etools data, sent with the pages (also to
// the cloud, so players can level up while the app is closed):
//   {"classes":[{"name","source","edition","hitDie","subclassLevel",
//                "features":[{"level","name","text"}],
//                "subclasses":[{"name","source","features":[...]}],
//                "tables":{"Rages":[2,2,3,...]}, "cantrips":[...]|null, "known":[...]|null}],
//    "spells":{"<edition>|<class>":[["Fireball",3], ...], "<edition>|*":[every spell]},
//    "feats":{"<edition>":[{"name","source","category","text","pre","ability","repeatable"}]}}
// ("pre" and "ability" are 5etools' prerequisite and ability objects, for the page's ASI step.)
// Classes in the party come with all their features: the character's own subclass in full, or
// every subclass up to the level it's chosen at when they have none yet. The other classes (for
// multiclassing) only have their level 1 features. Each class lists its spells.

#include "core/character.h"
#include "core/reference.h"

#include <string>
#include <vector>

namespace dnd {

std::string levelUpDataJson(const ReferenceData& data, const std::vector<Character>& party);

// What levelUpDataJson depends on (classes, subclasses and editions in the party): rebuild when it changes.
std::string levelUpSignature(const std::vector<Character>& party);

} // namespace dnd

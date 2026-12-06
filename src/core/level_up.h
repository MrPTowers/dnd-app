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

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

// With a party it also has "builder": {"optional":[optional features], "species":{"<edition>":[...]},
// "backgrounds":{...}, "core":[books], "worldSources":[ids]}, and while a slot is being built "items"
// (`worldSources`: the world homebrew's source ids, so the page can tell it from other homebrew).
std::string levelUpDataJson(const ReferenceData& data, const std::vector<Character>& party,
                            const std::vector<std::string>& worldSources = {});

// Splits the level-up data into the part for Level up and its "builder" part (null when there is
// none): the builder's data is big, so pages fetch it as builder.json only for the builder and Manage character.
std::pair<std::shared_ptr<const std::string>, std::shared_ptr<const std::string>>
splitBuilderData(std::shared_ptr<const std::string> json);

// A class's spell list in one edition (Manage spells): every spell, 2014 ones marked (D&D Beyond's "Legacy").
struct ClassSpell {
    std::string name;
    int level = 0;
    int edition = 2024; // the spell's own: 2014 or 2024
};
std::vector<ClassSpell> classSpells(const ReferenceData& data, const std::string& className, int edition);
// How many spells a class prepares (prepared casters, Wizards) or knows (known casters) at its level, by
// the class's table or ability + level; -1 when the data doesn't say.
int classSpellLimit(const ReferenceData& data, const Character& c, const CharacterClass& k);

// The spells a character's subclasses always prepare at their class levels (5etools additionalSpells
// "prepared": Life Domain, Oath of Devotion, Artificer specialists...), named and leveled from the data.
std::vector<CharacterSpell> subclassSpells(const ReferenceData& data, const Character& c);

// Splits off the "spellInfo" part (spell details for Manage spells), served as spells.json.
std::pair<std::shared_ptr<const std::string>, std::shared_ptr<const std::string>>
splitSpellInfo(std::shared_ptr<const std::string> json);

// What levelUpDataJson depends on (classes and editions in the party): rebuild when it changes.
std::string levelUpSignature(const std::vector<Character>& party);

} // namespace dnd

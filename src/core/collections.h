#pragma once

// Reference collections: named lists of Reference entries ("Shop stock", "Dragon lair loot") kept in the
// world at <world>/DnD Toolbox/Collections.json, so every campaign in the world has them. Each can be
// shared with every player or with some characters; shared ones show on those players' pages.

#include "core/statblock.h"

#include <functional>
#include <string>
#include <vector>

namespace dnd {

struct CollectionEntry {
    std::string kind; // the 5etools tag: "spell", "item", "creature", "condition", "variantrule"...
    std::string name;
    std::string source;

    std::string link() const { return kind + ":" + name + "|" + source; } // a Reference link
    bool operator==(const CollectionEntry& o) const { return kind == o.kind && name == o.name && source == o.source; }
};

enum class CollectionShare { Nobody, Everyone, Some };

struct Collection {
    std::string id; // stable, for the page ("c1", "c2"...)
    std::string name;
    std::vector<CollectionEntry> entries;
    CollectionShare share = CollectionShare::Nobody;
    std::vector<std::string> sharedWith; // character names (CollectionShare::Some)

    // Whether this character's player sees it (everyone's, or theirs).
    bool sharedWithCharacter(const std::string& character) const;
    bool add(const CollectionEntry& e); // false if it's already in
    bool contains(const CollectionEntry& e) const;
};

// "<world>/DnD Toolbox/Collections.json" (vault-relative; the world may be "").
std::string collectionsPath(const std::string& worldFolder);
// Reads the file (empty on a parse error, and `error` set).
std::vector<Collection> parseCollections(const std::string& json, std::string* error = nullptr);
std::string collectionsJson(const std::vector<Collection>& collections);
// An id not used yet.
std::string newCollectionId(const std::vector<Collection>& collections);
// "Shop stock", or "Shop stock 2" when that name is taken.
std::string uniqueCollectionName(const std::vector<Collection>& collections, const std::string& name);

// The collections for the player pages, as a JSON array [{"id","name","entries":[{"n","k","s","t"}]}] (name,
// kind label, source, the entry's text as markdown from `text`). character "": the ones shared with everyone
// (for every page); otherwise only the ones shared with that character by name (their own page adds these).
std::string collectionsPageJson(const std::vector<Collection>& collections, const std::string& character,
                                const std::function<std::string(const CollectionEntry&)>& text);
// "Spell", "Item", "Monster", "Rule"... for a 5etools tag.
std::string collectionKindLabel(const std::string& kind);

// A monster's stat block as markdown for the player page (AC, HP, speed, abilities, traits and actions).
std::string statblockMarkdown(const Statblock& s);

} // namespace dnd

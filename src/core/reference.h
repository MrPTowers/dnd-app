#pragma once

// Reference browser data: every 5etools entry the app can show (spells, items, monsters,
// conditions, diseases, actions, rules, races, classes, feats, backgrounds), with its text
// parsed into a tree of nodes the UI renders (sections, lists, tables, insets, quotes).

#include "core/rng.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

// One block of 5etools "entries".
struct EntryNode {
    enum class Kind { Paragraph, Section, List, Table, Inset, Quote };
    Kind kind = Kind::Paragraph;
    std::string text; // Paragraph: text with {@tags}; Quote: attribution ("by")
    std::string name; // Section / Inset / list item title
    std::vector<EntryNode> children;
    bool collapsible = false; // Section shown folded (e.g. subclasses)
    int edition = 0;          // a folded subclass: its rules edition (2014 / 2024), 0 otherwise
    // Extras as JSON for level up: a class feature's {"resource": ...} (workshop) or {"optional":
    // true} (a Tasha's optional class feature), a folded subclass's {"caster": "1/3"}, a book's read-aloud box
    // {"readaloud": true} or a stat block printed in a book {"statblock": true} (a link paragraph); empty otherwise.
    std::string meta;
    // Table
    std::string caption;
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
};

// Parses a JSON array of 5etools entries (as text) into nodes. Unknown entry types are
// rendered through their own "entries" or skipped.
std::vector<EntryNode> parseEntryNodes(const std::string& entriesJson);

// A table whose first column is a die ("d8", "{@dice d100}") with numbers or ranges per
// row: returns its die size ("d8" -> 8), else 0.
int tableDie(const EntryNode& table);
// Row index for a roll on such a table, or -1.
int tableRowForRoll(const EntryNode& table, int roll);

// QuickRef is last so saved pins (stored by number) keep their meaning.
enum class RefKind {
    Spell,
    Item,
    Monster,
    Condition,
    Disease,
    Status,
    Action,
    Rule,
    Race,
    Class,
    Feat,
    Background,
    QuickRef
};
inline constexpr int kRefKindCount = 13;
const char* refKindName(RefKind kind);     // "Spells", "Items", ...
const char* refKindSingular(RefKind kind); // "spell", "item", ...
// 5etools tag name -> kind ("spell", "item", "creature", "condition", ...); nullopt if not a reference.
std::optional<RefKind> refKindForTag(const std::string& tag);

struct RefEntry {
    RefKind kind = RefKind::Spell;
    std::string name;
    std::string source;
    int page = 0;
    bool reprinted = false;                                 // a newer (2024) version exists
    std::vector<std::pair<std::string, std::string>> facts; // "Casting Time" -> "1 action"
    std::vector<EntryNode> body;
    std::map<std::string, std::string> filters; // "level" -> "3", "school" -> "Evocation", "cr" -> "5"
    std::string subtitle;                       // "3rd-level evocation", "Wondrous item, rare"
    std::string section;                        // QuickRef: "Combat", "DM Screen: Running the Game", ...
    int sectionOrder = 0;                       // QuickRef: book order of the section
    std::string editionField;                   // 5etools "edition": "one", "classic" or "" (not given)
    // Species, backgrounds, feats and classes: their 5etools choice fields as JSON (ability, size,
    // skillProficiencies, feats, additionalSpells, startingProficiencies...), for the character
    // builder. A subrace also has its species' under "_parent". Mundane items: type, weight,
    // value, damage, AC, properties and pack contents. Empty otherwise.
    std::string raw;
    bool homebrew = false; // added from a homebrew document (the world's or another)

    std::string key() const { return name + "|" + source; }
    int edition() const; // 2014 or 2024: the "edition" field when given, else by book (editionOf)
};

struct ReferenceData {
    std::vector<RefEntry> entries; // sorted by kind, then name
    std::vector<std::string> warnings;
    std::string baseItemsJson; // items-base.json, for homebrew generic variants added later
    // optionalfeatures.json (fighting styles, invocations, metamagic...) as a JSON array of
    // {"name","source","edition","types":["EI"],"pre":<5etools prerequisite>|null,"text"}.
    std::string optionalFeaturesJson;

    // By kind and name; prefers `source`, then a 2024 version if `prefer2024`.
    const RefEntry* find(RefKind kind, const std::string& name, const std::string& source = "",
                         bool prefer2024 = false) const;
};

// A background's "Suggested Characteristics" tables as {"traits":[...],"ideals":[...],"bonds":[...],
// "flaws":[...]} (plain text, empty lists when it has none), for the Background tab's "+ Add".
std::string suggestedCharacteristicsJson(const RefEntry& background);

struct Monster;
// Adds (or replaces) monster entries from the bestiary; the UI shows their stat block card.
void addMonsters(ReferenceData& data, const std::vector<Monster>& monsters);

// Loads everything from a 5etools data folder (missing files are skipped with a warning).
ReferenceData loadReference(const std::string& dataDir);
// Adds the spells, items, rules, feats, backgrounds, races and classes of one 5etools-format
// document (a homebrew file). Homebrew subclasses of classes from elsewhere become entries.
void addReferenceDocument(ReferenceData& data, const std::string& jsonText);

// The filter panel's facets for a kind: the filter key, its label, and whether an entry can have several
// values ("Wizard, Sorcerer": these can be matched with AND).
struct RefFacetDef {
    const char* key;
    const char* label;
    bool list;
};
std::vector<RefFacetDef> refFacets(RefKind kind);
// An entry's values for a facet ("source" is its book); list facets are split on commas.
std::vector<std::string> refFacetValues(const RefEntry& e, const std::string& key);

// One facet's state in the filter panel: values that must match (any of them, or all with matchAll) and
// values that must not.
struct RefFacet {
    std::vector<std::string> include, exclude;
    bool matchAll = false;
};
// A search box's text split into "key:value" tags (school:evocation, cr:5, damage:fire, source:XPHB;
// quotes keep spaces: type:"wondrous item") and the remaining words.
struct RefQuery {
    std::string text;
    std::vector<std::pair<std::string, std::string>> tags; // facet key -> value
};
RefQuery parseRefQuery(const std::string& query, RefKind kind);
// Entries of `kind` matching the query (the text in the name, or equal to one of their facet values; every
// tag), the edition (as below) and the facets.
std::vector<const RefEntry*> searchReferenceFacets(const ReferenceData& data, RefKind kind, const std::string& query,
                                                   int edition, const std::map<std::string, RefFacet>& facets);

// Search helper: entries of `kind` whose name contains `query` (case-insensitive), filtered by
// edition (0 = both, 2014, 2024; for 2024 reprinted entries are hidden), books (empty = any)
// and filter values (key -> required value; empty value = any).
std::vector<const RefEntry*> searchReference(const ReferenceData& data, RefKind kind, const std::string& query,
                                             int edition, const std::vector<std::string>& books,
                                             const std::map<std::string, std::string>& filters);

// Markdown for some entry nodes (headings start at `depth` #s).
std::string nodesMarkdown(const std::vector<EntryNode>& nodes, int depth = 3);
// Markdown for a vault note of the entry (tags removed, tables as markdown tables).
std::string referenceNoteText(const RefEntry& entry);

} // namespace dnd

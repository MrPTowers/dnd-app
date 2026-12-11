#pragma once

// NPC relationships: typed lines under a "Relationships" heading of an NPC note
//
//   ## Relationships
//   - Rival: [[Medire Thorne]]
//   - Owes money to: [[Taskmaster Ophelia]], [[Godfrey]]
//
// plus a force-directed layout for drawing the graph.

#include <string>
#include <utility>
#include <vector>

namespace dnd {

// The kind of a relationship, guessed from its type's words (#394): it picks the graph's color.
enum class RelationKind { Ally, Rival, Family, Romance, Work, Other };

struct Relation {
    std::string type;   // "Rival" (as written)
    std::string target; // link target
    // Details in brackets after the links (#394): "- Lover: [[Ophelia]] (secret, one-way, strong)".
    bool secret = false;
    bool broken = false;
    bool oneWay = false;
    int strength = 0;                // -1 weak, 0 normal, 1 strong
    std::vector<std::string> extras; // other words in the brackets, as written
    int line = -1;                   // the note's line it's on (0-based), for editing
    bool operator==(const Relation& o) const;
};

// Typed relations from the note's Relationships section (any heading level).
std::vector<Relation> parseRelations(const std::string& markdown);

RelationKind relationKind(const std::string& type);
const char* relationKindName(RelationKind kind); // "Ally", "Rival", ...

// The line for a relation: "- Lover: [[Ophelia]] (secret, one-way)".
std::string relationLine(const Relation& r);
// Editing a note's Relationships section, the rest of the note untouched (#394). `line` and `target` say which
// relation (as parseRelations gave them); a line with several links loses only that link.
// Adds a line at the end of the section, creating "## Relationships" at the end of the note when there's none.
std::string addRelation(const std::string& markdown, const Relation& r);
std::string removeRelation(const std::string& markdown, int line, const std::string& target);
// Replaces it with `r`, on its own line where the old one was.
std::string replaceRelation(const std::string& markdown, int line, const std::string& target, const Relation& r);

struct GraphEdge {
    int a = 0, b = 0;
};

// Positions in [0, 1] x [0, 1] for `nodes` nodes (Fruchterman-Reingold, deterministic).
std::vector<std::pair<float, float>> layoutGraph(int nodes, const std::vector<GraphEdge>& edges, int iterations = 300);

} // namespace dnd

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

// Clusters (#443): one box per cluster; each cluster's nodes are laid out on their own inside its box (edges between
// clusters are left out of the layout). `clusterOf[i]` is in [0, clusters).
struct ClusterBox {
    float x0 = 0, y0 = 0, x1 = 1, y1 = 1;
};
// The boxes fill [0, aspect] x [0, 1] (aspect = width / height of the canvas), each with room in proportion to its
// node count, the biggest first.
std::vector<std::pair<float, float>> layoutClusters(int nodes, const std::vector<GraphEdge>& edges,
                                                    const std::vector<int>& clusterOf, int clusters,
                                                    std::vector<ClusterBox>* boxes = nullptr, float aspect = 1.0f);

class VaultIndex;
struct VaultNote;

// The continents (#443): the titles of the notes tagged #landmass, sorted.
std::vector<std::string> landmassNames(const VaultIndex& index);
// The continent a note belongs to: a folder on its path named like a continent ("Places/Tegenmar/Groups"), else the
// continent of the note its `location` property links to ("[[Annabar]]"). "" when neither says.
std::string continentOf(const VaultIndex& index, const VaultNote& note, const std::vector<std::string>& continents);
// A player party (#482): a note tagged #party (or #party/...). Said outright: guessing from the members made a group
// with one PC among two members a party.
bool isPlayerParty(const VaultNote& note);

struct WorldTimeline;
// The continents a party has been to (#483): those its note's `continents` property names (links or plain names, a
// list or one value), then those of the places linked from its timeline entries (entries under a party bullet named
// like the note's title or an alias, details included; places linked, else place notes named in plain text).
// Each once, property first. `latest` is the continent of the
// last place the timeline puts it in, else the property's first, else "".
struct PartyContinents {
    std::vector<std::string> all;
    std::string latest;
};
PartyContinents partyContinents(const VaultIndex& index, const VaultNote& party,
                                const std::vector<std::string>& continents, const WorldTimeline* timeline);

} // namespace dnd

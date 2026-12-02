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

struct Relation {
    std::string type;   // "Rival" (as written)
    std::string target; // link target
};

// Typed relations from the note's Relationships section (any heading level).
std::vector<Relation> parseRelations(const std::string& markdown);

struct GraphEdge {
    int a = 0, b = 0;
};

// Positions in [0, 1] x [0, 1] for `nodes` nodes (Fruchterman-Reingold, deterministic).
std::vector<std::pair<float, float>> layoutGraph(int nodes, const std::vector<GraphEdge>& edges, int iterations = 300);

} // namespace dnd

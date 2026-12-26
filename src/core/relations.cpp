#include "core/relations.h"

#include "core/timeline.h"

#include "core/note.h"
#include "core/text.h"
#include "core/vault.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <unordered_map>

namespace dnd {

bool Relation::operator==(const Relation& o) const {
    return type == o.type && target == o.target && secret == o.secret && broken == o.broken && oneWay == o.oneWay &&
           strength == o.strength && extras == o.extras && line == o.line;
}

namespace {
std::vector<std::string> noteLines(const std::string& markdown) {
    std::vector<std::string> lines;
    std::istringstream in(markdown);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}
std::string joinLines(const std::vector<std::string>& lines, bool finalNewline) {
    std::string out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        out += lines[i];
        if (i + 1 < lines.size() || finalNewline) out += '\n';
    }
    return out;
}
// The Relationships section's lines: [heading, end) (end = the next heading at its level or above). -1 = none.
std::pair<int, int> sectionRange(const std::vector<std::string>& lines) {
    int start = -1, level = 0;
    bool fence = false;
    for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
        const std::string t = trim(lines[static_cast<std::size_t>(i)]);
        if (t.rfind("```", 0) == 0) fence = !fence;
        if (fence || t.empty() || t[0] != '#') continue;
        const int lv = static_cast<int>(t.find_first_not_of('#'));
        const std::string title = toLower(trim(t.substr(static_cast<std::size_t>(std::max(lv, 0)))));
        if (start >= 0 && lv <= level) return {start, i};
        if (start < 0 && (title.rfind("relationship", 0) == 0 || title == "relations")) start = i, level = lv;
    }
    return {start, start >= 0 ? static_cast<int>(lines.size()) : -1};
}
// The details in brackets after the last link: "(secret, one-way)".
void readDetails(const std::string& afterLinks, Relation& r) {
    const auto open = afterLinks.find('(');
    const auto close = afterLinks.find(')', open == std::string::npos ? 0 : open);
    if (open == std::string::npos || close == std::string::npos) return;
    std::string inside = afterLinks.substr(open + 1, close - open - 1);
    std::replace(inside.begin(), inside.end(), ';', ',');
    std::istringstream words(inside);
    for (std::string w; std::getline(words, w, ',');) {
        const std::string t = trim(w), low = toLower(t);
        if (t.empty()) continue;
        if (low == "secret")
            r.secret = true;
        else if (low == "broken")
            r.broken = true;
        else if (low == "one-way" || low == "one way" || low == "oneway")
            r.oneWay = true;
        else if (low == "weak")
            r.strength = -1;
        else if (low == "strong")
            r.strength = 1;
        else
            r.extras.push_back(t);
    }
}
} // namespace

std::vector<Relation> parseRelations(const std::string& markdown) {
    std::vector<Relation> out;
    std::istringstream in(markdown);
    int sectionLevel = 0; // > 0 while inside the Relationships section
    bool fence = false;
    int lineNo = -1;
    for (std::string line; std::getline(in, line);) {
        ++lineNo;
        const std::string t = trim(line);
        if (t.rfind("```", 0) == 0) fence = !fence;
        if (fence) continue;
        if (!t.empty() && t[0] == '#') {
            const int level = static_cast<int>(t.find_first_not_of('#'));
            const std::string title = toLower(trim(t.substr(static_cast<std::size_t>(std::max(level, 0)))));
            if (sectionLevel > 0 && level <= sectionLevel) sectionLevel = 0;
            if (title.rfind("relationship", 0) == 0 || title == "relations") sectionLevel = level;
            continue;
        }
        if (sectionLevel == 0) continue;
        std::string item = t;
        if (item.rfind("- ", 0) == 0 || item.rfind("* ", 0) == 0) item = trim(item.substr(2));
        const auto colon = item.find(':');
        const auto link = item.find("[[");
        if (colon == std::string::npos || link == std::string::npos || colon > link) continue;
        std::string type = trim(item.substr(0, colon));
        type.erase(std::remove(type.begin(), type.end(), '*'), type.end());
        if (type.empty()) continue;
        const std::string rest = item.substr(colon + 1);
        const auto lastLink = rest.rfind("]]");
        Relation base;
        base.type = type;
        base.line = lineNo;
        if (lastLink != std::string::npos) readDetails(rest.substr(lastLink + 2), base);
        for (const auto& l : parseWikiLinks(rest))
            if (!l.embed && !l.target.empty()) {
                Relation r = base;
                r.target = l.target;
                out.push_back(std::move(r));
            }
    }
    return out;
}

RelationKind relationKind(const std::string& type) {
    std::vector<std::string> words;
    std::string w;
    for (char ch : toLower(type) + " ") {
        if (std::isalpha(static_cast<unsigned char>(ch)))
            w += ch;
        else if (!w.empty())
            words.push_back(w), w.clear();
    }
    // A word matches a key it starts with ("hates" ~ "hate"); short keys must match exactly ("son", not "sonnet").
    const auto any = [&words](std::initializer_list<const char*> keys) {
        for (const auto& word : words)
            for (const char* k : keys) {
                const std::string key = k;
                if (word == key || (key.size() >= 4 && word.rfind(key, 0) == 0)) return true;
            }
        return false;
    };
    if (any({"mother",  "father",      "parent",      "son",         "daughter",   "child",  "children",
             "brother", "sister",      "sibling",     "cousin",      "aunt",       "uncle",  "niece",
             "nephew",  "grandmother", "grandfather", "grandparent", "grandchild", "family", "twin",
             "kin",     "heir",        "ancestor",    "descendant",  "mom",        "dad"}))
        return RelationKind::Family;
    if (any({"lover", "love", "beloved", "crush", "romance", "romantic", "betrothed", "fiance", "fiancee", "wife",
             "husband", "spouse", "married", "paramour", "suitor", "flame"}))
        return RelationKind::Romance;
    if (any({"rival", "enemy", "enemies", "foe", "nemesis", "hate", "hostile", "feud", "oppose", "against", "hunt",
             "betray", "despise", "loathe", "vendetta", "grudge", "war"}))
        return RelationKind::Rival;
    if (any({"serve",      "servant",  "employ",  "employer",  "employee",  "work",        "boss",    "master",
             "apprentice", "mentor",   "student", "member",    "leader",    "lead",        "agent",   "patron",
             "client",     "owe",      "debt",    "contact",   "informant", "owes",        "owed",    "owing",
             "guard",      "sworn",    "vassal",  "liege",     "lord",      "subordinate", "captain", "spy",
             "hire",       "business", "partner", "colleague", "commands",  "reports"}))
        return RelationKind::Work;
    if (any({"ally", "allies", "allied", "friend", "trust", "protect", "companion", "comrade", "support", "admire",
             "confidant", "loyal", "friendly", "helps"}))
        return RelationKind::Ally;
    return RelationKind::Other;
}

const char* relationKindName(RelationKind kind) {
    switch (kind) {
    case RelationKind::Ally: return "Ally";
    case RelationKind::Rival: return "Rival";
    case RelationKind::Family: return "Family";
    case RelationKind::Romance: return "Romance";
    case RelationKind::Work: return "Work";
    case RelationKind::Other: break;
    }
    return "Other";
}

std::string relationLine(const Relation& r) {
    std::vector<std::string> details;
    if (r.secret) details.emplace_back("secret");
    if (r.broken) details.emplace_back("broken");
    if (r.oneWay) details.emplace_back("one-way");
    if (r.strength < 0) details.emplace_back("weak");
    if (r.strength > 0) details.emplace_back("strong");
    for (const auto& e : r.extras) details.push_back(e);
    std::string out = "- " + trim(r.type) + ": [[" + trim(r.target) + "]]";
    if (!details.empty()) {
        out += " (";
        for (std::size_t i = 0; i < details.size(); ++i) out += (i ? ", " : "") + details[i];
        out += ")";
    }
    return out;
}

std::string addRelation(const std::string& markdown, const Relation& r) {
    auto lines = noteLines(markdown);
    const bool finalNewline = markdown.empty() || markdown.back() == '\n';
    auto [start, end] = sectionRange(lines);
    if (start < 0) {
        while (!lines.empty() && trim(lines.back()).empty()) lines.pop_back();
        if (!lines.empty()) lines.emplace_back("");
        lines.emplace_back("## Relationships");
        lines.emplace_back("");
        lines.push_back(relationLine(r));
        return joinLines(lines, true);
    }
    int at = end; // after the section's last non-blank line
    while (at > start + 1 && trim(lines[static_cast<std::size_t>(at - 1)]).empty()) --at;
    if (at == start + 1) { // an empty section: leave a blank line under the heading
        lines.insert(lines.begin() + at, "");
        ++at;
    }
    lines.insert(lines.begin() + at, relationLine(r));
    if (at + 1 < static_cast<int>(lines.size()) && !trim(lines[static_cast<std::size_t>(at) + 1]).empty() &&
        trim(lines[static_cast<std::size_t>(at) + 1])[0] == '#')
        lines.insert(lines.begin() + at + 1, "");
    return joinLines(lines, finalNewline);
}

namespace {
// Takes `target`'s link out of the line; true when nothing relational is left (the line should go).
bool dropLink(std::string& line, const std::string& target) {
    const auto colon = line.find(':');
    if (colon == std::string::npos) return true;
    int links = 0, matching = -1;
    std::size_t pos = colon;
    std::vector<std::pair<std::size_t, std::size_t>> spans; // [[...]] spans
    while ((pos = line.find("[[", pos)) != std::string::npos) {
        const auto close = line.find("]]", pos);
        if (close == std::string::npos) break;
        std::string inner = line.substr(pos + 2, close - pos - 2);
        const auto bar = inner.find('|');
        if (bar != std::string::npos) inner = inner.substr(0, bar);
        const auto hash = inner.find('#');
        if (hash != std::string::npos) inner = inner.substr(0, hash);
        if (matching < 0 && trim(inner) == target) matching = links;
        spans.emplace_back(pos, close + 2);
        ++links;
        pos = close + 2;
    }
    if (links <= 1 || matching < 0) return matching >= 0 || links == 0;
    auto [a, b] = spans[static_cast<std::size_t>(matching)];
    // Take a neighbouring ", " with it.
    if (b + 1 < line.size() && line.compare(b, 2, ", ") == 0)
        b += 2;
    else if (a >= 2 && line.compare(a - 2, 2, ", ") == 0)
        a -= 2;
    line.erase(a, b - a);
    return false;
}
} // namespace

std::string removeRelation(const std::string& markdown, int line, const std::string& target) {
    auto lines = noteLines(markdown);
    if (line < 0 || line >= static_cast<int>(lines.size())) return markdown;
    const bool finalNewline = !markdown.empty() && markdown.back() == '\n';
    if (dropLink(lines[static_cast<std::size_t>(line)], target)) lines.erase(lines.begin() + line);
    return joinLines(lines, finalNewline);
}

std::string replaceRelation(const std::string& markdown, int line, const std::string& target, const Relation& r) {
    auto lines = noteLines(markdown);
    if (line < 0 || line >= static_cast<int>(lines.size())) return addRelation(markdown, r);
    const bool finalNewline = !markdown.empty() && markdown.back() == '\n';
    std::string& old = lines[static_cast<std::size_t>(line)];
    const std::string indent =
        old.substr(0, old.find_first_not_of(" \t") == std::string::npos ? 0 : old.find_first_not_of(" \t"));
    if (dropLink(old, target))
        old = indent + relationLine(r);
    else
        lines.insert(lines.begin() + line + 1, indent + relationLine(r));
    return joinLines(lines, finalNewline);
}

namespace {
constexpr int kExactLayoutNodes = 400; // up to this many nodes every pair repels (as before #463)

// Barnes-Hut quadtree for big layouts: a square with its nodes' count and centre; a leaf holds one node (body).
struct QuadNode {
    double x = 0, y = 0, size = 0; // top-left corner and side
    double cx = 0, cy = 0;         // centre of mass
    int mass = 0;
    int body = -1;
    int child[4] = {-1, -1, -1, -1};
};

void buildQuadTree(const std::vector<std::pair<float, float>>& pos, std::vector<QuadNode>& tree) {
    double minX = pos[0].first, maxX = minX, minY = pos[0].second, maxY = minY;
    for (const auto& [x, y] : pos) {
        minX = std::min(minX, static_cast<double>(x)), maxX = std::max(maxX, static_cast<double>(x));
        minY = std::min(minY, static_cast<double>(y)), maxY = std::max(maxY, static_cast<double>(y));
    }
    tree.assign(1, QuadNode{});
    tree[0].x = minX, tree[0].y = minY, tree[0].size = std::max({maxX - minX, maxY - minY, 1e-6}) * 1.0001;
    const auto quadrant = [&tree](int n, double x, double y) {
        const QuadNode& q = tree[static_cast<std::size_t>(n)];
        const double h = q.size / 2;
        return (x >= q.x + h ? 1 : 0) + (y >= q.y + h ? 2 : 0);
    };
    const auto childOf = [&tree](int n, int quad) {
        if (tree[static_cast<std::size_t>(n)].child[quad] < 0) {
            QuadNode c;
            const QuadNode& q = tree[static_cast<std::size_t>(n)];
            c.size = q.size / 2;
            c.x = q.x + (quad & 1 ? c.size : 0);
            c.y = q.y + (quad & 2 ? c.size : 0);
            tree.push_back(c);
            tree[static_cast<std::size_t>(n)].child[quad] = static_cast<int>(tree.size() - 1);
        }
        return tree[static_cast<std::size_t>(n)].child[quad];
    };
    for (std::size_t b = 0; b < pos.size(); ++b) {
        const double x = pos[b].first, y = pos[b].second;
        int n = 0;
        for (int depth = 0;; ++depth) {
            QuadNode& q = tree[static_cast<std::size_t>(n)];
            q.cx = (q.cx * q.mass + x) / (q.mass + 1);
            q.cy = (q.cy * q.mass + y) / (q.mass + 1);
            ++q.mass;
            if (q.mass == 1) { // was empty: a leaf now
                q.body = static_cast<int>(b);
                break;
            }
            if (depth > 40) break; // nodes on the same spot: they stay together in this square
            if (q.body >= 0) {     // a leaf with one node: push that node down a level
                const int old = q.body;
                tree[static_cast<std::size_t>(n)].body = -1;
                const auto& op = pos[static_cast<std::size_t>(old)];
                const int c = childOf(n, quadrant(n, op.first, op.second));
                QuadNode& cq = tree[static_cast<std::size_t>(c)];
                cq.cx = op.first, cq.cy = op.second, cq.mass = 1, cq.body = old;
            }
            n = childOf(n, quadrant(n, x, y));
        }
    }
}
} // namespace

std::vector<std::pair<float, float>> layoutGraph(int nodes, const std::vector<GraphEdge>& edges, int iterations) {
    std::vector<std::pair<float, float>> pos(static_cast<std::size_t>(std::max(nodes, 0)));
    if (nodes <= 0) return pos;
    // Start on a spiral so the result doesn't depend on a random seed.
    for (int i = 0; i < nodes; ++i) {
        const double r = 0.45 * std::sqrt((i + 0.5) / nodes), angle = i * 2.399963; // golden angle
        pos[static_cast<std::size_t>(i)] = {static_cast<float>(0.5 + r * std::cos(angle)),
                                            static_cast<float>(0.5 + r * std::sin(angle))};
    }
    if (nodes == 1) return {{0.5f, 0.5f}};
    const double k = std::sqrt(1.0 / nodes); // ideal distance
    std::vector<double> dx(pos.size()), dy(pos.size());
    std::vector<QuadNode> tree; // big graphs
    std::vector<int> stack;
    double temperature = 0.1;
    // Big graphs take fewer, bigger steps, cooling to the same final temperature.
    if (nodes > kExactLayoutNodes) iterations = std::max(60, iterations * kExactLayoutNodes / nodes);
    const double cooling = nodes > kExactLayoutNodes ? std::pow(0.002 / 0.1, 1.0 / iterations) : 0.985;
    for (int it = 0; it < iterations; ++it) {
        std::fill(dx.begin(), dx.end(), 0.0);
        std::fill(dy.begin(), dy.end(), 0.0);
        const auto repel = [&](std::size_t i, std::size_t j) {
            double ex = pos[i].first - pos[j].first, ey = pos[i].second - pos[j].second;
            double d2 = ex * ex + ey * ey;
            if (d2 < 1e-9) {
                ex = 1e-3 * std::cos(static_cast<double>(i + j));
                ey = 1e-3 * std::sin(static_cast<double>(i + j));
                d2 = ex * ex + ey * ey;
            }
            const double f = k * k / d2; // repulsion k^2/d, along the unit vector (e/d)
            dx[i] += ex * f, dy[i] += ey * f, dx[j] -= ex * f, dy[j] -= ey * f;
        };
        if (nodes <= kExactLayoutNodes) {
            for (std::size_t i = 0; i < pos.size(); ++i)
                for (std::size_t j = i + 1; j < pos.size(); ++j) repel(i, j);
        } else {
            // A big graph (#463): Barnes-Hut. A quadtree of the nodes; a far-off square pushes as one mass at its
            // centre, so each node meets a few dozen squares instead of every other node.
            buildQuadTree(pos, tree);
            for (std::size_t i = 0; i < pos.size(); ++i) {
                stack.assign(1, 0);
                while (!stack.empty()) {
                    const QuadNode& q = tree[static_cast<std::size_t>(stack.back())];
                    stack.pop_back();
                    if (q.mass == 0) continue;
                    double ex = pos[i].first - q.cx, ey = pos[i].second - q.cy;
                    double d2 = ex * ex + ey * ey;
                    if (q.body >= 0) { // one node
                        if (static_cast<std::size_t>(q.body) == i) continue;
                        if (d2 < 1e-9) {
                            const auto j = static_cast<std::size_t>(q.body);
                            ex = 1e-3 * std::cos(static_cast<double>(i + j));
                            ey = 1e-3 * std::sin(static_cast<double>(i + j));
                            d2 = ex * ex + ey * ey;
                        }
                    } else if (q.size * q.size >= 0.81 * d2) { // too close to stand in for its nodes: open it
                        for (const int c : q.child)
                            if (c >= 0) stack.push_back(c);
                        continue;
                    }
                    const double f = k * k * q.mass / std::max(d2, 1e-9);
                    dx[i] += ex * f, dy[i] += ey * f;
                }
            }
        }
        for (const auto& e : edges) {
            if (e.a == e.b || e.a < 0 || e.b < 0 || e.a >= nodes || e.b >= nodes) continue;
            const auto a = static_cast<std::size_t>(e.a), b = static_cast<std::size_t>(e.b);
            const double ex = pos[a].first - pos[b].first, ey = pos[a].second - pos[b].second;
            const double d = std::sqrt(ex * ex + ey * ey) + 1e-9;
            const double f = d / k; // attraction d^2/k, along e/d
            dx[a] -= ex * f, dy[a] -= ey * f, dx[b] += ex * f, dy[b] += ey * f;
        }
        for (std::size_t i = 0; i < pos.size(); ++i) {
            // Gentle pull to the centre keeps separate clusters on screen.
            dx[i] += (0.5 - pos[i].first) * 0.05 * nodes;
            dy[i] += (0.5 - pos[i].second) * 0.05 * nodes;
            const double len = std::sqrt(dx[i] * dx[i] + dy[i] * dy[i]) + 1e-9;
            const double step = std::min(len, temperature);
            pos[i].first += static_cast<float>(dx[i] / len * step);
            pos[i].second += static_cast<float>(dy[i] / len * step);
        }
        temperature = std::max(0.002, temperature * cooling);
    }
    // Normalise into [0, 1] keeping the aspect ratio.
    float minX = pos[0].first, maxX = minX, minY = pos[0].second, maxY = minY;
    for (const auto& [x, y] : pos) {
        minX = std::min(minX, x), maxX = std::max(maxX, x), minY = std::min(minY, y), maxY = std::max(maxY, y);
    }
    const float span = std::max({maxX - minX, maxY - minY, 1e-6f});
    for (auto& [x, y] : pos) {
        x = (x - minX) / span + (1.0f - (maxX - minX) / span) * 0.5f;
        y = (y - minY) / span + (1.0f - (maxY - minY) / span) * 0.5f;
    }
    return pos;
}

namespace {
// Splits `box` among the clusters in `order[from, to)` by weight, cutting across its longer side (a simple treemap).
void splitBoxes(const std::vector<int>& order, std::size_t from, std::size_t to, const std::vector<float>& weight,
                ClusterBox box, std::vector<ClusterBox>& out) {
    if (to <= from) return;
    if (to - from == 1) {
        out[static_cast<std::size_t>(order[from])] = box;
        return;
    }
    float total = 0;
    for (std::size_t i = from; i < to; ++i) total += weight[static_cast<std::size_t>(order[i])];
    float half = 0;
    std::size_t mid = from;
    while (mid < to - 1 && (half + weight[static_cast<std::size_t>(order[mid])] * 0.5f) < total * 0.5f)
        half += weight[static_cast<std::size_t>(order[mid++])];
    if (mid == from) half += weight[static_cast<std::size_t>(order[mid++])];
    const float share = half / total;
    ClusterBox first = box, second = box;
    if (box.x1 - box.x0 >= box.y1 - box.y0)
        first.x1 = second.x0 = box.x0 + (box.x1 - box.x0) * share;
    else
        first.y1 = second.y0 = box.y0 + (box.y1 - box.y0) * share;
    splitBoxes(order, from, mid, weight, first, out);
    splitBoxes(order, mid, to, weight, second, out);
}
} // namespace

std::vector<std::pair<float, float>> layoutClusters(int nodes, const std::vector<GraphEdge>& edges,
                                                    const std::vector<int>& clusterOf, int clusters,
                                                    std::vector<ClusterBox>* boxes, float aspect) {
    std::vector<std::pair<float, float>> pos(static_cast<std::size_t>(std::max(nodes, 0)), {aspect * 0.5f, 0.5f});
    if (boxes) boxes->assign(static_cast<std::size_t>(std::max(clusters, 0)), {});
    if (nodes <= 0 || clusters <= 0) return pos;
    std::vector<std::vector<int>> members(static_cast<std::size_t>(clusters));
    for (int i = 0; i < nodes; ++i) {
        const int c = std::clamp(clusterOf[static_cast<std::size_t>(i)], 0, clusters - 1);
        members[static_cast<std::size_t>(c)].push_back(i);
    }
    std::vector<float> weight(static_cast<std::size_t>(clusters));
    std::vector<int> order(static_cast<std::size_t>(clusters));
    for (int c = 0; c < clusters; ++c) {
        weight[static_cast<std::size_t>(c)] = static_cast<float>(members[static_cast<std::size_t>(c)].size()) + 2.0f;
        order[static_cast<std::size_t>(c)] = c;
    }
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return weight[static_cast<std::size_t>(a)] > weight[static_cast<std::size_t>(b)];
    });
    std::vector<ClusterBox> cells(static_cast<std::size_t>(clusters));
    splitBoxes(order, 0, order.size(), weight, {0, 0, std::max(aspect, 0.1f), 1}, cells);
    for (int c = 0; c < clusters; ++c) {
        const auto& m = members[static_cast<std::size_t>(c)];
        ClusterBox cell = cells[static_cast<std::size_t>(c)];
        // A gap between the boxes, and room inside for the name on top and the labels under the nodes.
        const float gap = 0.012f;
        cell = {cell.x0 + gap, cell.y0 + gap, cell.x1 - gap, cell.y1 - gap};
        if (boxes) (*boxes)[static_cast<std::size_t>(c)] = cell;
        std::vector<int> local(static_cast<std::size_t>(nodes), -1);
        for (std::size_t j = 0; j < m.size(); ++j) local[static_cast<std::size_t>(m[j])] = static_cast<int>(j);
        std::vector<GraphEdge> inside;
        for (const auto& e : edges)
            if (e.a >= 0 && e.b >= 0 && e.a < nodes && e.b < nodes && local[static_cast<std::size_t>(e.a)] >= 0 &&
                local[static_cast<std::size_t>(e.b)] >= 0)
                inside.push_back({local[static_cast<std::size_t>(e.a)], local[static_cast<std::size_t>(e.b)]});
        const auto laid = layoutGraph(static_cast<int>(m.size()), inside);
        const float w = cell.x1 - cell.x0, h = cell.y1 - cell.y0;
        const float x0 = cell.x0 + w * 0.1f, y0 = cell.y0 + h * 0.14f, iw = w * 0.8f, ih = h * 0.74f;
        for (std::size_t j = 0; j < m.size(); ++j)
            pos[static_cast<std::size_t>(m[j])] = {x0 + laid[j].first * iw, y0 + laid[j].second * ih};
    }
    return pos;
}

std::vector<std::string> landmassNames(const VaultIndex& index) {
    std::vector<std::string> out;
    for (const VaultNote* n : index.withTag("landmass"))
        if (n->folder.rfind("Templates", 0) != 0 && std::find(out.begin(), out.end(), n->title) == out.end())
            out.push_back(n->title);
    std::sort(out.begin(), out.end());
    return out;
}

namespace {
std::string continentFromFolder(const std::string& folder, const std::vector<std::string>& continents) {
    std::size_t start = 0;
    while (start <= folder.size()) {
        std::size_t end = folder.find('/', start);
        if (end == std::string::npos) end = folder.size();
        const std::string part = toLower(folder.substr(start, end - start));
        for (const auto& c : continents)
            if (toLower(c) == part) return c;
        start = end + 1;
    }
    return "";
}
} // namespace

std::string continentOf(const VaultIndex& index, const VaultNote& note, const std::vector<std::string>& continents) {
    if (std::string c = continentFromFolder(note.folder, continents); !c.empty()) return c;
    const auto text = index.text(note.path);
    if (!text) return "";
    const auto location = Note::parse(*text).get("location");
    if (!location) return "";
    const auto links = parseWikiLinks(*location);
    const VaultNote* place = index.resolve(links.empty() ? *location : links.front().target, note.path);
    if (!place || place == &note) return "";
    for (const auto& c : continents)
        if (toLower(c) == toLower(place->title)) return c;
    return continentFromFolder(place->folder, continents);
}

bool isPlayerParty(const VaultNote& note) {
    for (const auto& t : note.tags) {
        const std::string tag = toLower(t);
        if (tag == "party" || tag.rfind("party/", 0) == 0) return true;
    }
    return false;
}

PartyContinents partyContinents(const VaultIndex& index, const VaultNote& party,
                                const std::vector<std::string>& continents, const WorldTimeline* timeline) {
    PartyContinents out;
    const auto add = [&](const std::string& c) {
        if (!c.empty() && std::find(out.all.begin(), out.all.end(), c) == out.all.end()) out.all.push_back(c);
    };
    // A link or name: a continent itself, else the continent of the note it names.
    const auto continentNamed = [&](const std::string& ref) -> std::string {
        const std::string name = trim(ref);
        for (const auto& c : continents)
            if (toLower(c) == toLower(name)) return c;
        const VaultNote* place = index.resolve(name, party.path);
        if (!place || place == &party) return "";
        for (const auto& c : continents)
            if (toLower(c) == toLower(place->title)) return c;
        return continentOf(index, *place, continents);
    };
    if (const auto text = index.text(party.path)) {
        const Note note = Note::parse(*text);
        for (const std::string& value : note.getList("continents")) {
            const auto links = parseWikiLinks(value);
            if (links.empty()) add(continentNamed(value));
            for (const auto& link : links) add(continentNamed(link.target));
        }
    }
    const std::string fromProperty = out.all.empty() ? "" : out.all.front();
    if (timeline) {
        // Places named in plain text count too (timelines are often written without links): the titles of notes kept
        // under a continent's folder or tagged as places, matched as whole words, longest first.
        std::vector<std::pair<std::string, std::string>> places; // lower-case title, continent
        places.reserve(continents.size());
        for (const auto& c : continents) places.emplace_back(toLower(c), c);
        for (const auto& n : index.notes()) {
            if (n.title.size() < 4 || &n == &party) continue;
            bool place = false;
            for (const auto& t : n.tags) {
                const std::string tag = toLower(t);
                place = place || tag == "settlement" || tag == "city" || tag == "town" || tag == "village" ||
                        tag == "region" || tag == "nation" || tag == "location" || tag == "place" ||
                        tag == "landmark" || tag == "district" || tag == "natural-feature";
            }
            if (!place) continue;
            if (std::string c = continentFromFolder(n.folder, continents); !c.empty())
                places.emplace_back(toLower(n.title), c);
        }
        std::stable_sort(places.begin(), places.end(),
                         [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
        const auto isWordChar = [](char ch) { return std::isalnum(static_cast<unsigned char>(ch)) != 0; };
        const auto named = [&](const std::string& text) { // continents of the places named, in text order
            const std::string lower = toLower(text);
            std::vector<std::pair<std::size_t, std::string>> hits;
            std::vector<bool> used(lower.size(), false);
            for (const auto& [name, c] : places)
                for (std::size_t at = lower.find(name); at != std::string::npos; at = lower.find(name, at + 1)) {
                    const std::size_t end = at + name.size();
                    if ((at > 0 && isWordChar(lower[at - 1])) || (end < lower.size() && isWordChar(lower[end])) ||
                        used[at])
                        continue;
                    std::fill(used.begin() + static_cast<std::ptrdiff_t>(at),
                              used.begin() + static_cast<std::ptrdiff_t>(end), true);
                    hits.emplace_back(at, c);
                }
            std::sort(hits.begin(), hits.end());
            std::vector<std::string> out;
            out.reserve(hits.size());
            for (auto& h : hits) out.push_back(std::move(h.second));
            return out;
        };
        std::vector<std::string> names{toLower(party.title)};
        for (const auto& a : party.aliases) names.push_back(toLower(a));
        for (const auto& era : timeline->eras)
            for (const auto& date : era.dates)
                for (const auto& entry : date.entries) {
                    if (entry.party.empty() ||
                        std::find(names.begin(), names.end(), toLower(trim(entry.party))) == names.end())
                        continue;
                    std::string text = entry.text;
                    for (const auto& d : entry.details) text += "\n" + d;
                    const auto links = parseWikiLinks(text);
                    for (const auto& link : links)
                        if (std::string c = continentNamed(link.target); !c.empty()) {
                            add(c);
                            out.latest = c;
                        }
                    if (links.empty())
                        for (const auto& c : named(text)) {
                            add(c);
                            out.latest = c;
                        }
                }
    }
    if (out.latest.empty()) out.latest = fromProperty;
    return out;
}

} // namespace dnd

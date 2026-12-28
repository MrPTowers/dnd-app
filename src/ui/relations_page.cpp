// NPC graph: who knows, hates or owes whom. Typed edges come from "Rival: [[Name]]" lines under a
// Relationships heading in NPC notes; other links between NPC notes are untyped edges.

#include "core/relations.h"
#include "core/session_prep.h" // noteCategory
#include "core/settlements.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/timeline.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_view.h"
#include <misc/cpp/imgui_stdlib.h>

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct Edge {
    int a = 0, b = 0;  // a's note lists b
    std::string type;  // "" = untyped link
    dnd::Relation rel; // the details (#395)
    dnd::RelationKind kind = dnd::RelationKind::Other;
};

struct RelationsState {
    int generation = -1;
    std::vector<const dnd::VaultNote*> notes; // node -> note
    std::vector<int> kindOf;                  // node: 0 another note, 1 NPC, 2 faction (#396), 3 player party (#443)
    std::vector<std::string> continentOf;     // node: its continent, "" when the vault doesn't say (#443)
    std::vector<std::vector<std::string>> visited; // node: a party's continents, its latest one in continentOf (#483)
    std::vector<std::string> continents;           // the vault's #landmass notes
    std::vector<Edge> edges;
    std::vector<std::string> types; // distinct relation types
    std::vector<std::pair<float, float>> pos;
    bool showUntyped = true, showLonely = false;
    int show = 0; // 0 NPCs and factions, 1 NPCs, 2 factions (#396)
    int layoutShow = 0;
    int continent = 0;    // 0 every continent, else continents[continent - 1] (#443)
    bool grouped = false; // one labelled cluster per continent (#443)
    int layoutContinent = 0;
    bool layoutGrouped = false;
    // The settlement filter (#452): the NPCs who live there and what they're tied to.
    std::vector<dnd::SettlementInfo> settlements;
    int settlement = 0, layoutSettlement = 0; // 0 everywhere, else settlements[settlement - 1]
    std::set<std::string> livesThere;         // paths of the picked settlement's people
    float aspect = 1.0f, layoutAspect = 1.0f; // the canvas's width / height; the layout's (grouped only)
    std::vector<dnd::ClusterBox> boxes;       // the clusters' boxes and names, when grouped
    std::vector<std::string> boxNames;
    // The side panel (#397): the clicked note, kept by path across reloads, and the relationship being edited.
    std::string selected;
    bool editing = false;
    int editLine = -1;      // -1: a new one
    std::string editTarget; // the old target, when changing one
    dnd::Relation draft;
    std::string draftExtras; // "since the fire, ..."
    int targetPick = -1;
    std::string query;
    int focus = -1;
    ImVec2 pan{0, 0};
    float zoom = 1.0f;
    bool layoutFor[2] = {true, false}; // the showUntyped / showLonely the layout was made for
};

RelationsState& state() {
    static RelationsState s = [] {
        RelationsState r;
        if (const char* grouped = std::getenv("DND_GRAPH_GROUPED")) r.grouped = *grouped == '1'; // screenshots
        if (const char* pick = std::getenv("DND_GRAPH_CONTINENT")) r.continent = std::atoi(pick);
        return r;
    }();
    return s;
}

// The filter (#396): NPCs only hides factions, factions only hides NPCs.
bool nodeShownByKind(const RelationsState& s, int i) {
    const int k = s.kindOf[static_cast<std::size_t>(i)];
    return !((s.show == 1 && k >= 2) || (s.show == 2 && k == 1));
}
std::string pickedContinent(const RelationsState& s) {
    return s.continent > 0 && s.continent <= static_cast<int>(s.continents.size())
               ? s.continents[static_cast<std::size_t>(s.continent - 1)]
               : "";
}
// The continent filter (#443): that continent's factions and NPCs, and the NPCs and parties tied to its factions.
bool nodeOnContinent(const RelationsState& s, int i) {
    const std::string want = pickedContinent(s);
    if (want.empty() || s.continentOf[static_cast<std::size_t>(i)] == want) return true;
    const auto& been = s.visited[static_cast<std::size_t>(i)];
    if (std::find(been.begin(), been.end(), want) != been.end()) return true;
    if (s.kindOf[static_cast<std::size_t>(i)] == 2) return false;
    for (const auto& e : s.edges) {
        const int other = e.a == i ? e.b : e.b == i ? e.a : -1;
        if (other >= 0 && s.kindOf[static_cast<std::size_t>(other)] == 2 &&
            s.continentOf[static_cast<std::size_t>(other)] == want)
            return true;
    }
    return false;
}
// The settlement filter (#452): its people, and the notes tied to them.
bool nodeInSettlement(const RelationsState& s, int i) {
    if (s.settlement <= 0) return true;
    const auto lives = [&s](int n) { return s.livesThere.count(s.notes[static_cast<std::size_t>(n)]->path) > 0; };
    if (lives(i)) return true;
    for (const auto& e : s.edges) {
        const int other = e.a == i ? e.b : e.b == i ? e.a : -1;
        if (other >= 0 && lives(other)) return true;
    }
    return false;
}
bool nodeShown(const RelationsState& s, int i) {
    return nodeShownByKind(s, i) && nodeOnContinent(s, i) && nodeInSettlement(s, i);
}
bool edgeShown(const RelationsState& s, const Edge& e) {
    return (s.showUntyped || !e.type.empty()) && nodeShown(s, e.a) && nodeShown(s, e.b);
}
// A faction note: tagged #faction, #group or #organization (like the Campaign page's standing list), or kept in a
// factions / organizations folder.
bool isFactionNote(const dnd::VaultNote& n) {
    for (const auto& t : n.tags) {
        const std::string tag = dnd::toLower(t);
        if (tag == "faction" || tag == "group" || tag == "organization" || tag == "organisation" || tag == "party" ||
            tag.rfind("faction/", 0) == 0 || tag.rfind("party/", 0) == 0)
            return true;
    }
    if (dnd::noteCategory(n.folder, n.tags) == "NPC") return false;
    const std::string f = dnd::toLower(n.folder);
    return f.find("faction") != std::string::npos || f.find("organi") != std::string::npos;
}
int nodeKindOf(const dnd::VaultNote& n) {
    if (isFactionNote(n)) return dnd::isPlayerParty(n) ? 3 : 2;
    return dnd::noteCategory(n.folder, n.tags) == "NPC" ? 1 : 0;
}

void relayout(RelationsState& s) {
    // Lay out only the visible nodes, using the visible edges.
    std::vector<int> index(s.notes.size(), -1);
    std::vector<int> degree(s.notes.size(), 0);
    for (const auto& e : s.edges)
        if (edgeShown(s, e)) ++degree[static_cast<std::size_t>(e.a)], ++degree[static_cast<std::size_t>(e.b)];
    int count = 0;
    for (std::size_t i = 0; i < s.notes.size(); ++i)
        if (nodeShown(s, static_cast<int>(i)) && (degree[i] > 0 || (s.showLonely && s.kindOf[i] > 0)))
            index[i] = count++;
    std::vector<dnd::GraphEdge> edges;
    for (const auto& e : s.edges)
        if (edgeShown(s, e))
            edges.push_back({index[static_cast<std::size_t>(e.a)], index[static_cast<std::size_t>(e.b)]});
    s.boxes.clear();
    s.boxNames.clear();
    std::vector<std::pair<float, float>> laid;
    if (s.grouped) {
        // A node's cluster: its continent, else the continent of the factions it's tied to most, else "Elsewhere".
        std::vector<std::string> cluster(s.notes.size());
        std::vector<std::vector<int>> neighbours(s.notes.size()); // shown edges by node, once (#463)
        for (const auto& e : s.edges)
            if (edgeShown(s, e) && e.a != e.b) {
                neighbours[static_cast<std::size_t>(e.a)].push_back(e.b);
                neighbours[static_cast<std::size_t>(e.b)].push_back(e.a);
            }
        for (std::size_t i = 0; i < s.notes.size(); ++i) {
            if (index[i] < 0) continue;
            cluster[i] = s.continentOf[i];
            if (!cluster[i].empty() || s.kindOf[i] == 2) continue;
            std::map<std::string, int> votes;
            for (const int other : neighbours[i])
                if (!s.continentOf[static_cast<std::size_t>(other)].empty())
                    ++votes[s.continentOf[static_cast<std::size_t>(other)]];
            int best = 0;
            for (const auto& [name, n] : votes)
                if (n > best) best = n, cluster[i] = name;
        }
        for (std::size_t i = 0; i < s.notes.size(); ++i)
            if (index[i] >= 0 && cluster[i].empty()) cluster[i] = "Elsewhere";
        for (const auto& c : s.continents)
            if (std::find(cluster.begin(), cluster.end(), c) != cluster.end()) s.boxNames.push_back(c);
        if (std::find(cluster.begin(), cluster.end(), "Elsewhere") != cluster.end())
            s.boxNames.emplace_back("Elsewhere");
        std::vector<int> clusterOf(static_cast<std::size_t>(count), 0);
        for (std::size_t i = 0; i < s.notes.size(); ++i)
            if (index[i] >= 0)
                clusterOf[static_cast<std::size_t>(index[i])] =
                    static_cast<int>(std::find(s.boxNames.begin(), s.boxNames.end(), cluster[i]) - s.boxNames.begin());
        s.layoutAspect = std::clamp(s.aspect, 0.5f, 4.0f);
        laid =
            dnd::layoutClusters(count, edges, clusterOf, static_cast<int>(s.boxNames.size()), &s.boxes, s.layoutAspect);
    } else {
        s.layoutAspect = 1.0f;
        laid = dnd::layoutGraph(count, edges);
    }
    s.pos.assign(s.notes.size(), {-1.0f, -1.0f});
    for (std::size_t i = 0; i < s.notes.size(); ++i)
        if (index[i] >= 0) s.pos[i] = laid[static_cast<std::size_t>(index[i])];
    s.layoutFor[0] = s.showUntyped;
    s.layoutFor[1] = s.showLonely;
    s.layoutShow = s.show;
    s.layoutContinent = s.continent;
    s.layoutSettlement = s.settlement;
    s.layoutGrouped = s.grouped;
}

void load(RelationsState& s) {
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.generation == WorldViewGeneration()) return;
    s.generation = WorldViewGeneration();
    s.notes.clear();
    s.kindOf.clear();
    s.continentOf.clear();
    s.visited.clear();
    s.continents = dnd::landmassNames(index);
    // Parties' continents also come from the world timeline (#483); read once, when a party shows up.
    std::optional<dnd::WorldTimeline> timeline;
    const auto worldTimeline = [&]() -> const dnd::WorldTimeline* {
        if (!timeline) {
            const std::string path = WorldTimelinePath();
            const auto text = path.empty() ? std::nullopt : index.text(path);
            timeline = dnd::parseTimeline(text ? *text : "", WorldCalendar());
        }
        return &*timeline;
    };
    s.settlements = dnd::vaultSettlements(index);
    s.settlements.erase(std::remove_if(s.settlements.begin(), s.settlements.end(),
                                       [](const dnd::SettlementInfo& i) { return !InShownWorld(i.path); }),
                        s.settlements.end());
    if (s.settlement > static_cast<int>(s.settlements.size())) s.settlement = 0;
    s.livesThere.clear();
    if (s.settlement > 0)
        for (const auto* n :
             dnd::settlementPeople(index, s.settlements[static_cast<std::size_t>(s.settlement - 1)].path))
            s.livesThere.insert(n->path);
    s.edges.clear();
    s.types.clear();
    std::map<std::string, int> node; // path -> node
    auto nodeFor = [&](const dnd::VaultNote* n) {
        const auto it = node.find(n->path);
        if (it != node.end()) return it->second;
        node[n->path] = static_cast<int>(s.notes.size());
        s.notes.push_back(n);
        s.kindOf.push_back(nodeKindOf(*n));
        s.continentOf.push_back(dnd::continentOf(index, *n, s.continents));
        s.visited.emplace_back();
        if (s.kindOf.back() == 3 && !s.continents.empty()) {
            auto been = dnd::partyContinents(index, *n, s.continents, worldTimeline());
            if (!been.latest.empty()) s.continentOf.back() = been.latest;
            s.visited.back() = std::move(been.all);
        }
        return static_cast<int>(s.notes.size()) - 1;
    };
    // NPCs and factions have their own Relationships sections (#396).
    std::vector<const dnd::VaultNote*> npcs;
    for (const auto& n : index.notes())
        if (nodeKindOf(n) > 0 && InShownWorld(n.path)) npcs.push_back(&n), nodeFor(&n);
    std::set<std::pair<int, int>> typedPairs, untypedPairs;
    std::set<std::string> types;
    for (const dnd::VaultNote* n : npcs) {
        const int a = nodeFor(n);
        if (const auto text = index.text(n->path))
            for (const auto& r : dnd::parseRelations(*text)) {
                const dnd::VaultNote* target = index.resolve(r.target, n->path);
                if (!target || target == n) continue;
                const int b = nodeFor(target);
                s.edges.push_back({a, b, r.type, r, dnd::relationKind(r.type)});
                typedPairs.insert({std::min(a, b), std::max(a, b)});
                types.insert(r.type);
            }
    }
    for (const dnd::VaultNote* n : npcs) {
        const int a = node[n->path];
        for (const auto& link : n->links) {
            const dnd::VaultNote* target = index.resolve(link.target, n->path);
            if (!target || target == n || nodeKindOf(*target) == 0) continue;
            const int b = node[target->path];
            const std::pair<int, int> key{std::min(a, b), std::max(a, b)};
            if (typedPairs.count(key) || !untypedPairs.insert(key).second) continue;
            s.edges.push_back({a, b, "", {}, dnd::RelationKind::Other});
        }
    }
    s.types.assign(types.begin(), types.end());
    s.focus = -1;
    s.continent = std::clamp(s.continent, 0, static_cast<int>(s.continents.size()));
    relayout(s);
}

// The colour of a kind (#395): ally green, rival red, family blue, romance pink, work gold, other grey.
ImVec4 kindColor(dnd::RelationKind kind) {
    const Palette& p = palette();
    switch (kind) {
    case dnd::RelationKind::Ally: return p.success;
    case dnd::RelationKind::Rival: return p.danger;
    case dnd::RelationKind::Family: return p.info;
    case dnd::RelationKind::Romance: return ImVec4(0.92f, 0.47f, 0.72f, 1.0f);
    case dnd::RelationKind::Work: return p.accent;
    case dnd::RelationKind::Other: break;
    }
    return ImVec4(p.text.x * 0.75f, p.text.y * 0.75f, p.text.z * 0.75f, 1.0f);
}
// Each kind's icon, so a link never says its kind by color alone (#409): on the line and in the legend.
const char* kindIcon(dnd::RelationKind kind) {
    switch (kind) {
    case dnd::RelationKind::Ally: return ICON_FA_HANDSHAKE;
    case dnd::RelationKind::Rival: return ICON_FA_BOLT;
    case dnd::RelationKind::Family: return ICON_FA_HOUSE;
    case dnd::RelationKind::Romance: return ICON_FA_HEART;
    case dnd::RelationKind::Work: return ICON_FA_BRIEFCASE;
    case dnd::RelationKind::Other: break;
    }
    return "";
}
const ImVec4 kFactionColor(0.64f, 0.52f, 0.92f, 1.0f);
const ImVec4 kPartyColor(0.27f, 0.76f, 0.70f, 1.0f); // the players' own parties (#443)
// A faction's node: a banner (pennant) the size of an NPC's circle, notched at the bottom.
void drawBanner(ImDrawList* dl, ImVec2 c, float r, ImU32 color, bool star = false) {
    const float w = r * 1.05f, top = c.y - r * 1.15f, bottom = c.y + r * 1.15f, notch = c.y + r * 0.45f;
    dl->AddRectFilled(ImVec2(c.x - w, top), ImVec2(c.x + w, notch), color, r * 0.2f, ImDrawFlags_RoundCornersTop);
    dl->AddTriangleFilled(ImVec2(c.x - w, notch - 0.5f), ImVec2(c.x, notch - 0.5f), ImVec2(c.x - w, bottom), color);
    dl->AddTriangleFilled(ImVec2(c.x, notch - 0.5f), ImVec2(c.x + w, notch - 0.5f), ImVec2(c.x + w, bottom), color);
    if (star) { // a player party: a star on the banner, so it isn't told apart by color alone (#409)
        const float size = r * 1.3f;
        const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, ICON_FA_STAR);
        dl->AddText(ImGui::GetFont(), size, ImVec2(c.x - ts.x * 0.5f, (top + notch) * 0.5f - ts.y * 0.5f),
                    ImGui::GetColorU32(ImVec4(0.08f, 0.09f, 0.1f, ((color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f)),
                    ICON_FA_STAR);
    }
}
ImU32 edgeColor(const Edge& e, float alpha) {
    const Palette& p = palette();
    if (e.type.empty()) return ImGui::GetColorU32(ImVec4(p.textMuted.x, p.textMuted.y, p.textMuted.z, 0.45f * alpha));
    const ImVec4 c = kindColor(e.kind);
    return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, alpha * (e.rel.broken ? 0.45f : 1.0f)));
}
// One tie: dashed when secret, faint with an x in the middle when broken, an arrowhead at the target when one-way,
// thicker when strong. `stop` keeps the arrow off the target's circle.
void drawTie(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 color, float thickness, bool dashed, bool broken, bool arrow,
             float stop) {
    const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0f) return;
    const ImVec2 u(dx / len, dy / len);
    const float em = ImGui::GetFontSize();
    ImVec2 end = b;
    if (arrow) end = ImVec2(b.x - u.x * (stop + 1), b.y - u.y * (stop + 1));
    const float total = arrow ? std::max(0.0f, len - stop - 1) : len;
    if (dashed) {
        const float dash = em * 0.55f, gap = em * 0.35f;
        for (float t = 0; t < total; t += dash + gap) {
            const float t2 = std::min(total, t + dash);
            dl->AddLine(ImVec2(a.x + u.x * t, a.y + u.y * t), ImVec2(a.x + u.x * t2, a.y + u.y * t2), color, thickness);
        }
    } else {
        dl->AddLine(a, end, color, thickness);
    }
    if (arrow) {
        const float h = em * 0.55f + thickness, w = em * 0.3f + thickness * 0.5f;
        const ImVec2 base(end.x - u.x * h, end.y - u.y * h);
        dl->AddTriangleFilled(end, ImVec2(base.x - u.y * w, base.y + u.x * w),
                              ImVec2(base.x + u.y * w, base.y - u.x * w), color);
    }
    if (broken) {
        const ImVec2 m((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
        const float r = em * 0.28f;
        dl->AddLine(ImVec2(m.x - r, m.y - r), ImVec2(m.x + r, m.y + r), color, 2.0f);
        dl->AddLine(ImVec2(m.x - r, m.y + r), ImVec2(m.x + r, m.y - r), color, 2.0f);
    }
}
float tieThickness(const Edge& e, bool on) {
    if (e.type.empty()) return 1.0f;
    const float base = e.rel.strength < 0 ? 1.2f : e.rel.strength > 0 ? 3.8f : 2.2f;
    return on ? base + 1.0f : base;
}
// "Lover (secret, one-way)": the type with its details, for labels and tooltips.
std::string tieLabel(const Edge& e) {
    std::string d;
    const auto add = [&d](const std::string& w) { d += (d.empty() ? "" : ", ") + w; };
    if (e.rel.secret) add("secret");
    if (e.rel.broken) add("broken");
    if (e.rel.oneWay) add("one-way");
    if (e.rel.strength < 0) add("weak");
    if (e.rel.strength > 0) add("strong");
    for (const auto& x : e.rel.extras) add(x);
    return d.empty() ? e.type : e.type + " (" + d + ")";
}
// The legend (#395): the kinds in the graph, then a small sample of each line style.
void drawLegend(const RelationsState& s) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    bool kinds[6] = {};
    bool secret = false, broken = false, oneWay = false, strength = false;
    for (const auto& e : s.edges) {
        if (e.type.empty()) continue;
        kinds[static_cast<int>(e.kind)] = true;
        secret |= e.rel.secret;
        broken |= e.rel.broken;
        oneWay |= e.rel.oneWay;
        strength |= e.rel.strength != 0;
    }
    bool first = true;
    const auto next = [&first](float width) {
        if (!first) ui::FlowSameLine(width);
        first = false;
    };
    for (int k = 0; k < 6; ++k) {
        if (!kinds[k]) continue;
        const auto kind = static_cast<dnd::RelationKind>(k);
        const std::string name =
            std::string(kindIcon(kind)) + (*kindIcon(kind) ? " " : "") + dnd::relationKindName(kind);
        next(ImGui::CalcTextSize(name.c_str()).x + em * 1.2f);
        ui::Chip(name.c_str(), kindColor(kind));
    }
    const auto sample = [&](const char* label, bool dashed, bool brk, bool arrow, float thick, float thick2) {
        const float w = em * 2.2f, width = w + em * 0.4f + ImGui::CalcTextSize(label).x;
        next(width);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float y = at.y + ImGui::GetFrameHeight() * 0.5f;
        const ImU32 c = ImGui::GetColorU32(ImVec4(p.text.x, p.text.y, p.text.z, brk ? 0.45f : 0.85f));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (thick2 > 0) {
            dl->AddLine(ImVec2(at.x, y - em * 0.2f), ImVec2(at.x + w, y - em * 0.2f), c, thick);
            dl->AddLine(ImVec2(at.x, y + em * 0.2f), ImVec2(at.x + w, y + em * 0.2f), c, thick2);
        } else {
            drawTie(dl, ImVec2(at.x, y), ImVec2(at.x + w, y), c, thick, dashed, brk, arrow, 0);
        }
        ImGui::Dummy(ImVec2(w + em * 0.4f, ImGui::GetFrameHeight()));
        ImGui::SameLine(0, 0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "%s", label);
    };
    if (secret) sample("secret", true, false, false, 2.2f, 0);
    if (broken) sample("broken", false, true, false, 2.2f, 0);
    if (oneWay) sample("one-way", false, false, true, 2.2f, 0);
    if (strength) sample("weak / strong", false, false, false, 1.2f, 3.8f);
    // The node shapes, when the graph has factions (#396).
    const bool parties = std::find(s.kindOf.begin(), s.kindOf.end(), 3) != s.kindOf.end();
    if (parties || std::find(s.kindOf.begin(), s.kindOf.end(), 2) != s.kindOf.end())
        for (int k = 1; k <= (parties ? 3 : 2); ++k) {
            const char* label = k == 1 ? "NPC" : k == 2 ? "Faction" : "Player party";
            next(em * 1.4f + ImGui::CalcTextSize(label).x);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const ImVec2 c(at.x + em * 0.45f, at.y + ImGui::GetFrameHeight() * 0.5f);
            if (k == 1)
                ImGui::GetWindowDrawList()->AddCircleFilled(c, em * 0.4f, ImGui::GetColorU32(p.accent));
            else
                drawBanner(ImGui::GetWindowDrawList(), c, em * 0.4f,
                           ImGui::GetColorU32(k == 3 ? kPartyColor : kFactionColor), k == 3);
            ImGui::Dummy(ImVec2(em * 1.25f, ImGui::GetFrameHeight()));
            ImGui::SameLine(0, 0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(p.textMuted, "%s", label);
            if (k >= 2) ui::Tooltip("Tag a group's note #party to show it as a player party");
        }
}
// Writes a note after an edit of its Relationships section; the graph reloads when the vault sees the change.
void writeNote(const std::string& path, const std::string& text) {
    std::string error;
    if (!dnd::writeFileAtomic(vaultStore().index().absolutePath(path), text, &error)) {
        Toast("Couldn't save " + path + (error.empty() ? "" : ": " + error), ToastKind::Error);
        return;
    }
    vaultStore().refreshSoon();
}

// The side panel (#397): the note's own relationships with edit and remove, a form to add or change one, and who
// mentions it. Edits rewrite the note's Relationships section where the note lives (world notes stay in the world).
void drawPanel(ToolContext& ctx, RelationsState& s, int node) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    const dnd::VaultNote* note = s.notes[static_cast<std::size_t>(node)];
    const int kind = s.kindOf[static_cast<std::size_t>(node)];
    ui::FitTextColored(p.text, note->title);
    ImGui::TextColored(p.textMuted, "%s",
                       kind == 1   ? "NPC"
                       : kind == 2 ? "Faction"
                       : kind == 3 ? "Player party"
                                   : "Note");
    if (const auto& been = s.visited[static_cast<std::size_t>(node)]; !been.empty()) {
        std::string list;
        for (const auto& c : been) list += (list.empty() ? "" : ", ") + c;
        ui::Tooltip(("Has been to " + list +
                     "\n(its note's continents property, and the places its timeline entries "
                     "link to)")
                        .c_str());
    }
    ImGui::SameLine();
    ui::BeginRightAligned("panel_buttons");
    if (ui::SmallIconButton(ICON_FA_UP_RIGHT_FROM_SQUARE, "##open")) OpenNoteInBrowser(ctx, note->path);
    ui::Tooltip("Open the note");
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_XMARK, "##close")) {
        s.selected.clear();
        s.editing = false;
    }
    ui::Tooltip("Close");
    ui::EndRightAligned();
    ImGui::Separator();

    const auto text = vaultStore().index().text(note->path);
    const std::vector<dnd::Relation> own = text ? dnd::parseRelations(*text) : std::vector<dnd::Relation>{};
    if (kind > 0) {
        ImGui::TextColored(p.textMuted, "RELATIONSHIPS");
        int removeAt = -1;
        for (std::size_t i = 0; i < own.size(); ++i) {
            const auto& r = own[i];
            ImGui::PushID(static_cast<int>(i));
            const float measured = ui::RightAlignedWidth("row"); // the buttons drawn last frame (#312)
            const float buttons =
                (measured > 0 ? measured : ImGui::GetFrameHeight() * 2) + ImGui::GetStyle().ItemSpacing.x;
            ImGui::BeginGroup();
            const ImVec4 c = kindColor(dnd::relationKind(r.type));
            ui::FitTextColored(c, r.type + ": " + r.target, ImGui::GetContentRegionAvail().x - buttons);
            Edge e;
            e.type = r.type;
            e.rel = r;
            const std::string label = tieLabel(e);
            if (label != r.type)
                ui::FitTextColored(p.textMuted, label.substr(r.type.size() + 1),
                                   ImGui::GetContentRegionAvail().x - buttons);
            ImGui::EndGroup();
            ImGui::SameLine();
            ui::BeginRightAligned("row");
            if (ui::SmallIconButton(ICON_FA_PEN, "##edit")) {
                s.editing = true;
                s.editLine = r.line;
                s.editTarget = r.target;
                s.draft = r;
                s.draftExtras.clear();
                for (const auto& x : r.extras) s.draftExtras += (s.draftExtras.empty() ? "" : ", ") + x;
                s.targetPick = -1;
            }
            ui::Tooltip("Change");
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_TRASH, "##rm")) removeAt = static_cast<int>(i);
            ui::Tooltip("Remove from the note");
            ui::EndRightAligned();
            ImGui::PopID();
        }
        if (own.empty()) ui::WrapText(p.textMuted, "None yet.");
        if (removeAt >= 0 && text) {
            UndoableDelete undo("Removed " + own[static_cast<std::size_t>(removeAt)].type + ": " +
                                own[static_cast<std::size_t>(removeAt)].target); // #455
            writeNote(note->path, dnd::removeRelation(*text, own[static_cast<std::size_t>(removeAt)].line,
                                                      own[static_cast<std::size_t>(removeAt)].target));
            s.editing = false;
        }
        if (!s.editing && ui::Button(ICON_FA_PLUS "  Add a relationship")) {
            s.editing = true;
            s.editLine = -1;
            s.editTarget.clear();
            s.draft = {};
            s.draftExtras.clear();
            s.targetPick = -1;
        }
        if (s.editing) {
            ImGui::Spacing();
            ImGui::TextColored(p.textMuted, "%s", s.editLine < 0 ? "NEW RELATIONSHIP" : "CHANGE RELATIONSHIP");
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##type", "Type: Rival, Lover, Serves...", &s.draft.type);
            // The other end: any NPC or faction, or a name typed in.
            std::vector<std::string> names;
            for (std::size_t i = 0; i < s.notes.size(); ++i)
                if (s.kindOf[i] > 0 && static_cast<int>(i) != node) names.push_back(s.notes[i]->title);
            std::sort(names.begin(), names.end());
            names.erase(std::unique(names.begin(), names.end()), names.end());
            const auto at = std::find(names.begin(), names.end(), s.draft.target);
            s.targetPick = at == names.end() ? -1 : static_cast<int>(at - names.begin());
            if (ui::SearchCombo("##target", names, &s.targetPick, s.draft.target.empty() ? "Who..." : nullptr,
                                -FLT_MIN) &&
                s.targetPick >= 0)
                s.draft.target = names[static_cast<std::size_t>(s.targetPick)];
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##target_text", "...or type a note's name", &s.draft.target);
            ImGui::Checkbox("Secret", &s.draft.secret);
            ui::FlowSameLine(ImGui::CalcTextSize("Broken").x + ImGui::GetFrameHeight() + em);
            ImGui::Checkbox("Broken", &s.draft.broken);
            ui::FlowSameLine(ImGui::CalcTextSize("One-way").x + ImGui::GetFrameHeight() + em);
            ImGui::Checkbox("One-way", &s.draft.oneWay);
            ui::Tooltip("Only this side of the tie; draws an arrow");
            static const char* const kStrength[] = {"Weak", "Normal", "Strong"};
            int strength = s.draft.strength + 1;
            if (ui::SegmentedControl("##strength", kStrength, 3, &strength, ImGui::GetContentRegionAvail().x))
                s.draft.strength = strength - 1;
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##extras", "Other notes in the brackets (optional)", &s.draftExtras);
            const bool ok = !dnd::trim(s.draft.type).empty() && !dnd::trim(s.draft.target).empty() &&
                            s.draft.type.find_first_of(":[]") == std::string::npos &&
                            s.draft.target.find_first_of("[]|") == std::string::npos;
            ImGui::BeginDisabled(!ok || !text);
            if (ui::PrimaryButton(s.editLine < 0 ? "Add" : "Save")) {
                dnd::Relation r = s.draft;
                r.type = dnd::trim(r.type);
                r.target = dnd::trim(r.target);
                r.extras.clear();
                for (std::size_t a = 0; a <= s.draftExtras.size();) {
                    const std::size_t b = std::min(s.draftExtras.find(',', a), s.draftExtras.size());
                    const std::string w = dnd::trim(s.draftExtras.substr(a, b - a));
                    if (!w.empty() && w.find_first_of("()") == std::string::npos) r.extras.push_back(w);
                    a = b + 1;
                }
                writeNote(note->path, s.editLine < 0 ? dnd::addRelation(*text, r)
                                                     : dnd::replaceRelation(*text, s.editLine, s.editTarget, r));
                s.editing = false;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ui::Button("Cancel")) s.editing = false;
        }
    } else {
        ui::WrapText(p.textMuted, "Not an NPC or faction note, so it has no relationships of its own. Tag it #npc or "
                                  "#faction to give it some.");
    }
    // Who mentions it: click to go there.
    std::vector<std::pair<int, std::string>> incoming;
    for (const auto& e : s.edges)
        if (!e.type.empty() && e.b == node) incoming.emplace_back(e.a, tieLabel(e));
    if (!incoming.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(p.textMuted, "MENTIONED BY");
        for (std::size_t i = 0; i < incoming.size(); ++i) {
            ImGui::PushID(1000 + static_cast<int>(i));
            const auto& [from, label] = incoming[i];
            if (ui::FitSelectable(s.notes[static_cast<std::size_t>(from)]->title + " (" + label + ")")) {
                s.selected = s.notes[static_cast<std::size_t>(from)]->path;
                s.editing = false;
            }
            ImGui::PopID();
        }
    }
}

} // namespace

namespace {
std::string& pendingSelect() {
    static std::string title;
    return title;
}
} // namespace

void SelectRelationsNote(const std::string& title) { pendingSelect() = title; }

void DrawRelationsPage(ToolContext& ctx) {
    RelationsState& s = state();
    const Palette& p = palette();
    if (!vaultStore().ready()) {
        ui::EmptyState(ICON_FA_DIAGRAM_PROJECT, "Connect your vault to see how your NPCs are related.");
        return;
    }
    load(s);
    // Toolbar.
    if (ui::SearchBox("##npc_search", s.query, "Find an NPC or faction...", ImGui::GetFontSize() * 16)) {
        s.focus = -1;
        if (!dnd::trim(s.query).empty())
            for (std::size_t i = 0; i < s.notes.size(); ++i)
                if (s.pos[i].first >= 0 && dnd::containsIgnoreCase(s.notes[i]->title, dnd::trim(s.query))) {
                    s.focus = static_cast<int>(i);
                    break;
                }
    }
    ui::FlowSameLine(ui::CheckboxWidth("Plain links"));
    ImGui::Checkbox("Plain links", &s.showUntyped);
    ui::Tooltip("Also connect NPC notes that simply link to each other");
    ui::FlowSameLine(ui::CheckboxWidth("Notes without links"));
    ImGui::Checkbox("Notes without links", &s.showLonely);
    ui::Tooltip("Also show NPCs and factions with no relationships yet");
    DrawAllWorldsSwitch();
    // NPCs, factions or both (#396), when there are factions.
    if (std::find_if(s.kindOf.begin(), s.kindOf.end(), [](int k) { return k >= 2; }) != s.kindOf.end()) {
        static const char* const kShow[] = {"Both", "NPCs", "Factions"};
        ui::FlowSameLine(ui::SegmentedControlWidth(kShow, 3));
        ui::SegmentedControl("##show", kShow, 3, &s.show);
    } else {
        s.show = 0;
    }
    // Factions per continent (#443): a filter, and one cluster per continent.
    if (!s.continents.empty()) {
        std::vector<std::string> names = {"Every continent"};
        names.insert(names.end(), s.continents.begin(), s.continents.end());
        const float width = ImGui::GetFontSize() * 11;
        ui::FlowSameLine(width);
        ui::SearchCombo("##continent", names, &s.continent, nullptr, width);
        ui::Tooltip(
            "Only this continent's factions and NPCs, the parties that have been there, and the NPCs and parties "
            "tied to its factions");
        ui::FlowSameLine(ui::CheckboxWidth("Group by continent"));
        ImGui::Checkbox("Group by continent", &s.grouped);
        ui::Tooltip("Lay the graph out in one labelled area per continent");
    }
    if (!s.settlements.empty()) {
        std::vector<std::string> names = {"Every settlement"};
        for (const auto& st : s.settlements) names.push_back(st.title);
        const float width = ImGui::GetFontSize() * 11;
        ui::FlowSameLine(width);
        if (ui::SearchCombo("##settlement", names, &s.settlement, nullptr, width)) {
            s.livesThere.clear();
            if (s.settlement > 0)
                for (const auto* n : dnd::settlementPeople(
                         vaultStore().index(), s.settlements[static_cast<std::size_t>(s.settlement - 1)].path))
                    s.livesThere.insert(n->path);
        }
        ui::Tooltip("Only the NPCs who live there (their location links it), and the notes tied to them");
    }
    if (s.layoutFor[0] != s.showUntyped || s.layoutFor[1] != s.showLonely || s.layoutShow != s.show ||
        s.layoutContinent != s.continent || s.layoutGrouped != s.grouped || s.layoutSettlement != s.settlement)
        relayout(s);
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_EXPAND "  Fit"));
    if (ui::Button(ICON_FA_EXPAND "  Fit")) {
        s.pan = {0, 0};
        s.zoom = 1.0f;
    }
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_CIRCLE_QUESTION).x);
    ui::HelpMarker("Add typed relationships to NPC notes under a \"Relationships\" heading, one per line, with "
                   "details in brackets if you like:\n- Rival: [[Medire Thorne]]\n- Lover: [[Ophelia]] (secret)\n"
                   "- Owes money to: [[Godfrey]] (one-way, weak)\n- Former friend: [[Bram]] (broken, strong)\n\n"
                   "The colour comes from the type's words (ally, rival, family, romance, work). Drag to pan, "
                   "scroll to zoom, click an NPC to open its note.");
    drawLegend(s);
    if (s.edges.empty()) {
        if (std::find_if(s.kindOf.begin(), s.kindOf.end(), [](int k) { return k > 0; }) == s.kindOf.end()) {
            ui::EmptyState(ICON_FA_DIAGRAM_PROJECT,
                           "No NPCs or factions yet. Tag notes #npc or #faction (or keep them in an NPCs or Factions "
                           "folder), then add their relationships here.");
            return;
        }
        ui::WrapText(p.textMuted, "No relationships yet. Click an NPC or faction to add one.");
        if (!s.showLonely) {
            s.showLonely = true;
            relayout(s);
        }
    }

    // Canvas.
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    if (!pendingSelect().empty()) { // --show relations:<title>
        for (const auto* n : s.notes)
            if (n->title == pendingSelect()) s.selected = n->path;
        pendingSelect().clear();
    }
    // The side panel takes the right of the canvas while a note is selected (#397).
    int selectedNode = -1;
    for (std::size_t i = 0; i < s.notes.size(); ++i)
        if (s.notes[i]->path == s.selected) selectedNode = static_cast<int>(i);
    if (selectedNode < 0) s.selected.clear(), s.editing = false;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float panelWidth = selectedNode >= 0 ? std::min(ImGui::GetFontSize() * 20, avail * 0.45f) : 0.0f;
    const float gap = panelWidth > 0 ? ImGui::GetStyle().ItemSpacing.x : 0.0f;
    const ImVec2 size = ImVec2(avail - panelWidth - gap, std::max(ImGui::GetContentRegionAvail().y, 200.0f));
    ImGui::InvisibleButton("##canvas", size, ImGuiButtonFlags_MouseButtonLeft);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), ImGui::GetColorU32(p.surfaceRaised), 6.0f);
    dl->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
    const float margin = ImGui::GetFontSize() * 3;
    // Grouped by continent, the layout fills the canvas's shape (#443); otherwise a square.
    s.aspect = std::max(1.0f, size.x - margin * 2) / std::max(1.0f, size.y - margin * 2);
    // Not while a window edge is being dragged: once, when it's let go (#463).
    if (s.grouped && std::abs(std::clamp(s.aspect, 0.5f, 4.0f) - s.layoutAspect) > 0.1f &&
        !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        relayout(s);
    const float scale = std::min((size.x - margin * 2) / s.layoutAspect, size.y - margin * 2);
    const ImVec2 centre(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f);
    auto toScreen = [&](const std::pair<float, float>& q) {
        return ImVec2(centre.x + ((q.first - s.layoutAspect * 0.5f) * scale * s.zoom) + s.pan.x,
                      centre.y + ((q.second - 0.5f) * scale * s.zoom) + s.pan.y);
    };
    if (hovered && ImGui::GetIO().MouseWheel != 0) {
        const float old = s.zoom;
        s.zoom = std::clamp(s.zoom * std::pow(1.15f, ImGui::GetIO().MouseWheel), 0.3f, 6.0f);
        const ImVec2 m = ImGui::GetIO().MousePos;
        // Keep the point under the mouse still.
        s.pan.x = (s.pan.x - (m.x - centre.x)) * (s.zoom / old) + (m.x - centre.x);
        s.pan.y = (s.pan.y - (m.y - centre.y)) * (s.zoom / old) + (m.y - centre.y);
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        s.pan.x += ImGui::GetIO().MouseDelta.x;
        s.pan.y += ImGui::GetIO().MouseDelta.y;
    }
    const float radius = ImGui::GetFontSize() * 0.45f;
    int hover = -1;
    if (hovered)
        for (std::size_t i = 0; i < s.notes.size(); ++i) {
            if (s.pos[i].first < 0) continue;
            const ImVec2 c = toScreen(s.pos[i]);
            const ImVec2 m = ImGui::GetIO().MousePos;
            if ((c.x - m.x) * (c.x - m.x) + (c.y - m.y) * (c.y - m.y) <= radius * radius * 2.5f)
                hover = static_cast<int>(i);
        }
    const int lit = hover >= 0 ? hover : selectedNode >= 0 ? selectedNode : s.focus;
    std::set<int> neighbours;
    if (lit >= 0)
        for (const auto& e : s.edges)
            if (edgeShown(s, e) && (e.a == lit || e.b == lit)) neighbours.insert(e.a == lit ? e.b : e.a);
    auto dimmed = [&](int i) { return lit >= 0 && i != lit && !neighbours.count(i); };

    // The continents' areas, when grouped (#443).
    for (std::size_t c = 0; c < s.boxes.size() && c < s.boxNames.size(); ++c) {
        const ImVec2 a = toScreen({s.boxes[c].x0, s.boxes[c].y0}), b = toScreen({s.boxes[c].x1, s.boxes[c].y1});
        dl->AddRectFilled(a, b, ImGui::GetColorU32(ui::WithAlpha(p.surface, 0.55f)), ImGui::GetFontSize() * 0.5f);
        dl->AddRect(a, b, ImGui::GetColorU32(ui::WithAlpha(p.border, 0.8f)), ImGui::GetFontSize() * 0.5f);
        ui::DrawFittedText(dl, ImVec2(a.x + ImGui::GetFontSize() * 0.5f, a.y + ImGui::GetFontSize() * 0.3f),
                           b.x - ImGui::GetFontSize() * 0.5f, ImGui::GetColorU32(p.textMuted), s.boxNames[c].c_str());
    }
    // Edges, then labels of the lit node's edges.
    for (const auto& e : s.edges) {
        if (!edgeShown(s, e)) continue;
        const bool on = lit >= 0 && (e.a == lit || e.b == lit);
        const float alpha = lit >= 0 && !on ? 0.15f : 1.0f;
        drawTie(dl, toScreen(s.pos[static_cast<std::size_t>(e.a)]), toScreen(s.pos[static_cast<std::size_t>(e.b)]),
                edgeColor(e, alpha), tieThickness(e, on), e.rel.secret, e.rel.broken, e.rel.oneWay,
                e.b == lit ? radius * 1.35f : radius);
        // The kind's icon in a small disc at the middle, when the line is long enough to hold it (#409).
        const char* icon = kindIcon(e.kind);
        const ImVec2 a = toScreen(s.pos[static_cast<std::size_t>(e.a)]),
                     b = toScreen(s.pos[static_cast<std::size_t>(e.b)]);
        const float length = std::hypot(b.x - a.x, b.y - a.y);
        if (*icon && !on && length > radius * 4) {
            const ImVec2 mid((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            const float r = ImGui::GetFontSize() * 0.55f;
            dl->AddCircleFilled(mid, r, ImGui::GetColorU32(ImVec4(p.surface.x, p.surface.y, p.surface.z, alpha)));
            const float size = ImGui::GetFontSize() * 0.7f;
            const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, icon);
            dl->AddText(ImGui::GetFont(), size, ImVec2(mid.x - ts.x * 0.5f, mid.y - ts.y * 0.5f), edgeColor(e, alpha),
                        icon);
        }
    }
    // Nodes.
    for (std::size_t i = 0; i < s.notes.size(); ++i) {
        if (s.pos[i].first < 0) continue;
        const int id = static_cast<int>(i);
        const ImVec2 c = toScreen(s.pos[i]);
        const float alpha = dimmed(id) ? 0.25f : 1.0f;
        const int kind = s.kindOf[i];
        const ImVec4 fill = kind == 1 ? p.accent : kind == 2 ? kFactionColor : kind == 3 ? kPartyColor : p.info;
        const float r = id == lit ? radius * 1.35f : radius;
        if (kind >= 2) // a faction: a banner, notched at the bottom (#396); a player party's has a star (#443)
            drawBanner(dl, c, r, ImGui::GetColorU32(ImVec4(fill.x, fill.y, fill.z, alpha)), kind == 3);
        else
            dl->AddCircleFilled(c, r, ImGui::GetColorU32(ImVec4(fill.x, fill.y, fill.z, alpha)));
        const char* name = s.notes[i]->title.c_str();
        const ImVec2 ts = ImGui::CalcTextSize(name);
        dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y + radius + 2),
                    ImGui::GetColorU32(ImVec4(p.text.x, p.text.y, p.text.z, alpha)), name);
    }
    if (lit >= 0)
        for (const auto& e : s.edges) {
            if (e.type.empty() || (e.a != lit && e.b != lit)) continue;
            const ImVec2 a = toScreen(s.pos[static_cast<std::size_t>(e.a)]),
                         b = toScreen(s.pos[static_cast<std::size_t>(e.b)]);
            const ImVec2 mid((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            const std::string label = std::string(kindIcon(e.kind)) + (*kindIcon(e.kind) ? " " : "") + tieLabel(e);
            const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
            dl->AddRectFilled(ImVec2(mid.x - ts.x * 0.5f - 4, mid.y - ts.y * 0.5f - 1),
                              ImVec2(mid.x + ts.x * 0.5f + 4, mid.y + ts.y * 0.5f + 1), ImGui::GetColorU32(p.surface),
                              4.0f);
            dl->AddText(ImVec2(mid.x - ts.x * 0.5f, mid.y - ts.y * 0.5f), ImGui::GetColorU32(kindColor(e.kind)),
                        label.c_str());
        }
    dl->PopClipRect();
    if (hover >= 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        std::string tip = s.notes[static_cast<std::size_t>(hover)]->title;
        for (const auto& e : s.edges)
            if (!e.type.empty() && e.a == hover)
                tip += "\n" + tieLabel(e) + ": " + s.notes[static_cast<std::size_t>(e.b)]->title;
            else if (!e.type.empty() && e.b == hover)
                tip += "\n" + s.notes[static_cast<std::size_t>(e.a)]->title + " -> " + tieLabel(e);
        tip += "\n\nClick to see and edit the relationships";
        ui::ShowTooltip(tip.c_str());
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x == 0 &&
            ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).y == 0) {
            s.selected = s.notes[static_cast<std::size_t>(hover)]->path;
            s.editing = false;
        }
    } else if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
               ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x == 0 &&
               ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).y == 0) {
        s.selected.clear(); // a click on empty canvas closes the panel
        s.editing = false;
    }
    if (selectedNode >= 0 && panelWidth > 0) {
        ImGui::SameLine(0, gap);
        ImGui::BeginChild("##relations_panel", ImVec2(panelWidth, size.y), ImGuiChildFlags_Borders);
        drawPanel(ctx, s, selectedNode);
        ImGui::EndChild();
    }
}

} // namespace MyApp

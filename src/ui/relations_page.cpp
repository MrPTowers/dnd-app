// NPC graph: who knows, hates or owes whom. Typed edges come from "Rival: [[Name]]" lines under a
// Relationships heading in NPC notes; other links between NPC notes are untyped edges.

#include "core/relations.h"
#include "core/session_prep.h" // noteCategory
#include "core/text.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct Edge {
    int a = 0, b = 0;
    std::string type; // "" = untyped link
};

struct RelationsState {
    int generation = -1;
    std::vector<const dnd::VaultNote*> notes; // node -> note
    std::vector<bool> isNpc;
    std::vector<Edge> edges;
    std::vector<std::string> types; // distinct relation types
    std::vector<std::pair<float, float>> pos;
    bool showUntyped = true, showLonely = false;
    std::string query;
    int focus = -1;
    ImVec2 pan{0, 0};
    float zoom = 1.0f;
    bool layoutFor[2] = {true, false}; // the showUntyped / showLonely the layout was made for
};

RelationsState& state() {
    static RelationsState s;
    return s;
}

void relayout(RelationsState& s) {
    // Lay out only the visible nodes, using the visible edges.
    std::vector<int> index(s.notes.size(), -1);
    std::vector<int> degree(s.notes.size(), 0);
    for (const auto& e : s.edges)
        if (s.showUntyped || !e.type.empty())
            ++degree[static_cast<std::size_t>(e.a)], ++degree[static_cast<std::size_t>(e.b)];
    int count = 0;
    for (std::size_t i = 0; i < s.notes.size(); ++i)
        if (degree[i] > 0 || (s.showLonely && s.isNpc[i])) index[i] = count++;
    std::vector<dnd::GraphEdge> edges;
    for (const auto& e : s.edges)
        if ((s.showUntyped || !e.type.empty()) && index[static_cast<std::size_t>(e.a)] >= 0)
            edges.push_back({index[static_cast<std::size_t>(e.a)], index[static_cast<std::size_t>(e.b)]});
    const auto laid = dnd::layoutGraph(count, edges);
    s.pos.assign(s.notes.size(), {-1.0f, -1.0f});
    for (std::size_t i = 0; i < s.notes.size(); ++i)
        if (index[i] >= 0) s.pos[i] = laid[static_cast<std::size_t>(index[i])];
    s.layoutFor[0] = s.showUntyped;
    s.layoutFor[1] = s.showLonely;
}

void load(RelationsState& s) {
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.generation == index.generation()) return;
    s.generation = index.generation();
    s.notes.clear();
    s.isNpc.clear();
    s.edges.clear();
    s.types.clear();
    std::map<std::string, int> node; // path -> node
    auto nodeFor = [&](const dnd::VaultNote* n, bool npc) {
        const auto it = node.find(n->path);
        if (it != node.end()) {
            if (npc) s.isNpc[static_cast<std::size_t>(it->second)] = true;
            return it->second;
        }
        node[n->path] = static_cast<int>(s.notes.size());
        s.notes.push_back(n);
        s.isNpc.push_back(npc);
        return static_cast<int>(s.notes.size()) - 1;
    };
    std::vector<const dnd::VaultNote*> npcs;
    for (const auto& n : index.notes())
        if (dnd::noteCategory(n.folder, n.tags) == "NPC") npcs.push_back(&n), nodeFor(&n, true);
    std::set<std::pair<int, int>> typedPairs, untypedPairs;
    std::set<std::string> types;
    for (const dnd::VaultNote* n : npcs) {
        const int a = nodeFor(n, true);
        if (const auto text = index.text(n->path))
            for (const auto& r : dnd::parseRelations(*text)) {
                const dnd::VaultNote* target = index.resolve(r.target, n->path);
                if (!target || target == n) continue;
                const int b = nodeFor(target, dnd::noteCategory(target->folder, target->tags) == "NPC");
                s.edges.push_back({a, b, r.type});
                typedPairs.insert({std::min(a, b), std::max(a, b)});
                types.insert(r.type);
            }
    }
    for (const dnd::VaultNote* n : npcs) {
        const int a = node[n->path];
        for (const auto& link : n->links) {
            const dnd::VaultNote* target = index.resolve(link.target, n->path);
            if (!target || target == n || dnd::noteCategory(target->folder, target->tags) != "NPC") continue;
            const int b = node[target->path];
            const std::pair<int, int> key{std::min(a, b), std::max(a, b)};
            if (typedPairs.count(key) || !untypedPairs.insert(key).second) continue;
            s.edges.push_back({a, b, ""});
        }
    }
    s.types.assign(types.begin(), types.end());
    s.focus = -1;
    relayout(s);
}

ImU32 typeColor(const RelationsState& s, const std::string& type, float alpha) {
    const Palette& p = palette();
    if (type.empty()) return ImGui::GetColorU32(ImVec4(p.textMuted.x, p.textMuted.y, p.textMuted.z, 0.45f * alpha));
    const auto it = std::find(s.types.begin(), s.types.end(), type);
    const float hue = std::fmod(static_cast<float>(it - s.types.begin()) * 0.618034f + 0.05f, 1.0f);
    float r, g, b;
    ImGui::ColorConvertHSVtoRGB(hue, 0.55f, 0.9f, r, g, b);
    return ImGui::GetColorU32(ImVec4(r, g, b, alpha));
}

} // namespace

void DrawRelationsPage(ToolContext& ctx) {
    RelationsState& s = state();
    const Palette& p = palette();
    if (!vaultStore().ready()) {
        ui::EmptyState(ICON_FA_DIAGRAM_PROJECT, "Connect your vault to see how your NPCs are related.");
        return;
    }
    load(s);
    // Toolbar.
    if (ui::SearchBox("##npc_search", s.query, "Find an NPC...", ImGui::GetFontSize() * 16)) {
        s.focus = -1;
        if (!dnd::trim(s.query).empty())
            for (std::size_t i = 0; i < s.notes.size(); ++i)
                if (s.pos[i].first >= 0 && dnd::containsIgnoreCase(s.notes[i]->title, dnd::trim(s.query))) {
                    s.focus = static_cast<int>(i);
                    break;
                }
    }
    ImGui::SameLine();
    ImGui::Checkbox("Plain links", &s.showUntyped);
    ui::Tooltip("Also connect NPC notes that simply link to each other");
    ImGui::SameLine();
    ImGui::Checkbox("NPCs without links", &s.showLonely);
    if (s.layoutFor[0] != s.showUntyped || s.layoutFor[1] != s.showLonely) relayout(s);
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_EXPAND "  Fit")) {
        s.pan = {0, 0};
        s.zoom = 1.0f;
    }
    ImGui::SameLine();
    ui::HelpMarker("Add typed relationships to NPC notes under a \"Relationships\" heading, one per line:\n"
                   "- Rival: [[Medire Thorne]]\n- Owes money to: [[Godfrey]]\n\nDrag to pan, scroll to zoom, "
                   "click an NPC to open its note.");
    // Legend.
    for (std::size_t i = 0; i < s.types.size(); ++i) {
        if (i) ImGui::SameLine();
        const ImVec4 c = ImGui::ColorConvertU32ToFloat4(typeColor(s, s.types[i], 1.0f));
        ui::Chip(s.types[i].c_str(), c);
    }
    if (s.edges.empty()) {
        ui::EmptyState(ICON_FA_DIAGRAM_PROJECT,
                       "No relationships yet. Link NPC notes to each other, or add lines like \"Rival: [[Name]]\" "
                       "under a Relationships heading.");
        return;
    }

    // Canvas.
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImVec2(ImGui::GetContentRegionAvail().x, std::max(ImGui::GetContentRegionAvail().y, 200.0f));
    ImGui::InvisibleButton("##canvas", size, ImGuiButtonFlags_MouseButtonLeft);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), ImGui::GetColorU32(p.surfaceRaised), 6.0f);
    dl->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
    const float margin = ImGui::GetFontSize() * 3;
    const float scale = std::min(size.x, size.y) - margin * 2;
    const ImVec2 centre(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f);
    auto toScreen = [&](const std::pair<float, float>& q) {
        return ImVec2(centre.x + ((q.first - 0.5f) * scale * s.zoom) + s.pan.x,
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
    const int lit = hover >= 0 ? hover : s.focus;
    std::set<int> neighbours;
    if (lit >= 0)
        for (const auto& e : s.edges)
            if ((s.showUntyped || !e.type.empty()) && (e.a == lit || e.b == lit))
                neighbours.insert(e.a == lit ? e.b : e.a);
    auto dimmed = [&](int i) { return lit >= 0 && i != lit && !neighbours.count(i); };

    // Edges, then labels of the lit node's edges.
    for (const auto& e : s.edges) {
        if (!s.showUntyped && e.type.empty()) continue;
        const bool on = lit >= 0 && (e.a == lit || e.b == lit);
        const float alpha = lit >= 0 && !on ? 0.15f : 1.0f;
        dl->AddLine(toScreen(s.pos[static_cast<std::size_t>(e.a)]), toScreen(s.pos[static_cast<std::size_t>(e.b)]),
                    typeColor(s, e.type, alpha), e.type.empty() ? 1.0f : (on ? 3.0f : 2.0f));
    }
    // Nodes.
    for (std::size_t i = 0; i < s.notes.size(); ++i) {
        if (s.pos[i].first < 0) continue;
        const int id = static_cast<int>(i);
        const ImVec2 c = toScreen(s.pos[i]);
        const float alpha = dimmed(id) ? 0.25f : 1.0f;
        const ImVec4 fill = s.isNpc[i] ? p.accent : p.info;
        dl->AddCircleFilled(c, id == lit ? radius * 1.35f : radius,
                            ImGui::GetColorU32(ImVec4(fill.x, fill.y, fill.z, alpha)));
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
            const ImVec2 ts = ImGui::CalcTextSize(e.type.c_str());
            dl->AddRectFilled(ImVec2(mid.x - ts.x * 0.5f - 4, mid.y - ts.y * 0.5f - 1),
                              ImVec2(mid.x + ts.x * 0.5f + 4, mid.y + ts.y * 0.5f + 1), ImGui::GetColorU32(p.surface),
                              4.0f);
            dl->AddText(ImVec2(mid.x - ts.x * 0.5f, mid.y - ts.y * 0.5f), typeColor(s, e.type, 1.0f), e.type.c_str());
        }
    dl->PopClipRect();
    if (hover >= 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        std::string tip = s.notes[static_cast<std::size_t>(hover)]->title;
        for (const auto& e : s.edges)
            if (!e.type.empty() && e.a == hover)
                tip += "\n" + e.type + ": " + s.notes[static_cast<std::size_t>(e.b)]->title;
            else if (!e.type.empty() && e.b == hover)
                tip += "\n" + s.notes[static_cast<std::size_t>(e.a)]->title + " -> " + e.type;
        tip += "\n\nClick to open the note";
        ui::ShowTooltip(tip.c_str());
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x == 0 &&
            ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).y == 0)
            OpenNoteInBrowser(ctx, s.notes[static_cast<std::size_t>(hover)]->path);
    }
}

} // namespace MyApp

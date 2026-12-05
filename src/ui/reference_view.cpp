#include "ui/reference_view.h"

#include "core/books.h"
#include "core/dice_roller.h"
#include "core/text.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <map>

namespace MyApp {

namespace {

std::optional<ReferenceLink>& pending() {
    static std::optional<ReferenceLink> link;
    return link;
}

// Highlighted row of each rolled table (by node address), for the last roll.
std::map<const dnd::EntryNode*, int>& rolledRows() {
    static std::map<const dnd::EntryNode*, int> rows;
    return rows;
}

void DrawTable(ToolContext& ctx, const dnd::EntryNode& t, const std::string& who) {
    const Palette& p = palette();
    if (!t.caption.empty()) {
        ImGui::PushFont(fonts().bold ? fonts().bold : fonts().ui, 0.0f);
        DrawTaggedText(ctx, t.caption, who);
        ImGui::PopFont();
    }
    const int die = dnd::tableDie(t);
    if (die > 0) {
        ImGui::PushID(&t);
        if (ImGui::SmallButton((std::string(ICON_FA_DICE "  Roll d") + std::to_string(die)).c_str())) {
            const int roll = ctx.rng.uniform(1, die);
            const int row = dnd::tableRowForRoll(t, roll);
            rolledRows()[&t] = row;
            std::string result = row >= 0 && t.rows[static_cast<std::size_t>(row)].size() > 1
                                     ? dnd::monsterPlainText(t.rows[static_cast<std::size_t>(row)][1])
                                     : "no matching row";
            const std::string text = (t.caption.empty() ? std::string("Table") : dnd::monsterPlainText(t.caption)) +
                                     ": d" + std::to_string(die) + " = " + std::to_string(roll) + " -> " + result;
            Toast(ICON_FA_DICE "  " + text, ToastKind::Info);
            PushHistory("reference", ICON_FA_TABLE_LIST, "Table", text);
        }
        ImGui::PopID();
    }
    std::size_t cols = t.columns.size();
    for (const auto& r : t.rows) cols = std::max(cols, r.size());
    if (cols == 0) return;
    const auto highlighted = rolledRows().find(&t);
    if (ImGui::BeginTable("##table", static_cast<int>(cols),
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        for (std::size_t c = 0; c < cols; ++c)
            ImGui::TableSetupColumn(c < t.columns.size() ? dnd::monsterPlainText(t.columns[c]).c_str() : "",
                                    c == 0 && die > 0 ? ImGuiTableColumnFlags_WidthFixed
                                                      : ImGuiTableColumnFlags_WidthStretch);
        if (!t.columns.empty()) ImGui::TableHeadersRow();
        for (std::size_t r = 0; r < t.rows.size(); ++r) {
            ImGui::TableNextRow();
            if (highlighted != rolledRows().end() && highlighted->second == static_cast<int>(r))
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ui::WithAlpha(p.accent, 0.25f)));
            for (std::size_t c = 0; c < cols; ++c) {
                ImGui::TableNextColumn();
                ImGui::PushID(static_cast<int>(r * cols + c));
                if (c < t.rows[r].size()) DrawTaggedText(ctx, t.rows[r][c], who);
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
}

void DrawNodes(ToolContext& ctx, const std::vector<dnd::EntryNode>& nodes, const std::string& who, int depth);

void DrawNode(ToolContext& ctx, const dnd::EntryNode& n, const std::string& who, int depth) {
    const Palette& p = palette();
    {
        switch (n.kind) {
        case dnd::EntryNode::Kind::Paragraph:
            DrawTaggedText(ctx, n.text, who);
            ImGui::Dummy(ImVec2(0, 2));
            break;
        case dnd::EntryNode::Kind::Section:
            if (n.collapsible) {
                if (ImGui::TreeNodeEx(n.name.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) {
                    DrawNodes(ctx, n.children, who, depth + 1);
                    ImGui::TreePop();
                }
            } else {
                ImGui::Spacing();
                {
                    ScopedFont font(fonts().heading, depth == 0 ? 1.1f : 1.0f);
                    ImGui::TextColored(depth == 0 ? p.accent : p.text, "%s", n.name.c_str());
                }
                DrawNodes(ctx, n.children, who, depth + 1);
            }
            break;
        case dnd::EntryNode::Kind::List:
            for (std::size_t k = 0; k < n.children.size(); ++k) {
                ImGui::PushID(static_cast<int>(k));
                ImGui::TextColored(p.textMuted, "\xe2\x80\xa2"); // bullet
                ImGui::SameLine();
                ImGui::BeginGroup();
                DrawNodes(ctx, {n.children[k]}, who, depth + 1);
                ImGui::EndGroup();
                ImGui::PopID();
            }
            break;
        case dnd::EntryNode::Kind::Table: DrawTable(ctx, n, who); break;
        case dnd::EntryNode::Kind::Inset:
        case dnd::EntryNode::Kind::Quote: {
            const ImVec2 start = ImGui::GetCursorScreenPos();
            ImGui::Indent(ImGui::GetFontSize() * 0.9f);
            if (!n.name.empty()) {
                ScopedFont font(fonts().heading, 1.0f);
                ImGui::TextColored(p.info, "%s", n.name.c_str());
            }
            DrawNodes(ctx, n.children, who, depth + 1);
            if (n.kind == dnd::EntryNode::Kind::Quote && !n.text.empty())
                ImGui::TextColored(p.textMuted, "\xe2\x80\x94 %s", n.text.c_str());
            ImGui::Unindent(ImGui::GetFontSize() * 0.9f);
            const float end = ImGui::GetCursorScreenPos().y;
            // Read-aloud boxes (adventures) get the success colour, like the boxed text in the books.
            const bool readAloud = n.meta.find("readaloud") != std::string::npos;
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(start.x, start.y), ImVec2(start.x + 3, end - 2),
                                                      ImGui::GetColorU32(readAloud ? p.success
                                                                         : n.kind == dnd::EntryNode::Kind::Inset
                                                                             ? p.info
                                                                             : p.textMuted));
            ImGui::Spacing();
            break;
        }
        }
    }
}

void DrawNodes(ToolContext& ctx, const std::vector<dnd::EntryNode>& nodes, const std::string& who, int depth) {
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        DrawNode(ctx, nodes[i], who, depth);
        ImGui::PopID();
    }
}

} // namespace

void DrawEntryNodes(ToolContext& ctx, const std::vector<dnd::EntryNode>& nodes, const std::string& who) {
    DrawNodes(ctx, nodes, who, 0);
}

void DrawEntryNode(ToolContext& ctx, const dnd::EntryNode& node, const std::string& who, int depth) {
    DrawNode(ctx, node, who, depth);
}

std::optional<ReferenceLink> parseReferenceLink(const std::string& link) {
    const auto colon = link.find(':');
    if (colon == std::string::npos) return std::nullopt;
    const auto kind = dnd::refKindForTag(link.substr(0, colon));
    if (!kind) return std::nullopt;
    const std::string rest = link.substr(colon + 1);
    const auto bar = rest.find('|');
    ReferenceLink out;
    out.kind = *kind;
    out.name = dnd::trim(rest.substr(0, bar));
    out.source = bar == std::string::npos ? "" : dnd::trim(rest.substr(bar + 1));
    if (out.name.empty()) return std::nullopt;
    return out;
}

std::optional<ReferenceLink> TakePendingReferenceLink() {
    auto link = pending();
    pending().reset();
    return link;
}

static std::optional<dnd::BookPlace>& pendingBook() {
    static std::optional<dnd::BookPlace> place;
    return place;
}

std::optional<dnd::BookPlace> TakePendingBookPlace() {
    auto place = pendingBook();
    pendingBook().reset();
    return place;
}

void QueueReferenceLink(const std::string& link) {
    dnd::BookPlace place;
    if (dnd::parseBookLink(link, place)) pendingBook() = place;
    if (const auto parsed = parseReferenceLink(link)) pending() = parsed;
}

void OpenReferenceLink(const std::string& link) {
    dnd::BookPlace place;
    if (dnd::parseBookLink(link, place)) {
        pendingBook() = place;
        RequestPage("reference");
        return;
    }
    if (const auto parsed = parseReferenceLink(link)) {
        pending() = parsed;
        RequestPage("reference");
    }
}

} // namespace MyApp

// Overflow check for screenshots (see overflow_check.h).

#include "ui/overflow_check.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

namespace MyApp {

// The problems found in the frame just rendered, one line each ("window 'Characters##page': text cut at
// right edge around (812, 455)").
static std::vector<std::string> OverflowProblems(const ImDrawData* drawData);

namespace {

struct ItemProblem {
    int frame = 0;
    ImGuiID id = 0;
    std::string window;
    ImRect bb, clip;
};

struct CheckState {
    bool on = false;
    int frame = -1;                        // the frame `labels` and `items` belong to
    std::map<ImGuiID, std::string> labels; // item labels this frame (ItemInfo hook)
    std::vector<ItemProblem> items;
    int ignoreFrame = -1;
    std::vector<ImRect> ignored; // IgnoreOverflowIn() this frame
};

CheckState& check() {
    static CheckState s;
    return s;
}

void startFrame(CheckState& s, int frame) {
    if (s.frame == frame) return;
    s.frame = frame;
    s.labels.clear();
    s.items.clear();
}

std::string visibleLabel(const std::string& label) {
    const std::size_t hash = label.find("##");
    return hash == std::string::npos ? label : label.substr(0, hash);
}

std::string windowName(const char* name) {
    if (!name) return "?";
    std::string n = name;
    // Child windows are named "Parent/child_ID"; the last part is enough to find it.
    const std::size_t slash = n.rfind('/');
    return slash == std::string::npos ? n : n.substr(slash + 1);
}

} // namespace

void IgnoreOverflowIn(float minX, float minY, float maxX, float maxY) {
    CheckState& s = check();
    if (!s.on) return;
    const int frame = ImGui::GetFrameCount();
    if (s.ignoreFrame != frame) {
        s.ignoreFrame = frame;
        s.ignored.clear();
    }
    s.ignored.emplace_back(minX, minY, maxX, maxY);
}

void EnableOverflowCheck(bool on) {
    check().on = on;
    if (ImGuiContext* ctx = ImGui::GetCurrentContext()) ctx->TestEngineHookItems = on;
}

std::vector<std::string> OverflowProblems(const ImDrawData* drawData) {
    std::vector<std::string> out;
    char line[512];
    const CheckState& s = check();
    for (const ItemProblem& p : s.items) {
        const auto label = s.labels.find(p.id);
        const std::string name = label == s.labels.end() ? "" : visibleLabel(label->second);
        const bool right = p.bb.Max.x > p.clip.Max.x;
        const float by = right ? p.bb.Max.x - p.clip.Max.x : p.clip.Min.x - p.bb.Min.x;
        std::snprintf(line, sizeof line, "window '%s': item '%s' sticks out %.0f px past the %s edge at (%.0f, %.0f)",
                      p.window.c_str(), name.c_str(), by, right ? "right" : "left", p.bb.Min.x, p.bb.Min.y);
        out.emplace_back(line);
        if (std::getenv("DND_OVERFLOW_DEBUG"))
            out.push_back("    bb " + std::to_string(p.bb.Min.x) + ".." + std::to_string(p.bb.Max.x) + " area " +
                          std::to_string(p.clip.Min.x) + ".." + std::to_string(p.clip.Max.x));
    }
    if (!drawData) return out;

    // Text glyphs straddling their clip rectangle. Glyph vertices sample the font atlas away from the white
    // pixel and the baked anti-aliased line strip (which shapes use).
    const ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    const ImTextureID fontTex = atlas->TexRef.GetTexID();
    const ImVec2 white = atlas->TexUvWhitePixel;
    ImVec2 linesMin(FLT_MAX, FLT_MAX), linesMax(-FLT_MAX, -FLT_MAX);
    for (const ImVec4& uv : atlas->TexUvLines) {
        linesMin = ImMin(linesMin, ImVec2(uv.x, uv.y));
        linesMax = ImMax(linesMax, ImVec2(uv.z, uv.w));
    }
    const auto isGlyph = [&](const ImVec2& uv) {
        if (std::fabs(uv.x - white.x) < 1e-6f && std::fabs(uv.y - white.y) < 1e-6f) return false;
        return !(uv.x >= linesMin.x && uv.x <= linesMax.x && uv.y >= linesMin.y && uv.y <= linesMax.y);
    };
    for (const ImDrawList* list : drawData->CmdLists) {
        // One report per window, side and text line.
        std::map<std::pair<int, int>, ImRect> cuts; // (side, line) -> glyph area
        for (const ImDrawCmd& cmd : list->CmdBuffer) {
            if (cmd.UserCallback || cmd.ElemCount == 0 || cmd.GetTexID() != fontTex) continue;
            const ImVec4& clip = cmd.ClipRect;
            if (clip.z - clip.x < 1.0f || clip.w - clip.y < 1.0f) continue;
            for (unsigned int i = 0; i + 2 < cmd.ElemCount; i += 3) {
                ImRect tri(ImVec2(FLT_MAX, FLT_MAX), ImVec2(-FLT_MAX, -FLT_MAX));
                bool glyph = true;
                for (unsigned int k = 0; k < 3; ++k) {
                    const ImDrawVert& v = list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[cmd.IdxOffset + i + k]];
                    glyph = glyph && isGlyph(v.uv);
                    tri.Add(v.pos);
                }
                if (!glyph) continue;
                if (tri.Max.y <= clip.y || tri.Min.y >= clip.w) continue; // above or below: scrolling
                int side = 0;
                if (tri.Max.x > clip.z + 0.5f && tri.Min.x < clip.z)
                    side = 1; // cut by the right edge
                else if (tri.Min.x < clip.x - 0.5f && tri.Max.x > clip.x)
                    side = -1; // cut by the left edge
                if (side == 0) continue;
                if (s.ignoreFrame == ImGui::GetFrameCount() &&
                    std::any_of(s.ignored.begin(), s.ignored.end(), [&](const ImRect& r) { return r.Overlaps(tri); }))
                    continue;
                const int row = static_cast<int>(std::floor(tri.Min.y / 4.0f));
                auto [it, fresh] = cuts.try_emplace({side, row}, tri);
                if (!fresh) it->second.Add(tri);
            }
        }
        int lastRow = -1000, lastSide = 0;
        for (const auto& [key, area] : cuts) {
            // Neighbouring rows of the same glyph line (tall icons) are one problem.
            if (key.first == lastSide && key.second - lastRow <= 5) continue;
            lastSide = key.first;
            lastRow = key.second;
            std::snprintf(line, sizeof line, "window '%s': text cut at the %s edge around (%.0f, %.0f)",
                          windowName(list->_OwnerName).c_str(), key.first > 0 ? "right" : "left",
                          key.first > 0 ? area.Max.x : area.Min.x, area.GetCenter().y);
            out.emplace_back(line);
        }
    }
    return out;
}

void PrintOverflowReport(const ImDrawData* drawData, std::FILE* out) {
    const std::vector<std::string> problems = OverflowProblems(drawData);
    if (problems.empty()) {
        std::fprintf(out, "Overflow check: nothing sticks out\n");
        return;
    }
    std::fprintf(out, "Overflow check: %zu problem(s)\n", problems.size());
    for (const std::string& p : problems) std::fprintf(out, "  %s\n", p.c_str());
}

} // namespace MyApp

// ImGui's item hooks (IMGUI_ENABLE_TEST_ENGINE). Called only while the check is on (TestEngineHookItems).
void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData* /*data*/) {
    MyApp::CheckState& s = MyApp::check();
    if (!s.on || id == 0) return;
    MyApp::startFrame(s, ctx->FrameCount);
    const ImGuiWindow* w = ctx->CurrentWindow;
    if (!w || w->SkipItems || w->ScrollbarX || id == w->ID || id == w->MoveId) return;
    if (id == ImGui::GetWindowScrollbarID(const_cast<ImGuiWindow*>(w), ImGuiAxis_Y)) return; // in the padding
    for (int n = 0; n < 4; ++n) // a resizable window's borders and corners reach past its edge on purpose
        if (id == ImGui::GetWindowResizeBorderID(const_cast<ImGuiWindow*>(w), static_cast<ImGuiDir>(n)) ||
            id == ImGui::GetWindowResizeCornerID(const_cast<ImGuiWindow*>(w), n))
            return;
    // The title bar's collapse and close buttons sit outside the content area (with a scrollbar the content
    // area narrows and the close button looked like it stuck out of floating windows like the loot Item card).
    if (!(w->Flags & ImGuiWindowFlags_NoTitleBar) && bb.Max.y <= w->TitleBarRect().Max.y) return;

    if (w->ClipRect.GetWidth() < 1.0f || w->ClipRect.GetHeight() < 1.0f) return;
    if (bb.Max.y <= w->ClipRect.Min.y || bb.Min.y >= w->ClipRect.Max.y) return; // scrolled out of view vertically
    // Table cells: the column's clip (header cells and selectables reach into the cell padding on purpose).
    // Windows: the content area, plus most of the padding (a card's frame is drawn at its edge, so a button
    // reaching it, like a dice row in a narrow card, counts).
    const bool inTable = ctx->CurrentTable && ctx->CurrentTable->InnerWindow == w;
    const ImRect clip = inTable ? w->ClipRect : w->WorkRect;
    const float slack = inTable ? ctx->Style.ItemSpacing.x * 0.5f + 1.0f
                                : std::max(ctx->Style.ItemSpacing.x * 0.5f + 1.0f, w->WindowPadding.x * 0.75f);
    if (bb.Max.x <= clip.Max.x + slack && bb.Min.x >= clip.Min.x - slack) return;
    s.items.push_back({ctx->FrameCount, id, MyApp::windowName(w->Name), bb, clip});
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags /*flags*/) {
    MyApp::CheckState& s = MyApp::check();
    if (!s.on || id == 0 || !label) return;
    MyApp::startFrame(s, ctx->FrameCount);
    s.labels[id] = label;
}

void ImGuiTestEngineHook_Log(ImGuiContext* /*ctx*/, const char* /*fmt*/, ...) {}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext* /*ctx*/, ImGuiID id) {
    const MyApp::CheckState& s = MyApp::check();
    const auto it = s.labels.find(id);
    return it == s.labels.end() ? nullptr : it->second.c_str();
}

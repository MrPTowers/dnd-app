#include "ui/widgets.h"

#include "core/homebrew.h"
#include "core/text.h"
#include "core/themes.h"

#include "ui/app_state.h"
#include "ui/fonts.h"
#include "ui/overflow_check.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <imgui_internal.h> // FindRenderedTextEnd
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace MyApp::ui {

namespace {
ImU32 U32(const ImVec4& c) { return ImGui::GetColorU32(c); }
} // namespace

// ---- Colors ----------------------------------------------------------------------------

ImVec4 WithAlpha(const ImVec4& c, float alpha) { return ImVec4(c.x, c.y, c.z, alpha); }

ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

ImVec4 RarityColor(const std::string& rarity) {
    const bool light = palette().light;
    if (rarity == "common") return palette().textMuted;
    if (rarity == "uncommon") return light ? ImVec4(0.15f, 0.50f, 0.15f, 1) : ImVec4(0.40f, 0.82f, 0.40f, 1);
    if (rarity == "rare") return light ? ImVec4(0.10f, 0.32f, 0.70f, 1) : ImVec4(0.40f, 0.62f, 1.00f, 1);
    if (rarity == "very rare") return light ? ImVec4(0.45f, 0.18f, 0.65f, 1) : ImVec4(0.74f, 0.50f, 1.00f, 1);
    if (rarity == "legendary") return light ? ImVec4(0.70f, 0.38f, 0.00f, 1) : ImVec4(1.00f, 0.66f, 0.22f, 1);
    if (rarity == "artifact") return palette().danger;
    return palette().text;
}

// ---- Text & layout ---------------------------------------------------------------------

void SectionLabel(const char* text) {
    std::string upper(text);
    for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    ScopedFont font(nullptr, 0.82f);
    ImGui::TextColored(palette().textMuted, "%s", upper.c_str());
}

void BeginContainedTooltip() {
    ImGui::SetNextWindowViewport(ImGui::GetWindowViewport()->ID);
    ImGui::BeginTooltip();
}

void ShowTooltip(const char* text) {
    BeginContainedTooltip();
    ImGui::TextUnformatted(text);
    ImGui::EndTooltip();
}

void Tooltip(const char* text) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled)) ShowTooltip(text);
}

// ---- Content fitting -------------------------------------------------------------------

void FitTextColored(const ImVec4& color, const char* text, float width) {
    const float avail = ImGui::GetContentRegionAvail().x;
    if (width <= 0.0f) width = avail;
    const ImVec2 size = ImGui::CalcTextSize(text, nullptr, true);
    if (size.x <= width) {
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(text, ImGui::FindRenderedTextEnd(text));
        ImGui::PopStyleColor();
        return;
    }
    // Level with the uncut text: keep the line's baseline offset (AlignTextToFramePadding), as Text does.
    const float baseline = ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImRect bb(ImVec2(at.x, at.y + baseline), ImVec2(at.x + width, at.y + baseline + size.y));
    ImGui::ItemSize(ImVec2(width, size.y), baseline);
    if (!ImGui::ItemAdd(bb, 0)) return;
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), bb.Min, bb.Max, bb.Max.x, text,
                              ImGui::FindRenderedTextEnd(text), &size);
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ShowTooltip(text);
}

void FitTextColored(const ImVec4& color, const std::string& text, float width) {
    FitTextColored(color, text.c_str(), width);
}

void FitText(const char* text, float width) { FitTextColored(ImGui::GetStyleColorVec4(ImGuiCol_Text), text, width); }

void FitText(const std::string& text, float width) { FitText(text.c_str(), width); }

void WrapText(const ImVec4& color, const char* text) {
    const ImGuiWindow* w = ImGui::GetCurrentWindow();
    // Auto-height children (cards) are AlwaysAutoResize too, but their width is fixed.
    const bool sizesToContent =
        (w->Flags & ImGuiWindowFlags_Tooltip) != 0 || (w->ChildFlags & ImGuiChildFlags_AutoResizeX) != 0 ||
        ((w->Flags & ImGuiWindowFlags_AlwaysAutoResize) != 0 && (w->Flags & ImGuiWindowFlags_ChildWindow) == 0);
    ImGui::PushTextWrapPos(sizesToContent ? ImGui::GetCursorPosX() + ImGui::GetFontSize() * 28.0f : 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
}

void WrapText(const ImVec4& color, const std::string& text) { WrapText(color, text.c_str()); }

bool DrawFittedText(ImDrawList* draw, const ImVec2& at, float maxX, ImU32 color, const char* text) {
    const ImVec2 size = ImGui::CalcTextSize(text);
    if (at.x + size.x <= maxX + 0.5f) { // half a pixel of float rounding: a label that fits exactly isn't cut
        draw->AddText(at, color, text);
        return false;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::RenderTextEllipsis(draw, at, ImVec2(maxX, at.y + size.y), maxX, text, nullptr, &size);
    ImGui::PopStyleColor();
    return true;
}

bool FitSelectable(const std::string& label, bool selected, ImGuiSelectableFlags flags, const ImVec2& size) {
    const std::size_t hash = label.find("##");
    const std::string text = label.substr(0, hash);
    const std::string id = "##" + (hash == std::string::npos ? label : label.substr(hash + 2));
    ImVec2 at = ImGui::GetCursorScreenPos();
    const float lineHeight = ImGui::GetTextLineHeight();
    const bool pressed = Selectable(id.c_str(), selected, flags, ImVec2(size.x, std::max(size.y, lineHeight)));
    at.y += (std::max(size.y, lineHeight) - lineHeight) * ImGui::GetStyle().SelectableTextAlign.y; // a taller row
    // The Selectable reaches into the item spacing; the text stays inside the column.
    const float maxX = std::min(ImGui::GetItemRectMax().x, ImGui::GetWindowDrawList()->GetClipRectMax().x);
    const bool cut =
        DrawFittedText(ImGui::GetWindowDrawList(), at, maxX, ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
    if (cut && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ShowTooltip(text.c_str());
    return pressed;
}

bool TabNamesFit(const std::vector<std::string>& labels) {
    const ImGuiStyle& style = ImGui::GetStyle();
    float width = 0;
    for (const std::string& label : labels)
        width +=
            ImGui::CalcTextSize(label.c_str(), nullptr, true).x + style.FramePadding.x * 2 + style.ItemInnerSpacing.x;
    return width <= ImGui::GetContentRegionAvail().x;
}

bool TabItem(const char* icon, const std::string& name, const char* id, bool iconsOnly, ImGuiTabItemFlags flags) {
    const std::string label = std::string(icon) + (iconsOnly ? "" : "  " + name) + "###" + id;
    if (!iconsOnly) return ImGui::BeginTabItem(label.c_str(), nullptr, flags);
    // Icon tabs are compact: half the side padding, and the bar may shrink them down to the icon (ImGui's floor of
    // 80 px, more when zoomed, made ten of them scroll on a narrow window). The bar lays itself out in its first
    // TabItem, so these only need to hold for the call; the bar draws its tabs with the padding it kept at BeginTabBar.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float padX = std::round(style.FramePadding.x * 0.5f);
    if (ImGuiTabBar* bar = ImGui::GetCurrentTabBar()) bar->FramePadding.x = padX;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padX, style.FramePadding.y));
    ImGui::PushStyleVar(ImGuiStyleVar_TabMinWidthShrink, ImGui::CalcTextSize(icon).x + padX * 2);
    const bool open = ImGui::BeginTabItem(label.c_str(), nullptr, flags);
    ImGui::PopStyleVar(2);
    if (iconsOnly) Tooltip(name.c_str());
    return open;
}

float ButtonWidth(const char* label) {
    return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
}

float CheckboxWidth(const char* label) {
    return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label, nullptr, true).x;
}

bool CheckboxWrapped(const char* label, bool* v, float reserve) {
    if (CheckboxWidth(label) + reserve <= ImGui::GetContentRegionAvail().x) return ImGui::Checkbox(label, v);
    ImGui::PushID(label);
    bool changed = ImGui::Checkbox("##box", v);
    ImGui::PopID();
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
    ImGui::AlignTextToFramePadding();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - reserve);
    ImGui::TextUnformatted(label, ImGui::FindRenderedTextEnd(label));
    ImGui::PopTextWrapPos();
    if (ImGui::IsItemClicked()) {
        *v = !*v;
        changed = true;
    }
    return changed;
}

bool FitButton(const char* label, float width) {
    if (width <= 0.0f) width = ImGui::GetContentRegionAvail().x;
    if (ButtonWidth(label) <= width) return Button(label, ImVec2(width, 0));
    // Draw the label ourselves, cut with "...", on a button with no visible label of its own.
    const char* end = ImGui::FindRenderedTextEnd(label);
    const std::string id = std::string("##") + label;
    const bool pressed = Button(id.c_str(), ImVec2(width, 0));
    const ImVec2 pad = ImGui::GetStyle().FramePadding;
    const ImVec2 lo(ImGui::GetItemRectMin().x + pad.x, ImGui::GetItemRectMin().y + pad.y);
    const ImVec2 hi(ImGui::GetItemRectMax().x - pad.x, ImGui::GetItemRectMax().y - pad.y);
    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), lo, hi, hi.x, label, end, nullptr);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%.*s", static_cast<int>(end - label), label);
    return pressed;
}

void BeginRightAligned(const char* id, float minX) {
    ImGui::PushID(id);
    const ImGuiID key = ImGui::GetID("##width");
    const float width = ImGui::GetStateStorage()->GetFloat(key, 0.0f);
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(std::max({minX, ImGui::GetCursorPosX(), right - width}));
    ImGui::BeginGroup();
}

float RightAlignedWidth(const char* id) {
    ImGui::PushID(id);
    const float width = ImGui::GetStateStorage()->GetFloat(ImGui::GetID("##width"), 0.0f);
    ImGui::PopID();
    return width;
}

void EndRightAligned() {
    ImGui::EndGroup();
    // A window scrolled out of view skips its items, and the group's size is then wrong (it grew each frame, #340):
    // keep the last width measured while drawn, or a header whose layout depends on it bounced as it scrolled away.
    if (!ImGui::GetCurrentWindowRead()->SkipItems)
        ImGui::GetStateStorage()->SetFloat(ImGui::GetID("##width"), ImGui::GetItemRectSize().x);
    ImGui::PopID();
}

namespace {
struct Measured {
    float last = 0.0f, current = 0.0f; // the widest group last frame, and so far this frame
    int frame = -1;
};
std::unordered_map<ImGuiID, Measured>& measuredGroups() {
    static std::unordered_map<ImGuiID, Measured> groups;
    return groups;
}
} // namespace

ImGuiID MeasureKey(const char* id) { return ImGui::GetID(id); }

float MeasuredWidth(ImGuiID key, float fallback) {
    const auto it = measuredGroups().find(key);
    if (it == measuredGroups().end() || it->second.frame < 0) return fallback;
    const Measured& m = it->second;
    // Asked before this frame's rows: last frame's widest is in `current`; asked between them, keep the larger.
    return m.frame == ImGui::GetFrameCount() ? std::max(m.last, m.current) : m.current;
}

void BeginMeasured() { ImGui::BeginGroup(); }

void EndMeasured(ImGuiID key) {
    ImGui::EndGroup();
    if (ImGui::GetCurrentWindowRead()->SkipItems) return; // not drawn: the size is not real (#340)
    Measured& m = measuredGroups()[key];
    const int now = ImGui::GetFrameCount();
    if (m.frame != now) {
        m.last = m.current;
        m.current = 0.0f;
        m.frame = now;
    }
    m.current = std::max(m.current, ImGui::GetItemRectSize().x);
}

void FlowSameLine(float nextWidth, float spacing) {
    ImGui::SameLine(0.0f, spacing);
    if (ImGui::GetContentRegionAvail().x < nextWidth) ImGui::NewLine();
}

void HelpMarker(const char* text) {
    ImGui::TextColored(palette().textMuted, ICON_FA_CIRCLE_QUESTION);
    Tooltip(text);
}

namespace {
std::string g_frameStyle; // the frame style (#426) for what's drawn now: "" = chamfered
void chamfer(ImVec2 (&pts)[8], ImVec2 a, ImVec2 b, float cut) {
    const ImVec2 out[8] = {{a.x + cut, a.y}, {b.x - cut, a.y}, {b.x, a.y + cut}, {b.x, b.y - cut},
                           {b.x - cut, b.y}, {a.x + cut, b.y}, {a.x, b.y - cut}, {a.x, a.y + cut}};
    std::copy(std::begin(out), std::end(out), std::begin(pts));
}
} // namespace

void SetFrameStyle(const std::string& id) { g_frameStyle = id; }
const std::string& FrameStyle() { return g_frameStyle; }

namespace {
void drawFrameSolid(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 fill, ImU32 line, float cut);
bool g_accentFill = false; // the next ui::Button fills with the accent (primary, selected segment)
} // namespace

std::vector<ImU32> GradientStops(float towardSurface) {
    const Palette& p = palette();
    std::vector<ImU32> out;
    out.reserve(p.gradient.size());
    for (const ImVec4& c : p.gradient) out.push_back(ImGui::GetColorU32(Mix(c, p.surface, towardSurface)));
    return out;
}

namespace {
ImU32 gradientAt(const std::vector<ImU32>& stops, float t) {
    const float at = std::clamp(t, 0.0f, 1.0f) * static_cast<float>(stops.size() - 1);
    const int i = std::min(static_cast<int>(at), static_cast<int>(stops.size()) - 2);
    const ImVec4 c0 = ImGui::ColorConvertU32ToFloat4(stops[i]), c1 = ImGui::ColorConvertU32ToFloat4(stops[i + 1]);
    return ImGui::ColorConvertFloat4ToU32(Mix(c0, c1, at - static_cast<float>(i)));
}

// A filled rectangle as slices a few pixels wide, so a gradient across it has vertices to sweep through. The end
// slices are at least as wide as the rounding and carry the rounded corners.
void fillRectSliced(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 col, float rounding, ImDrawFlags flags) {
    const float w = b.x - a.x;
    if (w <= 0) return;
    rounding = std::min(rounding, std::min(w, b.y - a.y) * 0.5f);
    const float edge = std::max(rounding, Px(6.0f));
    if (w <= edge * 2) {
        draw->AddRectFilled(a, b, col, rounding, flags);
        return;
    }
    const auto corners = [&](ImDrawFlags side) {
        const ImDrawFlags wanted = (flags & ImDrawFlags_RoundCornersMask_) ? (flags & ImDrawFlags_RoundCornersMask_)
                                                                           : ImDrawFlags_RoundCornersAll;
        const ImDrawFlags f = wanted & side;
        return f ? f : ImDrawFlags_RoundCornersNone;
    };
    draw->AddRectFilled(a, ImVec2(a.x + edge, b.y), col, rounding,
                        corners(ImDrawFlags_RoundCornersTopLeft | ImDrawFlags_RoundCornersBottomLeft));
    const int slices = std::max(1, static_cast<int>((w - edge * 2) / Px(6.0f)));
    const float step = (w - edge * 2) / static_cast<float>(slices);
    for (int i = 0; i < slices; ++i)
        draw->AddRectFilled(ImVec2(a.x + edge + step * i, a.y), ImVec2(a.x + edge + step * (i + 1), b.y), col);
    draw->AddRectFilled(ImVec2(b.x - edge, a.y), b, col, rounding,
                        corners(ImDrawFlags_RoundCornersTopRight | ImDrawFlags_RoundCornersBottomRight));
}

// An outline through `pts`, its long edges cut into short pieces (for a smooth gradient).
void strokeFine(ImDrawList* draw, const ImVec2* pts, int count, bool closed, ImU32 col, float thickness) {
    std::vector<ImVec2> out;
    const float step = Px(6.0f);
    const int edges = closed ? count : count - 1;
    for (int i = 0; i < edges; ++i) {
        const ImVec2 p0 = pts[i], p1 = pts[(i + 1) % count];
        const int n = std::max(1, static_cast<int>(std::hypot(p1.x - p0.x, p1.y - p0.y) / step));
        for (int k = 0; k < n; ++k) {
            const float t = static_cast<float>(k) / n;
            out.emplace_back(p0.x + (p1.x - p0.x) * t, p0.y + (p1.y - p0.y) * t);
        }
    }
    if (!closed) out.push_back(pts[count - 1]);
    draw->AddPolyline(out.data(), static_cast<int>(out.size()), col, closed ? ImDrawFlags_Closed : 0, thickness);
}
bool g_fineFrame = false; // DrawFrame is drawing a gradient outline: subdivide edges and slice fills
} // namespace

void ShadeGradient(ImDrawList* draw, int firstVertex, float x0, float x1, const std::vector<ImU32>& stops) {
    if (stops.size() < 2 || x1 <= x0) return;
    for (int i = firstVertex; i < draw->VtxBuffer.Size; ++i) {
        ImDrawVert& v = draw->VtxBuffer[i];
        const ImU32 c = gradientAt(stops, (v.pos.x - x0) / (x1 - x0));
        v.col = (c & ~IM_COL32_A_MASK) | (v.col & IM_COL32_A_MASK);
    }
}

void FillAccent(ImDrawList* draw, ImVec2 a, ImVec2 b, float rounding, float tint, float press, ImDrawFlags flags) {
    const Palette& p = palette();
    const float alpha = ImGui::GetStyle().Alpha;
    if (p.gradient.size() < 2) {
        const ImVec4 c = Mix(Mix(p.accent, p.accentHover, tint), p.accentActive, press);
        draw->AddRectFilled(a, b, ImGui::GetColorU32(c), rounding, flags);
        return;
    }
    const int first = draw->VtxBuffer.Size;
    fillRectSliced(draw, a, b, IM_COL32(255, 255, 255, static_cast<int>(255 * alpha)), rounding, flags);
    ShadeGradient(draw, first, a.x, b.x, GradientStops());
    // Hover and press shades over the stops, as the plain accent's hover and pressed colors.
    const float lift = tint * 0.15f;
    if (lift > 0)
        draw->AddRectFilled(a, b, ImGui::GetColorU32(p.light ? ImVec4(0, 0, 0, lift) : ImVec4(1, 1, 1, lift)), rounding,
                            flags);
    if (press > 0) draw->AddRectFilled(a, b, ImGui::GetColorU32(ImVec4(0, 0, 0, press * 0.13f)), rounding, flags);
}

void DrawFrame(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 fill, ImU32 line, float cut) {
    const Palette& p = palette();
    if (p.gradient.size() < 2 || (line & IM_COL32_A_MASK) == 0) {
        drawFrameSolid(draw, a, b, fill, line, cut);
        return;
    }
    // Gradient themes (#471): the edges sweep through the stops; the full stops where the frame is highlighted (an
    // accent outline), softened toward the surface on ordinary cards. The fill stays one color.
    drawFrameSolid(draw, a, b, fill, 0, cut);
    const bool highlighted = (line | IM_COL32_A_MASK) == (ImGui::GetColorU32(p.accent) | IM_COL32_A_MASK);
    const int first = draw->VtxBuffer.Size;
    g_fineFrame = true;
    drawFrameSolid(draw, a, b, 0, line, cut);
    g_fineFrame = false;
    ShadeGradient(draw, first, a.x, b.x, GradientStops(highlighted ? 0.0f : 0.45f));
}

namespace {
void drawFrameSolid(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 fill, ImU32 line, float cut) {
    cut = std::min({cut, (b.x - a.x) / 3, (b.y - a.y) / 3});
    const std::string& f = g_frameStyle;
    const bool hasFill = (fill & IM_COL32_A_MASK) != 0, hasLine = (line & IM_COL32_A_MASK) != 0;
    const ImU32 accent = ImGui::GetColorU32(palette().accent);
    const float one = Px(1.0f);
    if (f == "rounded" || f == "square" || f == "stone" || f == "bracket" || f == "scroll" || f == "minimal") {
        const float r = f == "rounded" ? Px(ds::kRadiusLg) : f == "scroll" ? Px(ds::kRadiusMd) : 0.0f;
        if (hasFill) draw->AddRectFilled(a, b, fill, r);
        if (!hasLine) return; // a shadow copy: the shape only
        const float thick = f == "stone" ? Px(3.0f) : one;
        if (f != "minimal" && g_fineFrame) { // the outline as short pieces, for a gradient (#471)
            draw->PathRect(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f), f == "stone" ? 0.0f : r);
            const std::vector<ImVec2> path(draw->_Path.begin(), draw->_Path.end());
            draw->PathClear();
            strokeFine(draw, path.data(), static_cast<int>(path.size()), true, line, thick);
        } else if (f != "minimal") {
            draw->AddRect(a, b, line, f == "stone" ? 0.0f : r, 0, thick);
        }
        if (f == "scroll") { // rods along the top and the bottom
            const float h = Px(4.0f);
            fillRectSliced(draw, a, ImVec2(b.x, a.y + h), accent, r, ImDrawFlags_RoundCornersTop);
            fillRectSliced(draw, ImVec2(a.x, b.y - h), b, accent, r, ImDrawFlags_RoundCornersBottom);
        }
        if (f == "bracket") { // thick L brackets at the corners
            const float len = std::min(Px(14.0f), std::min(b.x - a.x, b.y - a.y) / 3), t = Px(3.0f);
            const ImVec2 corners[4] = {a, ImVec2(b.x, a.y), b, ImVec2(a.x, b.y)};
            for (const ImVec2& c : corners) {
                const float sx = c.x == a.x ? 1.0f : -1.0f, sy = c.y == a.y ? 1.0f : -1.0f;
                draw->AddRectFilled(ImVec2(std::min(c.x, c.x + sx * len), std::min(c.y, c.y + sy * t)),
                                    ImVec2(std::max(c.x, c.x + sx * len), std::max(c.y, c.y + sy * t)), accent);
                draw->AddRectFilled(ImVec2(std::min(c.x, c.x + sx * t), std::min(c.y, c.y + sy * len)),
                                    ImVec2(std::max(c.x, c.x + sx * t), std::max(c.y, c.y + sy * len)), accent);
            }
        }
        return;
    }
    if (f == "notched") { // square notches cut out of the corners
        if (hasFill) {
            draw->AddRectFilled(ImVec2(a.x, a.y + cut), ImVec2(b.x, b.y - cut), fill);
            draw->AddRectFilled(ImVec2(a.x + cut, a.y), ImVec2(b.x - cut, a.y + cut), fill);
            draw->AddRectFilled(ImVec2(a.x + cut, b.y - cut), ImVec2(b.x - cut, b.y), fill);
        }
        if (hasLine) {
            const ImVec2 pts[12] = {{a.x + cut, a.y}, {b.x - cut, a.y}, {b.x - cut, a.y + cut},
                                    {b.x, a.y + cut}, {b.x, b.y - cut}, {b.x - cut, b.y - cut},
                                    {b.x - cut, b.y}, {a.x + cut, b.y}, {a.x + cut, b.y - cut},
                                    {a.x, b.y - cut}, {a.x, a.y + cut}, {a.x + cut, a.y + cut}};
            if (g_fineFrame)
                strokeFine(draw, pts, 12, true, line, one);
            else
                draw->AddPolyline(pts, 12, line, ImDrawFlags_Closed, one);
        }
        return;
    }
    // The chamfered shapes: the default, and the ones that decorate it.
    ImVec2 pts[8];
    chamfer(pts, a, b, cut);
    if (hasFill) draw->AddConvexPolyFilled(pts, 8, fill);
    if (!hasLine) return;
    const auto stroke = [&](const ImVec2* p, ImU32 c, float t) {
        if (g_fineFrame)
            strokeFine(draw, p, 8, true, c, t);
        else
            draw->AddPolyline(p, 8, c, ImDrawFlags_Closed, t);
    };
    stroke(pts, f == "gilded" ? accent : line, f == "gilded" ? Px(2.0f) : one);
    const float in = Px(4.0f);
    const ImVec2 ia(a.x + in, a.y + in), ib(b.x - in, b.y - in);
    if (f == "double" && ib.x > ia.x && ib.y > ia.y) {
        ImVec2 inner[8];
        chamfer(inner, ia, ib, std::max(0.0f, cut - in * 0.6f));
        stroke(inner, line, one);
    } else if (f == "ornate") { // small dots inside each corner
        const float d = cut + Px(1.5f), rad = Px(2.5f);
        for (const ImVec2& c :
             {ImVec2(a.x + d, a.y + d), ImVec2(b.x - d, a.y + d), ImVec2(b.x - d, b.y - d), ImVec2(a.x + d, b.y - d)})
            draw->AddCircleFilled(c, rad, accent);
    } else if (f == "runic" && ib.x > ia.x && ib.y > ia.y) { // a dashed inner line
        const float dash = Px(4.0f), gap = Px(3.0f);
        const auto dashed = [&](ImVec2 p0, ImVec2 p1) {
            const float len = std::hypot(p1.x - p0.x, p1.y - p0.y);
            if (len <= 0) return;
            const ImVec2 dir((p1.x - p0.x) / len, (p1.y - p0.y) / len);
            for (float t = 0; t < len; t += dash + gap) {
                const float e = std::min(len, t + dash);
                draw->AddLine(ImVec2(p0.x + dir.x * t, p0.y + dir.y * t), ImVec2(p0.x + dir.x * e, p0.y + dir.y * e),
                              line, one);
            }
        };
        const float ri = in + Px(1.0f);
        const ImVec2 ra(a.x + ri, a.y + ri), rb(b.x - ri, b.y - ri);
        dashed(ra, ImVec2(rb.x, ra.y));
        dashed(ImVec2(rb.x, ra.y), rb);
        dashed(rb, ImVec2(ra.x, rb.y));
        dashed(ImVec2(ra.x, rb.y), ra);
    }
}
} // namespace

ImU32 FrameFill() { return ImGui::GetColorU32(palette().surfaceRaised); }
ImU32 FrameLine() {
    // Mostly neutral with a hint of gold (#328): the full accent outline marks highlighted panels.
    const Palette& p = palette();
    return ImGui::GetColorU32(Mix(p.borderStrong, p.accent, 0.16f));
}

namespace {
float frameCut() { return ImGui::GetFontSize() * 0.5f; }

// A soft drop shadow under a card or panel frame: a few widening, fading copies below it.
void DrawFrameShadow(ImDrawList* draw, ImVec2 a, ImVec2 b, float cut) {
    const ImVec4 shadow = palette().shadow;
    for (int i = 3; i >= 1; --i) {
        const float grow = Px(1.5f) * static_cast<float>(i);
        DrawFrame(draw, ImVec2(a.x - grow * 0.5f, a.y + grow * 0.3f), ImVec2(b.x + grow * 0.5f, b.y + grow),
                  ImGui::GetColorU32(WithAlpha(shadow, shadow.w * 0.22f)), 0, cut + grow * 0.5f);
    }
}
} // namespace

void BeginHeaderBar(const char* id, float height) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 10));
    ImGui::BeginChild(id, ImVec2(0, height), ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

bool FramedButton(const char* label, const char* id, float minWidth) {
    const Palette& p = palette();
    const ImVec2 ts = ImGui::CalcTextSize(label);
    const ImVec2 pad(ImGui::GetFontSize() * 0.55f, ImGui::GetFontSize() * 0.18f);
    ImVec2 size(std::max(minWidth, ts.x + pad.x * 2), ts.y + pad.y * 2);
    // Never wider than the space left (a narrow table column): the label then ends in "...".
    const float avail = ImGui::GetContentRegionAvail().x;
    if (avail > pad.x * 4 && size.x > avail) size.x = avail;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 to(at.x + size.x, at.y + size.y);
    DrawFrame(draw, at, to, ImGui::GetColorU32(hovered ? Mix(p.surfaceRaised, p.accent, 0.18f) : p.surfaceRaised),
              hovered ? ImGui::GetColorU32(p.accent) : FrameLine(), ImGui::GetFontSize() * 0.3f);
    const bool cut = DrawFittedText(draw, ImVec2(at.x + std::max(pad.x, (size.x - ts.x) / 2), at.y + pad.y),
                                    to.x - pad.x, ImGui::GetColorU32(p.text), label);
    if (cut && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ShowTooltip(label);
    return clicked;
}

void EndHeaderBar() {
    ImGui::EndChild();
    const Palette& p = palette();
    const bool light = p.background.x + p.background.y + p.background.z > 1.5f;
    const ImVec4 fill = light ? Mix(p.surfaceRaised, p.accent, 0.10f) : Mix(p.background, ImVec4(0, 0, 0, 1), 0.25f);
    DrawFrame(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(fill),
              ImGui::GetColorU32(Mix(p.border, p.accent, 0.6f)), frameCut());
}

void BeginCard(const char* id, const char* title, const char* icon, float height, float width) {
    const Palette& p = palette();
    // The frame is drawn behind the card on the parent window in EndCard (child windows draw on top).
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(Px(ds::kSpace5) - Px(4), Px(ds::kSpace4)));
    ImGuiChildFlags flags = ImGuiChildFlags_AlwaysUseWindowPadding;
    if (height <= 0.0f) flags |= ImGuiChildFlags_AutoResizeY;
    ImGui::BeginChild(id, ImVec2(std::max(0.0f, width), std::max(0.0f, height)), flags);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    // Controls inside a card need to stand out from the card background.
    const ImVec4 frame = Mix(p.surfaceRaised, p.border, 0.45f), frameHover = Mix(p.surfaceRaised, p.border, 0.75f);
    // Fields sit in a sunken well; buttons are raised a step above the card.
    ImGui::PushStyleColor(ImGuiCol_FrameBg, p.surfaceSunken);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, Mix(p.surfaceSunken, p.border, 0.6f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, Mix(p.surfaceSunken, p.border, 0.6f));
    ImGui::PushStyleColor(ImGuiCol_Button, frame);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, frameHover);
    if (title) {
        if (icon) {
            ImGui::TextColored(p.accent, "%s", icon);
            ImGui::SameLine();
        }
        ScopedFont font(fonts().heading, 1.05f);
        ImGui::TextUnformatted(title);
    }
}

void EndCard() {
    ImGui::PopStyleColor(5);
    ImGui::EndChild();
    DrawFrameShadow(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), frameCut());
    DrawFrame(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), FrameFill(), FrameLine(),
              frameCut());
}

void BeginPanel(const char* id, const ImVec2& size, ImGuiChildFlags flags, ImGuiWindowFlags windowFlags) {
    // Like a card, the frame goes behind the panel on the parent window, in EndPanel.
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild(id, size, flags | ImGuiChildFlags_AlwaysUseWindowPadding, windowFlags);
    ImGui::PopStyleColor();
}

void EndPanel(bool highlight) {
    ImGui::EndChild();
    const ImU32 line = highlight ? ImGui::GetColorU32(palette().accent) : FrameLine();
    DrawFrameShadow(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), frameCut());
    DrawFrame(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), FrameFill(), line,
              frameCut());
}

// ---- Buttons ---------------------------------------------------------------------------

float Ease(ImGuiID id, float target) {
    ImGuiStorage* storage = ImGui::GetStateStorage();
    float* value = storage->GetFloatRef(id, target);
    if (!settings().animations) {
        *value = target;
        return target;
    }
    // Exponential approach: about 98% of the way in ds::kMotionNormal.
    const float rate = 1.0f - std::exp(-ImGui::GetIO().DeltaTime * 4.0f / ds::kMotionNormal);
    *value += (target - *value) * rate;
    if (std::fabs(target - *value) < 0.002f) *value = target;
    return *value;
}

bool Button(const char* label, const ImVec2& size) {
    // ImGui::Button lays out, handles input and draws the label with a clear frame; the eased frame goes behind it
    // on a lower draw channel.
    ImGuiStyle& style = ImGui::GetStyle();
    const ImVec4 rest = style.Colors[ImGuiCol_Button], hover = style.Colors[ImGuiCol_ButtonHovered],
                 press = style.Colors[ImGuiCol_ButtonActive];
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImDrawListSplitter splitter;
    splitter.Split(draw, 2);
    splitter.SetCurrentChannel(draw, 1);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, palette().buttonBorder);
    const bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    const ImGuiID id = ImGui::GetItemID();
    const bool active = ImGui::IsItemActive();
    const float h = Ease(id, ImGui::IsItemHovered() || active ? 1.0f : 0.0f);
    const float a = Ease(ImHashStr("press", 0, id), active ? 1.0f : 0.0f);
    const ImVec4 color = Mix(Mix(rest, hover, h), press, a);
    splitter.SetCurrentChannel(draw, 0);
    if (g_accentFill && palette().gradient.size() >= 2)
        FillAccent(draw, ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), style.FrameRounding, h, a);
    else
        draw->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(color),
                            style.FrameRounding);
    splitter.Merge(draw);
    return clicked;
}

namespace {
// Number fields: half the usual side padding and a 2 px gap before the step buttons.
struct NumberFieldStyle {
    // With step buttons, the field is never so narrow that four digits don't fit beside them.
    explicit NumberFieldStyle(bool steps) {
        const ImGuiStyle& st = ImGui::GetStyle();
        const float width = ImGui::CalcItemWidth();
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(st.FramePadding.x * 0.5f, st.FramePadding.y));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(Px(2), st.ItemInnerSpacing.y));
        if (steps) {
            const float least = ImGui::GetFrameHeight() * 2 + Px(2) * 2 + ImGui::CalcTextSize("0000").x +
                                ImGui::GetStyle().FramePadding.x * 2;
            ImGui::SetNextItemWidth(std::max(width, least));
        }
    }
    ~NumberFieldStyle() { ImGui::PopStyleVar(2); }
};
} // namespace

bool InputInt(const char* label, int* v, int step, int stepFast, ImGuiInputTextFlags flags) {
    NumberFieldStyle style(step > 0);
    return ImGui::InputInt(label, v, step, stepFast, flags);
}

bool InputFloat(const char* label, float* v, float step, float stepFast, const char* format,
                ImGuiInputTextFlags flags) {
    NumberFieldStyle style(step > 0.0f);
    return ImGui::InputFloat(label, v, step, stepFast, format, flags);
}

namespace {
// The number of a slider: text that turns into a field when it's clicked. `v` is a float or an int.
bool sliderNumber(ImGuiDataType type, void* v, const void* lo, const void* hi, const char* format, const ImRect& box,
                  const char* shown) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImGuiID id = window->GetID("##number");
    if (!ImGui::ItemAdd(box, id, &box, ImGuiItemFlags_Inputable)) return false;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    const bool hovered = ImGui::ItemHoverable(box, id, g.LastItemData.ItemFlags);
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
    const bool begin =
        (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left, ImGuiInputFlags_None, id)) || g.NavActivateId == id;
    const ImVec2 pad(Px(ds::kSpace1), (box.GetHeight() - ImGui::GetFontSize()) / 2);
    if (begin || ImGui::TempInputIsActive(id)) {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, pad);
        const char* typed = std::strchr(format, '%') ? format : type == ImGuiDataType_S32 ? "%d" : "%.2f";
        const bool changed = ImGui::TempInputScalar(box, id, "##number", type, v, typed, lo, hi);
        ImGui::PopStyleVar();
        return changed;
    }
    const Palette& p = palette();
    const float h = Ease(id, hovered ? 1.0f : 0.0f);
    ImDrawList* draw = window->DrawList;
    if (h > 0)
        draw->AddRectFilled(box.Min, box.Max, ImGui::GetColorU32(WithAlpha(p.surfaceHover, h)), Px(ds::kRadiusSm));
    ImGui::RenderNavCursor(box, id);
    draw->AddText(ImVec2(box.Max.x - pad.x - ImGui::CalcTextSize(shown).x, box.Min.y + pad.y),
                  ImGui::GetColorU32(Mix(p.textMuted, p.text, h)), shown);
    return false;
}

bool sliderLine(float* v, float lo, float hi, const char* format, ImGuiSliderFlags flags, const ImRect& box) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImGuiID id = window->GetID("##line");
    if (!ImGui::ItemAdd(box, id)) return false;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    const bool hovered = ImGui::ItemHoverable(box, id, g.LastItemData.ItemFlags);
    const bool clicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left, ImGuiInputFlags_None, id);
    if (clicked || g.NavActivateId == id) {
        if (clicked) ImGui::SetKeyOwner(ImGuiKey_MouseLeft, id);
        ImGui::SetActiveID(id, window);
        ImGui::SetFocusID(id, window);
        ImGui::FocusWindow(window);
        g.ActiveIdUsingNavDirMask |= (1 << ImGuiDir_Left) | (1 << ImGuiDir_Right);
    }
    const float knob = std::floor(box.GetHeight() / 2) - Px(1);
    ImRect grab;
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, knob * 2);
    const bool changed = ImGui::SliderBehavior(box, id, ImGuiDataType_Float, v, &lo, &hi, format,
                                               flags | ImGuiSliderFlags_AlwaysClamp, &grab);
    ImGui::PopStyleVar();
    if (changed) ImGui::MarkItemEdited(id);

    const Palette& p = palette();
    const float at = ImClamp((grab.Min.x + grab.Max.x) / 2, box.Min.x + knob, box.Max.x - knob);
    const float y = std::floor((box.Min.y + box.Max.y) / 2), half = Px(2);
    const float h = Ease(id, hovered || g.ActiveId == id ? 1.0f : 0.0f);
    ImDrawList* draw = window->DrawList;
    draw->AddRectFilled(ImVec2(box.Min.x, y - half), ImVec2(box.Max.x, y + half), ImGui::GetColorU32(p.borderStrong),
                        half);
    if (p.gradient.size() >= 2)
        FillAccent(draw, ImVec2(box.Min.x, y - half), ImVec2(at, y + half), half, h, 0);
    else
        draw->AddRectFilled(ImVec2(box.Min.x, y - half), ImVec2(at, y + half),
                            ImGui::GetColorU32(Mix(p.accent, p.accentHover, h)), half);
    if (h > 0) draw->AddCircleFilled(ImVec2(at, y), knob + Px(3), ImGui::GetColorU32(WithAlpha(p.accent, 0.25f * h)));
    draw->AddCircleFilled(ImVec2(at, y), knob, ImGui::GetColorU32(p.light ? p.accent : p.text));
    draw->AddCircle(ImVec2(at, y), knob, ImGui::GetColorU32(p.light ? p.surface : p.background), 0, Px(1));
    ImGui::RenderNavCursor(box, id);
    return changed;
}

// Both lines. `line` is moved by the handle, `v` by typing; true with *typed when it was typing.
bool sliderBoth(const char* label, ImGuiDataType type, void* v, const void* least, const void* most, const char* shown,
                const char* format, float* line, float lo, float hi, const char* lineFormat, ImGuiSliderFlags flags,
                bool* typed) {
    const float width = ImGui::CalcItemWidth(), text = ImGui::GetFontSize(), top = text + Px(2);
    ImGui::BeginGroup();
    ImGui::PushID(label);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float handle = std::max(Px(14), ImGui::GetFrameHeight() - top);
    ImGui::ItemSize(ImVec2(width, top + handle));
    // As wide as what it shows, with room to type a longer one.
    const float number =
        std::min(width * 0.7f, std::max(ImGui::CalcTextSize(shown).x, text * 1.6f) + Px(ds::kSpace1) * 2);
    const ImVec2 end(at.x + width, at.y + top);
    *typed = sliderNumber(type, v, least, most, format, ImRect(ImVec2(end.x - number, at.y), end), shown);
    const bool moved =
        sliderLine(line, lo, hi, lineFormat, flags, ImRect(ImVec2(at.x, end.y), ImVec2(end.x, end.y + handle)));
    const std::string name(label, ImGui::FindRenderedTextEnd(label));
    if (!name.empty()) {
        const float room = end.x - number - Px(ds::kSpace1);
        const bool cut = DrawFittedText(ImGui::GetWindowDrawList(), ImVec2(at.x, at.y + Px(1)), room,
                                        ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
        if (cut && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(at, ImVec2(room, end.y)))
            ShowTooltip(name.c_str());
    }
    ImGui::PopID();
    ImGui::EndGroup();
    return *typed || moved;
}
} // namespace

bool Slider(const char* label, float* v, float lo, float hi, const char* format, ImGuiSliderFlags flags) {
    if (ImGui::GetCurrentWindow()->SkipItems) return false;
    char shown[64];
    std::snprintf(shown, sizeof(shown), format, static_cast<double>(*v));
    bool typed = false;
    return sliderBoth(label, ImGuiDataType_Float, v, &lo, &hi, shown, format, v, lo, hi, format, flags, &typed);
}

bool Slider(const char* label, int* v, int lo, int hi, const char* format, ImGuiSliderFlags flags) {
    if (ImGui::GetCurrentWindow()->SkipItems) return false;
    char shown[64];
    std::snprintf(shown, sizeof(shown), format, *v);
    // A float moves along the line, so the handle reaches both ends.
    auto line = static_cast<float>(*v);
    bool typed = false;
    const bool changed = sliderBoth(label, ImGuiDataType_S32, v, &lo, &hi, shown, format, &line, static_cast<float>(lo),
                                    static_cast<float>(hi), "%.0f", flags, &typed);
    if (changed && !typed) *v = static_cast<int>(std::lround(line));
    return changed;
}

bool Selectable(const char* label, bool selected, ImGuiSelectableFlags flags, const ImVec2& size) {
    if ((flags & ImGuiSelectableFlags_SpanAllColumns) && ImGui::GetCurrentTable())
        return ImGui::Selectable(label, selected, flags, size);
    ImGuiStyle& style = ImGui::GetStyle();
    const ImVec4 header = style.Colors[ImGuiCol_Header], hover = style.Colors[ImGuiCol_HeaderHovered],
                 press = style.Colors[ImGuiCol_HeaderActive];
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImDrawListSplitter splitter;
    splitter.Split(draw, 2);
    splitter.SetCurrentChannel(draw, 1);
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0, 0, 0, 0));
    const bool clicked = ImGui::Selectable(label, selected, flags, size);
    ImGui::PopStyleColor(3);
    const ImGuiID id = ImGui::GetItemID();
    const bool active = ImGui::IsItemActive();
    const bool disabled = (flags & ImGuiSelectableFlags_Disabled) != 0;
    const float h = Ease(id, !disabled && (ImGui::IsItemHovered() || active) ? 1.0f : 0.0f);
    const float a = Ease(ImHashStr("press", 0, id), active ? 1.0f : 0.0f);
    const ImVec4 base = selected ? header : WithAlpha(hover, 0.0f);
    const ImVec4 color = Mix(Mix(base, hover, h), press, a);
    splitter.SetCurrentChannel(draw, 0);
    if (color.w > 0.0f)
        draw->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(color),
                            Px(ds::kRadiusSm));
    splitter.Merge(draw);
    return clicked;
}

bool Selectable(const char* label, bool* selected, ImGuiSelectableFlags flags, const ImVec2& size) {
    if (Selectable(label, *selected, flags, size)) {
        *selected = !*selected;
        return true;
    }
    return false;
}

bool PrimaryButton(const char* label, const ImVec2& size) {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Button, p.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, p.accentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, p.accentActive);
    ImGui::PushStyleColor(ImGuiCol_Text, p.onAccent);
    g_accentFill = true;
    const bool clicked = Button(label, size);
    g_accentFill = false;
    ImGui::PopStyleColor(4);
    return clicked;
}

bool DialogButtons(const char* okLabel, bool enabled, bool alsoOk) {
    ImGui::BeginDisabled(!enabled);
    const bool ok = PrimaryButton(okLabel) || alsoOk;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (Button("Cancel")) ImGui::CloseCurrentPopup();
    return ok;
}

bool DangerButton(const char* label, const ImVec2& size) {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Button, WithAlpha(p.danger, 0.20f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, WithAlpha(p.danger, 0.35f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, WithAlpha(p.danger, 0.50f));
    const bool clicked = Button(label, size);
    ImGui::PopStyleColor(3);
    return clicked;
}

void DrawCenteredIcon(const char* icon, const ImVec2& min, const ImVec2& max, ImU32 color) {
    unsigned int codepoint = 0;
    const int length = ImTextCharFromUtf8(&codepoint, icon, nullptr);
    const ImFontGlyph* glyph = ImGui::GetFontBaked()->FindGlyph(static_cast<ImWchar>(codepoint));
    if (glyph == nullptr) return;
    const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
    const ImVec2 pos(std::floor(center.x - (glyph->X0 + glyph->X1) * 0.5f + 0.5f),
                     std::floor(center.y - (glyph->Y0 + glyph->Y1) * 0.5f + 0.5f));
    ImGui::GetWindowDrawList()->AddText(pos, color, icon, icon + length);
}

bool IconOnlyButton(const char* icon, const char* id, ImVec2 size) {
    if (size.x <= 0) size.x = ImGui::GetFrameHeight();
    if (size.y <= 0) size.y = ImGui::GetFrameHeight();
    const bool clicked = Button(id, size);
    // GetColorU32 includes the style alpha, so disabled buttons dim their icon too.
    DrawCenteredIcon(icon, ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(ImGuiCol_Text));
    return clicked;
}

bool SmallIconButton(const char* icon, const char* id) {
    const float h = ImGui::GetFontSize();
    return IconOnlyButton(icon, id, ImVec2(h + ImGui::GetStyle().FramePadding.x, h));
}

bool IconButton(const char* icon, const char* tooltip, bool active) {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Button, active ? WithAlpha(p.accent, 0.22f) : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Text, active ? p.accent : p.textMuted);
    const bool clicked = IconOnlyButton(icon, (std::string("##") + icon).c_str());
    ImGui::PopStyleColor(2);
    Tooltip(tooltip);
    return clicked;
}

void UrlLink(const std::string& url, const char* tooltip) {
    ImGui::PushStyleColor(ImGuiCol_TextLink, palette().accent);
    if (ImGui::TextLink(url.c_str())) OpenExternal(url);
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    Tooltip(tooltip);
}

bool CopyButton(const char* id, const std::string& text, const char* tooltip) {
    ImGui::PushID(id);
    const bool clicked = IconButton(ICON_FA_COPY, tooltip);
    ImGui::PopID();
    if (clicked) {
        ImGui::SetClipboardText(text.c_str());
        Toast("Copied to clipboard", ToastKind::Success);
    }
    return clicked;
}

float SegmentedControlWidth(const char* const labels[], int count) {
    float width = 2.0f * static_cast<float>(count - 1); // the spacing below
    for (int i = 0; i < count; ++i) width += ButtonWidth(labels[i]);
    return width;
}

bool ThemeSwatches(const char* strId, std::string& id, const char* noneLabel) {
    const auto u32 = [](std::uint32_t c) {
        return IM_COL32(static_cast<int>((c >> 16) & 0xff), static_cast<int>((c >> 8) & 0xff),
                        static_cast<int>(c & 0xff), 255);
    };
    const float w = ImGui::GetFontSize() * 8.5f, h = ImGui::GetFontSize() * 2.6f;
    const float r = Px(ds::kRadiusMd);
    bool changed = false;
    ImGui::PushID(strId);
    const auto& list = dnd::themes();
    const int count = static_cast<int>(list.size()) + (noneLabel ? 1 : 0);
    for (int i = 0; i < count; ++i) {
        const dnd::ThemeDef* t = noneLabel ? (i == 0 ? nullptr : &list[static_cast<std::size_t>(i - 1)])
                                           : &list[static_cast<std::size_t>(i)];
        const std::string tid = t ? t->id : "";
        const char* name = t ? t->name : noneLabel;
        if (i) FlowSameLine(w);
        ImGui::PushID(i);
        const bool clicked = ImGui::InvisibleButton("##swatch", ImVec2(w, h));
        ImGui::PopID();
        const bool hovered = ImGui::IsItemHovered();
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const Palette& p = palette();
        if (t) {
            draw->AddRectFilled(a, b, u32(t->bg), r);
            // A panel strip and the accent, as the theme draws them.
            draw->AddRectFilled(ImVec2(a.x + h * 0.25f, a.y + h * 0.25f), ImVec2(a.x + h * 0.75f, b.y - h * 0.25f),
                                u32(t->surface), Px(ds::kRadiusSm));
            const ImVec2 dot(a.x + h * 0.5f, a.y + h * 0.5f);
            const float rad = h * (t->gradient.empty() ? 0.14f : 0.18f);
            if (t->gradient.empty()) {
                draw->AddCircleFilled(dot, rad, u32(t->accent));
            } else { // gradient themes (#471): the dot sweeps through the stops
                std::vector<ImU32> stops;
                stops.reserve(t->gradient.size());
                for (const std::uint32_t c : t->gradient) stops.push_back(u32(c));
                const int first = draw->VtxBuffer.Size;
                draw->AddCircleFilled(dot, rad, IM_COL32_WHITE, 32);
                ShadeGradient(draw, first, dot.x - rad, dot.x + rad, stops);
            }
        } else {
            draw->AddRectFilled(a, b, ImGui::GetColorU32(p.surfaceRaised), r);
        }
        const ImU32 textColor = t ? u32(t->text) : ImGui::GetColorU32(p.text);
        const float textX = a.x + (t ? h * 0.95f : h * 0.3f);
        DrawFittedText(draw, ImVec2(textX, a.y + (h - ImGui::GetFontSize()) * 0.5f), b.x - h * 0.2f, textColor, name);
        const bool selected = id == tid;
        if (selected)
            draw->AddRect(a, b, ImGui::GetColorU32(p.accent), r, 0, Px(2.5f));
        else
            draw->AddRect(a, b, ImGui::GetColorU32(hovered ? p.borderStrong : p.border), r, 0, Px(1.0f));
        if (hovered) Tooltip(name);
        if (clicked && !selected) {
            id = tid;
            changed = true;
        }
    }
    ImGui::PopID();
    return changed;
}

bool FrameSwatches(const char* strId, std::string& id) {
    const float w = ImGui::GetFontSize() * 8.5f, h = ImGui::GetFontSize() * 2.4f;
    bool changed = false;
    ImGui::PushID(strId);
    const std::string keep = g_frameStyle;
    int i = 0;
    for (const auto& f : dnd::frames()) {
        if (i) FlowSameLine(w);
        ImGui::PushID(i++);
        const bool clicked = ImGui::InvisibleButton("##frame", ImVec2(w, h));
        ImGui::PopID();
        const bool hovered = ImGui::IsItemHovered(), selected = id == f.id;
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const Palette& p = palette();
        g_frameStyle = f.id;
        DrawFrame(draw, a, b, ImGui::GetColorU32(hovered ? p.surfaceHover : p.surfaceRaised),
                  ImGui::GetColorU32(p.borderStrong), frameCut());
        g_frameStyle = keep;
        const std::string label = selected ? std::string(ICON_FA_CHECK " ") + f.name : std::string(f.name);
        const float tw = std::min(ImGui::CalcTextSize(label.c_str()).x, w - Px(16.0f));
        DrawFittedText(draw, ImVec2(a.x + (w - tw) * 0.5f, a.y + (h - ImGui::GetFontSize()) * 0.5f), b.x - Px(8.0f),
                       ImGui::GetColorU32(selected ? p.accent : p.text), label.c_str());
        if (hovered) Tooltip(f.name);
        if (clicked && !selected) {
            id = f.id;
            changed = true;
        }
    }
    ImGui::PopID();
    return changed;
}

bool SegmentedControl(const char* id, const char* const labels[], int count, int* index, float width) {
    const Palette& p = palette();
    ImGui::PushID(id);
    bool changed = false;
    const float spacing = 2.0f;
    float segment = 0.0f;
    if (width < 0.0f) width = ImGui::GetContentRegionAvail().x;
    if (width > 0.0f) segment = (width - spacing * (count - 1)) / count;

    // Tight between segments, the usual gap below (a 0 here left no room before the next row).
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, ImGui::GetStyle().ItemSpacing.y));
    // Narrow segments give up their padding before their labels are cut off.
    ImVec2 padding = ImGui::GetStyle().FramePadding;
    for (int i = 0; i < count && segment > 0.0f; ++i)
        padding.x = std::clamp((segment - ImGui::CalcTextSize(labels[i], nullptr, true).x) / 2, 2.0f, padding.x);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, padding);
    for (int i = 0; i < count; ++i) {
        // Sized to their labels, the segments go on to a new line when the row is full (zoomed in, a narrow window).
        if (i > 0) {
            if (segment > 0.0f)
                ImGui::SameLine();
            else
                FlowSameLine(ButtonWidth(labels[i]));
        }
        const bool selected = *index == i;
        const ImVec4 idle = ImGui::GetStyleColorVec4(ImGuiCol_Button);
        const ImVec4 hover = ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered);
        ImGui::PushStyleColor(ImGuiCol_Button, selected ? p.accent : idle);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, selected ? p.accentHover : hover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, selected ? p.accentActive : hover);
        ImGui::PushStyleColor(ImGuiCol_Text, selected ? p.onAccent : p.text);
        ImGui::PushID(i);
        g_accentFill = selected;
        const bool pressed = Button(labels[i], ImVec2(segment, 0));
        g_accentFill = false;
        if (pressed && !selected) {
            *index = i;
            changed = true;
        }
        ImGui::PopID();
        ImGui::PopStyleColor(4);
    }
    ImGui::PopStyleVar(2);
    ImGui::PopID();
    return changed;
}

// ---- Display ---------------------------------------------------------------------------

void BigResult(const char* id, int value, const char* prefix, float scale, const ImVec4* color) {
    struct Anim {
        int from = 0, to = 0;
        double start = -10.0;
    };
    static std::unordered_map<ImGuiID, Anim> anims;
    const ImGuiID key = ImGui::GetID(id);
    Anim& a = anims[key];
    const double now = ImGui::GetTime();
    if (a.to != value) {
        a.from = a.start < 0.0 ? value : a.to; // no animation the first time a value is shown
        a.to = value;
        a.start = now;
    }
    constexpr double kDuration = 0.28;
    double t = settings().animations ? std::clamp((now - a.start) / kDuration, 0.0, 1.0) : 1.0;
    t = 1.0 - std::pow(1.0 - t, 3.0); // ease-out cubic
    const int shown = static_cast<int>(std::lround(a.from + (a.to - a.from) * t));

    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%s%d", prefix ? prefix : "", shown);
    ScopedFont font(fonts().heading, scale);
    ImGui::TextColored(color ? *color : palette().text, "%s", buffer);
}

void SourceText(const std::string& source, const ImVec4& color) {
    const std::string brew = dnd::homebrewTitle(source);
    if (brew.empty()) {
        ImGui::TextColored(color, "%s", source.c_str());
        return;
    }
    ImGui::TextColored(palette().accent, ICON_FA_FLASK " %s", source.c_str());
    Tooltip(("Homebrew: " + brew).c_str());
}

float SourceTextWidth(const std::string& source) {
    return ImGui::CalcTextSize(dnd::homebrewTitle(source).empty() ? source.c_str()
                                                                  : (ICON_FA_FLASK " " + source).c_str())
        .x;
}

void HomebrewMark(const std::string& source) {
    const std::string brew = dnd::homebrewTitle(source);
    if (brew.empty()) return;
    ImGui::SameLine();
    Chip(ICON_FA_FLASK " Homebrew", palette().accent);
    Tooltip(brew.c_str());
}

bool Chip(const char* text, const ImVec4& color, bool closable, bool* closed) {
    ImGui::PushID(text);
    const float padX = ImGui::GetFontSize() * 0.6f, padY = ImGui::GetFontSize() * 0.18f;
    const char* textEnd = ImGui::FindRenderedTextEnd(text); // hide "##id" suffixes
    const ImVec2 textSize = ImGui::CalcTextSize(text, textEnd);
    const float closeWidth = closable ? ImGui::GetFontSize() * 1.1f : 0.0f;
    const ImVec2 size(textSize.x + padX * 2 + closeWidth, textSize.y + padY * 2);
    // On a line whose text is aligned to frames (next to buttons), move down so the chip's text
    // sits on the same baseline as the text around it.
    const float shift = ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset - padY;
    if (shift > 0) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + shift);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##chip", size);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    dl->AddRectFilled(pos, max, U32(WithAlpha(color, hovered ? 0.30f : 0.18f)), size.y * 0.5f);
    dl->AddRect(pos, max, U32(WithAlpha(color, 0.55f)), size.y * 0.5f);
    dl->AddText(ImVec2(pos.x + padX, pos.y + padY), U32(color), text, textEnd);
    if (closable) {
        const ImVec2 xPos(pos.x + padX + textSize.x + ImGui::GetFontSize() * 0.3f, pos.y + padY);
        const bool overX = hovered && ImGui::GetIO().MousePos.x >= xPos.x - 2.0f;
        dl->AddText(xPos, U32(overX ? palette().text : WithAlpha(color, 0.8f)), ICON_FA_XMARK);
        if (clicked && overX && closed) *closed = true;
    }
    ImGui::PopID();
    return clicked;
}

void StatTile(const char* id, const char* label, const char* value, const char* sublabel, const ImVec2& size,
              bool highlighted, TileShape shape) {
    const Palette& p = palette();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    const ImU32 edge = highlighted ? U32(p.accent) : FrameLine();
    if (shape == TileShape::Framed) {
        DrawFrame(dl, pos, max, U32(p.surfaceRaised), edge, ImGui::GetFontSize() * 0.45f);
    } else if (shape == TileShape::Shield) {
        // Flat top with a small peak, straight sides, curving to a point at the bottom.
        const float w = size.x, h = size.y, cx = pos.x + w / 2;
        const auto path = [&] {
            dl->PathLineTo(ImVec2(pos.x + w * 0.04f, pos.y + h * 0.10f));
            dl->PathLineTo(ImVec2(cx, pos.y + h * 0.02f));
            dl->PathLineTo(ImVec2(max.x - w * 0.04f, pos.y + h * 0.10f));
            dl->PathLineTo(ImVec2(max.x - w * 0.04f, pos.y + h * 0.52f));
            dl->PathBezierCubicCurveTo(ImVec2(max.x - w * 0.04f, pos.y + h * 0.80f),
                                       ImVec2(cx + w * 0.2f, max.y - h * 0.06f), ImVec2(cx, max.y - h * 0.01f));
            dl->PathBezierCubicCurveTo(ImVec2(cx - w * 0.2f, max.y - h * 0.06f),
                                       ImVec2(pos.x + w * 0.04f, pos.y + h * 0.80f),
                                       ImVec2(pos.x + w * 0.04f, pos.y + h * 0.52f));
        };
        path();
        dl->PathFillConvex(U32(p.surfaceRaised));
        path();
        dl->PathStroke(edge, ImDrawFlags_Closed, 1.5f);
    } else {
        dl->AddRectFilled(pos, max, U32(p.surfaceRaised), 8.0f);
        dl->AddRect(pos, max, U32(highlighted ? p.accent : WithAlpha(p.border, 0.7f)), 8.0f, 0,
                    highlighted ? 2.0f : 1.0f);
    }

    const float base = ImGui::GetStyle().FontSizeBase;
    auto centered = [&](ImFont* font, float sizeMul, float y, const char* text, const ImVec4& c) {
        ImGui::PushFont(font, base * sizeMul);
        const ImVec2 ts = ImGui::CalcTextSize(text);
        dl->AddText(ImVec2(pos.x + (size.x - ts.x) * 0.5f, y), U32(c), text);
        ImGui::PopFont();
    };
    centered(fonts().ui, 0.85f, pos.y + size.y * 0.08f, label, p.textMuted);
    centered(fonts().heading, 2.1f, pos.y + size.y * 0.28f, value, p.text);
    if (sublabel) centered(fonts().ui, 0.95f, pos.y + size.y * 0.72f, sublabel, p.accent);
}

int HpBar(const char* id, int hp, int maxHp, float barWidth, bool quickButtons, int tempHp) {
    const Palette& p = palette();
    ImGui::PushID(id);
    tempHp = std::max(0, tempHp);
    // With temp HP the bar holds HP + temp when that's more than the maximum.
    const int scale = std::max(maxHp, std::max(0, hp) + tempHp);
    const float health = maxHp > 0 ? std::clamp(static_cast<float>(hp) / maxHp, 0.0f, 1.0f) : 0.0f;
    const float fraction = scale > 0 ? std::clamp(static_cast<float>(hp) / scale, 0.0f, 1.0f) : 0.0f;
    const float tempFraction = scale > 0 ? std::clamp(static_cast<float>(tempHp) / scale, 0.0f, 1.0f - fraction) : 0.0f;
    const ImVec4 color = health > 0.5f ? p.success : health > 0.25f ? p.warning : p.danger;
    char label[40];
    if (tempHp > 0)
        std::snprintf(label, sizeof(label), "%d / %d +%d", hp, maxHp, tempHp);
    else
        std::snprintf(label, sizeof(label), "%d / %d", hp, maxHp);
    // The quick buttons' row: a gap after the bar, four buttons 2 em wide, 2 px apart. Short of room the bar gives way
    // (down to 6 em), then the buttons go under it.
    const float em = ImGui::GetFontSize();
    const float buttonsWidth = em * 0.6f + em * 2.0f * 4 + 2.0f * 3;
    if (quickButtons) barWidth = std::max(std::min(barWidth, ImGui::GetContentRegionAvail().x - buttonsWidth), em * 6);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, WithAlpha(p.background, 0.8f));
    // Gradient themes (#471): a healthy bar sweeps through the stops (spread over the whole bar, so the colors
    // reached say how full it is); low and critical keep their warning colors.
    const bool gradient = health > 0.5f && p.gradient.size() >= 2;
    if (gradient) ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0, 0, 0, 0));
    ImGui::ProgressBar(fraction, ImVec2(barWidth, ImGui::GetFrameHeight()), "");
    if (gradient) {
        ImGui::PopStyleColor();
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        const float inset = ImGui::GetStyle().FrameBorderSize;
        const ImVec2 fa(lo.x + inset, lo.y + inset), fb(hi.x - inset, hi.y - inset);
        const float end = fa.x + (fb.x - fa.x) * fraction;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (end > fa.x) {
            dl->PushClipRect(fa, ImVec2(end, fb.y), true);
            FillAccent(dl, fa, fb, ImGui::GetStyle().FrameRounding);
            dl->PopClipRect();
        }
    }
    ImGui::PopStyleColor(2);
    if (tempHp > 0) ui::Tooltip((std::to_string(tempHp) + " temporary hit points (damage takes them first)").c_str());
    // The label, centred: dark where it sits on the bright fill, light over the empty part.
    {
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        const ImVec2 text = ImGui::CalcTextSize(label);
        const ImVec2 at(std::floor((lo.x + hi.x - text.x) * 0.5f), std::floor((lo.y + hi.y - text.y) * 0.5f));
        const float hpX = lo.x + (hi.x - lo.x) * fraction;
        const float fillX = lo.x + (hi.x - lo.x) * (fraction + tempFraction);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        // Not by color alone (#409): diagonal stripes on the fill below half HP, twice as dense at a quarter or less.
        if (health <= 0.5f && hpX > lo.x + 1) {
            const float gap = ImGui::GetFontSize() * (health > 0.25f ? 0.6f : 0.3f), h = hi.y - lo.y;
            dl->PushClipRect(lo, ImVec2(hpX, hi.y), true);
            for (float x = lo.x - h; x < hpX; x += gap)
                dl->AddLine(ImVec2(x, hi.y), ImVec2(x + h, lo.y), IM_COL32(0, 0, 0, 70), 1.5f);
            dl->PopClipRect();
        }
        if (tempFraction > 0) { // the temp HP segment, after the fill
            const float pad = ImGui::GetStyle().FrameBorderSize;
            dl->AddRectFilled(ImVec2(hpX, lo.y + pad), ImVec2(fillX, hi.y - pad), ImGui::GetColorU32(p.info));
        }
        IgnoreOverflowIn(lo.x, lo.y, hi.x, hi.y); // the label is split in two colours at the fill on purpose
        dl->PushClipRect(lo, ImVec2(fillX, hi.y), true);
        // On the fill: dark text on a bright fill, white on a dark one (the light theme's deeper colors).
        const float luma = 0.2126f * color.x + 0.7152f * color.y + 0.0722f * color.z;
        dl->AddText(at, ImGui::GetColorU32(luma > 0.45f ? ImVec4(0.07f, 0.06f, 0.05f, 1.0f) : ImVec4(1, 1, 1, 1)),
                    label);
        dl->PopClipRect();
        dl->PushClipRect(ImVec2(fillX, lo.y), hi, true);
        dl->AddText(at, ImGui::GetColorU32(p.text), label);
        dl->PopClipRect();
    }

    int delta = 0;
    if (!quickButtons) {
        ImGui::PopID();
        return 0;
    }
    const int steps[] = {-5, -1, 1, 5};
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2, 0));
    for (int step : steps) {
        if (step == steps[0])
            FlowSameLine(buttonsWidth - em * 0.6f, em * 0.6f); // a gap after the bar
        else
            ImGui::SameLine(0, 2.0f);
        char text[8];
        std::snprintf(text, sizeof(text), "%+d", step);
        ImGui::PushStyleColor(ImGuiCol_Text, step < 0 ? p.danger : p.success);
        if (Button(text, ImVec2(ImGui::GetFontSize() * 2.0f, 0))) delta = step;
        ImGui::PopStyleColor();
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
    return delta;
}

bool EmptyState(const char* icon, const char* message, const char* actionLabel) {
    const Palette& p = palette();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize()));
    {
        ScopedFont font(nullptr, 2.4f);
        const float w = ImGui::CalcTextSize(icon).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (width - w) * 0.5f);
        ImGui::TextColored(WithAlpha(p.textMuted, 0.6f), "%s", icon);
    }
    const float tw = std::min(ImGui::CalcTextSize(message).x, width);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (width - tw) * 0.5f);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + tw);
    ImGui::TextColored(p.textMuted, "%s", message);
    ImGui::PopTextWrapPos();
    bool clicked = false;
    if (actionLabel) {
        const float bw = ImGui::CalcTextSize(actionLabel).x + ImGui::GetStyle().FramePadding.x * 2;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (width - bw) * 0.5f);
        clicked = PrimaryButton(actionLabel);
    }
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize()));
    return clicked;
}

bool SearchBox(const char* id, std::string& query, const char* hint, float width) {
    ImGui::SetNextItemWidth(width);
    const std::string fullHint = std::string(ICON_FA_MAGNIFYING_GLASS "  ") + hint;
    return ImGui::InputTextWithHint(id, fullHint.c_str(), &query);
}

bool SearchCombo(const char* id, const std::vector<std::string>& items, int* index, const char* noneLabel,
                 float width) {
    static std::string query; // only one combo is open at a time
    const int count = static_cast<int>(items.size());
    const bool valid = *index >= 0 && *index < count;
    const char* preview = valid ? items[static_cast<std::size_t>(*index)].c_str() : (noneLabel ? noneLabel : "");
    if (width > 0.0f) ImGui::SetNextItemWidth(width);
    if (!ImGui::BeginCombo(id, preview, ImGuiComboFlags_HeightLarge)) return false;
    const bool appearing = ImGui::IsWindowAppearing();
    if (appearing) {
        query.clear();
        ImGui::SetKeyboardFocusHere();
    }
    SearchBox("##search", query, "Search...");
    const bool submitted = (ImGui::IsItemActive() || ImGui::IsItemDeactivated()) && // Enter lets go of the field
                           (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
    bool changed = false;
    int first = -2; // first visible entry (-1 = noneLabel)
    if (noneLabel && query.empty()) {
        first = -1;
        if (Selectable(noneLabel, *index < 0)) {
            changed = *index >= 0;
            *index = -1;
        }
    }
    // Entries starting with the query come first, then the ones containing it.
    const std::string lowered = dnd::toLower(query);
    for (int pass = 0; pass < (query.empty() ? 1 : 2); ++pass)
        for (int i = 0; i < count; ++i) {
            const std::string& item = items[static_cast<std::size_t>(i)];
            if (!query.empty()) {
                const auto at = dnd::toLower(item).find(lowered);
                if (at == std::string::npos || (pass == 0) != (at == 0)) continue;
            }
            if (first == -2) first = i;
            const bool selected = i == *index;
            if (Selectable(item.c_str(), selected)) {
                changed = !selected;
                *index = i;
            }
            if (selected && appearing) ImGui::SetScrollHereY();
        }
    if (first == -2) ImGui::TextDisabled("No matches");
    if (submitted && first != -2) {
        changed = first != *index;
        *index = first;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndCombo();
    return changed;
}

// ---- Confirm dialog ---------------------------------------------------------------------

namespace {
struct ConfirmRequest {
    std::string title, message, confirmLabel;
    std::function<void()> onConfirm;
    bool pending = false;
};
ConfirmRequest& confirmRequest() {
    static ConfirmRequest r;
    return r;
}
} // namespace

void RequestConfirm(const std::string& title, const std::string& message, const std::string& confirmLabel,
                    std::function<void()> onConfirm) {
    confirmRequest() = {title, message, confirmLabel, std::move(onConfirm), true};
}

void DrawConfirmDialog() {
    ConfirmRequest& r = confirmRequest();
    const char* popupId = "##confirm_dialog";
    if (r.pending) {
        ImGui::OpenPopup(popupId);
        r.pending = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 24, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20, 18));
    if (ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize)) {
        {
            ScopedFont font(fonts().heading, 1.2f);
            ImGui::TextColored(palette().danger, ICON_FA_TRIANGLE_EXCLAMATION);
            ImGui::SameLine();
            ImGui::TextUnformatted(r.title.c_str());
        }
        ImGui::Spacing();
        ImGui::TextWrapped("%s", r.message.c_str());
        ImGui::Spacing();
        ImGui::Spacing();
        // Both buttons as wide as the wider label (at least 7 em), on the right (#312).
        const float bw =
            std::max({ImGui::GetFontSize() * 7, ButtonWidth("Cancel"), ButtonWidth(r.confirmLabel.c_str())});
        BeginRightAligned("confirm_buttons");
        if (Button("Cancel", ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (DangerButton(r.confirmLabel.c_str(), ImVec2(bw, 0))) {
            if (r.onConfirm) r.onConfirm();
            ImGui::CloseCurrentPopup();
        }
        EndRightAligned();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

} // namespace MyApp::ui

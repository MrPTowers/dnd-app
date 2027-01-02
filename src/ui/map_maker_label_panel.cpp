// The map maker's label options (#261): the styles to place, and the selected label's text, font, shape and note.

#include "core/text.h"
#include "ui/application.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>

namespace MyApp::mm {

namespace {

constexpr float kDegrees = 57.2957795f;

// Text in one of the map's fonts, fitted into a box: at its left, or in its middle.
void drawSample(State& s, const std::string& text, const std::string& font, const ImVec2& at, const ImVec2& end,
                ImU32 color, bool middle) {
    dnd::MapLabel l;
    l.text = text;
    l.font = font;
    l.size = static_cast<double>(end.y - at.y) * 0.8;
    l.outlineWide = 0;
    const double wide = dnd::labelLine(l).long_, room = static_cast<double>(end.x - at.x);
    if (wide > room) l.size *= room / wide;
    l.x = middle ? room / 2 : std::min(wide, room) / 2;
    l.y = static_cast<double>(end.y - at.y) / 2;
    l.color = (color & 255) << 16 | (color & 0xff00) | (color >> 16 & 255);
    drawLetters(s, View{at, 1}, dnd::labelLetters(l, dnd::PaintLook::Painted));
}

void drawStyles(State& s) {
    const Palette& p = palette();
    const float gap = Px(ds::kSpace2), w = std::floor((ImGui::GetContentRegionAvail().x - gap) / 2),
                h = ImGui::GetFrameHeight() * 1.25f;
    int n = 0;
    for (const dnd::LabelStyle& style : dnd::labelStyles()) {
        if (n++ % 2) ImGui::SameLine(0, gap);
        ImGui::PushID(style.id);
        const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + w, at.y + h);
        const bool clicked = ImGui::InvisibleButton("##style", ImVec2(w, h));
        const bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused(), on = s.labelStyle == style.id;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(at, end, ImGui::GetColorU32(over ? p.surfaceHover : p.surfaceRaised), Px(ds::kRadiusSm));
        dl->AddRect(at, end, ImGui::GetColorU32(on ? p.accent : p.border), Px(ds::kRadiusSm), 0, on ? 3.0f : 1.0f);
        drawSample(s, style.name, style.font, ImVec2(at.x + 8, at.y + 3), ImVec2(end.x - 8, end.y - 3),
                   ImGui::GetColorU32(p.text), true);
        if (clicked) {
            chooseLabel(s, -1);
            s.labelStyle = on ? "" : style.id;
        }
        ImGui::PopID();
    }
}

void drawChosen(State& s) {
    Editor& e = s.ed;
    dnd::MapLabel& l = e.map.labels[static_cast<std::size_t>(e.label)];
    const auto change = [&](const auto& set) {
        const bool within = e.changing;
        beginChange(e);
        set();
        if (!within) endChange(e);
    };
    ImGui::PushID(e.label);
    if (e.typeLabel) ImGui::SetKeyboardFocusHere();
    const std::string was = l.text;
    // A new one's stand-in name is selected, so typing takes its place.
    const auto select = [](ImGuiInputTextCallbackData* data) {
        if (bool& fresh = *static_cast<bool*>(data->UserData); fresh) {
            data->SelectAll();
            fresh = false;
        }
        return 0;
    };
    const bool edited = ImGui::InputTextMultiline(
        "##text", &l.text, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 2 + ImGui::GetStyle().FramePadding.y * 2.5f),
        ImGuiInputTextFlags_CtrlEnterForNewLine | ImGuiInputTextFlags_CallbackAlways, select, &e.typeLabel);
    ui::Tooltip("Enter when it's done, Ctrl+Enter for another line");
    if (ImGui::IsItemActivated() || (edited && !e.changing)) { // the step begins with what was there
        const std::string now = std::exchange(l.text, was);
        beginChange(e);
        l.text = now;
    }
    if (ImGui::IsItemDeactivated()) endChange(e);

    std::vector<const char*> names;
    int style = 0;
    for (const dnd::LabelStyle& st : dnd::labelStyles()) {
        if (l.style == st.id) style = static_cast<int>(names.size());
        names.push_back(st.name);
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::Combo("##style", &style, names.data(), static_cast<int>(names.size())))
        change([&] {
            dnd::MapLabel n = dnd::newLabel(dnd::labelStyles()[static_cast<std::size_t>(style)].id);
            n.text = l.text, n.x = l.x, n.y = l.y, n.turn = l.turn, n.bend = l.bend, n.note = l.note;
            l = n;
        });
    ui::Tooltip("Its style: gives it that style's font, size, spacing and colors");
    std::string font = l.font;
    if (fontChoice(s, "##font", font)) change([&] { l.font = font; });
    asOneStep(e, [&] {
        auto size = static_cast<float>(l.size);
        if (slider("Size", "##size", &size, static_cast<float>(dnd::kSmallestLabel),
                   static_cast<float>(dnd::kLargestLabel), "%.0f px", ImGuiSliderFlags_Logarithmic)) {
            beginChange(e);
            l.size = static_cast<double>(size);
        }
    });
    asOneStep(e, [&] {
        auto spacing = static_cast<float>(l.spacing * 100);
        if (slider("Spacing", "##spacing", &spacing, static_cast<float>(dnd::kLeastSpacing * 100), 200, "%.0f%%")) {
            beginChange(e);
            l.spacing = static_cast<double>(spacing) / 100;
        }
    });
    asOneStep(e, [&] {
        float bend = static_cast<float>(l.bend) * kDegrees;
        const auto most = static_cast<float>(dnd::kMostBend) * kDegrees;
        if (slider("Bend", "##bend", &bend, -most, most, "%.0f°")) {
            beginChange(e);
            l.bend = std::fabs(bend) < 2 ? 0 : static_cast<double>(bend / kDegrees);
        }
    });
    asOneStep(e, [&] {
        float turn = static_cast<float>(std::remainder(l.turn, 6.28318530718)) * kDegrees;
        if (slider("Turn", "##turn", &turn, -180, 180, "%.0f°")) {
            beginChange(e);
            l.turn = static_cast<double>(turn / kDegrees);
        }
    });
    const dnd::PaintLook look = e.map.paint.look;
    dnd::MapLabel usual = l;
    usual.color.reset();
    usual.outline.reset();
    std::uint32_t color = dnd::labelColor(l, look), outline = dnd::labelOutline(l, look);
    if (const std::uint32_t own = dnd::labelColor(usual, look); colorChoice(s, "##color", color, own))
        change([&] { l.color = color == own ? std::nullopt : std::optional(color); });
    asOneStep(e, [&] {
        auto wide = static_cast<float>(l.outlineWide);
        if (slider("Outline", "##outline", &wide, 0, static_cast<float>(dnd::kWidestOutline), "%.0f")) {
            beginChange(e);
            l.outlineWide = static_cast<int>(std::lround(wide));
        }
    });
    if (l.outlineWide > 0) {
        static const char* const kEdges[] = {"Soft glow", "Hard outline"};
        int edge = l.glow ? 0 : 1;
        if (ui::SegmentedControl("##edge", kEdges, 2, &edge, ImGui::GetContentRegionAvail().x))
            change([&] { l.glow = edge == 0; });
        if (const std::uint32_t own = dnd::labelOutline(usual, look);
            colorChoice(s, "##outlinecolor", outline, own, "Outline color"))
            change([&] { l.outline = outline == own ? std::nullopt : std::optional(outline); });
    }

    ui::SectionLabel("Its note");
    std::string note = l.note;
    NotePickerOptions fits;
    if (isCity(s))
        fits.types = {"district", "building", "landmark"};
    else if (l.style == "city" || l.style == "town")
        fits.types = {"settlement"};
    else if (l.style == "sea" || l.style == "river" || l.style == "mountains")
        fits.types = {"natural-feature", "landmark"};
    else if (l.style == "title")
        fits.types = {"landmass"};
    else
        fits.types = {"region", "nation", "landmass", "natural-feature"};
    fits.name = l.text;
    fits.in = [&s, &l] { return noteAround(s, l.x, l.y); };
    if (noteChoice(s, "##note", note, fits)) change([&] { l.note = note; });
    ui::Tooltip("A label with a note becomes a place on the map when you publish it");
    if (std::string city = l.city;
        !isCity(s) && (l.style == "city" || l.style == "town") && cityChoice(s, l.note, city))
        change([&] { l.city = city; });

    ImGui::Spacing();
    const auto button = [](const char* icon, const char* tip) {
        ui::FlowSameLine(ImGui::GetFrameHeight(), Px(ds::kSpace1));
        return ui::IconButton(icon, tip);
    };
    const bool copy = ui::IconButton(ICON_FA_CLONE, "Another one like it (Ctrl+D)"),
               gone = button(ICON_FA_TRASH, "Delete (Del)");
    ui::FlowSameLine(ImGui::GetFontSize(), Px(ds::kSpace1));
    ui::HelpMarker("Drag a label to move it. The round handle above it bends it, those at its ends stretch and turn it "
                   "(Shift: in steps), and the square one changes its size.");
    ImGui::PopID();
    if (copy) {
        copyLabel(s);
        pasteLabel(s);
    } else if (gone)
        deleteLabel(s);
}

} // namespace

bool fontChoice(State& s, const char* id, std::string& font) {
    const auto& fonts = dnd::mapFonts();
    const auto now = std::find_if(fonts.begin(), fonts.end(), [&](const dnd::MapFont& f) { return font == f.id; });
    bool changed = false;
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, ImGui::GetFrameHeight() * 16));
    if (!ImGui::BeginCombo(id, now == fonts.end() ? fonts.front().name : now->name)) return false;
    for (const dnd::MapFont& f : fonts) { // each in its own letters
        const float h = ImGui::GetFrameHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float w = std::max(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 10);
        ImGui::PushID(f.id);
        if (ui::Selectable("##font", font == f.id, 0, ImVec2(0, h))) {
            changed = font != f.id;
            font = f.id;
        }
        ImGui::PopID();
        drawSample(s, f.name, f.id, ImVec2(at.x + 4, at.y + 1), ImVec2(at.x + w - 4, at.y + h - 1),
                   ImGui::GetColorU32(palette().text), false);
    }
    ImGui::EndCombo();
    return changed;
}

void drawLabelPanel(State& s) {
    Editor& e = s.ed;
    if (e.label >= static_cast<int>(e.map.labels.size())) e.label = -1;
    ui::SectionLabel("Add a label");
    drawStyles(s);
    if (e.label >= 0) {
        ui::SectionLabel("Selected label");
        drawChosen(s);
    } else
        ui::WrapText(palette().textMuted, s.labelStyle.empty()
                                              ? "Choose a style and click on the map, or click a label to change it."
                                              : "Click on the map where its middle goes, then type the name.");
}

} // namespace MyApp::mm

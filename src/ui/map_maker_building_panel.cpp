// The options of the Buildings tool of a city map (#263).

#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>

#include <algorithm>
#include <string>

namespace MyApp::mm {

namespace {

// What the rows and blocks are made of.
void rowOptions(State& s) {
    const Palette& p = palette();
    const auto& all = dnd::neighborhoods();
    fillNeighborhoods(s);
    ui::SectionLabel("Neighborhood");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##neighborhood", all[static_cast<std::size_t>(s.neighborhood)].name)) {
        for (std::size_t i = 0; i < all.size(); ++i)
            if (ui::Selectable(all[i].name, static_cast<int>(i) == s.neighborhood))
                s.neighborhood = static_cast<int>(i);
        ImGui::EndCombo();
    }
    const auto now = static_cast<std::size_t>(s.neighborhood);
    const bool metres = s.ed.map.scale.unit == "m";
    const float per = metres ? 0.4572f : 1.5f; // for one unit of a building
    float gap = s.gaps[now] * per;
    if (slider("Space between", "##gap", &gap, 0, 40 * per, metres ? "%.1f m" : "%.0f ft")) s.gaps[now] = gap / per;
    sizeSlider(&s.buildSize, "100% is as large as the map's scale says. [ and ] make them smaller and larger");
    if (ui::Button(ICON_FA_SHUFFLE "  Another mix")) ++s.houseSeed;
    ui::Tooltip("The same buildings in another order (R)");
    std::vector<std::string> usual;
    for (const auto& [id, often] : all[now].kinds) usual.push_back(id);
    auto& ticked = s.ticked[now];
    if (!std::is_permutation(usual.begin(), usual.end(), ticked.begin(), ticked.end()) ||
        std::abs(s.gaps[now] - static_cast<float>(all[now].gap)) > 0.01f) {
        if (ui::Button(ICON_FA_ROTATE_LEFT "  As it was")) {
            ticked = usual;
            s.gaps[now] = static_cast<float>(all[now].gap);
        }
    }
    if (ticked.empty()) ui::WrapText(p.warning, "Choose one or more to fill with.");
    const Catalog c = rowCatalog(s);
    drawMix(s, c);
}

} // namespace

Catalog rowCatalog(State& s) {
    fillNeighborhoods(s);
    const auto now = static_cast<std::size_t>(s.neighborhood);
    Catalog c = buildingCatalog(s);
    c.title = "Buildings in it";
    c.all = "Choose buildings";
    std::vector<CatalogGroup> groups; // only those that go in rows
    for (CatalogGroup& g : c.groups) {
        CatalogGroup some{g.name, {}};
        for (const auto& [id, often] : dnd::rowKinds())
            if (std::find(g.keys.begin(), g.keys.end(), id) != g.keys.end()) some.keys.push_back(id);
        if (!some.keys.empty()) groups.push_back(std::move(some));
    }
    c.groups = std::move(groups);
    mixInto(c, s.ticked[now], [&s, now](std::vector<std::string> all) { s.ticked[now] = std::move(all); });
    return c;
}

void drawBuildingPanel(State& s) {
    const Palette& p = palette();
    ui::SectionLabel("Buildings");
    static const char* const kBuilds[] = {"Single", "Rows", "Blocks", "List"};
    int build = static_cast<int>(s.build);
    if (ui::SegmentedControl("##build", kBuilds, 4, &build, ImGui::GetContentRegionAvail().x))
        chooseBuild(s, static_cast<State::Build>(build));
    if (s.build == State::Build::Single) {
        drawSingleBuilding(s);
        return;
    }
    if (s.build == State::Build::List) {
        drawNumbers(s);
        return;
    }
    if (s.build == State::Build::Rows) {
        int line = s.rowLine ? 1 : 0;
        bool changed = ImGui::RadioButton("Along a street", &line, 0);
        changed |= ImGui::RadioButton("Along a line you draw", &line, 1);
        if (changed) {
            s.rowLine = line == 1;
            letGoDraft(s.ed);
        }
        ui::CheckboxWrapped("Both sides at once", &s.rowBoth, 0);
        ui::WrapText(p.textMuted, s.rowLine
                                      ? "Click point by point, or hold the button and draw. A double click or Enter "
                                        "ends it. X switches the side."
                                      : "Click one side of a street, a square or a canal to line all of it, or "
                                        "drag along a part.");
    } else {
        int fill = static_cast<int>(s.fill);
        ImGui::RadioButton("Around the edge", &fill, 0);
        ui::Tooltip("Houses along every side, with yards in the middle");
        ImGui::RadioButton("Packed in rows", &fill, 1);
        ui::Tooltip("Row behind row, with narrow alleys between them");
        ImGui::RadioButton("Loosely spread", &fill, 2);
        ui::Tooltip("Houses apart from each other, with gardens and trees between them");
        s.fill = static_cast<dnd::BlockFill>(fill);
        ui::WrapText(p.textMuted, "Click the corners of the block. The first corner again, a double click or Enter "
                                  "fills it.");
    }
    rowOptions(s);
}

} // namespace MyApp::mm

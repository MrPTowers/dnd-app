// The map maker's tools on the left and the chosen tool's options on the right, with the terrains (#260).

#include "core/text.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace MyApp::mm {

namespace {

using G = dnd::Ground;

struct Group {
    const char* name;
    std::vector<G> grounds;
};
const std::vector<Group>& groups(bool city) {
    static const std::vector<Group> all = {
        {"Grass and woods",
         {G::Grass, G::FlowerMeadow, G::Farmland, G::Forest, G::PineForest, G::MixedWoods, G::AutumnForest, G::Jungle}},
        {"Hills and mountains",
         {G::Hills, G::Rock, G::SnowyMountains, G::Ashen, G::BurntForest, G::LavaField, G::MoltenLava,
          G::SulfurSprings}},
        {"Dry land", {G::Steppe, G::Savanna, G::Desert, G::Badlands, G::SaltFlats, G::Wasteland}},
        {"Swamp and shore", {G::Swamp, G::Mangrove, G::Beach}},
        {"Snow and ice", {G::Tundra, G::Snow, G::Ice, G::SnowyForest}},
        {"Magical and strange", {G::EnchantedForest, G::DeadForest, G::GiantMushrooms, G::CrystalFields}},
        {"Sea",
         {G::OpenSea, G::Shallows, G::DeepOcean, G::CoralReef, G::KelpForest, G::RockyShoals, G::PackIce, G::BoilingSea,
          G::CursedSea, G::GlowingSea}},
    };
    static const std::vector<Group> town = [] {
        std::vector<Group> out = {{"City ground", {G::Cobbles, G::BeatenEarth, G::Gardens}}};
        out.insert(out.end(), all.begin(), all.end());
        return out;
    }();
    return city ? town : all;
}

// The terrains' little pictures are in one texture, eight in a row.
constexpr int kSampleW = 120, kSampleH = 80, kSampleCols = 8,
              kSampleRows = (dnd::kGroundCount + kSampleCols - 1) / kSampleCols;

// Three tiles in a row, each with its name.
void drawTiles(State& s, const std::vector<G>& grounds) {
    const Palette& p = palette();
    const Texture samples = sampleTexture(s, s.ed.map.paint.look, s.ed.map.paint.above, IsScreenshotMode());
    const float gap = Px(ds::kSpace2), room = ImGui::GetContentRegionAvail().x;
    const float w = std::floor((room - 2 * gap) / 3), h = std::floor(w * kSampleH / kSampleW);
    const float line = ImGui::GetFontSize() * ds::kTextCaption;
    for (std::size_t i = 0; i < grounds.size(); ++i) {
        if (i % 3) ImGui::SameLine(0, gap);
        const G g = grounds[i];
        const char* name = dnd::groundInfo(g).name;
        ImGui::PushID(static_cast<int>(g));
        const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + w, at.y + h);
        const bool clicked = ImGui::InvisibleButton("##tile", ImVec2(w, h + line * 2 + 2));
        const bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused(), on = s.ground == g;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (samples.valid())
            dl->AddImageRounded(ImTextureRef(samples.id), at, end, sampleUv(g, false), sampleUv(g, true),
                                IM_COL32_WHITE, Px(ds::kRadiusSm));
        else
            dl->AddRectFilled(at, end, ImGui::GetColorU32(p.surfaceRaised), Px(ds::kRadiusSm));
        if (on || over)
            dl->AddRect(at, end, ImGui::GetColorU32(on ? p.accent : p.borderStrong), Px(ds::kRadiusSm), 0,
                        on ? 3.0f : 1.5f);
        // Its name below, on two lines when one is too short.
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * ds::kTextCaption);
        std::string rest = name, first;
        if (const auto space = rest.find(' '); space != std::string::npos && ImGui::CalcTextSize(name).x > w) {
            first = rest.substr(0, space);
            rest.erase(0, space + 1);
        }
        bool cut = false;
        float y = end.y + 1;
        for (const std::string& part : {first, rest}) {
            if (part.empty()) continue;
            const float wide = std::min(w, ImGui::CalcTextSize(part.c_str()).x);
            cut |= ui::DrawFittedText(dl, ImVec2(at.x + (w - wide) / 2, y), at.x + w,
                                      ImGui::GetColorU32(on ? p.text : p.textMuted), part.c_str());
            y += line;
        }
        ImGui::PopFont();
        if (cut) ui::Tooltip(name);
        if (clicked) chooseGround(s, g);
        ImGui::PopID();
    }
}

void drawTerrains(State& s) {
    ui::SearchBox("##terrain", s.search, "Search terrains...");
    // In a low window the whole panel scrolls instead of a sliver of it.
    const bool own = ImGui::GetContentRegionAvail().y > ImGui::GetFontSize() * 12;
    if (own) ImGui::BeginChild("##terrains", ImVec2(0, 0));
    const std::string query = dnd::toLower(dnd::trim(s.search));
    if (!query.empty()) {
        std::vector<G> found;
        for (const auto& group : groups(isCity(s)))
            for (const G g : group.grounds)
                if (dnd::toLower(dnd::groundInfo(g).name).find(query) != std::string::npos ||
                    dnd::toLower(group.name).find(query) != std::string::npos)
                    found.push_back(g);
        if (found.empty()) ui::WrapText(palette().textMuted, "No terrain by that name.");
        drawTiles(s, found);
    } else {
        ui::SectionLabel("Recent");
        ImGui::PushID("recent");
        drawTiles(s, std::vector<G>(s.recent)); // a copy: choosing one changes it
        ImGui::PopID();
        for (const auto& group : groups(isCity(s))) {
            const bool first = &group == &groups(isCity(s)).front();
            if (ImGui::CollapsingHeader(group.name, first ? ImGuiTreeNodeFlags_DefaultOpen : 0))
                drawTiles(s, group.grounds);
        }
    }
    if (own) ImGui::EndChild();
}

bool percent(const char* label, const char* id, double* v, const char* tip) {
    float shown = static_cast<float>(*v * 100);
    const bool moved = slider(label, id, &shown, 0, 100, "%.0f%%");
    ui::Tooltip(tip);
    if (moved) *v = shown / 100.0;
    return moved;
}

void drawGuideOptions(State& s) {
    const Palette& p = palette();
    Editor& e = s.ed;
    dnd::MapGuide& g = e.map.guide;
    ui::WrapText(p.textMuted, "A picture to trace over, such as a sketch. It never shows in the published map.");
    if (ui::Button(g.image.empty() ? ICON_FA_IMAGE "  Choose a picture" : ICON_FA_IMAGE "  Another picture")) {
        if (FilePicker::available())
            s.guidePicker.openFile("A picture to trace", "", {"Pictures", "*.png *.jpg *.jpeg *.webp *.bmp *.gif"});
        else
            Toast("This system has no file dialog", ToastKind::Error);
    }
    if (g.image.empty()) return;
    if (ImGui::Checkbox("Show it", &g.visible)) touch(e);
    if (percent("How visible", "##guide", &g.opacity, "How strongly it covers your map")) touch(e);
    ui::WrapText(p.textMuted, "Drag the picture to move it, or a corner to resize it.");
    if (ui::Button(ICON_FA_XMARK "  Remove")) { // the file stays in the vault
        g.image.clear();
        touch(e);
    }
}

void drawSettings(State& s) {
    const Palette& p = palette();
    Editor& e = s.ed;
    dnd::WorldPaint& m = e.map.paint;
    ui::SectionLabel("Look");
    int look = m.look == dnd::PaintLook::Ink ? 1 : 0;
    if (ImGui::RadioButton("Painted", &look, 0) | ImGui::RadioButton("Ink on parchment", &look, 1)) {
        m.look = look ? dnd::PaintLook::Ink : dnd::PaintLook::Painted;
        restyled(e);
    }
    if (isCity(s))
        ui::WrapText(p.textMuted,
                     m.above ? "This city is seen from straight above." : "This city is seen from a corner.");
    if (isCity(s)) {
        const bool part = !e.map.partOf.empty();
        drawPartOf(s);
        ui::SectionLabel(part ? "Its district" : "Its town");
        NotePickerOptions fits;
        fits.types = {part ? "district" : "settlement"};
        fits.name = std::filesystem::u8path(e.rel).stem().u8string();
        if (noteChoice(s, "##town", e.map.town, fits)) {
            e.map.townFeet = 0; // another town: what it says now is where this map begins
            s.scaleOffer = 0;
            s.checkScale = !part && !e.map.town.empty();
            touch(e);
        }
        ui::Tooltip(part ? "Publish the map, and this note's place on the city map opens it"
                         : "Publish the map, and this note's place on a world map opens it");
    }
    ui::SectionLabel("Coastline");
    int coast = static_cast<int>(m.coast);
    if (ImGui::RadioButton("Shallow glow", &coast, 0) | ImGui::RadioButton("Ripples", &coast, 1) |
        ImGui::RadioButton("Plain", &coast, 2)) {
        m.coast = static_cast<dnd::CoastStyle>(coast);
        restyled(e);
    }
    ImGui::Spacing();
    if (percent("Rough coast", "##rough", &m.rough, "How ragged the coast is: 0% follows exactly what you draw"))
        restyled(e);
    if (percent("Blending", "##blend", &m.blend, "How far neighbouring terrains fade into each other")) restyled(e);
    ui::SectionLabel("Border");
    int border = e.map.border.style;
    if (ImGui::RadioButton("None", &border, -1) | ImGui::RadioButton("Checkered", &border, 0) |
        ImGui::RadioButton("Curled corners", &border, 1) | ImGui::RadioButton("Rope", &border, 2)) {
        // A color of one's own goes along to another border.
        if (e.map.border.style < 0 || e.map.border.color == dnd::borderColor(e.map.border.style))
            e.map.border.color = dnd::borderColor(border);
        e.map.border.style = border;
        touch(e);
    }
    if (border >= 0 && colorChoice(s, "##border", e.map.border.color, dnd::borderColor(border))) touch(e);
    ui::SectionLabel("Scale");
    static const char* const kUnits[] = {"mi", "km"};
    const bool city = isCity(s);
    int unit = e.map.scale.unit == (city ? "m" : "km") ? 1 : 0;
    float wide = e.map.scale.valid() ? static_cast<float>(e.map.scale.unitsPerPixel * m.width) : 0;
    ImGui::TextUnformatted("The map is this wide");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.6f);
    bool set = ui::InputFloat("##wide", &wide, 0, 0, "%.0f");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    set |= ImGui::Combo("##unit", &unit, city ? kCityUnits : kUnits, 2);
    if (set && (!city || wide > 0)) { // a city always has one
        const dnd::MapScale scale{std::max(0.0f, wide) / static_cast<double>(m.width),
                                  city ? kCityUnits[unit] : kUnits[unit]};
        if (city)
            setCityScale(s, scale);
        else {
            e.map.scale = scale;
            touch(e);
        }
    }
    if (city)
        ui::WrapText(p.textMuted,
                     "New streets and buildings are as large as this scale says. What's there keeps its size.");
    else
        ui::WrapText(p.textMuted, wide > 0 ? "The route window uses it once you publish."
                                           : "0 = not set. With it, the route window knows the distances.");
    ImGui::Spacing();
    char size[64];
    std::snprintf(size, sizeof(size), "%d x %d pixels", m.width, m.height);
    ImGui::TextColored(p.textMuted, "%s", size);
    ImGui::BeginDisabled(e.map.image.empty());
    if (ui::Button(ICON_FA_BOOK_OPEN "  Open its note")) s.openPublished = true;
    ImGui::EndDisabled();
    ui::Tooltip(e.map.image.empty() ? "Publish the map first" : "The note of the published map");
    ImGui::BeginDisabled(e.exporting.valid());
    if (ui::Button(ICON_FA_FILE_EXPORT "  Save as a PNG...")) {
        if (FilePicker::available())
            s.exportPicker.saveFile("Save the map as a picture", e.map.name + ".png", {"PNG picture", "*.png"});
        else
            Toast("This system has no file dialog", ToastKind::Error);
    }
    ImGui::EndDisabled();
    ui::Tooltip("The finished picture, anywhere you like. Publish is what puts it in the vault");
}

} // namespace

bool slider(const char* label, const char* id, float* v, float lo, float hi, const char* format,
            ImGuiSliderFlags flags) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    return ui::Slider((std::string(label) + id).c_str(), v, lo, hi, format, flags);
}

void chooseGround(State& s, dnd::Ground ground) {
    s.ground = ground;
    // One that's there already keeps its place, so nothing moves under the mouse.
    if (std::find(s.recent.begin(), s.recent.end(), ground) != s.recent.end()) return;
    s.recent.pop_back();
    s.recent.insert(s.recent.begin(), ground);
}

Texture sampleTexture(State& s, dnd::PaintLook look, bool above, bool wait) {
    const std::size_t n = (look == dnd::PaintLook::Ink ? 1 : 0) + (above ? 2 : 0);
    if (s.samples[n].valid()) return s.samples[n];
    auto& drawing = s.drawing[n];
    if (!drawing.valid())
        drawing = std::async(std::launch::async, [look, above] {
            std::vector<std::vector<std::uint8_t>> all;
            all.reserve(dnd::kGroundCount);
            for (int g = 0; g < dnd::kGroundCount; ++g)
                all.push_back(dnd::groundSample(static_cast<G>(g), look, kSampleW, kSampleH, above));
            return all;
        });
    if (!wait && drawing.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return {};
    const auto all = drawing.get();
    s.samples[n] = CreateDrawnTexture(kSampleW * kSampleCols, kSampleH * kSampleRows, 1);
    for (int g = 0; g < dnd::kGroundCount; ++g)
        UpdateDrawnTexture(s.samples[n], 0, g % kSampleCols * kSampleW, g / kSampleCols * kSampleH, kSampleW, kSampleH,
                           all[static_cast<std::size_t>(g)].data());
    return s.samples[n];
}

ImVec2 sampleUv(dnd::Ground ground, bool end) {
    const int g = static_cast<int>(ground), col = g % kSampleCols + end, row = g / kSampleCols + end;
    return {static_cast<float>(col) / kSampleCols, static_cast<float>(row) / kSampleRows};
}

void chooseTool(State& s, Tool tool) {
    if (s.tool != tool) {
        s.lineKind = -1;
        letGoDraft(s.ed);
        const auto own = [](Tool t) { return t == Tool::Buildings || t == Tool::Lights; };
        if (own(tool) || own(s.tool)) { // it doesn't place what the other one had chosen
            s.stampId.clear();
            s.scatter = false;
        }
    }
    s.tool = tool;
    s.ed.outline.clear();
    s.ed.outlineSteps.clear();
}

void drawTools(State& s) {
    static const struct {
        Tool tool;
        const char *icon, *tip;
    } kTools[] = {
        {Tool::Land, ICON_FA_EARTH_AMERICAS, "Land: paint land on the sea"},
        {Tool::Outline, ICON_FA_DRAW_POLYGON, "Outline: draw a coast and fill it"},
        {Tool::Terrain, ICON_FA_PAINTBRUSH, "Terrain: paint forests, mountains, seas..."},
        {Tool::Paths, ICON_FA_ROUTE, "Paths: rivers, roads, borders, walls and regions"},
        {Tool::Streets, ICON_FA_ROAD, "Streets: streets, alleys, squares and canals"},
        {Tool::Buildings, ICON_FA_HOUSE_CHIMNEY, "Buildings: single ones, rows and whole blocks"},
        {Tool::Lights, ICON_FA_FIRE, "Lights: lamps, torches, magical lights and lit windows"},
        {Tool::Stamps, ICON_FA_STAMP, "Stamps: towns, mountains, trees, ships..."},
        {Tool::Labels, ICON_FA_FONT, "Labels: names on the map"},
        {Tool::Guide, ICON_FA_IMAGE, "Guide: a picture to trace over"},
        {Tool::Parts, ICON_FA_CROP_SIMPLE, "District maps: a larger map of a part of the city"},
    };
    // Closer together in a low window, so that all of them fit.
    const float button = ImGui::GetFrameHeight(), count = isCity(s) ? 15 : 11;
    const float gap = std::floor((ImGui::GetWindowHeight() - button * count - Px(2)) / (count + 3));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x,
                                                          std::clamp(gap, 1.0f, ImGui::GetStyle().ItemSpacing.y)));
    for (const auto& t : kTools) {
        if ((t.tool == Tool::Streets || t.tool == Tool::Buildings || t.tool == Tool::Lights || t.tool == Tool::Parts) &&
            !isCity(s))
            continue;
        const char* tip =
            t.tool == Tool::Paths && isCity(s) ? "Paths: rivers, walls, trails, borders and districts" : t.tip;
        if (ui::IconButton(t.icon, tip, s.tool == t.tool)) chooseTool(s, t.tool);
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (ui::IconButton(ICON_FA_MAGNIFYING_GLASS_PLUS, "Zoom in (mouse wheel)"))
        s.ed.zoom = std::min(s.ed.zoom * 1.3f, 40.0f);
    if (ui::IconButton(ICON_FA_MAGNIFYING_GLASS_MINUS, "Zoom out (mouse wheel)"))
        s.ed.zoom = std::max(s.ed.zoom / 1.3f, 0.5f);
    if (ui::IconButton(ICON_FA_EXPAND, "Show the whole map")) {
        s.ed.zoom = 1;
        s.ed.pan = {0, 0};
    }
    if (ui::IconButton(ICON_FA_KEYBOARD, "Show the keys under the map", settings().mapKeys)) {
        settings().mapKeys = !settings().mapKeys;
        saveSettings();
    }
    ImGui::PopStyleVar();
}

void drawPanel(State& s) {
    const Palette& p = palette();
    drawScaleOffer(s);
    switch (s.tool) {
    case Tool::Land:
        ui::SectionLabel("Land");
        slider("Brush size", "##size", &s.landSize, 8, 600, "%.0f px", ImGuiSliderFlags_Logarithmic);
        ui::Tooltip("[ and ] make the brush smaller and larger");
        ui::WrapText(p.textMuted, "Drag to raise land from the sea. Hold Shift to turn land back into sea.");
        break;
    case Tool::Parts: drawPartsPanel(s); break;
    case Tool::Lights: drawLightPanel(s); break;
    case Tool::Outline:
        ui::SectionLabel("Outline");
        ui::WrapText(p.textMuted, "Drag to draw a coast freely, or click point by point. It fills with land when you "
                                  "come back to the start, or press Enter.");
        ui::WrapText(p.textMuted, "Hold Shift while closing it to cut a lake or a bay instead. Ctrl+Z takes back the "
                                  "last part, and Esc all of it.");
        break;
    case Tool::Terrain:
        ui::SectionLabel("Terrain");
        slider("Brush size", "##size", &s.groundSize, 8, 600, "%.0f px", ImGuiSliderFlags_Logarithmic);
        ui::Tooltip("[ and ] make the brush smaller and larger");
        slider("Soft edge", "##soft", &s.softness, 0, 1, "%.2f");
        ui::Tooltip("0 has a hard edge, 1 fades from the middle");
        slider("Strength", "##strength", &s.strength, 0.05f, 1, "%.2f");
        ui::Tooltip("How much one pass lays: low values build up slowly");
        ui::CheckboxWrapped("Vary the terrain", &s.vary, ImGui::GetFrameHeight());
        ui::Tooltip("Mixes in what goes with it, such as clearings and hills in a forest");
        ImGui::SameLine();
        ui::HelpMarker("Shift erases back to plain ground, and Alt+click picks the terrain under the mouse. Right-drag "
                       "moves the map.");
        drawTerrains(s);
        break;
    case Tool::Paths:
    case Tool::Streets: drawPathPanel(s); break;
    case Tool::Buildings: drawBuildingPanel(s); break;
    case Tool::Stamps: drawStampPanel(s); break;
    case Tool::Labels: drawLabelPanel(s); break;
    case Tool::Guide:
        ui::SectionLabel("Guide");
        drawGuideOptions(s);
        break;
    case Tool::Settings: drawSettings(s); break;
    }
}

} // namespace MyApp::mm

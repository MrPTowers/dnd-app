// The Encounter page's battle map (for games without TaleSpire): any image with a grid aligned over it,
// tokens for the encounter's combatants, and measuring. Maps are saved with the campaign as
// "DnD Toolbox/Battle maps/<name>.json".

#include "core/battle_map.h"
#include "core/battle_map_pdf.h"
#include "core/campaign.h" // safeNoteName
#include "core/encounter.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include "ui/file_picker.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>

namespace MyApp {

namespace {

namespace fs = std::filesystem;

enum class Tool { Move, Measure, Align, Fog };

struct MapViewState {
    std::string folder; // campaign the list belongs to
    std::vector<std::string> names;
    dnd::BattleMap map;
    bool loaded = false;
    FilePicker picker;
    std::string newName;
    Tool tool = Tool::Move;
    float zoom = 1.0f;
    ImVec2 pan{0, 0};
    std::string placing;  // a combatant picked in the side list, placed by clicking a cell
    std::string dragging; // a token being moved
    bool measuring = false;
    std::pair<int, int> measureFrom{0, 0};
    bool aligning = false;
    ImVec2 alignFrom{0, 0}; // image pixels
    int alignCells = 3;
    int brush = 1;         // fog brush radius in cells
    bool painting = false; // a fog stroke in progress (saved when it ends)
    // Printing at 1-inch squares (#336).
    dnd::MapPrintOptions print;
    FilePicker printPicker;
};

MapViewState& state() {
    static MapViewState s;
    return s;
}

std::string mapsDir() { return campaigns().campaign->dataDir() + "/Battle maps"; }

void refreshList(MapViewState& s) {
    s.names.clear();
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(mapsDir()), ec))
        if (entry.path().extension() == ".json") s.names.push_back(entry.path().stem().u8string());
    std::sort(s.names.begin(), s.names.end());
}

void saveMap(MapViewState& s) {
    if (!s.loaded || s.map.name.empty()) return;
    std::error_code ec;
    fs::create_directories(fs::u8path(mapsDir()), ec);
    SaveOrToast(mapsDir() + "/" + s.map.name + ".json", dnd::battleMapToJson(s.map), "the map");
}

void openMap(MapViewState& s, const std::string& name) {
    const auto text = dnd::readFile(mapsDir() + "/" + name + ".json");
    const auto map = text ? dnd::battleMapFromJson(*text) : std::nullopt;
    if (!map) {
        Toast("Couldn't read the map " + name, ToastKind::Error);
        return;
    }
    s.map = *map;
    s.map.name = name;
    s.loaded = true;
    s.zoom = 1.0f;
    s.pan = {0, 0};
}

// Puts the map away (#371): it stays in the list; players stop seeing it.
void closeMap(MapViewState& s) {
    s.loaded = false;
    s.map = {};
    s.placing.clear();
    s.dragging.clear();
    s.measuring = s.aligning = s.painting = false;
}

// Deletes a saved map (#371) and the picture the app copied for it under "DnD Toolbox/Maps" (a Universal VTT
// import), unless another map uses that picture. A picture picked from elsewhere is the user's and stays.
void deleteMap(MapViewState& s, const std::string& name, const std::string& image) {
    std::error_code ec;
    if (!fs::remove(fs::u8path(mapsDir() + "/" + name + ".json"), ec) || ec) {
        Toast("Couldn't delete the map " + name, ToastKind::Error);
        return;
    }
    if (s.loaded && s.map.name == name) closeMap(s);
    refreshList(s);
    const fs::path picture = fs::u8path(image).lexically_normal();
    const fs::path copies = fs::u8path(campaigns().campaign->dataDir() + "/Maps").lexically_normal();
    const bool copied = !image.empty() && picture.parent_path() == copies;
    bool shared = false;
    for (const auto& other : s.names) {
        const auto text = dnd::readFile(mapsDir() + "/" + other + ".json");
        const auto map = text ? dnd::battleMapFromJson(*text) : std::nullopt;
        if (map && fs::u8path(map->image).lexically_normal() == picture) shared = true;
    }
    if (copied && !shared) fs::remove(picture, ec);
    Toast("Deleted the map " + name, ToastKind::Success);
}

// Short token label: initials and a trailing number ("Goblin 2" -> "G2", "Icarus" -> "Ic").
std::string initials(const std::string& name) {
    std::string out, number;
    for (std::size_t i = name.size(); i > 0 && std::isdigit(static_cast<unsigned char>(name[i - 1])); --i)
        number.insert(number.begin(), name[i - 1]);
    if (!name.empty()) out += static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    if (number.empty() && name.size() > 1) out += name[1];
    return out + number;
}

// A new map from the picked file: an image (then fit the grid by hand) or a Universal VTT file, which brings its
// grid (#335). It takes the typed name, or the file's.
void newMapFromFile(MapViewState& s, const std::string& file) {
    std::string name = dnd::trim(s.newName);
    if (name.empty()) name = std::filesystem::u8path(file).stem().u8string();
    name = dnd::safeNoteName(name);
    if (dnd::isUniversalVttFile(file)) { // #335: the picture goes beside the encounter setups
        std::string error;
        if (auto map = dnd::importUniversalVtt(file, campaigns().campaign->dataDir() + "/Maps", name, &error)) {
            s.map = std::move(*map);
            s.loaded = true;
            s.newName.clear();
            s.tool = Tool::Move;
            saveMap(s);
            refreshList(s);
            Toast("Imported " + name + " with its grid", ToastKind::Success);
        } else {
            Toast("Couldn't import the map: " + error, ToastKind::Error);
        }
    } else {
        s.map = {};
        s.map.name = name;
        s.map.image = file;
        s.loaded = true;
        s.newName.clear();
        s.tool = Tool::Align;
        saveMap(s);
        refreshList(s);
        Toast("Drag across 3 grid squares to fit the grid", ToastKind::Info);
    }
}

// Print at 1-inch squares (#336): paper, margin and crop marks, how many pages that makes, then a PDF.
void drawPrintPopup(MapViewState& s) {
    const Palette& p = palette();
    if (ImGui::BeginPopup("mapprint")) {
        ImGui::TextUnformatted("Print at 1-inch squares");
        static const char* const kPaper[] = {"Letter", "A4"};
        int paper = s.print.a4 ? 1 : 0;
        if (ui::SegmentedControl("##paper", kPaper, 2, &paper)) s.print.a4 = paper == 1;
        float margin = static_cast<float>(s.print.margin);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        if (ui::InputFloat("Margin (in)", &margin, 0.25f, 0.25f, "%.2f"))
            s.print.margin = std::clamp(static_cast<double>(margin), 0.25, 1.0);
        ImGui::Checkbox("Crop marks", &s.print.cropMarks);
        const Texture tex = LoadTexture(s.map.image);
        const dnd::MapPrintLayout l = dnd::mapPrintLayout(tex.width, tex.height, s.map, s.print);
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20);
        if (l.pages() > 0)
            ImGui::TextColored(p.textMuted,
                               "%d page%s (%d across, %d down) of %d x %d squares, plus a sheet showing how "
                               "they fit. The map, its grid and page labels print; tokens and fog don't.",
                               l.pages(), l.pages() == 1 ? "" : "s", l.cols, l.rows, l.tileCols, l.tileRows);
        else
            ImGui::TextColored(p.warning, "The map's picture can't be opened.");
        ImGui::PopTextWrapPos();
        ImGui::BeginDisabled(l.pages() == 0 || s.printPicker.busy() || !FilePicker::available());
        if (ui::Button(ICON_FA_FILE_PDF "  Save PDF...")) {
            s.printPicker.saveFile("Save " + s.map.name + " for printing", s.map.name + ".pdf",
                                   std::vector<std::string>{"PDF", "*.pdf"});
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    if (std::string target; s.printPicker.done(target) && !target.empty()) {
        if (fs::u8path(target).extension().empty()) target += ".pdf";
        int w = 0, h = 0;
        std::string rgba, error;
        const std::string pdf =
            LoadImagePixels(s.map.image, w, h, rgba) ? dnd::battleMapPdf(s.map, w, h, rgba, s.print) : std::string();
        if (pdf.empty())
            Toast("Couldn't make the PDF: the map's picture can't be read", ToastKind::Error);
        else if (dnd::writeFileAtomic(target, pdf, &error))
            Toast("Saved " + fs::u8path(target).filename().u8string() + ": print it at 100%", ToastKind::Success);
        else
            Toast("Couldn't save the PDF: " + error, ToastKind::Error);
    }
}

void drawToolbar(MapViewState& s) {
    // Map picker.
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    if (ImGui::BeginCombo("##maps", s.loaded ? s.map.name.c_str() : "Choose a map")) {
        for (const auto& n : s.names)
            if (ui::Selectable(n.c_str(), s.loaded && n == s.map.name)) openMap(s, n);
        if (s.names.empty()) ImGui::TextDisabled("No maps yet");
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    ImGui::InputTextWithHint("##newmap", "New map name", &s.newName);
    ImGui::SameLine();
    ImGui::BeginDisabled(s.picker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_IMAGE "  From a file...")) {
        const std::string start = vaultStore().ready() ? vaultStore().index().root() : std::string();
        s.picker.openFile("Choose a battle map image or Universal VTT file", start,
                          std::vector<std::string>{
                              "Maps", "*.png *.jpg *.jpeg *.gif *.bmp *.webp *.dd2vtt *.uvtt *.df2vtt", "Images",
                              "*.png *.jpg *.jpeg *.gif *.bmp *.webp", "Universal VTT", "*.dd2vtt *.uvtt *.df2vtt"});
    }
    ImGui::EndDisabled();
    ui::Tooltip("Any image (a grid map or a picture you lay a grid over), or a Universal VTT file (.dd2vtt from "
                "Dungeondraft, .uvtt), which brings its grid along. Without a name, the map takes the file's.");
    if (std::string file; s.picker.done(file) && !file.empty()) newMapFromFile(s, file);
    if (!s.loaded) return;
    // Tools.
    static const char* const kTools[] = {ICON_FA_HAND " Move", ICON_FA_RULER " Measure", ICON_FA_BORDER_ALL " Grid",
                                         ICON_FA_CLOUD " Fog"};
    int tool = static_cast<int>(s.tool);
    if (ui::SegmentedControl("##maptool", kTools, 4, &tool)) s.tool = static_cast<Tool>(tool);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ImGui::SliderFloat("##zoom", &s.zoom, 0.2f, 4.0f, "zoom %.1fx");
    ImGui::SameLine();
    if (ImGui::Checkbox("5/10/5 diagonals", &s.map.alternateDiagonals)) saveMap(s);
    ui::Tooltip("The optional rule: every second diagonal counts 10 ft (otherwise each is 5 ft)");
    ui::FlowSameLine(ImGui::GetFrameHeight() + ImGui::CalcTextSize("Show to players").x +
                     ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::Checkbox("Show to players", &BattleMapShown()) && BattleMapShown()) PlayerViewOpen() = true;
    ui::Tooltip("The map on the Player View and the players' Table tab, with solid fog; players can drag their "
                "own token");
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_PRINT "  Print...").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button(ICON_FA_PRINT "  Print...")) ImGui::OpenPopup("mapprint");
    ui::Tooltip("A PDF of the map at 1-inch squares, tiled across pages to cut out and tape together");
    drawPrintPopup(s);
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_XMARK "  Close").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button(ICON_FA_XMARK "  Close")) {
        closeMap(s);
        return;
    }
    ui::Tooltip("Put the map away; it stays in the list");
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_TRASH "  Delete").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button(ICON_FA_TRASH "  Delete")) {
        const std::string name = s.map.name, image = s.map.image;
        ui::RequestConfirm("Delete " + name + "?",
                           "The saved map (its grid, tokens and fog) is deleted, with the picture the app copied for "
                           "it under DnD Toolbox/Maps. A picture you picked from elsewhere stays where it is.",
                           "Delete", [name, image] { deleteMap(state(), name, image); });
    }
    ui::Tooltip("Delete the saved map");
    if (s.tool == Tool::Fog) {
        if (ImGui::Checkbox("Fog of war", &s.map.fog)) saveMap(s);
        ui::Tooltip("Players see only the revealed squares; you see the fog dimmed");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::SliderInt("##brush", &s.brush, 0, 6, s.brush ? "brush %d" : "1 square");
        ImGui::SameLine();
        if (ui::Button("Hide all")) {
            s.map.fog = true;
            s.map.revealed.clear();
            saveMap(s);
        }
        ImGui::SameLine();
        if (ui::Button("Reveal all")) {
            s.map.fog = false;
            saveMap(s);
        }
        ImGui::TextColored(palette().textMuted, "Paint to reveal; hold Shift to hide again.");
    }
    if (s.tool == Tool::Align) {
        float cell = static_cast<float>(s.map.cell), ox = static_cast<float>(s.map.offsetX),
              oy = static_cast<float>(s.map.offsetY);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        bool changed = ImGui::DragFloat("cell px", &cell, 0.2f, 4.0f, 2000.0f, "%.1f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        changed |= ImGui::DragFloat("x", &ox, 0.2f, -2000.0f, 2000.0f, "%.1f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        changed |= ImGui::DragFloat("y", &oy, 0.2f, -2000.0f, 2000.0f, "%.1f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
        ui::InputInt("squares", &s.alignCells);
        s.alignCells = std::clamp(s.alignCells, 1, 50);
        if (changed) {
            s.map.cell = cell;
            s.map.offsetX = std::fmod(ox, cell);
            s.map.offsetY = std::fmod(oy, cell);
            saveMap(s);
        }
        ImGui::TextColored(palette().textMuted,
                           "Drag on the map from one grid corner across %d squares to fit the size; the start "
                           "corner sets the offset. Fine-tune with the numbers.",
                           s.alignCells);
    }
}

} // namespace

const dnd::BattleMap* OpenBattleMap(int* width, int* height) {
    MapViewState& s = state();
    const bool open = s.loaded && campaigns().active() && s.folder == campaigns().campaign->folder();
    if (width || height) {
        const Texture tex = open ? LoadTexture(s.map.image) : Texture{};
        if (width) *width = tex.valid() ? tex.width : 0;
        if (height) *height = tex.valid() ? tex.height : 0;
    }
    return open ? &s.map : nullptr;
}

bool MoveBattleMapToken(const std::string& name, int col, int row) {
    int width = 0, height = 0;
    if (!OpenBattleMap(&width, &height) || width <= 0) return false;
    MapViewState& s = state();
    dnd::MapToken* t = s.map.token(name);
    const auto [c0, r0] = s.map.cellAt(0, 0);
    const auto [c1, r1] = s.map.cellAt(width - 1, height - 1);
    if (!t || col < c0 || col > c1 || row < r0 || row > r1 || !s.map.visible(col, row)) return false;
    if (t->col == col && t->row == row) return true;
    t->col = col;
    t->row = row;
    saveMap(s);
    return true;
}

void DrawBattleMap(dnd::Encounter& e) {
    const Palette& p = palette();
    MapViewState& s = state();
    if (!campaigns().active()) {
        ui::EmptyState(ICON_FA_MAP, "Open a campaign to keep battle maps with it.");
        return;
    }
    if (s.folder != campaigns().campaign->folder()) {
        s.folder = campaigns().campaign->folder();
        s.loaded = false;
        refreshList(s);
    }
    drawToolbar(s);
    if (!s.loaded) {
        ui::EmptyState(ICON_FA_MAP,
                       "Pick a map image or a Universal VTT file (.dd2vtt, .uvtt), or choose a saved map.");
        return;
    }
    const Texture tex = LoadTexture(s.map.image);
    if (!tex.valid()) {
        ImGui::TextColored(p.warning, "Can't open the image %s", s.map.image.c_str());
        return;
    }

    // Side list: the combatants, placed or not.
    const float side = ImGui::GetFontSize() * 11;
    const float height = std::max(ImGui::GetFontSize() * 20, ImGui::GetContentRegionAvail().y);
    ImGui::BeginChild("##tokens", ImVec2(side, height), ImGuiChildFlags_Borders);
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("Click a name, then a square. Right-click a placed one to take it off.");
    ImGui::PopStyleColor();
    bool changed = false;
    for (const auto& c : e.combatants()) {
        if (c.isLair) continue;
        ImGui::PushID(c.id);
        const bool placed = s.map.token(c.name) != nullptr;
        ImGui::PushStyleColor(ImGuiCol_Text, c.isPlayer ? p.accent : placed ? p.text : p.textMuted);
        if (ui::Selectable((std::string(placed ? ICON_FA_LOCATION_DOT " " : "   ") + c.name).c_str(),
                           s.placing == c.name))
            s.placing = s.placing == c.name ? "" : c.name;
        ImGui::PopStyleColor();
        if (placed && ImGui::BeginPopupContextItem()) {
            if (ImGui::MenuItem("Take off the map")) {
                auto& t = s.map.tokens;
                t.erase(std::remove_if(t.begin(), t.end(), [&](const dnd::MapToken& m) { return m.name == c.name; }),
                        t.end());
                changed = true;
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if (e.combatants().empty()) ImGui::TextColored(p.textMuted, "The encounter is empty.");
    ImGui::EndChild();
    ImGui::SameLine();

    // The canvas.
    ImGui::BeginChild("##canvas", ImVec2(0, height), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("##map", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    // Pan with the right mouse, zoom with the wheel (around the cursor).
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
        s.pan.x += ImGui::GetIO().MouseDelta.x;
        s.pan.y += ImGui::GetIO().MouseDelta.y;
    }
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (hovered && ImGui::GetIO().MouseWheel != 0) {
        const float before = s.zoom;
        s.zoom = std::clamp(s.zoom * (ImGui::GetIO().MouseWheel > 0 ? 1.1f : 1.0f / 1.1f), 0.2f, 4.0f);
        const float k = s.zoom / before;
        s.pan.x = mouse.x - origin.x - (mouse.x - origin.x - s.pan.x) * k;
        s.pan.y = mouse.y - origin.y - (mouse.y - origin.y - s.pan.y) * k;
    }
    const auto toScreen = [&](double x, double y) {
        return ImVec2(origin.x + s.pan.x + static_cast<float>(x) * s.zoom,
                      origin.y + s.pan.y + static_cast<float>(y) * s.zoom);
    };
    const auto toImage = [&](ImVec2 v) {
        return ImVec2((v.x - origin.x - s.pan.x) / s.zoom, (v.y - origin.y - s.pan.y) / s.zoom);
    };
    dl->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
    dl->AddImage(tex.id, toScreen(0, 0), toScreen(tex.width, tex.height));
    // Grid.
    const ImU32 gridColor = IM_COL32(0, 0, 0, 90);
    const double c = std::max(4.0, s.map.cell);
    for (double x = s.map.offsetX; x <= tex.width; x += c)
        dl->AddLine(toScreen(x, 0), toScreen(x, tex.height), gridColor);
    for (double y = s.map.offsetY; y <= tex.height; y += c)
        dl->AddLine(toScreen(0, y), toScreen(tex.width, y), gridColor);

    const ImVec2 im = toImage(mouse);
    const auto cell = s.map.cellAt(im.x, im.y);
    // Fog: dimmed for the DM (players see it solid).
    if (s.map.fog) {
        const auto [c0, r0] = s.map.cellAt(0, 0);
        const auto [c1, r1] = s.map.cellAt(tex.width - 1, tex.height - 1);
        const ImU32 fogColor = IM_COL32(10, 10, 14, 150);
        for (int col = c0; col <= c1; ++col)
            for (int row = r0; row <= r1; ++row) {
                if (s.map.visible(col, row)) continue;
                const auto [x, y] = s.map.cellOrigin(col, row);
                dl->AddRectFilled(toScreen(std::max(0.0, x), std::max(0.0, y)),
                                  toScreen(std::min<double>(tex.width, x + c), std::min<double>(tex.height, y + c)),
                                  fogColor);
            }
    }
    const int activeIndex = e.activeIndex();
    const int activeId = e.started() && activeIndex >= 0 && activeIndex < static_cast<int>(e.combatants().size())
                             ? e.combatants()[static_cast<std::size_t>(activeIndex)].id
                             : -1;
    // Tokens.
    std::string hoveredToken;
    for (const auto& t : s.map.tokens) {
        const auto it = std::find_if(e.combatants().begin(), e.combatants().end(),
                                     [&](const dnd::Combatant& k) { return k.name == t.name; });
        if (it == e.combatants().end()) continue; // not in this encounter
        const auto [x, y] = s.map.cellOrigin(t.col, t.row);
        const ImVec2 center = toScreen(x + c / 2, y + c / 2);
        const float radius = static_cast<float>(c * 0.42) * s.zoom;
        const ImVec4 base = it->isPlayer ? ImVec4(0.25f, 0.5f, 0.9f, 1) : ImVec4(0.75f, 0.2f, 0.2f, 1);
        const float fade = it->isDefeated() ? 0.35f : 1.0f;
        dl->AddCircleFilled(center, radius, ImGui::GetColorU32(ImVec4(base.x, base.y, base.z, fade)));
        dl->AddCircle(center, radius, it->id == activeId ? ImGui::GetColorU32(p.accent) : IM_COL32(20, 20, 20, 200), 0,
                      it->id == activeId ? 3.0f : 1.5f);
        const std::string label = initials(t.name);
        const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
        dl->AddText(ImVec2(center.x - ts.x / 2, center.y - ts.y / 2), IM_COL32(255, 255, 255, 230), label.c_str());
        if (t.col == cell.first && t.row == cell.second) hoveredToken = t.name;
    }
    if (hovered && !hoveredToken.empty() && s.dragging.empty()) {
        const auto it = std::find_if(e.combatants().begin(), e.combatants().end(),
                                     [&](const dnd::Combatant& k) { return k.name == hoveredToken; });
        if (it != e.combatants().end())
            ImGui::SetTooltip("%s\n%d / %d HP%s", it->name.c_str(), it->hp, it->maxHp,
                              it->isDefeated() ? " (defeated)" : "");
    }

    // Left mouse: move, measure or align.
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (!s.placing.empty()) {
            if (dnd::MapToken* t = s.map.token(s.placing)) {
                t->col = cell.first;
                t->row = cell.second;
            } else {
                s.map.tokens.push_back({s.placing, cell.first, cell.second});
            }
            s.placing.clear();
            changed = true;
        } else if (s.tool == Tool::Move && !hoveredToken.empty()) {
            s.dragging = hoveredToken;
        } else if (s.tool == Tool::Measure) {
            s.measuring = true;
            s.measureFrom = cell;
        } else if (s.tool == Tool::Align) {
            s.aligning = true;
            s.alignFrom = im;
        } else if (s.tool == Tool::Fog) {
            s.painting = true;
            if (!s.map.fog) s.map.fog = true; // painting turns the fog on
        }
    }
    if (s.painting) {
        s.map.brush(cell.first, cell.second, s.brush, !ImGui::GetIO().KeyShift);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            s.painting = false;
            changed = true;
        }
    }
    if (!s.dragging.empty()) {
        if (dnd::MapToken* t = s.map.token(s.dragging)) {
            const ImVec2 at = toScreen(s.map.cellOrigin(cell.first, cell.second).first,
                                       s.map.cellOrigin(cell.first, cell.second).second);
            dl->AddRect(at, ImVec2(at.x + static_cast<float>(c) * s.zoom, at.y + static_cast<float>(c) * s.zoom),
                        ImGui::GetColorU32(p.accent), 0, 0, 2.0f);
            const int feet = dnd::gridDistanceFeet(t->col, t->row, cell.first, cell.second, s.map.alternateDiagonals);
            ImGui::SetTooltip("%s: %d ft", t->name.c_str(), feet);
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                t->col = cell.first;
                t->row = cell.second;
                changed = true;
                s.dragging.clear();
            }
        } else {
            s.dragging.clear();
        }
    }
    if (s.measuring) {
        const auto [fx, fy] = s.map.cellOrigin(s.measureFrom.first, s.measureFrom.second);
        const auto [tx, ty] = s.map.cellOrigin(cell.first, cell.second);
        const ImVec2 a = toScreen(fx + c / 2, fy + c / 2), b = toScreen(tx + c / 2, ty + c / 2);
        dl->AddLine(a, b, ImGui::GetColorU32(p.accent), 3.0f);
        const int feet = dnd::gridDistanceFeet(s.measureFrom.first, s.measureFrom.second, cell.first, cell.second,
                                               s.map.alternateDiagonals);
        const std::string text = std::to_string(feet) + " ft";
        dl->AddText(ImVec2(b.x + 10, b.y - 10), ImGui::GetColorU32(p.accent), text.c_str());
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) s.measuring = false;
    }
    if (s.aligning) {
        const ImVec2 a = toScreen(s.alignFrom.x, s.alignFrom.y);
        dl->AddRect(a, mouse, ImGui::GetColorU32(p.accent), 0, 0, 2.0f);
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            s.aligning = false;
            const double size = dnd::cellFromDrag(im.x - s.alignFrom.x, im.y - s.alignFrom.y, s.alignCells);
            if (std::abs(im.x - s.alignFrom.x) > 8 || std::abs(im.y - s.alignFrom.y) > 8) {
                s.map.cell = size;
                s.map.offsetX = std::fmod(std::min(s.alignFrom.x, im.x), size);
                s.map.offsetY = std::fmod(std::min(s.alignFrom.y, im.y), size);
                changed = true;
            }
        }
    }
    dl->PopClipRect();
    ImGui::EndChild();
    if (changed) saveMap(s);
}

} // namespace MyApp

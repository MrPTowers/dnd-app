// The World maps tab of the Maps page (#260): the start screen with every map, the dialogs, and the editor's frame.

#include "core/text.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/help_panel.h"
#include "ui/map_maker_internal.h"
#include "ui/shortcuts.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_settings.h"

#include <IconsFontAwesome6.h>
#include <imgui_internal.h> // the window it is on
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>

namespace MyApp {

namespace mm {

namespace {

// How wide a new city is, unless something else is typed: a house comes out about 60 pixels wide.
float usualCity(int size, bool metres) {
    const float feet = size == 0 ? 1000.0f : size == 1 ? 2000.0f : 3000.0f;
    return metres ? feet * 0.3f : feet;
}

void drawNewDialog(State& s) {
    if (s.askNew) {
        s.askNew = false;
        s.newName = s.newTown = std::exchange(s.newFor, "");
        s.newWide = s.newCityWide = 0;
        ImGui::OpenPopup("New map");
    }
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 24, 0), ImGuiCond_Appearing);
    const ImGuiViewport* view = ImGui::GetMainViewport(); // a city's options are taller: it stays inside, and scrolls
    ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, view->WorkSize.y - Px(ds::kSpace4) * 2));
    if (!ImGui::BeginPopupModal("New map", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const Palette& p = palette();
    const auto choice = [](const char* label, int* v, std::initializer_list<const char*> names) {
        ui::SectionLabel(label);
        ImGui::PushID(label);
        int i = 0;
        for (const char* name : names) {
            if (i) ImGui::SameLine();
            ImGui::RadioButton(name, v, i++);
        }
        ImGui::PopID();
    };
    choice("A map of", &s.newCity, {"A world", "A city"});
    const bool city = s.newCity != 0;
    ui::WrapText(p.textMuted, city ? "Starts as grass. It has tools for streets and buildings."
                                   : "Starts as sea. You paint its land, then what grows and stands on it.");
    ui::SectionLabel("Name");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22);
    const bool enter = ImGui::InputTextWithHint("##name", city ? "Harrowgate" : "Sagar", &s.newName,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    if (city) {
        ui::SectionLabel("Its town (optional)");
        NotePickerOptions fits;
        fits.types = {"settlement"};
        fits.name = s.newName;
        if (NotePicker("##town", s.newTown, s.newTown.empty() ? nullptr : vaultStore().index().resolve(s.newTown),
                       fits) &&
            dnd::trim(s.newName).empty())
            s.newName = s.newTown.substr(s.newTown.rfind('/') + 1);
        ui::Tooltip("This note's place on a world map then opens the city map, once it's published");
    }
    choice("Size", &s.newSize, {"Small", "Medium", "Large"});
    choice("Shape", &s.newShape, {"Wide", "Square", "Tall"});
    const auto [w, h] =
        dnd::worldMapPixels(static_cast<dnd::MapSize>(s.newSize), static_cast<dnd::MapShape>(s.newShape));
    char text[128];
    std::snprintf(text, sizeof(text), "%d x %d pixels. A larger map has room for more, not larger pictures.", w, h);
    ui::WrapText(p.textMuted, text);
    choice("Look", &s.newLook, {"Painted", "Ink on parchment"});
    if (city) {
        choice("Seen", &s.newAbove, {"From a corner", "From straight above"});
        ui::WrapText(p.textMuted, s.newAbove
                                      ? "You see roofs, and every street stays in sight. This can't change later."
                                      : "Buildings stand up as the stamps do. This can't change later.");
    }
    ui::SectionLabel(city ? "Scale" : "Scale (optional)");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(city ? "The city is" : "The map is");
    ImGui::SameLine();
    static const char* const kUnits[] = {"mi", "km"};
    int& unit = city ? s.newCityUnit : s.newUnit;
    // As its town on the world map says (#264), the longer side.
    const TownSize size = city && !s.newTown.empty() ? townSize(s, s.newTown) : TownSize{};
    const float usual = size.feet > 0
                            ? static_cast<float>(std::round(size.feet * std::min(1.0, static_cast<double>(w) / h) *
                                                            (unit == 1 ? 0.3048 : 1.0) / 10) *
                                                 10)
                            : usualCity(s.newSize, unit == 1);
    float wide = city && s.newCityWide <= 0 ? usual : city ? s.newCityWide : s.newWide;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    if (ui::InputFloat("##wide", &wide, 0, 0, "%.0f")) (city ? s.newCityWide : s.newWide) = std::max(0.0f, wide);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.5f);
    if (ImGui::Combo("##unit", &unit, city ? kCityUnits : kUnits, 2) && city && s.newCityWide > 0)
        s.newCityWide = std::round(s.newCityWide * (unit ? 0.3048f : 3.28084f)); // the same city
    ImGui::SameLine();
    ImGui::TextUnformatted("wide");
    const dnd::MapScale scale{static_cast<double>(std::max(0.0f, wide)) / w, city ? kCityUnits[unit] : kUnits[unit]};
    const double town = city ? dnd::townUnit(scale) : 0;
    if (city) {
        if (size.feet > 0)
            ui::WrapText(p.textMuted, (s.newCityWide > 0 ? "Usual for " : "As wide as is usual for ") + size.why +
                                          (s.newCityWide > 0 ? ": " + std::to_string(static_cast<int>(usual)) + " " +
                                                                   kCityUnits[unit] + "."
                                                             : "."));
        const double house = town * 20; // 30 ft
        std::snprintf(text, sizeof(text), "A house is about %.0f pixels wide%s", house,
                      house < 24 && s.newSize < 2 ? ": very small. A larger map shows more of it."
                      : house < 24                ? ": very small, with little to see of it."
                      : house > 160               ? ": very large. Only a small part of a city fits."
                                                  : ".");
        ui::WrapText(house < 24 || house > 160 ? p.warning : p.textMuted, text);
    }
    const bool fits = std::max(w, h) <= MaxTextureSize();
    if (!fits) ui::WrapText(p.warning, "This computer's graphics can't show a map this large.");
    ImGui::Spacing();
    const bool ready = fits && !dnd::trim(s.newName).empty() && (!city || town > 0);
    if (ui::DialogButtons(ICON_FA_PLUS "  Create", ready, enter && ready)) {
        std::random_device random;
        auto paint = dnd::newWorldPaint(w, h, random());
        paint.look = s.newLook ? dnd::PaintLook::Ink : dnd::PaintLook::Painted;
        if (city) {
            std::fill(paint.land.begin(), paint.land.end(), std::uint8_t{255});
            paint.townUnit = town;
            paint.above = s.newAbove != 0;
        }
        if (createMap(s, s.newName, std::move(paint), scale, city ? s.newTown : "", size.feet))
            chooseTool(s, city ? Tool::Streets : Tool::Land);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void drawRenameDialog(State& s) {
    if (s.askRename) {
        s.askRename = false;
        ImGui::OpenPopup("Rename the map");
    }
    if (!ImGui::BeginPopupModal("Rename the map", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20);
    const bool enter = ImGui::InputText("##to", &s.renameTo, ImGuiInputTextFlags_EnterReturnsTrue);
    ui::WrapText(palette().textMuted,
                 "A published picture and its note keep their names, so links to them still work.");
    const bool named = !dnd::trim(s.renameTo).empty();
    if (ui::DialogButtons(ICON_FA_FLOPPY_DISK "  Rename", named, enter && named)) {
        renameMap(s, s.renameRel, s.renameTo);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void askLooks(State& s) {
    s.wantedLooks.clear();
    for (const auto& l : s.ed.map.looks) s.wantedLooks.push_back(l.look);
    s.askLooks = true;
    s.askRemove = false;
}

// A city map can be published in other looks as well (#264).
void drawLooksDialog(State& s) {
    Editor& e = s.ed;
    if (std::exchange(s.askLooks, false)) ImGui::OpenPopup("Publish the map");
    const float wide = ImGui::GetFontSize() * 24;
    ImGui::SetNextWindowSize(ImVec2(wide, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Publish the map", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (!e.open()) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    const Palette& p = palette();
    const auto wanted = [&](const std::string& key) {
        return std::find(s.wantedLooks.begin(), s.wantedLooks.end(), key) != s.wantedLooks.end();
    };
    std::vector<std::string> gone; // files of looks that aren't ticked any more
    std::string names;
    for (const auto& l : e.map.looks) {
        if (wanted(l.look) || l.image.empty()) continue;
        gone.push_back(l.image);
        if (!l.players.empty()) gone.push_back(l.players);
        if (const auto* look = dnd::cityLook(l.look)) names += std::string(names.empty() ? "" : ", ") + look->name;
    }
    const auto go = [&](bool remove) {
        std::vector<dnd::LookPicture> looks;
        for (const dnd::CityLook& l : dnd::cityLooks()) {
            if (!wanted(l.key)) continue;
            const auto had =
                std::find_if(e.map.looks.begin(), e.map.looks.end(), [&](const auto& o) { return o.look == l.key; });
            looks.push_back(had != e.map.looks.end() ? *had : dnd::LookPicture{l.key, "", ""});
        }
        e.unwanted = remove ? gone : std::vector<std::string>{};
        e.map.looks = std::move(looks);
        publish(s);
        ImGui::CloseCurrentPopup();
    };
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wide - ImGui::GetStyle().WindowPadding.x * 2);
    if (!s.askRemove) {
        ImGui::TextUnformatted("By day, and also:");
        for (const dnd::CityLook& l : dnd::cityLooks()) {
            bool on = wanted(l.key);
            if (l.night && l.weather != dnd::Weather::Plain) // beside its day
                ImGui::SameLine(ImGui::GetFontSize() * 10);
            if (!ImGui::Checkbox(l.name, &on)) continue;
            if (on)
                s.wantedLooks.emplace_back(l.key);
            else
                s.wantedLooks.erase(std::find(s.wantedLooks.begin(), s.wantedLooks.end(), l.key));
        }
        ImGui::TextColored(p.textMuted, "%s",
                           "Each is a picture of its own beside the map's, drawn anew whenever you publish. The World "
                           "page switches between them, also for the players.");
        ImGui::PopTextWrapPos();
        if (ui::DialogButtons(ICON_FA_UPLOAD "  Publish")) {
            if (gone.empty())
                go(false);
            else
                s.askRemove = true;
        }
    } else {
        ImGui::TextUnformatted((names + (gone.size() == 1 ? " still has a picture in the vault. Remove it too?"
                                                          : ": " + std::to_string(gone.size()) +
                                                                " pictures are still in the vault. Remove them too?"))
                                   .c_str());
        ImGui::TextColored(p.textMuted, "The World page won't offer them either way. Undo brings removed ones back.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ui::DangerButton(ICON_FA_TRASH "  Remove them")) go(true);
        ui::FlowSameLine(ui::ButtonWidth("Keep the files"));
        if (ui::Button("Keep the files")) go(false);
        ui::FlowSameLine(ui::ButtonWidth("Back"));
        if (ui::Button("Back")) s.askRemove = false;
    }
    ImGui::EndPopup();
}

// One map on the start screen.
void drawMapCard(State& s, const Listed& map, float w) {
    const Palette& p = palette();
    const float h = std::floor(w * 2 / 3), line = ImGui::GetTextLineHeight(), pad = Px(ds::kSpace2);
    const float button = ImGui::GetFrameHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + w, at.y + h + line * 2 + pad * 3);
    ImGui::PushID(map.rel.c_str());
    ImGui::SetNextItemAllowOverlap();
    const bool clicked = ImGui::InvisibleButton("##open", ImVec2(w, end.y - at.y));
    const bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(at, end, ImGui::GetColorU32(over ? p.surfaceHover : p.surfaceRaised), Px(ds::kRadiusMd));
    const ImVec2 low(at.x + w, at.y + h);
    dl->AddRectFilled(at, low, ImGui::GetColorU32(p.surfaceSunken), Px(ds::kRadiusMd), ImDrawFlags_RoundCornersTop);
    if (map.texture.valid()) { // the whole map, whatever its shape
        const float k = std::min(w / static_cast<float>(map.texture.width), h / static_cast<float>(map.texture.height));
        const float tw = static_cast<float>(map.texture.width) * k, th = static_cast<float>(map.texture.height) * k;
        const ImVec2 a(at.x + (w - tw) / 2, at.y + (h - th) / 2);
        dl->AddImageRounded(ImTextureRef(map.texture.id), a, ImVec2(a.x + tw, a.y + th), ImVec2(0, 0), ImVec2(1, 1),
                            IM_COL32_WHITE, Px(ds::kRadiusMd), ImDrawFlags_RoundCornersTop);
    }
    dl->AddRect(at, end, ImGui::GetColorU32(over ? p.accent : p.border), Px(ds::kRadiusMd));
    const float right = end.x - pad - button;
    const bool cut =
        ui::DrawFittedText(dl, ImVec2(at.x + pad, low.y + pad), right, ImGui::GetColorU32(p.text), map.name.c_str());
    char about[64];
    if (map.width > 0)
        std::snprintf(about, sizeof(about), "%d x %d%s", map.width, map.height, map.image.empty() ? "" : ", published");
    else
        std::snprintf(about, sizeof(about), "Can't be read");
    if (map.newer) std::snprintf(about, sizeof(about), "From a newer version: view only");
    ui::DrawFittedText(dl, ImVec2(at.x + pad, low.y + pad * 1.5f + line), right, ImGui::GetColorU32(p.textMuted),
                       about);
    if (cut) ui::Tooltip(map.name.c_str());
    const ImVec2 next = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(end.x - pad / 2 - button, low.y + pad));
    if (ui::IconButton(ICON_FA_ELLIPSIS_VERTICAL, "More")) ImGui::OpenPopup("more");
    bool gone = false;
    if (ImGui::BeginPopup("more")) {
        if (ImGui::MenuItem(ICON_FA_PEN "  Rename")) {
            s.askRename = true;
            s.renameRel = map.rel;
            s.renameTo = map.name;
        }
        gone = ImGui::MenuItem(ICON_FA_TRASH "  Delete");
        ImGui::EndPopup();
    }
    ImGui::SetCursorScreenPos(next);
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::PopID();
    if (gone)
        deleteMap(s, map);
    else if (clicked)
        openMap(s, std::string(map.rel));
}

void drawStart(State& s) {
    refreshList(s);
    if (ui::PrimaryButton(ICON_FA_PLUS "  New map")) s.askNew = true;
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ui::FitTextColored(palette().textMuted, "Kept in " + (s.folder.empty() ? std::string("the vault") : s.folder) +
                                                ", with what you publish");
    ImGui::Spacing();
    if (s.list.empty()) {
        if (!s.listing.valid() &&
            ui::EmptyState(
                ICON_FA_EARTH_AMERICAS,
                "No world maps yet. Paint one: land and coasts, then forests, mountains and seas, or a city with its "
                "streets and houses. Publish it "
                "to use it on the World page and in the route window.",
                "New map"))
            s.askNew = true;
    } else {
        ImGui::BeginChild("##maps", ImVec2(0, 0));
        const float gap = Px(ds::kSpace4), room = ImGui::GetContentRegionAvail().x;
        const int columns = std::max(1, static_cast<int>((room + gap) / (ImGui::GetFontSize() * 16 + gap)));
        const float w = std::floor((room - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns));
        const ImVec2 from = ImGui::GetCursorScreenPos();
        const float high = std::floor(w * 2 / 3) + ImGui::GetTextLineHeight() * 2 + Px(ds::kSpace2) * 3 + gap;
        const auto list = s.list; // a click may change it
        for (std::size_t i = 0; i < list.size(); ++i) {
            const int n = static_cast<int>(i), row = n / columns;
            ImGui::SetCursorScreenPos(
                ImVec2(from.x + static_cast<float>(n % columns) * (w + gap), from.y + static_cast<float>(row) * high));
            drawMapCard(s, list[i], w);
            if (s.ed.open()) break;
        }
        ImGui::EndChild();
    }
}

// The layers stand at the right of the map, or in a popup when that leaves too little of it.
float layersWidth() { return ImGui::GetFontSize() * 15; }
bool roomForLayers() {
    return ImGui::GetWindowWidth() > ImGui::GetFrameHeight() * 1.3f + ImGui::GetFontSize() * (17 + 24) + layersWidth();
}

void drawHeader(State& s) {
    Editor& e = s.ed;
    const Palette& p = palette();
    ImGui::BeginDisabled(e.publishing.valid() && !e.map.looks.empty());
    const bool tight = ImGui::GetContentRegionAvail().x < ImGui::GetFontSize() * 42;
    const bool back = tight ? ui::IconButton(ICON_FA_ARROW_LEFT, "Maps") : ui::Button(ICON_FA_ARROW_LEFT "  Maps");
    ImGui::EndDisabled();
    if (e.publishing.valid() && !e.map.looks.empty()) ui::Tooltip("Once all its pictures are drawn");
    if (back) {
        closeMap(s);
        return;
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ui::FitText(e.map.name, std::min(ImGui::GetFontSize() * 14, ImGui::GetContentRegionAvail().x * 0.3f));
    ImGui::SameLine();
    ImGui::BeginDisabled(e.map.newer || (!e.undo.canUndo() && e.outline.empty() && e.draft.empty()));
    if (ui::IconButton(ICON_FA_ROTATE_LEFT, "Undo (Ctrl+Z)")) undoStep(s);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(e.map.newer || !e.undo.canRedo());
    if (ui::IconButton(ICON_FA_ROTATE_RIGHT, "Redo (Ctrl+Y)")) redoStep(s);
    ImGui::EndDisabled();
    ImGui::SameLine();
    const float used = ImGui::GetCursorPosX();
    ui::BeginRightAligned("##mapmaker", used);
    const bool drawing = (e.live && e.live->waiting() > 0) || s.pictures->waiting() > 0;
    std::string count = "Publishing...";
    if (e.progress && e.progress->all > 1)
        count = "Publishing " + std::to_string(std::min(e.progress->drawn + 1, e.progress->all)) + " of " +
                std::to_string(e.progress->all) + "...";
    const char* status = e.map.newer                            ? "View only"
                         : e.publishing.valid()                 ? count.c_str()
                         : drawing                              ? "Drawing..."
                         : e.changedAt >= 0 || e.saving.valid() ? "Saving..."
                                                                : "Saved";
    if (!tight) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "%s", status);
        ImGui::SameLine();
    }
    if (ui::IconButton(ICON_FA_SLIDERS, "Map settings: look, coastline, blending, scale, border",
                       s.tool == Tool::Settings)) {
        if (s.tool == Tool::Settings)
            chooseTool(s, s.before);
        else {
            s.before = s.tool;
            chooseTool(s, Tool::Settings);
        }
    }
    ImGui::SameLine();
    const bool popup = !roomForLayers();
    if (ui::IconButton(ICON_FA_LAYER_GROUP, "Layers: show, hide and lock what's on the map",
                       !popup && settings().mapLayers)) {
        if (popup)
            ImGui::OpenPopup("##layers");
        else {
            settings().mapLayers = !settings().mapLayers;
            saveSettings();
        }
    }
    ImGui::SetNextWindowSize(ImVec2(layersWidth(), 0));
    if (ImGui::BeginPopup("##layers")) {
        ImGui::BeginDisabled(s.ed.map.newer);
        drawLayers(s);
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_CIRCLE_QUESTION, "Help", HelpOpen())) ToggleHelpFor("worldmaps");
    ImGui::SameLine();
    if (!s.full || s.fromPanel) { // in the workspace, or in a window of its own
        if (ui::IconButton(s.full ? ICON_FA_DOWN_LEFT_AND_UP_RIGHT_TO_CENTER
                                  : ICON_FA_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER,
                           s.full ? "Back to its panel (Esc)" : "Fill the window", s.full))
            s.full = s.fromPanel = !s.full;
        ImGui::SameLine();
    }
    ImGui::BeginDisabled(e.publishing.valid() || e.map.newer);
    if (ui::PrimaryButton(ICON_FA_UPLOAD "  Publish")) isCity(s) ? askLooks(s) : publish(s);
    ImGui::EndDisabled();
    ui::Tooltip("Writes the finished picture and its note to the vault, for the World page, the route window and "
                "Obsidian. Until then they keep the last published version.");
    ui::EndRightAligned();
}

void drawEditor(State& s, ToolContext& ctx) {
    s.lastFrame = ImGui::GetFrameCount();
    Editor& e = s.ed;
    std::string file;
    if (s.guidePicker.done(file) && !file.empty()) setGuide(s, file);
    if (s.stampPicker.done(file) && !file.empty()) addOwnStamp(s, file);
    if (s.exportPicker.done(file) && !file.empty()) exportPicture(s, file);
    if (s.catalog)
        if (const auto c = catalogNow(s)) {
            refreshOwnStamps(s);
            drawCatalog(s, *c);
            return;
        }
    s.catalog = false;
    drawHeader(s);
    if (!e.open()) return;
    const bool newer = e.map.newer; // only to look at (#561)
    if (newer)
        ui::WrapText(
            palette().warning, ICON_FA_TRIANGLE_EXCLAMATION
            "  This map was made by a newer version of DnD Toolbox. Some of it may be missing here. You can "
            "look at it, but it's never changed or saved. Update the app in Settings > About to go on with it.");
    const float gap = ImGui::GetStyle().ItemSpacing.x, tools = ImGui::GetFrameHeight() * 1.3f;
    const float panel = ImGui::GetFontSize() * 17;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float height = std::max(ImGui::GetFontSize() * 16, room.y);
    ImGui::BeginChild("##tools", ImVec2(tools, height), 0, ImGuiWindowFlags_NoScrollbar);
    drawTools(s);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##options", ImVec2(panel, height), ImGuiChildFlags_Borders);
    drawPanel(s);
    ImGui::EndChild();
    ImGui::SameLine();
    const bool layers = settings().mapLayers && roomForLayers();
    const float wide =
        std::max(ImGui::GetFontSize() * 10, room.x - tools - panel - gap * 2 - (layers ? layersWidth() + gap : 0));
    ImGui::BeginGroup();
    const bool keys = settings().mapKeys;
    const float bar = keys ? keyBarHeight() : 0, between = keys ? ImGui::GetStyle().ItemSpacing.y : 0;
    drawCanvas(s, ImVec2(wide, height - bar - between));
    if (keys) drawKeyBar(s, wide);
    ImGui::EndGroup();
    if (layers) {
        ImGui::SameLine();
        ImGui::BeginChild("##layers", ImVec2(0, height), ImGuiChildFlags_Borders);
        ImGui::BeginDisabled(s.ed.map.newer);
        drawLayers(s);
        ImGui::EndDisabled();
        ImGui::EndChild();
    }
    if (const std::string name = std::exchange(s.openBattle, ""); !name.empty()) RequestMapsOpen(name);
    if (std::exchange(s.openPublished, false)) OpenNoteInBrowser(ctx, e.map.note);
    if (const std::string title = std::exchange(s.openNote, ""); !title.empty()) {
        if (const auto* note = noteCalled(s, title))
            OpenNoteInBrowser(ctx, note->path);
        else
            Toast("There's no note called " + title, ToastKind::Error);
    }
    if (const std::string city = std::exchange(s.openCity, ""); !city.empty()) {
        openMap(s, city);
        return;
    }

    // Keys, unless a text field or a popup has them.
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) return;
    if (newer) return;
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y) ||
        ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z))
        redoStep(s);
    if (ImGui::IsKeyPressed(ImGuiKey_F, false) && !io.KeyCtrl && !io.KeyAlt && catalogNow(s)) openCatalog(s);
    if (!lockedWhy(s).empty() && !ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return; // Esc still lets go
    if (s.tool == Tool::Stamps) {
        if (stampKeys(s)) s.escFrame = ImGui::GetFrameCount();
        if (s.escFrame == ImGui::GetFrameCount()) return;
    }
    if (s.tool == Tool::Buildings) {
        if (buildingKeys(s)) s.escFrame = ImGui::GetFrameCount();
        if (s.escFrame == ImGui::GetFrameCount()) return;
    }
    if (s.tool == Tool::Lights) {
        if (lightKeys(s)) s.escFrame = ImGui::GetFrameCount();
        if (s.escFrame == ImGui::GetFrameCount()) return;
    }
    if (isLines(s.tool)) {
        if (lineKeys(s)) s.escFrame = ImGui::GetFrameCount();
        if (s.escFrame == ImGui::GetFrameCount()) return;
    }
    if (s.tool == Tool::Labels) {
        if (labelKeys(s)) s.escFrame = ImGui::GetFrameCount();
        if (s.escFrame == ImGui::GetFrameCount()) return;
    }
    float& size = s.tool == Tool::Land ? s.landSize : s.groundSize;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) size = std::max(8.0f, size / 1.15f);
    if (ImGui::IsKeyPressed(ImGuiKey_RightBracket)) size = std::min(600.0f, size * 1.15f);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        if (!e.outline.empty()) {
            e.outline.clear();
            e.outlineSteps.clear();
            e.outlineDrag = false;
            s.escFrame = ImGui::GetFrameCount();
        } else if (s.tool == Tool::Parts && e.part) {
            e.part.reset();
            s.escFrame = ImGui::GetFrameCount();
        } else if (s.full && s.fromPanel) {
            s.full = s.fromPanel = false;
            s.escFrame = ImGui::GetFrameCount();
        }
    }
}

bool showing() { return state().ed.open() && ImGui::GetFrameCount() - state().lastFrame <= 1; }

} // namespace
} // namespace mm

void DrawMapMaker(ToolContext& ctx) {
    mm::State& s = mm::state();
    if (!vaultStore().ready()) {
        ui::EmptyState(ICON_FA_EARTH_AMERICAS, "Connect your vault to make world maps in it.");
        return;
    }
    std::string folder = LayoutFolder("map");
    if (const auto& rules = CurrentWorldSettings().folders; rules.count("map") && rules.at("map") == dnd::kNestedLayout)
        folder = folder.substr(0, folder.rfind('/')); // of the world's and the cities'
    if (folder != s.folder && !s.ed.open()) {
        s.folder = folder;
        s.listDirty = true;
    }
    if (!s.openRequest.empty()) {
        const std::string name = std::exchange(s.openRequest, "");
        if (name == "new") {
            s.askNew = true;
            s.newCity = s.toolRequest.find("city") != std::string::npos;
        } else if (mm::openMap(s, (s.folder.empty() ? "" : s.folder + "/") + name + dnd::kWorldMapExtension)) {
            static const char* const kNames[] = {"land",   "outline", "terrain", "paths",    "streets", "buildings",
                                                 "stamps", "labels",  "guide",   "settings", "parts",   "lights"};
            for (int i = 0; i < 12; ++i)
                if (s.toolRequest.rfind(kNames[i], 0) == 0) s.tool = static_cast<mm::Tool>(i);
            if (s.toolRequest.find("+place") != std::string::npos)
                s.stampId = s.tool == mm::Tool::Buildings ? "cityinn"
                            : s.tool == mm::Tool::Lights  ? "cityglobe"
                                                          : "mountain";
            if (s.toolRequest.find("+catalog") != std::string::npos) mm::openCatalog(s);
            if (s.toolRequest.find("+hide") != std::string::npos) {
                s.ed.map.view.hidden.flip(dnd::MapLayer::Terrain);
                s.ed.map.view.locked.flip(dnd::MapLayer::Stamps);
                mm::repaint(s.ed);
            }
            if (s.toolRequest.find("+hand") != std::string::npos) s.lightHand = true;
            if (s.toolRequest.find("+rows") != std::string::npos) mm::chooseBuild(s, mm::State::Build::Rows);
            if (s.toolRequest.find("+blocks") != std::string::npos) mm::chooseBuild(s, mm::State::Build::Blocks);
            if (s.toolRequest.find("+list") != std::string::npos) mm::chooseBuild(s, mm::State::Build::List);
            if (s.toolRequest.find("+scatter") != std::string::npos) {
                s.scatter = true;
                s.stampMix = {"roundtree", "firtree"};
            }
            if (s.toolRequest.find("+unfold") != std::string::npos)
                s.unfolded = s.tool == mm::Tool::Buildings ? "citytownhouse" : "mountain";
            if (s.toolRequest.find("+chosen") != std::string::npos && !s.ed.map.stamps.empty()) s.ed.chosen = {0};
            if (s.toolRequest.find("+label") != std::string::npos && !s.ed.map.labels.empty()) s.ed.label = 0;
            if (s.toolRequest.find("+draw") != std::string::npos)
                s.lineKind = s.tool == mm::Tool::Streets ? static_cast<int>(dnd::PathKind::PavedStreet) : 0;
            if (const auto at = s.toolRequest.find("+path"); at != std::string::npos && !s.ed.map.paint.paths.empty())
                mm::chooseLine(s, std::min(std::atoi(s.toolRequest.c_str() + at + 5),
                                           static_cast<int>(s.ed.map.paint.paths.size()) - 1));
            if (s.toolRequest.find("+region") != std::string::npos && !s.ed.map.paint.regions.empty())
                mm::chooseRegion(s, 0);
            if (s.toolRequest.find("+publish") != std::string::npos) mm::publish(s);
            if (s.toolRequest.find("+looks") != std::string::npos) mm::askLooks(s);
        }
    }
    // On its page an open map takes the window from the next frame on (#543). In the workspace and in a window of its
    // own it stays where it is.
    const bool onPage = ImGui::GetCurrentWindow()->RootWindow == ImGui::FindWindowByName("##main");
    if (s.ed.open() && onPage && !s.full) {
        s.full = true;
        s.fromPanel = false;
        s.lastFrame = ImGui::GetFrameCount();
    } else if (s.ed.open())
        mm::drawEditor(s, ctx);
    else
        mm::drawStart(s);
    mm::drawNewDialog(s);
    mm::drawRenameDialog(s);
    mm::drawLooksDialog(s);
}

void MapMakerTick() {
    mm::State& s = mm::state();
    static std::string root;
    if (root != vaultStore().root()) { // another vault: the open map belongs to the last one
        root = vaultStore().root();
        mm::saveNow(s);
        FreeDrawnTexture(s.ed.texture);
        mm::freeStampPictures(s);
        s.ownTime = -1;
        s.ownChecked = -10;
        s.ed = mm::Editor{};
        s.listDirty = true;
    }
    if (vaultStore().ready()) mm::tickFiles(s), mm::tickCityScale(s);
    if (!mm::showing()) MapMakerLeave(); // another page
}

void MapMakerSave() { mm::saveNow(mm::state()); }

void MapMakerClose() { mm::closeMap(mm::state()); }

bool MapMakerFills() { return mm::state().full && mm::state().ed.open(); }

void MapMakerLeave() { mm::state().full = mm::state().fromPanel = false; }

bool MapMakerTookEsc() { return mm::state().escFrame == ImGui::GetFrameCount(); }

bool MapMakerUndo() {
    if (!mm::showing()) return false;
    if (mm::state().catalog) return true; // it's over the map
    if (!mm::undoStep(mm::state())) Toast("Nothing to undo", ToastKind::Info);
    return true;
}

void RequestWorldMapOpen(const std::string& name, const std::string& tool) {
    RequestPage("maps");
    ShowWorldMapsTab();
    mm::state().openRequest = name;
    mm::state().toolRequest = tool;
}

} // namespace MyApp

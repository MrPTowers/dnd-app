#include "core/config.h"
#include "core/spells.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace MyApp {

namespace {

std::string listsDir() {
    static const std::string dir = [] {
        std::string d = dnd::userFile("spell-lists");
        std::error_code ec;
        std::filesystem::create_directories(d, ec);
        return d;
    }();
    return dir;
}

struct ImportState {
    int classIndex = 0; // 0 = any class
    int minLevel = 0, maxLevel = 9;
    int school = 0; // 0 = any school
    std::string search;
    std::set<std::string> selected;
};

struct SpellPageState {
    bool initialized = false;
    std::vector<std::string> lists; // available list names
    std::string current;            // selected list name
    dnd::SpellList spells;
    std::string search;
    std::string newSpell;
    std::string nameBuffer; // new / rename dialog input
    bool renaming = false;
    int preparedCount = 4;
    dnd::SpellList prepared;
    ImportState import;
};

SpellPageState& state() {
    static SpellPageState s;
    return s;
}

void save(SpellPageState& s) {
    if (!dnd::saveSpellList(dnd::spellListPath(listsDir(), s.current), s.spells))
        Toast("Couldn't save the spell list", ToastKind::Error);
}

void selectList(SpellPageState& s, const std::string& name) {
    s.current = name;
    s.spells = dnd::loadSpellList(dnd::spellListPath(listsDir(), name)).value_or(dnd::SpellList{});
    s.prepared.clear();
    settings().currentSpellList = name;
    saveSettings();
}

void refreshLists(SpellPageState& s) { s.lists = dnd::listSpellListNames(listsDir()); }

void initialize(SpellPageState& s) {
    s.initialized = true;
    refreshLists(s);
    if (s.lists.empty()) { // first run: seed "Default" from the bundled list
        const auto seed = dnd::loadSpellList(dnd::resolveAssetPath(settings().spellList)).value_or(dnd::SpellList{});
        dnd::saveSpellList(dnd::spellListPath(listsDir(), "Default"), seed);
        refreshLists(s);
    }
    const std::string wanted = settings().currentSpellList;
    selectList(s, std::find(s.lists.begin(), s.lists.end(), wanted) != s.lists.end() ? wanted : s.lists.front());
}

// Lower-cased name -> 5etools spell, rebuilt when the data is reloaded.
const dnd::Spell* lookupSpell(const FiveToolsStore& store, const std::string& name) {
    static std::unordered_map<std::string, const dnd::Spell*> index;
    static int builtFor = -1;
    if (builtFor != store.generation) {
        index.clear();
        for (const dnd::Spell& spell : store.data.spells) index.emplace(dnd::toLower(spell.name), &spell);
        builtFor = store.generation;
    }
    const auto it = index.find(dnd::toLower(name));
    return it == index.end() ? nullptr : it->second;
}

std::string levelLabel(int level) { return level == 0 ? "Cantrip" : "Level " + std::to_string(level); }

void SpellChips(const dnd::Spell* spell) {
    if (!spell) return;
    const Palette& p = palette();
    ImGui::SameLine();
    ImGui::PushID(spell);
    ui::Chip((levelLabel(spell->level) + "##lvl").c_str(), p.accent);
    ImGui::SameLine();
    ui::Chip((spell->school + "##school").c_str(), p.info);
    ImGui::PopID();
}

// ---- List management ---------------------------------------------------------------------

void DrawListPicker(SpellPageState& s) {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (ImGui::GetFrameHeight() + 8.0f) * 3);
    if (ImGui::BeginCombo("##list", (ICON_FA_USER "  " + s.current).c_str())) {
        for (const auto& name : s.lists)
            if (ImGui::Selectable(name.c_str(), name == s.current)) selectList(s, name);
        ImGui::EndCombo();
    }
    ui::Tooltip("Spell list (one per character)");
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_PLUS, "New list")) {
        s.renaming = false;
        s.nameBuffer.clear();
        ImGui::OpenPopup("list_name");
    }
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_PEN, "Rename list")) {
        s.renaming = true;
        s.nameBuffer = s.current;
        ImGui::OpenPopup("list_name");
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(s.lists.size() <= 1);
    if (ui::IconButton(ICON_FA_TRASH, "Delete list")) {
        ui::RequestConfirm("Delete \"" + s.current + "\"?", "The spell list file will be deleted.", "Delete", [&s] {
            std::error_code ec;
            std::filesystem::remove(dnd::spellListPath(listsDir(), s.current), ec);
            Toast("Deleted \"" + s.current + "\"", ToastKind::Info);
            refreshLists(s);
            selectList(s, s.lists.front());
        });
    }
    ImGui::EndDisabled();

    if (ImGui::BeginPopup("list_name")) {
        ImGui::TextUnformatted(s.renaming ? "Rename list" : "New list");
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        const bool enter = ImGui::InputTextWithHint("##name", "e.g. Elara the Wizard", &s.nameBuffer,
                                                    ImGuiInputTextFlags_EnterReturnsTrue);
        const bool exists = std::find(s.lists.begin(), s.lists.end(), s.nameBuffer) != s.lists.end();
        const bool valid = dnd::isValidListName(s.nameBuffer) && !exists;
        if (!s.nameBuffer.empty() && !valid)
            ImGui::TextColored(palette().warning, exists ? "A list with that name exists." : "Not a valid file name.");
        ImGui::BeginDisabled(!valid);
        if (ui::PrimaryButton(s.renaming ? "Rename" : "Create") || (enter && valid)) {
            if (s.renaming) {
                std::error_code ec;
                std::filesystem::rename(dnd::spellListPath(listsDir(), s.current),
                                        dnd::spellListPath(listsDir(), s.nameBuffer), ec);
                if (ec) Toast("Couldn't rename the list", ToastKind::Error);
            } else {
                dnd::saveSpellList(dnd::spellListPath(listsDir(), s.nameBuffer), {});
            }
            refreshLists(s);
            selectList(s, s.nameBuffer);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
}

// Add field with autocomplete from 5etools spell names.
void DrawAddField(SpellPageState& s, FiveToolsStore& store) {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - 8.0f);
    const bool enter = ImGui::InputTextWithHint("##add", ICON_FA_PLUS "  Add a spell", &s.newSpell,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    const bool inputActive = ImGui::IsItemActive();
    const ImVec2 popupPos(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 2.0f);
    const float popupWidth = ImGui::GetItemRectSize().x;
    ImGui::SameLine();
    const bool clicked = ui::IconButton(ICON_FA_CHECK, "Add");

    auto add = [&](const std::string& name) {
        if (dnd::addSpell(s.spells, name)) {
            save(s);
            s.newSpell.clear();
        } else if (!dnd::trim(name).empty()) {
            Toast("\"" + dnd::trim(name) + "\" is already in the list", ToastKind::Warning);
        }
    };
    if (enter || clicked) {
        add(s.newSpell);
        ImGui::SetKeyboardFocusHere(-1);
    }

    // Suggestions while typing.
    if (inputActive && s.newSpell.size() >= 2 && store.hasSpells()) {
        std::vector<std::pair<int, const dnd::Spell*>> matches;
        for (const dnd::Spell& spell : store.data.spells) {
            const int score = dnd::fuzzyScore(spell.name, s.newSpell);
            if (score > 0) matches.emplace_back(score, &spell);
        }
        std::stable_sort(matches.begin(), matches.end(),
                         [](const auto& a, const auto& b) { return a.first > b.first; });
        // Drop duplicate names (same spell in several books).
        std::vector<const dnd::Spell*> unique;
        for (const auto& m : matches) {
            if (std::none_of(unique.begin(), unique.end(),
                             [&](const dnd::Spell* u) { return u->name == m.second->name; }))
                unique.push_back(m.second);
            if (unique.size() == 8) break;
        }
        if (!unique.empty()) {
            ImGui::SetNextWindowPos(popupPos);
            ImGui::SetNextWindowSize(ImVec2(popupWidth, 0));
            ImGui::Begin("##spell_suggestions", nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                             ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_Tooltip);
            for (const dnd::Spell* spell : unique) {
                ImGui::PushID(spell);
                // MouseDown (not click) so the choice registers before the input loses focus.
                ImGui::Selectable(spell->name.c_str());
                if (ImGui::IsItemHovered() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) add(spell->name);
                ImGui::SameLine(popupWidth - ImGui::GetFontSize() * 7);
                ImGui::TextColored(palette().textMuted, "%s", levelLabel(spell->level).c_str());
                ImGui::PopID();
            }
            ImGui::End();
        }
    }
}

void DrawKnownSpells(SpellPageState& s, FiveToolsStore& store) {
    ui::SearchBox("##filter", s.search, "Filter the list");
    const Palette& p = palette();
    ImGui::BeginChild("##known", ImVec2(0, 0), ImGuiChildFlags_None);
    int toRemove = -1;
    int shown = 0;
    for (int i = 0; i < static_cast<int>(s.spells.size()); ++i) {
        const std::string& name = s.spells[static_cast<std::size_t>(i)];
        if (!dnd::containsIgnoreCase(name, s.search)) continue;
        ++shown;
        ImGui::PushID(i);
        const ImVec2 rowStart = ImGui::GetCursorScreenPos();
        const float rowRight = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        ImGui::AlignTextToFramePadding();
        const dnd::Spell* spell = lookupSpell(store, name);
        ImGui::TextUnformatted(name.c_str());
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (ImGui::IsItemClicked()) OpenReferenceLink("spell:" + name + "|");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ui::ShowTooltip(((spell ? levelLabel(spell->level) + " " + spell->school + "\n" : std::string()) +
                             "Click for the spell card")
                                .c_str());
        // Remove button appears on row hover.
        const ImVec2 rowEnd(rowStart.x + ImGui::GetContentRegionAvail().x, rowStart.y + ImGui::GetFrameHeight());
        if (ImGui::IsMouseHoveringRect(rowStart, rowEnd)) {
            ImGui::SameLine(rowRight - ImGui::GetFrameHeight());
            ImGui::PushStyleColor(ImGuiCol_Text, p.danger);
            if (ImGui::SmallButton(ICON_FA_XMARK)) toRemove = i;
            ImGui::PopStyleColor();
            ui::Tooltip("Remove from list");
        }
        ImGui::PopID();
    }
    if (shown == 0)
        ImGui::TextColored(p.textMuted, s.spells.empty() ? "This list is empty. Add spells above or import them."
                                                         : "No spells match the filter.");
    ImGui::EndChild();

    if (toRemove >= 0) {
        const std::string removed = s.spells[static_cast<std::size_t>(toRemove)];
        s.spells.erase(s.spells.begin() + toRemove);
        save(s);
        Toast("Removed " + removed, ToastKind::Info, [&s, removed, toRemove] {
            s.spells.insert(s.spells.begin() + std::min<int>(toRemove, static_cast<int>(s.spells.size())), removed);
            save(s);
        });
    }
}

// ---- Prepared spells ---------------------------------------------------------------------

void DrawPrepared(ToolContext& ctx, SpellPageState& s) {
    const Palette& p = palette();
    ui::SectionLabel("Spells to prepare");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ImGui::InputInt("##count", &s.preparedCount);
    s.preparedCount = std::clamp(s.preparedCount, 1, 50);
    ImGui::SameLine();
    ImGui::BeginDisabled(s.spells.empty());
    if (ui::PrimaryButton(ICON_FA_SHUFFLE "  Randomize", ImVec2(-FLT_MIN, 0))) {
        s.prepared = dnd::pickSpells(s.spells, s.preparedCount, ctx.rng);
        std::string text;
        for (std::size_t i = 0; i < s.prepared.size() && i < 3; ++i) text += (i ? ", " : "") + s.prepared[i];
        if (s.prepared.size() > 3) text += " and " + std::to_string(s.prepared.size() - 3) + " more";
        PushHistory("spells", ICON_FA_BOOK_OPEN, "Spells", s.current + ": " + text);
    }
    ImGui::EndDisabled();
    if (s.preparedCount > static_cast<int>(s.spells.size()) && !s.spells.empty())
        ImGui::TextColored(p.textMuted, "Only %zu spells in the list; all will be prepared.", s.spells.size());

    ImGui::Spacing();
    if (s.prepared.empty()) {
        ui::EmptyState(ICON_FA_WAND_SPARKLES, "Randomize to pick today's prepared spells.");
        return;
    }
    for (std::size_t i = 0; i < s.prepared.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(p.textMuted, "%2zu", i + 1);
        ImGui::SameLine();
        {
            ScopedFont font(fonts().heading, 1.05f);
            ImGui::TextUnformatted(s.prepared[i].c_str());
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ui::ShowTooltip("Click for the spell card");
        }
        if (ImGui::IsItemClicked()) OpenReferenceLink("spell:" + s.prepared[i] + "|");
        SpellChips(lookupSpell(ctx.data, s.prepared[i]));
        ImGui::PopID();
    }
    ImGui::Spacing();
    std::string text;
    for (const auto& spell : s.prepared) text += spell + "\n";
    ui::CopyButton("copy_prepared", text, "Copy prepared spells");
}

// ---- Import modal ------------------------------------------------------------------------

void DrawImportModal(SpellPageState& s, FiveToolsStore& store) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(vp->WorkSize.x * 0.7f, vp->WorkSize.y * 0.75f), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Import spells from 5etools", nullptr, ImGuiWindowFlags_NoSavedSettings)) return;

    ImportState& im = s.import;
    if (!store.hasSpells()) {
        ui::EmptyState(ICON_FA_DATABASE, "No 5etools spell data loaded. Set it up in Settings.");
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    static std::vector<std::string> classes, schools;
    static int builtFor = -1;
    if (builtFor != store.generation) {
        classes = dnd::spellClassNames(store.data.spells);
        classes.insert(classes.begin(), "Any class");
        std::set<std::string> unique;
        for (const auto& spell : store.data.spells) unique.insert(spell.school);
        schools.assign(unique.begin(), unique.end());
        schools.insert(schools.begin(), "Any school");
        builtFor = store.generation;
        im.classIndex = im.school = 0;
    }

    const float w = ImGui::GetFontSize() * 11;
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("##class", classes[static_cast<std::size_t>(im.classIndex)].c_str())) {
        for (int i = 0; i < static_cast<int>(classes.size()); ++i)
            if (ImGui::Selectable(classes[static_cast<std::size_t>(i)].c_str(), im.classIndex == i)) im.classIndex = i;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("##school", schools[static_cast<std::size_t>(im.school)].c_str())) {
        for (int i = 0; i < static_cast<int>(schools.size()); ++i)
            if (ImGui::Selectable(schools[static_cast<std::size_t>(i)].c_str(), im.school == i)) im.school = i;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w * 1.3f);
    ImGui::DragIntRange2("##levels", &im.minLevel, &im.maxLevel, 0.1f, 0, 9, "From level %d", "to %d",
                         ImGuiSliderFlags_AlwaysClamp);
    ui::Tooltip("Spell levels (0 = cantrips)");
    ImGui::SameLine();
    ui::SearchBox("##search", im.search, "Search by name");

    const std::string className = im.classIndex == 0 ? "" : classes[static_cast<std::size_t>(im.classIndex)];
    std::vector<const dnd::Spell*> matches;
    std::set<std::string> seen; // one row per name (spells appear in several books)
    for (const dnd::Spell* spell : dnd::filterSpells(store.data.spells, className, im.minLevel, im.maxLevel)) {
        if (im.school != 0 && spell->school != schools[static_cast<std::size_t>(im.school)]) continue;
        if (!dnd::containsIgnoreCase(spell->name, im.search)) continue;
        if (seen.insert(spell->name).second) matches.push_back(spell);
    }

    ImGui::Text("%zu spells match - %zu selected", matches.size(), im.selected.size());
    ImGui::SameLine();
    if (ImGui::SmallButton("Select all shown"))
        for (const auto* spell : matches) im.selected.insert(spell->name);
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear selection")) im.selected.clear();

    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    if (ImGui::BeginTable("##spells", 5,
                          ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                              ImGuiTableFlags_Resizable,
                          ImVec2(0, -footer))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Level", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5);
        ImGui::TableSetupColumn("School", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 7);
        ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 4);
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(matches.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const dnd::Spell* spell = matches[static_cast<std::size_t>(row)];
                ImGui::TableNextRow();
                ImGui::PushID(row);
                ImGui::TableNextColumn();
                bool on = im.selected.count(spell->name) > 0;
                if (ImGui::Checkbox("##on", &on)) {
                    if (on)
                        im.selected.insert(spell->name);
                    else
                        im.selected.erase(spell->name);
                }
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(spell->name.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(levelLabel(spell->level).c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(spell->school.c_str());
                ImGui::TableNextColumn();
                ImGui::TextColored(palette().textMuted, "%s", spell->source.c_str());
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }

    auto importSelected = [&](bool replace) {
        const dnd::SpellList before = s.spells;
        if (replace) s.spells.clear();
        int added = 0;
        for (const auto& name : im.selected) added += dnd::addSpell(s.spells, name) ? 1 : 0;
        save(s);
        Toast("Imported " + std::to_string(added) + " spells into " + s.current, ToastKind::Success,
              [&s, before, list = s.current] {
                  if (s.current != list) return;
                  s.spells = before;
                  save(s);
              });
        im.selected.clear();
        ImGui::CloseCurrentPopup();
    };
    ImGui::BeginDisabled(im.selected.empty());
    if (ui::PrimaryButton(("Add " + std::to_string(im.selected.size()) + " to list").c_str())) importSelected(false);
    ImGui::SameLine();
    if (ui::DangerButton("Replace list")) importSelected(true);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace

bool AddSpellToCurrentList(const std::string& spell) {
    SpellPageState& s = state();
    if (!s.initialized) initialize(s);
    if (s.current.empty()) {
        Toast("Open a spell list on the Spells page first", ToastKind::Warning);
        return false;
    }
    if (std::find(s.spells.begin(), s.spells.end(), spell) != s.spells.end()) {
        Toast(spell + " is already in " + s.current, ToastKind::Info);
        return false;
    }
    s.spells.push_back(spell);
    save(s);
    Toast("Added " + spell + " to " + s.current, ToastKind::Success);
    return true;
}

std::vector<std::string> PreparedSpellsFor(const std::string& listName) {
    const SpellPageState& s = state();
    if (s.current != listName) return {};
    return {s.prepared.begin(), s.prepared.end()};
}

void DrawSpellPage(ToolContext& ctx) {
    SpellPageState& s = state();
    if (!s.initialized) initialize(s);

    const float avail = ImGui::GetContentRegionAvail().x;
    const bool twoPanes = avail > ImGui::GetFontSize() * 40;
    const float leftWidth = twoPanes ? (avail - ImGui::GetStyle().ItemSpacing.x) * 0.45f : avail;
    const float height = twoPanes ? ImGui::GetContentRegionAvail().y : ImGui::GetFontSize() * 22;

    ImGui::BeginChild("##left", ImVec2(leftWidth, height));
    ui::BeginCard("known", "Spell list", ICON_FA_BOOK, height);
    DrawListPicker(s);
    DrawAddField(s, ctx.data);
    if (ImGui::Button(ICON_FA_FILE_IMPORT "  Import from 5etools", ImVec2(-FLT_MIN, 0))) {
        ctx.data.ensureLoaded();
        ImGui::OpenPopup("Import spells from 5etools");
    }
    DrawImportModal(s, ctx.data);
    ImGui::Text("%zu spells", s.spells.size());
    DrawKnownSpells(s, ctx.data);
    ui::EndCard();
    ImGui::EndChild();

    if (twoPanes) ImGui::SameLine();
    ImGui::BeginChild("##right", ImVec2(0, height));
    ui::BeginCard("prepared", "Prepared today", ICON_FA_WAND_SPARKLES, height);
    DrawPrepared(ctx, s);
    ui::EndCard();
    ImGui::EndChild();
}

} // namespace MyApp

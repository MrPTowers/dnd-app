// Characters page: edit mode (identity, snapshots, sheet settings).

#include "ui/characters_page_internal.h"

#include "core/player_sheet.h"
#include "core/text.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>

namespace MyApp::chars {

void DrawIdentity(SheetState& s, dnd::Character& c) { // edit mode (the header bar shows these otherwise)
    bool changed = false;
    const float w = ImGui::GetFontSize() * 12;
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Name", &c.name);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Player", &c.player);
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Species", &c.species);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Background", &c.background);
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Alignment", &c.alignment);
    ImGui::SameLine();
    int edition = c.edition == 2024 ? 1 : 0;
    const char* editions[] = {"2014 rules", "2024 rules"};
    if (ui::SegmentedControl("sheet_edition", editions, 2, &edition)) {
        c.edition = edition == 1 ? 2024 : 2014;
        changed = true;
    }
    ImGui::BeginDisabled(s.portraitPicker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_IMAGE "  Portrait...")) {
        s.portraitFor = c.name;
        s.portraitPicker.openFile("Choose a portrait for " + c.name, "",
                                  std::vector<std::string>{"Images", "*.png *.jpg *.jpeg *.gif *.bmp"});
    }
    ImGui::EndDisabled();
    if (!c.portrait.empty()) {
        ImGui::SameLine();
        if (ui::Button("Remove portrait")) {
            c.portrait.clear();
            changed = true;
        }
    }
    ui::SectionLabel("Classes");
    int remove = -1;
    for (std::size_t i = 0; i < c.classes.size(); ++i) {
        auto& k = c.classes[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        changed |= ImGui::InputText("##class", &k.name);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
        changed |= ImGui::InputTextWithHint("##sub", "Subclass", &k.subclass);
        ImGui::SameLine();
        changed |= EditInt("Level", k.level, 1, 20, ImGui::GetFontSize() * 5.5f);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4);
        const char* dice[] = {"d6", "d8", "d10", "d12"};
        int die = k.hitDie == 6 ? 0 : k.hitDie == 10 ? 2 : k.hitDie == 12 ? 3 : 1;
        if (ImGui::Combo("Hit die", &die, dice, 4)) {
            k.hitDie = die == 0 ? 6 : die == 2 ? 10 : die == 3 ? 12 : 8;
            changed = true;
        }
        if (c.classes.size() > 1) {
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##remove_class")) remove = static_cast<int>(i);
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.classes.erase(c.classes.begin() + remove);
        changed = true;
    }
    if (ImGui::SmallButton(ICON_FA_PLUS " Add a class")) {
        c.classes.push_back({"Wizard", "", 1, 6, 0});
        changed = true;
    }
    if (changed) markDirty(s);
}

// Snapshots: save the character as it is, then see what changed since, restore it (after saving the current
// state as "Before restore") or delete it.
void DrawSnapshots(SheetState& s, dnd::Character& c, std::size_t index) {
    const Palette& p = palette();
    static std::string label;
    ImGui::TextUnformatted("Snapshots");
    ui::WrapText(p.textMuted, "A copy of the sheet to compare with or go back to (before a level up, say).");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    ImGui::InputTextWithHint("##snaplabel", "Label (Before level 5)", &label);
    ImGui::SameLine();
    if (ui::PrimaryButton(ICON_FA_CAMERA " Save a snapshot")) {
        std::string error;
        if (c.file.empty())
            Toast("Save the character first", ToastKind::Warning);
        else if (dnd::saveSnapshot(c, dnd::trim(label).empty() ? "Snapshot" : dnd::trim(label), "", &error)) {
            c.snapshots = dnd::listSnapshots(c);
            Toast("Saved a snapshot of " + c.name, ToastKind::Success);
            label.clear();
        } else {
            Toast("Couldn't save the snapshot: " + error, ToastKind::Error);
        }
    }
    ImGui::Separator();
    if (c.snapshots.empty()) ImGui::TextColored(p.textMuted, "No snapshots yet.");
    const float width = ImGui::GetFontSize() * 30;
    std::optional<std::size_t> restore, remove;
    for (std::size_t i = 0; i < c.snapshots.size(); ++i) {
        const auto& snap = c.snapshots[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextUnformatted(snap.label.empty() ? "Snapshot" : snap.label.c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s", snap.time.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_ROTATE_LEFT " Restore")) restore = i;
        ui::Tooltip("Go back to this snapshot (the sheet as it is now is saved as a snapshot first)");
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_TRASH)) remove = i;
        ui::Tooltip("Delete this snapshot");
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        ImGui::TextColored(p.textMuted, "Since then: %s", snap.changes.empty() ? "no changes" : snap.changes.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Separator();
        ImGui::PopID();
    }
    if (restore) {
        const auto snap = dnd::loadSnapshot(c.snapshots[*restore].file);
        std::string error;
        if (!snap)
            Toast("Couldn't read that snapshot", ToastKind::Error);
        else if (!dnd::saveSnapshot(c, "Before restore", "", &error))
            Toast("Couldn't save the current sheet first: " + error, ToastKind::Error);
        else {
            const std::string when = c.snapshots[*restore].time;
            c = dnd::restoredFromSnapshot(c, *snap);
            c.snapshots = dnd::listSnapshots(c);
            saveNow(s, c, index);
            Toast("Restored " + c.name + " to " + when, ToastKind::Success);
            ImGui::CloseCurrentPopup();
        }
    }
    if (remove) {
        const std::string file = c.snapshots[*remove].file, what = c.snapshots[*remove].label;
        ImGui::CloseCurrentPopup(); // the list is read again when it opens
        ui::RequestConfirm("Delete the snapshot " + what + "?", "It can't be brought back.", "Delete", [file] {
            std::error_code ec;
            std::filesystem::remove(std::filesystem::u8path(file), ec);
        });
    }
}

// Character settings, like D&D Beyond's: optional rules for one character. The DM sets them here; the
// player page and its level up follow them.
bool DrawCharacterSettings(dnd::Character& c) {
    dnd::CharacterSettings& set = c.settings;
    const Palette& p = palette();
    bool changed = false;
    ImGui::TextUnformatted("Character settings");
    ui::WrapText(p.textMuted, "Optional rules for this character; the player page follows them.");
    ImGui::Separator();
    const float w = ImGui::GetFontSize() * 14;
    {
        const char* labels[] = {"Player's choice", "Fixed (average)", "Rolled"};
        const char* values[] = {"", "fixed", "rolled"};
        int at = set.hpType == "fixed" ? 1 : set.hpType == "rolled" ? 2 : 0;
        ImGui::SetNextItemWidth(w);
        if (ImGui::Combo("Level-up hit points", &at, labels, 3)) {
            set.hpType = values[at];
            changed = true;
        }
        ui::Tooltip("What level up on the player page offers for new hit points");
    }
    {
        const char* labels[] = {"Campaign setting", "Off", "Carrying capacity (15 x STR)", "Variant (5x / 10x STR)"};
        const char* values[] = {"", "off", "on", "variant"};
        int at = set.encumbrance == "off" ? 1 : set.encumbrance == "on" ? 2 : set.encumbrance == "variant" ? 3 : 0;
        ImGui::SetNextItemWidth(w);
        if (ImGui::Combo("Encumbrance", &at, labels, 4)) {
            set.encumbrance = values[at];
            changed = true;
        }
        ui::Tooltip("Variant: over 5 x STR lb is encumbered (speed -10 ft.), over 10 x STR heavily encumbered "
                    "(speed -20 ft., disadvantage on STR, DEX and CON rolls and attacks)");
    }
    changed |= ImGui::Checkbox("Coins have weight (50 per lb)", &set.coinWeight);
    changed |= ImGui::Checkbox("Multiclass requirements (13 in the class's abilities)", &set.multiclassRules);
    ImGui::SetNextItemWidth(w);
    if (ImGui::SliderInt("Ability score cap", &set.abilityCap, 10, 30)) changed = true;
    ui::Tooltip("The highest an ability score goes with Ability Score Improvements at level up (normally 20)");
    // Ability score methods for Manage character on the player page (#357).
    ImGui::TextUnformatted("Ability score methods");
    ui::Tooltip("What Manage character offers for the base scores. None ticked: the builder rules' methods for a "
                "built character, else all four");
    {
        const std::vector<std::string> now = dnd::scoreMethods(c);
        static const std::pair<const char*, const char*> kMethods[] = {
            {"pointbuy", "Point buy"}, {"array", "Standard array"}, {"roll", "Rolled"}, {"manual", "Manual"}};
        bool first = true;
        for (const auto& [id, label] : kMethods) {
            if (!first) ui::FlowSameLine(ImGui::CalcTextSize(label).x + ImGui::GetFrameHeight() * 2);
            first = false;
            bool on = std::find(now.begin(), now.end(), id) != now.end();
            if (ImGui::Checkbox(label, &on)) {
                std::vector<std::string> next;
                for (const auto& [other, ignored] : kMethods)
                    if (other == std::string(id) ? on : std::find(now.begin(), now.end(), other) != now.end())
                        next.emplace_back(other);
                set.scoreMethods = next;
                changed = true;
            }
        }
    }
    // The rolled set the player keeps (rolled once); clearing it lets them roll again.
    {
        nlohmann::json origin = nlohmann::json::parse(c.origin.empty() ? "{}" : c.origin, nullptr, false);
        if (origin.is_object() && origin.contains("rolls") && origin["rolls"].is_array()) {
            std::string rolls;
            for (const auto& r : origin["rolls"]) rolls += (rolls.empty() ? "" : ", ") + r.dump();
            ui::FitTextColored(p.textMuted, ("Rolled scores: " + rolls).c_str());
            ui::FlowSameLine(ImGui::CalcTextSize("Clear").x + ImGui::GetStyle().FramePadding.x * 2);
            if (ui::Button("Clear")) {
                origin.erase("rolls");
                c.origin = origin.empty() ? "" : origin.dump();
                changed = true;
            }
            ui::Tooltip("Lets the player roll a new set in Manage character");
        }
    }
    if (!(set == dnd::CharacterSettings{}) && ImGui::SmallButton("Reset to the defaults")) {
        set = dnd::CharacterSettings{};
        changed = true;
    }
    return changed;
}

} // namespace MyApp::chars

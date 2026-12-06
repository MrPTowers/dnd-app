// Encounter setups (#258): encounters planned ahead, kept in the campaign or in the world (seen by every campaign
// in it), with a difficulty preview for the party, run by adding their monsters to the tracker, and shared as a
// JSON file. A window of its own, opened from the Encounter page and from the Reference's "Add to...".

#include "core/encounter_setups.h"
#include "core/difficulty.h"
#include "core/reorganize.h" // detectWorldFolder
#include "core/storage.h"
#include "core/text.h"
#include "core/world_homebrew.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <portable-file-dialogs.h>

#include <algorithm>
#include <cstdio>
#include <memory>

namespace MyApp {

namespace {

// One setups file: the campaign's or the world's.
struct SetupsFile {
    std::string key; // what it was loaded for: reload when it changes
    std::string rel, abs;
    dnd::FileStamp stamp;
    double checked = 0.0;
    std::vector<dnd::EncounterSetup> list;
    std::string error;
};

struct SetupsState {
    bool open = false;
    SetupsFile files[2];   // the campaign's, the world's
    int selectedFile = -1; // 0 campaign, 1 world
    std::string selectedId;
    std::string search;
    bool overrideParty = false;
    int partySize = 4, partyLevel = 3;
    std::unique_ptr<pfd::open_file> importPicker;
    int importInto = 0;
    std::unique_ptr<pfd::save_file> exportPicker;
    std::string exportJson;
    // "New setup..." from the Reference: the monster to start it with.
    bool askNew = false;
    dnd::SetupMonster newMonster;
    std::string newName;
    int newInto = 0;
};

SetupsState& state() {
    static SetupsState s;
    return s;
}

std::string worldFolder() {
    std::string world;
    if (campaigns().active() && dnd::worldFolderOfCampaign(campaigns().campaign->folder(), world)) return world;
    return vaultStore().ready() ? dnd::detectWorldFolder(vaultStore().index()) : "";
}

void load(SetupsFile& f) {
    f.error.clear();
    f.list.clear();
    f.stamp = dnd::fileStamp(f.abs);
    if (f.abs.empty() || !f.stamp.exists) return;
    std::string error;
    f.list = dnd::parseEncounterSetups(dnd::readFile(f.abs).value_or(""), &error);
    if (!error.empty()) f.error = "Couldn't read " + f.rel + " (" + error + "). Saving will replace it.";
}

// Follows the vault, the open campaign and its world, and the files changing on disk (a sync).
void refresh(SetupsState& s) {
    const bool ready = vaultStore().ready();
    const std::string folders[2] = {ready && campaigns().active() ? campaigns().campaign->folder() : "",
                                    ready ? worldFolder() : ""};
    const double now = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    for (int i = 0; i < 2; ++i) {
        SetupsFile& f = s.files[i];
        // The world file needs a vault; the campaign file needs an open campaign.
        const bool has = ready && (i == 1 || campaigns().active());
        const std::string key = has ? vaultStore().root() + "|" + folders[i] : "";
        if (key != f.key) {
            f.key = key;
            f.rel = has ? dnd::encounterSetupsPath(folders[i]) : "";
            f.abs = has ? vaultStore().index().absolutePath(f.rel) : "";
            load(f);
            if (s.selectedFile == i) s.selectedId.clear();
            continue;
        }
        if (f.abs.empty() || now - f.checked < 2.0) continue;
        f.checked = now;
        if (dnd::fileStamp(f.abs) != f.stamp) load(f);
    }
}

bool save(SetupsFile& f) {
    if (f.abs.empty()) {
        Toast("Connect your Obsidian vault first: setups are saved in it.", ToastKind::Error);
        return false;
    }
    std::string error;
    if (!dnd::writeFileAtomic(f.abs, dnd::encounterSetupsJson(f.list), &error)) {
        Toast("Couldn't save " + f.rel + ": " + error, ToastKind::Error);
        return false;
    }
    f.stamp = dnd::fileStamp(f.abs);
    f.error.clear();
    return true;
}

dnd::EncounterSetup* selected(SetupsState& s) {
    if (s.selectedFile < 0 || s.selectedId.empty()) return nullptr;
    for (auto& e : s.files[s.selectedFile].list)
        if (e.id == s.selectedId) return &e;
    return nullptr;
}

std::string fmtMultiplier(double x) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%.1f", x);
    return buf;
}

dnd::SetupMonster setupMonster(const dnd::Monster& m) { return {m.key(), m.name, m.challenge, m.xp, 1}; }

// Adds a new setup to file `into` (with `first` in it when given), selects it and saves.
void createSetup(SetupsState& s, int into, const std::string& name, const dnd::SetupMonster* first) {
    SetupsFile& f = s.files[into];
    dnd::EncounterSetup e;
    e.id = dnd::newSetupId(f.list);
    e.name = dnd::uniqueSetupName(f.list, name);
    if (first) e.add(*first);
    f.list.push_back(e);
    if (save(f)) {
        s.selectedFile = into;
        s.selectedId = e.id;
        s.open = true;
    }
}

int defaultFile(const SetupsState& s) { return s.files[0].abs.empty() ? 1 : 0; }

// The setups list on the left: both files, each with its "New" button.
void drawList(SetupsState& s) {
    const Palette& p = palette();
    for (int i = 0; i < 2; ++i) {
        SetupsFile& f = s.files[i];
        ImGui::PushID(i);
        if (i == 1) ImGui::Spacing();
        ui::SectionLabel(i == 0 ? "This campaign" : "The world (every campaign)");
        if (f.abs.empty()) {
            ui::WrapText(p.textMuted, i == 0 ? "Open a campaign to keep setups in it." : "Connect your vault first.");
            ImGui::PopID();
            continue;
        }
        if (!f.error.empty()) ui::WrapText(p.warning, f.error);
        for (const auto& e : f.list) {
            ImGui::PushID(e.id.c_str());
            const bool sel = s.selectedFile == i && s.selectedId == e.id;
            if (ui::FitSelectable(e.name + "##setup", sel)) {
                s.selectedFile = i;
                s.selectedId = e.id;
            }
            ImGui::PopID();
        }
        if (ImGui::SmallButton(ICON_FA_PLUS "  New")) createSetup(s, i, "New encounter", nullptr);
        ImGui::SameLine();
        ImGui::BeginDisabled(s.importPicker != nullptr || !pfd::settings::available());
        if (ImGui::SmallButton(ICON_FA_FILE_IMPORT "  Import...")) {
            s.importInto = i;
            s.importPicker = std::make_unique<pfd::open_file>("Import encounter setups", "",
                                                              std::vector<std::string>{"JSON", "*.json"});
        }
        ImGui::EndDisabled();
        ui::Tooltip("Adds the setups from a JSON file exported here (on this or another computer)");
        ImGui::PopID();
    }
}

// The difficulty of a setup for the campaign party, or the party typed in.
void drawDifficulty(SetupsState& s, const dnd::EncounterSetup& e) {
    const Palette& p = palette();
    const int edition = settings().rulesEdition;
    const CampaignStore& camp = campaigns();
    const bool campaignParty = camp.active() && !camp.party.empty() && !s.overrideParty;
    std::vector<int> levels;
    if (campaignParty)
        for (const auto& m : camp.party) levels.push_back(m.level);
    else
        levels.assign(static_cast<std::size_t>(std::max(1, s.partySize)), s.partyLevel);
    const auto r = dnd::rateEncounter(levels, e.monsterXp(), edition);
    const int tiers = static_cast<int>(dnd::difficultyNames(edition).size());
    const ImVec4 colors[] = {p.success, p.info, p.warning, p.danger};
    const ImVec4 color = r.rating < 0 ? p.textMuted
                         : tiers == 3 ? (r.rating == 0   ? p.success
                                         : r.rating == 1 ? p.warning
                                                         : p.danger)
                                      : colors[std::min(r.rating, 3)];
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, ICON_FA_SCALE_BALANCED "  Difficulty");
    ImGui::SameLine();
    ui::Chip(r.monsterCount == 0 ? "No monsters" : dnd::difficultyLabel(edition, r.rating).c_str(), color);
    const std::string xp = (edition == 2024 || r.multiplier == 1.0)
                               ? std::to_string(r.adjustedXp) + " XP"
                               : std::to_string(r.adjustedXp) + " XP (" + std::to_string(r.totalXp) + " x " +
                                     fmtMultiplier(r.multiplier) + ")";
    const std::string party = campaignParty
                                  ? std::to_string(levels.size()) + " PCs from " + camp.campaign->name()
                                  : std::to_string(s.partySize) + " PCs at level " + std::to_string(s.partyLevel);
    const std::string line = xp + "  -  " + party + "  -  " + (edition == 2024 ? "2024" : "2014") + " rules";
    ui::FlowSameLine(ImGui::CalcTextSize(line.c_str()).x);
    ui::FitText(line, ImGui::GetContentRegionAvail().x);
    const bool canUseCampaign = camp.active() && !camp.party.empty();
    if (canUseCampaign) {
        ImGui::Checkbox("Another party", &s.overrideParty);
        ui::Tooltip("Rate it for a party you type in instead of the campaign's");
    }
    if (!canUseCampaign || s.overrideParty) {
        if (canUseCampaign) ImGui::SameLine();
        const float em = ImGui::GetFontSize();
        ImGui::SetNextItemWidth(em * 6);
        if (ImGui::InputInt("PCs##party_size", &s.partySize)) s.partySize = std::clamp(s.partySize, 1, 12);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(em * 6);
        if (ImGui::InputInt("Level##party_level", &s.partyLevel)) s.partyLevel = std::clamp(s.partyLevel, 1, 20);
    }
}

// Monster search: the bestiary for the rules edition, a click adds one.
bool drawMonsterSearch(SetupsState& s, dnd::EncounterSetup& e) {
    ui::SearchBox("##setup_search", s.search, "Add a monster...");
    if (dnd::trim(s.search).empty()) return false;
    const std::string q = dnd::toLower(dnd::trim(s.search));
    bool changed = false;
    int shown = 0;
    const float em = ImGui::GetFontSize();
    ui::BeginPanel("##setup_matches", ImVec2(-FLT_MIN, em * 9));
    for (const dnd::Monster* m : MonstersForEdition()) {
        if (dnd::toLower(m->name).find(q) == std::string::npos) continue;
        if (++shown > 60) break;
        ImGui::PushID(m->key().c_str());
        if (ui::FitSelectable(m->name + "  (CR " + m->challenge + ", " + m->source + ")")) {
            changed = e.add(setupMonster(*m));
        }
        ImGui::PopID();
    }
    if (shown == 0) ImGui::TextColored(palette().textMuted, "No monster matches.");
    ui::EndPanel();
    return changed;
}

// Adds the setup's monsters to the encounter tracker and goes there.
void run(ToolContext& ctx, const dnd::EncounterSetup& e) {
    int added = 0;
    std::vector<std::string> missing;
    for (const auto& m : e.monsters) {
        if (AddMonsterToEncounter(ctx, m.key, m.count))
            added += m.count;
        else
            missing.push_back(m.name);
    }
    if (added > 0) {
        Toast("Added " + std::to_string(added) + (added == 1 ? " monster" : " monsters") + " from " + e.name,
              ToastKind::Success);
        if (ctx.navigate) ctx.navigate("encounter");
    }
    if (!missing.empty()) {
        std::string names;
        for (const auto& n : missing) names += (names.empty() ? "" : ", ") + n;
        Toast("Not in the bestiary for these rules: " + names, ToastKind::Error);
    }
}

void drawEditor(ToolContext& ctx, SetupsState& s) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    dnd::EncounterSetup* e = selected(s);
    if (!e) {
        ui::EmptyState(ICON_FA_CHESS_ROOK, "Pick a setup on the left, or make a new one.");
        return;
    }
    SetupsFile& f = s.files[s.selectedFile];
    bool changed = false;
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##setup_name", "Name", &e->name);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        const std::string name = dnd::trim(e->name);
        e->name.clear(); // so its own name doesn't count as taken
        e->name = dnd::uniqueSetupName(f.list, name);
        changed = true;
    }
    ImGui::InputTextMultiline("##setup_notes", &e->notes, ImVec2(-FLT_MIN, em * 4));
    if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
    if (e->notes.empty() && !ImGui::IsItemActive()) {
        const ImVec2 at = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddText(
            ImVec2(at.x + ImGui::GetStyle().FramePadding.x, at.y + ImGui::GetStyle().FramePadding.y),
            ImGui::GetColorU32(p.textMuted), "Notes: where, tactics, treasure...");
    }
    ImGui::Spacing();
    drawDifficulty(s, *e);
    ImGui::Spacing();

    if (e->monsters.empty()) ui::WrapText(p.textMuted, "No monsters yet: search for them below.");
    int remove = -1;
    if (!e->monsters.empty() &&
        ImGui::BeginTable("##setup_monsters", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("Monster", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("CR", ImGuiTableColumnFlags_WidthFixed, em * 3);
        ImGui::TableSetupColumn("How many", ImGuiTableColumnFlags_WidthFixed, em * 6.5f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        for (std::size_t i = 0; i < e->monsters.size(); ++i) {
            dnd::SetupMonster& m = e->monsters[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            const bool known = FindMonster(m.key) != nullptr;
            if (known)
                ui::FitText(m.name, ImGui::GetContentRegionAvail().x);
            else
                ui::FitTextColored(p.warning, m.name + " (not in the bestiary)", ImGui::GetContentRegionAvail().x);
            ImGui::TableNextColumn();
            ui::FitTextColored(p.textMuted, m.challenge.empty() ? "-" : m.challenge, ImGui::GetContentRegionAvail().x);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputInt("##count", &m.count)) {
                m.count = std::clamp(m.count, 1, 99);
                changed = true;
            }
            ImGui::TableNextColumn();
            if (ui::IconOnlyButton(ICON_FA_XMARK, "##remove")) remove = static_cast<int>(i);
            ui::Tooltip("Remove");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (remove >= 0) {
        e->monsters.erase(e->monsters.begin() + remove);
        changed = true;
    }
    if (drawMonsterSearch(s, *e)) changed = true;
    ImGui::Spacing();

    ImGui::BeginDisabled(e->monsters.empty());
    const char* runLabel = ICON_FA_PLAY "  Run it";
    const bool runIt = ui::PrimaryButton(runLabel);
    ImGui::EndDisabled();
    ui::Tooltip("Adds these monsters to the encounter tracker");
    const int other = 1 - s.selectedFile;
    const std::string moveLabel =
        std::string(ICON_FA_ARROW_RIGHT_ARROW_LEFT "  ") + (other == 1 ? "Move to the world" : "Move to the campaign");
    bool moveIt = false, exportIt = false, deleteIt = false;
    if (!s.files[other].abs.empty()) {
        ui::FlowSameLine(ui::ButtonWidth(moveLabel.c_str()));
        moveIt = ImGui::Button(moveLabel.c_str());
        ui::Tooltip(other == 1 ? "Every campaign in the world sees setups kept there"
                               : "Only this campaign will see it");
    }
    const char* exportLabel = ICON_FA_FILE_EXPORT "  Export...";
    ui::FlowSameLine(ui::ButtonWidth(exportLabel));
    ImGui::BeginDisabled(s.exportPicker != nullptr || !pfd::settings::available());
    exportIt = ImGui::Button(exportLabel);
    ImGui::EndDisabled();
    ui::Tooltip("Saves this setup as a JSON file to share (Import reads it)");
    const char* deleteLabel = ICON_FA_TRASH "  Delete";
    ui::FlowSameLine(ui::ButtonWidth(deleteLabel));
    deleteIt = ui::DangerButton(deleteLabel);

    if (changed) save(f);
    if (runIt) run(ctx, *e);
    if (moveIt) {
        const dnd::EncounterSetup copy = *e;
        SetupsFile& to = s.files[other];
        dnd::mergeEncounterSetups(to.list, {copy});
        if (save(to)) {
            const std::string newId = to.list.back().id;
            f.list.erase(std::remove_if(f.list.begin(), f.list.end(),
                                        [&copy](const dnd::EncounterSetup& x) { return x.id == copy.id; }),
                         f.list.end());
            save(f);
            s.selectedFile = other;
            s.selectedId = newId;
        }
    } else if (exportIt) {
        s.exportJson = dnd::encounterSetupsJson({*e});
        s.exportPicker = std::make_unique<pfd::save_file>("Export " + e->name, e->name + ".json",
                                                          std::vector<std::string>{"JSON", "*.json"});
    } else if (deleteIt) {
        const int file = s.selectedFile;
        const std::string id = e->id;
        ui::RequestConfirm("Delete setup", "Delete \"" + e->name + "\"? This can't be undone.", "Delete", [file, id]() {
            SetupsState& st = state();
            auto& list = st.files[file].list;
            list.erase(
                std::remove_if(list.begin(), list.end(), [&id](const dnd::EncounterSetup& x) { return x.id == id; }),
                list.end());
            save(st.files[file]);
            if (st.selectedFile == file && st.selectedId == id) st.selectedId.clear();
        });
    }
}

// The file dialogs, polled each frame.
void pollPickers(SetupsState& s) {
    if (s.importPicker && s.importPicker->ready(0)) {
        const auto files = s.importPicker->result();
        s.importPicker.reset();
        if (!files.empty()) {
            std::string error;
            const auto incoming = dnd::parseEncounterSetups(dnd::readFile(files[0]).value_or(""), &error);
            SetupsFile& f = s.files[s.importInto];
            if (!error.empty()) {
                Toast("That isn't an encounter setups file (" + error + ")", ToastKind::Error);
            } else if (incoming.empty()) {
                Toast("The file has no setups in it", ToastKind::Info);
            } else {
                const int n = dnd::mergeEncounterSetups(f.list, incoming);
                if (save(f)) {
                    Toast("Imported " + std::to_string(n) + (n == 1 ? " setup" : " setups"), ToastKind::Success);
                    s.selectedFile = s.importInto;
                    s.selectedId = f.list.back().id;
                }
            }
        }
    }
    if (s.exportPicker && s.exportPicker->ready(0)) {
        std::string path = s.exportPicker->result();
        s.exportPicker.reset();
        if (!path.empty()) {
            if (path.size() < 5 || dnd::toLower(path.substr(path.size() - 5)) != ".json") path += ".json";
            std::string error;
            if (dnd::writeFileAtomic(path, s.exportJson, &error))
                Toast("Exported to " + path, ToastKind::Success);
            else
                Toast("Couldn't export: " + error, ToastKind::Error);
        }
    }
}

// "New setup..." from the Reference: asks for a name and where to keep it.
void drawNewDialog(SetupsState& s) {
    if (std::exchange(s.askNew, false)) ImGui::OpenPopup("New encounter setup");
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowSize(ImVec2(em * 24, 0), ImGuiCond_Always);
    if (!ImGui::BeginPopupModal("New encounter setup", nullptr,
                                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ui::WrapText(palette().textMuted, "Starts with one " + s.newMonster.name + ".");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool enter =
        ImGui::InputTextWithHint("##new_setup_name", "Name", &s.newName, ImGuiInputTextFlags_EnterReturnsTrue);
    if (!s.files[0].abs.empty()) {
        const char* const where[] = {"This campaign", "The world"};
        ui::SegmentedControl("##new_setup_where", where, 2, &s.newInto, -FLT_MIN);
    }
    if (ui::PrimaryButton("Create") || enter) {
        createSetup(s, s.newInto, s.newName, &s.newMonster);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace

void OpenEncounterSetups() {
    SetupsState& s = state();
    s.open = true;
    ImGui::SetWindowFocus("###encounter_setups");
}

void DrawEncounterSetupsWindow(ToolContext& ctx) {
    SetupsState& s = state();
    pollPickers(s);
    drawNewDialog(s);
    if (!s.open) return;
    refresh(s);
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowSize(ImVec2(em * 46, em * 32), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(ICON_FA_CHESS_ROOK "  Encounter setups###encounter_setups", &s.open)) {
        if (s.selectedFile >= 0 && !selected(s)) s.selectedId.clear();
        if (s.selectedId.empty())
            for (int i = 0; i < 2 && s.selectedId.empty(); ++i)
                if (!s.files[i].list.empty()) {
                    s.selectedFile = i;
                    s.selectedId = s.files[i].list.front().id;
                }
        const float listWidth = std::clamp(ImGui::GetContentRegionAvail().x * 0.32f, em * 10, em * 16);
        ui::BeginPanel("##setup_list", ImVec2(listWidth, 0), 0, 0);
        drawList(s);
        ui::EndPanel();
        ImGui::SameLine();
        ImGui::BeginChild("##setup_editor", ImVec2(0, 0));
        drawEditor(ctx, s);
        ImGui::EndChild();
    }
    ImGui::End();
}

bool EncounterSetupsAvailable() { return vaultStore().ready(); }

void DrawAddToSetupMenu(const dnd::Monster& m) {
    SetupsState& s = state();
    refresh(s);
    if (!EncounterSetupsAvailable()) return;
    if (!ImGui::BeginMenu(ICON_FA_CHESS_ROOK "  An encounter setup")) return;
    const dnd::SetupMonster monster = setupMonster(m);
    bool any = false;
    for (int i = 0; i < 2; ++i) {
        SetupsFile& f = s.files[i];
        if (f.abs.empty() || f.list.empty()) continue;
        if (any) ImGui::Separator();
        any = true;
        ImGui::TextDisabled("%s", i == 0 ? "This campaign" : "The world");
        for (auto& e : f.list) {
            ImGui::PushID(i);
            ImGui::PushID(e.id.c_str());
            if (ui::FitSelectable(e.name)) {
                e.add(monster);
                if (save(f)) Toast("Added " + m.name + " to " + e.name, ToastKind::Success);
            }
            ImGui::PopID();
            ImGui::PopID();
        }
    }
    if (any) ImGui::Separator();
    if (ImGui::MenuItem(ICON_FA_PLUS "  New setup...")) {
        s.askNew = true;
        s.newMonster = monster;
        s.newName = m.name + " encounter";
        s.newInto = defaultFile(s);
    }
    ImGui::EndMenu();
}

} // namespace MyApp

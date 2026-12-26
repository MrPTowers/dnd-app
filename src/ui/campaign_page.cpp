// Campaign page: connect the Obsidian vault, pick a campaign folder, and manage the party,
// saved encounters and loot log stored in "<campaign>/DnD Toolbox/".

#include "core/clock.h"
#include "core/note.h"
#include "core/note_templates.h"
#include "core/recap.h"
#include "core/shop.h"
#include "core/statblock.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/ddb_import_dialog.h"
#include "ui/fonts.h"
#include "ui/markdown_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include "ui/file_picker.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>

namespace MyApp {

namespace {

struct CampaignPageState {
    std::string vaultInput;
    std::string linkFolder;
    std::string saveName;
    FilePicker folderDialog;
};

CampaignPageState& state() {
    static CampaignPageState s;
    return s;
}

// ---- Vault -----------------------------------------------------------------------------------

void DrawVaultPicker(bool compact) {
    CampaignPageState& s = state();
    CampaignStore& store = campaigns();
    const Palette& p = palette();

    if (store.vaultConnected()) {
        ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK);
        ImGui::SameLine();
        ImGui::TextWrapped("Vault: %s", settings().vaultPath.c_str());
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
        ImGui::TextWrapped("Campaign data (party, encounters, loot log) is stored as notes in your Obsidian vault, so "
                           "Obsidian Sync carries it to every device.");
        ImGui::PopStyleColor();
    }

    static std::vector<std::string> detected;
    static bool scanned = false;
    if (!scanned) {
        detected = dnd::detectObsidianVaults();
        scanned = true;
    }
    for (const std::string& vault : detected) {
        if (vault == settings().vaultPath) continue;
        ImGui::PushID(vault.c_str());
        if (ui::PrimaryButton(ICON_FA_LINK "  Use")) {
            if (store.setVault(vault)) Toast("Connected to " + vault, ToastKind::Success);
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(vault.c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "(found in Obsidian's settings)");
        ImGui::PopID();
    }

    if (compact && store.vaultConnected()) return;
    // The input takes what the two buttons leave, but never less than about 12 em: then the buttons wrap below.
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float browseW = ui::ButtonWidth(ICON_FA_FOLDER_OPEN "  Browse"), connectW = ui::ButtonWidth("Connect");
    ImGui::SetNextItemWidth(
        std::max(ImGui::GetFontSize() * 12, ImGui::GetContentRegionAvail().x - browseW - connectW - spacing * 2));
    ImGui::InputTextWithHint("##vault", "Path to your Obsidian vault folder", &s.vaultInput);
    ui::FlowSameLine(browseW);
    ImGui::BeginDisabled(s.folderDialog.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_FOLDER_OPEN "  Browse")) s.folderDialog.selectFolder("Choose your Obsidian vault");
    ImGui::EndDisabled();
    ui::FlowSameLine(connectW);
    ImGui::BeginDisabled(dnd::trim(s.vaultInput).empty());
    if (ui::Button("Connect")) {
        if (store.setVault(dnd::trim(s.vaultInput))) {
            Toast("Connected to the vault", ToastKind::Success);
            s.vaultInput.clear();
        }
    }
    ImGui::EndDisabled();
    if (std::string folder; s.folderDialog.done(folder)) s.vaultInput = folder;
    if (ui::Button(ICON_FA_PLUS "  New vault...")) OpenNewVaultDialog();
    ui::Tooltip("Make a vault from the built-in starter, from the structure of one of yours, or from a saved template");
    if (store.vaultConnected()) {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FLOPPY_DISK "  Save as template..."));
        if (ui::Button(ICON_FA_FLOPPY_DISK "  Save as template...")) OpenSaveVaultTemplateDialog();
        ui::Tooltip("Keep this vault's folders, note templates and settings to start other vaults from");
    }
    if (!store.error.empty()) ImGui::TextColored(p.warning, "%s", store.error.c_str());
}

// ---- Campaign selection ----------------------------------------------------------------------

// A world with no campaign folder in it yet (#441).
bool worldIsEmpty(const std::string& world) {
    const auto& folders = campaigns().campaignFolders;
    return !world.empty() && std::none_of(folders.begin(), folders.end(),
                                          [&world](const std::string& f) { return f.rfind(world + "/", 0) == 0; });
}
} // namespace

void DrawCampaignChooser() {
    CampaignPageState& s = state();
    CampaignStore& store = campaigns();
    const Palette& p = palette();
    if (store.campaignFolders.empty()) {
        ui::WrapText(p.textMuted, "No campaign folders found yet. Link any folder of the vault below.");
    }
    std::string chosen; // opened after the loop: opening replaces campaignFolders (#433)
    for (const std::string& folder : store.campaignFolders) {
        ImGui::PushID(folder.c_str());
        const bool linked = RecentFileStamp(settings().vaultPath + "/" + folder + "/DnD Toolbox/Campaign.md").exists;
        if (ui::PrimaryButton(linked ? ICON_FA_FOLDER_OPEN "  Open" : ICON_FA_LINK "  Link")) chosen = folder;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        {
            ScopedFont font(fonts().heading, 1.05f);
            const auto slash = folder.find_last_of('/');
            ImGui::TextUnformatted(slash == std::string::npos ? folder.c_str() : folder.c_str() + slash + 1);
        }
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s%s", folder.c_str(), linked ? "  - linked" : "");
        ImGui::PopID();
    }
    if (!chosen.empty() && store.open(chosen, true)) Toast("Opened " + store.campaign->name(), ToastKind::Success);
    ImGui::Spacing();
    for (const auto& world : store.worlds) {
        if (!worldIsEmpty(world)) continue;
        ImGui::PushID(world.c_str());
        if (ui::Button(ICON_FA_PLUS "  First campaign")) OpenNewCampaignDialog(world + "/Campaigns");
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ui::FitText(ICON_FA_EARTH_AMERICAS "  " + world + " has no campaigns yet");
        ImGui::PopID();
    }
    if (ui::Button(ICON_FA_PLUS "  New campaign")) OpenNewCampaignDialog();
    ui::Tooltip("Make a new campaign folder in the world, with the usual folders and notes");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_EARTH_AMERICAS "  New world"));
    if (ui::Button(ICON_FA_EARTH_AMERICAS "  New world")) OpenNewWorldDialog();
    ui::Tooltip("Make a new world folder in the vault, with its own calendar, timeline and campaigns");
    DrawNewCampaignDialog();
    ImGui::Spacing();
    ui::SectionLabel("Link another folder");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22);
    ImGui::InputTextWithHint("##link", "Folder inside the vault, e.g. My World/Campaigns/New Arc", &s.linkFolder);
    ImGui::SameLine();
    ImGui::BeginDisabled(dnd::trim(s.linkFolder).empty());
    if (ui::Button(ICON_FA_LINK "  Link folder")) {
        if (store.open(dnd::trim(s.linkFolder), true)) {
            Toast("Linked " + store.campaign->name(), ToastKind::Success);
            s.linkFolder.clear();
        }
    }
    ImGui::EndDisabled();
    ui::Tooltip("DnD Toolbox creates a \"DnD Toolbox\" folder inside it for its notes");
}

namespace {
// ---- Party -----------------------------------------------------------------------------------

void DrawParty(ToolContext& ctx) {
    CampaignStore& store = campaigns();
    const Palette& p = palette();
    if (store.party.empty()) {
        ImGui::TextColored(p.textMuted, "No party members yet.");
    } else if (ImGui::BeginTable("##party", 7,
                                 ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                     ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Class", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        ImGui::TableSetupColumn("AC");
        ImGui::TableSetupColumn("HP");
        ImGui::TableSetupColumn("Init");
        ImGui::TableSetupColumn("PP");
        const ImGuiID tools = ui::MeasureKey("##party_tools"); // sized to the buttons (#312)
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed,
                                ui::MeasuredWidth(tools, ImGui::GetFrameHeight() * 2.2f));
        ImGui::TableHeadersRow();
        const dnd::PartyMember* toRemove = nullptr;
        for (auto& m : store.party) {
            ImGui::PushID(m.file.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(p.info, ICON_FA_USER);
            ImGui::SameLine();
            const float link =
                m.pcNote.empty() ? 0.0f : ImGui::CalcTextSize(ICON_FA_LINK).x + ImGui::GetStyle().ItemSpacing.x;
            ui::FitText(m.name, ImGui::GetContentRegionAvail().x - link);
            if (!m.pcNote.empty()) {
                // Opens the linked PC note in the Notes page (#447).
                ImGui::SameLine();
                const dnd::VaultNote* note =
                    vaultStore().ready() ? vaultStore().index().resolve(m.pcNote, "") : nullptr;
                ImGui::PushStyleColor(ImGuiCol_Text, note ? p.accent : p.textMuted);
                const bool clicked =
                    ui::Selectable(ICON_FA_LINK, false, 0, ImVec2(ImGui::CalcTextSize(ICON_FA_LINK).x, 0));
                ImGui::PopStyleColor();
                if (clicked && note) OpenNoteInBrowser(ctx, note->path);
                ui::Tooltip(note ? ("Open [[" + m.pcNote + "]]").c_str()
                                 : ("Linked to [[" + m.pcNote + "]], which isn't in the vault").c_str());
            }
            ImGui::TableNextColumn();
            ui::FitText(m.className + " " + std::to_string(m.level));
            ImGui::TableNextColumn();
            ImGui::Text("%d", m.armorClass);
            ImGui::TableNextColumn();
            ImGui::Text("%d", m.maxHp);
            ImGui::TableNextColumn();
            ImGui::Text("%+d", m.initiativeModifier);
            ImGui::TableNextColumn();
            ImGui::Text("%d", m.passivePerception);
            ImGui::TableNextColumn();
            ui::BeginMeasured();
            if (ui::IconButton(ICON_FA_PEN, "Open the character sheet")) {
                OpenCharacterSheet(m.name);
                ctx.navigate("characters");
            }
            ImGui::SameLine(0, 2);
            if (ui::IconButton(ICON_FA_TRASH, "Remove from the party")) toRemove = &m;
            ui::EndMeasured(tools);
            ImGui::PopID();
        }
        ImGui::EndTable();
        // Spell slots, resources and spell lists of the members that have them; the section and each
        // member fold (remembered in the settings).
        const auto folded = [](const std::string& name) {
            return ("|" + settings().foldedResources + "|").find("|" + name + "|") != std::string::npos;
        };
        const auto setFolded = [&folded](const std::string& name, bool fold) {
            if (folded(name) == fold) return;
            std::string& list = settings().foldedResources;
            if (fold) {
                list += (list.empty() ? "" : "|") + name;
            } else {
                std::string out, item;
                for (std::size_t i = 0; i <= list.size(); ++i) {
                    if (i == list.size() || list[i] == '|') {
                        if (!item.empty() && item != name) out += (out.empty() ? "" : "|") + item;
                        item.clear();
                    } else {
                        item += list[i];
                    }
                }
                list = out;
            }
            saveSettings();
        };
        const bool any = std::any_of(store.party.begin(), store.party.end(), [](const dnd::PartyMember& m) {
            return m.hasSpellSlots() || !m.resources.empty() || !m.spellList.empty();
        });
        if (any) {
            ImGui::Spacing();
            ImGui::SetNextItemOpen(!folded("*"), ImGuiCond_Always);
            const bool open =
                ImGui::TreeNodeEx("Spell slots & resources##slots",
                                  ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen);
            if (ImGui::IsItemToggledOpen()) setFolded("*", !open);
            for (auto& m : store.party) {
                if (!open) break;
                if (!m.hasSpellSlots() && m.resources.empty() && m.spellList.empty()) continue;
                ImGui::PushID(m.file.c_str());
                ImGui::SetNextItemOpen(!folded(m.name), ImGuiCond_Always);
                const bool memberOpen =
                    ImGui::TreeNodeEx("##member", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowOverlap);
                if (ImGui::IsItemToggledOpen()) setFolded(m.name, !memberOpen);
                ImGui::SameLine();
                ImGui::TextColored(p.info, ICON_FA_USER);
                ImGui::SameLine();
                ImGui::TextUnformatted(m.name.c_str());
                if (!memberOpen && m.hasSpellSlots()) { // a summary while folded: slots left per level
                    std::string left;
                    for (std::size_t level = 0; level < 9; ++level)
                        if (const int max = m.slotsMax[level]; max > 0)
                            left += (left.empty() ? "" : "  ") + std::to_string(level + 1) + ": " +
                                    std::to_string(max - m.slotsUsed[level]) + "/" + std::to_string(max);
                    if (m.pactSlots > 0)
                        left += (left.empty() ? "" : "  ") + std::string("pact: ") +
                                std::to_string(m.pactSlots - m.pactUsed) + "/" + std::to_string(m.pactSlots);
                    ImGui::SameLine();
                    ImGui::TextColored(p.textMuted, "%s", left.c_str());
                }
                if (memberOpen) {
                    DrawMemberResources(m);
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
        }
        if (toRemove) {
            const dnd::PartyMember member = *toRemove;
            ui::RequestConfirm("Remove " + member.name + "?",
                               "Deletes the party member note from the campaign's DnD Toolbox folder. The linked PC "
                               "note is not touched.",
                               "Remove", [member] {
                                   UndoableDelete undo("Removed " + member.name + " from the party"); // #455
                                   campaigns().campaign->removeMember(member);
                                   campaigns().reload();
                               });
        }
    }
    ImGui::Spacing();
    if (ui::Button(ICON_FA_USER_PLUS "  New character")) {
        StartNewCharacter();
        ctx.navigate("characters");
    }
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FILE_IMPORT "  Import from D&D Beyond"));
    if (ui::Button(ICON_FA_FILE_IMPORT "  Import from D&D Beyond")) OpenDdbImport();
    ui::Tooltip("Bring a character over from D&D Beyond (its link or a saved JSON file)");
    ImGui::BeginDisabled(store.party.empty());
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_KHANDA "  Add party to encounter"));
    if (ui::Button(ICON_FA_KHANDA "  Add party to encounter")) AddPartyToEncounter();
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_MUG_HOT "  Short rest"));
    if (ui::Button(ICON_FA_MUG_HOT "  Short rest")) {
        for (auto m : store.party) {
            m.shortRest();
            UpdatePartyMember(m);
        }
        Toast("Short rest: pact slots and short-rest resources restored", ToastKind::Success);
    }
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_BED "  Long rest"));
    if (ui::Button(ICON_FA_BED "  Long rest")) {
        for (auto m : store.party) {
            m.longRest();
            UpdatePartyMember(m);
        }
        Toast("Long rest: all spell slots and resources restored", ToastKind::Success);
    }
    ImGui::EndDisabled();
    DrawDdbImportDialog();
}

// ---- Encounters --------------------------------------------------------------------------------

void DrawEncounters(ToolContext& ctx) {
    CampaignPageState& s = state();
    CampaignStore& store = campaigns();
    const Palette& p = palette();

    ui::SectionLabel("Save the current encounter");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 6);
    const bool enter = ImGui::InputTextWithHint("##save_name", "Encounter name, e.g. Gala ambush", &s.saveName,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const bool empty = CurrentEncounter().combatants().empty();
    ImGui::BeginDisabled(dnd::trim(s.saveName).empty() || empty);
    if (ui::Button(ICON_FA_FLOPPY_DISK "  Save") || (enter && !dnd::trim(s.saveName).empty() && !empty)) {
        if (SaveCurrentEncounter(dnd::trim(s.saveName))) s.saveName.clear();
    }
    ImGui::EndDisabled();
    if (empty) ImGui::TextColored(p.textMuted, "The encounter tracker is empty.");

    ImGui::Spacing();
    if (store.encounters.empty()) {
        ImGui::TextColored(p.textMuted, "No saved encounters.");
        return;
    }
    for (const auto& e : store.encounters) {
        ImGui::PushID(e.file.c_str());
        if (ui::IconButton(ICON_FA_UPLOAD, "Load into the encounter tracker")) {
            const dnd::SavedEncounter copy = e;
            auto load = [copy, navigate = ctx.navigate] { // runs later (after the confirm dialog)
                CurrentEncounter().restore(copy.combatants, copy.round, copy.activeIndex);
                OpenBattleMapInEncounter(copy.map); // its battle map (#513)
                Toast("Loaded \"" + copy.name + "\"", ToastKind::Success);
                navigate("encounter");
            };
            if (CurrentEncounter().combatants().empty())
                load();
            else
                ui::RequestConfirm("Replace the current encounter?",
                                   "The encounter tracker has combatants. Loading \"" + e.name + "\" replaces them.",
                                   "Replace", load);
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(e.name.c_str());
        ImGui::SameLine();
        const ImVec4 color = e.status == "finished" ? p.textMuted : e.status == "in-progress" ? p.warning : p.info;
        ui::Chip((e.status + "##status").c_str(), color);
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%zu combatants", e.combatants.size());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ImGui::GetFrameHeight());
        if (ui::IconButton(ICON_FA_TRASH, "Delete")) {
            const dnd::SavedEncounter copy = e;
            ui::RequestConfirm("Delete \"" + e.name + "\"?", "The encounter note is deleted from the vault.", "Delete",
                               [copy] {
                                   UndoableDelete undo("Deleted the encounter " + copy.name); // #455
                                   campaigns().campaign->removeEncounter(copy);
                                   campaigns().reload();
                               });
        }
        ImGui::PopID();
    }
}

void DrawLootLog() {
    CampaignStore& store = campaigns();
    const Palette& p = palette();
    if (store.lootLog.empty()) {
        ui::WrapText(p.textMuted, "Nothing yet. Use \"Add to loot log\" on the Loot page.");
        return;
    }
    // Value split between the party (coins and objects; magic items are listed separately).
    const int players = static_cast<int>(store.party.size());
    int total = 0;
    for (const auto& entry : store.lootLog) total += dnd::lootEntryValue(entry.heading);
    if (total > 0) {
        ImGui::Text(ICON_FA_COINS "  %d gp logged", total);
        if (players > 0) {
            ImGui::SameLine();
            ImGui::TextColored(p.accent, "= %d gp each for %d %s", total / players, players,
                               players == 1 ? "player" : "players");
            if (total % players) {
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, "(%d gp left over)", total % players);
            }
        }
        ui::Tooltip("Coins, gems and art from every loot log entry; magic items aren't priced");
    }
    const std::size_t shown = std::min<std::size_t>(store.lootLog.size(), 6);
    for (std::size_t i = 0; i < shown; ++i) {
        const auto& entry = store.lootLog[store.lootLog.size() - 1 - i]; // newest first
        ImGui::PushID(static_cast<int>(i));
        const bool open = ImGui::TreeNodeEx(entry.heading.c_str(), i == 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0);
        if (const int value = dnd::lootEntryValue(entry.heading); value > 0 && players > 0) {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "- %d gp each", value / players);
        }
        if (open) {
            for (const auto& line : entry.lines) ImGui::BulletText("%s", line.c_str());
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (store.lootLog.size() > shown)
        ImGui::TextColored(p.textMuted, "%zu older entries in Loot Log.md", store.lootLog.size() - shown);
}

void DrawSessions(ToolContext& ctx) {
    CampaignStore& store = campaigns();
    const Palette& p = palette();
    static std::string groupInput;
    static int groupFor = -1;
    if (groupFor != store.generation) { // campaign opened or reloaded
        groupInput = store.sessionGroup.empty() ? SuggestSessionGroup() : store.sessionGroup;
        groupFor = store.generation;
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Session group");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ImGui::InputText("##group", &groupInput);
    ui::Tooltip("The \"group\" property your session notes use for this campaign");
    ImGui::SameLine();
    const bool changed = dnd::trim(groupInput) != store.sessionGroup;
    ImGui::BeginDisabled(!changed || dnd::trim(groupInput).empty());
    if (ui::Button(store.sessionGroup.empty() ? "Use" : "Save")) SetSessionGroup(groupInput);
    ImGui::EndDisabled();
    if (store.sessionGroup.empty()) {
        ui::WrapText(p.textMuted, "Confirm the group code to list and create session notes.");
        return;
    }
    if (!vaultStore().ready()) {
        ImGui::TextColored(p.textMuted, "Indexing the vault...");
        return;
    }
    const auto sessions = CampaignSessions();
    ImGui::SameLine(0, 24);
    if (ui::PrimaryButton(ICON_FA_PLUS "  New session note")) {
        const std::string path = CreateTodaySession();
        if (!path.empty()) OpenNoteInBrowser(ctx, path);
    }
    ui::Tooltip(("Creates today's note as session " +
                 std::to_string(sessions.empty() ? 1 : sessions.back().number + 1) + ", linked from the previous one")
                    .c_str());
    if (sessions.empty()) {
        ImGui::TextColored(p.textMuted, "No session notes with group %s yet.", store.sessionGroup.c_str());
        return;
    }
    ImGui::Spacing();
    const std::size_t shown = std::min<std::size_t>(sessions.size(), 5);
    for (std::size_t i = 0; i < shown; ++i) {
        const auto& session = sessions[sessions.size() - 1 - i];
        ImGui::PushID(session.path.c_str());
        if (ui::IconButton(ICON_FA_BOOK_OPEN, "Open in Notes")) OpenNoteInBrowser(ctx, session.path);
        ImGui::SameLine();
        const std::string label = "Session " + std::to_string(session.number) + "  -  " + session.date;
        if (ImGui::TreeNodeEx("##recap", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", label.c_str())) {
            if (const auto text = vaultStore().index().text(session.path)) {
                MarkdownContext md;
                md.vault = &vaultStore().index();
                md.notePath = session.path;
                md.rng = &ctx.rng;
                md.openNote = [&ctx](const std::string& path) { OpenNoteInBrowser(ctx, path); };
                RenderMarkdown(dnd::Note::parse(*text).body, md);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
}

void DrawCampaignHeader() {
    CampaignStore& store = campaigns();
    const Palette& p = palette();
    {
        ScopedFont font(fonts().heading, 1.5f);
        ImGui::TextColored(p.accent, ICON_FA_BOOK_ATLAS);
        ImGui::SameLine();
        ui::FitText(store.campaign->name());
    }
    // The folder, then Reload and Switch campaign, which go to the next line when the row is full; a folder path
    // wider than the card ends in "...".
    const std::string folder = store.campaign->folder() + "/DnD Toolbox";
    ui::FitTextColored(p.textMuted, folder,
                       std::min(ImGui::CalcTextSize(folder.c_str()).x, ImGui::GetContentRegionAvail().x));
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_ROTATE "  Reload"));
    if (ImGui::SmallButton(ICON_FA_ROTATE "  Reload")) {
        store.reload();
        store.refreshVault();
        Toast("Reloaded from the vault", ToastKind::Info);
    }
    ui::Tooltip("Pick up changes made in Obsidian");
    ui::FlowSameLine(ImGui::GetFontSize() * 16);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    if (ImGui::BeginCombo("##switch", ICON_FA_SHUFFLE "  Switch campaign")) {
        // Opened after the loop: opening rescans the vault, which replaces campaignFolders under it (#433).
        std::string chosen;
        for (const auto& folder : store.campaignFolders)
            if (ui::Selectable(folder.c_str(), folder == store.campaign->folder())) chosen = folder;
        std::string first; // a world to make the first campaign of
        for (const auto& world : store.worlds)
            if (worldIsEmpty(world) && ui::Selectable((world + "  (no campaigns yet)").c_str())) first = world;
        if (!chosen.empty()) store.open(chosen, true);
        if (!first.empty()) OpenNewCampaignDialog(first + "/Campaigns");
        ImGui::Separator();
        if (ui::Selectable(ICON_FA_PLUS "  New campaign...")) OpenNewCampaignDialog();
        if (ui::Selectable(ICON_FA_EARTH_AMERICAS "  New world...")) OpenNewWorldDialog();
        if (ui::Selectable("Close campaign")) {
            store.close();
            settings().campaignFolder.clear();
            saveSettings();
        }
        ImGui::EndCombo();
    }
    DrawNewCampaignDialog();
}

} // namespace

namespace {
struct TemplatePreview {
    std::string path;     // template note, relative to the vault
    std::string improved; // proposed text
    std::string explain;  // what the improved version changes
    bool open = false;
};

// The hidden backups folder's copy of a template, outside Templates/ so Templater's template list stays clean.
std::string TemplateBackupPath(const std::string& path) {
    const std::string title = std::filesystem::u8path(path).stem().u8string();
    return std::string(dnd::kVaultBackupFolder) + "/Templates/" + title + " (" + dnd::todayDate() + ").md";
}

// Template, Note and the like: a second template for a type that has its own (#524). Moved to the backups.
void RetireTemplate(const std::string& path) {
    VaultStore& store = vaultStore();
    const dnd::VaultIndex& vault = store.index();
    const auto original = vault.text(path);
    if (!original) return;
    const std::string backup = TemplateBackupPath(path);
    std::string error;
    if (!dnd::writeFileAtomic(vault.absolutePath(backup), *original, &error) ||
        !dnd::removeFile(vault.absolutePath(path))) {
        Toast("Couldn't retire the template" + (error.empty() ? std::string() : ": " + error), ToastKind::Error);
        return;
    }
    store.refreshSoon();
    Toast("Retired " + std::filesystem::u8path(path).stem().u8string() + " (moved to " + backup + ")",
          ToastKind::Success);
}

std::string ExplainTemplate(const dnd::NoteTemplateType& type) {
    std::string props;
    for (const auto& [key, value] : type.properties) props += (props.empty() ? "" : ", ") + key;
    std::string sections;
    for (const auto& s : type.sections) sections += (sections.empty() ? "" : ", ") + s.heading;
    return "Adds properties you can filter on in Obsidian (" + props + ")" +
           (type.calloutMarker == "[!summary]" ? ", a quick-reference callout" : "") + " and the sections " + sections +
           ". Section headings become ##, and leftover placeholders go. "
           "Your own sections and lists are kept. The original is backed up to the vault's hidden "
           "\".dnd-toolbox/backups/Templates/\" folder.";
}

TemplatePreview& templatePreview() {
    static TemplatePreview t;
    return t;
}

void ReplaceTemplate(const TemplatePreview& t) {
    VaultStore& store = vaultStore();
    const dnd::VaultIndex& vault = store.index();
    const auto original = vault.text(t.path);
    if (!original) return;
    // In the hidden backups folder, so the graph doesn't show the copy.
    const std::string title = std::filesystem::u8path(t.path).stem().u8string();
    const std::string backup = TemplateBackupPath(t.path);
    std::string error;
    if (!dnd::writeFileAtomic(vault.absolutePath(backup), *original, &error) ||
        !dnd::writeFileAtomic(vault.absolutePath(t.path), t.improved, &error)) {
        Toast("Couldn't replace the template: " + error, ToastKind::Error);
        return;
    }
    store.refreshSoon();
    Toast("Improved " + title + " (backup: " + backup + ")", ToastKind::Success);
}

void DrawTemplates(ToolContext& ctx) {
    const Palette& p = palette();
    VaultStore& store = vaultStore();
    if (!store.ready()) return;
    const dnd::VaultIndex& vault = store.index();
    ImGui::Spacing();
    ui::SectionLabel("Note templates");
    // Every typed template: NPC and PC (#81), the other types (#522), and second templates for a type to retire.
    struct Row {
        const dnd::VaultNote* note;
        const dnd::NoteTemplateType* type; // null for NPC / PC
        bool pc, retire;
    };
    std::vector<Row> rows;
    std::set<std::string> owned; // types with a template of their own name
    for (const auto& n : vault.notes())
        if (n.folder == "Templates" || n.folder.rfind("Templates/", 0) == 0)
            if (const auto* type = dnd::noteTemplateType(n.title);
                type && dnd::equalsIgnoreCase(n.title, "Template, " + type->type))
                owned.insert(type->type);
    for (const auto& n : vault.notes()) {
        if (n.folder != "Templates" && n.folder.rfind("Templates/", 0) != 0) continue;
        const auto has = [&n](const char* tag) {
            return std::any_of(n.tags.begin(), n.tags.end(),
                               [tag](const std::string& t) { return dnd::equalsIgnoreCase(t, tag); });
        };
        if (has("npc") || has("pc")) {
            rows.push_back({&n, nullptr, has("pc") && !has("npc"), false});
            continue;
        }
        const dnd::NoteTemplateType* type = dnd::noteTemplateType(n.title);
        if (type && dnd::equalsIgnoreCase(n.title, "Template, " + type->type)) {
            rows.push_back({&n, type, false, false});
            continue;
        }
        if (has("shop")) continue; // tagged building too, but not that type's template
        for (const auto& tag : n.tags)
            if (const auto* byTag = dnd::noteTemplateType(tag)) {
                rows.push_back({&n, byTag, false, owned.count(byTag->type) > 0});
                break;
            }
    }
    std::sort(rows.begin(), rows.end(),
              [](const Row& a, const Row& b) { return dnd::toLower(a.note->title) < dnd::toLower(b.note->title); });
    const float nameWidth = ImGui::GetFontSize() * 11, stateWidth = ImGui::GetFontSize() * 6;
    for (const Row& row : rows) {
        const dnd::VaultNote& n = *row.note;
        const auto text = vault.text(n.path).value_or("");
        const bool improved = dnd::isImprovedTemplate(text);
        ImGui::PushID(n.path.c_str());
        ImGui::AlignTextToFramePadding();
        ui::FitText(n.title, nameWidth);
        ImGui::SameLine(nameWidth + ImGui::GetStyle().ItemSpacing.x);
        if (row.retire) {
            ui::FitTextColored(p.textMuted, "extra " + row.type->type, stateWidth);
            ui::Tooltip(("A second " + row.type->type + " template; \"Template, " + row.type->type +
                         "\" is the one that's used")
                            .c_str());
            const char* label = ICON_FA_BOX_ARCHIVE "  Retire";
            ui::FlowSameLine(ui::ButtonWidth(label));
            if (ui::Button(label)) {
                const std::string path = n.path;
                ui::RequestConfirm("Retire template",
                                   "Move " + n.title + " to the vault's hidden backups folder? " +
                                       "Templater won't offer it any more.",
                                   "Retire", [path] { RetireTemplate(path); });
            }
        } else {
            ui::FitTextColored(improved ? p.success : p.textMuted,
                               improved ? ICON_FA_CIRCLE_CHECK " improved" : "original", stateWidth);
            if (!improved) {
                const char* label = ICON_FA_WAND_SPARKLES "  Preview improved version";
                ui::FlowSameLine(ui::ButtonWidth(label));
                if (ui::Button(label)) {
                    if (row.type)
                        templatePreview() = {n.path, dnd::improveNoteTemplate(*row.type, text),
                                             ExplainTemplate(*row.type), true};
                    else
                        templatePreview() = {n.path, dnd::improveCharacterTemplate(text, row.pc),
                                             "Adds properties you can filter on in Obsidian (race, location, faction, "
                                             "status, campaign, first and last seen) and a quick-reference callout. "
                                             "Your sections are kept; the empty Race/Age/Gender lines move into the "
                                             "properties. The original is backed up to the vault's hidden "
                                             "\".dnd-toolbox/backups/Templates/\" folder.",
                                             true};
                }
            }
        }
        ImGui::PopID();
    }
    if (rows.empty()) ui::WrapText(p.textMuted, "No note templates (typed notes in Templates/) found.");
    // The app's types this vault has no template for.
    std::vector<const dnd::NoteTemplateType*> missing;
    for (const auto& type : dnd::noteTemplateTypes())
        if (std::none_of(rows.begin(), rows.end(), [&type](const Row& r) { return r.type == &type; }))
            missing.push_back(&type);
    if (!missing.empty()) {
        ImGui::Spacing();
        ui::FitTextColored(p.textMuted, "Add a template you don't have:");
        const dnd::NoteTemplateType* add = nullptr;
        for (const auto* type : missing) {
            const std::string label = std::string(ICON_FA_PLUS "  ") + type->type;
            if (type != missing.front()) ui::FlowSameLine(ui::ButtonWidth(label.c_str()));
            if (ui::Button(label.c_str())) add = type;
        }
        if (add) {
            const std::string rel =
                (rows.empty() ? "Templates" : rows.front().note->folder) + "/Template, " + add->type + ".md";
            if (dnd::fileStamp(vault.absolutePath(rel)).exists)
                Toast(rel + " already exists", ToastKind::Warning);
            else
                CreateVaultNote(rel, dnd::improveNoteTemplate(*add, ""));
        }
    }

    TemplatePreview& t = templatePreview();
    if (t.open) {
        ImGui::OpenPopup("Improved template");
        t.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 40, vp->WorkSize.y * 0.8f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Improved template", nullptr, ImGuiWindowFlags_NoSavedSettings)) {
        ui::WrapText(p.textMuted, t.explain);
        const float footer = ImGui::GetFrameHeightWithSpacing() + 8.0f;
        if (ImGui::BeginTabBar("##tpl_tabs")) {
            if (ImGui::BeginTabItem("Preview")) {
                ui::BeginPanel("##preview", ImVec2(0, -footer));
                const dnd::Note parsed = dnd::Note::parse(t.improved);
                std::string props;
                for (const auto& prop : parsed.properties())
                    if (!prop.key.empty()) props += prop.key + "  ";
                ImGui::TextColored(p.textMuted, "Properties: %s", props.c_str());
                ImGui::Separator();
                MarkdownContext md;
                md.vault = &vault;
                md.notePath = t.path;
                md.rng = &ctx.rng;
                RenderMarkdown(parsed.body, md);
                ui::EndPanel();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Markdown")) {
                ImGui::InputTextMultiline("##raw", &t.improved, ImVec2(-FLT_MIN, -footer));
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        if (ui::DialogButtons(ICON_FA_WAND_SPARKLES "  Replace my template")) {
            ReplaceTemplate(t);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
} // namespace

void DrawVaultSettings(ToolContext& ctx) {
    campaigns().ensureOpened();
    DrawVaultPicker(false);
    if (campaigns().vaultConnected()) {
        DrawTemplates(ctx);
        ImGui::Spacing();
        if (ui::Button(ICON_FA_FOLDER_TREE "  Reorganize vault...")) OpenReorganizeWindow();
        ui::Tooltip("Preview and tidy where notes live (NPCs, places, sessions...); nothing moves without your OK");
    }
}

// The campaign page for players: "DnD Toolbox/Player page.md", edited here (or in Obsidian), shown on the
// player site's Campaign tab.
namespace {
struct PlayerPageCache {
    std::string path;
    dnd::FileStamp stamp;
    dnd::PlayerPageInfo info;
    std::string json = "{}";
};
PlayerPageCache& playerPageCache() {
    static PlayerPageCache cache;
    return cache;
}
const PlayerPageCache& currentPlayerPage() {
    PlayerPageCache& c = playerPageCache();
    CampaignStore& store = campaigns();
    const std::string path = store.active() ? store.campaign->dataDir() + "/Player page.md" : "";
    const dnd::FileStamp stamp = path.empty() ? dnd::FileStamp{} : RecentFileStamp(path);
    if (path != c.path || stamp != c.stamp) {
        c.path = path;
        c.stamp = stamp;
        c.info = stamp.exists ? dnd::parsePlayerPage(dnd::readFile(path).value_or("")) : dnd::PlayerPageInfo{};
        c.json = c.info.empty() || !store.active() ? "{}"
                                                   : nlohmann::json{{"name", store.campaign->name()},
                                                                    {"description", c.info.description},
                                                                    {"rules", c.info.rules},
                                                                    {"schedule", c.info.schedule},
                                                                    {"links", c.info.links}}
                                                         .dump();
    }
    return c;
}

void DrawPlayerPage() {
    static std::string forPath;
    static dnd::PlayerPageInfo draft;
    const PlayerPageCache& page = currentPlayerPage();
    if (forPath != page.path) {
        forPath = page.path;
        draft = page.info;
    }
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("What players see on the Campaign tab of their pages (markdown). The party list is added for "
                       "you.");
    ImGui::PopStyleColor();
    const float w = -1, em = ImGui::GetFontSize();
    ImGui::TextUnformatted("Description");
    ImGui::InputTextMultiline("##pp_desc", &draft.description, ImVec2(w, em * 4));
    ImGui::TextUnformatted("House rules");
    ImGui::InputTextMultiline("##pp_rules", &draft.rules, ImVec2(w, em * 5));
    ImGui::TextUnformatted("Schedule");
    ImGui::InputTextMultiline("##pp_sched", &draft.schedule, ImVec2(w, em * 2.5f));
    ImGui::TextUnformatted("Links");
    ImGui::InputTextMultiline("##pp_links", &draft.links, ImVec2(w, em * 2.5f));
    ui::Tooltip("One per line: [World map](https://...)");
    const bool changed = draft.description != page.info.description || draft.rules != page.info.rules ||
                         draft.schedule != page.info.schedule || draft.links != page.info.links;
    ImGui::BeginDisabled(!changed || page.path.empty());
    if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK " Save")) {
        std::string error;
        if (dnd::writeFileAtomic(page.path, dnd::playerPageText(draft), &error))
            Toast("Saved the players' campaign page", ToastKind::Success);
        else
            Toast("Couldn't save: " + error, ToastKind::Error);
    }
    ImGui::EndDisabled();
    if (changed) {
        ImGui::SameLine();
        if (ui::Button("Undo changes")) draft = page.info;
    }
}
} // namespace

std::string PlayerCampaignJson() { return currentPlayerPage().json; }

void DrawCampaignPage(ToolContext& ctx) {
    CampaignStore& store = campaigns();
    store.ensureOpened();

    if (!store.vaultConnected()) {
        ui::BeginCard("vault", "Connect your Obsidian vault", ICON_FA_LINK);
        DrawVaultPicker(false);
        ui::EndCard();
        return;
    }
    if (!store.active()) {
        ui::BeginCard("vault", "Obsidian vault", ICON_FA_LINK);
        DrawVaultPicker(true);
        ui::EndCard();
        ImGui::Spacing();
        ui::BeginCard("choose", "Choose a campaign", ICON_FA_BOOK_ATLAS);
        DrawCampaignChooser();
        ui::EndCard();
        return;
    }

    ui::BeginCard("header");
    DrawCampaignHeader();
    ui::EndCard();
    ImGui::Spacing();

    const float avail = ImGui::GetContentRegionAvail().x;
    const bool twoColumns = avail > ImGui::GetFontSize() * 50;
    const float left = twoColumns ? (avail - ImGui::GetStyle().ItemSpacing.x) * 0.55f : avail;
    ImGui::BeginChild("##left", ImVec2(left, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("party", "Party", ICON_FA_USERS);
    DrawParty(ctx);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("loot", "Loot log", ICON_FA_COINS);
    DrawLootLog();
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("sessions", "Session notes", ICON_FA_FEATHER_POINTED);
    DrawSessions(ctx);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("timeline", "Timeline", ICON_FA_CLOCK_ROTATE_LEFT);
    DrawCampaignTimelineStrip(ctx); // the world's history (#399); the whole of it is a World tab (#435)
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("stats", "Party stats", ICON_FA_CHART_BAR);
    DrawCampaignStats();
    ui::EndCard();
    ImGui::EndChild();
    if (twoColumns) ImGui::SameLine();
    ImGui::BeginChild("##right", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("quests", "Quests and factions", ICON_FA_SCROLL);
    DrawQuestLog(ctx);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("player_page", "Campaign page for players", ICON_FA_GLOBE);
    DrawPlayerPage();
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("encounters", "Saved encounters", ICON_FA_KHANDA);
    DrawEncounters(ctx);
    ui::EndCard();
    ImGui::EndChild();
}

} // namespace MyApp

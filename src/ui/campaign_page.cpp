// Campaign page: connect the Obsidian vault, pick a campaign folder, and manage the party,
// saved encounters and loot log stored in "<campaign>/DnD Toolbox/".

#include "core/note.h"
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
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <nlohmann/json.hpp>
#include <portable-file-dialogs.h>

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <map>
#include <memory>
#include <sstream>
#include <string>

namespace MyApp {

namespace {

struct CampaignPageState {
    std::string vaultInput;
    std::string linkFolder;
    std::string saveName;
    std::unique_ptr<pfd::select_folder> folderDialog;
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
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 11);
    ImGui::InputTextWithHint("##vault", "Path to your Obsidian vault folder", &s.vaultInput);
    ImGui::SameLine();
    ImGui::BeginDisabled(s.folderDialog != nullptr || !pfd::settings::available());
    if (ImGui::Button(ICON_FA_FOLDER_OPEN "  Browse"))
        s.folderDialog = std::make_unique<pfd::select_folder>("Choose your Obsidian vault");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(dnd::trim(s.vaultInput).empty());
    if (ImGui::Button("Connect")) {
        if (store.setVault(dnd::trim(s.vaultInput))) {
            Toast("Connected to the vault", ToastKind::Success);
            s.vaultInput.clear();
        }
    }
    ImGui::EndDisabled();
    if (s.folderDialog && s.folderDialog->ready(0)) {
        s.vaultInput = s.folderDialog->result();
        s.folderDialog.reset();
    }
    if (!store.error.empty()) ImGui::TextColored(p.warning, "%s", store.error.c_str());
}

// ---- Campaign selection ----------------------------------------------------------------------

void DrawCampaignChooser() {
    CampaignPageState& s = state();
    CampaignStore& store = campaigns();
    const Palette& p = palette();
    if (store.campaignFolders.empty()) {
        ui::WrapText(p.textMuted, "No campaign folders found yet. Link any folder of the vault below.");
    }
    for (const std::string& folder : store.campaignFolders) {
        ImGui::PushID(folder.c_str());
        const bool linked = dnd::fileStamp(settings().vaultPath + "/" + folder + "/DnD Toolbox/Campaign.md").exists;
        if (ui::PrimaryButton(linked ? ICON_FA_FOLDER_OPEN "  Open" : ICON_FA_LINK "  Link")) {
            if (store.open(folder, true)) Toast("Opened " + store.campaign->name(), ToastKind::Success);
        }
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
    ImGui::Spacing();
    ui::SectionLabel("Link another folder");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22);
    ImGui::InputTextWithHint("##link", "Folder inside the vault, e.g. Sagar/Campaigns/New Arc", &s.linkFolder);
    ImGui::SameLine();
    ImGui::BeginDisabled(dnd::trim(s.linkFolder).empty());
    if (ImGui::Button(ICON_FA_LINK "  Link folder")) {
        if (store.open(dnd::trim(s.linkFolder), true)) {
            Toast("Linked " + store.campaign->name(), ToastKind::Success);
            s.linkFolder.clear();
        }
    }
    ImGui::EndDisabled();
    ui::Tooltip("DnD Toolbox creates a \"DnD Toolbox\" folder inside it for its notes");
}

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
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight() * 2.2f);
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
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, ICON_FA_LINK);
                ui::Tooltip(("Linked to [[" + m.pcNote + "]]").c_str());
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
            if (ui::IconButton(ICON_FA_PEN, "Open the character sheet")) {
                OpenCharacterSheet(m.name);
                ctx.navigate("characters");
            }
            ImGui::SameLine(0, 2);
            if (ui::IconButton(ICON_FA_TRASH, "Remove from the party")) toRemove = &m;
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
                                   campaigns().campaign->removeMember(member);
                                   campaigns().reload();
                               });
        }
    }
    ImGui::Spacing();
    if (ImGui::Button(ICON_FA_USER_PLUS "  New character")) {
        StartNewCharacter();
        ctx.navigate("characters");
    }
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FILE_IMPORT "  Import from D&D Beyond"));
    if (ImGui::Button(ICON_FA_FILE_IMPORT "  Import from D&D Beyond")) OpenDdbImport();
    ui::Tooltip("Bring a character over from D&D Beyond (its link or a saved JSON file)");
    ImGui::BeginDisabled(store.party.empty());
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_KHANDA "  Add party to encounter"));
    if (ImGui::Button(ICON_FA_KHANDA "  Add party to encounter")) AddPartyToEncounter();
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_MUG_HOT "  Short rest"));
    if (ImGui::Button(ICON_FA_MUG_HOT "  Short rest")) {
        for (auto m : store.party) {
            m.shortRest();
            UpdatePartyMember(m);
        }
        Toast("Short rest: pact slots and short-rest resources restored", ToastKind::Success);
    }
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_BED "  Long rest"));
    if (ImGui::Button(ICON_FA_BED "  Long rest")) {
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
    if (ImGui::Button(ICON_FA_FLOPPY_DISK "  Save") || (enter && !dnd::trim(s.saveName).empty() && !empty)) {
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
    if (ImGui::Button(store.sessionGroup.empty() ? "Use" : "Save")) SetSessionGroup(groupInput);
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

// The campaign timeline: every session note, newest first, with its in-game dates, a one-line summary
// (its recap, else its live notes) and what its log holds. Digests are cached by note and vault version.
void DrawTimeline(ToolContext& ctx) {
    const Palette& p = palette();
    if (campaigns().sessionGroup.empty() || !vaultStore().ready()) {
        ui::WrapText(p.textMuted, "Set the session group (Session notes) to build the timeline.");
        return;
    }
    const auto sessions = CampaignSessions();
    if (sessions.empty()) {
        ImGui::TextColored(p.textMuted, "No session notes yet.");
        return;
    }
    static std::map<std::string, std::pair<int, dnd::SessionDigest>> cache;
    const dnd::VaultIndex& index = vaultStore().index();
    for (auto it = sessions.rbegin(); it != sessions.rend(); ++it) {
        const auto& sn = *it;
        auto& entry = cache[sn.path];
        if (entry.first != index.generation() + 1) {
            const auto text = index.text(sn.path);
            entry = {index.generation() + 1, text ? dnd::digestSession(*text) : dnd::SessionDigest{}};
        }
        const dnd::SessionDigest& d = entry.second;
        ImGui::PushID(sn.path.c_str());
        const std::string label =
            (sn.number > 0 ? "Session " + std::to_string(sn.number) : sn.title) + "  -  " + sn.date;
        ImGui::PushStyleColor(ImGuiCol_Text, p.accent);
        if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_None,
                              ImVec2(ImGui::CalcTextSize(label.c_str()).x, 0)))
            OpenNoteInBrowser(ctx, sn.path);
        ImGui::PopStyleColor();
        ui::Tooltip("Open the session note");
        std::string counts;
        const auto add = [&counts](int n, const char* one, const char* many) {
            if (n > 0) counts += (counts.empty() ? "" : " \xc2\xb7 ") + std::to_string(n) + " " + (n == 1 ? one : many);
        };
        add(d.battles, "battle", "battles");
        add(d.loot, "treasure", "treasures");
        add(d.journeys, "journey", "journeys");
        if (!counts.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "%s", counts.c_str());
        }
        if (!d.gameStart.empty() || !d.gameEnd.empty()) {
            const std::string start = FormatGameDate(d.gameStart), end = FormatGameDate(d.gameEnd);
            ImGui::TextColored(p.textMuted, ICON_FA_CALENDAR_DAYS "  %s",
                               start.empty() ? end.c_str()
                               : end.empty() ? start.c_str()
                                             : (start + " -> " + end).c_str());
        }
        ImGui::PushTextWrapPos(0);
        if (!d.summary.empty()) ImGui::TextUnformatted(d.summary.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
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
        ImGui::TextUnformatted(store.campaign->name().c_str());
    }
    ImGui::TextColored(p.textMuted, "%s/DnD Toolbox", store.campaign->folder().c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_ROTATE "  Reload")) {
        store.reload();
        store.refreshVault();
        Toast("Reloaded from the vault", ToastKind::Info);
    }
    ui::Tooltip("Pick up changes made in Obsidian");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    if (ImGui::BeginCombo("##switch", ICON_FA_SHUFFLE "  Switch campaign")) {
        for (const auto& folder : store.campaignFolders)
            if (ImGui::Selectable(folder.c_str(), folder == store.campaign->folder())) store.open(folder, true);
        ImGui::Separator();
        if (ImGui::Selectable("Close campaign")) {
            store.close();
            settings().campaignFolder.clear();
            saveSettings();
        }
        ImGui::EndCombo();
    }
}

} // namespace

namespace {
struct TemplatePreview {
    std::string path;     // template note, relative to the vault
    std::string improved; // proposed text
    bool pc = false;
    bool open = false;
};

TemplatePreview& templatePreview() {
    static TemplatePreview t;
    return t;
}

std::string todayDate() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local);
    return buffer;
}

void ReplaceTemplate(const TemplatePreview& t) {
    VaultStore& store = vaultStore();
    const dnd::VaultIndex& vault = store.index();
    const auto original = vault.text(t.path);
    if (!original) return;
    // Back up outside Templates/ so Templater's template list stays clean.
    const std::string title = std::filesystem::u8path(t.path).stem().u8string();
    const std::string backup = "DnD Toolbox Backups/Templates/" + title + " (" + todayDate() + ").md";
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
    int found = 0;
    for (const auto& n : vault.notes()) {
        if (n.folder != "Templates" && n.folder.rfind("Templates/", 0) != 0) continue;
        const bool npc = std::find(n.tags.begin(), n.tags.end(), "npc") != n.tags.end();
        const bool pc = std::find(n.tags.begin(), n.tags.end(), "pc") != n.tags.end();
        if (!npc && !pc) continue;
        ++found;
        const auto text = vault.text(n.path).value_or("");
        const bool improved = dnd::isImprovedTemplate(text);
        ImGui::PushID(n.path.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(n.title.c_str());
        ImGui::SameLine();
        ImGui::TextColored(improved ? p.success : p.textMuted,
                           improved ? ICON_FA_CIRCLE_CHECK " improved" : "original");
        if (!improved) {
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_FA_WAND_SPARKLES "  Preview improved version")) {
                templatePreview() = {n.path, dnd::improveCharacterTemplate(text, pc && !npc), pc && !npc, true};
            }
        }
        ImGui::PopID();
    }
    if (found == 0) ui::WrapText(p.textMuted, "No NPC or PC templates (notes tagged #npc / #pc in Templates/) found.");

    TemplatePreview& t = templatePreview();
    if (t.open) {
        ImGui::OpenPopup("Improved template");
        t.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 40, vp->WorkSize.y * 0.8f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Improved template", nullptr, ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
        ImGui::TextWrapped("Adds properties you can filter on in Obsidian (race, location, faction, status, campaign, "
                           "first and last seen) and a quick-reference callout. Your sections are kept; the empty "
                           "Race/Age/Gender lines move into the properties. The original is backed up to "
                           "\"DnD Toolbox Backups/Templates/\".");
        ImGui::PopStyleColor();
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
        if (ui::PrimaryButton(ICON_FA_WAND_SPARKLES "  Replace my template")) {
            ReplaceTemplate(t);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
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
        if (ImGui::Button(ICON_FA_FOLDER_TREE "  Reorganize vault...")) OpenReorganizeWindow();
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
    const dnd::FileStamp stamp = path.empty() ? dnd::FileStamp{} : dnd::fileStamp(path);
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
        if (ImGui::Button("Undo changes")) draft = page.info;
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
    DrawTimeline(ctx);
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

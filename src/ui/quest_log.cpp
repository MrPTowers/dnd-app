// Quest log card (Campaign page): quests with a status, notes with [[links]] to NPCs and places,
// and the party's standing with factions (group notes), all kept in <campaign>/Quests.md.

#include "core/clock.h"
#include "core/quests.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/markdown_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <ctime>
#include <optional>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct QuestState {
    int generation = -1;
    std::string campaignFolder;
    dnd::QuestLog log;
    int filter = 0; // 0 = not finished, 1 = all, 2.. = one status
    // Editor
    bool askEdit = false;
    int editIndex = -1; // -1 = new quest
    dnd::Quest draft;
    // Add faction
    std::vector<std::string> factionChoices;
    int factionPick = -1;
};

QuestState& state() {
    static QuestState s;
    return s;
}

std::string questPath() { return campaigns().campaign->folder() + "/Quests.md"; }

void load(QuestState& s) {
    if (!campaigns().active() || !vaultStore().ready()) return;
    const dnd::VaultIndex& index = vaultStore().index();
    const std::string folder = campaigns().campaign->folder();
    if (s.generation == index.generation() && s.campaignFolder == folder) return;
    s.generation = index.generation();
    s.campaignFolder = folder;
    // From the file itself, not the index's copy: a refresh started before our last save can finish after it and
    // hand back the older text, which undid quick clicks on the standing buttons (#446).
    auto text = dnd::readFile(index.absolutePath(questPath()));
    if (!text) text = index.text(questPath());
    s.log = text ? dnd::parseQuestLog(*text) : dnd::QuestLog{};
}

void save(QuestState& s) {
    const dnd::VaultIndex& index = vaultStore().index();
    if (!SaveOrToast(index.absolutePath(questPath()), dnd::questLogText(s.log, campaigns().campaign->name()),
                     "the quest log")) {
        return;
    }
    vaultStore().refreshSoon();
}

ImVec4 statusColor(const std::string& status) {
    const Palette& p = palette();
    if (status == "active") return p.accent;
    if (status == "done") return p.success;
    if (status == "failed") return p.danger;
    return p.info;
}

void DrawEditor(QuestState& s) {
    if (s.askEdit) {
        ImGui::OpenPopup("Quest");
        s.askEdit = false;
    }
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 32, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Quest", nullptr, ImGuiWindowFlags_NoSavedSettings)) return;
    ImGui::TextUnformatted("Title");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##title", "The bridge to Resdayn", &s.draft.title);
    ImGui::TextUnformatted("Status");
    int status = 0;
    for (int i = 0; i < 4; ++i)
        if (s.draft.status == dnd::kQuestStatuses[i]) status = i;
    static const char* const labels[] = {"Open", "Active", "Done", "Failed"};
    if (ui::SegmentedControl("##status", labels, 4, &status)) s.draft.status = dnd::kQuestStatuses[status];
    ImGui::Checkbox(ICON_FA_EYE "  On the players' quest board", &s.draft.players);
    ui::Tooltip("Players see it on their page with these notes. Hide secrets in %% comments %%.");
    ImGui::TextUnformatted("Notes");
    ImGui::SameLine();
    ui::HelpMarker("Who gave it, the reward, what's next. Link NPCs and places with [[Name]].");
    ImGui::InputTextMultiline("##notes", &s.draft.notes, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 7));
    ImGui::Spacing();
    std::string title = dnd::trim(s.draft.title);
    std::replace(title.begin(), title.end(), '\n', ' ');
    const bool clash = std::any_of(s.log.quests.begin(), s.log.quests.end(), [&](const dnd::Quest& q) {
        return dnd::toLower(q.title) == dnd::toLower(title) &&
               (s.editIndex < 0 || &q != &s.log.quests[static_cast<std::size_t>(s.editIndex)]);
    });
    const bool reserved = dnd::toLower(title) == "factions";
    if (clash || reserved)
        ImGui::TextColored(palette().warning,
                           reserved ? "\"Factions\" is used for the standing list." : "Another quest has this title.");
    if (ui::DialogButtons(ICON_FA_FLOPPY_DISK "  Save", !(title.empty() || clash || reserved))) {
        dnd::Quest q = s.draft;
        q.title = title;
        q.notes = dnd::trim(q.notes);
        if (s.editIndex >= 0 && s.editIndex < static_cast<int>(s.log.quests.size()))
            s.log.quests[static_cast<std::size_t>(s.editIndex)] = q;
        else
            s.log.quests.push_back(q);
        save(s);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawFactions(ToolContext& ctx, QuestState& s) {
    const Palette& p = palette();
    ImGui::Spacing();
    ui::SectionLabel("Faction standing");
    const dnd::VaultIndex& index = vaultStore().index();
    int remove = -1;
    bool changed = false;
    for (std::size_t i = 0; i < s.log.factions.size(); ++i) {
        dnd::FactionStanding& f = s.log.factions[i];
        ImGui::PushID(static_cast<int>(i));
        if (ui::SmallIconButton(ICON_FA_MINUS, "##down") && f.standing > -3) {
            --f.standing;
            changed = true;
        }
        ImGui::SameLine(0, 2);
        if (ui::SmallIconButton(ICON_FA_PLUS, "##up") && f.standing < 3) {
            ++f.standing;
            changed = true;
        }
        ImGui::SameLine();
        const ImVec4 color = f.standing > 0 ? p.success : f.standing < 0 ? p.danger : p.textMuted;
        ui::Chip(
            ((f.standing > 0 ? "+" : "") + std::to_string(f.standing) + " " + dnd::standingLabel(f.standing)).c_str(),
            color);
        ImGui::SameLine();
        const dnd::VaultNote* note = index.resolve(f.name, questPath());
        if (note) {
            if (ui::Selectable(f.name.c_str(), false, 0, ImVec2(ImGui::CalcTextSize(f.name.c_str()).x, 0)))
                OpenNoteInBrowser(ctx, note->path);
            ui::Tooltip(("Open " + note->path).c_str());
        } else {
            ImGui::TextUnformatted(f.name.c_str());
        }
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##remove")) remove = static_cast<int>(i);
        ui::Tooltip("Stop tracking this faction");
        ImGui::PopID();
    }
    std::string removed; // #455: the save below gets an Undo
    if (remove >= 0) {
        removed = s.log.factions[static_cast<std::size_t>(remove)].name;
        s.log.factions.erase(s.log.factions.begin() + remove);
        changed = true;
    }
    // Add: group or faction notes not tracked yet.
    s.factionChoices.clear();
    for (const char* tag : {"faction", "group"})
        for (const dnd::VaultNote* n : index.withTag(tag)) {
            const bool tracked = std::any_of(s.log.factions.begin(), s.log.factions.end(),
                                             [&](const dnd::FactionStanding& f) { return f.name == n->title; });
            if (!tracked && InShownWorld(n->path) &&
                std::find(s.factionChoices.begin(), s.factionChoices.end(), n->title) == s.factionChoices.end())
                s.factionChoices.push_back(n->title);
        }
    std::sort(s.factionChoices.begin(), s.factionChoices.end());
    if (s.factionChoices.empty()) {
        if (s.log.factions.empty())
            ui::WrapText(p.textMuted, "Tag group notes with #group or #faction to track standing with them.");
    } else {
        s.factionPick = -1;
        if (ui::SearchCombo("##addfaction", s.factionChoices, &s.factionPick, "Track a faction...",
                            ImGui::GetFontSize() * 16) &&
            s.factionPick >= 0) {
            s.log.factions.push_back({s.factionChoices[static_cast<std::size_t>(s.factionPick)], 0});
            changed = true;
        }
    }
    std::optional<UndoableDelete> undo;
    if (!removed.empty()) undo.emplace("Stopped tracking " + removed);
    if (changed) save(s);
}

} // namespace

std::string QuestBoardJson() {
    QuestState& s = state();
    if (!campaigns().active() || !vaultStore().ready()) return "[]";
    load(s);
    return dnd::questBoardJson(s.log);
}

bool AddPlayerQuestNote(const std::string& quest, const std::string& who, const std::string& text) {
    QuestState& s = state();
    if (!campaigns().active() || !vaultStore().ready()) return false;
    load(s);
    const std::string date = dnd::todayDate();
    if (!dnd::addPlayerQuestNote(s.log, quest, who, date, text)) {
        Toast(who + "'s note: the quest " + quest + " isn't on the board", ToastKind::Warning);
        return false;
    }
    save(s);
    return true;
}

std::vector<dnd::Quest> ActiveQuests() {
    QuestState& s = state();
    load(s);
    std::vector<dnd::Quest> out;
    if (!campaigns().active()) return out;
    for (const auto& q : s.log.quests)
        if (q.status == "active") out.push_back(q);
    return out;
}

void DrawQuestLog(ToolContext& ctx) {
    QuestState& s = state();
    const Palette& p = palette();
    if (!vaultStore().ready()) {
        ImGui::TextColored(p.textMuted, "Indexing the vault...");
        return;
    }
    load(s);
    static const char* const filters[] = {"Open and active", "All", "Done", "Failed"};
    ui::SegmentedControl("##questfilter", filters, 4, &s.filter);
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_PLUS "  New quest"));
    if (ui::PrimaryButton(ICON_FA_PLUS "  New quest")) {
        s.editIndex = -1;
        s.draft = {};
        s.askEdit = true;
    }
    ui::FlowSameLine(ImGui::GetFrameHeight());
    if (ui::SmallIconButton(ICON_FA_BOOK_OPEN, "##openlog")) {
        if (vaultStore().index().find(questPath()))
            OpenNoteInBrowser(ctx, questPath());
        else
            Toast("The quest log is created with the first quest", ToastKind::Info);
    }
    ui::Tooltip(("Open " + questPath()).c_str());
    ImGui::Spacing();
    int shown = 0;
    for (std::size_t i = 0; i < s.log.quests.size(); ++i) {
        dnd::Quest& q = s.log.quests[i];
        const bool finished = q.status == "done" || q.status == "failed";
        if ((s.filter == 0 && finished) || (s.filter == 2 && q.status != "done") ||
            (s.filter == 3 && q.status != "failed"))
            continue;
        ++shown;
        ImGui::PushID(static_cast<int>(i));
        // Status chip: click to cycle open -> active -> done -> failed.
        std::string label = q.status;
        label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
        if (ui::Chip(label.c_str(), statusColor(q.status))) {
            int next = 0;
            for (int k = 0; k < 4; ++k)
                if (q.status == dnd::kQuestStatuses[k]) next = (k + 1) % 4;
            q.status = dnd::kQuestStatuses[next];
            save(s);
        }
        ui::Tooltip("Click to change the status");
        ImGui::SameLine();
        const bool open = ImGui::TreeNodeEx(q.title.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth);
        ImGui::SameLine();
        ui::BeginRightAligned("quest_tools");
        if (ui::SmallIconButton(q.players ? ICON_FA_EYE : ICON_FA_EYE_SLASH, "##players")) {
            q.players = !q.players;
            save(s);
        }
        ui::Tooltip(q.players ? "On the players' quest board: click to hide it"
                              : "Hidden from players: click to put it on their quest board");
        ImGui::SameLine(0, 4);
        if (ui::SmallIconButton(ICON_FA_PEN, "##edit")) {
            s.editIndex = static_cast<int>(i);
            s.draft = q;
            s.askEdit = true;
        }
        ui::EndRightAligned();
        if (open) {
            if (q.notes.empty()) {
                ImGui::TextColored(p.textMuted, "No notes.");
            } else {
                MarkdownContext md;
                md.vault = &vaultStore().index();
                md.notePath = questPath();
                md.rng = &ctx.rng;
                md.openNote = [&ctx](const std::string& path) { OpenNoteInBrowser(ctx, path); };
                RenderMarkdown(q.notes, md);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (shown == 0)
        ImGui::TextColored(p.textMuted, s.log.quests.empty() ? "No quests yet." : "No quests match this filter.");
    DrawFactions(ctx, s);
    DrawEditor(s);
}

} // namespace MyApp

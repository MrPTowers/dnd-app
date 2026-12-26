// Session: one page for tonight. Today's session note, the NPCs, places and other notes linked
// from tonight's section of the campaign's Session Prep note, items pinned from the Notes and
// Reference pages, planned encounters, open to-dos as hooks, and the session timer.

#include "core/clock.h"
#include "core/markdown_table.h"
#include "core/recap.h"
#include "core/session_prep.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/markdown_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <ctime>
#include <string>
#include <vector>

namespace MyApp {

namespace {

constexpr const char* kPinsProperty = "session-pins";

std::vector<dnd::SessionPin> loadPins() {
    return campaigns().active() ? dnd::parsePins(campaigns().campaign->property(kPinsProperty))
                                : std::vector<dnd::SessionPin>{};
}

void savePins(const std::vector<dnd::SessionPin>& pins) {
    if (campaigns().active()) campaigns().campaign->setProperty(kPinsProperty, dnd::serializePins(pins));
}

// The campaign's Session Prep note: inside the campaign folder, else anywhere in the vault.
const dnd::VaultNote* findPrepNote() {
    const dnd::VaultIndex& index = vaultStore().index();
    const std::string folder = campaigns().campaign->folder() + "/";
    const dnd::VaultNote* fallback = nullptr;
    for (const auto& n : index.notes()) {
        if (!dnd::containsIgnoreCase(n.title, "session prep")) continue;
        if (n.path.rfind(folder, 0) == 0) return &n;
        if (!fallback) fallback = &n;
    }
    return fallback;
}

void noteRow(ToolContext& ctx, const dnd::VaultNote& note, const char* icon, bool pinned) {
    ImGui::PushID(note.path.c_str());
    if (ui::SmallIconButton(icon, "##open")) OpenNoteInBrowser(ctx, note.path);
    ui::Tooltip(("Open " + note.path).c_str());
    ImGui::SameLine();
    if (ui::Selectable(note.title.c_str(), false, 0,
                       ImVec2(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() * 1.5f, 0)))
        OpenNoteInBrowser(ctx, note.path);
    if (pinned) {
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##unpin")) ToggleSessionPin("note", note.path);
        ui::Tooltip("Unpin");
    }
    ImGui::PopID();
}

void DrawPlanned(ToolContext& ctx, const dnd::VaultNote* prep, const dnd::PrepSection& section) {
    const Palette& p = palette();
    const dnd::VaultIndex& index = vaultStore().index();
    std::vector<const dnd::VaultNote*> npcs, places, other;
    std::vector<std::string> missing;
    for (const auto& target : dnd::prepLinks(section.body)) {
        const dnd::VaultNote* note = index.resolve(target, prep ? prep->path : "");
        if (!note) {
            missing.push_back(target);
            continue;
        }
        const std::string category = dnd::noteCategory(note->folder, note->tags);
        (category == "NPC" ? npcs : category == "Place" ? places : other).push_back(note);
    }
    // Pinned notes join the same groups.
    std::vector<std::pair<const dnd::VaultNote*, bool>> pinnedNotes;
    std::vector<std::string> refs;
    for (const auto& pin : loadPins()) {
        if (pin.kind == "ref") {
            refs.push_back(pin.value);
        } else if (const dnd::VaultNote* note = index.find(pin.value)) {
            pinnedNotes.emplace_back(note, true);
        }
    }
    auto group = [&](const char* label, const char* icon, const std::vector<const dnd::VaultNote*>& notes,
                     const std::string& category) {
        bool any = !notes.empty();
        for (const auto& [note, pinned] : pinnedNotes)
            any = any || dnd::noteCategory(note->folder, note->tags) == category;
        if (!any) return;
        ImGui::Spacing();
        ui::SectionLabel(label);
        for (const auto* note : notes) noteRow(ctx, *note, icon, false);
        for (const auto& [note, pinned] : pinnedNotes)
            if (dnd::noteCategory(note->folder, note->tags) == category &&
                std::find(notes.begin(), notes.end(), note) == notes.end())
                noteRow(ctx, *note, ICON_FA_THUMBTACK, true);
    };
    group("NPCs", ICON_FA_USER, npcs, "NPC");
    group("Places", ICON_FA_LOCATION_DOT, places, "Place");
    group("Other notes", ICON_FA_NOTE_STICKY, other, "");
    if (!refs.empty()) {
        ImGui::Spacing();
        ui::SectionLabel("Pinned from the reference");
        for (const auto& key : refs) {
            ImGui::PushID(key.c_str());
            const auto bar = key.rfind('|');
            const std::string name = bar == std::string::npos ? key : key.substr(bar + 1);
            if (ui::SmallIconButton(ICON_FA_BOOK, "##open")) {
                ShowReferenceKey(key);
                ctx.navigate("reference");
            }
            ImGui::SameLine();
            if (ui::Selectable(name.c_str(), false, 0,
                               ImVec2(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() * 1.5f, 0))) {
                ShowReferenceKey(key);
                ctx.navigate("reference");
            }
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##unpin")) ToggleSessionPin("ref", key);
            ui::Tooltip("Unpin");
            ImGui::PopID();
        }
    }
    if (!missing.empty()) {
        std::string list;
        for (const auto& m : missing) list += (list.empty() ? "" : ", ") + m;
        ImGui::Spacing();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(p.textMuted, "Not written yet: %s", list.c_str());
        ImGui::PopTextWrapPos();
    }
    if (npcs.empty() && places.empty() && other.empty() && pinnedNotes.empty() && refs.empty())
        ui::WrapText(p.textMuted, "Link NPCs and places in tonight's prep, or pin notes and reference entries "
                                  "with the " ICON_FA_THUMBTACK " button.");
}

void DrawEncounters(ToolContext& ctx) {
    const Palette& p = palette();
    int shown = 0;
    for (const auto& e : campaigns().encounters) {
        if (e.status != "planned" && e.status != "in-progress") continue;
        ++shown;
        ImGui::PushID(e.file.c_str());
        if (ui::SmallIconButton(ICON_FA_UPLOAD, "##load")) {
            const dnd::SavedEncounter copy = e;
            auto load = [copy, navigate = ctx.navigate] {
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
        ui::Tooltip("Load into the encounter tracker");
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(e.name.c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%d creatures%s", static_cast<int>(e.combatants.size()),
                           e.status == "in-progress" ? ", in progress" : "");
        ImGui::PopID();
    }
    if (shown == 0) ui::WrapText(p.textMuted, "No planned encounters. Save one from the Encounter page.");
}

} // namespace

bool SessionPinned(const std::string& kind, const std::string& value) {
    const auto pins = loadPins();
    return std::find(pins.begin(), pins.end(), dnd::SessionPin{kind, value}) != pins.end();
}

void ToggleSessionPin(const std::string& kind, const std::string& value) {
    if (!campaigns().active()) {
        Toast("Open a campaign to pin items to the Session page", ToastKind::Warning);
        return;
    }
    auto pins = loadPins();
    const dnd::SessionPin pin{kind, value};
    const auto it = std::find(pins.begin(), pins.end(), pin);
    if (it == pins.end()) {
        pins.push_back(pin);
        Toast("Pinned to the Session page", ToastKind::Success);
    } else {
        pins.erase(it);
    }
    savePins(pins);
}

// Where a session note's notes start (#445): its first heading with "notes" in it ("## Live Notes"), else "".
std::string notesHeading(const std::string& path) {
    const auto text = vaultStore().index().text(path);
    if (!text) return "";
    for (const auto& h : dnd::markdownHeadings(*text))
        if (dnd::containsIgnoreCase(h.text, "notes")) return h.text;
    return "";
}

void openSessionNote(ToolContext& ctx, const std::string& path) { OpenNoteInBrowser(ctx, path, notesHeading(path)); }

void DrawHomeTonight(ToolContext& ctx) {
    const Palette& p = palette();
    CampaignStore& store = campaigns();
    store.ensureOpened();
    if (!store.active()) {
        ImGui::TextColored(p.textMuted, "No campaign open.");
        if (ui::Button(ICON_FA_BOOK_ATLAS "  Open a campaign")) ctx.navigate("campaign");
        return;
    }
    if (!vaultStore().ready()) {
        ImGui::TextColored(p.textMuted, "Indexing the vault...");
        return;
    }
    const auto sessions = CampaignSessions();
    const dnd::SessionNote* todayNote = nullptr;
    for (const auto& sn : sessions)
        if (sn.date == dnd::todayDate()) todayNote = &sn;
    if (todayNote) {
        if (ui::Button(ICON_FA_BOOK_OPEN "  Today's note")) openSessionNote(ctx, todayNote->path);
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "Session %d", todayNote->number);
    } else if (ui::Button(ICON_FA_PLUS "  New session note")) {
        const std::string path = CreateTodaySession();
        if (!path.empty()) OpenNoteInBrowser(ctx, path);
    }
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_CLIPBOARD_LIST "  Session page"));
    if (ui::Button(ICON_FA_CLIPBOARD_LIST "  Session page")) ctx.navigate("session");
    DrawSessionTimer();
    const dnd::VaultNote* prep = findPrepNote();
    if (prep) DrawCurrentScene(prep->path);
}

// "Previously on": a recap drafted from a session note's log, edited here, kept in the note's
// "## Recap" section and shared with the players as a handout.
struct RecapState {
    int pick = -1;         // index into the sessions (-1 = the latest before today)
    std::string loadedFor; // the note path the text belongs to
    std::string text;
    bool showNow = true;
};

RecapState& recapState() {
    static RecapState s;
    return s;
}

void DrawRecap(const std::vector<dnd::SessionNote>& sessions) {
    const Palette& p = palette();
    RecapState& r = recapState();
    if (sessions.empty()) {
        ui::WrapText(p.textMuted, "No session notes yet: the recap is drafted from the last one.");
        return;
    }
    if (r.pick < 0 || r.pick >= static_cast<int>(sessions.size())) {
        r.pick = static_cast<int>(sessions.size()) - 1;
        if (sessions[static_cast<std::size_t>(r.pick)].date == dnd::todayDate() && r.pick > 0) --r.pick;
    }
    const dnd::SessionNote& sn = sessions[static_cast<std::size_t>(r.pick)];
    const auto label = [](const dnd::SessionNote& n) {
        return (n.number > 0 ? "Session " + std::to_string(n.number) + " - " : std::string()) + n.title;
    };
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::BeginCombo("##recapnote", label(sn).c_str())) {
        for (int i = static_cast<int>(sessions.size()) - 1; i >= 0; --i)
            if (ui::Selectable(label(sessions[static_cast<std::size_t>(i)]).c_str(), i == r.pick)) r.pick = i;
        ImGui::EndCombo();
    }
    const dnd::VaultIndex& index = vaultStore().index();
    const auto noteText = index.text(sn.path);
    const std::string campaign = campaigns().active() ? campaigns().campaign->name() : "";
    if (r.loadedFor != sn.path && noteText) { // its saved recap, or a fresh draft
        r.loadedFor = sn.path;
        r.text = dnd::noteRecap(*noteText);
        if (r.text.empty()) r.text = dnd::recapDraft(*noteText, campaign, sn.number);
    }
    ImGui::SameLine();
    if (ui::Button(ICON_FA_WAND_MAGIC_SPARKLES "  Draft again") && noteText)
        r.text = dnd::recapDraft(*noteText, campaign, sn.number);
    ui::Tooltip("From the note's live notes and what the app logged: battles, treasure, journeys, calendar events, "
                "downtime and in-game time");
    ImGui::InputTextMultiline("##recap", &r.text, ImVec2(-1, ImGui::GetFontSize() * 12), ImGuiInputTextFlags_WordWrap);
    if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK "  Save to the note") && noteText) {
        std::string error;
        if (dnd::writeFileAtomic(index.absolutePath(sn.path), dnd::noteWithRecap(*noteText, r.text), &error)) {
            vaultStore().refreshSoon();
            Toast("Saved the recap in " + sn.title, ToastKind::Success);
        } else {
            Toast("Couldn't save: " + error, ToastKind::Error);
        }
    }
    ui::Tooltip("Keeps it in the note's \"## Recap\" section");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_USERS "  Share with players"));
    ImGui::BeginDisabled(!campaigns().active() || dnd::trim(r.text).empty());
    if (ui::Button(ICON_FA_USERS "  Share with players"))
        ShareTextHandout("Previously on... " + label(sn), r.text, sn.path + "#Recap", r.showNow);
    ImGui::EndDisabled();
    ui::Tooltip("A handout for everyone (DM comments removed, links as plain text). Sharing again updates it.");
    ui::FlowSameLine(ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x +
                     ImGui::CalcTextSize("Show now").x);
    ImGui::Checkbox("Show now", &r.showNow);
}
void DrawSessionPage(ToolContext& ctx) {
    const Palette& p = palette();
    CampaignStore& store = campaigns();
    store.ensureOpened();
    if (!store.active()) {
        if (ui::EmptyState(ICON_FA_CLIPBOARD_LIST, "Open a campaign to see tonight's prep, NPCs, encounters and hooks.",
                           "Go to Campaign"))
            ctx.navigate("campaign");
        return;
    }
    if (!vaultStore().ready()) {
        ImGui::TextColored(p.textMuted, "Indexing the vault...");
        return;
    }
    const dnd::VaultIndex& index = vaultStore().index();
    const dnd::VaultNote* prep = findPrepNote();
    dnd::PrepSection section;
    if (prep)
        if (const auto text = index.text(prep->path)) section = dnd::lastPrepSection(*text);

    const float avail = ImGui::GetContentRegionAvail().x;
    const bool twoColumns = avail > ImGui::GetFontSize() * 50;
    const float left = twoColumns ? (avail - ImGui::GetStyle().ItemSpacing.x) * 0.5f : avail;
    ImGui::BeginChild("##session_left", ImVec2(left, 0), ImGuiChildFlags_AutoResizeY);

    // Session note and timer.
    ui::BeginCard("session_note", "Tonight", ICON_FA_FEATHER_POINTED);
    const auto sessions = CampaignSessions();
    const dnd::SessionNote* todayNote = nullptr;
    for (const auto& sn : sessions)
        if (sn.date == dnd::todayDate()) todayNote = &sn;
    if (todayNote) {
        if (ui::PrimaryButton(ICON_FA_BOOK_OPEN "  Open today's session note")) openSessionNote(ctx, todayNote->path);
        ui::Tooltip("Opens it in Notes, at its notes section");
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "Session %d", todayNote->number);
    } else {
        if (ui::PrimaryButton(ICON_FA_PLUS "  New session note")) {
            const std::string path = CreateTodaySession();
            if (!path.empty()) openSessionNote(ctx, path);
        }
        if (!sessions.empty()) {
            ui::FlowSameLine(ui::ButtonWidth(ICON_FA_CLOCK_ROTATE_LEFT "  Last session"));
            if (ui::Button(ICON_FA_CLOCK_ROTATE_LEFT "  Last session")) openSessionNote(ctx, sessions.back().path);
            ui::Tooltip("Opens the last session note in Notes, at its notes section");
        }
    }
    // Session Prep at tonight's section (#445).
    if (prep) {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_SCROLL "  Session Prep"));
        if (ui::Button(ICON_FA_SCROLL "  Session Prep")) OpenNoteInBrowser(ctx, prep->path, section.heading);
        ui::Tooltip(section.heading.empty() ? "Opens Session Prep in Notes"
                                            : ("Opens Session Prep in Notes, at " + section.heading).c_str());
    }
    if (!CampaignCharacterNames().empty()) {
        if (ui::Button(ICON_FA_USERS "  Add party recap")) AppendToSession("Party recap", PartyRecapLines());
        ui::Tooltip("Adds each character's HP and conditions now, levels gained, rests, natural 20s and 1s and "
                    "their biggest hit to today's session note");
        ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_TIMELINE "  Add to timeline").x +
                         ImGui::GetStyle().FramePadding.x * 2);
    }
    DrawAddToTimeline();
    DrawSessionTimer();
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("recap", "Previously on", ICON_FA_BOOK_OPEN_READER);
    DrawRecap(sessions);
    ui::EndCard();
    ImGui::Spacing();

    // Tonight's prep.
    const std::string prepTitle = section.heading.empty() ? "Prep" : "Prep: " + section.heading;
    ui::BeginCard("prep", prepTitle.c_str(), ICON_FA_SCROLL);
    if (!prep) {
        ImGui::PushTextWrapPos(0.0f);
        ui::WrapText(p.textMuted, "Add a note called \"Session Prep\" to the campaign folder, with a "
                                  "\"# Session N\" heading for each session. The last one is tonight.");
        ImGui::PopTextWrapPos();
    } else {
        if (ui::SmallIconButton(ICON_FA_PEN, "##openprep")) OpenNoteInBrowser(ctx, prep->path, section.heading);
        ui::Tooltip(("Open " + prep->path).c_str());
        ImGui::SameLine();
        ui::FitTextColored(p.textMuted, prep->path, ImGui::GetContentRegionAvail().x);
        ImGui::BeginChild("##prep_text", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 14), ImGuiChildFlags_None);
        MarkdownContext md;
        md.vault = &index;
        md.notePath = prep->path;
        md.rng = &ctx.rng;
        md.openNote = [&ctx](const std::string& path) { OpenNoteInBrowser(ctx, path); };
        RenderMarkdown(section.body, md);
        ImGui::EndChild();
    }
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("scenes", "Scenes", ICON_FA_FILM);
    DrawSessionScenes(ctx, prep ? prep->path : "");
    ui::EndCard();
    ImGui::EndChild();

    if (twoColumns) ImGui::SameLine();
    ImGui::BeginChild("##session_right", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("planned", "Planned NPCs, places and pins", ICON_FA_THUMBTACK);
    DrawPlanned(ctx, prep, section);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("encounters", "Prepared encounters", ICON_FA_KHANDA);
    DrawEncounters(ctx);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("hooks", "Open hooks", ICON_FA_FLAG);
    const auto todos = dnd::openTodos(section.body);
    const auto quests = ActiveQuests();
    for (const auto& q : quests) {
        ui::Chip("Quest", p.accent);
        ImGui::SameLine();
        ui::FitText(q.title);
    }
    if (todos.empty() && quests.empty())
        ui::WrapText(p.textMuted, "Active quests and unchecked to-dos in tonight's prep (\"- [ ] ...\") show here.");
    for (const auto& t : todos) {
        ImGui::Bullet();
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(t.c_str());
        ImGui::PopTextWrapPos();
    }
    ui::EndCard();
    ImGui::EndChild();
}

} // namespace MyApp

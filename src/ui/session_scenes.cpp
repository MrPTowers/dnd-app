// Scenes for tonight's session, kept in the campaign's Session Prep note as "## Scene: ..."
// sections (core/session_prep.h): a planner to add, edit, reorder and delete them.

#include "core/handout.h"
#include "core/music.h"
#include "core/session_prep.h"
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
#include "ui/window_utils.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct ScenesState {
    bool running = false;  // run mode: one scene at a time
    int current = -1;      // the scene being played (-1 = the first one not played)
    std::string cuedScene; // the scene whose music was last offered (#475)
    bool askEdit = false;
    int editIndex = -1; // -1 = new scene
    dnd::Scene draft;
};

ScenesState& state() {
    static ScenesState s;
    return s;
}

// Track and mood names from the vault's Music note, for the music picker.
std::vector<std::string> musicChoices() {
    std::vector<std::string> out;
    const dnd::VaultIndex& index = vaultStore().index();
    const dnd::VaultNote* note = dnd::worldNoteCalled(index, CurrentWorldScope(), "Music");
    if (!note) return out;
    const auto text = index.text(note->path);
    if (!text) return out;
    const auto tracks = dnd::parseMusicNote(*text);
    for (const auto& m : dnd::musicMoods(tracks)) out.push_back(m.name);
    for (const auto& t : tracks)
        if (std::find(out.begin(), out.end(), t.name) == out.end()) out.push_back(t.name);
    return out;
}

bool saveScenes(const std::string& prepPath, const std::vector<dnd::Scene>& scenes) {
    const dnd::VaultIndex& index = vaultStore().index();
    const std::string text = index.text(prepPath).value_or("");
    if (!SaveOrToast(index.absolutePath(prepPath), dnd::withScenes(text, scenes), "the scenes")) {
        return false;
    }
    vaultStore().refreshSoon();
    return true;
}

// A combo over `choices` that also takes typed text.
void pickOrType(const char* id, std::string& value, const std::vector<std::string>& choices, const char* hint) {
    ImGui::PushID(id);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    ImGui::InputTextWithHint("##text", hint, &value);
    if (!choices.empty()) {
        ImGui::SameLine(0, 2);
        if (ImGui::BeginCombo("##pick", nullptr, ImGuiComboFlags_NoPreview)) {
            if (ui::Selectable("(none)", value.empty())) value.clear();
            for (const auto& c : choices)
                if (ui::Selectable(c.c_str(), c == value)) value = c;
            ImGui::EndCombo();
        }
    }
    ImGui::PopID();
}

void DrawEditor(const std::string& prepPath, std::vector<dnd::Scene>& scenes) {
    ScenesState& s = state();
    if (s.askEdit) {
        ImGui::OpenPopup("Scene");
        s.askEdit = false;
    }
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 24);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("Title", "The bridge", &s.draft.title);
    std::vector<std::string> encounters;
    for (const auto& e : campaigns().encounters) encounters.push_back(e.name);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(ICON_FA_KHANDA "  Encounter");
    ImGui::SameLine(ImGui::GetFontSize() * 7);
    pickOrType("enc", s.draft.encounter, encounters, "a saved encounter");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(ICON_FA_MUSIC "  Music");
    ImGui::SameLine(ImGui::GetFontSize() * 7);
    pickOrType("music", s.draft.music, musicChoices(), "a mood or track");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(ICON_FA_CLOUD_RAIN "  Ambience");
    ImGui::SameLine(ImGui::GetFontSize() * 7);
    pickOrType("ambience", s.draft.ambience, AmbiencePresetNames(), "an ambience preset");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(ICON_FA_COINS "  Loot");
    ImGui::SameLine(ImGui::GetFontSize() * 7);
    pickOrType("loot", s.draft.loot, {"Individual CR 0-4", "Individual CR 5-10", "Hoard CR 0-4", "Hoard CR 5-10"},
               "what to roll or hand out");
    ImGui::Checkbox("Played", &s.draft.done);
    ImGui::TextUnformatted("Notes");
    ImGui::SameLine();
    ui::HelpMarker("What happens, read-aloud text. Link NPCs, places and handouts with [[Name]].");
    ImGui::InputTextMultiline("##notes", &s.draft.notes, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 8));
    std::string title = dnd::trim(s.draft.title);
    std::replace(title.begin(), title.end(), '\n', ' ');
    if (ui::DialogButtons(ICON_FA_FLOPPY_DISK "  Save", !title.empty())) {
        dnd::Scene scene = s.draft;
        scene.title = title;
        scene.notes = dnd::trim(scene.notes);
        auto updated = scenes;
        if (s.editIndex >= 0 && s.editIndex < static_cast<int>(updated.size()))
            updated[static_cast<std::size_t>(s.editIndex)] = scene;
        else
            updated.push_back(scene);
        if (saveScenes(prepPath, updated)) scenes = updated;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// The Music note's first track for a mood or track name, if any.
const dnd::MusicTrack* findTrack(const std::vector<dnd::MusicTrack>& tracks, const std::string& name) {
    for (const auto& t : tracks)
        if (dnd::toLower(t.name) == dnd::toLower(name)) return &t;
    for (const auto& t : tracks) {
        if (dnd::toLower(t.mood) == dnd::toLower(name)) return &t;
        for (const auto& tag : t.tags)
            if (dnd::toLower(tag) == dnd::toLower(name)) return &t;
    }
    return nullptr;
}

void DrawRun(ToolContext& ctx, const std::string& prepPath, std::vector<dnd::Scene>& scenes) {
    ScenesState& s = state();
    const Palette& p = palette();
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.current < 0 || s.current >= static_cast<int>(scenes.size())) {
        s.current = 0;
        while (s.current + 1 < static_cast<int>(scenes.size()) && scenes[static_cast<std::size_t>(s.current)].done)
            ++s.current;
    }
    const auto at = static_cast<std::size_t>(s.current);
    dnd::Scene& sc = scenes[at];
    // A scene with music coming up offers it (#475), once each time it becomes the current one.
    if (const std::string key = prepPath + "#" + sc.title; s.cuedScene != key) {
        s.cuedScene = key;
        if (!sc.done) CueSceneMusic(sc.title, sc.music, sc.ambience);
    }
    ImGui::BeginDisabled(s.current == 0);
    if (ui::IconButton(ICON_FA_ARROW_LEFT, "Previous scene")) --s.current;
    ImGui::EndDisabled();
    ImGui::SameLine(0, 2);
    ImGui::BeginDisabled(at + 1 >= scenes.size());
    if (ui::IconButton(ICON_FA_ARROW_RIGHT, "Next scene")) ++s.current;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "Scene %d of %d", s.current + 1, static_cast<int>(scenes.size()));
    if (sc.done) {
        ImGui::SameLine();
        ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK "  played");
    }
    ImGui::TextColored(p.accent, "%s", sc.title.c_str());
    ImGui::Separator();

    if (!sc.encounter.empty()) {
        ImGui::PushID("enc");
        const dnd::SavedEncounter* found = nullptr;
        for (const auto& e : campaigns().encounters)
            if (dnd::toLower(e.name) == dnd::toLower(sc.encounter)) found = &e;
        ImGui::BeginDisabled(!found);
        if (ui::SmallIconButton(ICON_FA_UPLOAD, "##load") && found) {
            const dnd::SavedEncounter copy = *found;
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
                                   "The encounter tracker has combatants. Loading \"" + copy.name + "\" replaces them.",
                                   "Replace", load);
        }
        ImGui::EndDisabled();
        ui::Tooltip(found ? "Load into the encounter tracker" : "No saved encounter has this name");
        ImGui::SameLine();
        ImGui::TextUnformatted((ICON_FA_KHANDA "  " + sc.encounter).c_str());
        ImGui::PopID();
    }
    if (!sc.music.empty()) {
        ImGui::PushID("music");
        std::vector<dnd::MusicTrack> tracks;
        if (const dnd::VaultNote* note = dnd::worldNoteCalled(index, CurrentWorldScope(), "Music"))
            if (const auto text = index.text(note->path)) tracks = dnd::parseMusicNote(*text);
        const dnd::MusicTrack* track = findTrack(tracks, sc.music);
        ImGui::BeginDisabled(!track);
        if (ui::SmallIconButton(ICON_FA_PLAY, "##play") && track) PlayMusicTrack(track->name, track->url);
        ui::Tooltip(track ? ("Open " + track->name).c_str() : "Not in the Music note");
        ImGui::SameLine(0, 2);
        if (ui::SmallIconButton(ICON_FA_LINK, "##copy") && track) CopyMusicTrack(track->name, track->url);
        ui::Tooltip("Copy for the Discord bot (the bot command from Settings, then the link)");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextUnformatted(
            (ICON_FA_MUSIC "  " + sc.music + (track && track->name != sc.music ? ": " + track->name : "")).c_str());
        ImGui::PopID();
    }
    if (!sc.ambience.empty()) { // #476
        ImGui::PushID("ambience");
        const auto names = AmbiencePresetNames();
        const bool found = std::any_of(names.begin(), names.end(), [&](const std::string& n) {
            return dnd::toLower(n) == dnd::toLower(sc.ambience);
        });
        ImGui::BeginDisabled(!found);
        if (ui::SmallIconButton(ICON_FA_PLAY, "##play")) StartAmbiencePreset(sc.ambience);
        ImGui::EndDisabled();
        ui::Tooltip(found ? "Fade this ambience in on this PC" : "No ambience preset has this name (Music tab)");
        ImGui::SameLine();
        ImGui::TextUnformatted((ICON_FA_CLOUD_RAIN "  " + sc.ambience).c_str());
        ImGui::PopID();
    }
    if (!sc.loot.empty()) {
        ImGui::PushID("loot");
        if (ui::SmallIconButton(ICON_FA_COINS, "##loot")) ctx.navigate("loot");
        ui::Tooltip("Go to the Loot page");
        ImGui::SameLine();
        ImGui::TextUnformatted(sc.loot.c_str());
        ImGui::PopID();
    }
    // Linked notes: open, or show to the players without the DM comments.
    for (const auto& target : dnd::prepLinks(sc.notes)) {
        const dnd::VaultNote* note = index.resolve(target, prepPath);
        if (!note) continue;
        ImGui::PushID(note->path.c_str());
        if (ui::SmallIconButton(ICON_FA_BOOK_OPEN, "##open")) OpenNoteInBrowser(ctx, note->path);
        ui::Tooltip("Open the note");
        ImGui::SameLine(0, 2);
        if (ui::SmallIconButton(ICON_FA_TV, "##show"))
            ShowTextHandout(note->title, dnd::playerSafeText(index.text(note->path).value_or(""), note->title));
        ui::Tooltip("Show to players (without the %% DM comments %%)");
        ImGui::SameLine();
        const std::string category = dnd::noteCategory(note->folder, note->tags);
        ImGui::TextUnformatted(((category == "NPC"     ? ICON_FA_USER "  "
                                 : category == "Place" ? ICON_FA_LOCATION_DOT "  "
                                                       : ICON_FA_NOTE_STICKY "  ") +
                                note->title)
                                   .c_str());
        ImGui::PopID();
    }
    if (!sc.notes.empty()) {
        ImGui::Spacing();
        MarkdownContext md;
        md.vault = &index;
        md.notePath = prepPath;
        md.rng = &ctx.rng;
        md.openNote = [&ctx](const std::string& path) { OpenNoteInBrowser(ctx, path); };
        RenderMarkdown(sc.notes, md);
    }
    ImGui::Spacing();
    if (!sc.done) {
        if (ui::PrimaryButton(at + 1 < scenes.size() ? ICON_FA_CHECK "  Done, next scene" : ICON_FA_CHECK "  Done")) {
            sc.done = true;
            if (saveScenes(prepPath, scenes) && at + 1 < scenes.size()) ++s.current;
        }
        ui::Tooltip("Marks it played (Status: done in the Session Prep note)");
    } else if (ui::Button(ICON_FA_ROTATE_LEFT "  Not played yet")) {
        sc.done = false;
        saveScenes(prepPath, scenes);
    }
}

} // namespace

// Home: the scene being played (the first not played yet) with Done, next scene.
void DrawCurrentScene(const std::string& prepPath) {
    const Palette& p = palette();
    if (prepPath.empty()) return;
    std::vector<dnd::Scene> scenes = dnd::parseScenes(vaultStore().index().text(prepPath).value_or(""));
    if (scenes.empty()) {
        ui::WrapText(p.textMuted, "No scenes planned (add them on the Session page).");
        return;
    }
    std::size_t at = 0;
    while (at < scenes.size() && scenes[at].done) ++at;
    if (at == scenes.size()) {
        ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK "  All %d scenes played", static_cast<int>(scenes.size()));
        return;
    }
    ImGui::TextColored(p.textMuted, "Scene %d of %d", static_cast<int>(at) + 1, static_cast<int>(scenes.size()));
    ImGui::SameLine();
    ImGui::TextColored(p.accent, "%s", scenes[at].title.c_str());
    std::string line;
    if (!scenes[at].encounter.empty()) line += ICON_FA_KHANDA " " + scenes[at].encounter + "   ";
    if (!scenes[at].music.empty()) line += ICON_FA_MUSIC " " + scenes[at].music + "   ";
    if (!scenes[at].ambience.empty()) line += ICON_FA_CLOUD_RAIN " " + scenes[at].ambience;
    if (!line.empty()) ImGui::TextColored(p.textMuted, "%s", line.c_str());
    if (ui::Button(at + 1 < scenes.size() ? ICON_FA_CHECK "  Done, next scene" : ICON_FA_CHECK "  Done")) {
        scenes[at].done = true;
        if (saveScenes(prepPath, scenes) && at + 1 < scenes.size())
            CueSceneMusic(scenes[at + 1].title, scenes[at + 1].music, scenes[at + 1].ambience); // (#475, #476)
    }
    ui::Tooltip("Marks it played (Status: done in the Session Prep note)");
}

void DrawSessionScenes(ToolContext& ctx, const std::string& prepPath) {
    ScenesState& s = state();
    const Palette& p = palette();
    if (prepPath.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ui::WrapText(p.textMuted, "Scenes live in the campaign's \"Session Prep\" note. Add that note first.");
        ImGui::PopTextWrapPos();
        return;
    }
    const dnd::VaultIndex& index = vaultStore().index();
    std::vector<dnd::Scene> scenes = dnd::parseScenes(index.text(prepPath).value_or(""));
    if (!scenes.empty()) {
        if (ImGui::Checkbox(ICON_FA_PLAY "  Run", &s.running)) s.current = -1;
        ui::Tooltip("Step through the scenes during play: one at a time, with its encounter, music, notes and loot");
        ImGui::SameLine();
    } else {
        s.running = false;
    }
    if (s.running) {
        DrawRun(ctx, prepPath, scenes);
        return;
    }
    if (ui::PrimaryButton(ICON_FA_PLUS "  New scene")) {
        s.editIndex = -1;
        s.draft = {};
        s.askEdit = true;
    }
    ui::Tooltip("Adds a \"## Scene:\" section to tonight's part of the Session Prep note");
    if (scenes.empty()) ImGui::TextColored(p.textMuted, "No scenes for tonight yet.");
    int move = -1, dir = 0, remove = -1;
    for (std::size_t i = 0; i < scenes.size(); ++i) {
        dnd::Scene& sc = scenes[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(sc.done ? p.success : p.textMuted, sc.done ? ICON_FA_CIRCLE_CHECK : ICON_FA_CIRCLE);
        ImGui::SameLine();
        const bool open = ImGui::TreeNodeEx(sc.title.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth);
        ImGui::SameLine();
        ui::BeginRightAligned("scene_tools");
        ImGui::BeginDisabled(i == 0);
        if (ui::SmallIconButton(ICON_FA_ARROW_UP, "##up")) {
            move = static_cast<int>(i);
            dir = -1;
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0, 2);
        ImGui::BeginDisabled(i + 1 == scenes.size());
        if (ui::SmallIconButton(ICON_FA_ARROW_DOWN, "##down")) {
            move = static_cast<int>(i);
            dir = 1;
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0, 2);
        if (ui::SmallIconButton(ICON_FA_PEN, "##edit")) {
            s.editIndex = static_cast<int>(i);
            s.draft = sc;
            s.askEdit = true;
        }
        ImGui::SameLine(0, 2);
        if (ui::SmallIconButton(ICON_FA_TRASH, "##remove")) remove = static_cast<int>(i);
        ui::EndRightAligned();
        if (open) {
            if (!sc.encounter.empty()) ImGui::TextColored(p.accent, ICON_FA_KHANDA "  %s", sc.encounter.c_str());
            if (!sc.music.empty()) ImGui::TextColored(p.accent, ICON_FA_MUSIC "  %s", sc.music.c_str());
            if (!sc.ambience.empty()) ImGui::TextColored(p.accent, ICON_FA_CLOUD_RAIN "  %s", sc.ambience.c_str());
            if (!sc.loot.empty()) ImGui::TextColored(p.accent, ICON_FA_COINS "  %s", sc.loot.c_str());
            if (!sc.notes.empty()) {
                MarkdownContext md;
                md.vault = &index;
                md.notePath = prepPath;
                md.rng = &ctx.rng;
                md.openNote = [&ctx](const std::string& path) { OpenNoteInBrowser(ctx, path); };
                RenderMarkdown(sc.notes, md);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (move >= 0) {
        const auto from = static_cast<std::size_t>(move);
        const std::size_t to = dir < 0 ? from - 1 : from + 1;
        std::swap(scenes[from], scenes[to]);
        saveScenes(prepPath, scenes);
    }
    if (remove >= 0) {
        const std::string title = scenes[static_cast<std::size_t>(remove)].title;
        ui::RequestConfirm("Delete this scene?", "\"" + title + "\" is removed from the Session Prep note.", "Delete",
                           [prepPath, remove] {
                               auto list = dnd::parseScenes(vaultStore().index().text(prepPath).value_or(""));
                               if (remove < static_cast<int>(list.size())) {
                                   UndoableDelete undo("Deleted the scene " +
                                                       list[static_cast<std::size_t>(remove)].title);
                                   list.erase(list.begin() + remove);
                                   saveScenes(prepPath, list);
                               }
                           });
    }
    DrawEditor(prepPath, scenes);
}

} // namespace MyApp

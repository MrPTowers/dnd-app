// Scenes for tonight's session, kept in the campaign's Session Prep note as "## Scene: ..."
// sections (core/session_prep.h): a planner to add, edit, reorder and delete them.

#include "core/music.h"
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
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct ScenesState {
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
    const dnd::VaultNote* note = index.resolve("Music");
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
    std::string error;
    if (!dnd::writeFileAtomic(index.absolutePath(prepPath), dnd::withScenes(text, scenes), &error)) {
        Toast("Couldn't save the scenes: " + error, ToastKind::Error);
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
            if (ImGui::Selectable("(none)", value.empty())) value.clear();
            for (const auto& c : choices)
                if (ImGui::Selectable(c.c_str(), c == value)) value = c;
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
    ImGui::BeginDisabled(title.empty());
    if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK "  Save")) {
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
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace

void DrawSessionScenes(ToolContext& ctx, const std::string& prepPath) {
    ScenesState& s = state();
    const Palette& p = palette();
    if (prepPath.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(p.textMuted, "Scenes live in the campaign's \"Session Prep\" note. Add that note first.");
        ImGui::PopTextWrapPos();
        return;
    }
    const dnd::VaultIndex& index = vaultStore().index();
    std::vector<dnd::Scene> scenes = dnd::parseScenes(index.text(prepPath).value_or(""));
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
        const float w = ImGui::GetFrameHeight();
        ImGui::SameLine(ImGui::GetContentRegionMax().x - w * 4 - 12.0f);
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
        if (open) {
            if (!sc.encounter.empty()) ImGui::TextColored(p.accent, ICON_FA_KHANDA "  %s", sc.encounter.c_str());
            if (!sc.music.empty()) ImGui::TextColored(p.accent, ICON_FA_MUSIC "  %s", sc.music.c_str());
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
                                   list.erase(list.begin() + remove);
                                   saveScenes(prepPath, list);
                               }
                           });
    }
    DrawEditor(prepPath, scenes);
}

} // namespace MyApp

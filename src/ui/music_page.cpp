// Music: the tracks in the vault's music note, filtered by scene (scenes are mapped to the note's
// headings in Settings), with a Copy link button for the Discord music bot.

#include "core/music.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct MusicState {
    int generation = -1;
    std::string notePath;
    std::vector<dnd::MusicTrack> tracks;
    std::string scene;        // "" = all tracks
    bool sceneChosen = false; // the DM picked a scene (don't follow the suggestion)
};

MusicState& state() {
    static MusicState s;
    return s;
}

void load(MusicState& s) {
    if (!vaultStore().ready()) {
        s.tracks.clear();
        s.notePath.clear();
        return;
    }
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.generation == index.generation()) return;
    s.generation = index.generation();
    s.tracks.clear();
    const dnd::VaultNote* note = index.resolve("Music");
    s.notePath = note ? note->path : "";
    if (note)
        if (const auto text = index.text(note->path)) s.tracks = dnd::parseMusicNote(*text);
}

// The scene to suggest from what's happening: a running encounter means combat.
std::string suggestedScene() {
    const dnd::Encounter& e = CurrentEncounter();
    return e.activeIndex() >= 0 ? "Combat" : "";
}

} // namespace

std::vector<std::string> MusicHeadings() {
    MusicState& s = state();
    load(s);
    return dnd::musicHeadings(s.tracks);
}

void DrawMusicPage(ToolContext& /*ctx*/) {
    MusicState& s = state();
    const Palette& p = palette();
    if (!vaultStore().ready()) {
        ui::EmptyState(ICON_FA_MUSIC, "Connect your vault to browse the tracks in your Music note.");
        return;
    }
    load(s);
    if (s.notePath.empty() || s.tracks.empty()) {
        ui::EmptyState(ICON_FA_MUSIC, "Add a note called \"Music\" with tracks under headings: a numbered item \"Name: "
                                      "description\" and its Spotify or YouTube link on the next line.");
        return;
    }
    const auto sceneMap = dnd::parseSceneMap(settings().musicScenes);
    const std::string suggestion = suggestedScene();
    if (!s.sceneChosen && !suggestion.empty() && sceneMap.count(suggestion)) s.scene = suggestion;

    // Scene chips: only scenes mapped to headings, plus "All".
    if (ui::Chip(s.scene.empty() ? ICON_FA_CHECK "  All" : "All", s.scene.empty() ? p.accent : p.textMuted)) {
        s.scene.clear();
        s.sceneChosen = true;
    }
    for (const auto& scene : dnd::musicScenes()) {
        if (!sceneMap.count(scene)) continue;
        ImGui::SameLine();
        const bool selected = s.scene == scene;
        const std::string label = (selected ? ICON_FA_CHECK "  " : "") + scene + (scene == suggestion ? " *" : "");
        if (ui::Chip(label.c_str(), selected ? p.accent : p.info)) {
            s.scene = scene;
            s.sceneChosen = true;
        }
    }
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_GEAR, "##scenes")) RequestPage("settings");
    ui::Tooltip("Choose which Music headings fit each scene (Settings, Music scenes)");
    if (sceneMap.empty())
        ImGui::TextColored(p.textMuted, "Tip: map scenes (combat, tavern, travel...) to your Music headings in "
                                        "Settings to get suggestions.");
    else if (!suggestion.empty())
        ImGui::TextColored(p.textMuted, "* suggested: an encounter is running");
    ImGui::Spacing();

    const std::vector<std::string>* headings = nullptr;
    if (!s.scene.empty()) {
        const auto found = sceneMap.find(s.scene);
        if (found != sceneMap.end()) headings = &found->second;
    }
    std::string lastHeading;
    int index = 0;
    for (const auto& track : s.tracks) {
        if (headings && std::find(headings->begin(), headings->end(), track.heading) == headings->end()) continue;
        if (track.heading != lastHeading) {
            lastHeading = track.heading;
            ImGui::Spacing();
            ui::SectionLabel(track.heading.c_str());
        }
        ImGui::PushID(index++);
        if (ui::SmallIconButton(ICON_FA_LINK, "##copy")) {
            ImGui::SetClipboardText(track.url.c_str());
            Toast("Copied the link for " + track.name, ToastKind::Success);
        }
        ui::Tooltip(("Copy the link (for the Discord music bot)\n" + track.url).c_str());
        ImGui::SameLine();
        ImGui::TextUnformatted(track.name.c_str());
        if (!track.description.empty()) {
            ImGui::SameLine();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(p.textMuted, "%s", track.description.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::PopID();
    }
}

// Settings card: which headings of the Music note fit each scene.
void DrawMusicSceneSettings() {
    const std::vector<std::string> headings = MusicHeadings();
    if (headings.empty()) {
        ImGui::TextColored(palette().textMuted, "No tracks found: add a note called \"Music\" to your vault.");
        return;
    }
    auto map = dnd::parseSceneMap(settings().musicScenes);
    bool changed = false;
    if (ImGui::BeginTable("##music_scenes", 2, ImGuiTableFlags_SizingFixedFit)) {
        for (const auto& scene : dnd::musicScenes()) {
            ImGui::PushID(scene.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(scene.c_str());
            ImGui::TableNextColumn();
            std::vector<std::string>& chosen = map[scene];
            std::string preview;
            for (const auto& h : chosen) preview += (preview.empty() ? "" : ", ") + h;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22);
            if (ImGui::BeginCombo("##headings", preview.empty() ? "None" : preview.c_str())) {
                for (const auto& h : headings) {
                    const auto it = std::find(chosen.begin(), chosen.end(), h);
                    bool on = it != chosen.end();
                    if (ImGui::Checkbox(h.c_str(), &on)) {
                        if (on)
                            chosen.push_back(h);
                        else
                            chosen.erase(it);
                        changed = true;
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (changed) {
        settings().musicScenes = dnd::serializeSceneMap(map);
        saveSettings();
    }
}

} // namespace MyApp

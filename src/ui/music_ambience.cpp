// Local ambience (#338): the vault's Audio/ folder as a mixer on the Music tab. Several loops play at once, each with
// its own volume, fading in and out; a master volume over them all. The sound card opens on the first sound played.
// Presets (#476) are named mixes kept in the vault's "Ambience Presets" note; starting one crossfades to it.

#include "core/ambience.h"
#include "core/settings.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace MyApp {

namespace {

constexpr float kDefaultLayerVolume = 0.6f;
constexpr double kRescanSeconds = 10.0; // Audio/ isn't in the vault index: looked at again now and then

struct AmbienceState {
    std::vector<dnd::AmbientSound> sounds;
    std::string scannedRoot;
    double scannedAt = -1e9;
    std::future<std::vector<dnd::AmbientSound>> scan;
    std::map<std::string, float> volumes; // per file (absolute path), kept while the app runs
    std::unique_ptr<dnd::AudioMixer> mixer;
    bool failed = false; // the sound output didn't open (told once)
    // Presets (#476), from the vault's note (reloaded when the vault index changes).
    std::vector<dnd::AmbiencePreset> presets;
    std::string presetsPath; // the note's vault path ("" when there's none yet)
    int presetsGeneration = -1;
    std::string newPresetName; // the Save mix popup
    bool openSave = false;
    std::string lastStinger; // flashed on its button for a moment (#477)
    double lastStingerAt = -1e9;
};

AmbienceState& state() {
    static AmbienceState s;
    return s;
}

// The mixer, made on first use. Screenshots get one without a sound card.
dnd::AudioMixer* mixer(bool create) {
    AmbienceState& s = state();
    if (!s.mixer && create) {
        s.mixer = std::make_unique<dnd::AudioMixer>(!IsScreenshotMode());
        s.mixer->setMaster(settings().ambienceVolume);
    }
    if (s.mixer && !s.mixer->ready()) {
        if (!s.failed) Toast(s.mixer->error(), ToastKind::Error);
        s.failed = true;
        return nullptr;
    }
    return s.mixer.get();
}

// Rescans Audio/ in the background: when the vault changes, every few seconds while the Music tab shows, and on
// the refresh button.
void rescan(bool now) {
    AmbienceState& s = state();
    if (s.scan.valid()) {
        if (s.scan.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        s.sounds = s.scan.get();
    }
    const std::string root = vaultStore().ready() ? settings().vaultPath : "";
    const double t = ImGui::GetTime();
    if (!now && root == s.scannedRoot && t - s.scannedAt < kRescanSeconds) return;
    if (root != s.scannedRoot) s.sounds.clear();
    s.scannedRoot = root;
    s.scannedAt = t;
    if (root.empty()) return;
    s.scan = std::async(std::launch::async, [root] { return dnd::listAmbientSounds(root); });
}

// The sounds, scanned now if they haven't been (a scene cue can start a preset before the Music tab was open).
const std::vector<dnd::AmbientSound>& sounds() {
    AmbienceState& s = state();
    if (s.scannedRoot.empty() || s.scan.valid()) {
        rescan(s.scannedRoot.empty());
        if (s.scan.valid()) s.sounds = s.scan.get();
    }
    return s.sounds;
}

void loadPresets() {
    AmbienceState& s = state();
    if (!vaultStore().ready()) {
        s.presets.clear();
        s.presetsPath.clear();
        s.presetsGeneration = -1;
        return;
    }
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.presetsGeneration == WorldViewGeneration()) return;
    s.presetsGeneration = WorldViewGeneration();
    s.presets.clear();
    const dnd::VaultNote* note = dnd::worldNoteCalled(index, CurrentWorldScope(), dnd::kAmbiencePresetsNote);
    s.presetsPath = note ? note->path : "";
    if (note)
        if (const auto text = index.text(note->path)) s.presets = dnd::parseAmbiencePresets(*text);
}

// Writes the presets to their note (made beside the Music note the first time).
bool savePresets(const std::vector<dnd::AmbiencePreset>& presets, const std::string& done) {
    AmbienceState& s = state();
    VaultStore& vault = vaultStore();
    const dnd::VaultIndex& index = vault.index();
    std::string rel = s.presetsPath;
    if (rel.empty()) {
        const dnd::VaultNote* music = dnd::worldNoteCalled(index, CurrentWorldScope(), "Music");
        const std::string folder = music ? std::filesystem::u8path(music->path).parent_path().generic_u8string() : "";
        rel = (folder.empty() ? "" : folder + "/") + dnd::kAmbiencePresetsNote + ".md";
    }
    const std::string full = index.absolutePath(rel);
    const std::string text = dnd::readFile(full).value_or("---\ntags:\n  - utility\n---\n");
    if (!SaveOrToast(full, dnd::withAmbiencePresets(text, presets), "the Ambience Presets note")) return false;
    s.presets = presets; // at once; the vault catches up
    s.presetsPath = rel;
    vault.refreshSoon();
    if (!done.empty()) Toast(done, ToastKind::Success);
    return true;
}

// What's playing now, as preset layers (by the sounds' keys, in Audio folder order).
std::vector<dnd::AmbienceLayer> currentMix() {
    std::vector<dnd::AmbienceLayer> out;
    const dnd::AudioMixer* m = state().mixer.get();
    if (!m) return out;
    for (const auto& sound : state().sounds)
        if (m->playing(sound.path)) out.push_back({dnd::ambienceSoundKey(sound), m->volume(sound.path)});
    return out;
}

// The preset is what's playing (same sounds, volumes within a percent).
bool isCurrent(const dnd::AmbiencePreset& preset) {
    const std::vector<dnd::AmbienceLayer> mix = currentMix();
    if (mix.size() != preset.layers.size() || mix.empty()) return false;
    for (const auto& layer : preset.layers) {
        const int at = dnd::findAmbientSound(state().sounds, layer.sound);
        if (at < 0) return false;
        const std::string key = dnd::ambienceSoundKey(state().sounds[static_cast<std::size_t>(at)]);
        const bool found = std::any_of(mix.begin(), mix.end(), [&](const dnd::AmbienceLayer& l) {
            return l.sound == key && std::fabs(l.volume - layer.volume) < 0.015f;
        });
        if (!found) return false;
    }
    return true;
}

float layerVolume(const std::string& path) {
    const auto it = state().volumes.find(path);
    return it == state().volumes.end() ? kDefaultLayerVolume : it->second;
}

void toggle(const dnd::AmbientSound& sound) {
    dnd::AudioMixer* m = mixer(true);
    if (!m) return;
    if (m->playing(sound.path)) {
        m->stop(sound.path);
        return;
    }
    if (!m->start(sound.path, layerVolume(sound.path)))
        Toast("Couldn't play " + sound.relative + " (a wav, mp3, flac or ogg file?)", ToastKind::Error);
}

// One layer: a toggle with its name, and its volume under it.
void drawLayer(const dnd::AmbientSound& sound, float width) {
    const Palette& p = palette();
    dnd::AudioMixer* m = mixer(false);
    const bool on = m && m->playing(sound.path);
    ImGui::PushID(sound.path.c_str());
    ImGui::BeginGroup();
    ImGui::PushStyleColor(ImGuiCol_Button, on ? p.accent : ui::WithAlpha(p.accent, 0.12f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::WithAlpha(p.accent, on ? 0.9f : 0.4f));
    ImGui::PushStyleColor(ImGuiCol_Text, on ? p.onAccent : p.text);
    const std::string label = std::string(on ? ICON_FA_VOLUME_HIGH "  " : ICON_FA_PLAY "  ") + sound.name;
    if (ui::FitButton(label.c_str(), width)) toggle(sound);
    ImGui::PopStyleColor(3);
    ui::Tooltip((sound.relative + (on ? "\nClick to fade it out" : "\nClick to fade it in (it loops)")).c_str());
    int percent = static_cast<int>(std::lround(layerVolume(sound.path) * 100.0f));
    ImGui::SetNextItemWidth(width);
    if (ImGui::SliderInt("##vol", &percent, 0, 100, "%d%%")) {
        state().volumes[sound.path] = static_cast<float>(percent) / 100.0f;
        if (m) m->setVolume(sound.path, static_cast<float>(percent) / 100.0f);
    }
    ImGui::EndGroup();
    ImGui::PopID();
}

} // namespace

void TickAmbience() {
    if (dnd::AudioMixer* m = state().mixer.get()) m->update();
}

std::vector<std::string> AmbiencePresetNames() {
    loadPresets();
    std::vector<std::string> names;
    for (const auto& p : state().presets) names.push_back(p.name);
    return names;
}

bool StartAmbiencePreset(const std::string& name) {
    loadPresets();
    const dnd::AmbiencePreset* preset = dnd::findAmbiencePreset(state().presets, name);
    if (!preset) {
        Toast("No ambience preset is called \"" + name + "\"", ToastKind::Warning);
        return false;
    }
    dnd::AudioMixer* m = mixer(true);
    if (!m) return false;
    const auto& all = sounds();
    std::vector<std::pair<std::string, float>> mix;
    std::string missing;
    for (const auto& layer : preset->layers) {
        const int at = dnd::findAmbientSound(all, layer.sound);
        if (at < 0) {
            missing += (missing.empty() ? "" : ", ") + layer.sound;
            continue;
        }
        const std::string& path = all[static_cast<std::size_t>(at)].path;
        mix.emplace_back(path, layer.volume);
        state().volumes[path] = layer.volume; // the sliders show the preset's volumes
    }
    for (const auto& path : m->crossfadeTo(mix))
        missing += (missing.empty() ? "" : ", ") + std::filesystem::u8path(path).filename().u8string();
    if (!missing.empty())
        Toast(preset->name + ": couldn't play " + missing + " (not in the Audio folder?)", ToastKind::Warning);
    return !mix.empty();
}

int AmbienceLayersPlaying() {
    const dnd::AudioMixer* m = state().mixer.get();
    return m ? static_cast<int>(m->playingPaths().size()) : 0;
}

std::string AmbienceSummary() {
    const dnd::AudioMixer* m = state().mixer.get();
    if (!m) return "";
    std::string names;
    for (const auto& path : m->playingPaths()) {
        std::string name = path;
        for (const auto& s : state().sounds)
            if (s.path == path) name = s.name;
        names += (names.empty() ? "" : ", ") + name;
    }
    return names;
}

void StartAmbienceForScreenshot(const std::string& name) {
    rescan(true);
    if (state().scan.valid()) state().sounds = state().scan.get();
    for (const auto& sound : state().sounds)
        if (sound.name == name) toggle(sound);
    if (dnd::findAmbiencePreset((loadPresets(), state().presets), name)) StartAmbiencePreset(name);
}

void DrawAmbienceStatus(float maxWidth) {
    const int playing = AmbienceLayersPlaying();
    if (playing == 0) return;
    const Palette& p = palette();
    ImGui::PushID("ambience_status");
    ImGui::BeginGroup();
    const float stop = ImGui::GetFrameHeight() + 6.0f;
    ui::FitTextColored(p.info, std::string(ICON_FA_CLOUD_RAIN "  ") + AmbienceSummary(),
                       std::max(ImGui::GetFontSize() * 3, maxWidth - stop));
    ui::Tooltip(("Ambience on this PC: " + AmbienceSummary()).c_str());
    ImGui::SameLine(0, 6);
    if (ui::SmallIconButton(ICON_FA_STOP, "##stop")) StopAmbience();
    ui::Tooltip("Fade the ambience out");
    ImGui::EndGroup();
    ImGui::PopID();
}

void StopAmbience() {
    if (dnd::AudioMixer* m = state().mixer.get()) m->stopAll();
}

void DrawAmbienceSection(float width) {
    AmbienceState& s = state();
    const Palette& p = palette();
    rescan(false);
    std::vector<const dnd::AmbientSound*> loops, stingers;
    for (const auto& sound : s.sounds) (sound.stinger ? stingers : loops).push_back(&sound);
    if (loops.empty() && stingers.empty()) {
        ImGui::Spacing();
        ui::WrapText(p.textMuted, ICON_FA_CLOUD_RAIN
                     "  Ambience: put sound files (wav, mp3, flac or ogg) in an \"Audio\" "
                     "folder in your vault to mix rain, a tavern crowd or dungeon drips here. Subfolders "
                     "become groups; sounds in Audio/Stingers play once, over the rest (thunder, a door slam).");
        return;
    }
    const int playing = AmbienceLayersPlaying();
    const std::string title = std::string(ICON_FA_CLOUD_RAIN "  Ambience") +
                              (playing > 0 ? "  (" + std::to_string(playing) + " playing)" : "") + "###ambience";
    if (!ImGui::CollapsingHeader(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) return;

    // Master volume, stop all, look again.
    int master = static_cast<int>(std::lround(settings().ambienceVolume * 100.0f));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "Master");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    if (ImGui::SliderInt("##ambience_master", &master, 0, 100, "%d%%")) {
        settings().ambienceVolume = static_cast<float>(master) / 100.0f;
        if (s.mixer) s.mixer->setMaster(settings().ambienceVolume);
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) saveSettings();
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_STOP "  Stop all"));
    ImGui::BeginDisabled(playing == 0);
    if (ui::Button(ICON_FA_STOP "  Stop all")) StopAmbience();
    ImGui::EndDisabled();
    ui::Tooltip("Fade every sound out");
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_ROTATE, "Look in the Audio folder again")) rescan(true);

    // Presets (#476): click to crossfade to one; right-click to update it with what's playing, or delete it.
    loadPresets();
    ImGui::Spacing();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "Presets");
    for (std::size_t i = 0; i < s.presets.size(); ++i) {
        const dnd::AmbiencePreset& preset = s.presets[i];
        const bool current = isCurrent(preset);
        const std::string label =
            std::string(current ? ICON_FA_VOLUME_HIGH "  " : "") + preset.name + "##preset" + std::to_string(i);
        const float w = std::min(ui::ButtonWidth(label.c_str()), ImGui::GetFontSize() * 14);
        ui::FlowSameLine(w);
        if (current) {
            ImGui::PushStyleColor(ImGuiCol_Button, p.accent);
            ImGui::PushStyleColor(ImGuiCol_Text, p.onAccent);
        }
        if (ui::FitButton(label.c_str(), w)) StartAmbiencePreset(preset.name);
        if (current) ImGui::PopStyleColor(2);
        std::string layers;
        for (const auto& l : preset.layers)
            layers += "\n" + l.sound + ": " + std::to_string(std::lround(l.volume * 100.0f)) + "%";
        ui::Tooltip((preset.name + layers + "\n\nClick to fade to it; right-click to update or delete").c_str());
        if (ImGui::BeginPopupContextItem()) {
            const std::vector<dnd::AmbienceLayer> mix = currentMix();
            if (ui::Selectable(ICON_FA_FLOPPY_DISK "  Save what's playing as this preset", false,
                               mix.empty() ? ImGuiSelectableFlags_Disabled : 0)) {
                auto updated = s.presets;
                updated[i].layers = mix;
                savePresets(updated, "Updated " + preset.name);
            }
            if (ui::Selectable(ICON_FA_TRASH "  Delete")) {
                const auto before = s.presets;
                auto updated = s.presets;
                const std::string gone = preset.name;
                updated.erase(updated.begin() + static_cast<std::ptrdiff_t>(i));
                if (savePresets(updated, ""))
                    Toast("Deleted the " + gone + " preset", ToastKind::Info,
                          [before] { savePresets(before, "Restored"); });
            }
            ImGui::EndPopup();
            break; // the list may have changed
        }
    }
    const char* saveLabel = ICON_FA_PLUS "  Save mix...";
    ui::FlowSameLine(ui::ButtonWidth(saveLabel));
    ImGui::BeginDisabled(playing == 0);
    if (ui::Button(saveLabel)) {
        s.newPresetName.clear();
        s.openSave = true;
    }
    ImGui::EndDisabled();
    ui::Tooltip(playing == 0 ? "Play some sounds first, then save them as a preset"
                             : "Save what's playing, with its volumes, as a preset (in the Ambience Presets note)");
    if (s.openSave) {
        ImGui::OpenPopup("Save ambience preset");
        s.openSave = false;
    }
    if (ImGui::BeginPopupModal("Save ambience preset", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##name", "Stormy harbor", &s.newPresetName);
        std::string name = dnd::trim(s.newPresetName);
        std::replace(name.begin(), name.end(), '#', ' ');
        name = dnd::trim(name);
        const dnd::AmbiencePreset* existing = dnd::findAmbiencePreset(s.presets, name);
        if (existing) ui::WrapText(p.warning, "A preset has this name: saving replaces it.");
        if (ui::DialogButtons(existing ? ICON_FA_FLOPPY_DISK "  Replace" : ICON_FA_FLOPPY_DISK "  Save",
                              !name.empty())) {
            auto updated = s.presets;
            dnd::AmbiencePreset preset{existing ? existing->name : name, currentMix()};
            bool replaced = false;
            for (auto& u : updated)
                if (u.name == preset.name) {
                    u = preset;
                    replaced = true;
                }
            if (!replaced) updated.push_back(preset);
            savePresets(updated, "Saved the " + preset.name + " preset");
        }
        ImGui::EndPopup();
    }

    // Stingers (#477): one-shots from Audio/Stingers, played once over the loops at their own volume.
    if (!stingers.empty()) {
        ImGui::Spacing();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "Stingers");
        const float slider = ImGui::GetFontSize() * 9;
        ui::FlowSameLine(slider);
        int volume = static_cast<int>(std::lround(settings().stingerVolume * 100.0f));
        ImGui::SetNextItemWidth(slider);
        if (ImGui::SliderInt("##stinger_volume", &volume, 0, 100, ICON_FA_VOLUME_HIGH "  %d%%"))
            settings().stingerVolume = static_cast<float>(volume) / 100.0f;
        if (ImGui::IsItemDeactivatedAfterEdit()) saveSettings();
        ui::Tooltip("The stingers' volume (the master volume applies too)");
        const double now = ImGui::GetTime();
        for (const dnd::AmbientSound* sound : stingers) {
            const std::string label = std::string(ICON_FA_BOLT "  ") + sound->name + "##" + sound->relative;
            const float w = std::min(ui::ButtonWidth(label.c_str()), ImGui::GetFontSize() * 12);
            ui::FlowSameLine(w);
            const bool flash = s.lastStinger == sound->path && now - s.lastStingerAt < 0.6;
            if (flash) {
                ImGui::PushStyleColor(ImGuiCol_Button, p.accent);
                ImGui::PushStyleColor(ImGuiCol_Text, p.onAccent);
            }
            if (ui::FitButton(label.c_str(), w)) {
                if (dnd::AudioMixer* m = mixer(true)) {
                    if (m->playOnce(sound->path, settings().stingerVolume)) {
                        s.lastStinger = sound->path;
                        s.lastStingerAt = now;
                    } else {
                        Toast("Couldn't play " + sound->relative + " (a wav, mp3, flac or ogg file?)",
                              ToastKind::Error);
                    }
                }
            }
            if (flash) ImGui::PopStyleColor(2);
            ui::Tooltip((sound->relative + "\nPlays once, over the ambience").c_str());
        }
    }

    // The loops by group (subfolder), as tiles.
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int columns = std::max(1, static_cast<int>((width + spacing) / (ImGui::GetFontSize() * 11.0f + spacing)));
    const float tile = (width - spacing * static_cast<float>(columns - 1)) / static_cast<float>(columns) - 1.0f;
    std::string group = "\n";
    int column = 0;
    for (const dnd::AmbientSound* sound : loops) {
        if (sound->group != group) {
            group = sound->group;
            ImGui::Spacing();
            ui::SectionLabel(group.c_str());
            column = 0;
        }
        if (column > 0) ImGui::SameLine();
        drawLayer(*sound, tile);
        column = (column + 1) % columns;
    }
}

} // namespace MyApp

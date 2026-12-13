// Local ambience (#338): the vault's Audio/ folder as a mixer on the Music tab. Several loops play at once, each with
// its own volume, fading in and out; a master volume over them all. The sound card opens on the first sound played.

#include "core/ambience.h"
#include "core/settings.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>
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
    int percent = static_cast<int>(layerVolume(sound.path) * 100.0f + 0.5f);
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
    std::vector<const dnd::AmbientSound*> loops;
    for (const auto& sound : s.sounds)
        if (!sound.stinger) loops.push_back(&sound);
    if (loops.empty()) {
        ImGui::Spacing();
        ui::WrapText(p.textMuted, ICON_FA_CLOUD_RAIN
                     "  Ambience: put sound files (wav, mp3, flac or ogg) in an \"Audio\" "
                     "folder in your vault to mix rain, a tavern crowd or dungeon drips here. Subfolders "
                     "become groups.");
        return;
    }
    const int playing = AmbienceLayersPlaying();
    const std::string title = std::string(ICON_FA_CLOUD_RAIN "  Ambience") +
                              (playing > 0 ? "  (" + std::to_string(playing) + " playing)" : "") + "###ambience";
    if (!ImGui::CollapsingHeader(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) return;

    // Master volume, stop all, look again.
    int master = static_cast<int>(settings().ambienceVolume * 100.0f + 0.5f);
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

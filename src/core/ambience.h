#pragma once

// Local ambience (#338): sound files in the vault's Audio/ folder, played on this PC's speakers. Subfolders are
// groups ("Audio/Weather/rain.ogg" is "rain" in Weather); files right in Audio/ are in "Ambience". Audio/Stingers
// holds one-shot sounds (#477) rather than loops.

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

inline constexpr const char* kAudioFolder = "Audio";

struct AmbientSound {
    std::string path;     // absolute, UTF-8
    std::string relative; // under Audio/, with forward slashes: "Weather/rain.ogg"
    std::string group;    // "Weather", "Ambience" for files right in Audio/
    std::string name;     // the file name without its extension: "rain"
    bool stinger = false; // under Audio/Stingers
};

// The sound files (wav, mp3, flac, ogg; any case) under <vaultRoot>/Audio, sorted by group then name; dot folders are
// skipped. Empty when there's no such folder.
std::vector<AmbientSound> listAmbientSounds(const std::string& vaultRoot);
bool isAudioFile(const std::string& path);

// ---- Presets (#476) ----------------------------------------------------------------------------------------------
// Named mixes, kept in their own note beside the Music note ("Ambience Presets.md"): a heading per preset, a bullet
// per sound with its volume. Sounds are named by their path under Audio/ without the extension:
//
//   # Stormy harbor
//   - Weather/rain: 60%
//   - Sea/waves: 40%

inline constexpr const char* kAmbiencePresetsNote = "Ambience Presets";

struct AmbienceLayer {
    std::string sound; // "Weather/rain"
    float volume = 0.6f;
    bool operator==(const AmbienceLayer& o) const { return sound == o.sound && volume == o.volume; }
};
struct AmbiencePreset {
    std::string name;
    std::vector<AmbienceLayer> layers;
    bool operator==(const AmbiencePreset& o) const { return name == o.name && layers == o.layers; }
};

// Presets in note order. Any heading level names one; bullets "sound: N%" (or "sound" alone: 60%) are its layers;
// other lines are ignored. Presets without layers are skipped.
std::vector<AmbiencePreset> parseAmbiencePresets(const std::string& markdown);
// The note with its presets replaced by `presets`; what comes before the first heading (front matter, an
// explanation) is kept. An empty note gets a short explanation first.
std::string withAmbiencePresets(const std::string& markdown, const std::vector<AmbiencePreset>& presets);
// A sound's name in a preset: its path under Audio/ without the extension ("Weather/rain").
std::string ambienceSoundKey(const AmbientSound& sound);
// The sound a preset layer names: its key (case ignored), else a sound with that file name when only one has it.
// -1 when none.
int findAmbientSound(const std::vector<AmbientSound>& sounds, const std::string& ref);
const AmbiencePreset* findAmbiencePreset(const std::vector<AmbiencePreset>& presets, const std::string& name);

// Plays loops (several at once, each with its own volume, fading in and out) and one-shot sounds over them, through
// miniaudio. The sound card opens on first use. `withDevice` false renders nothing to speakers (tests, screenshots):
// call render() to move time on.
class AudioMixer {
public:
    explicit AudioMixer(bool withDevice = true);
    ~AudioMixer();
    AudioMixer(const AudioMixer&) = delete;
    AudioMixer& operator=(const AudioMixer&) = delete;

    bool ready();               // the engine started (opens it on the first call)
    const std::string& error(); // why it didn't ("" when ready)

    // A loop: starts silent and fades up to `volume` (0..1) over `fadeSeconds`. Already playing: just the volume.
    // False when the file can't be opened.
    bool start(const std::string& path, float volume, float fadeSeconds = 2.0f);
    void stop(const std::string& path, float fadeSeconds = 2.0f); // fades out, then lets go of the file
    void stopAll(float fadeSeconds = 2.0f);
    bool playing(const std::string& path) const; // started and not fading out
    std::vector<std::string> playingPaths() const;
    void setVolume(const std::string& path, float volume);
    // Moves a loop's volume there over `seconds` (as update() is called); 0 seconds: at once.
    void glideVolume(const std::string& path, float volume, float seconds);
    // A preset (#476): the loops in `mix` (path, volume) fade in or glide to their volumes, every other loop fades
    // out. Returns the paths that couldn't be opened.
    std::vector<std::string> crossfadeTo(const std::vector<std::pair<std::string, float>>& mix, float seconds = 2.0f);
    float volume(const std::string& path) const; // 0 when not playing

    void setMaster(float volume); // 0..1, over everything
    float master() const;

    bool playOnce(const std::string& path, float volume); // a one-shot over the loops (#477)

    void update();                   // lets go of loops whose fade-out ended and one-shots that finished (call often)
    void render(float seconds);      // without a device: moves time on by mixing that much audio
    std::size_t loadedCount() const; // sounds still held (loops, fading ones and one-shots)

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dnd

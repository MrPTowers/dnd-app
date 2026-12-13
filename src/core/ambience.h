#pragma once

// Local ambience (#338): sound files in the vault's Audio/ folder, played on this PC's speakers. Subfolders are
// groups ("Audio/Weather/rain.ogg" is "rain" in Weather); files right in Audio/ are in "Ambience". Audio/Stingers
// holds one-shot sounds (#477) rather than loops.

#include <memory>
#include <string>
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

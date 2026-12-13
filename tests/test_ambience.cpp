#include "core/ambience.h"
#include "test_framework.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {
// A silent 16-bit stereo WAV, `seconds` long.
void writeWav(const fs::path& path, double seconds) {
    fs::create_directories(path.parent_path());
    const std::uint32_t rate = 48000, frames = static_cast<std::uint32_t>(rate * seconds), bytes = frames * 4;
    std::ofstream out(path, std::ios::binary);
    const auto u32 = [&](std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    const auto u16 = [&](std::uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
    out.write("RIFF", 4);
    u32(36 + bytes);
    out.write("WAVEfmt ", 8);
    u32(16);
    u16(1); // PCM
    u16(2);
    u32(rate);
    u32(rate * 4);
    u16(4);
    u16(16);
    out.write("data", 4);
    u32(bytes);
    const std::string silence(bytes, '\0');
    out.write(silence.data(), static_cast<std::streamsize>(silence.size()));
}
} // namespace

TEST(ambience_list) {
    const fs::path vault = fs::temp_directory_path() / "dnd_ambience_list";
    fs::remove_all(vault);
    CHECK(dnd::listAmbientSounds(vault.u8string()).empty()); // no vault, no Audio folder
    fs::create_directories(vault);
    CHECK(dnd::listAmbientSounds(vault.u8string()).empty());
    writeWav(vault / "Audio" / "Weather" / "rain.wav", 0.1);
    writeWav(vault / "Audio" / "bell.WAV", 0.1);
    writeWav(vault / "Audio" / "Stingers" / "thunder.wav", 0.1);
    writeWav(vault / "Audio" / ".trash" / "old.wav", 0.1);
    { std::ofstream(vault / "Audio" / "notes.txt") << "not a sound"; }
    const auto sounds = dnd::listAmbientSounds(vault.u8string());
    CHECK(sounds.size() == 3);
    CHECK(sounds.size() == 3 && sounds[0].group == "Ambience" && sounds[0].name == "bell" && !sounds[0].stinger);
    CHECK(sounds.size() == 3 && sounds[1].group == "Stingers" && sounds[1].stinger && sounds[1].name == "thunder");
    CHECK(sounds.size() == 3 && sounds[2].relative == "Weather/rain.wav" && sounds[2].group == "Weather");
    CHECK(dnd::isAudioFile("a.mp3") && dnd::isAudioFile("b.FLAC") && dnd::isAudioFile("c.ogg") &&
          !dnd::isAudioFile("d.md") && !dnd::isAudioFile("wav"));
    fs::remove_all(vault);
}

// The mixer without a sound card: time moves only when render() mixes audio.
TEST(ambience_mixer) {
    const fs::path dir = fs::temp_directory_path() / "dnd_ambience_mixer";
    fs::remove_all(dir);
    writeWav(dir / "rain.wav", 0.5);
    writeWav(dir / "crowd.wav", 0.5);
    writeWav(dir / "thunder.wav", 0.2);
    const std::string rain = (dir / "rain.wav").u8string(), crowd = (dir / "crowd.wav").u8string();

    dnd::AudioMixer mixer(false);
    CHECK(mixer.ready());
    CHECK(mixer.error().empty());
    CHECK(!mixer.start((dir / "missing.wav").u8string(), 0.5f));
    CHECK(mixer.start(rain, 0.6f));
    CHECK(mixer.start(crowd, 1.4f, 0)); // volume clamped, no fade
    CHECK(mixer.playing(rain) && mixer.playing(crowd));
    CHECK(mixer.playingPaths().size() == 2);
    CHECK(mixer.volume(rain) > 0.59f && mixer.volume(rain) < 0.61f);
    CHECK(mixer.volume(crowd) == 1.0f);
    mixer.setVolume(rain, 0.2f);
    CHECK(mixer.volume(rain) > 0.19f && mixer.volume(rain) < 0.21f);
    CHECK(mixer.start(rain, 0.3f)); // already playing: just the volume, no second copy
    CHECK(mixer.loadedCount() == 2 && mixer.volume(rain) > 0.29f && mixer.volume(rain) < 0.31f);

    mixer.render(1.0f); // loops keep going past the files' half second
    mixer.update();
    CHECK(mixer.playing(rain));

    mixer.stop(rain, 0.5f); // fades out: no longer "playing", but held until the fade ends
    CHECK(!mixer.playing(rain) && mixer.volume(rain) == 0.0f && mixer.loadedCount() == 2);
    mixer.render(0.2f);
    mixer.update();
    CHECK(mixer.loadedCount() == 2);
    CHECK(mixer.start(rain, 0.5f)); // brought back mid-fade
    CHECK(mixer.playing(rain) && mixer.loadedCount() == 2);
    mixer.stop(rain, 0.3f);
    mixer.render(0.5f);
    mixer.update();
    CHECK(mixer.loadedCount() == 1 && !mixer.playing(rain));

    CHECK(mixer.playOnce((dir / "thunder.wav").u8string(), 0.8f));
    CHECK(mixer.loadedCount() == 2);
    mixer.render(0.5f);
    mixer.update(); // the one-shot finished
    CHECK(mixer.loadedCount() == 1);

    mixer.setMaster(0.5f);
    CHECK(mixer.master() == 0.5f);
    mixer.stopAll(0); // at once
    CHECK(mixer.loadedCount() == 0 && mixer.playingPaths().empty());
    fs::remove_all(dir);
}

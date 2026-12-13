#include "core/ambience.h"

#include "core/text.h"

#include <miniaudio.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <system_error>
#include <vector>

namespace dnd {

namespace fs = std::filesystem;

bool isAudioFile(const std::string& path) {
    const std::string ext = toLower(fs::u8path(path).extension().u8string());
    return ext == ".wav" || ext == ".mp3" || ext == ".flac" || ext == ".ogg";
}

std::vector<AmbientSound> listAmbientSounds(const std::string& vaultRoot) {
    std::vector<AmbientSound> out;
    if (vaultRoot.empty()) return out;
    std::error_code ec;
    const fs::path root = fs::u8path(vaultRoot) / kAudioFolder;
    if (!fs::is_directory(root, ec)) return out;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().u8string();
        if (!name.empty() && name[0] == '.') {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec) || !isAudioFile(name)) continue;
        AmbientSound s;
        s.path = it->path().u8string();
        s.relative = it->path().lexically_relative(root).generic_u8string();
        const auto slash = s.relative.find('/');
        s.group = slash == std::string::npos ? "Ambience" : s.relative.substr(0, slash);
        s.stinger = toLower(s.group) == "stingers";
        s.name = it->path().stem().u8string();
        out.push_back(std::move(s));
    }
    std::sort(out.begin(), out.end(), [](const AmbientSound& a, const AmbientSound& b) {
        const std::string ga = toLower(a.group), gb = toLower(b.group);
        return ga != gb ? ga < gb : toLower(a.name) < toLower(b.name);
    });
    return out;
}

// ---- Presets ---------------------------------------------------------------------------------------------------

namespace {
std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        start = end + 1;
    }
    return lines;
}
bool headingLine(const std::string& line, std::string* title) {
    std::size_t level = 0;
    while (level < line.size() && line[level] == '#') ++level;
    if (level == 0 || level > 6 || level >= line.size() || line[level] != ' ') return false;
    *title = trim(line.substr(level + 1));
    return !title->empty();
}
std::string volumeText(float volume) { return std::to_string(std::lround(volume * 100.0f)) + "%"; }
} // namespace

std::vector<AmbiencePreset> parseAmbiencePresets(const std::string& markdown) {
    std::vector<AmbiencePreset> out;
    AmbiencePreset* current = nullptr;
    bool inFrontMatter = false;
    int lineNo = 0;
    for (const std::string& raw : splitLines(markdown)) {
        const std::string line = trim(raw);
        if (lineNo++ == 0 && line == "---") {
            inFrontMatter = true;
            continue;
        }
        if (inFrontMatter) {
            if (line == "---") inFrontMatter = false;
            continue;
        }
        std::string title;
        if (headingLine(line, &title)) {
            out.push_back({title, {}});
            current = &out.back();
            continue;
        }
        if (!current || line.size() < 2 || (line[0] != '-' && line[0] != '*') || line[1] != ' ') continue;
        std::string item = trim(line.substr(2));
        AmbienceLayer layer;
        if (const auto colon = item.rfind(':'); colon != std::string::npos) {
            std::string v = trim(item.substr(colon + 1));
            if (!v.empty() && v.back() == '%') v.pop_back();
            char* end = nullptr;
            const double percent = std::strtod(v.c_str(), &end);
            if (!v.empty() && end && *end == '\0') {
                layer.volume = std::clamp(static_cast<float>(percent) / 100.0f, 0.0f, 1.0f);
                item = trim(item.substr(0, colon));
            }
        }
        if (item.empty()) continue;
        layer.sound = item;
        current->layers.push_back(std::move(layer));
    }
    out.erase(std::remove_if(out.begin(), out.end(), [](const AmbiencePreset& p) { return p.layers.empty(); }),
              out.end());
    return out;
}

std::string withAmbiencePresets(const std::string& markdown, const std::vector<AmbiencePreset>& presets) {
    // Keep everything before the first heading (past the front matter).
    std::string head;
    bool inFrontMatter = false;
    int lineNo = 0;
    for (const std::string& raw : splitLines(markdown)) {
        const std::string line = trim(raw);
        std::string title;
        if (lineNo++ == 0 && line == "---")
            inFrontMatter = true;
        else if (inFrontMatter && line == "---")
            inFrontMatter = false;
        else if (!inFrontMatter && headingLine(line, &title))
            break;
        head.append(raw).append("\n");
    }
    if (trim(head).empty())
        head = "Ambience presets for the Music tab: a heading per preset, a line per sound from the Audio folder with "
               "its volume.\n";
    while (head.size() >= 2 && head.compare(head.size() - 2, 2, "\n\n") == 0) head.pop_back();
    std::string out = head;
    for (const auto& p : presets) {
        out.append("\n# ").append(p.name).append("\n");
        for (const auto& l : p.layers)
            out.append("- ").append(l.sound).append(": ").append(volumeText(l.volume)).append("\n");
    }
    return out;
}

std::string ambienceSoundKey(const AmbientSound& sound) {
    const auto dot = sound.relative.rfind('.');
    return dot == std::string::npos ? sound.relative : sound.relative.substr(0, dot);
}

int findAmbientSound(const std::vector<AmbientSound>& sounds, const std::string& ref) {
    const std::string want = toLower(trim(ref));
    int byName = -1, nameCount = 0;
    for (std::size_t i = 0; i < sounds.size(); ++i) {
        if (toLower(ambienceSoundKey(sounds[i])) == want || toLower(sounds[i].relative) == want)
            return static_cast<int>(i);
        if (toLower(sounds[i].name) == want) {
            byName = static_cast<int>(i);
            ++nameCount;
        }
    }
    return nameCount == 1 ? byName : -1;
}

const AmbiencePreset* findAmbiencePreset(const std::vector<AmbiencePreset>& presets, const std::string& name) {
    const std::string want = toLower(trim(name));
    for (const auto& p : presets)
        if (toLower(p.name) == want) return &p;
    return nullptr;
}

// ---- The mixer -------------------------------------------------------------------------------------------------

namespace {
struct Voice {
    std::unique_ptr<ma_sound> sound;
    float volume = 1.0f;
    bool loop = true;
    bool stopping = false;
    float glideFrom = 0.0f; // a volume glide (#476): from this to `volume`
    ma_uint64 glideStart = 0, glideEnd = 0;
    ma_uint64 stopAt = 0; // engine time (frames) when a fade-out is over
};
} // namespace

struct AudioMixer::Impl {
    bool withDevice = true;
    bool tried = false, ok = false;
    std::string error;
    ma_engine engine{};
    float master = 1.0f;
    std::map<std::string, Voice> loops;
    std::vector<Voice> oneShots;

    bool open() {
        if (tried) return ok;
        tried = true;
        ma_engine_config config = ma_engine_config_init();
        if (!withDevice) {
            config.noDevice = MA_TRUE;
            config.channels = 2;
            config.sampleRate = 48000;
        }
        const ma_result r = ma_engine_init(&config, &engine);
        ok = r == MA_SUCCESS;
        error = ok ? "" : std::string("Couldn't open the sound output (") + ma_result_description(r) + ")";
        if (ok) ma_engine_set_volume(&engine, master);
        return ok;
    }
    ma_uint64 now() { return ma_engine_get_time_in_pcm_frames(&engine); }
    ma_uint64 frames(float seconds) {
        return static_cast<ma_uint64>(std::max(0.0f, seconds) * static_cast<float>(ma_engine_get_sample_rate(&engine)));
    }
    std::unique_ptr<ma_sound> load(const std::string& path, bool stream) {
        auto sound = std::make_unique<ma_sound>();
        const ma_uint32 flags = stream ? MA_SOUND_FLAG_STREAM : MA_SOUND_FLAG_DECODE;
#ifdef _WIN32
        const std::wstring wide = fs::u8path(path).wstring();
        const ma_result r = ma_sound_init_from_file_w(&engine, wide.c_str(), flags, nullptr, nullptr, sound.get());
#else
        const ma_result r = ma_sound_init_from_file(&engine, path.c_str(), flags, nullptr, nullptr, sound.get());
#endif
        if (r != MA_SUCCESS) return nullptr;
        return sound;
    }
    static void release(Voice& v) {
        if (!v.sound) return;
        ma_sound_stop(v.sound.get());
        ma_sound_uninit(v.sound.get());
        v.sound.reset();
    }
    void fadeOut(Voice& v, float seconds) {
        if (seconds <= 0.0f) {
            release(v);
            return;
        }
        ma_sound_set_fade_in_milliseconds(v.sound.get(), -1.0f, 0.0f, static_cast<ma_uint64>(seconds * 1000));
        v.stopping = true;
        v.stopAt = now() + frames(seconds);
    }
    ~Impl() {
        for (auto& [path, v] : loops) release(v);
        for (auto& v : oneShots) release(v);
        if (ok) ma_engine_uninit(&engine);
    }
};

AudioMixer::AudioMixer(bool withDevice) : impl_(std::make_unique<Impl>()) { impl_->withDevice = withDevice; }
AudioMixer::~AudioMixer() = default;

bool AudioMixer::ready() { return impl_->open(); }
const std::string& AudioMixer::error() {
    impl_->open();
    return impl_->error;
}

bool AudioMixer::start(const std::string& path, float volume, float fadeSeconds) {
    if (!impl_->open()) return false;
    volume = std::clamp(volume, 0.0f, 1.0f);
    auto it = impl_->loops.find(path);
    if (it != impl_->loops.end() && it->second.sound) {
        Voice& v = it->second;
        if (v.stopping) { // brought back while fading out: fade up again from where it is
            v.stopping = false;
            ma_sound_set_fade_in_milliseconds(v.sound.get(), -1.0f, 1.0f, static_cast<ma_uint64>(fadeSeconds * 1000));
        }
        setVolume(path, volume);
        return true;
    }
    auto sound = impl_->load(path, true);
    if (!sound) return false;
    ma_sound_set_looping(sound.get(), MA_TRUE);
    ma_sound_set_volume(sound.get(), volume);
    if (fadeSeconds > 0.0f)
        ma_sound_set_fade_in_milliseconds(sound.get(), 0.0f, 1.0f, static_cast<ma_uint64>(fadeSeconds * 1000));
    if (ma_sound_start(sound.get()) != MA_SUCCESS) {
        ma_sound_uninit(sound.get());
        return false;
    }
    Voice v;
    v.sound = std::move(sound);
    v.volume = volume;
    impl_->loops[path] = std::move(v);
    return true;
}

void AudioMixer::stop(const std::string& path, float fadeSeconds) {
    auto it = impl_->loops.find(path);
    if (it == impl_->loops.end() || !it->second.sound || it->second.stopping) return;
    impl_->fadeOut(it->second, fadeSeconds);
    if (!it->second.sound) impl_->loops.erase(it);
}

void AudioMixer::stopAll(float fadeSeconds) {
    for (auto it = impl_->loops.begin(); it != impl_->loops.end();) {
        if (it->second.sound && !it->second.stopping) impl_->fadeOut(it->second, fadeSeconds);
        it = it->second.sound ? std::next(it) : impl_->loops.erase(it);
    }
}

bool AudioMixer::playing(const std::string& path) const {
    const auto it = impl_->loops.find(path);
    return it != impl_->loops.end() && it->second.sound && !it->second.stopping;
}

std::vector<std::string> AudioMixer::playingPaths() const {
    std::vector<std::string> out;
    for (const auto& [path, v] : impl_->loops)
        if (v.sound && !v.stopping) out.push_back(path);
    return out;
}

void AudioMixer::setVolume(const std::string& path, float volume) { glideVolume(path, volume, 0.0f); }

void AudioMixer::glideVolume(const std::string& path, float volume, float seconds) {
    const auto it = impl_->loops.find(path);
    if (it == impl_->loops.end() || !it->second.sound) return;
    Voice& v = it->second;
    v.glideFrom = ma_sound_get_volume(v.sound.get());
    v.volume = std::clamp(volume, 0.0f, 1.0f);
    v.glideStart = impl_->now();
    v.glideEnd = v.glideStart + impl_->frames(seconds);
    if (v.glideEnd == v.glideStart) ma_sound_set_volume(v.sound.get(), v.volume);
}

std::vector<std::string> AudioMixer::crossfadeTo(const std::vector<std::pair<std::string, float>>& mix, float seconds) {
    std::vector<std::string> failed;
    for (const auto& path : playingPaths())
        if (std::none_of(mix.begin(), mix.end(), [&](const auto& m) { return m.first == path; })) stop(path, seconds);
    for (const auto& [path, volume] : mix) {
        if (playing(path)) {
            glideVolume(path, volume, seconds);
        } else if (!start(path, volume, seconds)) {
            failed.push_back(path);
        }
    }
    return failed;
}

float AudioMixer::volume(const std::string& path) const {
    const auto it = impl_->loops.find(path);
    return it == impl_->loops.end() || !it->second.sound || it->second.stopping ? 0.0f : it->second.volume;
}

void AudioMixer::setMaster(float volume) {
    impl_->master = std::clamp(volume, 0.0f, 1.0f);
    if (impl_->ok) ma_engine_set_volume(&impl_->engine, impl_->master);
}
float AudioMixer::master() const { return impl_->master; }

bool AudioMixer::playOnce(const std::string& path, float volume) {
    if (!impl_->open()) return false;
    auto sound = impl_->load(path, false);
    if (!sound) return false;
    ma_sound_set_volume(sound.get(), std::clamp(volume, 0.0f, 1.0f));
    if (ma_sound_start(sound.get()) != MA_SUCCESS) {
        ma_sound_uninit(sound.get());
        return false;
    }
    Voice v;
    v.sound = std::move(sound);
    v.loop = false;
    impl_->oneShots.push_back(std::move(v));
    return true;
}

void AudioMixer::update() {
    if (!impl_->ok) return;
    const ma_uint64 now = impl_->now();
    for (auto& [path, v] : impl_->loops) { // volume glides
        if (!v.sound || v.glideEnd <= v.glideStart) continue;
        const float t = now >= v.glideEnd
                            ? 1.0f
                            : static_cast<float>(now - v.glideStart) / static_cast<float>(v.glideEnd - v.glideStart);
        ma_sound_set_volume(v.sound.get(), v.glideFrom + (v.volume - v.glideFrom) * t);
        if (t >= 1.0f) v.glideEnd = v.glideStart;
    }
    for (auto it = impl_->loops.begin(); it != impl_->loops.end();) {
        if (it->second.stopping && now >= it->second.stopAt) Impl::release(it->second);
        it = it->second.sound ? std::next(it) : impl_->loops.erase(it);
    }
    auto& shots = impl_->oneShots;
    for (auto& v : shots)
        if (v.sound && ma_sound_at_end(v.sound.get())) Impl::release(v);
    shots.erase(std::remove_if(shots.begin(), shots.end(), [](const Voice& v) { return !v.sound; }), shots.end());
}

void AudioMixer::render(float seconds) {
    if (!impl_->open() || impl_->withDevice) return;
    std::vector<float> buffer(4096 * 2);
    ma_uint64 left = impl_->frames(seconds);
    while (left > 0) {
        const ma_uint64 chunk = std::min<ma_uint64>(left, 4096);
        ma_engine_read_pcm_frames(&impl_->engine, buffer.data(), chunk, nullptr);
        left -= chunk;
    }
}

std::size_t AudioMixer::loadedCount() const { return impl_->loops.size() + impl_->oneShots.size(); }

} // namespace dnd

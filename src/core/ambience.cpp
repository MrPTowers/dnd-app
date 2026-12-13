#include "core/ambience.h"

#include "core/text.h"

#include <miniaudio.h>

#include <algorithm>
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

// ---- The mixer -------------------------------------------------------------------------------------------------

namespace {
struct Voice {
    std::unique_ptr<ma_sound> sound;
    float volume = 1.0f;
    bool loop = true;
    bool stopping = false;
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

void AudioMixer::setVolume(const std::string& path, float volume) {
    const auto it = impl_->loops.find(path);
    if (it == impl_->loops.end() || !it->second.sound) return;
    it->second.volume = std::clamp(volume, 0.0f, 1.0f);
    ma_sound_set_volume(it->second.sound.get(), it->second.volume);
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

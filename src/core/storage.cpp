#include "core/storage.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <system_error>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace dnd {

namespace fs = std::filesystem;

FileStamp fileStamp(const std::string& path) {
    // One stat call (#463): over a network drive or WSL's /mnt/c each call is a round trip, and a vault scan stamps
    // every note.
    FileStamp stamp;
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(fs::u8path(path).wstring().c_str(), GetFileExInfoStandard, &data) ||
        (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return stamp;
    stamp.exists = true;
    stamp.size = (static_cast<std::uintmax_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    stamp.modified = static_cast<std::int64_t>((static_cast<std::uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) |
                                               data.ftLastWriteTime.dwLowDateTime);
    return stamp;
#else
    struct stat st {};
    if (::stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return stamp;
#ifdef __APPLE__
    const struct timespec& mtime = st.st_mtimespec; // macOS names it differently
#else
    const struct timespec& mtime = st.st_mtim;
#endif
    stamp.modified = static_cast<std::int64_t>(mtime.tv_sec) * 1000000000LL + mtime.tv_nsec;
    stamp.exists = true;
    stamp.size = static_cast<std::uintmax_t>(st.st_size);
    return stamp;
#endif
}

std::optional<std::string> readFile(const std::string& path) {
    std::ifstream in(fs::u8path(path), std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

namespace {
// Replaces `to` with `from` atomically.
bool replaceFile(const fs::path& from, const fs::path& to, std::string* error) {
    for (int attempt = 0; attempt < 10; ++attempt) {
#if defined(_WIN32)
        if (MoveFileExW(from.wstring().c_str(), to.wstring().c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        const std::string reason = "error " + std::to_string(GetLastError());
#else
        std::error_code ec;
        fs::rename(from, to, ec);
        if (!ec) return true;
        const std::string reason = ec.message();
#endif
        if (attempt == 9) {
            if (error) *error = "couldn't replace " + to.u8string() + ": " + reason;
            return false;
        }
        // Sync clients and virus scanners hold files briefly; try again shortly.
        std::this_thread::sleep_for(std::chrono::milliseconds(25 * (attempt + 1)));
    }
    return false;
}
} // namespace

namespace {
std::mutex& observerMutex() {
    static std::mutex m;
    return m;
}
std::function<void(const std::string&, const std::string&)>& observerFn() {
    static std::function<void(const std::string&, const std::string&)> f;
    return f;
}
} // namespace

namespace {
thread_local int g_captureDepth = 0;
thread_local std::vector<CapturedWrite> g_captured;
} // namespace

namespace {
FileKeeper& keeperFn() {
    static FileKeeper f;
    return f;
}
thread_local std::string g_keepWhy;

void tellKeeper(const std::string& path, const std::string* content, FileChange change) {
    FileKeeper keeper;
    {
        std::lock_guard<std::mutex> lock(observerMutex());
        keeper = keeperFn();
    }
    if (keeper) keeper(path, content, change, g_keepWhy);
}
} // namespace

void setFileKeeper(FileKeeper keeper) {
    std::lock_guard<std::mutex> lock(observerMutex());
    keeperFn() = std::move(keeper);
}

KeepVersion::KeepVersion(std::string why) : before_(std::move(g_keepWhy)) { g_keepWhy = std::move(why); }
KeepVersion::~KeepVersion() { g_keepWhy = std::move(before_); }

bool renameFile(const std::string& from, const std::string& to, std::string* error) {
    tellKeeper(from, nullptr, FileChange::Rename);
    std::error_code ec;
    fs::rename(fs::u8path(from), fs::u8path(to), ec);
    if (ec && error) *error = ec.message();
    return !ec;
}

void beginWriteCapture() {
    if (g_captureDepth++ == 0) g_captured.clear();
}

std::vector<CapturedWrite> endWriteCapture() {
    if (g_captureDepth == 0) return {};
    if (--g_captureDepth > 0) return {};
    return std::move(g_captured);
}

bool removeFile(const std::string& path) {
    std::optional<std::string> before;
    bool capturedAlready = false;
    if (g_captureDepth > 0) {
        for (const auto& w : g_captured) capturedAlready = capturedAlready || w.path == path;
        if (!capturedAlready) before = readFile(path);
    }
    tellKeeper(path, nullptr, FileChange::Remove);
    std::error_code ec;
    if (!fs::remove(fs::u8path(path), ec) || ec) return false;
    if (g_captureDepth > 0) {
        if (!capturedAlready) g_captured.push_back({path, std::move(before), "", true});
        for (auto& w : g_captured)
            if (w.path == path) w.after.clear(), w.removed = true;
    }
    return true;
}

int restoreCapturedWrites(const std::vector<CapturedWrite>& writes, std::vector<std::string>* skipped) {
    int restored = 0;
    for (auto it = writes.rbegin(); it != writes.rend(); ++it) {
        const auto now = readFile(it->path);
        if (it->removed ? now.has_value() : (!now || *now != it->after)) {
            if (skipped) skipped->push_back(it->path);
            continue;
        }
        const bool ok = it->before ? writeFileAtomic(it->path, *it->before) : removeFile(it->path);
        restored += ok ? 1 : 0;
    }
    return restored;
}

void setFileWriteObserver(std::function<void(const std::string& path, const std::string& content)> observer) {
    std::lock_guard<std::mutex> lock(observerMutex());
    observerFn() = std::move(observer);
}

bool writeFileAtomic(const std::string& path, const std::string& content, std::string* error) {
    const fs::path target = fs::u8path(path);
    std::error_code ec;
    // Undo capture (#455): the text from before the first write, kept once the write has worked.
    bool capturedAlready = false;
    std::optional<std::string> before;
    if (g_captureDepth > 0) {
        for (const auto& w : g_captured) capturedAlready = capturedAlready || w.path == path;
        if (!capturedAlready) before = readFile(path);
    }
    if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
    // Hidden temp file in the same directory (same volume, so the rename is atomic);
    // Obsidian ignores dot-files, so it never shows up as a note.
    const fs::path temp = target.parent_path() / ("." + target.filename().u8string() + ".dndtmp");
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "couldn't write " + temp.u8string();
            return false;
        }
        out << content;
        out.flush();
        if (!out) {
            if (error) *error = "couldn't write " + temp.u8string();
            out.close();
            fs::remove(temp, ec);
            return false;
        }
    }
    tellKeeper(path, &content, FileChange::Write);
    if (!replaceFile(temp, target, error)) {
        fs::remove(temp, ec);
        return false;
    }
    if (g_captureDepth > 0) {
        if (!capturedAlready) g_captured.push_back({path, std::move(before), ""});
        for (auto& w : g_captured)
            if (w.path == path) w.after = content;
    }
    std::function<void(const std::string&, const std::string&)> observer;
    {
        std::lock_guard<std::mutex> lock(observerMutex());
        observer = observerFn();
    }
    if (observer) observer(path, content);
    return true;
}

SaveResult saveIfUnchanged(const std::string& path, const std::string& content, const FileStamp& expected,
                           FileStamp* updated, std::string* error) {
    if (fileStamp(path) != expected) return SaveResult::Conflict;
    if (!writeFileAtomic(path, content, error)) return SaveResult::Error;
    if (updated) *updated = fileStamp(path);
    return SaveResult::Saved;
}

} // namespace dnd

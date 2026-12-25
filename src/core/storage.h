#pragma once

// Crash-safe file writing and change detection. Used for everything the app saves,
// including notes inside an Obsidian vault that Obsidian Sync may update at any time.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

// Identity of a file's current contents on disk: existence, size and modification time.
struct FileStamp {
    bool exists = false;
    std::uintmax_t size = 0;
    std::int64_t modified = 0; // file clock ticks; only compared for equality

    bool operator==(const FileStamp& o) const { return exists == o.exists && size == o.size && modified == o.modified; }
    bool operator!=(const FileStamp& o) const { return !(*this == o); }
};

FileStamp fileStamp(const std::string& path);

std::optional<std::string> readFile(const std::string& path);

// Writes `content` to a hidden temporary file next to `path`, then atomically replaces
// `path` with it (retrying briefly if another program has the file locked). Readers never
// see a half-written file, and a crash leaves either the old or the new version.
// Creates missing parent directories.
bool writeFileAtomic(const std::string& path, const std::string& content, std::string* error = nullptr);
// Called after every successful writeFileAtomic with the path and the new content (from whichever thread wrote it),
// so the vault index can keep the app's own writes (#453). nullptr to stop.
// Recording writes for undo (#455): while a capture is open on this thread, every writeFileAtomic keeps the file's
// text from before the first write to it (nullopt when it didn't exist) and the text after the last one.
struct CapturedWrite {
    std::string path;
    std::optional<std::string> before;
    std::string after;
    bool removed = false; // removeFile took it away
};
// Deletes a file; captured like a write (Undo writes it back). False if it couldn't.
bool removeFile(const std::string& path);
void beginWriteCapture();
std::vector<CapturedWrite> endWriteCapture();
// Puts captured files back as they were before, skipping any changed since (by text). Files that didn't exist are
// removed. Returns how many were put back; `skipped` gets the ones left alone.
int restoreCapturedWrites(const std::vector<CapturedWrite>& writes, std::vector<std::string>* skipped = nullptr);

// Called before a file is replaced, removed or renamed by the functions here (from whichever thread), while its old
// content is still there, so the backups can keep it (#227). `content` is the new text, nullptr when there's none.
// `why` is the reason of the KeepVersion around it, "" for an ordinary save.
enum class FileChange { Write, Remove, Rename };
using FileKeeper =
    std::function<void(const std::string& path, const std::string* content, FileChange change, const std::string& why)>;
void setFileKeeper(FileKeeper keeper);
// Everything written on this thread while it's alive keeps a version, however recent the last one is.
class KeepVersion {
public:
    explicit KeepVersion(std::string why);
    ~KeepVersion();
    KeepVersion(const KeepVersion&) = delete;
    KeepVersion& operator=(const KeepVersion&) = delete;

private:
    std::string before_;
};
// Renames a file (its old name keeps its history). False, with `error`, when it couldn't.
bool renameFile(const std::string& from, const std::string& to, std::string* error = nullptr);

void setFileWriteObserver(std::function<void(const std::string& path, const std::string& content)> observer);

enum class SaveResult { Saved, Conflict, Error };

// Saves only if the file still matches `expected` (what the app last read or wrote);
// otherwise returns Conflict so the caller can ask the user. On success `updated` (if
// given) receives the new stamp.
SaveResult saveIfUnchanged(const std::string& path, const std::string& content, const FileStamp& expected,
                           FileStamp* updated = nullptr, std::string* error = nullptr);

} // namespace dnd

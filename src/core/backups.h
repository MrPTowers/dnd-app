#pragma once

// Backups (#227): earlier versions of the files the app writes, and a daily snapshot of them, in a folder outside the
// vault. Each content is kept once, however many versions and snapshots have it.
//
//   DnD Toolbox backups.json   marks the folder, so a missing drive isn't mistaken for an empty one
//   objects/ab/ab12...         a file's content, named by its SHA-256
//   versions.jsonl             one line per version kept
//   snapshots/<unix time>.json what every file was then
//
// Files are named "vault/<path in the vault>" and "app/<path in the settings folder>".

#include "core/vault.h"

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace dnd {

inline constexpr const char* kBackupMark = "DnD Toolbox backups.json";
inline constexpr const char* kSettingsBackup = "app/settings.conf";

struct BackupVersion {
    std::string vault; // the vault's full path, "" for the app's own files
    std::string file;  // "vault/..." or "app/..."
    std::string hash;
    std::string why;     // "" for a save, else "delete", "rename", "restore", "import", "fix"
    long long time = 0;  // when it was kept
    long long saved = 0; // when that content was written (0 = unknown)
    std::uint64_t size = 0;
};

struct BackupFile {
    std::string hash;
    std::uint64_t size = 0;
    long long saved = 0;
};
struct BackupSnapshot {
    std::string vault;
    long long time = 0;
    bool byHand = false;                     // "Back up now"
    std::map<std::string, BackupFile> files; // by name
};

struct BackupSource { // a file for a snapshot
    std::string file; // its name in the backups
    std::string path; // on this computer
};

// What a daily snapshot holds: every campaign's and world's "DnD Toolbox" folder (pictures too), session notes, the
// timelines and calendars, and the app's own files. The settings travel as `kSettingsBackup`.
std::vector<BackupSource> backupSources(const VaultIndex* vault, const std::vector<std::string>& campaigns,
                                        const std::string& configDir);
// The app's settings file as it's kept: without the Cloudflare token, the window's place and this computer's folders.
std::string settingsForBackup(const std::string& text);
// Today's settings with only the keys a backup has: the ones it doesn't stay as they are when it's restored.
std::string settingsLike(const std::string& now, const std::string& backup);
// Whether a setting is in the backups at all.
bool isBackedUpSetting(const std::string& key);
// The same text with keys and pairings hidden, to show.
std::string settingsToShow(const std::string& text);

// Which of these times stay (`true`): all of the last 30 days, then the newest of each week, up to 6 months.
std::vector<bool> backupsToKeep(const std::vector<long long>& times, long long now);

// Whether a save should keep the text it replaces: five minutes after the last version, or right away when someone
// else wrote that text (Obsidian, another computer).
bool shouldKeepVersion(long long lastKept, long long now, bool changedElsewhere);

class BackupStore { // safe to use from several threads
public:
    // Opens the folder, making it when `create`. False (with `error`) when it isn't there or can't be written.
    bool open(const std::string& dir, bool create, std::string* error = nullptr);
    bool isOpen() const;
    std::string dir() const;

    // Keeps a content as a version of a file; nothing is added when it's the newest version already.
    bool keep(BackupVersion v, const std::string& data, std::string* error = nullptr);
    // Copies what's new into a snapshot. A file whose size and time are the same as in the last one isn't read again.
    bool snapshot(const std::string& vault, const std::vector<BackupSource>& sources, long long now, bool byHand,
                  std::string* error = nullptr);
    // Drops what's too old, then the oldest until everything fits in `limit` bytes (0 = no limit); the newest snapshot
    // and `pinned` contents always stay.
    void prune(long long now, std::uint64_t limit, const std::set<std::string>& pinned = {});

    // A content, checked against its name; nullopt when it's gone or damaged.
    std::optional<std::string> read(const std::string& hash) const;
    std::string objectPath(const std::string& hash) const;

    // Newest first. `vault` is matched by its path, or by its folder's name when the path has no backups (it moved).
    std::vector<BackupSnapshot> snapshots(const std::string& vault) const;
    // A file's versions and what the snapshots have of it, each content once, newest first.
    std::vector<BackupVersion> history(const std::string& vault, const std::string& file) const;
    std::vector<std::string> files(const std::string& vault) const;              // every file with a history, by name
    long long lastKept(const std::string& vault, const std::string& file) const; // 0 = never
    long long lastSnapshot(const std::string& vault) const;
    std::uint64_t used() const;
    int generation() const; // goes up with every change

    // Copies everything to another folder and uses that one from then on; the old one is emptied once all of it is
    // there. A folder that holds backups already is just used.
    bool moveTo(const std::string& dir, std::string* error = nullptr);

private:
    std::string known(const std::string& vault) const; // the vault's path as the backups have it
    bool store(const std::string& hash, const std::string& data, std::string* error);
    bool load(std::string* error);

    mutable std::recursive_mutex mutex_;
    std::string dir_;
    std::vector<BackupVersion> versions_; // as kept
    std::vector<BackupSnapshot> snapshots_;
    std::map<std::string, std::uint64_t> objects_; // hash -> size
    std::uint64_t used_ = 0;
    int generation_ = 0;
};

long long savedTime(const std::string& path); // when a file was last written, unix seconds (0 = it isn't there)

// ---- Restoring -------------------------------------------------------------------------------------------------

struct RestoreItem {
    enum class State { Changed, Missing, Newer }; // Newer: made since, not in the snapshot
    std::string file, hash;                       // hash: what it goes back to ("" for a newer one)
    State state = State::Changed;
    bool chosen = true;
};
// What restoring a snapshot would do. `now` is what a snapshot would hold today.
std::vector<RestoreItem> compareSnapshot(const BackupStore& store, const BackupSnapshot& snapshot,
                                         const std::vector<BackupSource>& now, const std::string& vaultRoot,
                                         const std::string& configDir);
// The full path of a backed-up file here ("" when its name isn't safe or there's no vault).
std::string backupTarget(const std::string& file, const std::string& vaultRoot, const std::string& configDir);
// Puts a file's earlier content back; the player's link a character has now stays. Not for the settings.
bool restoreBackup(const BackupStore& store, const std::string& hash, const std::string& target,
                   std::string* error = nullptr);

} // namespace dnd

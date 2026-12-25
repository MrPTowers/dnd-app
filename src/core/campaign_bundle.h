#pragma once

// Campaign exports (#405): one zip with a campaign's folder, the world notes it links to, their pictures and the
// world's app data, to move to another computer or to hand to a co-DM; and the import with its preview and undo.
//
// The zip: "DnD Toolbox export.json" (what it is, and in a move the keys that keep player links working and the app's
// settings), "Vault/<path in the vault>" and, in a move, "App/<file of the app's settings folder>". Full paths to
// pictures inside the vault are kept as "vault://<path>", so they fit the vault they're brought into.

#include "core/vault.h"
#include "core/zip_file.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

enum class BundleKind { Move, CoDm };
enum class BundlePart { Campaign, World, Pictures, Audio };

struct BundleWish {
    std::vector<std::string> campaigns;      // the ones to export (vault-relative folders)
    std::vector<std::string> otherCampaigns; // never followed into
};

struct BundleFile {
    std::string path;   // in the vault it goes to
    std::string source; // the file on this computer (absolute)
    BundlePart part = BundlePart::Campaign;
    std::uintmax_t size = 0;
};

struct BundlePlan {
    std::vector<BundleFile> files;              // by path; Audio is listed even when it isn't wanted
    std::map<std::string, std::string> outside; // full paths of pictures outside the vault -> their path in it
    int otherCampaignLinks = 0;                 // notes left out because they're another campaign's
    std::size_t count(BundlePart part) const;
    std::uintmax_t size(BundlePart part) const;
};

// What an export of these campaigns holds: their folders whole, every note reached by links from there, and what
// those use.
BundlePlan planBundle(const VaultIndex& vault, const BundleWish& wish);

struct BundleCloud { // what keeps the players' links working
    std::string url, syncKey;
    std::string campaigns; // JSON as in Settings::cloudCampaigns, only the exported ones
};

struct BundleSpec {
    BundleKind kind = BundleKind::CoDm;
    std::vector<std::string> campaigns;
    std::string vaultRoot, appVersion, made; // made: "2026-12-26 14:05"
    bool audio = false;
    BundleCloud cloud; // left out of a co-DM's export, whatever it holds
    // The app's settings ("" values too) and files of its settings folder (name -> full path); a move only.
    std::map<std::string, std::string> settings;
    std::map<std::string, std::string> appFiles;
};

// Settings that stay on their computer: folders, the window, the Cloudflare token and account, and pairings.
bool isMovableSetting(const std::string& key);
// A full path's place in the vault ("" when it's elsewhere). Drive letters and Windows paths ignore case.
std::string placeInVault(const std::string& path, const std::string& root);
// A character file's text with the player link `current` has: an older or another computer's copy never brings one
// back.
std::string withPlayerLinkOf(const std::string& data, const std::string& current);
// The app's own files that go with a move, of the ones in its settings folder: name -> full path.
bool isMovableAppFile(const std::string& name); // "dice_macros.txt", "homebrew/..."
std::map<std::string, std::string> movableAppFiles(const std::string& configDir);

struct BundleProgress {
    std::atomic<int> done{0}, total{0};
    std::atomic<bool> stop{false};
};

// Writes the zip. "" when it worked, else why not (nothing is left behind).
std::string writeBundle(const BundlePlan& plan, const BundleSpec& spec, const std::string& zipPath,
                        BundleProgress* progress = nullptr);

struct Bundle {
    ZipReader zip;
    BundleKind kind = BundleKind::CoDm;
    std::vector<std::string> campaigns;
    std::string appVersion, made;
    BundleCloud cloud;
    std::map<std::string, std::string> settings;
};
std::optional<Bundle> openBundle(const std::string& zipPath, std::string* error = nullptr);

// Whether a path from a zip may be written into a vault: relative, inside it, and nothing hidden (.obsidian holds
// plugins, which are programs).
bool safeBundlePath(const std::string& path);

enum class ImportState { New, Changed, Same };
enum class ImportChoice { None, Keep, Replace, Both };
struct ImportFile {
    std::string path; // in the vault
    std::string entry;
    ImportState state = ImportState::New;
    ImportChoice choice = ImportChoice::None; // for a changed one
    bool canKeepBoth = false;                 // the app's own data can't: it reads one file of each name
    std::uintmax_t size = 0;
};
// The zip's vault files against the vault, by path.
std::vector<ImportFile> compareBundle(const Bundle& bundle, const std::string& vaultRoot,
                                      BundleProgress* progress = nullptr);
bool importReady(const std::vector<ImportFile>& files); // every changed file has a choice

// What an import did, kept to undo it.
struct ImportRecord {
    struct File {
        std::string path;   // absolute
        std::string backup; // the replaced content's name in the backups, "" when it's new
        std::uint32_t crc = 0;
    };
    std::string vaultRoot, made;
    std::vector<std::string> campaigns;
    std::vector<File> files;
    std::vector<std::string> folders; // made for them, the outermost first
    std::map<std::string, std::string> settingsBefore;
    int added = 0, replaced = 0;
    std::vector<std::string> errors;
};
std::string importRecordToJson(const ImportRecord& r);
std::optional<ImportRecord> importRecordFromJson(const std::string& json);

// Keeps a file's content before it's replaced; returns its name in the backups, "" when it couldn't.
using BackupKeep = std::function<std::string(const std::string& path, const std::string& data, std::string* error)>;
using BackupRead = std::function<std::optional<std::string>(const std::string& name)>;

// Brings the files in. Replaced ones are backed up first; one that can't be isn't replaced.
// `configDir`: where the app's files go, "" to leave them out.
ImportRecord importBundle(const Bundle& bundle, const std::vector<ImportFile>& files, const std::string& vaultRoot,
                          const BackupKeep& backup, const std::string& configDir, BundleProgress* progress = nullptr);
// Puts everything back, except files changed since. Returns how many; `skipped` gets those left alone.
int undoImport(const ImportRecord& record, const BackupRead& backups, std::vector<std::string>* skipped = nullptr);

} // namespace dnd

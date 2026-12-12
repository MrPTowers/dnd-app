#pragma once

// Homebrew from the public 5etools homebrew repository (TheGiddyLimit/homebrew): the catalog
// built from its _generated indexes, search, the list of installed files, update detection,
// and a registry of homebrew sources so every tool can mark homebrew content.

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace dnd {

inline constexpr const char* kHomebrewRepo = "TheGiddyLimit/homebrew";
inline constexpr const char* kHomebrewBranch = "master";

// Content kinds the app uses, with the 5etools property names each covers.
struct HomebrewKind {
    const char* label; // "Monsters"
    std::vector<std::string> props;
};
const std::vector<HomebrewKind>& homebrewKinds();

struct HomebrewListing {
    std::string path;                 // "creature/Kobold Press; Tome of Beasts.json"
    std::string title;                // "Tome of Beasts"
    std::string author;               // "Kobold Press"
    std::vector<std::string> sources; // abbreviations
    std::vector<std::string> kinds;   // labels from homebrewKinds() the file has
    long long modified = 0;           // unix seconds
    bool edition2024 = false;
};

// Builds the catalog from _generated/index-meta.json, index-props.json and
// index-timestamps.json. Only files with content the app uses are listed, sorted by title.
std::vector<HomebrewListing> parseHomebrewCatalog(const std::string& metaJson, const std::string& propsJson,
                                                  const std::string& timestampsJson);
// Every word of `query` in the title, author, path or sources; `kind` "" for any.
std::vector<const HomebrewListing*> searchHomebrew(const std::vector<HomebrewListing>& catalog,
                                                   const std::string& query, const std::string& kind);

// raw.githubusercontent.com URL for a repository path (spaces, ';' and the like escaped).
std::string homebrewUrl(const std::string& path);
// The file's page on GitHub, for reading it in the web browser (#444).
std::string homebrewPageUrl(const std::string& path);

struct HomebrewSource {
    std::string id; // "json" id used in the content's "source" fields
    std::string abbreviation;
    std::string full; // "Tome of Beasts"
};
// _meta.sources of a downloaded file.
std::vector<HomebrewSource> homebrewSources(const std::string& jsonText);

struct InstalledHomebrew {
    std::string path; // repository path; the file lives at <homebrew dir>/files/<path>
    std::string title;
    std::string author;
    std::vector<std::string> kinds;
    std::vector<HomebrewSource> sources;
    long long modified = 0;
    bool enabled = true;
};

struct HomebrewManifest {
    long long checked = 0;       // last update check
    bool vaultStatblocks = true; // vault Fantasy Statblocks as homebrew monsters
    std::vector<InstalledHomebrew> files;

    InstalledHomebrew* find(const std::string& path);
};
HomebrewManifest parseHomebrewManifest(const std::string& json);
std::string homebrewManifestJson(const HomebrewManifest& manifest);

// Installed files the catalog has a newer version of.
std::vector<std::string> homebrewUpdates(const HomebrewManifest& manifest, const std::vector<HomebrewListing>& catalog);

// ---- Source registry --------------------------------------------------------------------------

// Source id/abbreviation -> homebrew title, for the "Homebrew" marks. Set on the main thread
// whenever the enabled homebrew changes; read from anywhere.
void setHomebrewSources(std::map<std::string, std::string> sources);
// The homebrew title for a source ("" if it isn't homebrew).
std::string homebrewTitle(const std::string& source);
inline constexpr const char* kVaultSource = "Vault"; // monsters from the vault's statblocks

// ---- Background work ---------------------------------------------------------------------------

// Runs one function on a background thread at a time; it returns "" or an error message.
class BackgroundJob {
public:
    ~BackgroundJob();
    bool start(std::function<std::string()> work); // false if already running
    bool running() const { return running_; }
    // True once after the work finished; `error` gets its result.
    bool finished(std::string& error);

private:
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> done_{false};
    std::mutex mutex_;
    std::string error_;
};

} // namespace dnd

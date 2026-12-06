#pragma once

// A JSON (or any) file kept in the vault next to the open campaign or in its world, followed as things change: the
// vault, the open campaign and its world (the file moves with them), and the file itself changing on disk (a sync,
// an edit in another app). Collections, encounter setups and world homebrew keep their files this way.

#include "core/storage.h"

#include <functional>
#include <optional>
#include <string>

namespace MyApp {

// The open campaign's world folder (vault-relative, "" = the vault itself), or the world detected in the vault
// when no campaign is open. "" too when the vault isn't connected.
std::string CurrentWorldFolder();

enum class VaultFileScope { World, Campaign };

class VaultFileWatch {
public:
    // Call every frame (it checks the disk every 2 seconds). `pathFor(folder)` gives the file's vault-relative path in
    // a world or campaign folder. True when the content should be read again: the place changed (another vault,
    // campaign or world; maybe none) or the file changed on disk. Then call read().
    bool update(VaultFileScope scope, const std::function<std::string(const std::string& folder)>& pathFor);
    // The file's text (nullopt when there's no place for it or it doesn't exist yet), noting its stamp.
    std::optional<std::string> read();
    // Writes it (atomically) and notes the stamp, so it isn't read back as an outside change. On failure, a toast
    // ("Couldn't save <path>: ..."), or `noPlaceMessage` when there's no vault (or no campaign) to keep it in.
    bool write(const std::string& text, const std::string& noPlaceMessage);

    bool available() const { return !abs_.empty(); }
    const std::string& folder() const { return folder_; } // the world or campaign folder it was placed for
    const std::string& rel() const { return rel_; }       // vault-relative path ("" = no place)
    const std::string& abs() const { return abs_; }

private:
    std::string key_ = "\x01"; // what it was placed for (starts as never placed)
    std::string folder_, rel_, abs_;
    dnd::FileStamp stamp_;
    double checked_ = 0.0;
};

} // namespace MyApp

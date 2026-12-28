#pragma once

// The app's folder layout for a world: places nest (landmass, then towns with their buildings), the rest goes by type.
// It decides for the types whose rule in the world's settings says so; the others go where their notes are now
// (homeFolderFor in reorganize.h). What a note says beats where it is.

#include "core/vault.h"
#include "core/worlds.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace dnd {

inline constexpr const char* kNestedLayout = "*"; // the rule of a type that follows this layout

struct LayoutType {
    const char* id;     // "settlement"
    const char* plural; // "Settlements"
    const char* shown;  // its folder as the app shows it: "Places/<landmass>/Settlements"
    std::vector<const char*> tags;
};
const std::vector<LayoutType>& layoutTypes();
const LayoutType* layoutType(const std::string& id);
// Every type following the layout, as a new world has it.
std::map<std::string, std::string> nestedLayoutRules();
// The folders a new world starts with.
std::vector<std::string> nestedLayoutFolders();

class FolderLayout {
public:
    // `world`: its folder, "" = the vault's top. `rules`: WorldSettings::folders.
    FolderLayout(const VaultIndex& vault, WorldScope scope, const std::string& world,
                 std::map<std::string, std::string> rules);

    // The type a note is by its tags ("" = none). A shop is a shop, also when tagged as a building.
    static std::string typeOf(const VaultNote& note);
    bool decides(const std::string& type) const { return rules_.count(type) > 0; }

    struct Place {
        std::string folder, reason; // "Sagar/Places/Tegenmar/Settlements", "in Tegenmar"
    };
    // Where this note belongs; nothing when no rule decides about it.
    std::optional<Place> placeOf(const VaultNote& note);
    // Where a new note goes ("city-map" for a map of a town): `at` is the town, region or landmass it's made for
    // (nullptr = not known).
    std::optional<Place> placeForNew(const std::string& type, const std::string& title, const VaultNote* at = nullptr);

    // The landmass a note is on, "" when nothing says so.
    std::string landmassOf(const VaultNote& note) { return landmassOf(note, 0); }
    // The town a building, district, shop or person is in.
    const VaultNote* settlementOf(const VaultNote& note) { return settlementOf(note, 0); }

private:
    std::string landmassOf(const VaultNote& note, int depth);
    const VaultNote* settlementOf(const VaultNote& note, int depth);
    std::string landmassNamed(const std::string& text) const;
    const VaultNote* above(const VaultNote& note, const char* tag) const;
    std::string places(const std::string& landmass) const;
    std::string townFolder(const VaultNote& town);
    bool hasOwnFolder(const VaultNote& town, const std::string& folder);
    Place nested(const std::string& type, const std::string& title, const VaultNote* self, const VaultNote* town,
                 const std::string& landmass);

    const VaultIndex& vault_;
    WorldScope scope_;
    std::string base_; // "Sagar/" or ""
    std::map<std::string, std::string> rules_;
    std::map<std::string, std::string> landmasses_; // by note path
    std::set<std::string> folders_;                 // the vault's
    std::optional<std::set<std::string>> towns_;    // paths of the ones with something in them
};

} // namespace dnd

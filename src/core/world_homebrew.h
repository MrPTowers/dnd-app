#pragma once

// The world's own homebrew, made in the Homebrew workshop: one 5etools homebrew file at
// <World>/DnD Toolbox/Homebrew.json with a single source named after the world, so every
// campaign in the world sees it and it loads like any downloaded homebrew.

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace dnd {

// The content kinds the workshop edits: 5etools property and a label.
struct WorkshopKind {
    const char* prop;  // "monster"
    const char* label; // "Monsters"
};
const std::vector<WorkshopKind>& workshopKinds();
// Every 5etools property the workshop keeps (the kinds above plus the parts classes and species
// are made of: subclass, classFeature, subclassFeature, subrace).
const std::vector<std::string>& workshopProps();

// "Sagar/Campaigns/The Halting Problem" -> "Sagar"; "Campaigns/Test Run" -> "" (the vault).
// False when the path has no "Campaigns" folder (the caller detects the world another way).
bool worldFolderOfCampaign(const std::string& campaignFolder, std::string& world);
// "<world>/DnD Toolbox/Homebrew.json" (vault-relative; the world may be "").
std::string worldHomebrewPath(const std::string& worldFolder);

class WorldHomebrew {
public:
    // A new file for the world `name` ("Sagar": source "Sagar Homebrew", SAGAR).
    static WorldHomebrew fresh(const std::string& name);
    // Reads a file; on a parse error returns fresh(name) and sets `error`.
    static WorldHomebrew parse(const std::string& text, const std::string& name, std::string* error = nullptr);

    const std::string& sourceId() const { return id_; }
    std::string title() const;
    std::string abbreviation() const;
    // Changes the shown name and abbreviation; entries keep pointing at the same source id.
    void rename(const std::string& title, const std::string& abbreviation);

    // The entries of a property (an empty array when there are none).
    const nlohmann::json& entries(const std::string& prop) const;
    // Index of the entry named `name` (any case), or -1.
    int find(const std::string& prop, const std::string& name) const;
    // Adds or replaces (by name, or at `replace` when it's a valid index): the entry gets this
    // file's source. Returns its index.
    int put(const std::string& prop, nlohmann::json entry, int replace = -1);
    bool remove(const std::string& prop, int index);
    std::size_t size() const; // all entries

    // Merges the workshop kinds from another 5etools homebrew file, moved to this file's source
    // (replacing entries with the same name). Returns how many entries came in, -1 on bad JSON.
    int import(const std::string& text, std::string* error = nullptr);

    std::string dump() const; // pretty JSON
    // Sets dateLastModified (and dateAdded the first time).
    void touch(long long unixSeconds);

private:
    nlohmann::json doc_;
    std::string id_;
};

// The raw 5etools JSON of an entry, from the 5etools data folder or the homebrew texts (null when
// it isn't found). Reads files, so call it off the UI thread for big folders.
nlohmann::json findRawEntry(const std::string& dataDir, const std::vector<std::string>& homebrew,
                            const std::string& prop, const std::string& name, const std::string& source);

} // namespace dnd

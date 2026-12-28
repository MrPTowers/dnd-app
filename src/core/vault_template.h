#pragma once

// New vaults (#527): made from the built-in starter, from the structure of a vault, or from a saved template (a
// ".dndvault" file, a zip). A template has folders, note templates and settings, and none of a vault's notes.

#include "core/new_world.h"

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace dnd {

inline constexpr const char* kVaultTemplateExtension = ".dndvault";

enum class VaultPart {
    NoteTemplates,  // Templates/*.md
    Tags,           // Tags.md: the tags and their meanings
    Settings,       // Obsidian's look, hotkeys and basic settings
    PluginSettings, // each community plugin's data.json; can hold keys and tokens
    Calendar,       // months, weekdays and seasons
    Homebrew,       // the world's homebrew file
    Music           // the Music note and the Ambience Presets
};
inline constexpr int kVaultParts = 7;
const char* vaultPartLabel(VaultPart part);

struct TemplateFolder {
    std::string path; // in the vault, or in its world
    bool inWorld = false;
    bool ticked = true; // off for the ones that seem to be named after places
};
struct TemplateFile {
    VaultPart part = VaultPart::NoteTemplates;
    std::string path; // in the vault; Calendar, Homebrew and Music go in the world, under the app's own names
    std::string data;
};

struct VaultTemplate {
    std::string name;
    std::vector<TemplateFolder> folders;
    std::vector<TemplateFile> files;
    bool worldFolders = false; // it says which folders a world has (else the app's own are made)

    bool has(VaultPart part) const;
    std::set<VaultPart> parts() const;
    // Without the parts not in `keep` and the folders not ticked.
    VaultTemplate only(const std::set<VaultPart>& keep) const;
};

// The starter that ships with the app: every note template, Tags.md, no lore.
VaultTemplate starterTemplate();
// A vault's structure, with the folders, calendar, homebrew and music of `world` ("" = campaigns at the vault's top).
// Reads the whole vault: call it off the UI thread. Nullopt with `error` when it can't be read.
std::optional<VaultTemplate> templateFromVault(const std::string& vaultRoot, const std::string& world,
                                               std::string* error = nullptr);

bool saveVaultTemplate(const std::string& path, const VaultTemplate& t, std::string* error = nullptr);
// Files from others are read with care: only the paths and kinds of files a template can have come in.
std::optional<VaultTemplate> loadVaultTemplate(const std::string& path, std::string* error = nullptr);

// The vault that `folder` is, or is inside ("" = none).
std::string vaultAround(const std::string& folder);

struct NewVault {
    std::string folder; // becomes the vault; made when missing. Files already in it are never changed.
    VaultTemplate from;
    std::set<VaultPart> parts; // which of its parts come along
    NewWorld world;            // its first world; Calendar takes the place of its numbers when that part comes along
};
bool createVault(const NewVault& spec, std::string* error = nullptr);

} // namespace dnd

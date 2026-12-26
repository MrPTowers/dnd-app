#pragma once

// What a world keeps about itself, in "<world>/DnD Toolbox/World.json".

#include <map>
#include <string>

namespace dnd {

struct WorldSettings {
    bool noteIds = false; // its notes have permanent IDs, and new ones get theirs (note_ids.h)
    // Where each type of note goes (folder_layout.h): kNestedLayout, or a folder in the world. A type that isn't here
    // goes where most of its notes are.
    std::map<std::string, std::string> folders;
    std::string other; // the rest of the file, as JSON: a newer version's settings are kept
};

std::string worldSettingsPath(const std::string& world);
WorldSettings parseWorldSettings(const std::string& json);
std::string serializeWorldSettings(const WorldSettings& settings);
// A folder as the settings can have it: parts without "..", no slash at the ends. "" when it can't be one.
std::string cleanWorldFolder(const std::string& folder);

} // namespace dnd

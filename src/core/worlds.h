#pragma once

// The worlds of a vault (#528): a world is the folder a "Campaigns" folder is in ("Sagar" for "Sagar/Campaigns", "" for
// one at the vault's top). Notes in no world's folder (templates, rules) are shared by all of them.

#include <string>
#include <vector>

namespace dnd {

class VaultIndex;
struct VaultNote;

// The worlds of the "Campaigns" folders given ("Sagar/Campaigns"), sorted; a world inside another world counts as part
// of it.
std::vector<std::string> worldsOf(const std::vector<std::string>& campaignsFolders);

// Which of the vault's worlds is looked at. An empty one lets everything through.
struct WorldScope {
    std::string world;
    std::vector<std::string> worlds;

    bool several() const { return worlds.size() > 1; }
    // Whether a note or folder is in this world.
    bool inside(const std::string& path) const;
    // Whether it's in this world or in none: false only for another world's.
    bool has(const std::string& path) const;
};

// The world's calendar note: a note called "...Calendar" with a list of months, in the world's folder first and then
// outside every world; never another world's. Null when there is none.
const VaultNote* worldCalendarNote(const VaultIndex& vault, const WorldScope& scope);
// The world's timeline note, "Timeline" or "<World> Timeline": beside `calendarPath` first ("" = no calendar).
const VaultNote* worldTimelineNote(const VaultIndex& vault, const WorldScope& scope, const std::string& calendarPath);
// A note there is one of for each world ("Music"): this world's, else whichever a link to it opens.
const VaultNote* worldNoteCalled(const VaultIndex& vault, const WorldScope& scope, const std::string& title);

} // namespace dnd

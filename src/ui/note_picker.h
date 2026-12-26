#pragma once

// Picks the note something links to, or makes it (core/note_picker.h): used by the map maker, the route window, the
// World page and the Notes page.

#include "core/vault.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace MyApp {

struct NotePickerOptions {
    std::vector<std::string> types; // that fit, the likeliest first (dnd::layoutTypes)
    std::string name;               // of what it's for: a new note is called this
    // What a new note is in (its town, region, landmass); nullptr when that isn't known.
    std::function<const dnd::VaultNote*()> in = nullptr;
    const std::set<std::string>* placed = nullptr; // notes that are on the map already: listed later, and marked
    const char* none = "No linked note";
    bool make = true;     // with "New note..."
    bool missing = false; // a name no note has can be linked too
    float width = 0;      // 0 = all there is
};
// `link`: how the note is named, "" for none. `now`: the note that leads to. True when `link` changed.
bool NotePicker(const char* id, std::string& link, const dnd::VaultNote* now, const NotePickerOptions& options);

// "Building", "NPC".
std::string NoteTypeName(const std::string& type);

} // namespace MyApp

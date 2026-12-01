#pragma once

#include "core/fivetools.h"

#include <string>

namespace MyApp {

// 5etools data shared by every tool window (loot generator, spell import, ...).
struct FiveToolsStore {
    std::string dataDir; // as entered by the user; relative paths resolve under assets/
    bool attempted = false;
    dnd::FiveToolsData data;
    std::string status;
    int generation = 0; // bumped on every load so windows can refresh cached views

    bool hasLoot() const { return data.loot.has_value(); }
    bool hasItems() const { return data.items.has_value(); }
    bool hasSpells() const { return !data.spells.empty(); }

    // (Re)loads the data from dataDir and remembers the path in app.conf.
    void load();
    // Loads once, the first time any window needs the data.
    void ensureLoaded() {
        if (!attempted) load();
    }
};

FiveToolsStore& fiveTools();

} // namespace MyApp

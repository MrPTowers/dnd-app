#include "core/shortcuts.h"
#include "test_framework.h"

#include <algorithm>

TEST(shortcuts_chords) {
    const auto c = dnd::parseChord("Ctrl+Shift+W");
    CHECK(c.ctrl);
    CHECK(c.shift);
    CHECK(!c.alt);
    CHECK(c.key == "W");
    CHECK(dnd::chordText(c) == "Ctrl+Shift+W");
    CHECK(dnd::chordLabel(dnd::parseChord("ctrl+Comma")) == "Ctrl+,");
    CHECK(dnd::chordLabel(dnd::parseChord("Alt+LeftArrow")) == "Alt+Left");
    CHECK(!dnd::parseChord("none").bound());
    CHECK(dnd::chordText(dnd::parseChord("")) == "none");
    CHECK(dnd::parseChord("Space").key == "Space");
}

TEST(shortcuts_overrides) {
    auto o = dnd::parseShortcutOverrides("palette=Ctrl+P; history=none;bad");
    CHECK(o.size() == 2);
    CHECK(dnd::shortcutFor("palette", o) == dnd::parseChord("Ctrl+P"));
    CHECK(!dnd::shortcutFor("history", o).bound());
    CHECK(dnd::shortcutFor("sidebar", o) == dnd::parseChord("Ctrl+B")); // default
    CHECK(!dnd::shortcutFor("page10", o).bound());                      // Ctrl+0 is the zoom reset (#406)
    CHECK(dnd::shortcutFor("zoomReset", o) == dnd::parseChord("Ctrl+0"));
    CHECK(dnd::parseShortcutOverrides(dnd::serializeShortcutOverrides(o)) == o);
    CHECK(dnd::conflictingShortcuts({}).empty()); // defaults don't clash
    o["sidebar"] = "Ctrl+P";
    const auto clash = dnd::conflictingShortcuts(o);
    CHECK(std::find(clash.begin(), clash.end(), "sidebar") != clash.end());
    CHECK(std::find(clash.begin(), clash.end(), "palette") != clash.end());
    // Different pages may reuse a key: F in the route window vs a DC key is fine.
    CHECK(dnd::conflictingShortcuts({{"dc1", "F"}}).empty());
}

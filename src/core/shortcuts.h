#pragma once

// Keyboard shortcuts the user can rebind: the list of actions with their default keys, key
// chords written as text ("Ctrl+Shift+W", key names as Dear ImGui spells them), and the saved
// overrides ("palette=Ctrl+P;history=none").

#include <map>
#include <string>
#include <vector>

namespace dnd {

struct KeyChord {
    bool ctrl = false, shift = false, alt = false;
    std::string key; // Dear ImGui key name ("K", "Comma", "LeftArrow", "F1", "Space"); "" = unbound
    bool bound() const { return !key.empty(); }
    bool operator==(const KeyChord& o) const {
        return ctrl == o.ctrl && shift == o.shift && alt == o.alt && key == o.key;
    }
};

// "Ctrl+Shift+W" <-> chord. "none" or "" is unbound.
KeyChord parseChord(const std::string& text);
std::string chordText(const KeyChord& chord);
// For display: "Ctrl+," / "Alt+Left" / "Not set".
std::string chordLabel(const KeyChord& chord);

struct ShortcutAction {
    std::string id;       // "palette"
    std::string label;    // "Command palette"
    std::string group;    // "App", "Pages", "Encounter", ...
    std::string defaults; // "Ctrl+K"
};
const std::vector<ShortcutAction>& shortcutActions();

struct FixedKey {
    const char* keys;
    const char* action;
};
const std::vector<FixedKey>& fixedKeys(); // can't be changed
// All of them with their default keys, a line each: what docs/help/shortcuts.md shows where the app isn't there to
// draw the live table (the help site, GitHub).
std::string defaultShortcutText();

// Saved overrides: id -> chord text ("none" = unbound on purpose).
std::map<std::string, std::string> parseShortcutOverrides(const std::string& text);
std::string serializeShortcutOverrides(const std::map<std::string, std::string>& overrides);

// The chord for an action: the override when there is one, else the default.
KeyChord shortcutFor(const std::string& id, const std::map<std::string, std::string>& overrides);

// Actions sharing a chord with another action in the same group or with an App-wide one.
std::vector<std::string> conflictingShortcuts(const std::map<std::string, std::string>& overrides);

} // namespace dnd

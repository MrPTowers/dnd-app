#include "core/shortcuts.h"

#include "core/text.h"

#include <algorithm>

namespace dnd {

KeyChord parseChord(const std::string& text) {
    KeyChord c;
    const std::string t = trim(text);
    if (t.empty() || toLower(t) == "none") return c;
    std::string part;
    std::vector<std::string> parts;
    for (std::size_t i = 0; i < t.size(); ++i) {
        // A trailing "+" is the key itself ("Ctrl++" is not used; keys are named, e.g. "Equal").
        if (t[i] == '+' && !part.empty()) {
            parts.push_back(trim(part));
            part.clear();
        } else {
            part += t[i];
        }
    }
    parts.push_back(trim(part));
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
        const std::string m = toLower(parts[i]);
        if (m == "ctrl" || m == "control")
            c.ctrl = true;
        else if (m == "shift")
            c.shift = true;
        else if (m == "alt")
            c.alt = true;
    }
    c.key = parts.back();
    return c;
}

std::string chordText(const KeyChord& c) {
    if (!c.bound()) return "none";
    std::string out;
    if (c.ctrl) out += "Ctrl+";
    if (c.shift) out += "Shift+";
    if (c.alt) out += "Alt+";
    return out + c.key;
}

std::string chordLabel(const KeyChord& c) {
    if (!c.bound()) return "Not set";
    static const std::map<std::string, std::string> pretty = {
        {"Comma", ","},          {"Period", "."},     {"Slash", "/"},       {"Semicolon", ";"},
        {"Equal", "="},          {"Minus", "-"},      {"Apostrophe", "'"},  {"LeftBracket", "["},
        {"RightBracket", "]"},   {"Backslash", "\\"}, {"GraveAccent", "`"}, {"LeftArrow", "Left"},
        {"RightArrow", "Right"}, {"UpArrow", "Up"},   {"DownArrow", "Down"}};
    std::string out;
    if (c.ctrl) out += "Ctrl+";
    if (c.shift) out += "Shift+";
    if (c.alt) out += "Alt+";
    const auto it = pretty.find(c.key);
    return out + (it == pretty.end() ? c.key : it->second);
}

const std::vector<ShortcutAction>& shortcutActions() {
    static const std::vector<ShortcutAction> actions = [] {
        std::vector<ShortcutAction> a = {
            {"palette", "Command palette", "App", "Ctrl+K"},
            {"settings", "Settings", "App", "Ctrl+Comma"},
            {"back", "Back", "App", "Alt+LeftArrow"},
            {"forward", "Forward", "App", "Alt+RightArrow"},
            {"history", "Roll history", "App", "Ctrl+H"},
            {"sidebar", "Collapse / expand the sidebar", "App", "Ctrl+B"},
            {"workspace", "Toggle workspace mode", "App", "Ctrl+Shift+W"},
            {"fullscreen", "Fullscreen", "App", "F11"},
            {"help", "Help for this page", "App", "F1"},
            {"shortcuts", "List of shortcuts", "App", ""},
            {"zoomIn", "Zoom in", "App", "Ctrl+Equal"},
            {"zoomOut", "Zoom out", "App", "Ctrl+Minus"},
            {"zoomReset", "Zoom to 100%", "App", "Ctrl+0"},
        };
        for (int i = 1; i <= 10; ++i)
            a.push_back({"page" + std::to_string(i), "Sidebar page " + std::to_string(i), "Pages",
                         i < 10 ? "Ctrl+" + std::to_string(i) : ""}); // Ctrl+0 is the zoom reset (#406)
        a.push_back({"encounter.next", "Next turn", "Encounter", "Space"});
        a.push_back({"encounter.previous", "Previous turn", "Encounter", "Shift+Space"});
        static const char* const dcs[] = {"Easy", "Average", "Moderate", "Hard", "Very Hard", "Impossible"};
        for (int i = 0; i < 6; ++i)
            a.push_back(
                {"dc" + std::to_string(i + 1), std::string("Roll ") + dcs[i], "DC page", std::to_string(i + 1)});
        a.push_back({"notes.save", "Save the note being edited", "Notes", "Ctrl+S"});
        // Its own group: a window with its own Ctrl+Z (the route window) gets it while focused (#455).
        a.push_back({"undo", "Undo the last delete", "Deletes", "Ctrl+Z"});
        a.push_back({"route.undo", "Undo", "Route window", "Ctrl+Z"});
        a.push_back({"route.redo", "Redo", "Route window", "Ctrl+Y"});
        a.push_back({"route.fit", "Fit the route", "Route window", "F"});
        a.push_back({"route.zoomIn", "Zoom in", "Route window", "Equal"});
        a.push_back({"route.zoomOut", "Zoom out", "Route window", "Minus"});
        return a;
    }();
    return actions;
}

const std::vector<FixedKey>& fixedKeys() {
    static const std::vector<FixedKey> keys = {
        {"Esc", "Leave fullscreen"},
        {"Mouse side buttons", "Back / forward"},
        {"Arrows / WASD", "Route window: pan the map"},
        {"Enter", "Add the spell / combatant you typed"},
    };
    return keys;
}

std::string defaultShortcutText() {
    std::string out;
    const auto line = [&](std::string keys, const std::string& what) {
        keys.resize(std::max<std::size_t>(keys.size() + 2, 20), ' ');
        out += keys + what + '\n';
    };
    for (const ShortcutAction& a : shortcutActions()) {
        if (a.defaults.empty()) continue;
        if (a.group == "Pages") { // one line for all of them
            if (a.id == "page1") line("Ctrl+1 to Ctrl+9", "The first nine pages in the sidebar");
            continue;
        }
        line(chordLabel(parseChord(a.defaults)), (a.group == "App" ? "" : a.group + ": ") + a.label);
    }
    for (const FixedKey& k : fixedKeys()) line(k.keys, k.action);
    return out;
}

std::map<std::string, std::string> parseShortcutOverrides(const std::string& text) {
    std::map<std::string, std::string> out;
    std::string entry;
    auto flush = [&] {
        const auto eq = entry.find('=');
        if (eq != std::string::npos) {
            const std::string id = trim(entry.substr(0, eq)), chord = trim(entry.substr(eq + 1));
            if (!id.empty()) out[id] = chordText(parseChord(chord));
        }
        entry.clear();
    };
    for (const char c : text) {
        if (c == ';')
            flush();
        else
            entry += c;
    }
    flush();
    return out;
}

std::string serializeShortcutOverrides(const std::map<std::string, std::string>& overrides) {
    std::string out;
    for (const auto& [id, chord] : overrides) {
        if (!out.empty()) out += ';';
        out.append(id).append("=").append(chord);
    }
    return out;
}

KeyChord shortcutFor(const std::string& id, const std::map<std::string, std::string>& overrides) {
    const auto it = overrides.find(id);
    if (it != overrides.end()) return parseChord(it->second);
    for (const auto& a : shortcutActions())
        if (a.id == id) return parseChord(a.defaults);
    return {};
}

std::vector<std::string> conflictingShortcuts(const std::map<std::string, std::string>& overrides) {
    std::vector<std::string> out;
    const auto& actions = shortcutActions();
    for (std::size_t i = 0; i < actions.size(); ++i) {
        const KeyChord a = shortcutFor(actions[i].id, overrides);
        if (!a.bound()) continue;
        for (std::size_t j = 0; j < actions.size(); ++j) {
            if (i == j) continue;
            const bool sameScope = actions[i].group == actions[j].group || actions[i].group == "App" ||
                                   actions[j].group == "App" || actions[i].group == "Pages" ||
                                   actions[j].group == "Pages";
            if (sameScope && shortcutFor(actions[j].id, overrides) == a) {
                out.push_back(actions[i].id);
                break;
            }
        }
    }
    return out;
}

} // namespace dnd

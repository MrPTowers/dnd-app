#pragma once

// Session dashboard data: tonight's section of the campaign's "Session Prep" note (the last
// "# Session N" heading), the notes it links to, open to-dos ("- [ ] ...") as hooks, and the
// items the DM pinned from elsewhere in the app.

#include <string>
#include <vector>

namespace dnd {

struct PrepSection {
    std::string heading; // "Session 4"
    std::string body;    // text under the heading, up to the next same-level heading
};

// The last top-level section of the note (the "#" level, or "##" when the note has no "#").
PrepSection lastPrepSection(const std::string& markdown);

// Wiki link targets in the text, each once, in order (embeds skipped).
std::vector<std::string> prepLinks(const std::string& text);

// Unchecked to-do items ("- [ ] Ask about the bridge"), without the checkbox.
std::vector<std::string> openTodos(const std::string& text);

// Pins: "note:<vault path>" or "ref:<reference key>", stored in one property.
struct SessionPin {
    std::string kind;  // "note" | "ref"
    std::string value; // path or reference key
    bool operator==(const SessionPin& o) const { return kind == o.kind && value == o.value; }
};
std::vector<SessionPin> parsePins(const std::string& text);
std::string serializePins(const std::vector<SessionPin>& pins);

// "NPC", "Place" or "" from a note's folder and tags.
std::string noteCategory(const std::string& folder, const std::vector<std::string>& tags);

} // namespace dnd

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
inline constexpr const char* kSessionPinsKey = "session-pins"; // in Campaign.md
std::vector<SessionPin> parsePins(const std::string& text);
std::string serializePins(const std::vector<SessionPin>& pins);

// ---- Scenes ---------------------------------------------------------------------------------
// Tonight's section holds scenes as "## Scene: <title>" sections (one level below the section
// heading). Key lines set the scene's parts; everything else is kept as its notes:
//
//   ## Scene: The bridge
//   Status: done            (played)
//   Encounter: Bridge trolls (a saved encounter)
//   Music: Tense            (a music playlist or track)
//   Ambience: Stormy harbor (a local ambience preset, #476)
//   Loot: Hoard CR 5-10     (free text: what to roll or hand out)
//   The trolls want a toll. [[Alfonse Vesper]] watches from the bank.
struct Scene {
    std::string title;
    std::string encounter, music, ambience, loot;
    std::string notes; // the rest, as written ([[links]] are its NPCs, places and handouts)
    bool done = false;
    bool operator==(const Scene& o) const {
        return title == o.title && encounter == o.encounter && music == o.music && ambience == o.ambience &&
               loot == o.loot && notes == o.notes && done == o.done;
    }
};

// The scenes in the last (tonight's) section of a prep note.
std::vector<Scene> parseScenes(const std::string& noteText);
// The note with tonight's scenes replaced by `scenes` (in place of the first old scene, else at
// the end of tonight's section; a note without headings gets a "# Session 1" section first).
// Everything else in the note stays as written.
std::string withScenes(const std::string& noteText, const std::vector<Scene>& scenes);

// "NPC", "Place" or "" from a note's folder and tags.
std::string noteCategory(const std::string& folder, const std::vector<std::string>& tags);

} // namespace dnd

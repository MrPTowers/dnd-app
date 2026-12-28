#pragma once

// Player-safe handouts from vault notes: DM-only parts (Obsidian %% comments %%, inline or across
// lines) are removed, links become plain text and embeds are dropped.

#include <string>
#include <vector>

namespace dnd {

// The note's body for players: no frontmatter, no %% comments %%, no "## DM notes" section, [[Note|alias]] -> "alias",
// [[Note#Part]] -> "Note", no ![[embeds]], no leading "# <title>" line, at most one blank line in a row.
std::string playerSafeText(const std::string& markdown, const std::string& title = "");

// What players read under a picture: its file's name, but without the " (players)" of a city map's second picture,
// which would tell them there's another one (#263).
std::string pictureTitle(const std::string& path);

// True if the note has DM-only parts.
bool hasDmComments(const std::string& markdown);

// A note's "## <heading>" section (case-insensitive): its text up to the next heading of level 1 or 2,
// trimmed; "" when there is none. A character's private notes live in its PC note's "DM notes" section,
// which playerSafeText() leaves out.
inline constexpr const char* kDmNotesHeading = "DM notes";
std::string noteSection(const std::string& markdown, const std::string& heading);
// The note with that section's text replaced (added at the end when it isn't there; an empty `body`
// removes the section). The rest of the note is kept as it was.
std::string withNoteSection(const std::string& markdown, const std::string& heading, const std::string& body);

// ---- Revealed handouts (the players' library) ----------------------------------------------

// A note or image the DM revealed. Players browse the ones revealed to them on their page.
struct Handout {
    std::string id;                   // random, 10 letters and digits (also the image's address)
    std::string title;                // the note's title, or the image's file name
    std::string text;                 // player-safe markdown, a snapshot ("" for an image)
    std::string note;                 // the vault note it came from (relative path; "" = none)
    std::string image;                // an image file (absolute path; "" = none)
    std::vector<std::string> players; // the characters who see it; empty = everyone
    std::string revealed;             // "2026-12-04 21:40"
    long long shown = 0;              // bumped by Show now: the players' pages open it
};

std::string newHandoutId();
// Everyone, or `character` is one of its players (case-insensitive).
bool handoutVisibleTo(const Handout& h, const std::string& character);
// "Everyone" or "Icarus, Elm".
std::string handoutAudience(const Handout& h);
// The revealed note for `notePath`, if any.
Handout* findNoteHandout(std::vector<Handout>& list, const std::string& notePath);

// Stored as DnD Toolbox/Handouts.json: {"version":1,"handouts":[...]} (newest last).
std::string handoutsToJson(const std::vector<Handout>& list);
std::vector<Handout> handoutsFromJson(const std::string& json);

// For the player page: the ones `character` sees (everyone's only when it's ""), newest first:
// [{"id","title","text","image":true|false,"revealed","shown"}]. `images`: the app serves images
// (on the network; the cloud pages don't).
std::string handoutsPageJson(const std::vector<Handout>& list, const std::string& character, bool images = true);

// Adds "key":value (value already JSON) to a JSON object's text: {"a":1} -> {"a":1,"key":value}.
std::string withJsonField(const std::string& object, const std::string& key, const std::string& value);

} // namespace dnd

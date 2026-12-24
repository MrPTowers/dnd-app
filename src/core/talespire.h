#pragma once

// TaleSpire integration: dice links (talespire://dice/...) that put physical dice in the TaleSpire
// tray, so remote players see the roll.

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct TaleSpireRoll {
    std::string url;  // talespire://dice/Goblin%202%20Scimitar:1d20+4
    std::string dice; // what TaleSpire rolls ("2d20" for an advantage roll)
    std::string note; // "" or how to read it ("advantage: keep the highest")
};

// A dice link for `formula` named `name` ("" = unnamed). TaleSpire takes sums of dice and numbers
// (2d6+1d4+3); a single 2d20kh1 / 2d20kl1 is sent as 2d20 with a note. Anything else (keep/drop,
// exploding, rerolls, success counting, Fudge or percentile dice, brackets, * and /) returns
// nullopt, and the caller rolls in the app instead.
std::optional<TaleSpireRoll> taleSpireRoll(const std::string& name, const std::string& formula);

// ---- Encounter minis ---------------------------------------------------------------------------

// The monster -> TaleSpire creature table, kept in a vault note ("TaleSpire Minis"):
//   | Monster | TaleSpire mini |
//   | --- | --- |
//   | Hobgoblin Captain | Hobgoblin (red) |
// Keys are lower-case monster names.
std::map<std::string, std::string> parseMinisTable(const std::string& markdown);
std::string minisNoteText();
// Adds (or replaces) a row for `monster`, keeping the rest of the note.
std::string setMiniRow(const std::string& markdown, const std::string& monster, const std::string& mini);
// The monster name to look up for a combatant: the bestiary name ("Goblin|MM" -> "Goblin"), else
// its name without a trailing number ("Goblin 2" -> "Goblin").
std::string miniLookupName(const std::string& name, const std::string& monsterKey);

// ---- Slab library ------------------------------------------------------------------------------

// A TaleSpire build kept as a vault note (one note per slab):
//   ---
//   tags: [slab, dnd-toolbox/slab, tavern, interior]
//   image: "[[Assets/Tavern.png]]"
//   ---
//   # The Rusty Anchor
//   ![[Assets/Tavern.png]]
//   A two-floor harbour tavern.
//   ```talespire-slab
//   H4sIAAAAAAAACzv...
//   ```
struct Slab {
    std::string name;
    std::vector<std::string> tags; // the note's tags, minus slab / dnd-toolbox/slab
    std::string image;             // vault path of a preview image ("" = none)
    std::string description;
    std::string code; // the slab text TaleSpire pastes (the first part's)
    // A generated map's slab (#511): the parts of one too big for a single paste, with where each goes, then the
    // furniture TaleSpire has nothing like and the secret doors (built as wall).
    struct Part {
        std::string where; // "starts 24 squares right of part 1"
        std::string code;
    };
    std::vector<Part> parts; // empty when it's one paste
    std::vector<std::string> skipped, secrets;
    std::string source; // the battle map it's built from, "<campaign folder>/<map>" ("" = none)
};
std::string slabNoteText(const Slab& slab);
// The note of a generated map's slab with this slab's codes, left-out list and secret doors: everything else in it
// stays as written.
std::string updateSlabNote(const std::string& markdown, const Slab& slab);
// The same note once its battle map has a new name: where it's from, and the name and description the app gave it.
std::string renameSlabNoteMap(const std::string& markdown, const std::string& source, const std::string& from,
                              const std::string& to);
// nullopt when the note has no talespire-slab block. `title` names it when there's no heading.
std::optional<Slab> parseSlabNote(const std::string& markdown, const std::string& title);
// Every word of `query` appears in the name, a tag or the description (case-insensitive).
bool slabMatches(const Slab& slab, const std::string& query);

} // namespace dnd

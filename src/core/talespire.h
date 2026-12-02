#pragma once

// TaleSpire integration: dice links (talespire://dice/...) that put physical dice in the TaleSpire
// tray, so remote players see the roll.

#include <optional>
#include <string>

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

} // namespace dnd

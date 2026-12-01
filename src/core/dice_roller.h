#pragma once

// Full dice expressions, compatible with the Obsidian Dice Roller plugin's syntax:
//
//   2d6+3   d20   d%   4dF   (1d8+2)*2   10/2
//   4d6kh3  2d20kl1  4d6dl1  5d10dh2          keep / drop highest or lowest (k = kh)
//   1d6!  1d10!>8  1d6!!                       explode (again on max / on condition), compound
//   2d6r1  1d20r<3  2d6ro1                     reroll matching dice (r: until it misses, ro: once)
//   4d6u                                       unique: reroll duplicates
//   6d6>4  5d10>=8  3d6<3  4d6=6               success counting: number of dice matching
//
// Rolling returns a total plus a per-die breakdown; distribution() gives exact
// probabilities where that's tractable and a simulation otherwise.

#include "core/rng.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct DieRoll {
    int value = 0;
    int sides = 0;          // 0 for Fudge dice
    bool kept = true;       // false: dropped by keep/drop
    bool exploded = false;  // this die triggered an explosion
    bool discarded = false; // replaced by a reroll (shown for transparency)
    bool success = false;   // matched the success condition
    bool natMax = false;    // rolled the die's maximum (natural 20 on a d20)
    bool natMin = false;    // rolled 1 (or -1 on a Fudge die)
};

struct DiceTermRoll {
    std::string notation; // "4d6kh3"
    std::vector<DieRoll> dice;
    int value = 0; // sum of kept dice, or number of successes
    bool countsSuccesses = false;
};

struct DiceRollResult {
    std::string expression;
    int total = 0;
    std::vector<DiceTermRoll> terms;
    std::string breakdown; // "4d6kh3 [6, 5, 4, (2)] + 3 = 18"
    bool critical = false; // a single d20 that rolled 20 (kept)
    bool fumble = false;   // a single d20 that rolled 1 (kept)
};

struct DiceDistribution {
    std::map<int, double> probabilities; // value -> probability
    int min = 0, max = 0;
    double mean = 0.0;
    bool exact = true; // false: estimated by simulation
};

class DiceExpression {
public:
    // Parses `text`; on failure returns nullopt and sets `error`.
    static std::optional<DiceExpression> parse(const std::string& text, std::string* error = nullptr);

    DiceRollResult roll(Rng& rng) const;
    DiceDistribution distribution(int simulations = 200000) const;
    const std::string& text() const { return text_; }

    struct Node; // parse tree (defined in the .cpp)

private:
    std::string text_;
    std::shared_ptr<const Node> root_;
};

// Turns the first d20 term into an advantage (2d20kh1) or disadvantage (2d20kl1) roll.
// mode: +1 advantage, -1 disadvantage, 0 unchanged.
std::string applyAdvantage(const std::string& expression, int mode);

// ---- Table rolls --------------------------------------------------------------------------------

struct TableRoll {
    std::string result; // the chosen row / list item (markdown)
    int roll = 0;       // die result used (or the row number)
    std::string die;    // "d8" if the table has a die column, else "row"
    int options = 0;    // rows / items available
};

// Rolls on the first markdown table (or, if there is none, the first list) in `markdown`,
// limited to the section under `heading` if given. A table whose first header is a die
// ("d8", "1d100") with ranges in the first column ("1-4", "5", "6-8") is rolled by range;
// otherwise a random row is picked.
std::optional<TableRoll> rollOnTable(const std::string& markdown, const std::string& heading, Rng& rng);

} // namespace dnd

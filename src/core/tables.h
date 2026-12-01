#pragma once

// Random tables: from vault notes (markdown tables / lists), 5etools' rollable tables and
// tables made in the app. Rows can be ranges on a die ("01-04"), weighted ("3x", a Weight
// column), contain dice ("2d4 goblins" -> "5 goblins") and roll on other tables
// ("[[Forest Weather]]").

#include "core/rng.h"

#include <functional>
#include <string>
#include <vector>

namespace dnd {

struct TableRow {
    int min = 1, max = 1; // range on the table's die
    std::string text;     // result (markdown / 5etools tags kept)
};

struct RandomTable {
    std::string name;   // "Forest Encounters" or "Note > Heading"
    std::string origin; // "vault", "5etools", "app"
    std::string source; // vault note path, or 5etools book ("XGE")
    int die = 0;        // sides (e.g. 100); the last row's max
    std::vector<TableRow> rows;

    std::string key() const { return origin + ":" + source + ":" + name; }
};

// Every table in a markdown note: each markdown table (or, failing that, each list) under its
// heading. A first column that looks like a die ("d8", "1d100") with numbers/ranges is used as
// is; a "Weight" column or "3x " prefixes weight rows; otherwise every row counts once.
// Tables are named "<title>" or "<title> > <heading>".
std::vector<RandomTable> parseMarkdownTables(const std::string& markdown, const std::string& title,
                                             const std::string& notePath);

// 5etools generated/gendata-tables.json (all rollable tables of the books).
std::vector<RandomTable> parse5etoolsTables(const std::string& jsonText);
// Rollable tables embedded in 5etools entries, e.g. items.json ("Trinket" -> its Trinkets
// table, Bag of Tricks, Deck of Many Things). `arrayKey` is "item", "monster", ...
std::vector<RandomTable> parse5etoolsEmbeddedTables(const std::string& jsonText, const std::string& arrayKey);

struct TableRollResult {
    std::string table;
    int roll = 0;
    std::string text;                    // the row, with inline dice rolled
    std::vector<TableRollResult> nested; // rolls on tables named in the row
};

// Finds a table by name for nested rolls ("[[Name]]" or "{@table Name}"); nullptr if unknown.
using TableResolver = std::function<const RandomTable*(const std::string& name)>;

// Rolls on a table. Inline dice in the result ("2d4 goblins", "{@dice 1d6}") are rolled and
// shown as "5 goblins (2d4)"; nested tables are rolled up to `maxDepth` deep.
TableRollResult rollTable(const RandomTable& table, Rng& rng, const TableResolver& resolve = nullptr, int maxDepth = 3);

// The result as markdown lines (nested results indented).
std::vector<std::string> tableResultLines(const TableRollResult& result);

// A note for a table made in the app: "| dN | Result |" with ranges from the row weights.
std::string tableNoteText(const std::string& name, const std::vector<std::pair<int, std::string>>& weightedRows);

} // namespace dnd

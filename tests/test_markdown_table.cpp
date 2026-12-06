#include "test_framework.h"

#include "core/markdown_table.h"

using Cells = std::vector<std::string>;

TEST(markdown_table_rows) {
    CHECK(dnd::tableRowCells("| a | b |") == Cells({"a", "b"}));
    CHECK(dnd::tableRowCells("  | a | b  ") == Cells({"a", "b"}));
    CHECK(dnd::tableRowCells("| a | |") == Cells({"a", ""}));
    CHECK(dnd::tableRowCells("| [[Goblin\\|Gob]] | 7 |") == Cells({"[[Goblin|Gob]]", "7"}));
    // A leading pipe is required unless asked otherwise.
    CHECK(dnd::tableRowCells("a | b").empty());
    CHECK(dnd::tableRowCells("a | b", false) == Cells({"a", "b"}));
    CHECK(dnd::tableRowCells("|").empty());
    CHECK(dnd::tableRowCells("|", false) == Cells({""}));
    CHECK(dnd::tableRowCells("||", false) == Cells({""}));
    CHECK(dnd::tableRowCells("not a table").empty());

    CHECK(dnd::isTableSeparator({"---", ":--:", "--:"}));
    CHECK(!dnd::isTableSeparator({"---", ""}));
    CHECK(!dnd::isTableSeparator({"d8", "---"}));
    CHECK(!dnd::isTableSeparator({}));

    CHECK(dnd::escapeTableCell("a|b\nc") == "a\\|b c");
}

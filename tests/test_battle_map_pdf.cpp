#include "test_framework.h"

#include "core/battle_map_pdf.h"
#include "core/pdf.h"

#include <string>

namespace {
int count(const std::string& text, const std::string& what) {
    int n = 0;
    for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n;
    return n;
}
} // namespace

TEST(battle_map_pdf_labels_and_layout) {
    CHECK(dnd::mapPageLabel(0, 0) == "A1" && dnd::mapPageLabel(1, 2) == "B3" && dnd::mapPageLabel(26, 0) == "AA1");
    dnd::BattleMap map;
    map.cell = 100; // a 20 x 15 square map
    // Letter with half-inch margins: 7 x 10 whole squares a page.
    auto l = dnd::mapPrintLayout(2000, 1500, map, {});
    CHECK(l.tileCols == 7 && l.tileRows == 10 && l.mapWidth == 20 && l.mapHeight == 15);
    CHECK(l.cols == 3 && l.rows == 2 && l.pages() == 6 && l.startX == 0 && l.startY == 0);
    // A4 also holds 7 x 10 (8.27 x 11.69 in). A one-inch margin leaves 6 across.
    dnd::MapPrintOptions a4;
    a4.a4 = true;
    l = dnd::mapPrintLayout(2000, 1500, map, a4);
    CHECK(l.tileCols == 7 && l.tileRows == 10 && l.cols == 3 && l.rows == 2);
    dnd::MapPrintOptions wide;
    wide.margin = 1;
    CHECK(dnd::mapPrintLayout(2000, 1500, map, wide).tileCols == 6);
    // A grid offset: pages start on the grid line before the picture's edge.
    map.offsetX = 25;
    l = dnd::mapPrintLayout(2000, 1500, map, {});
    CHECK(l.startX == -0.75 && l.cols == 3);
    CHECK(dnd::mapPrintLayout(0, 10, map, {}).pages() == 0);
}

TEST(battle_map_pdf_document) {
    dnd::BattleMap map;
    map.name = "Ruins";
    map.cell = 2; // a 4 x 3 square map from an 8 x 6 picture
    const std::string rgba(8 * 6 * 4, '\x80');
    const std::string pdf = dnd::battleMapPdf(map, 8, 6, rgba, {});
    CHECK(pdf.compare(0, 8, "%PDF-1.4") == 0 && pdf.find("%%EOF") != std::string::npos);
    CHECK(pdf.find("/Count 2") != std::string::npos); // the assembly sheet and one page
    CHECK(count(pdf, "/Subtype /Image") == 1);        // the picture is stored once
    CHECK(count(pdf, "/Im0 Do") == 2);                // and drawn on both pages
    CHECK(pdf.find("(A1)") != std::string::npos && pdf.find("(Ruins)") != std::string::npos);
    CHECK(pdf.find("/MediaBox [0 0 612.00 792.00]") != std::string::npos);
    dnd::MapPrintOptions a4;
    a4.a4 = true;
    a4.cropMarks = false;
    CHECK(dnd::battleMapPdf(map, 8, 6, rgba, a4).find("/MediaBox [0 0 595.28 841.89]") != std::string::npos);
    CHECK(dnd::battleMapPdf(map, 8, 6, "short", {}).empty());
    // A generated map's rooms (#510): the numbers on the map and the key on a page of its own, each by choice.
    dnd::MapPrintOptions rooms;
    rooms.rooms = {{1.5, 1.5, "7", "Crypt", "Bones everywhere."}};
    const std::string plain = dnd::battleMapPdf(map, 8, 6, rgba, rooms);
    CHECK(plain.find("(7)") == std::string::npos && plain.find("/Count 2") != std::string::npos);
    rooms.roomNumbers = rooms.roomKey = true;
    const std::string both = dnd::battleMapPdf(map, 8, 6, rgba, rooms);
    CHECK(both.find("/Count 3") != std::string::npos && both.find("(7)") != std::string::npos);
    CHECK(both.find("(7. Crypt)") != std::string::npos && both.find("(Bones everywhere.)") != std::string::npos);
    // Pictures in a plain document: wrong sizes are refused.
    dnd::PdfDocument doc;
    CHECK(doc.addImage(2, 1, std::string(6, '\0')) == 0 && doc.addImage(2, 2, std::string(6, '\0')) == -1);
}

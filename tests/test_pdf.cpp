#include "test_framework.h"

#include "core/character_pdf.h"
#include "core/pdf.h"

TEST(pdf_text_widths_and_wrap) {
    CHECK(dnd::PdfDocument::textWidth("ii", 10) < dnd::PdfDocument::textWidth("MM", 10));
    const auto lines = dnd::PdfDocument::wrap("one two three four five six seven", 10, 60);
    CHECK(lines.size() > 1);
    for (const auto& l : lines) CHECK(dnd::PdfDocument::textWidth(l, 10) <= 60);
    CHECK(dnd::toWinAnsi("caf\xc3\xa9 \xe2\x80\x94 \xe2\x80\x9cok\xe2\x80\x9d") == "caf\xe9 \x97 \x93ok\x94");
}

TEST(pdf_document_structure) {
    dnd::PdfDocument pdf;
    pdf.text(36, 50, "Hello (world)", 12, true);
    pdf.newPage();
    pdf.box(36, 36, 100, 50);
    const std::string b = pdf.bytes();
    CHECK(b.rfind("%PDF-1.4", 0) == 0 && b.find("%%EOF") != std::string::npos);
    CHECK(b.find("/Count 2") != std::string::npos && b.find("(Hello \\(world\\)) Tj") != std::string::npos);
    // The cross-reference offsets point at their objects.
    const auto xref = b.find("xref\n");
    const auto first = b.find("0000000000 65535 f \n", xref) + 20;
    const std::size_t offset = std::stoul(b.substr(first, 10));
    CHECK(b.compare(offset, 7, "1 0 obj") == 0);
}

TEST(pdf_character_sheet) {
    dnd::Character c;
    c.name = "Icarus";
    c.classes = {{"Wizard", "", 3, 6, 0}};
    c.attacks = {{"Dagger", "+4", "1d4+2 piercing", "20/60 ft.", "Finesse", ""}};
    c.spells = {{"Fire Bolt", 0, false, false, "Wizard", "", 0, 0, false, "", 0, "", ""}};
    c.features = {{"Arcane Recovery", "Wizard 1", std::string(3000, 'x') + " long text"}};
    c.notes = "Likes **owls**.";
    c.dmNotes = "SECRET-DM-NOTE";
    c.details.bonds = "My owl, Hoot.";
    for (int i = 0; i < 80; ++i) c.items.push_back({});
    const std::string b = dnd::characterSheetPdf(c);
    CHECK(b.rfind("%PDF", 0) == 0 && b.find("(Icarus) Tj") != std::string::npos);
    CHECK(b.find("SECRET-DM-NOTE") == std::string::npos);
    CHECK(b.find("(Bonds) Tj") != std::string::npos && b.find("(My owl, Hoot.) Tj") != std::string::npos);
    CHECK(b.find("/Count 1 ") == std::string::npos); // long content flows onto more pages
}

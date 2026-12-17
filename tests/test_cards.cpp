#include "test_framework.h"

#include "core/cards.h"

#include <string>

namespace {

std::size_t count(const std::string& haystack, const std::string& needle) {
    std::size_t n = 0;
    for (auto at = haystack.find(needle); at != std::string::npos; at = haystack.find(needle, at + 1)) ++n;
    return n;
}

} // namespace

TEST(cards_paragraphs_from_entries) {
    const auto nodes = dnd::parseEntryNodes(R"j([
        "A bright streak flashes to {@spell a point}.",
        {"type":"entries","name":"At Higher Levels","entries":["The damage increases by {@dice 1d6}."]},
        {"type":"list","items":["first",{"type":"item","name":"Named","entry":"second"}]},
        {"type":"table","colLabels":["d4","Effect"],"rows":[["1","Fire"],["2","Ice"]]}])j");
    const auto p = dnd::cardParagraphs(nodes);
    CHECK(!p.empty() && p[0].text == "A bright streak flashes to a point." && p[0].heading.empty());
    CHECK(p.size() > 1 && p[1].heading == "At Higher Levels." && p[1].text == "The damage increases by 1d6.");
    CHECK(p.size() > 3 && p[2].bullet && p[2].text == "first" && p[3].bullet && p[3].heading == "Named." &&
          p[3].text == "second");
    bool row = false;
    for (const auto& x : p) row = row || x.text == "1 - Fire";
    CHECK(row);

    const auto md =
        dnd::cardParagraphs("Plain **bold** text\ncontinues.\n\n- one\n- two\n\n| a | b |\n|---|---|\n| 1 | 2 |");
    CHECK(md.size() == 5 && md[0].text == "Plain bold text continues." && md[1].bullet && md[3].text == "a - b" &&
          md[4].text == "1 - 2");
}

TEST(cards_from_reference_and_sheet) {
    dnd::ReferenceData data;
    dnd::addReferenceDocument(data, R"({"spell":[{"name":"Fireball","source":"PHB","page":241,"level":3,"school":"V",
        "time":[{"number":1,"unit":"action"}],"range":{"type":"point","distance":{"type":"feet","amount":150}},
        "components":{"v":true,"s":true},"duration":[{"type":"instant"}],"entries":["Boom."],
        "classes":{"fromClassList":[{"name":"Wizard"}]}}],
      "item":[{"name":"Longsword","source":"PHB","type":"M","rarity":"none","weight":3,"value":1500,"dmg1":"1d8",
        "property":["V"],"entries":["A sword."]}]})");
    const auto* fireball = data.find(dnd::RefKind::Spell, "Fireball");
    CHECK(fireball != nullptr);
    if (!fireball) return;
    const auto ref = dnd::cardFromReference(*fireball);
    const auto swordCard = dnd::cardFromReference(*data.find(dnd::RefKind::Item, "Longsword"));
    CHECK(!swordCard.facts.empty() && swordCard.facts.back().first == "Properties" &&
          swordCard.facts.back().second == "Versatile");
    CHECK(ref.title == "Fireball" && !ref.subtitle.empty() && ref.footer == "PHB p. 241" && !ref.facts.empty());

    dnd::Character c;
    c.name = "Icarus";
    dnd::CharacterSpell spell{"Fireball", 3, true, false, "Wizard", "Big one.", 0, 0, false, "", 0, "", ""};
    const auto sc = dnd::cardFromCharacterSpell(c, spell, fireball);
    bool classes = false;
    for (const auto& f : sc.facts) classes = classes || f.first == "Classes";
    CHECK(!classes && sc.footer.find("Icarus") == 0 && sc.footer.find("Wizard") != std::string::npos);
    CHECK(!sc.body.empty() && sc.body.back().heading == "Notes." && sc.body.back().text == "Big one.");
    const auto unknown =
        dnd::cardFromCharacterSpell(c, {"Homebrew Zap", 0, false, false, "", "", 0, 0, false, "", 0, "", ""}, nullptr);
    CHECK(unknown.subtitle == "Cantrip" && unknown.body.empty());

    dnd::CharacterItem sword{"Longsword", 2,  0, true,  false, "",    0, false, std::nullopt, "", "", "", "", "",
                             "",          "", 0, false, "",    false, 0, 0,     "",           ""};
    const auto ic = dnd::cardFromCharacterItem(c, sword, data.find(dnd::RefKind::Item, "Longsword"));
    CHECK(ic.title == "Longsword (2)" && ic.footer.find("equipped") != std::string::npos);
    bool weight = false, cost = false;
    for (const auto& f : ic.facts) {
        weight = weight || (f.first == "Weight" && f.second == "3 lb.");
        cost = cost || (f.first == "Cost" && f.second == "15 gp");
    }
    CHECK(weight && cost && !ic.body.empty() && ic.body[0].text == "A sword.");
}

TEST(cards_pdf_pages_and_continuation) {
    dnd::PrintCard small{"Light", "Evocation cantrip", {{"Range", "Touch"}}, {{"", "It glows.", false}}, "PHB"};
    CHECK(dnd::printedCardCount(small) == 1);
    dnd::PrintCard big = small;
    big.title = "Wish";
    std::string longText;
    for (int i = 0; i < 400; ++i) longText += "word ";
    big.body = {{"", longText, false}, {"", longText, false}};
    const int parts = dnd::printedCardCount(big);
    CHECK(parts >= 3);
    // 10 small cards + the big one: two pages; the continuation cards say so.
    std::vector<dnd::PrintCard> cards(8, small);
    cards.push_back(big);
    cards.push_back(small);
    const std::string pdf = dnd::cardsPdf(cards);
    CHECK(pdf.rfind("%PDF-1.4", 0) == 0);
    CHECK(pdf.find("/Count 2") != std::string::npos);
    CHECK(count(pdf, "(Wish \\(cont.\\)) Tj") == static_cast<std::size_t>(parts - 1));
    CHECK(pdf.find("1/" + std::to_string(parts)) != std::string::npos);
    // Nothing at all still makes a valid (empty) document.
    CHECK(dnd::cardsPdf({}).find("/Count 1") != std::string::npos);
}

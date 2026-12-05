#include "test_framework.h"

#include "core/bestiary.h"
#include "core/books.h"
#include "core/data_update.h"

TEST(books_index) {
    const auto books = dnd::parseBookIndex(R"json({"book": [
        {"name": "Player's Handbook (2024)", "id": "XPHB", "source": "XPHB", "group": "core",
         "published": "2024-09-17", "author": "Wizards RPG Team",
         "contents": [{"name": "Welcome to Adventure", "ordinal": {"type": "chapter", "identifier": 1},
                       "headers": ["Using This Book", {"header": "Dice", "depth": 1}]},
                      {"name": "Rules Glossary", "headers": []}]},
        {"name": "Guildmasters' Guide to Ravnica", "id": "GGR", "group": "setting", "published": "2018-11-20"},
        {"name": "Xanathar's Guide to Everything", "id": "XGE", "group": "supplement", "published": "2017-11-21"},
        {"id": "nameless"}
    ]})json",
                                           false);
    CHECK(books.size() == 3);
    if (books.size() != 3) return;
    CHECK(books[0].filePath() == "book/book-xphb.json" && books[0].groupLabel() == "Core rules");
    CHECK(books[0].year() == 2024 && books[1].source == "GGR"); // source falls back to the id
    CHECK(books[0].contents.size() == 2 && books[0].contents[0].ordinal == "Chapter 1");
    CHECK(books[0].contents[0].headers.size() == 2 && books[0].contents[0].headers[1].depth == 1);
    CHECK(dnd::chapterTitle(books[0].contents[0]) == "Chapter 1: Welcome to Adventure");
    CHECK(dnd::chapterTitle(books[0].contents[1]) == "Rules Glossary");

    auto adventures = dnd::parseBookIndex(R"json({"adventure": [
        {"name": "Lost Mine of Phandelver", "id": "LMoP", "group": "supplement", "published": "2014-07-15",
         "storyline": "Starter Set", "level": {"start": 1, "end": 5},
         "contents": [{"name": "Goblin Arrows", "ordinal": {"type": "part", "identifier": 1}, "headers": ["Goblin Ambush"]}]}
    ]})json",
                                          true);
    CHECK(adventures.size() == 1 && adventures[0].adventure && adventures[0].levelEnd == 5);
    CHECK(adventures[0].filePath() == "adventure/adventure-lmop.json" && adventures[0].groupLabel() == "Adventures");

    // Core rules, then supplements, then settings, then adventures.
    auto all = books;
    all.insert(all.end(), adventures.begin(), adventures.end());
    const auto sorted = dnd::sortBooks(all);
    CHECK(sorted[0].id == "XPHB" && sorted[1].id == "XGE" && sorted[2].id == "GGR" && sorted[3].id == "LMoP");

    const auto hits = dnd::searchBookIndex(sorted, "goblin");
    CHECK(hits.size() == 2 && hits[0].book == 3 && hits[0].chapter == 0 && hits[0].header.empty() &&
          hits[1].header == "Goblin Ambush");
    CHECK(dnd::searchBookIndex(sorted, "xge").size() == 1); // the code finds the book
    CHECK(dnd::parseBookIndex("not json", false).empty());
}

TEST(books_text_blocks_and_search) {
    const auto book = dnd::parseBook(R"json({"bookData": [{"id": "XPHB", "source": "XPHB", "data": [
        {"type": "section", "name": "Chapter 1: Playing the Game", "entries": [
            "Intro with {@condition Prone}.",
            {"type": "entries", "name": "Dice", "entries": [
                "Roll a d20.",
                {"type": "entries", "name": "Advantage", "entries": ["With advantage, roll twice."]}]},
            {"type": "insetReadaloud", "entries": ["You enter a dark cave."]},
            {"type": "statblock", "tag": "spell", "name": "Fireball", "source": "XPHB"}
        ]},
        {"type": "section", "name": "Rules Glossary", "entries": [{"type": "table", "colLabels": ["Term"],
            "rows": [["Advantage"]]}]}
    ]}]})json");
    CHECK(book.id == "XPHB" && book.chapters.size() == 2);
    if (book.chapters.size() != 2) return;
    const auto blocks = dnd::chapterBlocks(book.chapters[0]);
    // Intro, "Dice" heading, its paragraph, "Advantage" heading, its paragraph, the read-aloud box, the stat block.
    CHECK(blocks.size() == 7);
    if (blocks.size() != 7) return;
    CHECK(!blocks[0].header && blocks[1].header && blocks[1].depth == 0 && blocks[3].header && blocks[3].depth == 1);
    CHECK(blocks[4].depth == 2 && dnd::blockPlainText(blocks[0]) == "Intro with Prone.");
    CHECK(blocks[5].node->kind == dnd::EntryNode::Kind::Inset &&
          blocks[5].node->meta.find("readaloud") != std::string::npos);
    CHECK(blocks[6].node->text == "{@spell Fireball|XPHB}" &&
          blocks[6].node->meta.find("statblock") != std::string::npos);
    CHECK(dnd::findHeaderBlock(blocks, "advantage") == 3 && dnd::findHeaderBlock(blocks, "Nope") == -1);

    const auto hits = dnd::searchBook(book, "advantage");
    CHECK(hits.size() == 3); // the heading, its paragraph and the glossary table
    if (hits.size() == 3) {
        CHECK(hits[0].chapter == 0 && hits[0].block == 3 && hits[0].section.empty());
        CHECK(hits[1].chapter == 0 && hits[1].block == 4 && hits[1].section == "Advantage");
        CHECK(hits[2].chapter == 1 && hits[2].snippet == "Term Advantage");
    }
    CHECK(dnd::searchBook(book, "  ").empty());

    // Adventures use "adventureData".
    const auto adventure = dnd::parseBook(R"json({"adventureData": [{"id": "LMoP", "data": [
        {"type": "section", "name": "Introduction", "entries": ["Hello."]}]}]})json");
    CHECK(adventure.id == "LMoP" && adventure.chapters.size() == 1);
    CHECK(dnd::parseBook("{}").chapters.empty());
}

TEST(books_links) {
    dnd::BookPlace place;
    CHECK(dnd::parseBookLink("book:PHB|2|Choosing a Race", place) && place.id == "PHB" && place.chapter == 2 &&
          place.header == "Choosing a Race");
    CHECK(dnd::parseBookLink("adventure:LMoP", place) && place.id == "LMoP" && place.chapter == 0 &&
          place.header.empty());
    CHECK(!dnd::parseBookLink("spell:Fireball|XPHB", place) && !dnd::parseBookLink("book:", place));

    // {@book} tags become links to the reader; the shown text stays.
    const auto segments = dnd::monsterTextSegments("See {@book chapter 2|PHB|2|Races} for more.");
    CHECK(segments.size() == 3 && segments[1].text == "chapter 2" && segments[1].link == "book:PHB|2|Races");
    CHECK(dnd::monsterPlainText("{@adventure the mine|LMoP|3}") == "the mine");

    // The data update keeps downloaded books fresh but doesn't fetch the rest.
    CHECK(dnd::isWantedDataFile("books.json") && dnd::isWantedDataFile("adventures.json"));
    CHECK(dnd::isOnDemandDataFile("book/book-phb.json") && dnd::isOnDemandDataFile("adventure/adventure-lmop.json"));
    CHECK(!dnd::isOnDemandDataFile("books.json") && !dnd::isOnDemandDataFile("book/README.md"));
}

#pragma once

// The Reference's book reader: the 5etools rulebooks (books.json, book/book-*.json) and adventures
// (adventures.json, adventure/adventure-*.json). The indexes list every book with its chapters and
// headers; a book's text is downloaded the first time it is opened.

#include "core/reference.h"

#include <string>
#include <vector>

namespace dnd {

struct BookHeader {
    std::string name;
    int depth = 0; // 0 = a section of the chapter, 1 = inside one, ...
};

struct BookChapter {
    std::string name;    // "Playing the Game"
    std::string ordinal; // "Chapter 1", "Part 2", "Appendix A" or ""
    std::vector<BookHeader> headers;
};

struct BookInfo {
    std::string id; // "XPHB", "LMoP"
    std::string name;
    std::string source;
    std::string group;     // 5etools group: "core", "supplement", "setting", "screen"... (books only)
    std::string published; // "2024-09-17"
    std::string author;
    bool adventure = false;
    std::string storyline; // adventures: "Starter Set", "Tyranny of Dragons"...
    int levelStart = 0, levelEnd = 0;
    std::vector<BookChapter> contents;

    // The text file under the data folder: "book/book-xphb.json", "adventure/adventure-lmop.json".
    std::string filePath() const;
    // "Core rules", "Supplements", "Settings", ... ("Adventures" for every adventure).
    std::string groupLabel() const;
    int year() const; // from `published`, 0 if unknown
};

// books.json ({"book": [...]}) or adventures.json ({"adventure": [...]}).
std::vector<BookInfo> parseBookIndex(const std::string& json, bool adventures);
// Both indexes in reading order: core rules first, then supplements, settings, other books and
// adventures, each by publication date.
std::vector<BookInfo> sortBooks(std::vector<BookInfo> books);
// The order of the group labels in that list.
int bookGroupOrder(const std::string& label);
// "Chapter 1: Playing the Game", or just the name.
std::string chapterTitle(const BookChapter& chapter);

// A downloaded book: one Section node per chapter.
struct Book {
    std::string id;
    std::vector<EntryNode> chapters;
};
// A book file ({"bookData": [{"data": [...]}]} or {"adventureData": ...}); empty chapters if unreadable.
Book parseBook(const std::string& json);

// A chapter cut into the blocks the reader draws one at a time (so only the visible ones are drawn):
// a heading for each named section, and every other node whole.
struct BookBlock {
    const EntryNode* node = nullptr;
    int depth = 0;       // heading level: 0 = the chapter's own sections
    bool header = false; // only the section's name (its children are the next blocks)
};
std::vector<BookBlock> chapterBlocks(const EntryNode& chapter);
// The block of the heading called `header` (case-insensitive), or -1.
int findHeaderBlock(const std::vector<BookBlock>& blocks, const std::string& header);
// A block's text without tags (a heading's name, a table's cells...), for search.
std::string blockPlainText(const BookBlock& block);

// A search hit inside a book.
struct BookHit {
    int chapter = 0;
    int block = 0;       // in chapterBlocks(chapter)
    std::string section; // the heading above it ("" at the start of a chapter)
    std::string snippet; // the words around the match
};
// Blocks whose text contains `query` (case-insensitive), at most `limit`.
std::vector<BookHit> searchBook(const Book& book, const std::string& query, std::size_t limit = 200);

// Books and their chapter or header names matching `query`, for the book list's search (works
// without the text: the indexes have every header).
struct BookIndexHit {
    std::size_t book = 0;
    int chapter = -1;   // -1: the book's own name matched
    std::string header; // "" = the chapter itself
};
std::vector<BookIndexHit> searchBookIndex(const std::vector<BookInfo>& books, const std::string& query,
                                          std::size_t limit = 300);

// A place in a book, from a {@book text|PHB|2|Header} link ("book:PHB|2|Header"; "adventure:..." too).
struct BookPlace {
    std::string id;
    int chapter = 0;
    std::string header;
};
bool parseBookLink(const std::string& link, BookPlace& out);

} // namespace dnd

#include "core/books.h"
#include "core/json_util.h"

#include "core/bestiary.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>

namespace dnd {

// The order of the group labels in that list.
static int bookGroupOrder(const std::string& label);

using nlohmann::json;

namespace {

bool startsWithIgnoreCase(const std::string& text, const std::string& prefix) {
    return text.size() >= prefix.size() && equalsIgnoreCase(text.substr(0, prefix.size()), prefix);
}

std::string ordinalText(const json& c) {
    const auto it = c.find("ordinal");
    if (it == c.end() || !it->is_object()) return "";
    std::string type = jsonString(*it, "type");
    if (type.empty()) return "";
    type[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(type[0])));
    const auto id = it->find("identifier");
    std::string ident;
    if (id != it->end()) ident = id->is_string() ? id->get<std::string>() : id->is_number() ? id->dump() : "";
    return ident.empty() ? type : type + " " + ident;
}

void collectText(const EntryNode& n, std::string& out) {
    auto add = [&out](const std::string& s) {
        if (s.empty()) return;
        if (!out.empty()) out += ' ';
        out += monsterPlainText(s);
    };
    add(n.name);
    add(n.caption);
    add(n.text);
    for (const auto& c : n.columns) add(c);
    for (const auto& r : n.rows)
        for (const auto& c : r) add(c);
    for (const auto& c : n.children) collectText(c, out);
}

void addBlocks(const std::vector<EntryNode>& nodes, int depth, std::vector<BookBlock>& out) {
    for (const auto& n : nodes) {
        if (n.kind == EntryNode::Kind::Section && !n.collapsible && !n.name.empty()) {
            out.push_back({&n, depth, true});
            addBlocks(n.children, depth + 1, out);
        } else {
            out.push_back({&n, depth, false});
        }
    }
}

std::string snippetAround(const std::string& text, std::size_t at, std::size_t length) {
    constexpr std::size_t kBefore = 50, kAfter = 90;
    std::size_t start = at > kBefore ? at - kBefore : 0;
    std::size_t end = std::min(text.size(), at + length + kAfter);
    if (start > 0) {
        const auto space = text.find(' ', start);
        if (space != std::string::npos && space < at) start = space + 1;
    }
    if (end < text.size()) {
        const auto space = text.rfind(' ', end);
        if (space != std::string::npos && space > at + length) end = space;
    }
    // Don't cut a UTF-8 character in half.
    while (start > 0 && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80) --start;
    while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) ++end;
    return (start > 0 ? "..." : "") + text.substr(start, end - start) + (end < text.size() ? "..." : "");
}

} // namespace

std::string BookInfo::filePath() const {
    return std::string(adventure ? "adventure/adventure-" : "book/book-") + toLower(id) + ".json";
}

std::string BookInfo::groupLabel() const {
    if (adventure) return "Adventures";
    if (group == "core") return "Core rules";
    if (group == "supplement" || group == "supplement-alt") return "Supplements";
    if (group == "setting" || group == "setting-alt") return "Settings";
    if (group == "screen") return "DM screens";
    return "Other books";
}

int BookInfo::year() const { return published.size() >= 4 ? std::atoi(published.substr(0, 4).c_str()) : 0; }

int bookGroupOrder(const std::string& label) {
    static const std::vector<std::string> order = {"Core rules", "Supplements", "Settings",
                                                   "DM screens", "Other books", "Adventures"};
    const auto it = std::find(order.begin(), order.end(), label);
    return static_cast<int>(it - order.begin());
}

std::vector<BookInfo> parseBookIndex(const std::string& text, bool adventures) {
    std::vector<BookInfo> out;
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return out;
    const auto list = j.find(adventures ? "adventure" : "book");
    if (list == j.end() || !list->is_array()) return out;
    for (const auto& b : *list) {
        if (!b.is_object()) continue;
        BookInfo info;
        info.id = jsonString(b, "id");
        info.name = jsonString(b, "name");
        if (info.id.empty() || info.name.empty()) continue;
        info.source = jsonString(b, "source");
        if (info.source.empty()) info.source = info.id;
        info.group = jsonString(b, "group");
        info.published = jsonString(b, "published");
        info.author = jsonString(b, "author");
        info.adventure = adventures;
        info.storyline = jsonString(b, "storyline");
        if (const auto level = b.find("level"); level != b.end() && level->is_object()) {
            info.levelStart = level->value("start", 0);
            info.levelEnd = level->value("end", 0);
        }
        for (const auto& c : b.value("contents", json::array())) {
            if (!c.is_object()) continue;
            BookChapter chapter;
            chapter.name = jsonString(c, "name");
            chapter.ordinal = ordinalText(c);
            for (const auto& h : c.value("headers", json::array())) {
                if (h.is_string())
                    chapter.headers.push_back({h.get<std::string>(), 0});
                else if (h.is_object() && !jsonString(h, "header").empty())
                    chapter.headers.push_back({jsonString(h, "header"), h.value("depth", 0)});
            }
            info.contents.push_back(std::move(chapter));
        }
        out.push_back(std::move(info));
    }
    return out;
}

std::vector<BookInfo> sortBooks(std::vector<BookInfo> books) {
    std::stable_sort(books.begin(), books.end(), [](const BookInfo& a, const BookInfo& b) {
        const int ga = bookGroupOrder(a.groupLabel()), gb = bookGroupOrder(b.groupLabel());
        if (ga != gb) return ga < gb;
        return a.published < b.published;
    });
    return books;
}

std::string chapterTitle(const BookChapter& chapter) {
    if (chapter.ordinal.empty()) return chapter.name;
    // 5etools sometimes repeats the ordinal in the name.
    if (startsWithIgnoreCase(chapter.name, chapter.ordinal)) return chapter.name;
    return chapter.ordinal + ": " + chapter.name;
}

Book parseBook(const std::string& text) {
    Book book;
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return book;
    for (const char* key : {"bookData", "adventureData", "data"}) {
        const auto it = j.find(key);
        if (it == j.end()) continue;
        const json* data = &*it;
        if (data->is_array() && !data->empty() && data->front().is_object() && data->front().contains("data")) {
            book.id = jsonString(data->front(), "id");
            data = &data->front()["data"];
        }
        if (!data->is_array()) continue;
        for (const auto& chapter : *data) {
            auto nodes = parseEntryNodes(chapter.dump());
            if (nodes.size() == 1 && nodes[0].kind == EntryNode::Kind::Section) {
                book.chapters.push_back(std::move(nodes[0]));
            } else { // an unnamed chapter: wrap its nodes
                EntryNode wrap;
                wrap.kind = EntryNode::Kind::Section;
                wrap.name = jsonString(chapter, "name");
                wrap.children = std::move(nodes);
                book.chapters.push_back(std::move(wrap));
            }
        }
        break;
    }
    return book;
}

std::vector<BookBlock> chapterBlocks(const EntryNode& chapter) {
    std::vector<BookBlock> out;
    addBlocks(chapter.children, 0, out);
    return out;
}

int findHeaderBlock(const std::vector<BookBlock>& blocks, const std::string& header) {
    const std::string wanted = trim(header);
    if (wanted.empty()) return -1;
    for (std::size_t i = 0; i < blocks.size(); ++i)
        if (blocks[i].header && equalsIgnoreCase(trim(monsterPlainText(blocks[i].node->name)), wanted))
            return static_cast<int>(i);
    // Index headers sometimes differ a little ("1. Choose a Race" vs "1. Choose a Species"): try a prefix.
    for (std::size_t i = 0; i < blocks.size(); ++i)
        if (blocks[i].header && startsWithIgnoreCase(monsterPlainText(blocks[i].node->name), wanted))
            return static_cast<int>(i);
    return -1;
}

std::string blockPlainText(const BookBlock& block) {
    if (!block.node) return "";
    if (block.header) return monsterPlainText(block.node->name);
    std::string out;
    collectText(*block.node, out);
    return out;
}

std::vector<BookHit> searchBook(const Book& book, const std::string& rawQuery, std::size_t limit) {
    std::vector<BookHit> out;
    const std::string query = toLower(trim(rawQuery));
    if (query.empty()) return out;
    for (std::size_t c = 0; c < book.chapters.size() && out.size() < limit; ++c) {
        const auto blocks = chapterBlocks(book.chapters[c]);
        std::string section;
        for (std::size_t b = 0; b < blocks.size() && out.size() < limit; ++b) {
            const std::string text = blockPlainText(blocks[b]);
            if (blocks[b].header) section = text;
            const auto at = toLower(text).find(query);
            if (at == std::string::npos) continue;
            out.push_back({static_cast<int>(c), static_cast<int>(b), blocks[b].header ? "" : section,
                           snippetAround(text, at, query.size())});
        }
    }
    return out;
}

std::vector<BookIndexHit> searchBookIndex(const std::vector<BookInfo>& books, const std::string& rawQuery,
                                          std::size_t limit) {
    std::vector<BookIndexHit> out;
    const std::string query = trim(rawQuery);
    if (query.empty()) return out;
    for (std::size_t i = 0; i < books.size() && out.size() < limit; ++i) {
        const auto& b = books[i];
        if (containsIgnoreCase(b.name, query) || equalsIgnoreCase(b.id, query)) out.push_back({i, -1, ""});
        for (std::size_t c = 0; c < b.contents.size() && out.size() < limit; ++c) {
            const auto& ch = b.contents[c];
            if (containsIgnoreCase(ch.name, query)) out.push_back({i, static_cast<int>(c), ""});
            for (const auto& h : ch.headers)
                if (out.size() < limit && containsIgnoreCase(h.name, query))
                    out.push_back({i, static_cast<int>(c), h.name});
        }
    }
    return out;
}

bool parseBookLink(const std::string& link, BookPlace& out) {
    std::string rest;
    if (link.rfind("book:", 0) == 0)
        rest = link.substr(5);
    else if (link.rfind("adventure:", 0) == 0)
        rest = link.substr(10);
    else
        return false;
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (true) {
        const auto bar = rest.find('|', start);
        parts.push_back(trim(rest.substr(start, bar == std::string::npos ? std::string::npos : bar - start)));
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    if (parts.empty() || parts[0].empty()) return false;
    out = BookPlace{};
    out.id = parts[0];
    if (parts.size() > 1) out.chapter = std::max(0, std::atoi(parts[1].c_str()));
    if (parts.size() > 2) out.header = parts[2];
    return true;
}

} // namespace dnd

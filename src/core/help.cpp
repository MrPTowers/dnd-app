#include "core/help.h"

#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <sstream>

namespace dnd {

namespace {

bool isFence(const std::string& line) { return trim(line).rfind("```", 0) == 0; }

bool isListItem(const std::string& t) {
    if (t.rfind("- ", 0) == 0 || t.rfind("* ", 0) == 0) return true;
    const std::size_t digits = t.find_first_not_of("0123456789");
    return digits != std::string::npos && digits > 0 && t.compare(digits, 2, ". ") == 0;
}

int sectionRank(const std::string& section) {
    static const char* const kSections[] = {"Start here", "Play", "World", "Tools", "Players", "The app"};
    const auto* at = std::find(std::begin(kSections), std::end(kSections), section);
    return static_cast<int>(at - std::begin(kSections));
}

// Markdown as plain words, for searching and showing a match.
std::string plainText(const std::string& markdown) {
    std::string out;
    for (std::size_t i = 0; i < markdown.size(); ++i) {
        const char c = markdown[i];
        if (c == '*' || c == '`' || c == '|') continue;
        if (c == '!' && i + 1 < markdown.size() && markdown[i + 1] == '[') { // a picture
            const std::size_t end = markdown.find(')', i);
            if (end == std::string::npos) break;
            i = end;
            continue;
        }
        if (c == '[') continue;
        if (c == ']') { // a link's address
            if (i + 1 < markdown.size() && markdown[i + 1] == '(')
                if (const std::size_t end = markdown.find(')', i); end != std::string::npos) i = end;
            continue;
        }
        const char next = c == '\n' ? ' ' : c;
        if (next != ' ' || (!out.empty() && out.back() != ' ')) out += next;
    }
    return out;
}

} // namespace

std::string helpAnchor(const std::string& heading) {
    std::string out;
    for (const char c : toLower(heading)) {
        if (c == ' ')
            out += '-';
        else if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || (c & 0x80))
            out += c;
    }
    return out;
}

std::string joinHelpLines(const std::string& markdown) {
    std::string out, line;
    bool code = false, open = false; // `open`: the last line can go on
    std::istringstream in(markdown);
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (isFence(line)) code = !code;
        const bool own = code || isFence(line) || t.empty() || t[0] == '#' || t[0] == '|' || t[0] == '>' ||
                         t.rfind("![", 0) == 0 || isListItem(t);
        if (open && !own)
            out += ' ' + t;
        else {
            if (!out.empty()) out += '\n';
            out += line;
        }
        open = !code && !isFence(line) && !t.empty() && t[0] != '#' && t[0] != '|' && t.rfind("![", 0) != 0;
    }
    return out;
}

HelpPage parseHelpPage(const std::string& id, const std::string& file) {
    HelpPage page;
    page.id = id;
    std::string body = file;
    body.erase(std::remove(body.begin(), body.end(), '\r'), body.end()); // a checkout on Windows
    if (body.rfind("---\n", 0) == 0) {
        const std::size_t end = body.find("\n---\n", 3);
        std::istringstream head(body.substr(4, end == std::string::npos ? std::string::npos : end - 3));
        body = end == std::string::npos ? "" : body.substr(end + 5);
        std::string line;
        while (std::getline(head, line)) {
            const std::size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            const std::string key = trim(line.substr(0, colon)), value = trim(line.substr(colon + 1));
            if (key == "title") page.title = value;
            if (key == "section") page.section = value;
            if (key == "order") page.order = std::atoi(value.c_str());
            if (key == "pages") {
                std::istringstream list(value);
                std::string one;
                while (std::getline(list, one, ',')) page.covers.push_back(trim(one));
            }
        }
    }
    page.text = joinHelpLines(body);
    page.headings.push_back({0, page.title, "", ""});
    std::istringstream in(page.text);
    std::string line;
    bool code = false;
    while (std::getline(in, line)) {
        if (isFence(line)) code = !code;
        const std::size_t level = line.find_first_not_of('#');
        if (!code && level != std::string::npos && level > 0 && line[level] == ' ') {
            const std::string text = trim(line.substr(level));
            page.headings.push_back({static_cast<int>(level), text, helpAnchor(text), ""});
        } else
            page.headings.back().body += line + '\n';
    }
    return page;
}

const std::vector<HelpPage>& helpPages() {
    static const std::vector<HelpPage> pages = [] {
        std::vector<HelpPage> out;
        for (const HelpFile* f = kHelpFiles; f->name; ++f) {
            const std::string name = f->name;
            if (name.size() > 3 && name.compare(name.size() - 3, 3, ".md") == 0)
                out.push_back(parseHelpPage(name.substr(0, name.size() - 3),
                                            std::string(reinterpret_cast<const char*>(f->data), f->size)));
        }
        std::stable_sort(out.begin(), out.end(), [](const HelpPage& a, const HelpPage& b) {
            const int x = sectionRank(a.section), y = sectionRank(b.section);
            return x != y ? x < y : a.order < b.order;
        });
        return out;
    }();
    return pages;
}

const HelpPage* findHelp(const std::string& id) {
    for (const HelpPage& p : helpPages())
        if (p.id == id) return &p;
    return nullptr;
}

std::string helpFor(const std::string& appPage) {
    for (const HelpPage& p : helpPages())
        for (const std::string& c : p.covers) {
            const std::size_t hash = c.find('#');
            if (c.substr(0, hash) == appPage) return p.id + (hash == std::string::npos ? "" : c.substr(hash));
        }
    return "";
}

const HelpFile* helpPicture(const std::string& name) {
    for (const HelpFile* f = kHelpFiles; f->name; ++f)
        if (name == f->name) return f;
    return nullptr;
}

std::vector<HelpHit> searchHelp(const std::string& query, std::size_t limit) {
    std::vector<std::string> words;
    std::istringstream in(toLower(query));
    for (std::string w; in >> w;) words.push_back(w);
    if (words.empty()) return {};
    const auto all = [&](const std::string& text) {
        const std::string low = toLower(text);
        return std::all_of(words.begin(), words.end(),
                           [&](const std::string& w) { return low.find(w) != std::string::npos; });
    };
    std::vector<HelpHit> titles, texts;
    for (const HelpPage& p : helpPages())
        for (const HelpHeading& h : p.headings) {
            const bool top = h.level == 0;
            HelpHit hit{p.id + (top ? "" : "#" + h.anchor), top ? p.title : p.title + ": " + h.text, ""};
            if (all(top ? p.title : h.text)) {
                titles.push_back(std::move(hit));
                continue;
            }
            const std::string body = plainText(h.body);
            if (!all(h.text + ' ' + body)) continue;
            std::size_t at = toLower(body).find(words[0]);
            if (at == std::string::npos) at = 0;
            std::size_t from = at > 30 ? body.find(' ', at - 30) : 0;
            if (from == std::string::npos || from > at) from = at;
            hit.text = trim(body.substr(from, 110));
            if (from + 110 < body.size()) // up to a whole word
                hit.text = hit.text.substr(0, hit.text.rfind(' ')) + "...";
            texts.push_back(std::move(hit));
        }
    titles.insert(titles.end(), texts.begin(), texts.end());
    if (titles.size() > limit) titles.resize(limit);
    return titles;
}

} // namespace dnd

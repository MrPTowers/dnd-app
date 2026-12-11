#include "core/cards.h"

#include "core/bestiary.h"
#include "core/effect_table.h"
#include "core/pdf.h"
#include "core/text.h"

#include <algorithm>
#include <cstdio>
#include <regex>

namespace dnd {

namespace {

// Card geometry, in points: 2.5 x 3.5 in, three by three, centered on the Letter page.
constexpr double kCardW = 180, kCardH = 252;
constexpr double kLeft = (PdfDocument::kWidth - 3 * kCardW) / 2, kTop = (PdfDocument::kHeight - 3 * kCardH) / 2;
constexpr double kPad = 9, kInner = kCardW - 2 * kPad;
constexpr double kTitleSize = 9.5, kTitleLine = 11.5;
constexpr double kSubSize = 6.5, kSubLine = 8;
constexpr double kTextSize = 6.5, kTextLine = 7.9, kParaGap = 2.2;
constexpr double kFooterSize = 5.5;
constexpr double kBodyBottom = kCardH - 16; // below it: the footer

std::string plainLine(const std::string& text) { return trim(monsterPlainText(text)); }

// Drops the last UTF-8 character.
void popGlyph(std::string& s) {
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
}

// A paragraph; a bold lead-in ("{@b Named.} text", as 5etools writes named list items) becomes its heading.
CardParagraph paragraph(const std::string& raw, bool bullet) {
    CardParagraph p{"", "", bullet};
    std::string text = trim(raw);
    if (text.rfind("{@b ", 0) == 0 || text.rfind("{@bold ", 0) == 0) {
        const auto end = text.find('}');
        if (end != std::string::npos) {
            p.heading = plainLine(text.substr(text.find(' ') + 1, end - text.find(' ') - 1));
            if (!p.heading.empty() && p.heading.back() != '.' && p.heading.back() != ':') p.heading += ".";
            text = text.substr(end + 1);
        }
    }
    p.text = plainLine(text);
    return p;
}

void addNodes(const std::vector<EntryNode>& nodes, std::vector<CardParagraph>& out, const std::string& heading) {
    std::string pending = heading; // a section's name goes before its first paragraph
    const auto add = [&](CardParagraph p) {
        if (!pending.empty()) {
            if (p.heading.empty())
                p.heading = pending;
            else
                out.push_back({pending, "", false});
            pending.clear();
        }
        if (!p.heading.empty() || !p.text.empty()) out.push_back(std::move(p));
    };
    for (const auto& n : nodes) {
        switch (n.kind) {
        case EntryNode::Kind::Paragraph: add(paragraph(n.text, false)); break;
        case EntryNode::Kind::Section:
        case EntryNode::Kind::Inset: {
            std::string name = plainLine(n.name);
            if (!name.empty() && name.back() != '.' && name.back() != ':') name += ".";
            if (!pending.empty()) add({"", "", false});
            addNodes(n.children, out, name);
            break;
        }
        case EntryNode::Kind::Quote: addNodes(n.children, out, ""); break;
        case EntryNode::Kind::List:
            for (const auto& c : n.children) {
                if (c.kind == EntryNode::Kind::Paragraph) {
                    add(paragraph(c.text, true));
                } else {
                    std::vector<CardParagraph> inner;
                    addNodes(c.children, inner, "");
                    std::string name = plainLine(c.name);
                    std::string text;
                    for (const auto& p : inner)
                        text += (text.empty() ? "" : " ") + p.heading + (p.heading.empty() ? "" : " ") + p.text;
                    if (!name.empty() && name.back() != '.') name += ".";
                    add({name, trim(text), true});
                }
            }
            break;
        case EntryNode::Kind::Table: {
            if (!n.caption.empty()) add({plainLine(n.caption), "", false});
            std::string header;
            for (const auto& col : n.columns) header += (header.empty() ? "" : " - ") + plainLine(col);
            if (!header.empty()) add({header, "", false});
            for (const auto& row : n.rows) {
                std::string line;
                for (const auto& cell : row) line += (line.empty() ? "" : " - ") + plainLine(cell);
                add({"", line, false});
            }
            break;
        }
        }
    }
    if (!pending.empty()) out.push_back({pending, "", false});
}

const std::string* factOf(const RefEntry& e, const std::string& key) {
    for (const auto& [k, v] : e.facts)
        if (k == key) return &v;
    return nullptr;
}

std::string weightText(double w) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.4g lb.", w);
    return buf;
}

std::string sourceFooter(const RefEntry& e) { return e.source + (e.page ? " p. " + std::to_string(e.page) : ""); }

// ---- Layout -------------------------------------------------------------------------------------------

struct Run {
    std::string text;
    double x = 0;
    bool bold = false;
};
struct Line {
    std::vector<Run> runs;
    double height = kTextLine; // its share of the card's height (a paragraph gap is an empty line)
};

// Words (bold or not) flowed into lines no wider than `width`; a word wider than a line is broken.
struct Flow {
    double width, size, lineHeight;
    std::vector<Line> lines;
    double x = 0;
    bool fresh = true; // nothing on the current line yet

    void newLine(double indent = 0) {
        lines.push_back({{}, lineHeight});
        x = indent;
        fresh = true;
    }
    void word(std::string w, bool bold, double indent) {
        if (lines.empty()) newLine(indent);
        const double space = PdfDocument::textWidth(" ", size, bold);
        double ww = PdfDocument::textWidth(w, size, bold);
        if (!fresh && x + space + ww > width) newLine(indent);
        while (ww > width - x && w.size() > 1) { // one very long word: break it at a character
            std::size_t cut = w.size() - 1;
            while (cut > 1 && ((static_cast<unsigned char>(w[cut]) & 0xC0) == 0x80 ||
                               PdfDocument::textWidth(w.substr(0, cut), size, bold) > width - x))
                --cut;
            lines.back().runs.push_back({w.substr(0, cut), x, bold});
            w = w.substr(cut);
            ww = PdfDocument::textWidth(w, size, bold);
            newLine(indent);
        }
        if (!fresh) x += space;
        lines.back().runs.push_back({w, x, bold});
        x += ww;
        fresh = false;
    }
    void text(const std::string& t, bool bold, double indent = 0) {
        std::size_t i = 0;
        while (i < t.size()) {
            while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\t')) ++i;
            const std::size_t j = t.find_first_of(" \n\t", i);
            const std::string w = t.substr(i, j == std::string::npos ? std::string::npos : j - i);
            if (!w.empty()) word(w, bold, indent);
            i = j == std::string::npos ? t.size() : j;
        }
    }
};

// Text cut to at most `maxLines` lines, the last one ending in "..." when it was cut.
std::vector<std::string> clampLines(const std::string& text, double size, bool bold, std::size_t maxLines) {
    std::vector<std::string> lines = PdfDocument::wrap(text, size, kInner, bold);
    if (lines.size() <= maxLines) return lines;
    lines.resize(maxLines);
    std::string& last = lines.back();
    while (!last.empty() && PdfDocument::textWidth(last + "...", size, bold) > kInner) popGlyph(last);
    last = trim(last) + "...";
    return lines;
}

struct Layout {
    std::vector<std::string> title, subtitle; // first card's header
    std::vector<std::string> contTitle;       // a continuation card's header
    std::vector<Line> facts, body;
};

Layout layOut(const PrintCard& card) {
    Layout l;
    l.title = clampLines(card.title.empty() ? "Untitled" : card.title, kTitleSize, true, 2);
    l.contTitle = clampLines((card.title.empty() ? "Untitled" : card.title) + " (cont.)", kTitleSize, true, 2);
    if (!card.subtitle.empty()) l.subtitle = clampLines(card.subtitle, kSubSize, false, 2);
    Flow facts{kInner, kTextSize, kTextLine, {}};
    for (const auto& [k, v] : card.facts) {
        facts.newLine();
        facts.text(k + ":", true);
        facts.text(v, false);
    }
    l.facts = std::move(facts.lines);
    Flow body{kInner, kTextSize, kTextLine, {}};
    const double bulletIndent = PdfDocument::textWidth("\xe2\x80\xa2 ", kTextSize);
    for (std::size_t i = 0; i < card.body.size(); ++i) {
        const CardParagraph& p = card.body[i];
        if (i > 0) body.lines.push_back({{}, kParaGap});
        body.newLine();
        double indent = 0;
        if (p.bullet) {
            body.word("\xe2\x80\xa2", false, 0);
            indent = bulletIndent;
            body.x = indent;
            body.fresh = true;
        }
        if (!p.heading.empty()) body.text(p.heading, true, indent);
        body.text(p.text, false, indent);
    }
    l.body = std::move(body.lines);
    return l;
}

double headerHeight(const std::vector<std::string>& title, const std::vector<std::string>& subtitle) {
    return kPad + title.size() * kTitleLine + subtitle.size() * kSubLine + 5;
}

double linesHeight(const std::vector<Line>& lines) {
    double h = 0;
    for (const auto& l : lines) h += l.height;
    return h;
}

// The body lines on each printed card: [first, last) ranges.
std::vector<std::pair<std::size_t, std::size_t>> paginate(const Layout& l) {
    std::vector<std::pair<std::size_t, std::size_t>> cards;
    double room = kBodyBottom - headerHeight(l.title, l.subtitle) - (l.facts.empty() ? 0 : linesHeight(l.facts) + 5);
    std::size_t start = 0, i = 0;
    double used = 0;
    while (i < l.body.size()) {
        if (used + l.body[i].height > room && i > start) {
            cards.emplace_back(start, i);
            start = i;
            while (start < l.body.size() && l.body[start].runs.empty()) ++start; // no gap at the top
            i = start;
            used = 0;
            room = kBodyBottom - headerHeight(l.contTitle, {});
            continue;
        }
        used += l.body[i].height;
        ++i;
    }
    if (start < l.body.size() || cards.empty()) cards.emplace_back(start, l.body.size());
    return cards;
}

void drawLines(PdfDocument& pdf, const std::vector<Line>& lines, std::size_t from, std::size_t to, double x,
               double& y) {
    for (std::size_t i = from; i < to; ++i) {
        if (!lines[i].runs.empty()) {
            const double baseline = y + kTextSize;
            for (const auto& r : lines[i].runs) pdf.text(x + r.x, baseline, r.text, kTextSize, r.bold, 0.1);
        }
        y += lines[i].height;
    }
}

} // namespace

std::vector<CardParagraph> cardParagraphs(const std::vector<EntryNode>& nodes) {
    std::vector<CardParagraph> out;
    addNodes(nodes, out, "");
    return out;
}

std::vector<CardParagraph> cardParagraphs(const std::string& markdown) {
    std::string t = std::regex_replace(markdown, std::regex(R"(\*\*|__|`)"), "");
    t = std::regex_replace(t, std::regex(R"(\{@\w+ ([^|}]*)[^}]*\})"), "$1"); // 5etools tags
    std::vector<CardParagraph> out;
    std::string para;
    const auto flush = [&] {
        if (!trim(para).empty()) out.push_back({"", trim(para), false});
        para.clear();
    };
    std::size_t i = 0;
    while (i <= t.size()) {
        const std::size_t j = std::min(t.find('\n', i), t.size());
        std::string line = trim(t.substr(i, j - i));
        i = j + 1;
        if (line.empty()) {
            flush();
            continue;
        }
        if (std::regex_match(line, std::regex(R"(^\|?\s*:?-{3,}.*$)"))) continue; // table rule
        if (line[0] == '#') {
            flush();
            line = trim(line.substr(line.find_first_not_of('#')));
            if (!line.empty()) out.push_back({line, "", false});
        } else if (line.size() > 1 && (line[0] == '-' || line[0] == '*') && line[1] == ' ') {
            flush();
            out.push_back({"", trim(line.substr(2)), true});
        } else if (line[0] == '|') {
            flush();
            std::string row;
            std::size_t a = 1;
            while (a < line.size()) {
                const std::size_t b = std::min(line.find('|', a), line.size());
                const std::string cell = trim(line.substr(a, b - a));
                if (!cell.empty()) row += (row.empty() ? "" : " - ") + cell;
                a = b + 1;
            }
            if (!row.empty()) out.push_back({"", row, false});
        } else {
            para += (para.empty() ? "" : " ") + line;
        }
    }
    flush();
    return out;
}

PrintCard cardFromReference(const RefEntry& entry) {
    PrintCard card;
    card.title = entry.name;
    card.subtitle = entry.subtitle;
    for (const auto& [k, v] : entry.facts) card.facts.emplace_back(k, plainLine(v));
    if (entry.kind == RefKind::Item)
        if (const std::string props = characterItemFromReference(entry, 1).properties; !props.empty())
            card.facts.emplace_back("Properties", props);
    card.body = cardParagraphs(entry.body);
    card.footer = sourceFooter(entry);
    return card;
}

PrintCard cardFromCharacterSpell(const Character& c, const CharacterSpell& spell, const RefEntry* ref) {
    PrintCard card = ref ? cardFromReference(*ref) : PrintCard{};
    card.title = spell.name;
    if (!ref) card.subtitle = spell.level == 0 ? "Cantrip" : "Level " + std::to_string(spell.level) + " spell";
    // The class list isn't the character's business on their own card.
    card.facts.erase(
        std::remove_if(card.facts.begin(), card.facts.end(), [](const auto& f) { return f.first == "Classes"; }),
        card.facts.end());
    if (!spell.notes.empty()) {
        auto notes = cardParagraphs(spell.notes);
        if (!notes.empty() && notes.front().heading.empty()) notes.front().heading = "Notes.";
        card.body.insert(card.body.end(), notes.begin(), notes.end());
    }
    std::string footer = c.name;
    if (!spell.source.empty()) footer += " \xc2\xb7 " + spell.source;
    if (spell.alwaysPrepared) footer += " \xc2\xb7 always prepared";
    if (ref) footer += " \xc2\xb7 " + sourceFooter(*ref);
    card.footer = footer;
    return card;
}

PrintCard cardFromCharacterItem(const Character& c, const CharacterItem& item, const RefEntry* ref) {
    PrintCard card;
    card.title = item.name + (item.quantity > 1 ? " (" + std::to_string(item.quantity) + ")" : "");
    std::string sub = item.type;
    if (!item.rarity.empty()) sub += (sub.empty() ? "" : ", ") + toLower(item.rarity);
    if (item.needsAttunement)
        sub += std::string(sub.empty() ? "" : " ") + "(requires attunement" +
               (item.attunementNote.empty() ? "" : " " + item.attunementNote) + ")";
    card.subtitle = sub.empty() && ref ? ref->subtitle : sub;
    if (item.weight > 0)
        card.facts.emplace_back("Weight", weightText(item.weight));
    else if (ref)
        if (const auto* w = factOf(*ref, "Weight")) card.facts.emplace_back("Weight", plainLine(*w));
    if (!item.cost.empty())
        card.facts.emplace_back("Cost", item.cost);
    else if (ref)
        if (const auto* v = factOf(*ref, "Value")) card.facts.emplace_back("Cost", plainLine(*v));
    if (ref)
        for (const char* key : {"Damage", "Armor Class"})
            if (const auto* v = factOf(*ref, key)) card.facts.emplace_back(key, plainLine(*v));
    if (!item.properties.empty()) card.facts.emplace_back("Properties", item.properties);
    card.body = !item.description.empty() ? cardParagraphs(item.description)
                : ref                     ? cardParagraphs(ref->body)
                                          : std::vector<CardParagraph>{};
    if (!item.notes.empty()) {
        auto notes = cardParagraphs(item.notes);
        if (!notes.empty() && notes.front().heading.empty()) notes.front().heading = "Notes.";
        card.body.insert(card.body.end(), notes.begin(), notes.end());
    }
    std::string state;
    if (item.equipped) state += " \xc2\xb7 equipped";
    if (item.attuned) state += " \xc2\xb7 attuned";
    card.footer = c.name + state + (ref ? " \xc2\xb7 " + sourceFooter(*ref) : "");
    return card;
}

int printedCardCount(const PrintCard& card) { return static_cast<int>(paginate(layOut(card)).size()); }

std::string cardsPdf(const std::vector<PrintCard>& cards) {
    PdfDocument pdf;
    int slot = 9; // the next card's place on the page (9 = start a page)
    for (const auto& card : cards) {
        const Layout l = layOut(card);
        const auto parts = paginate(l);
        for (std::size_t part = 0; part < parts.size(); ++part) {
            if (slot == 9) {
                pdf.newPage();
                slot = 0;
            }
            const int row = slot / 3, col = slot % 3; // a 3 x 3 sheet
            const double left = kLeft + col * kCardW, top = kTop + row * kCardH;
            ++slot;
            pdf.box(left, top, kCardW, kCardH, 0.4, 0.7); // cut line
            const double x = left + kPad;
            double y = top + kPad;
            const auto& title = part == 0 ? l.title : l.contTitle;
            for (const auto& t : title) {
                pdf.text(x, y + kTitleSize, t, kTitleSize, true, 0.05);
                y += kTitleLine;
            }
            if (part == 0)
                for (const auto& s : l.subtitle) {
                    pdf.text(x, y + kSubSize, s, kSubSize, false, 0.35);
                    y += kSubLine;
                }
            y += 1;
            pdf.line(x, y, x + kInner, y, 0.6, 0.55);
            y += 4;
            if (part == 0 && !l.facts.empty()) {
                drawLines(pdf, l.facts, 0, l.facts.size(), x, y);
                y += 1;
                pdf.line(x, y, x + kInner, y, 0.4, 0.75);
                y += 4;
            }
            drawLines(pdf, l.body, parts[part].first, parts[part].second, x, y);
            std::string footer = card.footer;
            if (parts.size() > 1)
                footer += (footer.empty() ? "" : " \xc2\xb7 ") + std::to_string(part + 1) + "/" +
                          std::to_string(parts.size());
            if (!footer.empty()) {
                const auto f = PdfDocument::wrap(footer, kFooterSize, kInner);
                std::string first = f.empty() ? "" : f.front();
                if (f.size() > 1) { // one line: cut with "..."
                    while (!first.empty() && PdfDocument::textWidth(first + "...", kFooterSize) > kInner)
                        popGlyph(first);
                    first += "...";
                }
                pdf.text(x, top + kCardH - 7, first, kFooterSize, false, 0.45);
            }
        }
    }
    if (cards.empty()) pdf.newPage();
    return pdf.bytes();
}

} // namespace dnd

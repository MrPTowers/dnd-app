#include "core/tables.h"

#include "core/bestiary.h"
#include "core/dice_roller.h"
#include "core/note.h"
#include "core/text.h"
#include "core/vault.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <sstream>

namespace dnd {

using nlohmann::json;

namespace {

std::vector<std::string> cellsOf(const std::string& line) {
    std::vector<std::string> cells;
    std::string t = trim(line);
    if (t.empty() || t.front() != '|') return cells;
    std::string cell;
    for (std::size_t i = 1; i < t.size(); ++i) {
        if (t[i] == '\\' && i + 1 < t.size() && t[i + 1] == '|') {
            cell += '|';
            ++i;
        } else if (t[i] == '|') {
            cells.push_back(trim(cell));
            cell.clear();
        } else {
            cell += t[i];
        }
    }
    if (!trim(cell).empty()) cells.push_back(trim(cell));
    return cells;
}

bool isSeparator(const std::vector<std::string>& cells) {
    if (cells.empty()) return false;
    for (const auto& c : cells)
        if (c.empty() || c.find_first_not_of("-: ") != std::string::npos) return false;
    return true;
}

// "d8", "1d100", "{@dice d20}" -> sides; 0 if not a die header.
int dieOf(const std::string& header) {
    std::string h = toLower(monsterPlainText(header));
    h.erase(std::remove(h.begin(), h.end(), ' '), h.end());
    const auto d = h.find('d');
    if (d == std::string::npos || d + 1 >= h.size() || (d > 0 && h.substr(0, d) != "1")) return 0;
    for (std::size_t i = d + 1; i < h.size(); ++i)
        if (!std::isdigit(static_cast<unsigned char>(h[i]))) return 0;
    return std::stoi(h.substr(d + 1));
}

// "01-04", "5", "00" (100), "95–00" -> range; false if not a number/range.
bool rangeOf(std::string cell, int& lo, int& hi) {
    cell = monsterPlainText(cell);
    for (std::size_t pos; (pos = cell.find("\xe2\x80\x93")) != std::string::npos;) cell.replace(pos, 3, "-");
    cell = trim(cell);
    auto value = [](const std::string& s, int& out) {
        const std::string t = trim(s);
        if (t.empty() || t.find_first_not_of("0123456789") != std::string::npos) return false;
        out = std::stoi(t);
        if (out == 0 && t.size() >= 2) out = 100;
        return true;
    };
    const auto dash = cell.find('-');
    if (dash == std::string::npos) {
        if (!value(cell, lo)) return false;
        hi = lo;
        return true;
    }
    return value(cell.substr(0, dash), lo) && value(cell.substr(dash + 1), hi) && hi >= lo;
}

// "3x Goblins" -> weight 3, "Goblins".
int weightPrefix(std::string& text) {
    std::size_t i = 0;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) ++i;
    if (i == 0 || i + 1 >= text.size() || (text[i] != 'x' && text[i] != 'X') || text[i + 1] != ' ') return 1;
    const int w = std::stoi(text.substr(0, i));
    text = trim(text.substr(i + 2));
    return std::max(1, w);
}

// Weighted rows -> consecutive ranges.
RandomTable fromWeights(const std::string& name, const std::vector<std::pair<int, std::string>>& rows) {
    RandomTable t;
    t.name = name;
    int next = 1;
    for (const auto& [w, text] : rows) {
        t.rows.push_back({next, next + w - 1, text});
        next += w;
    }
    t.die = next - 1;
    return t;
}

RandomTable tableFromCells(const std::string& name, const std::vector<std::string>& header,
                           const std::vector<std::vector<std::string>>& rows) {
    const int die = header.empty() ? 0 : dieOf(header[0]);
    int weightCol = -1;
    for (std::size_t c = 0; c < header.size(); ++c)
        if (equalsIgnoreCase(monsterPlainText(header[c]), "weight")) weightCol = static_cast<int>(c);
    auto resultOf = [&](const std::vector<std::string>& r, std::size_t skip) {
        std::vector<std::string> parts;
        for (std::size_t c = 0; c < r.size(); ++c)
            if (c != skip && static_cast<int>(c) != weightCol && !r[c].empty()) parts.push_back(r[c]);
        std::string text;
        for (const auto& p : parts) text += (text.empty() ? "" : " - ") + p;
        return text;
    };
    if (die > 0) {
        RandomTable t;
        t.name = name;
        t.die = die;
        for (const auto& r : rows) {
            int lo = 0, hi = 0;
            if (r.empty() || !rangeOf(r[0], lo, hi)) continue;
            t.rows.push_back({lo, hi, resultOf(r, 0)});
        }
        if (!t.rows.empty()) return t;
    }
    std::vector<std::pair<int, std::string>> weighted;
    for (const auto& r : rows) {
        std::string text = resultOf(r, static_cast<std::size_t>(-1));
        int w = 1;
        if (weightCol >= 0 && weightCol < static_cast<int>(r.size())) {
            const std::string& cell = r[static_cast<std::size_t>(weightCol)];
            w = cell.empty() || cell.find_first_not_of("0123456789") != std::string::npos
                    ? 1
                    : std::max(1, std::stoi(cell));
        } else {
            w = weightPrefix(text);
        }
        if (!text.empty()) weighted.emplace_back(w, text);
    }
    return fromWeights(name, weighted);
}

// Rolls plain dice words in text ("2d4 goblins" -> "5 (2d4) goblins").
std::string rollDiceWords(const std::string& out, Rng& rng) {
    std::string result;
    std::size_t i = 0;
    while (i < out.size()) {
        const bool start = i == 0 || !std::isalnum(static_cast<unsigned char>(out[i - 1]));
        if (start && (std::isdigit(static_cast<unsigned char>(out[i])) || out[i] == 'd')) {
            std::size_t j = i;
            while (j < out.size() &&
                   (std::isalnum(static_cast<unsigned char>(out[j])) || out[j] == '+' || out[j] == '-'))
                ++j;
            while (j > i && (out[j - 1] == '+' || out[j - 1] == '-')) --j;
            const std::string word = out.substr(i, j - i);
            const bool diceLike = word.find('d') != std::string::npos &&
                                  word.find_first_not_of("0123456789d+-") == std::string::npos && word.back() != 'd';
            if (diceLike)
                if (const auto e = DiceExpression::parse(word)) {
                    result += std::to_string(e->roll(rng).total) + " (" + word + ")";
                    i = j;
                    continue;
                }
            result += out.substr(i, j > i ? j - i : 1);
            i = j > i ? j : i + 1;
            continue;
        }
        result += out[i++];
    }
    return result;
}

// {@dice 1d6} / {@damage 2d4} tags and plain words like "2d4" are rolled once each.
std::string rollInlineDice(const std::string& text, Rng& rng) {
    std::string out;
    for (const auto& seg : monsterTextSegments(text)) {
        if (!seg.roll.empty())
            if (const auto e = DiceExpression::parse(seg.roll)) {
                out += std::to_string(e->roll(rng).total) + " (" + seg.text + ")";
                continue;
            }
        out += seg.roll.empty() ? rollDiceWords(seg.text, rng) : seg.text;
    }
    return out;
}

// Table names mentioned in a row: [[Name]] or {@table Name|Book}.
std::vector<std::string> nestedTables(const std::string& text) {
    std::vector<std::string> names;
    for (const auto& l : parseWikiLinks(text))
        if (!l.embed) names.push_back(l.heading.empty() ? l.target : l.target + " > " + l.heading);
    for (std::size_t pos = 0; (pos = text.find("{@table ", pos)) != std::string::npos;) {
        const auto close = text.find('}', pos);
        if (close == std::string::npos) break;
        const std::string arg = text.substr(pos + 8, close - pos - 8);
        names.push_back(trim(arg.substr(0, arg.find('|'))));
        pos = close;
    }
    return names;
}

} // namespace

std::vector<RandomTable> parseMarkdownTables(const std::string& markdown, const std::string& title,
                                             const std::string& notePath) {
    std::vector<RandomTable> tables;
    const std::string body = Note::parse(markdown).body;
    std::istringstream in(body);
    std::string line, heading;
    std::vector<std::string> header;
    std::vector<std::vector<std::string>> rows;
    std::vector<std::pair<int, std::string>> list;
    bool inTable = false, fence = false;
    auto nameFor = [&] {
        return heading.empty() || equalsIgnoreCase(heading, title) ? title : title + " > " + heading;
    };
    auto finishTable = [&] {
        if (inTable && !rows.empty()) {
            RandomTable t = tableFromCells(nameFor(), header, rows);
            if (!t.rows.empty()) tables.push_back(std::move(t));
        }
        inTable = false;
        header.clear();
        rows.clear();
    };
    auto finishList = [&] {
        if (list.size() >= 2) tables.push_back(fromWeights(nameFor(), list));
        list.clear();
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string t = trim(line);
        if (t.rfind("```", 0) == 0) fence = !fence;
        if (fence) continue;
        if (t.rfind('#', 0) == 0 && t.find_first_not_of('#') != std::string::npos &&
            t[t.find_first_not_of('#')] == ' ') {
            finishTable();
            finishList();
            heading = trim(t.substr(t.find_first_not_of('#')));
            continue;
        }
        const auto cells = cellsOf(t);
        if (!cells.empty()) {
            finishList();
            if (!inTable) {
                inTable = true;
                header = cells;
            } else if (!isSeparator(cells)) {
                rows.push_back(cells);
            }
            continue;
        }
        finishTable();
        if (t.rfind("- ", 0) == 0 || t.rfind("* ", 0) == 0 ||
            (t.size() > 2 && std::isdigit(static_cast<unsigned char>(t[0])) && t.find(". ") != std::string::npos &&
             t.find(". ") < 4)) {
            std::string item = t[0] == '-' || t[0] == '*' ? trim(t.substr(2)) : trim(t.substr(t.find(". ") + 2));
            if (item.rfind("[ ] ", 0) == 0 || item.rfind("[x] ", 0) == 0) item = trim(item.substr(4));
            const int w = weightPrefix(item);
            if (!item.empty()) list.emplace_back(w, item);
        } else if (!t.empty()) {
            finishList();
        }
    }
    finishTable();
    finishList();
    for (auto& tb : tables) {
        tb.origin = "vault";
        tb.source = notePath;
    }
    return tables;
}

std::vector<RandomTable> parse5etoolsTables(const std::string& jsonText) {
    std::vector<RandomTable> tables;
    const json j = json::parse(jsonText, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return tables;
    auto cellText = [](const json& c) -> std::string {
        if (c.is_string()) return c.get<std::string>();
        if (c.is_number()) return c.dump();
        if (c.is_object() && c.contains("roll")) {
            const json& r = c["roll"];
            if (r.contains("exact")) return r["exact"].dump();
            return r.value("min", 0) == r.value("max", 0)
                       ? std::to_string(r.value("min", 0))
                       : std::to_string(r.value("min", 0)) + "-" + std::to_string(r.value("max", 0));
        }
        if (c.is_object() && c.contains("entry") && c["entry"].is_string()) return c["entry"].get<std::string>();
        return "";
    };
    for (const auto& t : j.value("table", json::array())) {
        std::string name = t.value("name", t.value("caption", std::string()));
        if (name.empty()) continue;
        std::vector<std::string> header;
        for (const auto& c : t.value("colLabels", json::array())) header.push_back(cellText(c));
        if (header.empty() || dieOf(header[0]) == 0) continue; // reference tables (e.g. weapon lists) aren't rolled
        std::vector<std::vector<std::string>> rows;
        for (const auto& r : t.value("rows", json::array())) {
            std::vector<std::string> cells;
            if (r.is_array())
                for (const auto& c : r) cells.push_back(cellText(c));
            rows.push_back(std::move(cells));
        }
        RandomTable table = tableFromCells(name, header, rows);
        if (table.rows.empty()) continue;
        table.origin = "5etools";
        table.source = t.value("source", std::string());
        tables.push_back(std::move(table));
    }
    std::stable_sort(tables.begin(), tables.end(),
                     [](const RandomTable& a, const RandomTable& b) { return toLower(a.name) < toLower(b.name); });
    return tables;
}

std::vector<RandomTable> parse5etoolsEmbeddedTables(const std::string& jsonText, const std::string& arrayKey) {
    std::vector<RandomTable> tables;
    const json j = json::parse(jsonText, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return tables;
    for (const auto& owner : j.value(arrayKey, json::array())) {
        if (!owner.is_object()) continue;
        const std::string ownerName = owner.value("name", std::string());
        const std::string source = owner.value("source", std::string());
        // Walk the entries for tables with a die column.
        std::vector<const json*> stack = {&owner};
        std::vector<json> found;
        while (!stack.empty()) {
            const json* e = stack.back();
            stack.pop_back();
            if (e->is_array()) {
                for (const auto& x : *e) stack.push_back(&x);
            } else if (e->is_object()) {
                if (e->value("type", std::string()) == "table") found.push_back(*e);
                if (e->contains("entries")) stack.push_back(&(*e)["entries"]);
                if (e->contains("items") && (*e)["items"].is_array()) stack.push_back(&(*e)["items"]);
            }
        }
        for (auto& t : found) {
            if (!t.contains("caption") || !t["caption"].is_string())
                t["caption"] = ownerName.find("Trinket") != std::string::npos ? ownerName + "s" : ownerName;
            if (ownerName == "Trinket") t["caption"] = "Trinkets"; // PHB: "Player's Handbook Trinket Table"
            t["source"] = source;
            json wrapper = {{"table", json::array({t})}};
            for (auto& rt : parse5etoolsTables(wrapper.dump())) tables.push_back(std::move(rt));
        }
    }
    std::stable_sort(tables.begin(), tables.end(),
                     [](const RandomTable& a, const RandomTable& b) { return toLower(a.name) < toLower(b.name); });
    return tables;
}

TableRollResult rollTable(const RandomTable& table, Rng& rng, const TableResolver& resolve, int maxDepth) {
    TableRollResult r;
    r.table = table.name;
    if (table.rows.empty() || table.die <= 0) return r;
    r.roll = rng.uniform(1, table.die);
    const TableRow* row = nullptr;
    for (const auto& candidate : table.rows)
        if (r.roll >= candidate.min && r.roll <= candidate.max) row = &candidate;
    if (!row) {
        r.text = "(no row for " + std::to_string(r.roll) + ")";
        return r;
    }
    r.text = rollInlineDice(row->text, rng);
    if (resolve && maxDepth > 0)
        for (const auto& name : nestedTables(row->text))
            if (const RandomTable* other = resolve(name); other && other != &table)
                r.nested.push_back(rollTable(*other, rng, resolve, maxDepth - 1));
    return r;
}

std::vector<std::string> tableResultLines(const TableRollResult& result) {
    std::vector<std::string> lines;
    lines.push_back("- **" + result.table + "** (" + std::to_string(result.roll) +
                    "): " + monsterPlainText(result.text));
    for (const auto& n : result.nested)
        for (const auto& l : tableResultLines(n)) lines.push_back("    " + l);
    return lines;
}

std::string tableNoteText(const std::string& name, const std::vector<std::pair<int, std::string>>& weightedRows) {
    const RandomTable t = fromWeights(name, weightedRows);
    Note note = Note::parse("");
    note.setList("tags", {"table", "dnd-toolbox/table"});
    std::string body = "# " + name + "\n\n| d" + std::to_string(t.die) + " | Result |\n| --- | --- |\n";
    for (const auto& r : t.rows) {
        std::string text = r.text;
        for (std::size_t pos = 0; (pos = text.find('|', pos)) != std::string::npos; pos += 2)
            text.replace(pos, 1, "\\|");
        body += "| " + (r.min == r.max ? std::to_string(r.min) : std::to_string(r.min) + "-" + std::to_string(r.max)) +
                " | " + text + " |\n";
    }
    note.body = body;
    return note.serialize();
}

} // namespace dnd

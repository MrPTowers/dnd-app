#include "core/note.h"

#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace dnd {

namespace {

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string line;
    std::istringstream in(text);
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

bool isFence(const std::string& line) { return trim(line) == "---"; }

bool isIndented(const std::string& line) { return !line.empty() && (line[0] == ' ' || line[0] == '\t'); }

// Removes YAML quotes: "a \"b\"" -> a "b", 'it''s' -> it's.
std::string unquote(const std::string& raw) {
    std::string v = trim(raw);
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') {
        std::string out;
        for (std::size_t i = 1; i + 1 < v.size(); ++i) {
            if (v[i] == '\\' && i + 2 < v.size()) {
                const char next = v[++i];
                out += next == 'n' ? '\n' : next == 't' ? '\t' : next;
            } else {
                out += v[i];
            }
        }
        return out;
    }
    if (v.size() >= 2 && v.front() == '\'' && v.back() == '\'') {
        std::string out;
        for (std::size_t i = 1; i + 1 < v.size(); ++i) {
            out += v[i];
            if (v[i] == '\'' && v[i + 1] == '\'') ++i;
        }
        return out;
    }
    return v;
}

// [a, "b, c", d] -> {a, "b, c", d}
std::vector<std::string> parseFlowList(const std::string& raw) {
    std::vector<std::string> items;
    const std::string inner = trim(raw).substr(1, trim(raw).size() - 2);
    std::string current;
    char quote = 0;
    for (char c : inner) {
        if (quote) {
            current += c;
            if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
            current += c;
        } else if (c == ',') {
            if (!trim(current).empty()) items.push_back(unquote(current));
            current.clear();
        } else {
            current += c;
        }
    }
    if (!trim(current).empty()) items.push_back(unquote(current));
    return items;
}

// "key: value" -> key, value. Returns false for lines that aren't a top-level key.
bool splitKey(const std::string& line, std::string& key, std::string& value) {
    if (line.empty() || isIndented(line) || line[0] == '#' || line[0] == '-') return false;
    std::size_t colon = std::string::npos;
    char quote = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote) {
            if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == ':' && (i + 1 == line.size() || line[i + 1] == ' ' || line[i + 1] == '\t')) {
            colon = i;
            break;
        }
    }
    if (colon == std::string::npos) return false;
    key = unquote(line.substr(0, colon));
    value = line.substr(colon + 1);
    return !key.empty();
}

std::string listItemText(const std::string& line) {
    const std::string t = trim(line);
    return unquote(t.substr(1)); // after '-'
}

} // namespace

std::string yamlScalar(const std::string& value) {
    if (value.empty()) return "\"\"";
    const bool special = std::string("[]{}>|*&!%@`#'\",?:-").find(value[0]) != std::string::npos;
    const bool spaces = value.front() == ' ' || value.back() == ' ';
    const bool hasColon = value.find(": ") != std::string::npos || value.back() == ':';
    const bool hasComment = value.find(" #") != std::string::npos;
    const bool newline = value.find('\n') != std::string::npos;
    if (!special && !spaces && !hasColon && !hasComment && !newline) return value;
    std::string out = "\"";
    for (char c : value) {
        if (c == '"' || c == '\\') out += '\\';
        if (c == '\n') {
            out += "\\n";
            continue;
        }
        out += c;
    }
    return out + "\"";
}

Note Note::parse(const std::string& text) {
    Note note;
    note.crlf_ = text.find("\r\n") != std::string::npos;
    const std::vector<std::string> lines = splitLines(text);
    if (lines.empty() || !isFence(lines[0])) {
        note.body = text;
        return note;
    }
    std::size_t end = 1;
    while (end < lines.size() && !isFence(lines[end])) ++end;
    if (end >= lines.size()) { // unterminated frontmatter: treat everything as body
        note.body = text;
        return note;
    }
    note.hasFrontmatter_ = true;
    note.openFence_ = lines[0];
    note.closeFence_ = lines[end];

    for (std::size_t i = 1; i < end;) {
        NoteProperty prop;
        std::string key, value;
        if (!splitKey(lines[i], key, value)) {
            prop.kind = NoteProperty::Kind::Raw;
            prop.lines.push_back(lines[i++]);
            note.properties_.push_back(std::move(prop));
            continue;
        }
        prop.key = key;
        prop.lines.push_back(lines[i++]);
        // Continuation lines: indented, or "- item" lines directly under the key.
        std::vector<std::string> continuation;
        while (i < end && (isIndented(lines[i]) || (trim(lines[i]).rfind("- ", 0) == 0 || trim(lines[i]) == "-") ||
                           trim(lines[i]).empty())) {
            if (trim(lines[i]).empty() && (i + 1 >= end || !isIndented(lines[i + 1]))) break;
            continuation.push_back(lines[i]);
            prop.lines.push_back(lines[i++]);
        }
        const std::string v = trim(value);
        const bool allItems =
            !continuation.empty() && std::all_of(continuation.begin(), continuation.end(), [](const std::string& l) {
                const std::string t = trim(l);
                return t.empty() || t[0] == '-';
            });
        if (continuation.empty() && v.size() >= 2 && v.front() == '[' && v.back() == ']') {
            prop.kind = NoteProperty::Kind::List;
            prop.items = parseFlowList(v);
        } else if (continuation.empty()) {
            prop.kind = NoteProperty::Kind::Scalar;
            prop.value = unquote(v);
        } else if (v.empty() && allItems) {
            prop.kind = NoteProperty::Kind::List;
            for (const auto& l : continuation)
                if (!trim(l).empty()) prop.items.push_back(listItemText(l));
        } else {
            prop.kind = NoteProperty::Kind::Raw; // nested maps, block scalars, ...
        }
        note.properties_.push_back(std::move(prop));
    }

    // Body: everything after the closing fence, byte for byte (minus the fence line).
    std::size_t pos = 0;
    for (std::size_t line = 0; line <= end; ++line) {
        const std::size_t nl = text.find('\n', pos);
        pos = nl == std::string::npos ? text.size() : nl + 1;
    }
    note.body = text.substr(pos);
    return note;
}

std::string Note::serialize() const {
    if (!hasFrontmatter_ && properties_.empty()) return body;
    const std::string nl = crlf_ ? "\r\n" : "\n";
    std::string out = openFence_ + nl;
    for (const NoteProperty& p : properties_) {
        if (!p.modified && !p.lines.empty()) {
            for (const auto& l : p.lines) out += l + nl;
            continue;
        }
        if (p.kind == NoteProperty::Kind::List) {
            out += yamlScalar(p.key) + ":" + nl;
            for (const auto& item : p.items) out += "  - " + yamlScalar(item) + nl;
        } else if (p.value.empty()) {
            out += yamlScalar(p.key) + ":" + nl; // empty property (Obsidian shows a blank field)
        } else {
            out += yamlScalar(p.key) + ": " + yamlScalar(p.value) + nl;
        }
    }
    out += closeFence_ + nl;
    return out + body;
}

NoteProperty* Note::find(const std::string& key) {
    for (auto& p : properties_)
        if (p.key == key && p.kind != NoteProperty::Kind::Raw) return &p;
    return nullptr;
}

const NoteProperty* Note::find(const std::string& key) const { return const_cast<Note*>(this)->find(key); }

bool Note::has(const std::string& key) const { return find(key) != nullptr; }

std::optional<std::string> Note::get(const std::string& key) const {
    const NoteProperty* p = find(key);
    if (!p) return std::nullopt;
    if (p->kind == NoteProperty::Kind::List) return p->items.empty() ? std::nullopt : std::optional(p->items.front());
    return p->value;
}

std::string Note::get(const std::string& key, const std::string& fallback) const { return get(key).value_or(fallback); }

int Note::getInt(const std::string& key, int fallback) const {
    const auto v = get(key);
    if (!v) return fallback;
    try {
        std::size_t used = 0;
        const int result = std::stoi(*v, &used);
        return used == v->size() ? result : fallback;
    } catch (...) {
        return fallback;
    }
}

std::vector<std::string> Note::getList(const std::string& key) const {
    const NoteProperty* p = find(key);
    if (!p) return {};
    if (p->kind == NoteProperty::Kind::List) return p->items;
    if (p->value.empty()) return {};
    return {p->value};
}

void Note::set(const std::string& key, const std::string& value) {
    hasFrontmatter_ = true;
    NoteProperty* p = find(key);
    if (!p) {
        properties_.push_back({key, NoteProperty::Kind::Scalar, value, {}, {}, true});
        return;
    }
    if (p->kind == NoteProperty::Kind::Scalar && p->value == value) return;
    p->kind = NoteProperty::Kind::Scalar;
    p->value = value;
    p->items.clear();
    p->modified = true;
}

void Note::setList(const std::string& key, const std::vector<std::string>& items) {
    hasFrontmatter_ = true;
    NoteProperty* p = find(key);
    if (!p) {
        properties_.push_back({key, NoteProperty::Kind::List, "", items, {}, true});
        return;
    }
    if (p->kind == NoteProperty::Kind::List && p->items == items) return;
    p->kind = NoteProperty::Kind::List;
    p->items = items;
    p->value.clear();
    p->modified = true;
}

void Note::remove(const std::string& key) {
    properties_.erase(
        std::remove_if(properties_.begin(), properties_.end(), [&](const NoteProperty& p) { return p.key == key; }),
        properties_.end());
}

std::vector<std::string> Note::tags() const {
    std::vector<std::string> tags;
    for (const std::string& tag : getList("tags")) {
        // "tags: a, b" (comma-separated text) is also common.
        std::istringstream in(tag);
        std::string part;
        while (std::getline(in, part, ',')) {
            part = trim(part);
            if (!part.empty() && part[0] == '#') part.erase(0, 1);
            if (!part.empty()) tags.push_back(part);
        }
    }
    return tags;
}

int noteFormatVersion(const Note& note) { return note.getInt(kNoteVersionKey, 0); }

bool migrateNote(Note& note) {
    const int version = noteFormatVersion(note);
    if (version >= kNoteFormatVersion) return false;
    // Version 0 -> 1: notes written before versioning only need the version field.
    note.set(kNoteVersionKey, kNoteFormatVersion);
    return true;
}

} // namespace dnd

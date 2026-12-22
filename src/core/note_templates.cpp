#include "core/note_templates.h"

#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>

namespace dnd {

namespace {

std::string quick(const std::vector<const char*>& fields) {
    std::string out = "> [!summary] Quick reference\n";
    for (const char* f : fields) out += std::string("> **") + f + ":** \n";
    return out;
}

TemplateSection sec(const char* heading, int level = 2, std::vector<std::string> aliases = {}) {
    return {level, heading, std::move(aliases)};
}

std::vector<NoteTemplateType> makeTypes() {
    const std::vector<std::string> listBlanks = {"1. [[]]", "- [[]]", "[[]]", "1. [[]]: Description"};
    std::vector<NoteTemplateType> t;
    t.push_back({"God",
                 {"god"},
                 {{"domains", ""}, {"alignment", ""}, {"symbol", ""}, {"status", "active"}},
                 quick({"Domains", "Symbol", "Worshipped by"}),
                 "[!summary]",
                 {sec("Lore"), sec("Faith", 2, {"Tenets"}), sec("Followers"), sec("Holy places", 2, {"Temples"}),
                  sec("Relations"), sec("Secrets")},
                 listBlanks,
                 {}});
    t.push_back(
        {"Group",
         {"group"},
         {{"type", ""}, {"leader", ""}, {"base", ""}, {"nation", ""}, {"status", "active"}, {"campaign", ""}},
         quick({"Goal", "Symbol", "Reputation"}),
         "[!summary]",
         {sec("Description"), sec("Members"), sec("History"), sec("Locations"),
          sec("Allies & rivals", 2, {"Allies and rivals", "Relations"}), sec("Secrets & hooks", 2, {"Secrets"})},
         listBlanks,
         {}});
    t.push_back(
        {"Nation",
         {"nation"},
         {{"government", ""}, {"ruler", ""}, {"capital", ""}, {"landmass", ""}, {"region", ""}, {"status", "standing"}},
         quick({"Government", "Capital", "Known for"}),
         "[!summary]",
         {sec("Characters"), sec("History"), sec("Commerce"), sec("Culture"), sec("Cities"), sec("Relations"),
          sec("Secrets & hooks", 2, {"Secrets"})},
         listBlanks,
         {}});
    t.push_back({"Landmass",
                 {"landmass"},
                 {{"climate", ""}, {"status", ""}},
                 quick({"Climate", "Known for"}),
                 "[!summary]",
                 {sec("Map"), sec("Regions"), sec("Nations"), sec("Settlements"), sec("Groups"), sec("History"),
                  sec("Secrets & hooks", 2, {"Secrets"})},
                 [&] {
                     auto p = listBlanks;
                     p.emplace_back("Map");
                     return p;
                 }(),
                 {"Groups/Settlements", "Settlements/Groups"}});
    t.push_back({"Region",
                 {"region"},
                 {{"landmass", ""}, {"terrain", ""}, {"climate", ""}, {"danger", ""}},
                 quick({"Terrain", "Danger", "Known for"}),
                 "[!summary]",
                 {sec("Description"), sec("Flora", 3), sec("Fauna", 3), sec("Landmarks"), sec("Nations", 3),
                  sec("Settlements", 3), sec("Groups", 3), sec("Curios", 3), sec("Encounters"),
                  sec("Secrets & hooks", 2, {"Secrets"})},
                 [&] {
                     auto p = listBlanks;
                     for (const char* s : {">Description of the flora", "> Description of the flora",
                                           ">Description of the fauna", "> Description of the fauna", "1. Nation name",
                                           "1. Settlement name", "1. Group name", "1. Curios name (Curios Type)"})
                         p.emplace_back(s);
                     return p;
                 }(),
                 {}});
    t.push_back({"Settlement",
                 {"settlement"},
                 {{"type", ""}, {"nation", ""}, {"region", ""}, {"population", ""}, {"ruler", ""}, {"status", ""}},
                 quick({"Ruler", "Known for", "Mood"}),
                 "[!summary]",
                 {sec("Description"), sec("Places"), sec("People"), sec("History"),
                  sec("Rumors & hooks", 2, {"Rumors", "Rumours", "Hooks"})},
                 listBlanks,
                 {}});
    t.push_back(
        {"Creature",
         {"creature"},
         {{"type", ""}, {"cr", ""}, {"habitat", ""}, {"statblock", ""}},
         quick({"Appearance", "Behavior", "Danger"}),
         "[!summary]",
         {sec("Description"), sec("Behavior", 2, {"Behaviour"}), sec("Habitat"), sec("Lore"), sec("Encounters")},
         [&] {
             auto p = listBlanks;
             p.emplace_back("Image");
             return p;
         }(),
         {}});
    t.push_back({"Field",
                 {"field", "invention-lore"},
                 {{"status", ""}, {"nation", ""}},
                 quick({"Studied by", "Known for"}),
                 "[!summary]",
                 {sec("Lore"), sec("Discoveries"), sec("Practitioners"), sec("Secrets & hooks", 2, {"Secrets"})},
                 listBlanks,
                 {}});
    t.push_back({"Technology",
                 {"technology", "invention-lore"},
                 {{"field", ""}, {"inventor", ""}, {"era", ""}, {"rarity", ""}, {"status", ""}},
                 quick({"What it does", "Who has it"}),
                 "[!summary]",
                 {sec("Lore"), sec("Discovery"), sec("Uses"), sec("Secrets & hooks", 2, {"Secrets"})},
                 listBlanks,
                 {}});
    t.push_back({"Session",
                 {"dnd/session"},
                 {{"date", ""},
                  {"session", ""},
                  {"campaign", ""},
                  {"group", ""},
                  {"game-date-start", ""},
                  {"game-date-end", ""},
                  {"location", ""}},
                 "> [!abstract] Navigation\n> **Previous:** N/A\n> **Next:** N/A\n",
                 "[!abstract]",
                 {sec("Recap"), sec("Live Notes"), sec("NPCs met"), sec("Loot"), sec("Next time")},
                 {},
                 {}});
    return t;
}

// Headings compared on letters and digits only ("Likes:" == "likes").
std::string key(const std::string& text) {
    std::string out;
    for (const unsigned char c : text)
        if (std::isalnum(c) || c >= 0x80) out += static_cast<char>(std::tolower(c));
    return out;
}

std::vector<std::string> lines(const std::string& s) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start < s.size()) {
        std::size_t end = s.find('\n', start);
        if (end == std::string::npos) end = s.size();
        std::string l = s.substr(start, end - start);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        out.push_back(std::move(l));
        start = end + 1;
    }
    return out;
}

struct Part {
    int level = 2;
    std::string heading;
    std::vector<std::string> body;
};

// "## Heading" -> level and text; 0 when the line isn't a heading.
int headingLevel(const std::string& line, std::string& text) {
    const std::string t = trim(line);
    const auto hashes = t.find_first_not_of('#');
    if (hashes == 0 || hashes == std::string::npos || hashes > 6 || t[hashes] != ' ') return 0;
    text = trim(t.substr(hashes + 1));
    return static_cast<int>(hashes);
}

// Placeholders and empty list items out, empty code blocks out, blank runs squeezed, ends trimmed.
std::vector<std::string> clean(const std::vector<std::string>& in, const NoteTemplateType& type) {
    std::vector<std::string> kept;
    for (std::size_t i = 0; i < in.size(); ++i) {
        const std::string t = trim(in[i]);
        if (t == "1." || t == "-" || t == "*") continue;
        if (std::any_of(type.placeholders.begin(), type.placeholders.end(),
                        [&](const std::string& p) { return equalsIgnoreCase(trim(p), t); }))
            continue;
        if (t.rfind("```", 0) == 0) { // an empty code block (blank lines inside) goes
            std::size_t j = i + 1;
            while (j < in.size() && trim(in[j]).empty()) ++j;
            if (j < in.size() && trim(in[j]) == "```") {
                i = j;
                continue;
            }
        }
        kept.push_back(in[i]);
    }
    std::vector<std::string> out;
    for (const auto& l : kept) {
        const bool blank = trim(l).empty();
        if (blank && (out.empty() || trim(out.back()).empty())) continue;
        out.push_back(l);
    }
    while (!out.empty() && trim(out.back()).empty()) out.pop_back();
    return out;
}

std::string join(const std::vector<std::string>& ls) {
    std::string out;
    for (const auto& l : ls) out += l + "\n";
    return out;
}

std::string reshape(const NoteTemplateType& type, const std::string& text, bool isTemplate) {
    Note note = Note::parse(text);
    if (isTemplate && note.has("dnd-toolbox-template")) return text;

    // The type's own tag first: a template's first tag names its type (vault health, folders).
    const auto tags = note.getList("tags");
    std::vector<std::string> ordered = type.tags;
    for (const auto& t : tags)
        if (std::none_of(type.tags.begin(), type.tags.end(),
                         [&](const std::string& o) { return equalsIgnoreCase(o, t); }))
            ordered.push_back(t);
    const bool same = ordered.size() == tags.size() &&
                      std::equal(ordered.begin(), ordered.end(), tags.begin(),
                                 [](const std::string& x, const std::string& y) { return equalsIgnoreCase(x, y); });
    if (!same || !note.has("tags")) note.setList("tags", ordered);
    for (const auto& [k, v] : type.properties)
        if (!note.has(k)) note.set(k, v);
    if (isTemplate) note.set("dnd-toolbox-template", 1);

    // Split the body: lines before the title, the title, the lines under it and the sections.
    std::vector<std::string> before, preamble;
    std::optional<std::string> title;
    std::vector<Part> parts;
    std::string fence;
    for (const auto& line : lines(note.body)) {
        const std::string t = trim(line);
        std::string heading;
        const int level = fence.empty() ? headingLevel(line, heading) : 0;
        if (!fence.empty()) {
            if (t.rfind(fence, 0) == 0) fence.clear();
        } else if (t.rfind("```", 0) == 0 || t.rfind("~~~", 0) == 0) {
            fence = t.substr(0, 3);
        }
        if (level == 1 && !title && parts.empty()) {
            title = line;
            continue;
        }
        if (level > 0) {
            parts.push_back({level == 1 ? 2 : level, heading, {}});
            continue;
        }
        if (!parts.empty())
            parts.back().body.push_back(line);
        else
            (title ? preamble : before).push_back(line);
    }

    const auto match = [&](const std::string& heading) -> int {
        const std::string k = key(heading);
        for (std::size_t i = 0; i < type.sections.size(); ++i) {
            if (key(type.sections[i].heading) == k) return static_cast<int>(i);
            for (const auto& a : type.sections[i].aliases)
                if (key(a) == k) return static_cast<int>(i);
        }
        return -1;
    };
    std::vector<std::vector<std::string>> matched(type.sections.size());
    std::map<int, std::vector<Part>> extra; // unmatched sections after the template section before them
    int anchor = -1;
    for (const auto& p : parts) {
        const int i = match(p.heading);
        auto body = clean(p.body, type);
        if (i >= 0) {
            if (!matched[i].empty() && !body.empty()) matched[i].emplace_back("");
            matched[i].insert(matched[i].end(), body.begin(), body.end());
            anchor = std::max(anchor, i);
            continue;
        }
        const bool droppable = std::any_of(type.dropped.begin(), type.dropped.end(),
                                           [&](const std::string& d) { return key(d) == key(p.heading); });
        if (droppable && body.empty()) continue;
        extra[anchor].push_back({p.level, p.heading, std::move(body)});
    }

    std::string out;
    const auto addBlock = [&out](const std::string& block) {
        if (block.empty()) return;
        if (!out.empty()) out += "\n";
        out += block;
    };
    const auto before_ = clean(before, type);
    const bool hasCallout = note.body.find(type.calloutMarker) != std::string::npos;
    addBlock(join(before_));
    if (title) addBlock(*title + "\n");
    if (!hasCallout) addBlock(type.callout);
    addBlock(join(clean(preamble, type)));
    const auto addPart = [&](int level, const std::string& heading, const std::vector<std::string>& body) {
        addBlock(std::string(static_cast<std::size_t>(level), '#') + " " + heading + "\n");
        addBlock(join(body));
    };
    for (const auto& p : extra[-1]) addPart(p.level, p.heading, p.body);
    for (std::size_t i = 0; i < type.sections.size(); ++i) {
        addPart(type.sections[i].level, type.sections[i].heading, matched[i]);
        for (const auto& p : extra[static_cast<int>(i)]) addPart(p.level, p.heading, p.body);
    }
    note.body = out;
    return note.serialize();
}

} // namespace

const std::vector<NoteTemplateType>& noteTemplateTypes() {
    static const std::vector<NoteTemplateType> types = makeTypes();
    return types;
}

const NoteTemplateType* noteTemplateType(const std::string& typeOrTag) {
    std::string name = trim(typeOrTag);
    if (toLower(name).rfind("template, ", 0) == 0) name = trim(name.substr(10));
    for (const auto& t : noteTemplateTypes())
        if (equalsIgnoreCase(t.type, name) || equalsIgnoreCase(t.tags.front(), name)) return &t;
    return nullptr;
}

std::string improveNoteTemplate(const NoteTemplateType& type, const std::string& templateText) {
    return reshape(type, templateText, true);
}

std::string restructureNote(const NoteTemplateType& type, const std::string& noteText) {
    return reshape(type, noteText, false);
}

} // namespace dnd

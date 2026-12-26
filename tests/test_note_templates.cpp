#include "core/note.h"
#include "core/note_templates.h"
#include "core/recap.h"
#include "core/sessions.h"
#include "core/statblock.h"
#include "core/vault.h"
#include "test_framework.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace dnd;

namespace {
std::size_t count(const std::string& text, const std::string& what) {
    std::size_t n = 0;
    for (std::size_t p = text.find(what); p != std::string::npos; p = text.find(what, p + 1)) ++n;
    return n;
}
bool before(const std::string& text, const std::string& a, const std::string& b) {
    const auto x = text.find(a), y = text.find(b);
    return x != std::string::npos && y != std::string::npos && x < y;
}
} // namespace

TEST(note_templates_types) {
    for (const char* name : {"God", "Group", "Nation", "Landmass", "Region", "Settlement", "Building", "District",
                             "Landmark", "Natural feature", "Creature", "Field", "Technology", "Session"}) {
        const auto* t = noteTemplateType(name);
        CHECK(t != nullptr);
        if (t) CHECK(!t->sections.empty());
    }
    CHECK(noteTemplateType("Template, Technology") == noteTemplateType("technology"));
    CHECK(noteTemplateType("Template, Natural feature") == noteTemplateType("natural-feature"));
    CHECK(noteTemplateType("invention-lore") == nullptr); // shared by Field and Technology
    CHECK(noteTemplateType("NPC") == nullptr);            // improveCharacterTemplate (#81)
}

TEST(note_templates_god) {
    const std::string tpl = "---\ntags:\n  - god\n---\n# <% tp.file.title %>\n\n\n\n## Lore\n\n\n\n\n## Faith\n\n"
                            "\n\n\n## Followers\n";
    const std::string out = improveNoteTemplate(*noteTemplateType("God"), tpl);
    const Note n = Note::parse(out);
    for (const char* k : {"domains", "alignment", "symbol", "status", "dnd-toolbox-template"}) CHECK(n.has(k));
    CHECK(n.get("status", "") == "active");
    CHECK(before(out, "# <% tp.file.title %>", "> [!summary] Quick reference"));
    CHECK(out.find("> **Worshipped by:** ") != std::string::npos);
    CHECK(before(out, "## Followers", "## Holy places"));
    CHECK(before(out, "## Relations", "## Secrets"));
    CHECK(out.find("\n\n\n") == std::string::npos);                   // blank runs squeezed
    CHECK(improveNoteTemplate(*noteTemplateType("God"), out) == out); // improving twice changes nothing
}

TEST(note_templates_headings_and_scaffolds) {
    const std::string tpl = "---\ntags:\n  - group\n---\n# <% tp.file.title %>\n\n## Members\n- Leaders\n\t- Leader\n"
                            "- Members\n\t- Member\n\n# History\n\n\n# Description\n\n\n# Locations\n\n\n"
                            "# Oaths\nEvery member swears one.\n";
    const std::string out = improveNoteTemplate(*noteTemplateType("Group"), tpl);
    CHECK(out.find("\n# History") == std::string::npos);
    CHECK(out.find("## History") != std::string::npos);
    CHECK(before(out, "## Description", "## Members"));                                   // the type's order
    CHECK(out.find("- Leaders\n\t- Leader\n- Members\n\t- Member") != std::string::npos); // scaffold kept
    // The template's own section stays, after the section it followed, with its text.
    CHECK(before(out, "## Locations", "## Oaths\n\nEvery member swears one."));
    CHECK(before(out, "## Oaths", "## Allies & rivals"));
}

TEST(note_templates_placeholders) {
    const std::string region =
        "---\ntags:\n  - region\n---\n# <% tp.file.title %>\n\n## Description\n\n### Flora\n\t\n>Description of the "
        "flora\n\t\n\n### Fauna\n\n>Description of the fauna\n\n## Landmarks\n\n### Nations\n1. Nation name\n\n"
        "### Settlements\n1. Settlement name\n\n## Groups\n1. Group name\n\n### Curios\n1. Curios name (Curios Type)\n";
    const std::string out = improveNoteTemplate(*noteTemplateType("Region"), region);
    CHECK(out.find("Description of the") == std::string::npos);
    CHECK(out.find("name") == std::string::npos);
    CHECK(out.find("\n### Groups") != std::string::npos); // under Landmarks, like the other landmarks
    CHECK(out.find("\n## Groups") == std::string::npos);
    CHECK(before(out, "### Settlements", "### Groups"));
    CHECK(before(out, "### Curios", "## Encounters"));

    const std::string landmass =
        "---\ntags:\n  - landmass\n---\n# <% tp.file.title %>\n\n\nMap\n\n# Regions\n\n1. [[]]\n\n"
        "# Groups/Settlements\n\n### Settlements\n1. [[]] \n\n### Groups\n1. [[]]\n\n# History\n";
    const std::string l = improveNoteTemplate(*noteTemplateType("Landmass"), landmass);
    CHECK(l.find("Groups/Settlements") == std::string::npos);
    CHECK(l.find("[[]]") == std::string::npos);
    CHECK(l.find("\nMap\n") == std::string::npos);
    CHECK(before(l, "## Map", "## Regions"));
    CHECK(l.find("## Settlements") != std::string::npos);
    const std::string withMap = restructureNote(
        *noteTemplateType("Landmass"), "---\ntags:\n  - landmass\n---\n# Tegenmar\n\n![[Tegenmar Map.jpg|800]]\n"
                                       "\nThe big one.\n\n# Regions\n");
    CHECK(before(withMap, "The big one.", "## Map\n\n![[Tegenmar Map.jpg|800]]\n\n## Regions"));

    const std::string tech = "---\ntags:\n  - invention-lore\n---\n# <% tp.file.title %>\n\n\n## Lore\n\n```\n```\n\n"
                             "## Discovery\n\n```\n```\n\n## Uses\n\n1.\n";
    const std::string t = improveNoteTemplate(*noteTemplateType("Technology"), tech);
    CHECK(t.find("```") == std::string::npos);
    CHECK(Note::parse(t).getList("tags").front() == "technology"); // its own tag first
    CHECK(Note::parse(t).getList("tags").size() == 2);
}

TEST(note_templates_session) {
    const std::string tpl =
        "---\ndate: <% tp.date.now(\"YYYY-MM-DD\") %>\ngroup:\nsession:\ngame-date-start:\n"
        "game-date-end:\ntags:\n  - dnd/session\n---\n\n> [!abstract] Navigation\n> **Previous:** N/A\n"
        "> **Next:** N/A\n\n## Live Notes\n\n";
    const std::string out = improveNoteTemplate(*noteTemplateType("Session"), tpl);
    CHECK(count(out, "[!abstract]") == 1);
    CHECK(out.find("[!summary]") == std::string::npos);
    CHECK(before(out, "## Recap", "## Live Notes"));
    CHECK(before(out, "## Loot", "## Next time"));
    CHECK(Note::parse(out).has("campaign"));
    CHECK(Note::parse(out).has("location"));

    // A session note made from it: no template mark, the recap fills the empty section.
    const std::string made = sessionNoteFromTemplate(out, "2026-12-22", "Party", 4, "2026-12-15");
    CHECK(!Note::parse(made).has("dnd-toolbox-template"));
    CHECK(made.find("**Previous:** [[2026-12-15]]") != std::string::npos);
    const std::string recapped = noteWithRecap(made, "They found the bell.");
    CHECK(count(recapped, "## Recap") == 1);
    CHECK(noteRecap(recapped) == "They found the bell.");
    CHECK(before(recapped, "They found the bell.", "## Live Notes"));
}

TEST(note_templates_apply_drops_mark) {
    const std::string tpl = "---\ntags:\n  - npc\nrace:\ndnd-toolbox-template: 1\n---\n# <% tp.file.title %>\n";
    const std::string made = applyTemplate(tpl, "Hugo", "2026-12-22");
    CHECK(!Note::parse(made).has("dnd-toolbox-template"));
    CHECK(Note::parse(made).has("race"));
    CHECK(made.find("# Hugo") != std::string::npos);
}

TEST(note_templates_restructure_note) {
    const std::string note = "---\ntags:\n  - god\n---\n# Aeor\n\nThe sky father.\n\n## Lore\n\nAeor raised the "
                             "mountains.\n\n## Followers\n\n- \n\n## Faith\n\nPray at dawn.\n";
    const std::string out = restructureNote(*noteTemplateType("God"), note);
    CHECK(!Note::parse(out).has("dnd-toolbox-template"));
    CHECK(Note::parse(out).has("domains"));
    CHECK(before(out, "# Aeor", "> [!summary] Quick reference"));
    CHECK(before(out, "> **Worshipped by:** ", "The sky father."));
    CHECK(out.find("Aeor raised the mountains.") != std::string::npos);
    CHECK(before(out, "Pray at dawn.", "## Followers")); // Faith comes before Followers in the template
    CHECK(out.find("\n- \n") == std::string::npos);
    CHECK(restructureNote(*noteTemplateType("God"), out) == out);
}

TEST(note_templates_clear_fills) {
    namespace fs = std::filesystem;
    const std::string root = "test_note_template_fills";
    fs::remove_all(root);
    const auto write = [&root](const std::string& rel, const std::string& text) {
        fs::create_directories(fs::path(root + "/" + rel).parent_path());
        std::ofstream(root + "/" + rel) << text;
    };
    write("Places/Tegenmar/Tegenmar.md", "---\ntags:\n  - landmass\n---\n");
    write("Places/Tegenmar/Regions/Orenia.md", "---\ntags:\n  - region\nlandmass:\n---\n");
    write("Places/Tegenmar/Nations/Adria.md", "---\ntags:\n  - nation\n---\n");
    write("Places/Tegenmar/Nations/Adria/Arcas.md", "---\ntags:\n  - settlement\nnation:\n---\n");
    write("Places/Tegenmar/Nations/Adria/Fairfield.md", "---\ntags:\n  - settlement\nnation: Elsewhere\n---\n");
    write("Places/Tegenmar/Settlements/Port/Port.md", "---\ntags:\n  - settlement\n---\n");
    write("Places/Tegenmar/Settlements/Port/Buildings/Inn.md", "---\ntags:\n  - building\n---\n");
    write("Places/Tegenmar/Settlements/Port/Districts/Docks.md", "---\ntags:\n  - district\n---\n");
    write("Places/Tegenmar/Landmarks/Tower.md", "---\ntags:\n  - landmark\n---\n");
    write("Places/Tegenmar/Natural Features/Elm.md", "---\ntags:\n  - natural-feature\n---\n");
    write("Groups/Guild.md", "---\ntags:\n  - group\n---\n## History\n[[Tegenmar]]\n## Locations\n1. [[Orenia]]\n"
                             "2. [[Adria]]\n");
    write("Groups/Loners.md", "---\ntags:\n  - group\n---\n## History\n[[Adria]]\n## Locations\n");
    write("Tech/Fields/Magic.md", "---\ntags:\n  - field\n---\n");
    write("Tech/Relay.md", "---\ntags:\n  - technology\n---\nBuilt with [[Orenia]] by [[Magic]] means.\n");
    write("Sessions/2026-07-12.md", "---\ndate: {{date}}\ntags:\n  - dnd/session\n---\n");
    write("Sessions/2026-07-26.md", "---\ndate: 2026-07-27\ntags:\n  - dnd/session\n---\n");
    write("Sessions/Kickoff.md", "---\ndate:\ntags:\n  - dnd/session\n---\n");
    VaultIndex vault;
    CHECK(vault.open(root));
    const auto fills = [&](const std::string& path, const char* type) {
        return clearPropertyFills(vault, *vault.find(path), *noteTemplateType(type), *vault.text(path));
    };
    using Fills = std::vector<std::pair<std::string, std::string>>;
    CHECK(fills("Places/Tegenmar/Regions/Orenia.md", "Region") == Fills({{"landmass", "[[Tegenmar]]"}}));
    CHECK(fills("Places/Tegenmar/Nations/Adria.md", "Nation") == Fills({{"landmass", "[[Tegenmar]]"}}));
    CHECK(fills("Places/Tegenmar/Nations/Adria/Arcas.md", "Settlement") == Fills({{"nation", "[[Adria]]"}}));
    CHECK(fills("Places/Tegenmar/Nations/Adria/Fairfield.md", "Settlement").empty()); // already set: kept
    CHECK(fills("Groups/Guild.md", "Group") == Fills({{"nation", "[[Adria]]"}}));     // under Locations only
    CHECK(fills("Places/Tegenmar/Settlements/Port/Buildings/Inn.md", "Building") ==
          Fills({{"settlement", "[[Port]]"}}));
    CHECK(fills("Places/Tegenmar/Settlements/Port/Districts/Docks.md", "District") ==
          Fills({{"settlement", "[[Port]]"}}));
    CHECK(fills("Places/Tegenmar/Landmarks/Tower.md", "Landmark") == Fills({{"landmass", "[[Tegenmar]]"}}));
    CHECK(fills("Places/Tegenmar/Natural Features/Elm.md", "Natural feature") == Fills({{"landmass", "[[Tegenmar]]"}}));
    CHECK(fills("Groups/Loners.md", "Group").empty());
    CHECK(fills("Tech/Relay.md", "Technology") == Fills({{"field", "[[Magic]]"}}));
    CHECK(fills("Sessions/2026-07-12.md", "Session") == Fills({{"date", "2026-07-12"}}));
    CHECK(fills("Sessions/2026-07-26.md", "Session").empty()); // a real date stays
    CHECK(fills("Sessions/Kickoff.md", "Session").empty());    // not named by a date
    CHECK(fills("Tech/Fields/Magic.md", "God").empty());       // nothing to fill for other types
    vault.close();
    fs::remove_all(root);
}

#include "core/tag_index.h"
#include "core/vault.h"
#include "test_framework.h"

#include <filesystem>
#include <fstream>

using namespace dnd;

namespace {
namespace fs = std::filesystem;
void write(const std::string& root, const std::string& rel, const std::string& text) {
    fs::create_directories(fs::path(root + "/" + rel).parent_path());
    std::ofstream(root + "/" + rel) << text;
}
bool before(const std::string& text, const std::string& a, const std::string& b) {
    const auto x = text.find(a), y = text.find(b);
    return x != std::string::npos && y != std::string::npos && x < y;
}
} // namespace

TEST(tag_index_collect) {
    const std::string root = "test_tag_index";
    fs::remove_all(root);
    write(root, "Templates/Template, God.md", "---\ntags:\n  - god\n---\n");
    write(root, "Gods/Aeor.md", "---\ntags:\n  - god\n  - HUB\n---\nColor #C64B8C and #inline.\n");
    write(root, "Gods/Ao.md", "---\ntags:\n  - god\n---\n");
    write(root, "Hub.md", "---\ntags: [hub]\n---\n");
    write(root, "Routes/A-B.md", "---\ntags:\n  - route\n  - dnd-toolbox/route\n---\n");
    write(root, "Tags.md", "---\ntags:\n  - god\n---\n");
    VaultIndex vault;
    CHECK(vault.open(root));
    const VaultTags tags = collectVaultTags(vault);
    CHECK(tags.counts.at("god") == 2); // not the template, not Tags.md
    CHECK(tags.counts.at("hub") == 2); // "HUB" and "hub" are one tag
    CHECK(tags.spelling.count("hub") == 1);
    CHECK(tags.counts.count("c64b8c") == 0); // #tags in the text are left out
    CHECK(tags.counts.count("inline") == 0);
    CHECK(tags.templates.at("god") == "Template, God");
    vault.close();
    fs::remove_all(root);
}

TEST(tag_index_text) {
    VaultTags tags;
    tags.counts = {{"god", 14}, {"utility", 8}, {"dnd-toolbox/route", 9}, {"zeta", 1}};
    tags.spelling = {
        {"god", "god"}, {"utility", "utility"}, {"dnd-toolbox/route", "dnd-toolbox/route"}, {"zeta", "Zeta"}};
    tags.templates = {{"god", "Template, God"}};
    const std::string made = tagIndexText("", tags, false);
    CHECK(made.rfind("# Tags\n", 0) == 0);
    CHECK(before(made, "## Note types\n\n### god", "## Other tags"));
    CHECK(before(made, "## Other tags", "### utility"));
    CHECK(before(made, "### utility", "## DnD Toolbox tags\n\n### dnd-toolbox/route"));
    CHECK(made.find("A deity or divine power.") != std::string::npos);
    CHECK(made.find("**Template:** [[Template, God]] \xc2\xb7 **Notes:** 14") != std::string::npos);
    CHECK(made.find("> [!example]- Notes tagged `god`\n> ```query\n> tag:#god\n> ```") != std::string::npos);
    CHECK(made.find("### Zeta\n\n**Notes:** 1\n") != std::string::npos); // no suggested meaning: left empty
    CHECK(tagsMissingFromIndex(made, tags).empty());
    VaultTags withCreature = tags;
    withCreature.templates["creature"] = "Template, Creature"; // a type with no notes yet
    CHECK(tagsMissingFromIndex(made, withCreature) == std::vector<std::string>({"creature"}));
    CHECK(tagIndexText(made, withCreature, true)
              .find("### creature\n\nA monster or beast of the world.\n\n"
                    "**Template:** [[Template, Creature]] \xc2\xb7 **Notes:** 0 "
                    "(unused)") != std::string::npos);

    // The user's meanings and intro stay; counts follow the vault; unused tags stay with 0.
    std::string edited = made;
    edited.replace(edited.find("A deity or divine power."), 24, "The gods of Sagar.\nOld and new.");
    edited.replace(edited.find("Every tag in this vault"), 23, "My own intro");
    VaultTags later = tags;
    later.counts.erase("utility");
    later.counts["god"] = 15;
    later.counts["newtag"] = 2;
    later.spelling["newtag"] = "newtag";
    const std::string refreshed = tagIndexText(edited, later, false);
    CHECK(refreshed.find("The gods of Sagar.\nOld and new.\n\n**Template:**") != std::string::npos);
    CHECK(refreshed.find("My own intro") != std::string::npos);
    CHECK(refreshed.find("**Notes:** 15") != std::string::npos);
    CHECK(refreshed.find("### utility") != std::string::npos);
    CHECK(refreshed.find("**Notes:** 0 (unused)") != std::string::npos);
    CHECK(refreshed.find("newtag") == std::string::npos); // only added when asked
    CHECK(tagsMissingFromIndex(refreshed, later) == std::vector<std::string>({"newtag"}));
    const std::string added = tagIndexText(refreshed, later, true);
    CHECK(before(added, "### newtag", "## DnD Toolbox tags"));
    CHECK(tagIndexText(added, later, true) == added); // stable
}

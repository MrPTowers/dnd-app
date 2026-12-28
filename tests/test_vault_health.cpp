#include "test_framework.h"

#include "core/note.h"
#include "core/vault_health.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
const char* kSettlementTemplate =
    "---\ntags:\n  - settlement\ntype:\nnation:\npopulation:\n---\n# <% tp.file.title %>\n\n## Description\n\n"
    "## Places\n\n## People\n";

void write(const std::string& root, const std::string& rel, const std::string& text) {
    fs::create_directories(fs::path(root + "/" + rel).parent_path());
    std::ofstream(root + "/" + rel) << text;
}

int count(const std::vector<dnd::HealthIssue>& issues, dnd::HealthKind kind) {
    return static_cast<int>(
        std::count_if(issues.begin(), issues.end(), [kind](const dnd::HealthIssue& i) { return i.kind == kind; }));
}

const dnd::HealthIssue* find(const std::vector<dnd::HealthIssue>& issues, dnd::HealthKind kind,
                             const std::string& path) {
    for (const auto& i : issues)
        if (i.kind == kind && i.path == path) return &i;
    return nullptr;
}
} // namespace

TEST(vault_health_check) {
    const std::string root = "test_vault_health";
    fs::remove_all(root);
    write(root, "Templates/Template, Settlement.md", kSettlementTemplate);
    write(root, "Cities/Annabar.md",
          "---\ntags:\n  - settlement\ntype: city\nnation: Tegenmar\npopulation: 9000\n---\n## Description\n\n"
          "## Places\n\n## People\n\n[[Eastbridge]] and [[Nowhere]] and ![[map.png]] and [[]]\n");
    write(root, "Cities/Eastbridge.md", "---\ntags:\n  - settlement\n---\n## Description\nA bridge.\n");
    write(root, "Cities/Westwatch.md",
          "---\ntags:\n  - settlement\ntype:\nnation:\npopulation:\n---\n"
          "## Description\n## Places\n## People\n");
    write(root, "Cities/Oldmoor.md", "# Oldmoor\nForgotten tag.\n");
    write(root, "Cities/Cities.md", "# Index of cities\n"); // the folder's own index note
    write(root, "Other/Eastbridge.md", "# Another Eastbridge\n");
    write(root, "Campaigns/A/Campaign.md", "# A\n");
    write(root, "Campaigns/B/Campaign.md", "# B\n"); // expected per campaign
    write(root, "Sessions/2026-07-12.md", "---\ndate: {{date}}\ntags:\n  - dnd/session\n---\n");
    write(root, "Campaigns/A/DnD Toolbox/Schedule.md", "[[Missing too]]\n"); // the app's own data
    dnd::VaultIndex vault;
    CHECK(vault.open(root));
    const auto issues = dnd::checkVaultHealth(vault);

    const auto* east = find(issues, dnd::HealthKind::Template, "Cities/Eastbridge.md");
    CHECK(east && east->templatePath == "Templates/Template, Settlement.md");
    CHECK(east &&
          east->missing == std::vector<std::string>({"property: type", "property: nation", "property: population",
                                                     "section: Places", "section: People"}));
    CHECK(!find(issues, dnd::HealthKind::Template, "Cities/Annabar.md"));
    CHECK(!find(issues, dnd::HealthKind::Template, "Cities/Westwatch.md"));
    const auto* old = find(issues, dnd::HealthKind::MissingTag, "Cities/Oldmoor.md");
    CHECK(old && old->tag == "settlement" && old->fixable());
    CHECK(!find(issues, dnd::HealthKind::MissingTag, "Cities/Cities.md"));
    const auto* links = find(issues, dnd::HealthKind::BrokenLink, "Cities/Annabar.md");
    CHECK(links && links->missing == std::vector<std::string>({"Nowhere", "map.png"}));
    CHECK(count(issues, dnd::HealthKind::BrokenLink) == 1);
    CHECK(count(issues, dnd::HealthKind::SameName) == 2);
    const auto* same = find(issues, dnd::HealthKind::SameName, "Other/Eastbridge.md");
    CHECK(same && same->others == std::vector<std::string>({"Cities/Eastbridge.md"}) && !same->fixable());
    const auto* leftover = find(issues, dnd::HealthKind::TemplateText, "Sessions/2026-07-12.md");
    CHECK(leftover && leftover->missing == std::vector<std::string>({"{{date}}"}));
    CHECK(count(issues, dnd::HealthKind::TemplateText) == 1); // not the template itself
    fs::remove_all(root);
}

TEST(vault_health_fix) {
    const std::string note = "---\ntags:\n  - settlement\nnation: Tegenmar\n---\n## description\nA bridge.\n";
    const std::string fixed = dnd::fixNoteHealth(note, kSettlementTemplate, "");
    const auto parsed = dnd::Note::parse(fixed);
    CHECK(parsed.get("nation", "") == "Tegenmar" && parsed.has("type") && parsed.has("population"));
    CHECK(fixed.find("A bridge.") != std::string::npos);
    CHECK(fixed.find("## Description") == std::string::npos); // "description" is already there
    CHECK(fixed.find("## Places") < fixed.find("## People"));
    CHECK(dnd::fixNoteHealth(fixed, kSettlementTemplate, "") == fixed); // nothing left to add
    // A missing tag is added to the tags already there.
    const std::string tagged =
        dnd::fixNoteHealth("---\ntags:\n  - lore\n---\nText\n", kSettlementTemplate, "settlement");
    CHECK((dnd::Note::parse(tagged).tags() == std::vector<std::string>{"lore", "settlement"}));
    const std::string untagged = dnd::fixNoteHealth("Text only\n", kSettlementTemplate, "settlement");
    CHECK((dnd::Note::parse(untagged).tags() == std::vector<std::string>{"settlement"}));
    CHECK(untagged.find("Text only") != std::string::npos);
}

TEST(vault_health_shops_as_buildings) {
    const std::string root = "test_vault_health_shops";
    fs::remove_all(root);
    write(root, "Templates/Template, Building.md", "---\ntags:\n  - building\nowner:\n---\n## Rooms\n");
    const std::string building = "---\ntags:\n  - building\nowner:\n---\n## Rooms\n";
    for (const char* name : {"Inn", "Mill", "Hall"})
        write(root, std::string("Port/Buildings/") + name + ".md", building);
    write(root, "Port/Buildings/Smithy.md", "---\ntags:\n  - shop\n  - building\n---\n## Stock\n");
    dnd::VaultIndex vault;
    CHECK(vault.open(root));
    for (const auto& i : dnd::checkVaultHealth(vault)) CHECK(i.path != "Port/Buildings/Smithy.md");
    fs::remove_all(root);
}

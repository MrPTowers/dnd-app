#include "test_framework.h"

#include "core/calendar.h"
#include "core/campaign.h"
#include "core/storage.h"
#include "core/tag_index.h"
#include "core/vault.h"
#include "core/vault_template.h"
#include "core/world_homebrew.h"
#include "core/zip_file.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using dnd::VaultPart;

namespace {
void write(const fs::path& path, const std::string& text) {
    if (path.has_parent_path()) fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
std::string tagged(const std::string& tag) { return "---\ntags:\n  - " + tag + "\n---\nSecret lore\n"; }

std::string sourceVault() {
    const fs::path root = "test_vault_template_from";
    fs::remove_all(root);
    write(root / ".obsidian/app.json", R"({"attachmentFolderPath": "Sagar/Pictures", "other": "Sagar"})");
    write(root / ".obsidian/workspace.json", "{}");
    write(root / ".obsidian/sync.json", "{\"token\": 1}");
    write(root / ".obsidian/community-plugins.json", "[\"x\"]");
    write(root / ".obsidian/snippets/look.css", "a{}");
    write(root / ".obsidian/plugins/tool/data.json", "{\"key\": \"abc\"}");
    write(root / ".obsidian/plugins/tool/main.js", "code");
    write(root / "Templates/Template, NPC.md", tagged("npc"));
    write(root / "Tags.md", "# Tags\n\n## Note types\n\n### npc\nSomebody of the isles\n");
    write(root / "Rules/House.md", tagged("utility"));
    write(root / "Sagar/Lore/Calendar.md",
          "# Celecian\n## Seasons\n1. Winter\n2. Summer\n## Months\n1. Celis (Celica month) *** Win\n2. Kholm Sum\n28 "
          "days "
          "each\n## Days\n2 day weeks\n1. Firstday\n2. \n## Holidays\n- Celis 14: Festival\n");
    write(root / "Sagar/Lore/Tegenmar.md", tagged("region"));
    write(root / "Sagar/Lore/Vishnar.md", tagged("region"));
    write(root / "Sagar/Characters/NPCs/Tegenmar/Ada.md", tagged("npc"));
    write(root / "Sagar/Characters/NPCs/Vishnar/Deep/Bo.md", tagged("npc"));
    write(root / "Sagar/Characters/NPCs/Elsewhere/Cy.md", tagged("npc"));
    write(root / "Sagar/Campaigns/One/Session Prep.md", "secret");
    write(root / "Sagar/Music.md", "## Calm\n");
    auto brew = dnd::WorldHomebrew::fresh("Sagar");
    brew.put("item", {{"name", "Bell"}});
    write(root / "Sagar/DnD Toolbox/Homebrew.json", brew.dump());
    write(root / "Other/Campaigns/Two/x.md", "");
    write(root / "Other/People/Di.md", tagged("npc"));
    return root.u8string();
}
const dnd::TemplateFolder* folder(const dnd::VaultTemplate& t, const std::string& path) {
    for (const auto& f : t.folders)
        if (f.path == path) return &f;
    return nullptr;
}
std::string read(const std::string& path) { return dnd::readFile(path).value_or("(none)"); }
} // namespace

TEST(vault_template_of_a_vault) {
    std::string error;
    const auto t = dnd::templateFromVault(sourceVault(), "Sagar", &error);
    CHECK(t.has_value());
    if (!t) return;
    CHECK(t->parts().size() == static_cast<std::size_t>(dnd::kVaultParts));
    // Folders: the world's own, without campaigns, app data or the other world; places start unticked.
    CHECK(folder(*t, "Rules") && !folder(*t, "Rules")->inWorld);
    CHECK(folder(*t, "Characters/NPCs") && folder(*t, "Characters/NPCs")->inWorld &&
          folder(*t, "Characters/NPCs")->ticked);
    CHECK(folder(*t, "Characters/NPCs/Tegenmar") && !folder(*t, "Characters/NPCs/Tegenmar")->ticked);
    CHECK(folder(*t, "Characters/NPCs/Vishnar/Deep") && !folder(*t, "Characters/NPCs/Vishnar/Deep")->ticked);
    CHECK(folder(*t, "Characters/NPCs/Elsewhere") && !folder(*t, "Characters/NPCs/Elsewhere")->ticked);
    for (const char* out : {"Sagar", "Campaigns", "DnD Toolbox", "Other", "Other/People", "Templates", ".obsidian"})
        CHECK(!folder(*t, out));
    // None of the notes, and only the settings a template can have.
    for (const auto& f : t->files) {
        CHECK(f.part == VaultPart::NoteTemplates || f.data.find("ecret") == std::string::npos);
        for (const char* out : {"workspace", "sync.json", "main.js", "community-plugins"})
            CHECK(f.path.find(out) == std::string::npos);
        if (f.path == ".obsidian/app.json") CHECK(f.data.find("Sagar/") == std::string::npos);
        if (f.part == VaultPart::Tags) CHECK(f.data.find("Somebody of the isles") != std::string::npos);
        if (f.part == VaultPart::Calendar) {
            const auto c = dnd::parseCalendarNote(f.data);
            CHECK(c.months.size() == 2 && c.months[0].name == "Celis" && c.months[0].season == "Winter");
            CHECK(c.months[1].days == 28 && c.months[1].season == "Summer");
            CHECK(c.weekdays.size() == 2 && c.weekdays[0] == "Firstday");
            CHECK(c.holidays.empty());
        }
    }
    CHECK(!dnd::templateFromVault("test_no_such_vault", "", &error) && !error.empty());
}

TEST(vault_template_file_and_new_vault) {
    const auto t = dnd::templateFromVault(sourceVault(), "Sagar");
    CHECK(t.has_value());
    if (!t) return;
    const std::string file = "test_template.dndvault";
    std::string error;
    auto keep = t->parts();
    keep.erase(VaultPart::PluginSettings);
    CHECK(dnd::saveVaultTemplate(file, t->only(keep), &error));
    const auto back = dnd::loadVaultTemplate(file, &error);
    CHECK(back.has_value());
    if (!back) return;
    CHECK(back->name == "test_vault_template_from" && back->worldFolders);
    CHECK(!back->has(VaultPart::PluginSettings) && !folder(*back, "Characters/NPCs/Tegenmar"));
    CHECK(back->files.size() == t->only(keep).files.size());

    // Into a folder that has files: they stay as they are.
    const std::string to = fs::absolute("test_vault_template_to").u8string();
    fs::remove_all(to);
    write(fs::path(to) / "Tags.md", "mine");
    write(fs::path(to) / "Old/Notes.md", "old");
    dnd::NewVault spec;
    spec.folder = to;
    spec.from = *back;
    spec.parts = back->parts();
    spec.world.name = "New \"Isle\"";
    CHECK(!dnd::createVault(spec, &error));             // not a folder name
    CHECK(!fs::exists(to + std::string("/.obsidian"))); // and nothing was made
    spec.world.name = "Old";                            // that folder is taken
    CHECK(!dnd::createVault(spec, &error) && !fs::exists(to + "/Templates"));
    spec.world.name = "Vey";
    CHECK(dnd::createVault(spec, &error));
    CHECK(dnd::isObsidianVault(to));
    CHECK(read(to + "/Tags.md") == "mine" && read(to + "/Old/Notes.md") == "old");
    CHECK(read(to + "/.obsidian/app.json").find("Vey/Pictures") != std::string::npos);
    CHECK(read(to + "/.obsidian/app.json").find("<World>") == std::string::npos);
    CHECK(fs::is_directory(to + "/Vey/Characters/NPCs") && fs::is_directory(to + "/Vey/Campaigns"));
    CHECK(fs::is_directory(to + "/Rules") && !fs::exists(to + "/Vey/World Lore"));
    CHECK(!fs::exists(to + "/Sagar") && !fs::exists(to + "/.obsidian/plugins"));
    CHECK(fs::exists(to + "/Vey/Music.md") && fs::exists(to + "/Recommended Plugins.md"));
    const auto c = dnd::parseCalendarNote(read(to + "/Vey/Vey Calendar.md"));
    CHECK(c.name == "Vey Calendar" && c.months.size() == 2);
    CHECK(dnd::WorldHomebrew::parse(read(to + "/Vey/DnD Toolbox/Homebrew.json"), "Vey").find("item", "Bell") == 0);
    // Not again, and not inside it.
    CHECK(!dnd::createVault(spec, &error) && error.find("vault already") != std::string::npos);
    spec.folder = to + "/Old/Deeper";
    CHECK(!dnd::createVault(spec, &error) && !fs::exists(spec.folder));
}

TEST(starter_vault) {
    const auto t = dnd::starterTemplate();
    const std::string to = fs::absolute("test_vault_starter/Fresh one").u8string();
    fs::remove_all("test_vault_starter");
    dnd::NewVault spec;
    spec.folder = to;
    spec.from = t;
    spec.parts = t.parts();
    spec.world.name = "Vey";
    spec.world.withCalendar = true;
    std::string error;
    CHECK(dnd::createVault(spec, &error));
    dnd::VaultIndex vault;
    CHECK(vault.open(to));
    for (const char* n : {"Template, NPC", "Template, PC", "Template, Settlement", "Template, Session", "Vey Calendar",
                          "Vey Timeline", "Recommended Plugins"})
        CHECK(vault.resolve(n) != nullptr);
    CHECK(fs::is_directory(fs::u8path(to) / "Vey/World Lore/Creatures"));
    const auto tags = dnd::collectVaultTags(vault);
    const std::string index = read(to + "/Tags.md");
    CHECK(index.find("### npc") != std::string::npos && index.find("### settlement") != std::string::npos);
    CHECK(dnd::tagsMissingFromIndex(index, tags).empty()); // Vault health has nothing to say about it
}

TEST(vault_template_from_others) {
    // Whatever a file says, only what a template can have comes in.
    const std::string file = "test_template_evil.dndvault";
    {
        dnd::ZipWriter zip(file);
        zip.add("template.json", R"({"dnd-toolbox-vault-template": 1, "name": 5, "folders": [
            {"path": "../Out"}, {"path": "/abs"}, {"path": "C:/x"}, {"path": "Good"}, {"path": ".git/hooks"}, 7]})");
        zip.add("settings/../../../evil.json", "x");
        zip.add("settings/.obsidian/plugins/x/main.js", "x");
        zip.add("settings/.obsidian/community-plugins.json", "x");
        zip.add("plugin-settings/.obsidian/plugins/../data.json", "x");
        zip.add("note-templates/Templates/run.js", "x");
        zip.add("note-templates/Templates\\..\\..\\x.md", "x");
        zip.add("tags/Other.md", "x");
        zip.add("other/Tags.md", "x");
        zip.add("tags/Tags.md", "good");
        CHECK(zip.finish());
    }
    std::string error;
    const auto t = dnd::loadVaultTemplate(file, &error);
    CHECK(t.has_value());
    if (!t) return;
    CHECK(t->folders.size() == 1 && t->folders[0].path == "Good");
    CHECK(t->files.size() == 1 && t->files[0].data == "good");
    write("test_not_a_template.dndvault", "hello");
    CHECK(!dnd::loadVaultTemplate("test_not_a_template.dndvault", &error) && !error.empty());
    {
        dnd::ZipWriter zip("test_template_newer.dndvault");
        zip.add("template.json", R"({"dnd-toolbox-vault-template": 2})");
        CHECK(zip.finish());
    }
    CHECK(!dnd::loadVaultTemplate("test_template_newer.dndvault", &error) && error.find("newer") != std::string::npos);
}

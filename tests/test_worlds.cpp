#include "test_framework.h"

#include "core/calendar.h"
#include "core/campaign.h"
#include "core/folder_layout.h"
#include "core/new_campaign.h"
#include "core/new_world.h"
#include "core/note.h"
#include "core/reorganize.h"
#include "core/storage.h"
#include "core/timeline.h"
#include "core/vault.h"
#include "core/world_homebrew.h"
#include "core/world_settings.h"
#include "core/worlds.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
const char* const kNpc = "---\ntags:\n  - npc\n---\n";

// Two worlds: Old has most notes and the plainly named calendar; New is small. Rules belong to neither.
std::string twoWorlds() {
    const std::string root = "test_vault_two_worlds";
    fs::remove_all(root);
    fs::create_directories(fs::path(root) / ".obsidian");
    write(fs::path(root) / "Old/Lore/Calendar.md", "## Months\n1. Frost\n2. Thaw\n");
    write(fs::path(root) / "Old/Lore/Timeline.md", "## Then\n");
    write(fs::path(root) / "Old/Music.md", "old");
    for (const char* n : {"A", "B", "C", "D", "E", "F"})
        write(fs::path(root) / "Old/People" / (std::string(n) + ".md"), kNpc);
    write(fs::path(root) / "Old/Campaigns/First/Session Prep.md", "");
    write(fs::path(root) / "New/New Calendar.md", "## Months\n1. Sowing\n");
    write(fs::path(root) / "New/New Timeline.md", "## Now\n");
    for (const char* n : {"X", "Y"}) write(fs::path(root) / "New/Folk/Town" / (std::string(n) + ".md"), kNpc);
    fs::create_directories(fs::path(root) / "New/Campaigns");
    write(fs::path(root) / "Rules/House.md", "rules");
    write(fs::path(root) / "Templates/NPC.md", kNpc);
    return root;
}
} // namespace

TEST(worlds_of_a_vault) {
    const std::string root = twoWorlds();
    std::vector<std::string> places;
    const auto campaigns = dnd::findCampaignFolders(root, &places);
    CHECK(campaigns == std::vector<std::string>{"Old/Campaigns/First"});
    const auto worlds = dnd::worldsOf(places);
    CHECK((worlds == std::vector<std::string>{"New", "Old"})); // New has no campaign yet
    CHECK((dnd::worldsOf({"A/Campaigns", "A/Past/Campaigns", "A B/Campaigns", "Campaigns"}) ==
           std::vector<std::string>{"", "A", "A B"}));
}

TEST(world_scope) {
    const dnd::WorldScope s{"New", {"New", "Newer", "Old"}};
    CHECK(s.several());
    CHECK(s.has("New/Z.md") && s.inside("New/Z.md"));
    CHECK(s.has("Rules/House.md") && !s.inside("Rules/House.md"));
    CHECK(!s.has("Old/Lore/Calendar.md") && !s.has("Old"));
    CHECK(!s.has("Newer/Z.md"));
    CHECK(s.has("Older notes/A.md"));
    // Campaigns at the vault's top: that world is everything outside the other worlds.
    const dnd::WorldScope top{"", {"", "Old"}};
    CHECK(top.inside("Rules/House.md") && !top.has("Old/A.md"));
    const dnd::WorldScope any;
    CHECK(!any.several() && any.has("Old/A.md"));
}

TEST(each_world_has_its_own_notes) {
    dnd::VaultIndex vault;
    CHECK(vault.open(twoWorlds()));
    const auto path = [](const dnd::VaultNote* n) { return n ? n->path : std::string("none"); };
    const dnd::WorldScope old{"Old", {"New", "Old"}}, fresh{"New", {"New", "Old"}},
        third{"Third", {"New", "Old", "Third"}};
    CHECK(path(dnd::worldCalendarNote(vault, old)) == "Old/Lore/Calendar.md");
    CHECK(path(dnd::worldCalendarNote(vault, fresh)) == "New/New Calendar.md");
    CHECK(path(dnd::worldCalendarNote(vault, third)) == "none"); // never another world's
    CHECK(path(dnd::worldTimelineNote(vault, old, "Old/Lore/Calendar.md")) == "Old/Lore/Timeline.md");
    CHECK(path(dnd::worldTimelineNote(vault, fresh, "New/New Calendar.md")) == "New/New Timeline.md");
    CHECK(path(dnd::worldTimelineNote(vault, fresh, "")) == "New/New Timeline.md");
    CHECK(path(dnd::worldTimelineNote(vault, third, "")) == "none");
    CHECK(path(dnd::worldNoteCalled(vault, fresh, "Music")) == "Old/Music.md"); // New has none of its own
    // Where new NPCs go is learned from the world's own notes.
    CHECK(dnd::homeFolderFor(vault, "npc", "Old", {}, old) == "Old/People");
    CHECK(dnd::homeFolderFor(vault, "npc", "New", {}, fresh) == "New/Folk/Town");
    CHECK(dnd::folderForTemplate(vault, "Templates/NPC.md") == "Old/People");
    CHECK(dnd::folderForTemplate(vault, "Templates/NPC.md", fresh) == "New/Folk/Town");
}

TEST(tidying_one_world_leaves_the_other) {
    dnd::VaultIndex vault;
    CHECK(vault.open(twoWorlds()));
    dnd::ReorgOptions options;
    options.includedFolders = {"New", "Old", "Rules"};
    options.scope = {"New", {"New", "Old"}};
    for (const auto& m : dnd::planReorganization(vault, options)) {
        CHECK(m.from.rfind("Old/", 0) != 0);
        CHECK(m.to.rfind("Old/", 0) != 0);
    }
}

TEST(new_world_calendar_reads_back) {
    const auto c = dnd::parseCalendarNote(dnd::newCalendarNote("Vey", {13, 28, 6}));
    CHECK(c.name == "Vey Calendar");
    CHECK(c.months.size() == 13);
    CHECK(c.months[0].name == "Month 1" && c.months[12].name == "Month 13");
    CHECK(c.months[0].days == 28 && c.months[0].marks.empty());
    CHECK(c.weekdays.size() == 6 && c.weekdayName(2) == "Day 3");
    // Dates in the "Month 1" and "Month 12" names stay apart.
    dnd::Holiday h;
    CHECK(dnd::parseHolidayDate("Month 12 14", c, h) && h.month == 11 && h.day == 14);
    CHECK(dnd::parseHolidayDate("Month 1 14", c, h) && h.month == 0 && h.day == 14);
    dnd::GameTime now;
    now.year = 3, now.month = 11, now.day = 14;
    const auto line = dnd::parseTimeline(dnd::addTimelineEntry("", c, now, "", "It began"), c);
    CHECK(line.eras.size() == 1 && line.eras[0].dates.size() == 1);
    CHECK(line.eras[0].dates[0].month == 11 && line.eras[0].dates[0].day == 14 && line.eras[0].dates[0].year == 3);
    // Two-word names survive the calendar editor.
    auto named = c;
    named.months[0].name = "High Sun";
    const auto again =
        dnd::parseCalendarNote(dnd::calendarNoteWithMonths(dnd::newCalendarNote("Vey", {13, 28, 6}), named));
    CHECK(again.months.size() == 13 && again.months[0].name == "High Sun" && again.months[1].name == "Month 2");
    // Silly numbers are held to sensible ones.
    CHECK(dnd::parseCalendarNote(dnd::newCalendarNote("V", {0, 0, 0})).months.size() == 1);
}

TEST(new_world_create) {
    const std::string root = twoWorlds();
    auto brew = dnd::WorldHomebrew::fresh("Old");
    brew.put("item", {{"name", "Bell of Tides"}});
    write(fs::path(root) / "Old/DnD Toolbox/Homebrew.json", brew.dump());
    dnd::NewWorld spec;
    spec.name = "Vey";
    spec.withCalendar = true;
    spec.copyHomebrew = true;
    spec.homebrewFrom = "Old";
    std::string error;
    CHECK(dnd::createWorld(root, spec, &error));
    CHECK(error.empty());
    for (const char* f : {"Campaigns", "Characters/NPCs", "World Lore/Creatures", "World Lore/Items",
                          "World Lore/Shops", "Places", "Maps"})
        CHECK(fs::is_directory(fs::path(root) / "Vey" / f));
    CHECK(fs::exists(fs::path(root) / "Vey/Vey Calendar.md") && fs::exists(fs::path(root) / "Vey/Vey Timeline.md"));
    const auto copied = dnd::readFile(root + "/Vey/DnD Toolbox/Homebrew.json");
    CHECK(copied.has_value());
    const auto own = dnd::WorldHomebrew::parse(copied.value_or(""), "Vey");
    CHECK(own.title() == "Vey Homebrew" && own.find("item", "bell of tides") == 0);
    CHECK(own.entries("item")[0]["source"] == own.sourceId());
    CHECK(!dnd::createWorld(root, spec, &error) && !error.empty()); // never over an existing folder
    spec = {};
    spec.name = "Bare";
    CHECK(dnd::createWorld(root, spec));
    CHECK(!fs::exists(fs::path(root) / "Bare/Bare Calendar.md") &&
          !fs::exists(fs::path(root) / "Bare/DnD Toolbox/Homebrew.json"));
    const auto settings = dnd::parseWorldSettings(dnd::readFile(root + "/Bare/DnD Toolbox/World.json").value_or(""));
    CHECK(settings.noteIds && settings.folders == dnd::nestedLayoutRules());
    std::vector<std::string> places;
    dnd::findCampaignFolders(root, &places);
    CHECK((dnd::worldsOf(places) == std::vector<std::string>{"Bare", "New", "Old", "Vey"}));
    for (const char* bad : {"", "Templates", "campaigns", "DnD Toolbox", "A/B", ".x"}) CHECK(!dnd::validWorldName(bad));
}

TEST(first_campaign_of_another_world) {
    const std::string root = twoWorlds();
    const std::string from = "Old/Campaigns/First";
    auto old = dnd::Campaign::open(root, from, true);
    CHECK(old.has_value());
    if (!old) return;
    old->setProperty("folder-npc", "Old/People");
    old->setProperty("folder-session", from + "/Notes");
    dnd::NewCampaign spec;
    spec.parent = "New/Campaigns";
    spec.name = "Second";
    spec.from = from;
    spec.copySettings = true;
    std::string error;
    CHECK(dnd::createCampaign(root, spec, &error) == "New/Campaigns/Second");
    const auto made = dnd::Campaign::open(root, "New/Campaigns/Second", false);
    CHECK(made.has_value());
    if (!made) return;
    CHECK(made->property("folder-npc").empty()); // it points into the old world
    CHECK(made->property("folder-session") == "New/Campaigns/Second/Notes");
}

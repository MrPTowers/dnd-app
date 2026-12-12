#include "test_framework.h"

#include "core/campaign.h"
#include "core/new_campaign.h"
#include "core/note.h"
#include "core/storage.h"

#include <filesystem>

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

namespace fs = std::filesystem;

TEST(new_campaign_names_and_places) {
    CHECK(dnd::campaignsFolderOf("Sagar/Campaigns/The Halting Problem") == "Sagar/Campaigns");
    CHECK(dnd::campaignsFolderOf("Sagar/Campaigns/Arc 1/Part 2") == "Sagar/Campaigns");
    CHECK(dnd::campaignsFolderOf("Games/My Campaign") == "Games");
    CHECK(dnd::campaignsFolderOf("Solo") == "");
    CHECK(dnd::worldNameOf("Sagar/Campaigns") == "Sagar");
    CHECK(dnd::worldNameOf("Games") == "Games");
    CHECK(dnd::validCampaignName("The Halting Problem"));
    std::string why;
    CHECK(!dnd::validCampaignName("", &why) && !why.empty());
    CHECK(!dnd::validCampaignName("A/B", &why) && why.find('/') != std::string::npos);
    CHECK(!dnd::validCampaignName("What?"));
    CHECK(!dnd::validCampaignName(" Padded"));
    CHECK(!dnd::validCampaignName(".hidden"));
    CHECK(!dnd::validCampaignName("Ends."));
}

TEST(new_campaign_create) {
    const std::string vault = "test_vault_new_campaign";
    fs::remove_all(vault);
    fs::copy(std::string(DND_TEST_FIXTURES) + "/vault", vault, fs::copy_options::recursive);
    // The campaign to copy from: settings, macros, player page, a character with a portrait and a player link.
    const std::string from = "World/Campaigns/The Test";
    auto old = dnd::Campaign::open(vault, from, true);
    CHECK(old.has_value());
    old->setProperty("crit", "max-dice");
    old->setProperty("leveling", "milestone");
    old->setProperty("session-group", "TT");
    old->setProperty("folder-npc", from + "/NPCs");
    old->setProperty("folder-shop", "World/Shops");
    const std::string data = old->dataDir();
    dnd::writeFileAtomic(data + "/Dice Macros.md", "| Name | Formula |\n|---|---|\n| Fireball | 8d6 |\n");
    dnd::PlayerPageInfo page{"Old story", "No PvP", "Fridays", "[Discord](https://x)"};
    dnd::writeFileAtomic(data + "/Player page.md", dnd::playerPageText(page));
    fs::create_directories(data + "/Characters/portraits");
    dnd::writeFileAtomic(data + "/Characters/portraits/Leif.jpeg", "JPEG");
    dnd::writeFileAtomic(
        data + "/Characters/Leif.json",
        R"({"format":"dnd-toolbox-character","name":"Leif","portrait":"portraits/Leif.jpeg","playerToken":"secret123"})");
    dnd::writeFileAtomic(data + "/Characters/Oddvar.json", R"({"format":"dnd-toolbox-character","name":"Oddvar"})");

    dnd::NewCampaign spec;
    spec.parent = dnd::campaignsFolderOf(from);
    spec.name = "Sequel";
    spec.from = from;
    spec.copySettings = true;
    spec.characters = {"Leif"};
    spec.gameDate = "357-05-04 14:13";
    std::string error;
    const std::string folder = dnd::createCampaign(vault, spec, &error);
    CHECK(folder == "World/Campaigns/Sequel");
    const fs::path dir = fs::path(vault) / folder;
    CHECK(fs::is_directory(dir / "PCs") && fs::is_directory(dir / "Sessions") && fs::is_directory(dir / "Misc Docs"));
    CHECK(fs::exists(dir / "Session Prep.md") && fs::exists(dir / "Future Plans.md"));
    auto made = dnd::Campaign::open(vault, folder, false);
    CHECK(made && made->property("campaign") == "Sequel" && made->property("game-date") == "357-05-04 14:13");
    CHECK(made->property("crit") == "max-dice" && made->property("leveling") == "milestone");
    CHECK(made->property("session-group").empty());          // its own sessions
    CHECK(made->property("folder-npc") == folder + "/NPCs"); // the old campaign's folder becomes its own
    CHECK(made->property("folder-shop") == "World/Shops");   // the world's stays
    CHECK(dnd::readFile(made->dataDir() + "/Dice Macros.md").value_or("").find("Fireball") != std::string::npos);
    const auto newPage = dnd::parsePlayerPage(dnd::readFile(made->dataDir() + "/Player page.md").value_or(""));
    CHECK(newPage.rules == "No PvP" && newPage.description.empty() && newPage.schedule.empty());
    const auto leif = dnd::readFile(made->dataDir() + "/Characters/Leif.json").value_or("");
    CHECK(leif.find("Leif") != std::string::npos && leif.find("secret123") == std::string::npos); // a new link
    CHECK(fs::exists(fs::path(made->dataDir()) / "Characters/portraits/Leif.jpeg"));
    CHECK(!fs::exists(fs::path(made->dataDir()) / "Characters/Oddvar.json")); // only the chosen ones
    CHECK(made->loadCharacters().size() == 1);
    // The old campaign is untouched; the same name again is refused, and nothing is overwritten.
    CHECK(dnd::readFile(data + "/Characters/Leif.json").value_or("").find("secret123") != std::string::npos);
    CHECK(dnd::createCampaign(vault, spec, &error).empty() && error.find("already") != std::string::npos);
    // Blank: just the layout and Campaign.md.
    dnd::NewCampaign blank;
    blank.parent = "World/Campaigns";
    blank.name = "Fresh";
    CHECK(dnd::createCampaign(vault, blank, &error) == "World/Campaigns/Fresh");
    auto fresh = dnd::Campaign::open(vault, "World/Campaigns/Fresh", false);
    CHECK(fresh && fresh->property("crit").empty() && fresh->loadCharacters().empty());
    CHECK(!fs::exists(fs::path(fresh->dataDir()) / "Dice Macros.md"));
    fs::remove_all(vault);
}

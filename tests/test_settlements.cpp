#include "test_framework.h"

#include "core/settlements.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

TEST(settlements_population_and_size) {
    CHECK(dnd::parsePopulation("9,000") == 9000);
    CHECK(dnd::parsePopulation("~9000") == 9000);
    CHECK(dnd::parsePopulation("9k") == 9000);
    CHECK(dnd::parsePopulation("2.5k") == 2500);
    CHECK(dnd::parsePopulation("about 12 000 souls") == 12000);
    CHECK(dnd::parsePopulation("1.2 million") == 1200000);
    CHECK(dnd::parsePopulation("") == -1 && dnd::parsePopulation("unknown") == -1);
    dnd::SettlementInfo s;
    CHECK(dnd::settlementSize(s) == dnd::Settlement::Town); // nothing set
    s.population = 400;
    CHECK(dnd::settlementSize(s) == dnd::Settlement::Village);
    s.population = 30000;
    CHECK(dnd::settlementSize(s) == dnd::Settlement::Metropolis);
    s.type = "City"; // the type word wins over the number
    CHECK(dnd::settlementSize(s) == dnd::Settlement::City);
    s.type = "fishing village";
    CHECK(dnd::settlementSize(s) == dnd::Settlement::Village);
    s.type = "capital";
    CHECK(dnd::settlementSize(s) == dnd::Settlement::Metropolis);
    s = {"", "Arcas", "city", "Queendom of Adria", "", 9000};
    CHECK(dnd::settlementSummary(s) == "City \xC2\xB7 pop. 9,000 \xC2\xB7 Queendom of Adria");
    CHECK(dnd::settlementSummary({"", "X", "", "", "Coast", -1}) == "Coast");
}

TEST(settlements_from_vault_and_people) {
    const std::string root = "test_settlements";
    fs::remove_all(root);
    auto write = [&](const std::string& rel, const std::string& text) {
        fs::create_directories(fs::path(root + "/" + rel).parent_path());
        std::ofstream(root + "/" + rel) << text;
    };
    write("Templates/Template, Settlement.md", "---\ntags:\n  - settlement\n---\n");
    write("Places/Arcas.md", "---\ntags:\n  - settlement\ntype: city\nnation: \"[[Queendom of Adria]]\"\n"
                             "population: 9k\n---\n");
    write("Places/bogtown.md", "---\ntags:\n  - settlement\ntype: village\n---\n");
    write("People/Medire.md", "---\ntags:\n  - npc\nlocation: \"[[Arcas]]\"\n---\n");
    write("People/Aldo.md", "---\ntags:\n  - npc\nlocation:\n  - \"[[Bogtown]]\"\n  - \"[[Arcas|the city]]\"\n---\n");
    write("People/Nobody.md", "---\ntags:\n  - npc\nlocation: \"[[Elsewhere]]\"\n---\n");
    write("Lore/Arcas history.md", "---\ntags:\n  - lore\nlocation: \"[[Arcas]]\"\n---\n"); // not an NPC
    dnd::VaultIndex vault;
    CHECK(vault.open(root));
    const auto list = dnd::vaultSettlements(vault);
    CHECK(list.size() == 2 && list[0].title == "Arcas" && list[1].title == "bogtown");
    CHECK(list[0].nation == "Queendom of Adria" && list[0].population == 9000);
    CHECK(dnd::findSettlement(list, "BOGTOWN") == &list[1] && dnd::findSettlement(list, "Places/Arcas.md") == &list[0]);
    const auto people = dnd::settlementPeople(vault, "Places/Arcas.md");
    CHECK(people.size() == 2 && people[0]->title == "Aldo" && people[1]->title == "Medire");
    CHECK(dnd::settlementPeople(vault, "Places/bogtown.md").size() == 1);
    fs::remove_all(root);
}

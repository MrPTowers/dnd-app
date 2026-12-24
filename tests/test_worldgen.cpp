#include "test_framework.h"

#include "core/worldgen.h"

#include <sstream>

namespace {
dnd::Monster monster(const char* name, const char* cr, std::vector<std::string> envs) {
    dnd::Monster m;
    m.name = name;
    m.source = "MM";
    m.challenge = cr;
    m.xp = dnd::xpForChallenge(cr);
    m.environments = std::move(envs);
    return m;
}
} // namespace

TEST(worldgen_encounters) {
    const std::vector<dnd::Monster> list = {
        monster("Goblin", "1/4", {"forest", "hill"}), monster("Wolf", "1/4", {"forest", "grassland"}),
        monster("Owlbear", "3", {"forest"}),          monster("Camel", "1/8", {"desert"}),
        monster("Rat Swarm", "1/4", {"any"}),         monster("Dragon", "17", {"mountain"})};
    std::vector<const dnd::Monster*> pool;
    for (const auto& m : list) pool.push_back(&m);
    const auto forest = dnd::monstersForBiome(pool, "forest");
    CHECK(forest.size() == 4); // goblin, wolf, owlbear and the "any" swarm
    dnd::Rng rng(11);
    dnd::EncounterRequest req;
    req.partyLevels = {3, 3, 3, 3};
    req.difficulty = 1; // Medium: 600..899 adjusted XP (an owlbear, or 6 goblins)
    req.biome = "forest";
    for (int i = 0; i < 20; ++i) {
        const auto e = dnd::generateEncounter(pool, req, rng);
        CHECK(!e.groups.empty());
        for (const auto& g : e.groups) CHECK(g.monster->name != "Dragon" && g.monster->name != "Camel");
        CHECK(e.rating.rating == 1);
    }
    // Hard can't be hit with this pool: the closest encounter is returned anyway.
    req.difficulty = 2;
    CHECK(!dnd::generateEncounter(pool, req, rng).groups.empty());
    req.biome = "underwater"; // nobody lives there (the "any" swarm is too weak alone? it still counts)
    const auto wet = dnd::generateEncounter(pool, req, rng);
    for (const auto& g : wet.groups) CHECK(g.monster->name == "Rat Swarm");
    req.partyLevels.clear();
    CHECK(dnd::generateEncounter(pool, req, rng).groups.empty());
}

TEST(worldgen_weather) {
    dnd::Rng rng(3);
    auto w = dnd::startWeather("Arctic", "Winter", rng);
    CHECK(w.temperature <= 1);
    for (int day = 0; day < 60; ++day) {
        const auto next = dnd::nextWeather(w, "Arctic", "Winter", rng);
        CHECK(std::abs(next.temperature - w.temperature) <= 1); // changes gradually
        CHECK(next.temperature >= 0 && next.temperature <= 6 && next.wind >= 0 && next.wind <= 3);
        w = next;
    }
    dnd::Weather storm;
    storm.temperature = 3;
    storm.wind = 3;
    storm.precipitation = 3;
    CHECK(storm.summary() == "Mild, gale, thunderstorm");
    CHECK(storm.effects().size() >= 3);
    // Every level of rain and snow is named.
    const char* rain[] = {"no rain", "light rain", "heavy rain", "thunderstorm"};
    const char* snow[] = {"no snow", "light snow", "heavy snow", "blizzard"};
    for (int level = 0; level <= 3; ++level) {
        dnd::Weather day;
        day.precipitation = level;
        CHECK(day.summary() == std::string("Mild, light wind, ") + rain[level]);
        day.temperature = 1;
        CHECK(day.summary() == std::string("Cold, light wind, ") + snow[level]);
    }
    dnd::Weather calm;
    CHECK(calm.effects().size() == 1);
    // Monsoon is wetter than summer in the tropics.
    int monsoonRain = 0, summerRain = 0;
    for (int i = 0; i < 300; ++i) {
        monsoonRain += dnd::startWeather("Tropical", "Monsoon", rng).precipitation > 0;
        summerRain += dnd::startWeather("Desert", "Summer", rng).precipitation > 0;
    }
    CHECK(monsoonRain > summerRain * 5);
}

TEST(worldgen_names_and_hooks) {
    std::istringstream in("# c\n[tavern adjective]\nPrancing\n[tavern noun]\nPony\n[settlement prefix]\nAsh\n"
                          "[settlement suffix]\nford\n[hook patron]\nA merchant\n[hook task]\nneeds help\n"
                          "[hook twist]\nbut lies\n");
    const auto lists = dnd::parseWorldLists(in);
    dnd::Rng rng(1);
    CHECK(dnd::tavernName(lists, rng) == "The Prancing Pony");
    CHECK(dnd::settlementName(lists, rng) == "Ashford");
    CHECK(dnd::plotHook(lists, rng).text() == "A merchant needs help, but lies.");
    CHECK(lists.pick("missing", rng).empty());
}

TEST(weather_round_trip) {
    dnd::Weather w;
    w.temperature = 5;
    w.wind = 2;
    w.precipitation = 3;
    w.fog = true;
    const auto back = dnd::weatherFromString(dnd::weatherToString(w));
    CHECK(back && back->temperature == 5 && back->wind == 2 && back->precipitation == 3 && back->fog);
    CHECK(!dnd::weatherFromString("9,1,1,0") && !dnd::weatherFromString("") && !dnd::weatherFromString("1;2;3;0"));
}

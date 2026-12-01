#include "test_framework.h"

#include "core/fivetools.h"
#include "core/homebrew.h"
#include "core/reference.h"

TEST(homebrew_catalog_and_search) {
    const std::string meta = R"json({
        "Kobold Press; Tome of Beasts.json": {"n": ["Tome of Beasts"], "a": ["ToB"], "e": 0},
        "Someone; Spell Pack.json": {"n": ["Spell Pack "], "a": ["SP"], "e": 1}
    })json";
    const std::string props = R"json({
        "monster": {"creature/Kobold Press; Tome of Beasts.json": "creature"},
        "spell": {"spell/Someone; Spell Pack.json": "spell", "creature/Kobold Press; Tome of Beasts.json": "creature"},
        "adventure": {"adventure/X; Y.json": "adventure"}
    })json";
    const std::string times = R"json({"creature/Kobold Press; Tome of Beasts.json": {"a": 1, "m": 500}})json";
    const auto catalog = dnd::parseHomebrewCatalog(meta, props, times);
    CHECK(catalog.size() == 2); // the adventure has nothing the app uses
    CHECK(catalog[0].title == "Spell Pack" && catalog[0].edition2024 && catalog[0].author == "Someone");
    const auto& tob = catalog[1];
    CHECK(tob.title == "Tome of Beasts" && tob.author == "Kobold Press" && tob.modified == 500);
    CHECK(tob.kinds == std::vector<std::string>({"Monsters", "Spells"}) && tob.sources[0] == "ToB");
    CHECK(dnd::searchHomebrew(catalog, "kobold beasts", "").size() == 1);
    CHECK(dnd::searchHomebrew(catalog, "", "Spells").size() == 2);
    CHECK(dnd::searchHomebrew(catalog, "tob", "Monsters").size() == 1);
    CHECK(dnd::homebrewUrl("creature/Kobold Press; Tome of Beasts.json") ==
          "https://raw.githubusercontent.com/TheGiddyLimit/homebrew/master/creature/"
          "Kobold%20Press%3B%20Tome%20of%20Beasts.json");

    dnd::HomebrewManifest m;
    m.files.push_back({"creature/Kobold Press; Tome of Beasts.json",
                       "Tome of Beasts",
                       "Kobold Press",
                       {"Monsters"},
                       {{"ToB", "ToB", "Tome of Beasts"}},
                       400,
                       false});
    const auto round = dnd::parseHomebrewManifest(dnd::homebrewManifestJson(m));
    CHECK(round.files.size() == 1 && !round.files[0].enabled && round.files[0].sources[0].full == "Tome of Beasts");
    CHECK(dnd::homebrewUpdates(round, catalog) == std::vector<std::string>({tob.path}));

    const auto sources = dnd::homebrewSources(
        R"json({"_meta": {"sources": [{"json": "ToB", "abbreviation": "ToB", "full": "Tome of Beasts"}]}})json");
    CHECK(sources.size() == 1 && sources[0].id == "ToB");
    dnd::setHomebrewSources({{"ToB", "Tome of Beasts"}});
    CHECK(dnd::homebrewTitle("ToB") == "Tome of Beasts" && dnd::homebrewTitle("MM").empty());
    dnd::setHomebrewSources({});
}

namespace {
const char* kBrew = R"json({
  "_meta": {"sources": [{"json": "HBX", "abbreviation": "HBX", "full": "Brew X"}]},
  "monster": [{"name": "Ash Hound", "source": "HBX", "size": ["M"], "type": "beast", "ac": [13],
               "hp": {"average": 22, "formula": "4d8 + 4"}, "speed": {"walk": 40},
               "str": 14, "dex": 14, "con": 12, "int": 3, "wis": 12, "cha": 6, "cr": "1",
               "passive": 13}],
  "spell": [{"name": "Cinder Bolt", "source": "HBX", "level": 1, "school": "V",
             "time": [{"number": 1, "unit": "action"}], "range": {"type": "point", "distance": {"type": "feet", "amount": 60}},
             "components": {"v": true}, "duration": [{"type": "instant"}], "entries": ["Fire."],
             "classes": {"fromClassList": [{"name": "Wizard", "source": "PHB"}]}}],
  "item": [{"name": "Ember Ring", "source": "HBX", "rarity": "rare", "type": "RG", "entries": ["Warm."]}],
  "feat": [{"name": "Ashborn", "source": "HBX", "entries": ["You resist fire."]}],
  "subclass": [{"name": "Ash Knight", "shortName": "Ash", "source": "HBX", "className": "Fighter", "classSource": "PHB"}],
  "subclassFeature": [{"name": "Cinders", "source": "HBX", "className": "Fighter", "subclassShortName": "Ash",
                       "subclassSource": "HBX", "level": 3, "entries": ["Burn."]}]
})json";
} // namespace

TEST(homebrew_in_reference_and_data) {
    dnd::ReferenceData ref;
    dnd::addReferenceDocument(ref, kBrew);
    auto find = [&ref](const std::string& name) -> const dnd::RefEntry* {
        for (const auto& e : ref.entries)
            if (e.name == name) return &e;
        return nullptr;
    };
    const auto* spell = find("Cinder Bolt");
    CHECK(spell && spell->kind == dnd::RefKind::Spell && spell->source == "HBX");
    CHECK(spell && spell->filters.at("class") == "Wizard");
    CHECK(find("Ember Ring") && find("Ashborn"));
    const auto* sub = find("Fighter: Ash Knight");
    CHECK(sub && sub->kind == dnd::RefKind::Class && !sub->body.empty());

    const auto data = dnd::loadFiveToolsData("does/not/exist", {kBrew});
    CHECK(data.monsters.size() == 1 && data.monsters[0].name == "Ash Hound" && data.monsters[0].xp == 200);
    CHECK(data.spells.size() == 1 && data.spells[0].classes == std::vector<std::string>({"Wizard"}));
    CHECK(data.items && data.items->items.size() == 1 && data.items->items[0].rarity == "rare");
}

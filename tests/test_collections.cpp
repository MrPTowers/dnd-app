#include "test_framework.h"

#include "core/collections.h"

#include <nlohmann/json.hpp>

TEST(collections_file_round_trip) {
    std::vector<dnd::Collection> list;
    dnd::Collection shop;
    shop.id = dnd::newCollectionId(list);
    shop.name = "Shop stock";
    CHECK(shop.add({"item", "Rope", "XPHB"}) && shop.add({"spell", "Fireball", "XPHB"}));
    CHECK(!shop.add({"item", "Rope", "XPHB"})); // already in
    shop.share = dnd::CollectionShare::Some;
    shop.sharedWith = {"Icarus"};
    list.push_back(shop);
    CHECK(dnd::newCollectionId(list) == "c2");
    CHECK(dnd::uniqueCollectionName(list, "shop stock") == "shop stock 2");
    CHECK(dnd::uniqueCollectionName(list, "  ") == "Collection");

    std::string error;
    const auto back = dnd::parseCollections(dnd::collectionsJson(list), &error);
    CHECK(error.empty() && back.size() == 1);
    if (back.size() != 1) return;
    CHECK(back[0].id == "c1" && back[0].name == "Shop stock" && back[0].entries.size() == 2);
    CHECK(back[0].share == dnd::CollectionShare::Some && back[0].sharedWith == std::vector<std::string>{"Icarus"});
    CHECK(back[0].entries[1].link() == "spell:Fireball|XPHB");
    CHECK(back[0].sharedWithCharacter("icarus") && !back[0].sharedWithCharacter("Vex"));

    CHECK(dnd::parseCollections("nope", &error).empty() && !error.empty());
    // Duplicate or missing ids get fresh ones; nameless collections are dropped.
    const auto fixed = dnd::parseCollections(
        R"json({"collections": [{"id": "c1", "name": "A"}, {"id": "c1", "name": "B"}, {"name": ""}]})json");
    CHECK(fixed.size() == 2 && fixed[0].id == "c1" && fixed[1].id == "c2");
    CHECK(dnd::collectionsPath("Sagar") == "Sagar/DnD Toolbox/Collections.json");
    CHECK(dnd::collectionsPath("") == "DnD Toolbox/Collections.json");
}

TEST(collections_page_json) {
    dnd::Collection all, some, none;
    all.id = "c1";
    all.name = "Party loot";
    all.share = dnd::CollectionShare::Everyone;
    all.add({"creature", "Goblin", "XMM"});
    some.id = "c2";
    some.name = "Icarus's spells";
    some.share = dnd::CollectionShare::Some;
    some.sharedWith = {"Icarus"};
    some.add({"spell", "Shield", "XPHB"});
    none.id = "c3";
    none.name = "Secret";
    none.add({"item", "Rope", "XPHB"});
    const std::vector<dnd::Collection> list = {all, some, none};
    const auto text = [](const dnd::CollectionEntry& e) { return "About " + e.name; };

    const auto everyone = nlohmann::json::parse(dnd::collectionsPageJson(list, "", text));
    CHECK(everyone.size() == 1 && everyone[0]["name"] == "Party loot");
    CHECK(everyone[0]["entries"][0]["k"] == "Monster" && everyone[0]["entries"][0]["t"] == "About Goblin");
    const auto icarus = nlohmann::json::parse(dnd::collectionsPageJson(list, "Icarus", text));
    CHECK(icarus.size() == 1 && icarus[0]["id"] == "c2"); // everyone's come with the shared view
    CHECK(nlohmann::json::parse(dnd::collectionsPageJson(list, "Vex", text)).empty());
    CHECK(dnd::collectionKindLabel("variantrule") == "Rule" && dnd::collectionKindLabel("odd") == "odd");
}

TEST(collections_statblock_markdown) {
    dnd::Statblock s;
    s.name = "Goblin";
    s.sizeType = "Small humanoid";
    s.alignment = "neutral evil";
    s.armorClass = 15;
    s.hitPoints = 7;
    s.hitDice = "2d6";
    s.speed = "30 ft.";
    s.stats = {8, 14, 10, 10, 8, 8};
    s.challenge = "1/4";
    s.actions = {{"Scimitar", "Melee Weapon Attack: {@hit 4} to hit."}};
    const std::string md = dnd::statblockMarkdown(s);
    CHECK(md.find("*Small humanoid, neutral evil*") == 0);
    CHECK(md.find("**Hit Points** 7 (2d6)") != std::string::npos && md.find("**DEX** 14 (+2)") != std::string::npos);
    CHECK(md.find("### Actions") != std::string::npos &&
          md.find("***Scimitar.*** Melee Weapon Attack: +4 to hit.") != std::string::npos);
}

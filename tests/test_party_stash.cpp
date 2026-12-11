#include "core/party_stash.h"
#include "test_framework.h"

namespace {
dnd::CharacterItem item(const std::string& name, int quantity, double weight) {
    dnd::CharacterItem it;
    it.name = name;
    it.quantity = quantity;
    it.weight = weight;
    return it;
}
} // namespace

TEST(party_stash_storage_and_weight) {
    dnd::PartyStash s;
    s.coins = {5, 0, 0, 120, 1};
    s.items.push_back(item("Potion of Healing", 3, 0.5));
    auto rope = item("Rope, hempen (50 feet)", 1, 10);
    rope.equipped = true; // nothing in the stash is worn
    s.items.push_back(rope);
    const auto back = dnd::partyStashFromJson(dnd::partyStashToJson(s));
    CHECK(back.coins[3] == 120 && back.coins[4] == 1 && back.items.size() == 2);
    CHECK(back.items[0].name == "Potion of Healing" && back.items[0].quantity == 3 && !back.items[1].equipped);
    CHECK(dnd::partyStashWeight(back) == 11.5);
    CHECK(dnd::partyStashFromJson("not json").items.empty());
    CHECK(dnd::partyStashPageJson(back).find("\"weight\":11.5") != std::string::npos);
}

TEST(party_stash_take_and_put_items) {
    dnd::PartyStash s;
    s.items.push_back(item("Potion of Healing", 3, 0.5));
    dnd::Character c;
    c.name = "Leif";
    c.items.push_back(item("Potion of Healing", 1, 0.5));
    auto r = dnd::applyStashAction(c, s, R"({"op":"stashTake","index":0,"name":"Potion of Healing","quantity":2})");
    CHECK(r.valid && r.changed && r.summary == "took 2 Potion of Healing from the party stash");
    CHECK(s.items[0].quantity == 1 && c.items.size() == 1 && c.items[0].quantity == 3); // the stacks merge
    // A stale page: the name doesn't match.
    r = dnd::applyStashAction(c, s, R"({"op":"stashTake","index":0,"name":"Rope"})");
    CHECK(!r.valid && !r.refusal.empty());
    // All of a stack: it leaves the list.
    r = dnd::applyStashAction(c, s, R"({"op":"stashTake","index":0,"name":"Potion of Healing"})");
    CHECK(r.valid && s.items.empty() && c.items[0].quantity == 4);
    // Putting an equipped item: it comes off.
    auto sword = item("Longsword", 1, 3);
    sword.equipped = true;
    c.items.push_back(sword);
    r = dnd::applyStashAction(c, s, R"({"op":"stashPut","index":1,"name":"Longsword"})");
    CHECK(r.valid && r.summary == "put Longsword in the party stash" && c.items.size() == 1);
    CHECK(s.items.size() == 1 && !s.items[0].equipped);
    // A container with things in it stays until it's empty.
    c.items.push_back(item("Backpack", 1, 5));
    auto rations = item("Rations (1 day)", 2, 2);
    rations.container = "Backpack";
    c.items.push_back(rations);
    r = dnd::applyStashAction(c, s, R"({"op":"stashPut","index":1,"name":"Backpack"})");
    CHECK(!r.valid && r.refusal == "empty the Backpack first");
    r = dnd::applyStashAction(c, s, R"j({"op":"stashPut","index":2,"name":"Rations (1 day)","quantity":1})j");
    CHECK(r.valid && c.items[2].quantity == 1 && s.items.back().quantity == 1 && s.items.back().container.empty());
}

TEST(party_stash_coins) {
    dnd::PartyStash s;
    s.coins = {0, 0, 0, 10, 0};
    dnd::Character c;
    c.coins = {0, 0, 0, 2, 1};
    auto r = dnd::applyStashAction(c, s, R"({"op":"stashCoins","coin":3,"amount":-4})");
    CHECK(r.valid && s.coins[3] == 6 && c.coins[3] == 6 && r.summary == "took 4 gp from the party purse");
    r = dnd::applyStashAction(c, s, R"({"op":"stashCoins","coin":3,"amount":-7})");
    CHECK(!r.valid && r.refusal == "the party purse doesn't have that many" && s.coins[3] == 6);
    // Putting in more gold than carried breaks the platinum piece.
    r = dnd::applyStashAction(c, s, R"({"op":"stashCoins","coin":3,"amount":10})");
    CHECK(r.valid && s.coins[3] == 16 && c.coins[4] == 0 && c.coins[3] == 6);
    r = dnd::applyStashAction(c, s, R"({"op":"stashCoins","coin":4,"amount":5})");
    CHECK(!r.valid && r.refusal == "you don't have enough coins");
    CHECK(dnd::isStashAction(R"({"op":"stashPut","index":0})") && !dnd::isStashAction(R"({"op":"money"})"));
}

TEST(party_stash_split_by_shares) {
    std::array<int, 5> purse{5, 0, 0, 100, 1}; // 11,005 cp
    const auto parts = dnd::splitPurse(purse, {2, 1, 1, 0});
    CHECK(parts.size() == 4);
    CHECK(parts[0][3] == 55 && parts[0][1] == 0 && parts[0][0] == 2); // half: 5,502 cp
    CHECK(parts[1][3] == 27 && parts[1][1] == 5 && parts[1][0] == 1); // a quarter: 2,751 cp
    CHECK(parts[3] == (std::array<int, 5>{}));
    CHECK(purse == (std::array<int, 5>{1, 0, 0, 0, 0})); // the copper that doesn't divide stays
    std::array<int, 5> keep{0, 0, 3, 0, 0};
    dnd::splitPurse(keep, {0, 0});
    CHECK(keep[2] == 3); // nothing shared: the purse keeps its coins
}

TEST(give_item_to_another_character) {
    dnd::Character leif, tenzin;
    leif.name = "Leif";
    tenzin.name = "Tenzin";
    auto rope = item("Rope, hempen (50 feet)", 2, 10);
    rope.equipped = true;
    leif.items.push_back(rope);
    tenzin.items.push_back(item("Rope, hempen (50 feet)", 1, 10));
    const std::string body =
        R"j({"op":"giveItem","index":0,"name":"Rope, hempen (50 feet)","quantity":1,"to":"Tenzin"})j";
    CHECK(dnd::isGiveAction(body) && dnd::giveActionTarget(body) == "Tenzin");
    auto r = dnd::applyGiveAction(leif, tenzin, body);
    CHECK(r.valid && r.summary == "gave Rope, hempen (50 feet) to Tenzin");
    CHECK(leif.items[0].quantity == 1 && tenzin.items.size() == 1 && tenzin.items[0].quantity == 2);
    r = dnd::applyGiveAction(leif, leif, body);
    CHECK(!r.valid && r.refusal == "you can't give an item to yourself");
    r = dnd::applyGiveAction(leif, tenzin, R"({"op":"giveItem","index":0,"name":"Shield","to":"Tenzin"})");
    CHECK(!r.valid && !r.refusal.empty());
}

TEST(who_meets_an_attunement_requirement) {
    dnd::Character wiz, pal;
    wiz.classes.push_back({"Wizard", "", 5, 6, 0});
    wiz.species = "High Elf";
    wiz.alignment = "Chaotic Good";
    wiz.spellcastingAbility = "int";
    pal.classes.push_back({"Fighter", "Champion", 5, 10, 0});
    pal.species = "Mountain Dwarf";
    pal.alignment = "Lawful Evil";
    CHECK(dnd::meetsAttunementNote(wiz, "by a wizard") && !dnd::meetsAttunementNote(pal, "by a wizard"));
    CHECK(dnd::meetsAttunementNote(wiz, "by a sorcerer, warlock, or wizard"));
    CHECK(dnd::meetsAttunementNote(wiz, "by a spellcaster") && !dnd::meetsAttunementNote(pal, "by a spellcaster"));
    CHECK(dnd::meetsAttunementNote(pal, "by a dwarf") && !dnd::meetsAttunementNote(wiz, "by a dwarf"));
    CHECK(dnd::meetsAttunementNote(wiz, "by an elf") && !dnd::meetsAttunementNote(pal, "by an elf"));
    CHECK(dnd::meetsAttunementNote(wiz, "by a creature of non-evil alignment"));
    CHECK(!dnd::meetsAttunementNote(pal, "by a creature of non-evil alignment"));
    CHECK(!dnd::meetsAttunementNote(wiz, "by a cleric or paladin of good alignment"));
    CHECK(dnd::meetsAttunementNote(pal, "") && dnd::meetsAttunementNote(pal, "by a creature with a Strength of 13"));
    dnd::PartyStash st;
    auto cloak = item("Robe of the Archmagi", 1, 4);
    cloak.needsAttunement = true;
    cloak.attunementNote = "by a sorcerer, warlock, or wizard";
    st.items.push_back(cloak);
    wiz.name = "Ilse";
    pal.name = "Brom";
    const auto j = nlohmann::json::parse(dnd::partyStashPageJson(st, {wiz, pal}));
    CHECK(j["items"][0]["attuners"].size() == 1 && j["items"][0]["attuners"][0]["name"] == "Ilse" &&
          j["items"][0]["attuners"][0]["free"] == 3);
}

#include "core/party_stash.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace dnd {

using json = nlohmann::json;

namespace {

const char* const kCoinNames[5] = {"cp", "sp", "ep", "gp", "pp"};

// Two stacks of the same thing merge: same name and details, nothing worn, used or charged.
bool stacks(const CharacterItem& a, const CharacterItem& b) {
    return a.name == b.name && a.weight == b.weight && a.type == b.type && a.notes == b.notes && !a.effect &&
           !b.effect && a.charges == 0 && b.charges == 0 && a.capacity == 0 && b.capacity == 0 &&
           a.description == b.description;
}

void addTo(std::vector<CharacterItem>& list, CharacterItem item) {
    for (auto& x : list)
        if (stacks(x, item)) {
            x.quantity = std::min(99999, x.quantity + item.quantity);
            return;
        }
    list.push_back(std::move(item));
}

std::string some(int n, const std::string& name) { return n == 1 ? name : std::to_string(n) + " " + name; }

PlayerActionResult refuse(const std::string& why) {
    PlayerActionResult r;
    r.refusal = why;
    return r;
}

int number(const json& j, const char* key, int fallback) {
    return j.contains(key) && j[key].is_number() ? static_cast<int>(j[key].get<double>()) : fallback;
}

// Takes an item (some of a stack) off a character, as it leaves them: unequipped, unattuned, out of its container;
// a container must be empty; its infusion ends when all of it goes.
bool takeOff(Character& c, const json& j, CharacterItem& out, std::string& why) {
    const int i = number(j, "index", -1);
    if (i < 0 || static_cast<std::size_t>(i) >= c.items.size()) {
        why = "that item isn't in your inventory";
        return false;
    }
    CharacterItem& from = c.items[static_cast<std::size_t>(i)];
    if (j.contains("name") && j["name"].is_string() && j["name"].get<std::string>() != from.name) {
        why = "your inventory changed: that item isn't there any more";
        return false;
    }
    if (std::any_of(c.items.begin(), c.items.end(), [&](const auto& x) { return x.container == from.name; }) &&
        (containerRule(from) || from.capacity > 0)) {
        why = "empty the " + from.name + " first";
        return false;
    }
    const int n = std::clamp(number(j, "quantity", from.quantity), 1, from.quantity);
    out = from;
    out.quantity = n;
    out.equipped = out.attuned = false;
    out.container.clear();
    out.spent = 0;
    if (n >= from.quantity) {
        for (auto& inf : c.infusions) // its infusion ends
            if (inf.item == from.name) inf.item.clear();
        c.items.erase(c.items.begin() + i);
    } else {
        from.quantity -= n;
    }
    return true;
}

} // namespace

bool isGiveAction(const std::string& body) {
    const json j = json::parse(body, nullptr, false);
    return j.is_object() && j.value("op", std::string()) == "giveItem";
}

std::string giveActionTarget(const std::string& body) {
    const json j = json::parse(body, nullptr, false);
    return j.is_object() && j.contains("to") && j["to"].is_string() ? j["to"].get<std::string>() : "";
}

PlayerActionResult applyGiveAction(Character& from, Character& to, const std::string& body) {
    const json j = json::parse(body, nullptr, false);
    if (!j.is_object() || j.value("op", std::string()) != "giveItem") return {};
    if (&from == &to) return refuse("you can't give an item to yourself");
    if (to.items.size() >= 1000) return refuse(to.name + "'s inventory is full");
    CharacterItem item;
    std::string why;
    if (!takeOff(from, j, item, why)) return refuse(why);
    PlayerActionResult r;
    r.valid = r.changed = true;
    r.summary = "gave " + some(item.quantity, item.name) + " to " + to.name;
    addTo(to.items, std::move(item));
    return r;
}

bool PartyStash::operator==(const PartyStash& o) const {
    return coins == o.coins && partyStashToJson(*this) == partyStashToJson(o);
}

std::string partyStashToJson(const PartyStash& stash) {
    // The items as a character file writes them (one place knows that format).
    Character tmp;
    tmp.items = stash.items;
    const json c = json::parse(characterToJson(tmp));
    nlohmann::ordered_json out;
    out["version"] = 1;
    out["coins"] = stash.coins;
    out["items"] = c.value("items", json::array());
    return out.dump(2);
}

PartyStash partyStashFromJson(const std::string& text) {
    PartyStash s;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return s;
    if (j.contains("coins") && j["coins"].is_array() && j["coins"].size() == 5)
        for (std::size_t i = 0; i < 5; ++i)
            if (j["coins"][i].is_number_integer()) s.coins[i] = std::clamp(j["coins"][i].get<int>(), 0, 99999999);
    if (j.contains("items") && j["items"].is_array()) {
        const json c{{"format", "dnd-toolbox-character"}, {"name", "Party stash"}, {"items", j["items"]}};
        if (const auto tmp = characterFromJson(c.dump())) s.items = tmp->items;
    }
    for (auto& it : s.items) { // nothing in the stash is worn
        it.equipped = it.attuned = false;
        it.container.clear();
    }
    return s;
}

double partyStashWeight(const PartyStash& stash) {
    double w = 0;
    for (const auto& it : stash.items) w += it.weight * it.quantity;
    return std::round(w * 100) / 100;
}

std::string partyStashPageJson(const PartyStash& stash) { return partyStashPageJson(stash, {}); }

bool meetsAttunementNote(const Character& c, const std::string& note) {
    std::string n = note;
    for (auto& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const auto has = [](const std::string& text, const std::string& word) {
        for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
            const bool startOk = at == 0 || !std::isalpha(static_cast<unsigned char>(text[at - 1]));
            const std::size_t end = at + word.size();
            // a plural ("elves" aside) still matches: "wizards"
            const bool endOk = end >= text.size() || !std::isalpha(static_cast<unsigned char>(text[end])) ||
                               (text[end] == 's' &&
                                (end + 1 >= text.size() || !std::isalpha(static_cast<unsigned char>(text[end + 1]))));
            if (startOk && endOk) return true;
        }
        return false;
    };
    std::string classes, species = c.species, align = c.alignment;
    for (const auto& k : c.classes) classes += k.name + " " + k.subclass + " ";
    for (auto* s : {&classes, &species, &align})
        for (auto& ch : *s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    // Each kind the requirement names: does the character match any of it?
    static const char* kClasses[] = {"artificer", "barbarian", "bard",  "cleric",   "druid",   "fighter", "monk",
                                     "paladin",   "ranger",    "rogue", "sorcerer", "warlock", "wizard"};
    static const char* kSpecies[] = {"aasimar", "dragonborn", "dwarf",    "elf",    "gnome",   "goliath", "halfling",
                                     "human",   "orc",        "tiefling", "genasi", "firbolg", "tabaxi"};
    bool named = false, ok = false;
    for (const char* k : kClasses)
        if (has(n, k)) {
            named = true;
            ok = ok || has(classes, k);
        }
    if (named && !ok) return false;
    named = ok = false;
    for (const char* k : kSpecies)
        if (has(n, k)) {
            named = true;
            ok = ok || has(species, k) || (std::string(k) == "elf" && has(species, "elven"));
        }
    if (named && !ok) return false;
    if (has(n, "spellcaster")) {
        static const char* kCasters[] = {"artificer",       "bard",     "cleric",  "druid",  "paladin",
                                         "ranger",          "sorcerer", "warlock", "wizard", "eldritch knight",
                                         "arcane trickster"};
        bool caster = !c.spellcastingAbility.empty();
        for (const char* k : kCasters) caster = caster || has(classes, k);
        if (!caster) return false;
    }
    for (const char* a : {"good", "evil", "lawful", "chaotic", "neutral"}) {
        if (has(n, std::string("non-") + a)) {
            if (has(align, a)) return false;
        } else if (has(n, a) && !has(align, a)) {
            return false;
        }
    }
    return true;
}

std::string partyStashPageJson(const PartyStash& stash, const std::vector<Character>& party) {
    json items = json::array();
    for (const auto& it : stash.items)
        items.push_back({{"name", it.name},
                         {"quantity", it.quantity},
                         {"weight", it.weight},
                         {"type", it.type},
                         {"rarity", it.rarity},
                         {"cost", it.cost},
                         {"needsAttunement", it.needsAttunement},
                         {"attunementNote", it.attunementNote},
                         {"description", it.description},
                         {"charges", it.charges},
                         {"chargesUsed", it.chargesUsed}});
    for (std::size_t i = 0; i < stash.items.size() && !party.empty(); ++i) {
        if (!stash.items[i].needsAttunement) continue;
        json who = json::array();
        for (const auto& c : party) {
            if (!meetsAttunementNote(c, stash.items[i].attunementNote)) continue;
            const auto attuned = std::count_if(c.items.begin(), c.items.end(), [](const auto& x) { return x.attuned; });
            who.push_back({{"name", c.name}, {"free", std::max<long>(0, 3 - static_cast<long>(attuned))}});
        }
        items[i]["attuners"] = who;
    }
    return json{{"coins", stash.coins}, {"weight", partyStashWeight(stash)}, {"items", items}}.dump();
}

std::vector<std::array<int, 5>> splitPurse(std::array<int, 5>& purse, const std::vector<int>& shares) {
    std::vector<std::array<int, 5>> out(shares.size(), std::array<int, 5>{});
    long long total = 0, sum = 0;
    static const int value[5] = {1, 10, 50, 100, 1000}; // in cp
    for (std::size_t i = 0; i < 5; ++i) total += static_cast<long long>(purse[i]) * value[i];
    for (int s : shares) sum += std::max(0, s);
    if (sum <= 0 || total <= 0) return out;
    long long given = 0;
    const auto coins = [](long long cp) {
        std::array<int, 5> c{};
        c[3] = static_cast<int>(cp / 100);
        c[1] = static_cast<int>(cp % 100 / 10);
        c[0] = static_cast<int>(cp % 10);
        return c;
    };
    for (std::size_t i = 0; i < shares.size(); ++i) {
        const long long part = total * std::max(0, shares[i]) / sum;
        out[i] = coins(part);
        given += part;
    }
    purse = coins(total - given);
    return out;
}

bool isStashAction(const std::string& body) {
    const json j = json::parse(body, nullptr, false);
    if (!j.is_object() || !j.contains("op") || !j["op"].is_string()) return false;
    const std::string op = j["op"].get<std::string>();
    return op == "stashTake" || op == "stashPut" || op == "stashCoins";
}

PlayerActionResult applyStashAction(Character& c, PartyStash& stash, const std::string& body) {
    const json j = json::parse(body, nullptr, false);
    if (!j.is_object() || !j.contains("op") || !j["op"].is_string()) return {};
    const std::string op = j["op"].get<std::string>();
    PlayerActionResult r;
    r.valid = true;
    r.changed = true;
    if (op == "stashTake") {
        const int i = number(j, "index", -1);
        if (i < 0 || static_cast<std::size_t>(i) >= stash.items.size()) return refuse("that item isn't in the stash");
        CharacterItem& from = stash.items[static_cast<std::size_t>(i)];
        if (j.contains("name") && j["name"].is_string() && j["name"].get<std::string>() != from.name)
            return refuse("the stash changed: that item isn't there any more");
        if (c.items.size() >= 1000) return refuse("your inventory is full");
        const int n = std::clamp(number(j, "quantity", from.quantity), 1, from.quantity);
        CharacterItem item = from;
        item.quantity = n;
        r.summary = "took " + some(n, from.name) + " from the party stash";
        if (n >= from.quantity)
            stash.items.erase(stash.items.begin() + i);
        else
            from.quantity -= n;
        addTo(c.items, std::move(item));
    } else if (op == "stashPut") {
        if (stash.items.size() >= 1000) return refuse("the party stash is full");
        CharacterItem item;
        std::string why;
        if (!takeOff(c, j, item, why)) return refuse(why);
        r.summary = "put " + some(item.quantity, item.name) + " in the party stash";
        addTo(stash.items, std::move(item));
    } else if (op == "stashCoins") {
        const int coin = number(j, "coin", -1), amount = std::clamp(number(j, "amount", 0), -99999999, 99999999);
        if (coin < 0 || coin > 4 || amount == 0) return {};
        const auto k = static_cast<std::size_t>(coin);
        if (amount < 0) {
            if (stash.coins[k] < -amount) return refuse("the party purse doesn't have that many");
            stash.coins[k] += amount;
            c.coins[k] = std::min(99999999, c.coins[k] - amount);
            r.summary = "took " + std::to_string(-amount) + " " + kCoinNames[k] + " from the party purse";
        } else {
            std::string note;
            if (!changeCoins(c.coins, coin, -amount, &note)) return refuse("you don't have enough coins");
            stash.coins[k] = std::min(99999999, stash.coins[k] + amount);
            r.summary = "put " + std::to_string(amount) + " " + kCoinNames[k] + " in the party purse" +
                        (note.empty() ? "" : " (" + note + ")");
        }
    } else {
        return {};
    }
    return r;
}

} // namespace dnd

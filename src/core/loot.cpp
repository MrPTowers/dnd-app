#include "core/loot.h"

#include "core/dice.h"

#include <algorithm>

namespace dnd {

namespace {

int coinValueCp(const std::string& denomination) {
    if (denomination == "cp") return 1;
    if (denomination == "sp") return 10;
    if (denomination == "ep") return 50;
    if (denomination == "gp") return 100;
    if (denomination == "pp") return 1000;
    return 0;
}

void rollCoins(const CoinDice& dice, LootResult& result, Rng& rng) {
    for (const auto& [denomination, expression] : dice) {
        if (const auto amount = rollDice(expression, rng))
            result.coins[denomination] += std::max(0, *amount);
        else
            result.warnings.push_back("Couldn't roll coins: " + expression);
    }
}

int rollAmount(const std::string& expression, LootResult& result, Rng& rng) {
    const auto amount = rollDice(expression, rng);
    if (!amount) result.warnings.push_back("Couldn't roll amount: " + expression);
    return std::max(0, amount.value_or(0));
}

template <typename Row>
const Row* rowFor(const std::vector<Row>& rows, int roll) {
    for (const Row& row : rows)
        if (roll >= row.min && roll <= row.max) return &row;
    return nullptr;
}

template <typename Row>
int dieSizeFor(const std::vector<Row>& rows) {
    int size = 0;
    for (const Row& row : rows) size = std::max(size, row.max);
    return size;
}

void rollTreasure(const std::optional<TreasureRoll>& roll, const ValuedTable* table, const char* what,
                  std::vector<TreasureGroup>& out, LootResult& result, Rng& rng) {
    if (!roll) return;
    const int count = rollAmount(roll->amount, result, rng);
    if (count == 0) return;
    TreasureGroup group;
    group.gpEach = roll->type;
    for (int i = 0; i < count; ++i) {
        if (table && !table->entries.empty())
            group.entries.push_back(table->entries[rng.uniform(0, static_cast<int>(table->entries.size()) - 1)]);
        else
            group.entries.push_back(std::to_string(roll->type) + " gp " + what);
    }
    out.push_back(std::move(group));
}

const std::string& pickOne(const std::vector<std::string>& v, Rng& rng) {
    return v[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(v.size()) - 1))];
}

LootItem resolveEntry(const MagicItemEntry& entry, const ItemData* items, Rng& rng) {
    if (!entry.subtable.empty()) {
        const int roll = rng.die(std::max(1, dieSizeFor(entry.subtable)));
        if (const auto* sub = rowFor(entry.subtable, roll)) return resolveEntry(*sub, items, rng);
    }
    LootItem item;
    item.name = entry.item;
    if (entry.chooseKind == "fromItems" && !entry.choices.empty()) {
        item.name = pickOne(entry.choices, rng);
    } else if (entry.chooseKind == "fromGroup" && !entry.choices.empty()) {
        const std::string& group = pickOne(entry.choices, rng);
        item.name = group;
        if (items) {
            const auto it = items->groups.find(group);
            if (it != items->groups.end() && !it->second.empty()) item.name = pickOne(it->second, rng);
        }
        if (item.name == group) item.note = "choose a specific item";
    } else if (entry.chooseKind == "fromGeneric" && !entry.choices.empty()) {
        item.name = pickOne(entry.choices, rng);
        item.note = "choose the weapon/armor type";
    } else if (!entry.chooseKind.empty()) {
        item.note = "choose a matching item";
    }
    if (items) {
        // Plain rows can still name an item group (e.g. "Elemental Gem"): pick a member.
        const auto group = items->groups.find(item.name);
        if (group != items->groups.end() && !group->second.empty()) {
            item.name = pickOne(group->second, rng);
            item.note.clear();
        }
        if (const Item* known = items->find(item.name, "DMG")) item.rarity = known->rarity;
    }
    return item;
}

LootResult missingTable(const char* what, int cr) {
    LootResult result;
    result.warnings.push_back(std::string("No ") + what + " table for CR " + std::to_string(cr) + ".");
    return result;
}

} // namespace

int LootResult::totalValueGp() const {
    int cp = 0;
    for (const auto& [denomination, amount] : coins) cp += amount * coinValueCp(denomination);
    int gp = cp / 100;
    for (const auto& g : gems) gp += g.gpEach * static_cast<int>(g.entries.size());
    for (const auto& a : artObjects) gp += a.gpEach * static_cast<int>(a.entries.size());
    return gp;
}

LootResult generateIndividualLoot(const LootData& loot, int cr, Rng& rng, const std::string& source) {
    const LootTable* table = loot.findIndividual(source, cr);
    if (!table) return missingTable("individual treasure", cr);
    LootResult result;
    rollCoins(table->coins, result, rng);
    if (const LootRow* row = rowFor(table->rows, rng.uniform(1, std::max(1, dieSizeFor(table->rows)))))
        rollCoins(row->coins, result, rng);
    return result;
}

LootItem rollMagicItem(const MagicItemTable& table, const ItemData* items, Rng& rng) {
    const int roll = rng.uniform(1, std::max(1, dieSizeFor(table.rows)));
    if (const MagicItemEntry* entry = rowFor(table.rows, roll)) return resolveEntry(*entry, items, rng);
    LootItem unknown;
    unknown.name = "Unknown item (table " + table.type + ")";
    unknown.table = table.type;
    return unknown;
}

LootResult generateHoardLoot(const LootData& loot, const ItemData* items, int cr, Rng& rng,
                             const std::string& source) {
    const LootTable* table = loot.findHoard(source, cr);
    if (!table) return missingTable("treasure hoard", cr);
    LootResult result;
    rollCoins(table->coins, result, rng);

    const LootRow* row = rowFor(table->rows, rng.uniform(1, std::max(1, dieSizeFor(table->rows))));
    if (!row) return result;
    rollCoins(row->coins, result, rng);
    rollTreasure(row->gems, row->gems ? loot.findGems(source, row->gems->type) : nullptr, "gemstone",
                 result.gems, result, rng);
    rollTreasure(row->artObjects, row->artObjects ? loot.findArtObjects(source, row->artObjects->type) : nullptr,
                 "art object", result.artObjects, result, rng);

    for (const MagicItemRoll& magic : row->magicItems) {
        const MagicItemTable* itemTable = loot.findMagicItemTable(source, magic.table);
        const int count = rollAmount(magic.amount, result, rng);
        if (!itemTable) {
            result.warnings.push_back("Missing magic item table " + magic.table + ".");
            continue;
        }
        for (int i = 0; i < count; ++i) {
            result.magicItems.push_back(rollMagicItem(*itemTable, items, rng));
            result.magicItems.back().table = magic.table;
        }
    }
    return result;
}

LootResult generateBasicLoot(int cr, bool hoard, Rng& rng) {
    // Rough approximations of average DMG treasure per tier, coins only.
    static const char* individual[] = {"3d6", "4d6*10", "4d6*100", "12d6*100"};
    static const char* hoards[] = {"2d6*10", "6d6*100", "4d6*1000", "12d6*1000"};
    const int tier = cr <= 4 ? 0 : cr <= 10 ? 1 : cr <= 16 ? 2 : 3;
    LootResult result;
    result.coins["gp"] = rollDice(hoard ? hoards[tier] : individual[tier], rng).value_or(0);
    return result;
}

} // namespace dnd

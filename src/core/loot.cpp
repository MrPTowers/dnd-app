#include "core/loot.h"

#include "core/dice.h"
#include "core/text.h"

#include <algorithm>
#include <optional>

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

// A random magic item of `rarity`, preferring `source` ("" = any book).
std::optional<LootItem> randomItemOfRarity(const ItemData& items, const std::string& rarity, const std::string& source,
                                           Rng& rng) {
    std::vector<const Item*> pool, fallback;
    for (const Item& it : items.items) {
        if (!equalsIgnoreCase(it.rarity, rarity) || !it.loot) continue;
        fallback.push_back(&it);
        if (source.empty() || it.source == source) pool.push_back(&it);
    }
    const auto& from = pool.empty() ? fallback : pool;
    if (from.empty()) return std::nullopt;
    const Item* chosen = from[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(from.size()) - 1))];
    LootItem item;
    item.name = chosen->name;
    item.rarity = chosen->rarity;
    item.source = chosen->source;
    return item;
}

LootItem resolveEntry(const MagicItemEntry& entry, const ItemData* items, Rng& rng, const std::string& source) {
    if (!entry.subtable.empty()) {
        const int roll = rng.die(std::max(1, dieSizeFor(entry.subtable)));
        if (const auto* sub = rowFor(entry.subtable, roll)) return resolveEntry(*sub, items, rng, source);
    }
    if (entry.chooseKind == "fromMatching" && !entry.choices.empty() && items)
        if (auto picked = randomItemOfRarity(*items, entry.choices.front(), source, rng)) return *picked;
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
        // Resolve "+1 Weapon" to a specific item when the variants are loaded.
        if (items)
            if (const MagicVariant* v = findVariant(*items, item.name, source)) {
                std::string base;
                if (const std::string resolved = resolveVariant(*items, *v, rng, &base); !resolved.empty()) {
                    item.variant = item.name;
                    item.base = base;
                    item.name = resolved;
                    item.note.clear();
                    item.rarity = v->rarity;
                    item.source = v->source;
                    return item;
                }
            }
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
        if (const Item* known = items->find(item.name, source)) {
            item.rarity = known->rarity;
            item.source = known->source;
        }
    }
    if (item.source.empty()) item.source = source;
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
    if (const MagicItemEntry* entry = rowFor(table.rows, roll)) return resolveEntry(*entry, items, rng, table.source);
    LootItem unknown;
    unknown.name = "Unknown item (table " + table.type + ")";
    unknown.table = table.type;
    return unknown;
}

LootItem rollRandomByLevel(const LootData& loot, const ItemData* items, int cr, const std::string& theme, Rng& rng) {
    const char* band = cr <= 4    ? "byLevel.1-4"
                       : cr <= 10 ? "byLevel.5-10"
                       : cr <= 16 ? "byLevel.11-16"
                                  : "byLevel.17-20";
    std::string rarity = "uncommon";
    if (const MagicItemTable* byLevel = loot.findMagicItemTable("XDMG", band)) {
        const int roll = rng.uniform(1, std::max(1, dieSizeFor(byLevel->rows)));
        if (const MagicItemEntry* e = rowFor(byLevel->rows, roll); e && !e->choices.empty())
            rarity = e->choices.front();
    }
    const std::string chosenTheme = theme.empty() ? kItemThemes[rng.uniform(0, 3)] : theme;
    if (const MagicItemTable* t = loot.findMagicItemTable("XDMG", chosenTheme + "." + rarity)) {
        LootItem item = rollMagicItem(*t, items, rng);
        item.table = chosenTheme + "." + rarity;
        if (item.rarity.empty()) item.rarity = rarity;
        return item;
    }
    if (items)
        if (auto picked = randomItemOfRarity(*items, rarity, "XDMG", rng)) return *picked;
    LootItem unknown;
    unknown.name = "A " + rarity + " magic item";
    unknown.rarity = rarity;
    unknown.note = "choose a matching item";
    unknown.source = "XDMG";
    return unknown;
}

LootResult generateHoardLoot(const LootData& loot, const ItemData* items, int cr, Rng& rng, const std::string& source,
                             const std::string& theme) {
    const LootTable* table = loot.findHoard(source, cr);
    if (!table) return missingTable("treasure hoard", cr);
    LootResult result;
    rollCoins(table->coins, result, rng);

    const LootRow* row = rowFor(table->rows, rng.uniform(1, std::max(1, dieSizeFor(table->rows))));
    if (!row) return result;
    rollCoins(row->coins, result, rng);
    rollTreasure(row->gems, row->gems ? loot.findGems(source, row->gems->type) : nullptr, "gemstone", result.gems,
                 result, rng);
    rollTreasure(row->artObjects, row->artObjects ? loot.findArtObjects(source, row->artObjects->type) : nullptr,
                 "art object", result.artObjects, result, rng);

    for (const MagicItemRoll& magic : row->magicItems) {
        const int count = rollAmount(magic.amount, result, rng);
        if (magic.table == "randomByLevel") {
            for (int i = 0; i < count; ++i) result.magicItems.push_back(rollRandomByLevel(loot, items, cr, theme, rng));
            continue;
        }
        const MagicItemTable* itemTable = loot.findMagicItemTable(source, magic.table);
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

bool rerollVariant(LootItem& item, const ItemData& items, Rng& rng) {
    if (item.variant.empty()) return false;
    const MagicVariant* v = findVariant(items, item.variant, item.source);
    if (!v) return false;
    std::string base;
    const std::string resolved = resolveVariant(items, *v, rng, &base);
    if (resolved.empty()) return false;
    item.name = resolved;
    item.base = base;
    return true;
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

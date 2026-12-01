#include "core/loot_custom.h"

#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

namespace dnd {

using nlohmann::json;

// ---- Classification ----------------------------------------------------------------------

std::optional<int> rarityIndex(const std::string& rarity) {
    for (int i = 0; i < kRarityCount; ++i)
        if (rarity == kRarityKeys[static_cast<std::size_t>(i)]) return i;
    return std::nullopt;
}

ItemCategory categorize(const Item& item) {
    if (item.staff) return ItemCategory::Staff;
    const std::string& t = item.type;
    if (t == "WD") return ItemCategory::Wand;
    if (t == "RD") return ItemCategory::Rod;
    if (t == "RG") return ItemCategory::Ring;
    if (t == "P") return ItemCategory::Potion;
    if (t == "SC") return ItemCategory::Scroll;
    if (t == "A" || t == "AF") return ItemCategory::Ammunition;
    if (t == "S") return ItemCategory::Shield;
    if (t == "LA" || t == "MA" || t == "HA") return ItemCategory::Armor;
    if (t == "M" || t == "R") return ItemCategory::Weapon;
    return ItemCategory::Wondrous;
}

bool isMagicItem(const Item& item) { return rarityIndex(item.rarity).has_value(); }

std::optional<int> tableRarity(const std::string& table) {
    static const std::map<std::string, int> rarities = {{"A", 0}, {"B", 1}, {"C", 2}, {"D", 3}, {"E", 4},
                                                        {"F", 1}, {"G", 2}, {"H", 3}, {"I", 4}};
    const auto it = rarities.find(table);
    return it == rarities.end() ? std::nullopt : std::optional<int>(it->second);
}

// ---- Configuration ----------------------------------------------------------------------

BudgetTable defaultBudgetTable() {
    // gp for a party of 4: {one encounter, one hoard, a whole level}. Hoard values are the
    // averages of simulated 2014 DMG hoards (coins, gems, art and magic items priced at the
    // middle of Xanathar's ranges) interpolated across levels; a level holds as many hoards
    // as Xanathar's Guide suggests per tier; an encounter is a tenth of a level.
    return {{{140, 810, 1400},        {200, 1100, 2000},       {280, 1600, 2800},         {400, 2300, 4000},
             {980, 3300, 9800},       {1400, 4600, 14000},     {2000, 6500, 20000},       {2800, 9300, 28000},
             {4000, 13000, 40000},    {5800, 19000, 58000},    {6400, 28000, 64000},      {8000, 40000, 80000},
             {11000, 57000, 110000},  {17000, 84000, 170000},  {25000, 120000, 250000},   {37000, 180000, 370000},
             {54000, 270000, 540000}, {80000, 400000, 800000}, {120000, 590000, 1200000}, {170000, 870000, 1700000}}};
}

std::array<PriceRange, kRarityCount> defaultRarityPrices() {
    return {{{50, 100}, {101, 500}, {501, 5000}, {5001, 50000}, {50001, 250000}}};
}

bool LootConfig::operator==(const LootConfig& o) const {
    return name == o.name && mode == o.mode && hoard == o.hoard && crTier == o.crTier && scope == o.scope &&
           partyLevel == o.partyLevel && partySize == o.partySize && coinMultiplier == o.coinMultiplier &&
           objectMultiplier == o.objectMultiplier && magicMultiplier == o.magicMultiplier && goldShare == o.goldShare &&
           objectShare == o.objectShare && magicShare == o.magicShare && variance == o.variance &&
           budgetTable == o.budgetTable && prices == o.prices && rarityWeights == o.rarityWeights &&
           categoryWeights == o.categoryWeights && sources == o.sources && blocked == o.blocked && pinned == o.pinned &&
           edition == o.edition && theme == o.theme;
}

void LootConfig::applyPreset(const LootConfig& preset) {
    const bool keepHoard = hoard;
    const int keepTier = crTier, keepLevel = partyLevel, keepSize = partySize;
    const BudgetScope keepScope = scope;
    *this = preset;
    hoard = keepHoard;
    crTier = keepTier;
    partyLevel = keepLevel;
    partySize = keepSize;
    scope = keepScope;
}

std::vector<std::string> editionSources(int edition) {
    if (edition == 0) return {"DMG"};
    if (edition == 1) return {"XDMG"};
    return {"DMG", "XDMG"};
}

bool usesOfficialItemTables(const LootConfig& c) {
    return std::all_of(c.categoryWeights.begin(), c.categoryWeights.end(), [](float w) { return w == 1.0f; }) &&
           c.blocked.empty() && c.pinned.empty() && c.sources == editionSources(c.edition);
}

int baseBudget(const LootConfig& c) {
    const int level = std::clamp(c.partyLevel, 1, 20);
    const int amount = c.budgetTable[static_cast<std::size_t>(level - 1)][static_cast<std::size_t>(c.scope)];
    return static_cast<int>(std::lround(amount * std::max(1, c.partySize) / 4.0));
}

std::vector<LootConfig> builtInLootPresets() {
    std::vector<LootConfig> presets;
    presets.emplace_back(); // Standard DMG

    LootConfig low;
    low.name = "Low magic";
    low.magicMultiplier = 0.4f;
    low.rarityWeights = {1.0f, 1.0f, 0.5f, 0.25f, 0.0f};
    low.goldShare = 65;
    low.objectShare = 30;
    low.magicShare = 5;
    presets.push_back(low);

    LootConfig high;
    high.name = "High magic";
    high.magicMultiplier = 2.0f;
    high.rarityWeights = {0.5f, 1.0f, 1.5f, 1.5f, 1.0f};
    high.goldShare = 25;
    high.objectShare = 15;
    high.magicShare = 60;
    presets.push_back(high);

    LootConfig coins;
    coins.name = "Coin-heavy";
    coins.coinMultiplier = 2.0f;
    coins.objectMultiplier = 0.5f;
    coins.magicMultiplier = 0.5f;
    coins.goldShare = 80;
    coins.objectShare = 15;
    coins.magicShare = 5;
    presets.push_back(coins);
    return presets;
}

// ---- JSON --------------------------------------------------------------------------------

namespace {
json toJson(const LootConfig& c) {
    json prices = json::array(), table = json::array();
    for (const auto& p : c.prices) prices.push_back({p.min, p.max});
    for (const auto& row : c.budgetTable) table.push_back({row[0], row[1], row[2]});
    return {{"name", c.name},
            {"mode", static_cast<int>(c.mode)},
            {"hoard", c.hoard},
            {"crTier", c.crTier},
            {"scope", static_cast<int>(c.scope)},
            {"partyLevel", c.partyLevel},
            {"partySize", c.partySize},
            {"coinMultiplier", c.coinMultiplier},
            {"objectMultiplier", c.objectMultiplier},
            {"magicMultiplier", c.magicMultiplier},
            {"goldShare", c.goldShare},
            {"objectShare", c.objectShare},
            {"magicShare", c.magicShare},
            {"variance", c.variance},
            {"budgetTable", table},
            {"prices", prices},
            {"rarityWeights", c.rarityWeights},
            {"categoryWeights", c.categoryWeights},
            {"sources", c.sources},
            {"blocked", c.blocked},
            {"pinned", c.pinned},
            {"edition", c.edition},
            {"theme", c.theme}};
}

template <typename T>
void read(const json& j, const char* key, T& out) {
    const auto it = j.find(key);
    if (it == j.end()) return;
    try {
        out = it->get<T>();
    } catch (const json::exception&) { // NOLINT(bugprone-empty-catch): malformed values keep their defaults
    }
}

LootConfig fromJson(const json& j) {
    LootConfig c;
    if (!j.is_object()) return c;
    int mode = 0, scope = 1;
    read(j, "name", c.name);
    read(j, "mode", mode);
    read(j, "hoard", c.hoard);
    read(j, "crTier", c.crTier);
    read(j, "scope", scope);
    read(j, "partyLevel", c.partyLevel);
    read(j, "partySize", c.partySize);
    read(j, "coinMultiplier", c.coinMultiplier);
    read(j, "objectMultiplier", c.objectMultiplier);
    read(j, "magicMultiplier", c.magicMultiplier);
    read(j, "goldShare", c.goldShare);
    read(j, "objectShare", c.objectShare);
    read(j, "magicShare", c.magicShare);
    read(j, "variance", c.variance);
    read(j, "rarityWeights", c.rarityWeights);
    read(j, "categoryWeights", c.categoryWeights);
    read(j, "sources", c.sources);
    read(j, "blocked", c.blocked);
    read(j, "pinned", c.pinned);
    if (!j.contains("edition")) c.edition = 0; // saved before 2024 tables existed: DMG only
    read(j, "edition", c.edition);
    c.edition = std::clamp(c.edition, 0, 2);
    read(j, "theme", c.theme);
    if (const auto it = j.find("prices"); it != j.end() && it->is_array() && it->size() == kRarityCount)
        for (std::size_t i = 0; i < kRarityCount; ++i)
            if ((*it)[i].is_array() && (*it)[i].size() == 2)
                c.prices[i] = {(*it)[i][0].get<int>(), (*it)[i][1].get<int>()};
    if (const auto it = j.find("budgetTable"); it != j.end() && it->is_array() && it->size() == 20)
        for (std::size_t i = 0; i < 20; ++i)
            if ((*it)[i].is_array() && (*it)[i].size() == 3)
                for (std::size_t k = 0; k < 3; ++k) c.budgetTable[i][k] = (*it)[i][k].get<int>();
    c.mode = mode == 1 ? LootMode::Budget : LootMode::DmgTables;
    c.scope = static_cast<BudgetScope>(std::clamp(scope, 0, 2));
    c.crTier = std::clamp(c.crTier, 0, static_cast<int>(std::size(kCrTiers)) - 1);
    c.partyLevel = std::clamp(c.partyLevel, 1, 20);
    c.partySize = std::clamp(c.partySize, 1, 12);
    return c;
}
} // namespace

std::string lootConfigToJson(const LootConfig& config) { return toJson(config).dump(2); }

std::optional<LootConfig> lootConfigFromJson(const std::string& text) {
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return std::nullopt;
    return fromJson(j);
}

std::optional<LootPresetFile> loadLootPresets(const std::string& path) {
    std::ifstream in(path);
    if (!in) return std::nullopt;
    std::stringstream ss;
    ss << in.rdbuf();
    const json j = json::parse(ss.str(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) return std::nullopt;
    LootPresetFile file;
    if (j.contains("last")) file.last = fromJson(j["last"]);
    for (const json& p : j.value("presets", json::array())) file.presets.push_back(fromJson(p));
    return file;
}

bool saveLootPresets(const std::string& path, const LootPresetFile& file) {
    json presets = json::array();
    for (const auto& p : file.presets) presets.push_back(toJson(p));
    const json j = {{"version", 1}, {"last", toJson(file.last)}, {"presets", presets}};
    // Write to a temporary file first so a crash can't leave a half-written presets file.
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp);
        if (!out) return false;
        out << j.dump(2);
        if (!out) return false;
    }
    std::remove(path.c_str());
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

// ---- Generation ----------------------------------------------------------------------------

namespace {
bool contains(const std::vector<std::string>& v, const std::string& s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}

// Rounds x up or down at random so that the expected value is x (e.g. 1.3 -> 1 or 2).
int stochasticRound(double x, Rng& rng) {
    if (x <= 0) return 0;
    const double floor = std::floor(x);
    const double frac = x - floor;
    return static_cast<int>(floor) + (rng.uniform(0, 9999) < frac * 10000 ? 1 : 0);
}

template <typename T>
std::size_t weightedIndex(const std::vector<T>& weights, Rng& rng) {
    double total = 0;
    for (const T& w : weights) total += w;
    double r = std::uniform_real_distribution<double>(0.0, total)(rng.engine());
    for (std::size_t i = 0; i < weights.size(); ++i) {
        if (r < weights[i]) return i;
        r -= weights[i];
    }
    return weights.size() - 1;
}

const ValuedTable* findObjectTable(const LootData* loot, bool art, int value) {
    if (!loot) return nullptr;
    return art ? loot->findArtObjects("DMG", value) : loot->findGems("DMG", value);
}

std::string randomEntry(const ValuedTable* table, int value, bool art, Rng& rng) {
    if (table && !table->entries.empty())
        return table->entries[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(table->entries.size()) - 1))];
    return std::to_string(value) + " gp " + (art ? "art object" : "gemstone");
}

// Changes the number of entries in each group by `multiplier`, adding new random entries
// from the same table when the count grows.
void scaleObjects(std::vector<TreasureGroup>& groups, double multiplier, const LootData* loot, bool art, Rng& rng) {
    for (TreasureGroup& g : groups) {
        const int target = stochasticRound(g.entries.size() * multiplier, rng);
        if (target < static_cast<int>(g.entries.size())) g.entries.resize(static_cast<std::size_t>(target));
        const ValuedTable* table = findObjectTable(loot, art, g.gpEach);
        while (static_cast<int>(g.entries.size()) < target) g.entries.push_back(randomEntry(table, g.gpEach, art, rng));
    }
    groups.erase(std::remove_if(groups.begin(), groups.end(), [](const TreasureGroup& g) { return g.entries.empty(); }),
                 groups.end());
}

void addObject(std::vector<TreasureGroup>& groups, int value, std::string entry) {
    for (TreasureGroup& g : groups)
        if (g.gpEach == value) {
            g.entries.push_back(std::move(entry));
            return;
        }
    groups.push_back({value, {std::move(entry)}});
    std::sort(groups.begin(), groups.end(),
              [](const TreasureGroup& a, const TreasureGroup& b) { return a.gpEach > b.gpEach; });
}

LootResult generateDmgTables(const LootData* loot, const ItemData* items, const LootConfig& c, Rng& rng) {
    const int cr = kCrTiers[static_cast<std::size_t>(std::clamp(c.crTier, 0, 3))].representativeCr;
    // Both editions: each roll uses one book's tables (and says which).
    const bool use2024 = c.edition == 1 || (c.edition == 2 && rng.uniform(0, 1) == 1);
    const std::string source = use2024 ? "XDMG" : "DMG";
    LootResult base = !loot     ? generateBasicLoot(cr, c.hoard, rng)
                      : c.hoard ? generateHoardLoot(*loot, items, cr, rng, source, c.theme)
                                : generateIndividualLoot(*loot, cr, rng, source);
    if (loot) base.tables = use2024 ? "2024 (XDMG)" : "2014 (DMG)";
    if (!loot) base.warnings.emplace_back("No 5etools loot data: coins only.");

    LootResult result;
    result.warnings = base.warnings;
    result.tables = base.tables;
    for (const auto& [coin, amount] : base.coins) {
        const int scaled = static_cast<int>(std::lround(amount * std::max(0.0f, c.coinMultiplier)));
        if (scaled > 0) result.coins[coin] = scaled;
    }
    result.gems = base.gems;
    result.artObjects = base.artObjects;
    scaleObjects(result.gems, std::max(0.0f, c.objectMultiplier), loot, false, rng);
    scaleObjects(result.artObjects, std::max(0.0f, c.objectMultiplier), loot, true, rng);

    const bool official = usesOfficialItemTables(c);
    for (const LootItem& rolled : base.magicItems) {
        // Rarity: from items.json when known, otherwise from the table letter.
        std::optional<int> rarity = rarityIndex(rolled.rarity);
        if (!rarity) rarity = tableRarity(rolled.table);
        const double weight = rarity ? c.rarityWeights[static_cast<std::size_t>(*rarity)] : 1.0;
        const int copies = stochasticRound(std::max(0.0f, c.magicMultiplier) * weight, rng);
        const MagicItemTable* table = loot ? loot->findMagicItemTable(source, rolled.table) : nullptr;
        for (int i = 0; i < copies; ++i) {
            if (official || !rarity || !items) {
                // Keep the official roll; extra copies roll again on the same table.
                LootItem item = i == 0                       ? rolled
                                : table                      ? rollMagicItem(*table, items, rng)
                                : use2024 && loot && c.hoard ? rollRandomByLevel(*loot, items, cr, c.theme, rng)
                                                             : rolled;
                item.table = rolled.table;
                result.magicItems.push_back(std::move(item));
            } else if (auto picked = pickMagicItem(*items, *rarity, c, rng)) {
                result.magicItems.push_back(std::move(*picked));
            }
        }
    }
    return result;
}

LootResult generateBudget(const LootData* loot, const ItemData* items, const LootConfig& c, Rng& rng) {
    LootResult result;
    const double spread = std::clamp(static_cast<double>(c.variance), 0.0, 0.9);
    const double factor = 1.0 + std::uniform_real_distribution<double>(-spread, spread)(rng.engine());
    const int total = std::max(0, static_cast<int>(std::lround(baseBudget(c) * factor)));

    double gold = std::max(0.0f, c.goldShare), objects = std::max(0.0f, c.objectShare),
           magic = std::max(0.0f, c.magicShare);
    if (gold + objects + magic <= 0) gold = 1;
    const double sum = gold + objects + magic;
    int magicBudget = static_cast<int>(total * magic / sum);
    int objectBudget = static_cast<int>(total * objects / sum);
    if (magicBudget > 0 && !items) {
        result.warnings.emplace_back("No items.json loaded: the magic item share was paid in gold.");
        magicBudget = 0;
    }

    // Magic items: buy items of weighted rarities while the budget allows.
    int magicLeft = magicBudget;
    std::array<float, kRarityCount> weights = c.rarityWeights;
    for (int guard = 0; guard < 60 && magicLeft > 0 && items; ++guard) {
        std::vector<double> w;
        std::vector<int> rarities;
        for (int r = 0; r < kRarityCount; ++r) {
            const PriceRange& price = c.prices[static_cast<std::size_t>(r)];
            if (weights[static_cast<std::size_t>(r)] > 0 && price.min <= magicLeft && price.min > 0) {
                w.push_back(weights[static_cast<std::size_t>(r)]);
                rarities.push_back(r);
            }
        }
        if (rarities.empty()) break;
        const int r = rarities[weightedIndex(w, rng)];
        const PriceRange& price = c.prices[static_cast<std::size_t>(r)];
        auto item = pickMagicItem(*items, r, c, rng);
        if (!item) {
            weights[static_cast<std::size_t>(r)] = 0; // nothing qualifies at this rarity
            continue;
        }
        item->valueGp = rng.uniform(price.min, std::max(price.min, std::min(price.max, magicLeft)));
        magicLeft -= item->valueGp;
        result.magicItems.push_back(std::move(*item));
    }
    if (magicBudget > 0 && result.magicItems.empty())
        result.warnings.emplace_back(
            "The magic item share was too small for any allowed rarity; paid in gold instead.");

    // Objects: gems and art in the DMG value tiers.
    std::vector<int> tiers = {7500, 5000, 2500, 1000, 750, 500, 250, 100, 50, 25, 10};
    int objectLeft = objectBudget;
    for (int count = 0; count < 60 && objectLeft >= tiers.back(); ++count) {
        std::vector<int> fits;
        for (int t : tiers)
            if (t <= objectLeft) fits.push_back(t);
        const int value =
            fits[static_cast<std::size_t>(rng.uniform(0, std::min<int>(3, static_cast<int>(fits.size())) - 1))];
        const bool gemTable = findObjectTable(loot, false, value) != nullptr;
        const bool artTable = findObjectTable(loot, true, value) != nullptr;
        bool art = artTable && (!gemTable || rng.uniform(0, 1) == 1);
        if (!loot) art = value == 25 || value == 250 || value == 750 || value == 2500 || value == 7500;
        addObject(art ? result.artObjects : result.gems, value,
                  randomEntry(findObjectTable(loot, art, value), value, art, rng));
        objectLeft -= value;
    }

    // Gold: the gold share plus anything the other shares couldn't spend.
    const int coinGp = total - (magicBudget - magicLeft) - (objectBudget - objectLeft);
    if (coinGp > 0) {
        // Mostly gold; a little platinum for large sums and some small change. Keeps the
        // number of coins reasonable (a 3% copper share of 4,000 gp would be 12,000 coins).
        const int pp = coinGp >= 1000 ? static_cast<int>(coinGp * 0.10 / 10) : 0;
        const int sp = static_cast<int>(std::min(coinGp * 0.04, 200.0) * 10);
        const int cp = static_cast<int>(std::min(coinGp * 0.01, 20.0) * 100);
        const int gp = coinGp - pp * 10 - sp / 10 - cp / 100;
        if (pp > 0) result.coins["pp"] = pp;
        if (gp > 0) result.coins["gp"] = gp;
        if (sp > 0) result.coins["sp"] = sp;
        if (cp > 0) result.coins["cp"] = cp;
    }
    return result;
}
} // namespace

std::optional<LootItem> pickMagicItem(const ItemData& items, int rarity, const LootConfig& c, Rng& rng) {
    std::vector<const Item*> candidates;
    std::vector<double> weights;
    for (const Item& item : items.items) {
        if (rarityIndex(item.rarity) != rarity) continue;
        if (!c.sources.empty() && !contains(c.sources, item.source)) continue;
        if (contains(c.blocked, item.name)) continue;
        const double w =
            c.categoryWeights[static_cast<std::size_t>(categorize(item))] * (contains(c.pinned, item.name) ? 5.0 : 1.0);
        if (w <= 0) continue;
        candidates.push_back(&item);
        weights.push_back(w);
    }
    if (candidates.empty()) return std::nullopt;
    const Item* chosen = candidates[weightedIndex(weights, rng)];
    LootItem result;
    result.name = chosen->name;
    result.rarity = chosen->rarity;
    result.source = chosen->source;
    return result;
}

LootResult generateCustomLoot(const LootData* loot, const ItemData* items, const LootConfig& config, Rng& rng) {
    return config.mode == LootMode::Budget ? generateBudget(loot, items, config, rng)
                                           : generateDmgTables(loot, items, config, rng);
}

} // namespace dnd

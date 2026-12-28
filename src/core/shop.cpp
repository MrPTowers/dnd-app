#include "core/shop.h"

#include "core/loot_custom.h"
#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>

namespace dnd {

namespace {

bool allowedSource(const std::vector<std::string>& sources, const std::string& source) {
    return sources.empty() || std::find(sources.begin(), sources.end(), source) != sources.end();
}

template <typename T>
const T& pick(const std::vector<T>& v, Rng& rng) {
    return v[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(v.size()) - 1))];
}

// Mundane item types a shop kind sells (5etools type codes without the book).
bool sellsMundane(ShopKind kind, const Item& item) {
    const std::string& t = item.type;
    const std::string name = toLower(item.name);
    switch (kind) {
    case ShopKind::GeneralStore: return t == "G" || t == "TG" || t == "FD" || t == "T" || t == "TAH";
    case ShopKind::Alchemist:
        return name.find("acid") != std::string::npos || name.find("alchemist") != std::string::npos ||
               name.find("antitoxin") != std::string::npos || name.find("poison") != std::string::npos ||
               name.find("oil") != std::string::npos || name.find("healer") != std::string::npos ||
               name.find("vial") != std::string::npos;
    case ShopKind::Bookseller:
        return name.find("book") != std::string::npos || name.find("ink") != std::string::npos ||
               name.find("paper") != std::string::npos || name.find("parchment") != std::string::npos ||
               name.find("map") != std::string::npos || t == "SCF";
    case ShopKind::Jeweler: return t == "TG" || name.find("jewel") != std::string::npos;
    case ShopKind::Temple:
        return name.find("holy") != std::string::npos || name.find("incense") != std::string::npos ||
               name.find("candle") != std::string::npos || name.find("emblem") != std::string::npos ||
               name.find("reliquary") != std::string::npos || name.find("amulet") != std::string::npos ||
               name.find("healer") != std::string::npos;
    default: return false;
    }
}

bool sellsMagic(ShopKind kind, const Item& item) {
    const ItemCategory c = categorize(item);
    switch (kind) {
    case ShopKind::Blacksmith:
        return c == ItemCategory::Weapon || c == ItemCategory::Armor || c == ItemCategory::Shield ||
               c == ItemCategory::Ammunition;
    case ShopKind::Alchemist: return c == ItemCategory::Potion;
    case ShopKind::MagicShop: return true;
    case ShopKind::Bookseller: return c == ItemCategory::Scroll;
    case ShopKind::Jeweler: return c == ItemCategory::Ring;
    case ShopKind::Temple: return c == ItemCategory::Potion || c == ItemCategory::Scroll;
    case ShopKind::GeneralStore: return c == ItemCategory::Potion;
    }
    return false;
}

// Share of the stock that is magic, by shop kind.
double magicShare(ShopKind kind) {
    switch (kind) {
    case ShopKind::MagicShop: return 1.0;
    case ShopKind::Alchemist: return 0.5;
    case ShopKind::Bookseller:
    case ShopKind::Temple: return 0.3;
    case ShopKind::Jeweler: return 0.25;
    case ShopKind::Blacksmith: return 0.15;
    case ShopKind::GeneralStore: return 0.05;
    }
    return 0.0;
}

int magicPrice(const Item& item, Rng& rng) {
    if (item.valueCp > 0) return std::max(1, item.valueCp / 100);
    const auto r = rarityIndex(item.rarity);
    if (!r) return 0;
    const PriceRange range = defaultRarityPrices()[static_cast<std::size_t>(*r)];
    // Consumables (potions, scrolls) cost half, as in Xanathar's Guide.
    const ItemCategory c = categorize(item);
    const int price = rng.uniform(range.min, range.max);
    return c == ItemCategory::Potion || c == ItemCategory::Scroll ? std::max(1, price / 2) : price;
}

// Category for including / excluding items (magic and mundane items, by 5etools type code).
StockCategory stockCategoryOf(const Item& item) {
    const std::string& t = item.type;
    if (t == "T" || t == "AT" || t == "INS" || t == "GS") return StockCategory::Tools;
    switch (categorize(item)) {
    case ItemCategory::Weapon:
    case ItemCategory::Ammunition: return StockCategory::Weapons;
    case ItemCategory::Armor:
    case ItemCategory::Shield: return StockCategory::Armor;
    case ItemCategory::Potion: return StockCategory::Potions;
    case ItemCategory::Scroll: return StockCategory::Scrolls;
    case ItemCategory::Wondrous: return isMagicItem(item) ? StockCategory::Wondrous : StockCategory::Gear;
    default: return StockCategory::Wondrous; // rings, wands, staffs, rods
    }
}

StockCategory stockCategoryOf(const BaseItem& item) {
    return item.flags.count("weapon") ? StockCategory::Weapons : StockCategory::Armor;
}

// Words that make an item fit a theme (matched in lower-case item names).
const std::vector<std::string>& themeWords(ShopTheme theme) {
    static const std::array<std::vector<std::string>, 6> words = {{
        {},
        {"elven", "elvish", "moon", "leaf", "silver", "bow", "rapier", "cloak", "lute", "flute", "herbalism"},
        {"dwarven", "axe", "hammer", "mithral", "adamantine", "pick", "mason", "smith", "plate", "ale", "brewer"},
        {"rope", "net", "trident", "sea", "water", "navigator", "spyglass", "harpoon", "fish", "compass", "oil"},
        {"drow", "spider", "dark", "shadow", "poison", "crossbow", "web", "torch", "lantern", "climb"},
        {"hunt", "trap", "bow", "climb", "ration", "tent", "bedroll", "javelin", "spear", "rope", "herbalism"},
    }};
    return words[static_cast<std::size_t>(theme)];
}

bool fitsTheme(ShopTheme theme, const std::string& name) {
    const std::string lower = toLower(name);
    const auto& words = themeWords(theme);
    return std::any_of(words.begin(), words.end(),
                       [&](const std::string& w) { return lower.find(w) != std::string::npos; });
}

// Picks from `pool`, nudged by the options: wealthier shops lean to pricier items, poor ones to
// cheaper; a theme makes fitting items likelier.
template <typename T, typename Price>
const T* choose(const std::vector<const T*>& pool, const ShopOptions& o, Rng& rng, Price price) {
    if (o.theme != ShopTheme::Any && rng.uniform(0, 1) == 0)
        for (int i = 0; i < 8; ++i) {
            const T* c = pick(pool, rng);
            if (fitsTheme(o.theme, c->name)) return c;
        }
    const T* best = pick(pool, rng);
    const int draws = o.wealth == Wealth::Opulent ? 2 : o.wealth == Wealth::Modest ? 0 : 1;
    for (int i = 0; i < draws; ++i) {
        const T* c = pick(pool, rng);
        if (o.wealth == Wealth::Poor ? price(*c) < price(*best) : price(*c) > price(*best)) best = c;
    }
    return best;
}

double stockFactor(StockAmount a) { return a == StockAmount::Few ? 0.6 : a == StockAmount::Many ? 1.5 : 1.0; }

double magicFactor(MagicAmount a) {
    static constexpr double f[] = {0.0, 0.5, 1.0, 2.0};
    return f[static_cast<int>(a)];
}

double wealthMagicFactor(Wealth w) {
    static constexpr double f[] = {0.5, 1.0, 1.3, 1.6};
    return f[static_cast<int>(w)];
}

// Healing potions an alchemist always has: common ones in any shop (at least 2), higher
// rarities when allowed, more of them in bigger, wealthier places with more magic.
void addHealingPotions(const ItemData& items, const std::vector<std::string>& sources, Settlement settlement,
                       const ShopOptions& o, Rng& rng, const std::function<bool(ShopItem)>& add) {
    if (!o.allows(StockCategory::Potions)) return;
    static const std::array<const char*, 4> names = {"Potion of Healing", "Potion of Greater Healing",
                                                     "Potion of Superior Healing", "Potion of Supreme Healing"};
    static const std::array<const char*, 4> rarities = {"common", "uncommon", "rare", "very rare"};
    static constexpr int fallbackPrice[] = {50, 150, 450, 1350};
    static constexpr double base[] = {5, 3, 2, 1};
    static constexpr double settlementFactor[] = {0.7, 1.0, 1.4, 2.0};
    static constexpr double magic[] = {0.5, 0.6, 1.0, 1.6};
    static constexpr double wealth[] = {0.6, 1.0, 1.3, 1.6};
    const int maxRarity = effectiveMaxRarity(settlement, o);
    for (int tier = 0; tier < 4; ++tier) {
        if (tier > 0 && tier > maxRarity) break;
        const double factor = base[tier] * settlementFactor[static_cast<int>(settlement)] *
                              magic[static_cast<int>(o.magic)] * wealth[static_cast<int>(o.wealth)] *
                              rng.uniform(50, 150) / 100.0;
        int quantity = static_cast<int>(std::lround(factor));
        if (tier == 0) quantity = std::max(2, quantity);
        if (quantity <= 0) continue;
        const Item* found = nullptr;
        for (const Item& item : items.items)
            if (toLower(item.name) == toLower(names[tier]) &&
                (found == nullptr || (allowedSource(sources, item.source) && !allowedSource(sources, found->source))))
                found = &item;
        ShopItem potion{names[tier],    found ? found->source : "DMG",
                        rarities[tier], found ? magicPrice(*found, rng) : fallbackPrice[tier],
                        quantity,       true};
        if (potion.priceGp <= 0) potion.priceGp = fallbackPrice[tier];
        add(std::move(potion));
    }
}
} // namespace

int maxRarityFor(Settlement settlement) { return static_cast<int>(settlement); }

int stockSizeFor(Settlement settlement) {
    static constexpr int sizes[] = {6, 10, 16, 24};
    return sizes[static_cast<int>(settlement)];
}

bool ShopOptions::operator==(const ShopOptions& o) const {
    return wealth == o.wealth && stock == o.stock && magic == o.magic && maxRarity == o.maxRarity &&
           categories == o.categories && price == o.price && theme == o.theme && attitude == o.attitude;
}

std::string serializeShopOptions(const ShopOptions& o) {
    return "w" + std::to_string(static_cast<int>(o.wealth)) + " s" + std::to_string(static_cast<int>(o.stock)) + " m" +
           std::to_string(static_cast<int>(o.magic)) + " r" + std::to_string(o.maxRarity) + " c" +
           std::to_string(o.categories) + " p" + std::to_string(static_cast<int>(o.price)) + " t" +
           std::to_string(static_cast<int>(o.theme)) + " a" + std::to_string(static_cast<int>(o.attitude));
}

ShopOptions parseShopOptions(const std::string& text) {
    ShopOptions o;
    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t end = std::min(text.find(' ', pos), text.size());
        const std::string part = text.substr(pos, end - pos);
        pos = end + 1;
        if (part.size() < 2) continue;
        int v = 0;
        try {
            v = std::stoi(part.substr(1));
        } catch (...) {
            continue;
        }
        auto in = [&](int hi) { return v >= 0 && v <= hi; };
        switch (part[0]) {
        case 'w':
            if (in(3)) o.wealth = static_cast<Wealth>(v);
            break;
        case 's':
            if (in(2)) o.stock = static_cast<StockAmount>(v);
            break;
        case 'm':
            if (in(3)) o.magic = static_cast<MagicAmount>(v);
            break;
        case 'r':
            if (v >= -1 && v <= 4) o.maxRarity = v;
            break;
        case 'c':
            if (v >= 0) o.categories = static_cast<unsigned>(v) & kAllStockCategories;
            break;
        case 'p':
            if (in(2)) o.price = static_cast<PriceLevel>(v);
            break;
        case 't':
            if (in(5)) o.theme = static_cast<ShopTheme>(v);
            break;
        case 'a':
            if (in(2)) o.attitude = static_cast<Attitude>(v);
            break;
        default: break;
        }
    }
    return o;
}

int startingMarkup(const ShopOptions& o) {
    static constexpr int price[] = {80, 100, 130};
    static constexpr int wealth[] = {-10, 0, 10, 25};
    static constexpr int attitude[] = {-10, 0, 20};
    return std::clamp(price[static_cast<int>(o.price)] + wealth[static_cast<int>(o.wealth)] +
                          attitude[static_cast<int>(o.attitude)],
                      50, 300);
}

int haggleDc(Attitude attitude) {
    static constexpr int dc[] = {10, 15, 20};
    return dc[static_cast<int>(attitude)];
}

int effectiveMaxRarity(Settlement settlement, const ShopOptions& o) {
    if (o.magic == MagicAmount::None) return -1;
    int r = maxRarityFor(settlement) + (o.wealth == Wealth::Poor ? -1 : o.wealth == Wealth::Opulent ? 1 : 0);
    r = std::clamp(r, 0, 4);
    if (o.maxRarity >= 0) r = std::min(r, o.maxRarity);
    return r;
}

Shop generateShop(const ItemData& items, ShopKind kind, Settlement settlement, const std::vector<std::string>& sources,
                  Rng& rng, const ShopOptions& options) {
    const ShopOptions& o = options;
    Shop shop;
    shop.kind = kind;
    shop.settlement = settlement;
    shop.options = o;
    shop.name = generateShopName(kind, rng, o.theme);
    const int total = std::max(1, static_cast<int>(std::lround(stockSizeFor(settlement) * stockFactor(o.stock))));
    const int maxRarity = effectiveMaxRarity(settlement, o);
    const int magicCount =
        maxRarity < 0 ? 0
                      : std::min(total, static_cast<int>(std::lround(total * magicShare(kind) * magicFactor(o.magic) *
                                                                     wealthMagicFactor(o.wealth))));

    std::vector<const Item*> mundane, magic;
    for (const Item& item : items.items) {
        if (!item.loot) continue;
        if (!allowedSource(sources, item.source) && !(item.rarity == "none" && allowedSource(sources, "PHB"))) continue;
        if (!o.allows(stockCategoryOf(item))) continue;
        if (item.rarity == "none" && sellsMundane(kind, item) && item.valueCp > 0) mundane.push_back(&item);
        const auto r = rarityIndex(item.rarity);
        if (r && *r <= maxRarity && sellsMagic(kind, item)) magic.push_back(&item);
    }
    std::vector<const BaseItem*> base;
    if (kind == ShopKind::Blacksmith)
        for (const auto& b : items.baseItems) {
            const bool gear = b.flags.count("weapon") || b.flags.count("armor") || b.type.rfind('S', 0) == 0;
            const bool modern = editionOf(b.edition, b.source) == 2024;
            const bool wanted =
                sources.empty() || std::any_of(sources.begin(), sources.end(),
                                               [&](const std::string& s) { return is2024Source(s) == modern; });
            if (gear && wanted && b.valueCp > 0 && o.allows(stockCategoryOf(b))) base.push_back(&b);
        }

    std::set<std::string> taken;
    auto add = [&](ShopItem item) {
        if (!taken.insert(toLower(item.name)).second) return false;
        shop.stock.push_back(std::move(item));
        return true;
    };
    if (kind == ShopKind::Alchemist) addHealingPotions(items, sources, settlement, o, rng, add);
    const auto itemPrice = [](const Item& i) { return i.valueCp > 0 ? i.valueCp : 0; };
    const auto rarityRank = [](const Item& i) { return rarityIndex(i.rarity).value_or(0); };
    const auto basePrice = [](const BaseItem& b) { return b.valueCp; };
    for (int i = 0, tries = 0; i < magicCount && !magic.empty() && tries < magicCount * 10; ++tries) {
        const Item& m = *choose(magic, o, rng, rarityRank);
        ShopItem s{m.name, m.source, m.rarity, magicPrice(m, rng), 1, true};
        if (add(std::move(s))) ++i;
    }
    for (int i = static_cast<int>(shop.stock.size()), tries = 0; i < total && tries < total * 10; ++tries) {
        const bool useBase = !base.empty() && (mundane.empty() || rng.uniform(0, 2) > 0);
        if (useBase) {
            const BaseItem& b = *choose(base, o, rng, basePrice);
            if (add({b.name, b.source, "none", std::max(1, b.valueCp / 100), rng.uniform(1, 3), false})) ++i;
        } else if (!mundane.empty()) {
            const Item& m = *choose(mundane, o, rng, itemPrice);
            if (add({m.name, m.source, "none", std::max(1, m.valueCp / 100), rng.uniform(1, 10), false})) ++i;
        } else {
            break;
        }
    }
    std::sort(shop.stock.begin(), shop.stock.end(), [](const ShopItem& a, const ShopItem& b) {
        if (a.magic != b.magic) return a.magic;
        return a.priceGp > b.priceGp;
    });
    return shop;
}

std::string generateShopName(ShopKind kind, Rng& rng, ShopTheme theme) {
    static const std::array<std::vector<std::string>, 6> themed = {{
        {"Gilded", "Rusty", "Silver", "Crooked", "Merry", "Hidden", "Golden", "Old", "Wandering", "Copper"},
        {"Moonlit", "Silverleaf", "Starbloom", "Willow", "Dawnsong", "Thistle"},
        {"Ironbound", "Deepstone", "Granite", "Copperbeard", "Stoutheart", "Anvilborn"},
        {"Salty", "Tidewater", "Anchored", "Driftwood", "Barnacle", "Seaspray"},
        {"Lightless", "Webbed", "Fungal", "Gloom", "Deepshade", "Echoing"},
        {"Trailworn", "Pinewood", "Hunter's", "Lone", "Muddy", "Wayfarer's"},
    }};
    const std::vector<std::string>& adjectives = themed[static_cast<std::size_t>(theme)];
    static const std::array<std::vector<std::string>, 7> nouns = {{
        {"Lantern", "Barrel", "Wagon", "Satchel", "Hearth"},
        {"Anvil", "Hammer", "Forge", "Blade", "Tongs"},
        {"Cauldron", "Phial", "Mortar", "Toad", "Alembic"},
        {"Wand", "Star", "Owl", "Sigil", "Orb"},
        {"Quill", "Tome", "Scroll", "Inkwell", "Page"},
        {"Gem", "Ring", "Crown", "Locket", "Chalice"},
        {"Candle", "Censer", "Dawn", "Halo", "Shrine"},
    }};
    static const std::array<const char*, 7> suffixes = {"Goods", "Smithy", "Remedies", "Curios",
                                                        "Books", "Jewels", "Offerings"};
    const auto k = static_cast<std::size_t>(kind);
    const std::string base = pick(adjectives, rng) + " " + pick(nouns[k], rng);
    return rng.uniform(0, 1) == 0 ? "The " + base : base + " " + suffixes[k];
}

int priceWithMarkup(int priceGp, int markupPercent) {
    if (priceGp <= 0) return 0;
    return std::max(1, static_cast<int>(std::lround(priceGp * markupPercent / 100.0)));
}

int haggle(int markupPercent, int rollTotal, int dc) {
    const int margin = rollTotal - dc;
    const int steps = std::clamp(margin >= 0 ? margin / 5 + 1 : -((-margin - 1) / 5 + 1), -3, 3);
    return std::clamp(markupPercent - steps * 10, 50, 300);
}

std::string shopNoteText(const Shop& shop, int markupPercent, const std::string& owner,
                         const std::vector<std::string>& ownerLines) {
    Note note = Note::parse("");
    std::vector<std::string> tags = {"shop", "dnd-toolbox/shop"};
    if (!shop.place.empty()) tags.insert(tags.begin() + 1, "building"); // one of the town's
    note.setList("tags", tags);
    note.set("type", kShopKindNames[static_cast<std::size_t>(shop.kind)]);
    note.set("settlement", kSettlementNames[static_cast<std::size_t>(shop.settlement)]);
    if (!shop.place.empty()) note.set("location", "[[" + shop.place + "]]");
    if (!owner.empty()) note.set("owner", "[[" + owner + "]]");
    if (shop.options.wealth != Wealth::Modest)
        note.set("wealth", kWealthNames[static_cast<std::size_t>(shop.options.wealth)]);
    if (shop.options.theme != ShopTheme::Any)
        note.set("theme", kShopThemeNames[static_cast<std::size_t>(shop.options.theme)]);
    std::string body = "# " + shop.name + "\n\n";
    body += "*" + std::string(kShopKindNames[static_cast<std::size_t>(shop.kind)]) + ", " +
            toLower(kSettlementNames[static_cast<std::size_t>(shop.settlement)]) + "*" +
            (shop.place.empty() ? std::string() : " in [[" + shop.place + "]]") + "\n\n";
    if (!owner.empty()) {
        body += "## Shopkeeper\n\n**[[" + owner + "]]**\n";
        for (const auto& l : ownerLines) body += l + "\n";
        body += "\n";
    }
    body += "## Stock\n\n| Item | Rarity | Qty | Price |\n| --- | --- | --- | --- |\n";
    for (const auto& item : shop.stock) {
        std::string name = item.name;
        for (std::size_t pos = 0; (pos = name.find('|', pos)) != std::string::npos; pos += 2)
            name.replace(pos, 1, "\\|");
        body += "| " + name + " | " + (item.magic ? item.rarity : std::string("mundane")) + " | " +
                std::to_string(item.quantity) + " | " + std::to_string(priceWithMarkup(item.priceGp, markupPercent)) +
                " gp |\n";
    }
    if (markupPercent > 100) body += "\nPrices include a " + std::to_string(markupPercent - 100) + "% markup.\n";
    if (markupPercent < 100) body += "\nPrices include a " + std::to_string(100 - markupPercent) + "% discount.\n";
    note.body = body;
    return note.serialize();
}

int lootEntryValue(const std::string& heading) {
    const auto close = heading.rfind(" gp)");
    if (close == std::string::npos) return 0;
    const auto open = heading.rfind('(', close);
    if (open == std::string::npos) return 0;
    std::string digits;
    for (char c : heading.substr(open + 1, close - open - 1))
        if (std::isdigit(static_cast<unsigned char>(c))) digits += c;
    return digits.empty() ? 0 : std::stoi(digits);
}

} // namespace dnd

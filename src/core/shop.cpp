#include "core/shop.h"

#include "core/loot_custom.h"
#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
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

} // namespace

int maxRarityFor(Settlement settlement) { return static_cast<int>(settlement); }

int stockSizeFor(Settlement settlement) {
    static constexpr int sizes[] = {6, 10, 16, 24};
    return sizes[static_cast<int>(settlement)];
}

Shop generateShop(const ItemData& items, ShopKind kind, Settlement settlement, const std::vector<std::string>& sources,
                  Rng& rng) {
    Shop shop;
    shop.kind = kind;
    shop.settlement = settlement;
    shop.name = generateShopName(kind, rng);
    const int total = stockSizeFor(settlement);
    const int magicCount = static_cast<int>(std::lround(total * magicShare(kind)));
    const int maxRarity = maxRarityFor(settlement);

    std::vector<const Item*> mundane, magic;
    for (const Item& item : items.items) {
        if (!allowedSource(sources, item.source) && !(item.rarity == "none" && allowedSource(sources, "PHB"))) continue;
        if (item.rarity == "none" && sellsMundane(kind, item) && item.valueCp > 0) mundane.push_back(&item);
        const auto r = rarityIndex(item.rarity);
        if (r && *r <= maxRarity && sellsMagic(kind, item)) magic.push_back(&item);
    }
    std::vector<const BaseItem*> base;
    if (kind == ShopKind::Blacksmith)
        for (const auto& b : items.baseItems) {
            const bool gear = b.flags.count("weapon") || b.flags.count("armor") || b.type.rfind('S', 0) == 0;
            const bool modern = is2024Source(b.source);
            const bool wanted =
                sources.empty() || std::any_of(sources.begin(), sources.end(),
                                               [&](const std::string& s) { return is2024Source(s) == modern; });
            if (gear && wanted && b.valueCp > 0) base.push_back(&b);
        }

    std::set<std::string> taken;
    auto add = [&](ShopItem item) {
        if (!taken.insert(toLower(item.name)).second) return false;
        shop.stock.push_back(std::move(item));
        return true;
    };
    for (int i = 0, tries = 0; i < magicCount && !magic.empty() && tries < magicCount * 10; ++tries) {
        const Item& m = *pick(magic, rng);
        ShopItem s{m.name, m.source, m.rarity, magicPrice(m, rng), 1, true};
        if (add(std::move(s))) ++i;
    }
    for (int i = static_cast<int>(shop.stock.size()), tries = 0; i < total && tries < total * 10; ++tries) {
        const bool useBase = !base.empty() && (mundane.empty() || rng.uniform(0, 2) > 0);
        if (useBase) {
            const BaseItem& b = *pick(base, rng);
            if (add({b.name, b.source, "none", std::max(1, b.valueCp / 100), rng.uniform(1, 3), false})) ++i;
        } else if (!mundane.empty()) {
            const Item& m = *pick(mundane, rng);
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

std::string generateShopName(ShopKind kind, Rng& rng) {
    static const std::vector<std::string> adjectives = {"Gilded", "Rusty",  "Silver", "Crooked",   "Merry",
                                                        "Hidden", "Golden", "Old",    "Wandering", "Copper"};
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

int haggle(int markupPercent, int rollTotal) {
    const int margin = rollTotal - 15;
    const int steps = std::clamp(margin >= 0 ? margin / 5 + 1 : -((-margin - 1) / 5 + 1), -3, 3);
    return std::clamp(markupPercent - steps * 10, 50, 300);
}

std::string shopNoteText(const Shop& shop, int markupPercent, const std::string& owner,
                         const std::vector<std::string>& ownerLines) {
    Note note = Note::parse("");
    note.setList("tags", {"shop", "dnd-toolbox/shop"});
    note.set("type", kShopKindNames[static_cast<std::size_t>(shop.kind)]);
    note.set("settlement", kSettlementNames[static_cast<std::size_t>(shop.settlement)]);
    if (!owner.empty()) note.set("owner", "[[" + owner + "]]");
    std::string body = "# " + shop.name + "\n\n";
    body += "*" + std::string(kShopKindNames[static_cast<std::size_t>(shop.kind)]) + ", " +
            toLower(kSettlementNames[static_cast<std::size_t>(shop.settlement)]) + "*\n\n";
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
    if (markupPercent != 100) body += "\nPrices include a " + std::to_string(markupPercent - 100) + "% markup.\n";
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

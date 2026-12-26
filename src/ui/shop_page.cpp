// Shops page: stock for a kind of shop by settlement size, with a shopkeeper, prices,
// markup and haggling, and notes for the vault (in the vault layout's shops folder).

#include "core/dice_roller.h"
#include "core/loot_custom.h"
#include "core/names.h"
#include "core/npc.h"
#include "core/settlements.h"
#include "core/shop.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <optional>
#include <string>
#include <type_traits>
#include <vector>

namespace MyApp {

namespace {

struct ShopPageState {
    bool loaded = false; // choices read from the settings
    int kind = 0;
    int settlement = 1;
    int edition = 2; // 0 2014, 1 2024, 2 both
    dnd::ShopOptions options;
    int markup = 100;
    int persuasion = 0;
    std::optional<dnd::Shop> shop;
    std::optional<dnd::Npc> owner;
    std::string place; // a settlement note picked from the vault (#452)
    std::vector<dnd::SettlementInfo> settlements;
    int settlementsFor = -1;
};

ShopPageState& state() {
    static ShopPageState s;
    if (!s.loaded) {
        const dnd::Settings& st = settings();
        s.kind = st.shopKind;
        s.settlement = st.shopSettlement;
        s.edition = st.shopEdition;
        s.options = dnd::parseShopOptions(st.shopOptions);
        s.loaded = true;
    }
    return s;
}

// Saves the page's choices when they change, so they are the same next time.
void Remember(const ShopPageState& s) {
    dnd::Settings& st = settings();
    const std::string options = dnd::serializeShopOptions(s.options);
    if (st.shopKind == s.kind && st.shopSettlement == s.settlement && st.shopEdition == s.edition &&
        st.shopOptions == options)
        return;
    st.shopKind = s.kind;
    st.shopSettlement = s.settlement;
    st.shopEdition = s.edition;
    st.shopOptions = options;
    saveSettings();
}

std::vector<std::string> sourcesFor(int edition) {
    if (edition == 0) return {"PHB", "DMG"};
    if (edition == 1) return {"XPHB", "XDMG"};
    return {"PHB", "DMG", "XPHB", "XDMG"};
}

dnd::Npc makeOwner(dnd::ShopKind kind, dnd::Rng& rng) {
    static const auto names = dnd::loadNameTables(dnd::assetPath("data/names.txt"));
    static const auto tables = dnd::loadNpcTables(dnd::assetPath("data/npc.txt"));
    dnd::Npc previous;
    static const char* occupations[] = {"Shopkeeper", "Blacksmith", "Alchemist",     "Arcane merchant",
                                        "Bookseller", "Jeweler",    "Temple acolyte"};
    previous.get(dnd::NpcField::Occupation) = occupations[static_cast<int>(kind)];
    previous.statblock = "Commoner";
    std::array<bool, dnd::kNpcFieldCount> locked{};
    locked[static_cast<std::size_t>(dnd::NpcField::Occupation)] = true;
    return dnd::generateNpc(tables, names, {}, rng, &previous, locked);
}

void generate(ToolContext& ctx, ShopPageState& s) {
    FiveToolsStore& store = fiveTools();
    store.ensureReady();
    if (!store.hasItems()) {
        Toast("Load the 5etools data (items.json) to stock shops", ToastKind::Warning);
        return;
    }
    const auto kind = static_cast<dnd::ShopKind>(s.kind);
    s.shop = dnd::generateShop(*store.data.items, kind, static_cast<dnd::Settlement>(s.settlement),
                               sourcesFor(s.edition), ctx.rng, s.options);
    s.shop->place = s.place;
    s.owner = makeOwner(kind, ctx.rng);
    s.markup = dnd::startingMarkup(s.options);
    if (s.shop->stock.empty()) Toast("Nothing in the data matches these shop options", ToastKind::Warning);
    PushHistory("shops", ICON_FA_STORE, "Shop",
                s.shop->name + " (" + dnd::kShopKindNames[static_cast<std::size_t>(s.kind)] + ", " +
                    std::to_string(s.shop->stock.size()) + " items)");
}

std::string stockText(const ShopPageState& s) {
    std::string text = s.shop->name + "\n";
    for (const auto& item : s.shop->stock)
        text += "- " + item.name + (item.quantity > 1 ? " x" + std::to_string(item.quantity) : "") + ": " +
                std::to_string(dnd::priceWithMarkup(item.priceGp, s.markup)) + " gp\n";
    return text;
}

void SaveShopNote(const ShopPageState& s) {
    if (!vaultStore().ready() || !s.shop) return;
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string folder = LayoutFolder("shop", s.shop->place);
    const std::string rel = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(s.shop->name) + ".md";
    if (dnd::fileStamp(vault.absolutePath(rel)).exists) {
        Toast("A note called " + rel + " already exists", ToastKind::Warning);
        return;
    }
    const std::string owner = s.owner ? s.owner->get(dnd::NpcField::Name) : "";
    const auto lines = s.owner ? dnd::npcSummaryLines(*s.owner) : std::vector<std::string>{};
    CreateVaultNote(rel, dnd::shopNoteText(*s.shop, s.markup, owner, lines));
}

// "More options": wealth, stock size, magic, categories, prices, theme and attitude.
void DrawMoreOptions(ShopPageState& s) {
    dnd::ShopOptions& o = s.options;
    const bool changed = !(o == dnd::ShopOptions{});
    const std::string header =
        std::string(ICON_FA_SLIDERS "  More options") + (changed ? " (changed)" : "") + "###shop_more";
    if (!ImGui::TreeNode(header.c_str())) return;
    auto segmented = [](const char* id, const auto& names, auto& value) {
        int index = static_cast<int>(value);
        if (ui::SegmentedControl(id, names.data(), static_cast<int>(names.size()), &index))
            value = static_cast<std::remove_reference_t<decltype(value)>>(index);
    };
    auto label = [](const char* text) {
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text);
        ImGui::TableNextColumn();
    };
    if (ImGui::BeginTable("##more", 2, ImGuiTableFlags_SizingFixedFit)) {
        label("Wealth");
        segmented("wealth", dnd::kWealthNames, o.wealth);
        ui::Tooltip("Of the area: prices, how fine the goods are, and how much (and how rare) the magic is");
        label("Stock");
        segmented("stock", dnd::kStockAmountNames, o.stock);
        label("Magic items");
        segmented("magic", dnd::kMagicAmountNames, o.magic);
        ImGui::SameLine(0, 16);
        static const char* rarities[] = {"Up to: by settlement", "Up to: common",    "Up to: uncommon",
                                         "Up to: rare",          "Up to: very rare", "Up to: legendary"};
        int cap = o.maxRarity + 1;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11);
        if (ImGui::Combo("##cap", &cap, rarities, 6)) o.maxRarity = cap - 1;
        ui::Tooltip("Highest rarity for sale. By settlement: village common ... metropolis very rare (one less if "
                    "poor, one more if opulent).");
        label("Sells");
        for (std::size_t i = 0; i < dnd::kStockCategoryNames.size(); ++i) {
            if (i > 0) ImGui::SameLine();
            const unsigned bit = 1U << i;
            bool on = (o.categories & bit) != 0;
            if (ImGui::Checkbox(dnd::kStockCategoryNames[i], &on))
                o.categories = on ? o.categories | bit : o.categories & ~bit;
        }
        label("Prices");
        segmented("price", dnd::kPriceLevelNames, o.price);
        ui::Tooltip("Starting price level (also moved by wealth and the shopkeeper's attitude)");
        label("Shopkeeper");
        segmented("attitude", dnd::kAttitudeNames, o.attitude);
        ui::Tooltip("Haggling DC: friendly 10, neutral 15, hostile 20. Friendly ones start cheaper, hostile pricier.");
        label("Theme");
        int theme = static_cast<int>(o.theme);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
        if (ImGui::Combo("##theme", &theme, dnd::kShopThemeNames.data(), static_cast<int>(dnd::kShopThemeNames.size())))
            o.theme = static_cast<dnd::ShopTheme>(theme);
        ui::Tooltip("Makes fitting items likelier and flavors the shop's name");
        ImGui::EndTable();
    }
    ImGui::BeginDisabled(!changed);
    if (ui::Button(ICON_FA_ROTATE_LEFT "  Reset options")) o = dnd::ShopOptions{};
    ImGui::EndDisabled();
    ImGui::TreePop();
}

void DrawControls(ToolContext& ctx, ShopPageState& s) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11);
    ImGui::Combo("##kind", &s.kind, dnd::kShopKindNames.data(), static_cast<int>(dnd::kShopKindNames.size()));
    // A settlement from the vault sets the size from its type or population (#452).
    if (vaultStore().ready()) {
        if (s.settlementsFor != WorldViewGeneration()) {
            s.settlements = dnd::vaultSettlements(vaultStore().index());
            s.settlements.erase(std::remove_if(s.settlements.begin(), s.settlements.end(),
                                               [](const dnd::SettlementInfo& i) { return !InShownWorld(i.path); }),
                                s.settlements.end());
            s.settlementsFor = WorldViewGeneration();
        }
        if (!s.settlements.empty()) {
            std::vector<std::string> labels;
            int pick = -1;
            for (std::size_t i = 0; i < s.settlements.size(); ++i) {
                labels.push_back(s.settlements[i].title);
                if (s.settlements[i].title == s.place) pick = static_cast<int>(i);
            }
            const float w = ImGui::GetFontSize() * 11;
            ui::FlowSameLine(w);
            if (ui::SearchCombo("##place", labels, &pick, "Any settlement", w)) {
                if (pick >= 0) {
                    const auto& where = s.settlements[static_cast<std::size_t>(pick)];
                    s.place = where.title;
                    s.settlement = static_cast<int>(dnd::settlementSize(where));
                } else {
                    s.place.clear();
                }
            }
            if (const auto* where = dnd::findSettlement(s.settlements, s.place)) {
                const std::string summary = dnd::settlementSummary(*where);
                ui::Tooltip((where->title + ": " + (summary.empty() ? "no type or population set" : summary) +
                             ". Sets the size; the shop's note links it.")
                                .c_str());
            } else
                ui::Tooltip("A settlement from your vault: its type (or population) sets the size, and the shop's "
                            "note links it");
        }
    }
    // The row wraps when it runs out of room (the Clear button stuck out at 1100 px).
    ui::FlowSameLine(ui::SegmentedControlWidth(dnd::kSettlementNames.data(), 4));
    ui::SegmentedControl("settlement", dnd::kSettlementNames.data(), 4, &s.settlement);
    ui::Tooltip("Bigger settlements have more stock and rarer magic items (village: common ... metropolis: very rare)");
    const char* editions[] = {"2014", "2024", "Both"};
    ui::FlowSameLine(ui::SegmentedControlWidth(editions, 3));
    ui::SegmentedControl("edition", editions, 3, &s.edition);
    const char* stock = ICON_FA_STORE "  Stock the shop";
    ui::FlowSameLine(ui::ButtonWidth(stock), 16);
    if (ui::PrimaryButton(stock)) generate(ctx, s);
    if (s.shop) {
        const char* clear = ICON_FA_XMARK "  Clear";
        ui::FlowSameLine(ui::ButtonWidth(clear));
        if (ui::Button(clear)) {
            s.shop.reset();
            s.owner.reset();
        }
    }
    DrawMoreOptions(s);
}

void DrawShop(ToolContext& ctx, ShopPageState& s) {
    const Palette& p = palette();
    if (!s.shop) {
        ui::EmptyState(ICON_FA_STORE, "Pick a shop and a settlement, then stock it.");
        return;
    }
    const dnd::Shop& shop = *s.shop;
    {
        ScopedFont font(fonts().heading, 1.5f);
        ImGui::TextUnformatted(shop.name.c_str());
    }
    std::string where = dnd::toLower(dnd::kSettlementNames[static_cast<std::size_t>(shop.settlement)]);
    if (shop.options.wealth != dnd::Wealth::Modest)
        where = dnd::toLower(dnd::kWealthNames[static_cast<std::size_t>(shop.options.wealth)]) + " " + where;
    std::string kind = dnd::kShopKindNames[static_cast<std::size_t>(shop.kind)];
    if (shop.options.theme != dnd::ShopTheme::Any)
        kind =
            std::string(dnd::kShopThemeNames[static_cast<std::size_t>(shop.options.theme)]) + " " + dnd::toLower(kind);
    ui::WrapText(p.textMuted, kind + " in a " + where + (shop.place.empty() ? "" : " (" + shop.place + ")") + "; " +
                                  dnd::toLower(dnd::kAttitudeNames[static_cast<std::size_t>(shop.options.attitude)]) +
                                  " shopkeeper");
    if (s.owner) {
        const dnd::Npc& o = *s.owner;
        // One sentence that wraps at the edge (three SameLine texts ran past it).
        ui::WrapText(p.textMuted, ICON_FA_USER "  Shopkeeper: " + o.get(dnd::NpcField::Name) + ", " +
                                      dnd::toLower(o.get(dnd::NpcField::Ancestry)) + " " +
                                      dnd::toLower(o.get(dnd::NpcField::Gender)) + " - " +
                                      dnd::toLower(o.get(dnd::NpcField::Trait)) + "; " +
                                      dnd::toLower(o.get(dnd::NpcField::Voice)) + " voice; " +
                                      dnd::toLower(o.get(dnd::NpcField::Quirk)));
    }
    ImGui::Spacing();
    // Prices: markup slider and haggling.
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    ImGui::SliderInt("##markup", &s.markup, 50, 200, "Prices %d%%");
    ui::Tooltip("100% = list price. Double-click to type.");
    ImGui::SameLine(0, 16);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ui::InputInt("Persuasion", &s.persuasion, 0);
    ImGui::SameLine();
    if (ui::Button(ICON_FA_HANDSHAKE "  Haggle")) {
        const auto r = dnd::DiceExpression::parse("1d20" + std::string(s.persuasion >= 0 ? "+" : "") +
                                                  std::to_string(s.persuasion))
                           ->roll(ctx.rng);
        const int before = s.markup;
        const int dc = dnd::haggleDc(shop.options.attitude);
        s.markup = dnd::haggle(s.markup, r.total, dc);
        const std::string text = "Haggle: " + r.breakdown + " vs DC " + std::to_string(dc) + " -> prices " +
                                 std::to_string(s.markup) + "%" +
                                 (s.markup < before   ? " (cheaper)"
                                  : s.markup > before ? " (pricier)"
                                                      : "");
        Toast(ICON_FA_HANDSHAKE "  " + text, s.markup <= before ? ToastKind::Success : ToastKind::Warning);
        PushHistory("shops", ICON_FA_HANDSHAKE, "Haggle", text);
    }
    ui::Tooltip(("Persuasion check vs DC " + std::to_string(dnd::haggleDc(shop.options.attitude)) +
                 " (by the shopkeeper's attitude): 10% off per 5 points over (up to 30%); failing raises prices")
                    .c_str());

    ImGui::Spacing();
    const bool give = campaigns().active(); // a Give column: to a character or the party stash (#383)
    if (ImGui::BeginTable("##stock", give ? 5 : 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Rarity", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9);
        ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3);
        ImGui::TableSetupColumn("Price", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6);
        if (give) ImGui::TableSetupColumn("##give", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 2);
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < shop.stock.size(); ++i) {
            const auto& item = shop.stock[i];
            ImGui::PushID(static_cast<int>(i)); // rows can share a rarity, so chips need their own IDs
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const ImVec4 color = item.magic ? ui::RarityColor(item.rarity) : p.text;
            ImGui::TextColored(color, "%s %s", item.magic ? ICON_FA_WAND_SPARKLES : " ", item.name.c_str());
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ui::Tooltip("Show this item in the Reference");
            }
            if (ImGui::IsItemClicked()) OpenReferenceLink("item:" + item.name + "|" + item.source);
            ImGui::SameLine();
            const bool modern = dnd::is2024Source(item.source);
            ui::FitTextColored(modern ? p.info : p.textMuted, (modern ? "2024 " : "2014 ") + item.source);
            ImGui::TableNextColumn();
            if (item.magic)
                ui::Chip(item.rarity.c_str(), color);
            else
                ImGui::TextColored(p.textMuted, "mundane");
            ImGui::TableNextColumn();
            ImGui::Text("%d", item.quantity);
            ImGui::TableNextColumn();
            ImGui::Text("%d gp", dnd::priceWithMarkup(item.priceGp, s.markup));
            if (give) {
                ImGui::TableNextColumn();
                DrawGiveMenu("give", item.name, 1, dnd::is2024Source(item.source) ? 2024 : 2014);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    ui::CopyButton("copy_stock", stockText(s), "Copy the stock list");
    if (vaultStore().ready()) {
        ImGui::SameLine();
        if (ui::Button(ICON_FA_FILE_CIRCLE_PLUS "  Save shop note")) SaveShopNote(s);
        ui::Tooltip(("Shop, shopkeeper and stock as a note in " + LayoutFolder("shop", s.shop->place)).c_str());
        if (s.owner) {
            ImGui::SameLine();
            if (ui::Button(ICON_FA_USER_PLUS "  Save shopkeeper as NPC note"))
                OpenNpcNoteDialog(s.owner->get(dnd::NpcField::Name), dnd::npcSummaryLines(*s.owner),
                                  {{"race", s.owner->get(dnd::NpcField::Ancestry)},
                                   {"occupation", s.owner->get(dnd::NpcField::Occupation)},
                                   {"location", "[[" + s.shop->name + "]]"}});
        }
    }
    ImGui::SameLine();
    if (ui::Button(ICON_FA_ROTATE "  Restock")) generate(ctx, s);
}

} // namespace

void DrawShopPage(ToolContext& ctx) {
    ShopPageState& s = state();
    Remember(s);
    ui::BeginCard("shop_controls");
    DrawControls(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("shop_result");
    DrawShop(ctx, s);
    ui::EndCard();
    DrawNpcNoteDialog(ctx);
}

void DemoShop(ToolContext& ctx) {
    ShopPageState& s = state();
    s.kind = 1;
    generate(ctx, s);
}

} // namespace MyApp

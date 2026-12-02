// Shops page: stock for a kind of shop by settlement size, with a shopkeeper, prices,
// markup and haggling, and notes for the vault (in the vault layout's shops folder).

#include "core/dice_roller.h"
#include "core/loot_custom.h"
#include "core/names.h"
#include "core/npc.h"
#include "core/shop.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <optional>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct ShopPageState {
    int kind = 0;
    int settlement = 1;
    int edition = 2; // 0 2014, 1 2024, 2 both
    int markup = 100;
    int persuasion = 0;
    std::optional<dnd::Shop> shop;
    std::optional<dnd::Npc> owner;
};

ShopPageState& state() {
    static ShopPageState s;
    return s;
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
    store.ensureLoaded();
    if (!store.hasItems()) {
        Toast("Load the 5etools data (items.json) to stock shops", ToastKind::Warning);
        return;
    }
    const auto kind = static_cast<dnd::ShopKind>(s.kind);
    s.shop = dnd::generateShop(*store.data.items, kind, static_cast<dnd::Settlement>(s.settlement),
                               sourcesFor(s.edition), ctx.rng);
    s.owner = makeOwner(kind, ctx.rng);
    s.markup = 100;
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
    const std::string folder = LayoutFolder("shop");
    const std::string rel = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(s.shop->name) + ".md";
    if (dnd::fileStamp(vault.absolutePath(rel)).exists) {
        Toast("A note called " + rel + " already exists", ToastKind::Warning);
        return;
    }
    const std::string owner = s.owner ? s.owner->get(dnd::NpcField::Name) : "";
    const auto lines = s.owner ? dnd::npcSummaryLines(*s.owner) : std::vector<std::string>{};
    std::string error;
    if (dnd::writeFileAtomic(vault.absolutePath(rel), dnd::shopNoteText(*s.shop, s.markup, owner, lines), &error)) {
        vaultStore().refreshSoon();
        Toast("Created " + rel, ToastKind::Success);
    } else {
        Toast("Couldn't create the note: " + error, ToastKind::Error);
    }
}

void DrawControls(ToolContext& ctx, ShopPageState& s) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11);
    ImGui::Combo("##kind", &s.kind, dnd::kShopKindNames.data(), static_cast<int>(dnd::kShopKindNames.size()));
    ImGui::SameLine();
    ui::SegmentedControl("settlement", dnd::kSettlementNames.data(), 4, &s.settlement);
    ui::Tooltip("Bigger settlements have more stock and rarer magic items (village: common ... metropolis: very rare)");
    ImGui::SameLine();
    const char* editions[] = {"2014", "2024", "Both"};
    ui::SegmentedControl("edition", editions, 3, &s.edition);
    ImGui::SameLine(0, 16);
    if (ui::PrimaryButton(ICON_FA_STORE "  Stock the shop")) generate(ctx, s);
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
    ImGui::TextColored(p.textMuted, "%s in a %s", dnd::kShopKindNames[static_cast<std::size_t>(shop.kind)],
                       dnd::toLower(dnd::kSettlementNames[static_cast<std::size_t>(shop.settlement)]).c_str());
    if (s.owner) {
        const dnd::Npc& o = *s.owner;
        ImGui::TextColored(p.textMuted, ICON_FA_USER "  Shopkeeper:");
        ImGui::SameLine();
        ImGui::Text("%s, %s %s", o.get(dnd::NpcField::Name).c_str(),
                    dnd::toLower(o.get(dnd::NpcField::Ancestry)).c_str(),
                    dnd::toLower(o.get(dnd::NpcField::Gender)).c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "- %s; %s voice; %s", dnd::toLower(o.get(dnd::NpcField::Trait)).c_str(),
                           dnd::toLower(o.get(dnd::NpcField::Voice)).c_str(),
                           dnd::toLower(o.get(dnd::NpcField::Quirk)).c_str());
    }
    ImGui::Spacing();
    // Prices: markup slider and haggling.
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    ImGui::SliderInt("##markup", &s.markup, 50, 200, "Prices %d%%");
    ui::Tooltip("100% = list price. Double-click to type.");
    ImGui::SameLine(0, 16);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ImGui::InputInt("Persuasion", &s.persuasion, 0);
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_HANDSHAKE "  Haggle")) {
        const auto r = dnd::DiceExpression::parse("1d20" + std::string(s.persuasion >= 0 ? "+" : "") +
                                                  std::to_string(s.persuasion))
                           ->roll(ctx.rng);
        const int before = s.markup;
        s.markup = dnd::haggle(s.markup, r.total);
        const std::string text = "Haggle: " + r.breakdown + " vs DC 15 -> prices " + std::to_string(s.markup) + "%" +
                                 (s.markup < before   ? " (cheaper)"
                                  : s.markup > before ? " (pricier)"
                                                      : "");
        Toast(ICON_FA_HANDSHAKE "  " + text, s.markup <= before ? ToastKind::Success : ToastKind::Warning);
        PushHistory("shops", ICON_FA_HANDSHAKE, "Haggle", text);
    }
    ui::Tooltip("Persuasion check vs DC 15: 10% off per 5 points over (up to 30%); failing raises prices");

    ImGui::Spacing();
    if (ImGui::BeginTable("##stock", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Rarity", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9);
        ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3);
        ImGui::TableSetupColumn("Price", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6);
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
            ImGui::TextColored(modern ? p.info : p.textMuted, "%s %s", modern ? "2024" : "2014", item.source.c_str());
            ImGui::TableNextColumn();
            if (item.magic)
                ui::Chip(item.rarity.c_str(), color);
            else
                ImGui::TextColored(p.textMuted, "mundane");
            ImGui::TableNextColumn();
            ImGui::Text("%d", item.quantity);
            ImGui::TableNextColumn();
            ImGui::Text("%d gp", dnd::priceWithMarkup(item.priceGp, s.markup));
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    ui::CopyButton("copy_stock", stockText(s), "Copy the stock list");
    if (vaultStore().ready()) {
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FILE_CIRCLE_PLUS "  Save shop note")) SaveShopNote(s);
        ui::Tooltip(("Shop, shopkeeper and stock as a note in " + LayoutFolder("shop")).c_str());
        if (s.owner) {
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_USER_PLUS "  Save shopkeeper as NPC note"))
                OpenNpcNoteDialog(s.owner->get(dnd::NpcField::Name), dnd::npcSummaryLines(*s.owner),
                                  {{"race", s.owner->get(dnd::NpcField::Ancestry)},
                                   {"occupation", s.owner->get(dnd::NpcField::Occupation)},
                                   {"location", "[[" + s.shop->name + "]]"}});
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_ROTATE "  Restock")) generate(ctx, s);
}

} // namespace

void DrawShopPage(ToolContext& ctx) {
    ShopPageState& s = state();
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

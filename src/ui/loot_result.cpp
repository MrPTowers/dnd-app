// Loot page: the rolled result (coins and their split, treasure, magic items and their card, the receipt).

#include "ui/loot_page_internal.h"

#include "core/character.h"
#include "core/homebrew.h"
#include "core/loot_custom.h"
#include "core/note.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace MyApp::loot {

// ---- Result ------------------------------------------------------------------------------------

// The Split coins popup: an even share to each picked character, the remainder to one of them.
void DrawSplitCoins(LootPageState& s, const dnd::LootResult& r) {
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 24, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Split coins", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const Palette& p = palette();
    static const char* kKeys[] = {"cp", "sp", "ep", "gp", "pp"}; // Character::coins order
    std::array<int, 5> coins{};
    for (std::size_t k = 0; k < 5; ++k)
        if (const auto it = r.coins.find(kKeys[k]); it != r.coins.end()) coins[k] = it->second;
    if (s.splitNames.empty()) {
        ImGui::TextColored(p.textMuted, "This campaign has no characters yet.");
    } else {
        ImGui::TextColored(p.textMuted, "Share between:");
        for (std::size_t i = 0; i < s.splitNames.size(); ++i) {
            bool on = s.splitPick[i] != 0;
            if (ImGui::Checkbox(s.splitNames[i].c_str(), &on)) s.splitPick[i] = on ? 1 : 0;
        }
    }
    std::vector<std::string> picked;
    for (std::size_t i = 0; i < s.splitNames.size(); ++i)
        if (s.splitPick[i]) picked.push_back(s.splitNames[i]);
    const dnd::CoinSplit split = dnd::splitCoins(coins, static_cast<int>(picked.size()));
    const auto describe = [](const std::array<int, 5>& v) {
        std::string text;
        for (int k = 4; k >= 0; --k)
            if (v[static_cast<std::size_t>(k)] > 0)
                text += (text.empty() ? "" : ", ") + withThousands(v[static_cast<std::size_t>(k)]) + " " + kKeys[k];
        return text.empty() ? std::string("nothing") : text;
    };
    const bool anyRemainder = std::any_of(split.remainder.begin(), split.remainder.end(), [](int v) { return v > 0; });
    ImGui::Spacing();
    if (!picked.empty()) {
        ImGui::Text("Each gets %s", describe(split.share).c_str());
        if (anyRemainder) {
            s.splitExtra = std::clamp(s.splitExtra, 0, static_cast<int>(picked.size()) - 1);
            ImGui::Text("Left over: %s, to", describe(split.remainder).c_str());
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
            if (ImGui::BeginCombo("##extra", picked[static_cast<std::size_t>(s.splitExtra)].c_str())) {
                for (std::size_t i = 0; i < picked.size(); ++i)
                    if (ui::Selectable(picked[i].c_str(), static_cast<int>(i) == s.splitExtra))
                        s.splitExtra = static_cast<int>(i);
                ImGui::EndCombo();
            }
        }
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(picked.empty());
    if (ui::Button(ICON_FA_COINS "  Give")) {
        const std::string extraTo = anyRemainder ? picked[static_cast<std::size_t>(s.splitExtra)] : "";
        const int saved = GiveCoinsToCharacters(picked, split.share, extraTo, split.remainder);
        if (saved > 0) {
            s.splitDone = true;
            Toast("Coins added to " + std::to_string(saved) + (saved == 1 ? " character" : " characters"),
                  ToastKind::Success);
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void DrawCoins(const dnd::LootResult& r) {
    const Palette& p = palette();
    ui::SectionLabel("Coins");
    bool any = false;
    const ImVec2 tile(ImGui::GetFontSize() * 7.5f, ImGui::GetFontSize() * 3.6f);
    for (const char* coin : dnd::kCoinOrder) {
        const auto it = r.coins.find(coin);
        if (it == r.coins.end() || it->second == 0) continue;
        if (any) ImGui::SameLine();
        any = true;
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::Dummy(tile);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec4 color = coinColor(coin);
        dl->AddRectFilled(pos, ImVec2(pos.x + tile.x, pos.y + tile.y),
                          ImGui::GetColorU32(ui::Mix(p.surfaceRaised, p.border, 0.25f)), 8.0f);
        const float r0 = ImGui::GetFontSize() * 0.75f;
        const ImVec2 center(pos.x + r0 + 10.0f, pos.y + tile.y * 0.5f);
        dl->AddCircleFilled(center, r0, ImGui::GetColorU32(color));
        dl->AddCircle(center, r0 * 0.72f, ImGui::GetColorU32(ui::Mix(color, ImVec4(0, 0, 0, 1), 0.3f)), 0, 1.5f);
        ImGui::PushFont(fonts().heading, ImGui::GetStyle().FontSizeBase * 1.3f);
        const std::string amount = withThousands(it->second);
        dl->AddText(ImVec2(center.x + r0 + 8.0f, pos.y + 6.0f), ImGui::GetColorU32(p.text), amount.c_str());
        ImGui::PopFont();
        dl->AddText(ImVec2(center.x + r0 + 8.0f, pos.y + tile.y - ImGui::GetFontSize() - 6.0f),
                    ImGui::GetColorU32(p.textMuted), coinName(coin));
    }
    if (!any) ImGui::TextColored(p.textMuted, "No coins");
}

void DrawTreasureGroups(const char* title, const char* icon, const std::vector<dnd::TreasureGroup>& groups) {
    if (groups.empty()) return;
    ImGui::Spacing();
    ui::SectionLabel(title);
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const auto& g = groups[i];
        const std::string header =
            std::string(icon) + "  " + std::to_string(g.entries.size()) + " x " + withThousands(g.gpEach) + " gp  (" +
            withThousands(g.gpEach * static_cast<int>(g.entries.size())) + " gp)##" + title + std::to_string(i);
        if (ImGui::TreeNodeEx(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
            // Group identical entries, keeping first-seen order: "Amber (...)  x3".
            std::vector<std::pair<std::string, int>> counted;
            for (const auto& e : g.entries) {
                auto it = std::find_if(counted.begin(), counted.end(), [&](const auto& c) { return c.first == e; });
                if (it == counted.end())
                    counted.emplace_back(e, 1);
                else
                    ++it->second;
            }
            for (const auto& [entry, count] : counted) {
                if (count > 1)
                    ImGui::BulletText("%s  x%d", entry.c_str(), count);
                else
                    ImGui::BulletText("%s", entry.c_str());
            }
            ImGui::TreePop();
        }
    }
}

// What we know about a loot item: its items.json entry, or the magic variant it came from.
struct ItemDetails {
    std::string type, rarity, attunement, source;
    int valueGp = 0;
    std::vector<std::string> entries;
    std::string base; // for variants
};

ItemDetails detailsFor(ToolContext& ctx, const dnd::LootItem& item) {
    ItemDetails d;
    d.rarity = item.rarity;
    d.source = item.source;
    if (!ctx.data.hasItems()) return d;
    const dnd::ItemData& items = *ctx.data.data.items;
    if (const dnd::Item* known = items.find(item.name, item.source.empty() ? "DMG" : item.source)) {
        d.type = itemTypeName(*known);
        if (!known->rarity.empty()) d.rarity = known->rarity;
        d.attunement = known->attunement;
        d.source = known->source;
        d.valueGp = known->valueCp / 100;
        d.entries = known->entries;
    } else if (!item.variant.empty()) {
        if (const dnd::MagicVariant* v = dnd::findVariant(items, item.variant, item.source)) {
            d.type = "Magic " + std::string(item.variant.find("Armor") != std::string::npos ? "armor" : "weapon") +
                     " (" + item.variant + ")";
            d.attunement = v->attunement;
            d.entries = v->entries;
            d.base = item.base;
        }
    }
    return d;
}

std::string attunementText(const std::string& a) {
    if (a.empty()) return "";
    return a == "yes" ? "requires attunement" : "requires attunement " + a;
}

// Saves an item note (for handouts) into the vault layout's items folder.
void SaveItemNote(ToolContext& ctx, const dnd::LootItem& item) {
    if (!vaultStore().ready()) return;
    const ItemDetails d = detailsFor(ctx, item);
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string folder = LayoutFolder("item");
    const std::string rel = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(item.name) + ".md";
    if (dnd::fileStamp(vault.absolutePath(rel)).exists) {
        Toast("A note called " + rel + " already exists", ToastKind::Warning);
        return;
    }
    dnd::Note note = dnd::Note::parse("");
    note.setList("tags", {"item", "dnd-toolbox/item"});
    if (!d.rarity.empty()) note.set("rarity", d.rarity);
    if (!d.type.empty()) note.set("type", d.type);
    if (!d.attunement.empty()) note.set("attunement", d.attunement == "yes" ? "true" : d.attunement);
    if (!d.source.empty()) note.set("source", d.source);
    if (item.edition()) note.set("edition", item.edition());
    if (d.valueGp > 0) note.set("value-gp", d.valueGp);
    std::string body = "# " + item.name + "\n\n";
    std::string meta = d.type;
    if (!d.rarity.empty()) meta += (meta.empty() ? "" : ", ") + d.rarity;
    if (!d.attunement.empty()) meta += " (" + attunementText(d.attunement) + ")";
    if (!meta.empty()) body += "*" + meta + "*\n\n";
    for (const auto& e : d.entries) body += dnd::monsterPlainText(e) + "\n\n";
    note.body = body;
    CreateVaultNote(rel, note.serialize());
}

void DrawItemCard(ToolContext& ctx, LootPageState& s) {
    if (!s.card) return;
    const Palette& p = palette();
    const dnd::LootItem& item = *s.card;
    const ItemDetails d = detailsFor(ctx, item);
    bool open = true;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 size(ImGui::GetFontSize() * 26, ImGui::GetFontSize() * 24);
    ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - size.x - 24, vp->WorkPos.y + 80),
                            ImGuiCond_FirstUseEver);
    if (ImGui::Begin(ICON_FA_WAND_SPARKLES "  Item###item_card", &open)) {
        const ImVec4 color = d.rarity.empty() ? p.text : ui::RarityColor(d.rarity);
        {
            ScopedFont font(fonts().heading, 1.3f);
            ImGui::TextColored(color, "%s", item.name.c_str());
        }
        std::string meta = d.type;
        if (!d.rarity.empty()) meta += (meta.empty() ? "" : ", ") + d.rarity;
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(p.textMuted, "%s%s%s", meta.c_str(), d.attunement.empty() ? "" : " - ",
                           attunementText(d.attunement).c_str());
        ImGui::PopTextWrapPos();
        if (const int edition = item.edition()) {
            ui::Chip((std::to_string(edition) + " " + d.source).c_str(), edition == 2024 ? p.info : p.textMuted);
            ui::HomebrewMark(d.source);
            if (d.valueGp > 0) ImGui::SameLine();
        }
        if (d.valueGp > 0) ImGui::TextColored(p.textMuted, "Value: %s gp", withThousands(d.valueGp).c_str());
        if (!d.base.empty()) ImGui::TextColored(p.textMuted, "Base item: %s", d.base.c_str());
        ImGui::Separator();
        if (d.entries.empty()) ImGui::TextColored(p.textMuted, "No description in the 5etools data.");
        for (const auto& e : d.entries) {
            DrawTaggedText(ctx, e, item.name);
            ImGui::Dummy(ImVec2(0, 3));
        }
        ImGui::Separator();
        ui::CopyButton("copy_item", item.name, "Copy the name");
        if (vaultStore().ready()) {
            ImGui::SameLine();
            if (ui::Button(ICON_FA_FILE_CIRCLE_PLUS "  Save item note")) SaveItemNote(ctx, item);
            ui::Tooltip(("Creates a note in " + LayoutFolder("item")).c_str());
        }
    }
    ImGui::End();
    if (!open) s.card.reset();
}

void DrawMagicItems(ToolContext& ctx, LootPageState& s, dnd::LootResult& r) {
    if (r.magicItems.empty()) return;
    const Palette& p = palette();
    ImGui::Spacing();
    ui::SectionLabel("Magic items");
    for (std::size_t i = 0; i < r.magicItems.size(); ++i) {
        auto& item = r.magicItems[i];
        ImGui::PushID(static_cast<int>(i));
        const ImVec4 color = item.rarity.empty() ? p.text : ui::RarityColor(item.rarity);
        ImGui::TextColored(color, ICON_FA_WAND_SPARKLES);
        ImGui::SameLine();
        if (ui::Selectable(item.name.c_str(), s.card && s.card->name == item.name, ImGuiSelectableFlags_None,
                           ImVec2(ImGui::CalcTextSize(item.name.c_str()).x, 0)))
            s.card = item;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
            const ItemDetails d = detailsFor(ctx, item);
            ui::BeginContainedTooltip();
            ImGui::TextUnformatted(item.name.c_str());
            std::string meta = d.type;
            if (!d.rarity.empty()) meta += (meta.empty() ? "" : ", ") + d.rarity;
            if (!meta.empty()) ImGui::TextColored(p.textMuted, "%s", meta.c_str());
            if (!d.attunement.empty()) ImGui::TextColored(p.textMuted, "%s", attunementText(d.attunement).c_str());
            if (d.valueGp > 0) ImGui::TextColored(p.textMuted, "Value: %s gp", withThousands(d.valueGp).c_str());
            if (item.edition()) ImGui::TextColored(p.textMuted, "%d rules (%s)", item.edition(), d.source.c_str());
            if (!d.entries.empty()) {
                std::string first = dnd::monsterPlainText(d.entries.front());
                if (first.size() > 220) first = first.substr(0, 217) + "...";
                ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22);
                ImGui::TextUnformatted(first.c_str());
                ImGui::PopTextWrapPos();
            }
            ImGui::TextColored(p.textMuted, "Click for the full description");
            ImGui::EndTooltip();
        }
        if (!item.rarity.empty()) {
            ImGui::SameLine();
            ui::Chip(item.rarity.c_str(), color);
        }
        if (const int edition = item.edition()) {
            ImGui::SameLine();
            const std::string tag = std::to_string(edition) + " " + item.source;
            ui::Chip(tag.c_str(), edition == 2024 ? p.info : p.textMuted);
            ui::Tooltip(edition == 2024 ? "2024 rules item" : "2014 rules item");
        }
        if (item.valueGp > 0) {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "~%s gp", withThousands(item.valueGp).c_str());
        }
        if (!item.note.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "- %s", item.note.c_str());
        }
        if (!item.variant.empty() && ctx.data.hasItems()) {
            ImGui::SameLine();
            if (ui::IconButton(ICON_FA_SHUFFLE, ("Another " + item.variant + " (different base item)").c_str()))
                dnd::rerollVariant(item, *ctx.data.data.items, ctx.rng);
        }
        if (campaigns().active()) { // to a character or the party stash (#383)
            ImGui::SameLine();
            DrawGiveMenu("give", item.name, 1, item.edition());
        }
        ImGui::PopID();
    }
}

void DrawReceipt(ToolContext& ctx, LootPageState& s) {
    const Palette& p = palette();
    dnd::LootResult& r = *s.result;
    const dnd::LootConfig& c = s.resultConfig;
    const bool budget = c.mode == dnd::LootMode::Budget;

    ImGui::BeginGroup();
    {
        ScopedFont font(fonts().heading, 1.4f);
        ImGui::TextUnformatted(budget ? "Treasure" : c.hoard ? "Treasure Hoard" : "Individual Treasure");
    }
    if (budget)
        ImGui::TextColored(p.textMuted, "%s budget, level %d, %d players - target %s gp",
                           dnd::kBudgetScopeNames[static_cast<std::size_t>(c.scope)], c.partyLevel, c.partySize,
                           withThousands(s.resultBudget).c_str());
    else
        ImGui::TextColored(p.textMuted, "%s", dnd::kCrTiers[static_cast<std::size_t>(c.crTier)].label);
    ImGui::EndGroup();

    // Total value, right-aligned.
    const int magic = magicValue(r);
    const std::string total = withThousands(r.totalValueGp() + magic) + " gp";
    ImGui::PushFont(fonts().heading, ImGui::GetStyle().FontSizeBase * 2.0f);
    const float tw = ImGui::CalcTextSize(total.c_str()).x;
    ImGui::PopFont();
    ImGui::SameLine(ImGui::GetContentRegionMax().x - tw);
    ImGui::BeginGroup();
    ui::SectionLabel(budget ? "Total value" : "Coins & objects");
    {
        ScopedFont font(fonts().heading, 2.0f);
        ImGui::TextColored(coinColor("gp"), "%s", total.c_str());
    }
    ImGui::EndGroup();

    ImGui::Separator();
    ImGui::Spacing();
    DrawCoins(r);
    DrawTreasureGroups("Gemstones", ICON_FA_GEM, r.gems);
    DrawTreasureGroups("Art objects", ICON_FA_PALETTE, r.artObjects);
    DrawMagicItems(ctx, s, r);
    if (!r.tables.empty()) ImGui::TextColored(p.textMuted, ICON_FA_BOOK "  Rolled on the %s tables", r.tables.c_str());
    for (const auto& w : r.warnings) ImGui::TextColored(p.warning, ICON_FA_TRIANGLE_EXCLAMATION "  %s", w.c_str());

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (ui::Button(ICON_FA_ROTATE "  Re-roll")) {
        s.config = s.resultConfig;
        generate(ctx, s);
    }
    ImGui::SameLine();
    if (ui::Button(ICON_FA_COPY "  Copy as text")) {
        ImGui::SetClipboardText(resultAsText(r).c_str());
        Toast("Treasure copied to clipboard", ToastKind::Success);
    }
    if (campaigns().active()) {
        const bool anyCoins =
            std::any_of(r.coins.begin(), r.coins.end(), [](const auto& coin) { return coin.second > 0; });
        if (anyCoins) {
            ImGui::SameLine();
            ImGui::BeginDisabled(s.splitDone);
            if (ui::Button(ICON_FA_COINS "  Split coins")) {
                s.splitNames = CampaignCharacterNames();
                s.splitPick.assign(s.splitNames.size(), 1);
                s.splitExtra = 0;
                ImGui::OpenPopup("Split coins");
            }
            ImGui::EndDisabled();
            ui::Tooltip(s.splitDone ? "These coins were already given out"
                                    : "Give each character an even share of the coins");
            DrawSplitCoins(s, r);
            // Or all of them to the party purse (#383).
            ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_SACK_DOLLAR "  To party purse").x +
                             ImGui::GetStyle().FramePadding.x * 2);
            ImGui::BeginDisabled(s.splitDone);
            if (ui::Button(ICON_FA_SACK_DOLLAR "  To party purse")) {
                static const char* kKeys[] = {"cp", "sp", "ep", "gp", "pp"};
                std::array<int, 5> coins{};
                for (std::size_t k = 0; k < 5; ++k)
                    if (const auto it = r.coins.find(kKeys[k]); it != r.coins.end()) coins[k] = it->second;
                if (AddToPartyPurse(coins)) {
                    s.splitDone = true;
                    Toast("The coins went to the party purse", ToastKind::Success);
                }
            }
            ImGui::EndDisabled();
            ui::Tooltip("Put all of these coins in the party stash's purse");
        }
        ImGui::SameLine();
        if (ui::Button(ICON_FA_BOOK_ATLAS "  Add to loot log")) {
            std::vector<std::string> lines;
            const std::string text = resultAsText(r);
            std::size_t start = 0;
            while (start < text.size()) {
                const std::size_t end = text.find('\n', start);
                if (end == std::string::npos) {
                    lines.push_back(text.substr(start));
                    break;
                }
                lines.push_back(text.substr(start, end - start));
                start = end + 1;
            }
            const std::string title = (budget ? std::string("Treasure")
                                              : std::string(c.hoard ? "Hoard " : "Individual ") +
                                                    dnd::kCrTiers[static_cast<std::size_t>(c.crTier)].label) +
                                      " (" + withThousands(r.totalValueGp() + magicValue(r)) + " gp)";
            AddLootToLog(title, lines);
        }
        ImGui::SameLine();
        if (ui::Button(ICON_FA_FEATHER_POINTED "  Add to session note")) {
            std::vector<std::string> bullets;
            const std::string text = resultAsText(r);
            std::size_t start = 0;
            while (start < text.size()) {
                const std::size_t end = text.find('\n', start);
                const std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
                if (!line.empty()) bullets.push_back("- " + line);
                if (end == std::string::npos) break;
                start = end + 1;
            }
            AppendToSession("Loot", bullets);
        }
    }
    if (!budget) {
        ImGui::SameLine();
        ui::WrapText(p.textMuted, "Magic item values aren't included in the total.");
    }
}

} // namespace MyApp::loot

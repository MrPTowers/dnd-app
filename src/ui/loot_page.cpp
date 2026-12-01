#include "core/loot.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <map>
#include <utility>
#include <vector>
#include <optional>
#include <string>

namespace MyApp {

namespace {
struct LootPageState {
    int kind = 0; // 0 = individual, 1 = hoard
    int tier = 0;
    std::optional<dnd::LootResult> result;
    int resultKind = 0, resultTier = 0;
    bool usedFallback = false;
};

LootPageState& state() {
    static LootPageState s;
    return s;
}

std::string withThousands(int value) {
    std::string digits = std::to_string(value < 0 ? -value : value), out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return value < 0 ? "-" + out : out;
}

ImVec4 coinColor(const std::string& coin) {
    if (coin == "pp") return ImVec4(0.78f, 0.84f, 0.90f, 1.0f);
    if (coin == "gp") return ImVec4(0.93f, 0.76f, 0.30f, 1.0f);
    if (coin == "ep") return ImVec4(0.75f, 0.80f, 0.62f, 1.0f);
    if (coin == "sp") return ImVec4(0.72f, 0.74f, 0.78f, 1.0f);
    return ImVec4(0.80f, 0.50f, 0.30f, 1.0f); // cp
}

const char* coinName(const std::string& coin) {
    if (coin == "pp") return "platinum";
    if (coin == "gp") return "gold";
    if (coin == "ep") return "electrum";
    if (coin == "sp") return "silver";
    return "copper";
}

const char* itemTypeName(const std::string& code) {
    static const std::map<std::string, const char*> names = {
        {"P", "Potion"},         {"RG", "Ring"},          {"WD", "Wand"},          {"RD", "Rod"},
        {"SC", "Scroll"},        {"ST", "Staff"},         {"M", "Melee weapon"},   {"R", "Ranged weapon"},
        {"A", "Ammunition"},     {"LA", "Light armor"},   {"MA", "Medium armor"},  {"HA", "Heavy armor"},
        {"S", "Shield"},         {"G", "Adventuring gear"}, {"SCF", "Spellcasting focus"}, {"INS", "Instrument"},
        {"OTH", "Other"}};
    const auto it = names.find(code);
    return it == names.end() ? "Wondrous item" : it->second;
}

std::string resultAsText(const dnd::LootResult& r) {
    std::string text;
    for (const char* coin : dnd::kCoinOrder) {
        const auto it = r.coins.find(coin);
        if (it != r.coins.end() && it->second > 0) text += withThousands(it->second) + " " + coin + "\n";
    }
    for (const auto* groups : {&r.gems, &r.artObjects})
        for (const auto& g : *groups)
            for (const auto& e : g.entries) text += e + " (" + std::to_string(g.gpEach) + " gp)\n";
    for (const auto& item : r.magicItems) text += item.name + (item.rarity.empty() ? "" : " [" + item.rarity + "]") + "\n";
    text += "Total value: " + withThousands(r.totalValueGp()) + " gp (excluding magic items)\n";
    return text;
}

void generate(ToolContext& ctx, LootPageState& s) {
    FiveToolsStore& store = ctx.data;
    store.ensureLoaded();
    const int cr = dnd::kCrTiers[s.tier].representativeCr;
    s.usedFallback = !store.hasLoot();
    if (s.usedFallback) s.result = dnd::generateBasicLoot(cr, s.kind == 1, ctx.rng);
    else if (s.kind == 1)
        s.result = dnd::generateHoardLoot(*store.data.loot, store.hasItems() ? &*store.data.items : nullptr, cr, ctx.rng);
    else s.result = dnd::generateIndividualLoot(*store.data.loot, cr, ctx.rng);
    s.resultKind = s.kind;
    s.resultTier = s.tier;
    std::string summary = std::string(s.kind == 1 ? "Hoard " : "Individual ") + dnd::kCrTiers[s.tier].label + ": " +
                          withThousands(s.result->totalValueGp()) + " gp";
    if (!s.result->magicItems.empty()) summary += " + " + std::to_string(s.result->magicItems.size()) + " magic items";
    PushHistory("loot", ICON_FA_COINS, "Loot", summary);
}

void DrawControls(ToolContext& ctx, LootPageState& s) {
    ui::SectionLabel("Treasure type");
    const char* kinds[] = {ICON_FA_SKULL "  Individual", ICON_FA_GEM "  Treasure hoard"};
    ui::SegmentedControl("kind", kinds, 2, &s.kind);
    ImGui::SameLine();
    ui::HelpMarker("Individual treasure is what a single monster carries. A hoard is a dragon's or a dungeon "
                   "boss's stash: coins, gems, art objects and magic items.");
    ImGui::Spacing();
    ui::SectionLabel("Challenge rating");
    const char* tiers[std::size(dnd::kCrTiers)];
    for (std::size_t i = 0; i < std::size(dnd::kCrTiers); ++i) tiers[i] = dnd::kCrTiers[i].label;
    ui::SegmentedControl("tier", tiers, static_cast<int>(std::size(dnd::kCrTiers)), &s.tier);
    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_DICE "  Generate loot", ImVec2(ImGui::GetFontSize() * 12, 0))) generate(ctx, s);
    if (!ctx.data.hasLoot() && ctx.data.attempted) {
        ImGui::SameLine();
        ImGui::TextColored(palette().warning, ICON_FA_TRIANGLE_EXCLAMATION "  No 5etools loot data: coins only.");
        ImGui::SameLine();
        if (ImGui::SmallButton("Set up")) ctx.navigate("settings");
    }
}

void DrawCoins(const dnd::LootResult& r) {
    const Palette& p = palette();
    ui::SectionLabel("Coins");
    bool any = false;
    const ImVec2 tile(ImGui::GetFontSize() * 7.0f, ImGui::GetFontSize() * 3.6f);
    for (const char* coin : dnd::kCoinOrder) {
        const auto it = r.coins.find(coin);
        if (it == r.coins.end() || it->second == 0) continue;
        if (any) ImGui::SameLine();
        any = true;
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::Dummy(tile);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec4 color = coinColor(coin);
        dl->AddRectFilled(pos, ImVec2(pos.x + tile.x, pos.y + tile.y), ImGui::GetColorU32(ui::Mix(p.surfaceRaised, p.border, 0.25f)), 8.0f);
        const float r0 = ImGui::GetFontSize() * 0.75f;
        const ImVec2 center(pos.x + r0 + 10.0f, pos.y + tile.y * 0.5f);
        dl->AddCircleFilled(center, r0, ImGui::GetColorU32(color));
        dl->AddCircle(center, r0 * 0.72f, ImGui::GetColorU32(ui::Mix(color, ImVec4(0, 0, 0, 1), 0.3f)), 0, 1.5f);
        const float base = ImGui::GetStyle().FontSizeBase;
        ImGui::PushFont(fonts().heading, base * 1.3f);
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
        const std::string header = std::string(icon) + "  " + std::to_string(g.entries.size()) + " x " +
                                   std::to_string(g.gpEach) + " gp  (" +
                                   withThousands(g.gpEach * static_cast<int>(g.entries.size())) + " gp)##" + title +
                                   std::to_string(i);
        if (ImGui::TreeNodeEx(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
            // Group identical entries, keeping first-seen order: "Amber (...)  x3".
            std::vector<std::pair<std::string, int>> counted;
            for (const auto& e : g.entries) {
                auto it = std::find_if(counted.begin(), counted.end(), [&](const auto& c) { return c.first == e; });
                if (it == counted.end()) counted.emplace_back(e, 1);
                else ++it->second;
            }
            for (const auto& [entry, count] : counted) {
                if (count > 1) ImGui::BulletText("%s  x%d", entry.c_str(), count);
                else ImGui::BulletText("%s", entry.c_str());
            }
            ImGui::TreePop();
        }
    }
}

void DrawMagicItems(ToolContext& ctx, const dnd::LootResult& r) {
    if (r.magicItems.empty()) return;
    const Palette& p = palette();
    ImGui::Spacing();
    ui::SectionLabel("Magic items");
    for (std::size_t i = 0; i < r.magicItems.size(); ++i) {
        const auto& item = r.magicItems[i];
        ImGui::PushID(static_cast<int>(i));
        const ImVec4 color = item.rarity.empty() ? p.text : ui::RarityColor(item.rarity);
        ImGui::TextColored(color, ICON_FA_WAND_SPARKLES);
        ImGui::SameLine();
        ImGui::TextColored(color, "%s", item.name.c_str());
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
            const dnd::Item* known = ctx.data.hasItems() ? ctx.data.data.items->find(item.name, "DMG") : nullptr;
            ui::BeginContainedTooltip();
            ImGui::TextUnformatted(item.name.c_str());
            if (known) {
                ImGui::TextColored(p.textMuted, "%s, %s", itemTypeName(known->type),
                                   known->rarity.empty() ? "unknown rarity" : known->rarity.c_str());
                if (known->valueCp > 0) ImGui::TextColored(p.textMuted, "Value: %s gp", withThousands(known->valueCp / 100).c_str());
                ImGui::TextColored(p.textMuted, "Source: %s", known->source.c_str());
            } else {
                ImGui::TextColored(p.textMuted, "No details in items.json");
            }
            ImGui::EndTooltip();
        }
        if (!item.rarity.empty()) {
            ImGui::SameLine();
            ui::Chip(item.rarity.c_str(), color);
        }
        if (!item.note.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "- %s", item.note.c_str());
        }
        ImGui::PopID();
    }
}

void DrawReceipt(ToolContext& ctx, LootPageState& s) {
    const Palette& p = palette();
    const dnd::LootResult& r = *s.result;

    ImGui::BeginGroup();
    {
        ScopedFont font(fonts().heading, 1.4f);
        ImGui::TextUnformatted(s.resultKind == 1 ? "Treasure Hoard" : "Individual Treasure");
    }
    ImGui::TextColored(p.textMuted, "%s%s", dnd::kCrTiers[s.resultTier].label, s.usedFallback ? "  -  coins only (no 5etools data)" : "");
    ImGui::EndGroup();

    // Total value, right-aligned.
    const std::string total = withThousands(r.totalValueGp()) + " gp";
    const float base = ImGui::GetStyle().FontSizeBase;
    ImGui::PushFont(fonts().heading, base * 2.0f);
    const float tw = ImGui::CalcTextSize(total.c_str()).x;
    ImGui::PopFont();
    ImGui::SameLine(ImGui::GetContentRegionMax().x - tw);
    ImGui::BeginGroup();
    ui::SectionLabel("Total value");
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
    DrawMagicItems(ctx, r);
    for (const auto& w : r.warnings) ImGui::TextColored(p.warning, ICON_FA_TRIANGLE_EXCLAMATION "  %s", w.c_str());

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (ImGui::Button(ICON_FA_ROTATE "  Re-roll")) {
        s.kind = s.resultKind;
        s.tier = s.resultTier;
        generate(ctx, s);
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_COPY "  Copy as text")) {
        ImGui::SetClipboardText(resultAsText(r).c_str());
        Toast("Treasure copied to clipboard", ToastKind::Success);
    }
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "Magic item values aren't included in the total.");
}
} // namespace

void QuickGenerateLoot(ToolContext& ctx, bool hoard) {
    LootPageState& s = state();
    s.kind = hoard ? 1 : 0;
    generate(ctx, s);
}

void DemoLoot(ToolContext& ctx) {
    LootPageState& s = state();
    s.kind = 1;
    s.tier = 1;
    for (int i = 0; i < 20; ++i) { // keep rolling until the demo shows some magic items
        generate(ctx, s);
        if (s.result && s.result->magicItems.size() >= 2 && !s.result->gems.empty()) break;
    }
}

void DrawLootPage(ToolContext& ctx) {
    LootPageState& s = state();
    ui::BeginCard("controls");
    DrawControls(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("receipt");
    if (!s.result) ui::EmptyState(ICON_FA_COINS, "Choose a treasure type and challenge rating, then generate.");
    else DrawReceipt(ctx, s);
    ui::EndCard();
}

} // namespace MyApp

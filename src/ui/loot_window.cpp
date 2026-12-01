#include "core/loot.h"
#include "ui/fivetools_store.h"
#include "ui/tools.h"

#include <imgui.h>

#include <optional>
#include <string>

namespace MyApp {

namespace {
struct LootWindowState {
    int tier = 0;
    int hoard = 0; // 0 = individual, 1 = treasure hoard
    std::optional<dnd::LootResult> result;
    bool usedFallback = false;
};

ImVec4 rarityColor(const std::string& rarity) {
    if (rarity == "uncommon") return {0.35f, 0.85f, 0.35f, 1.0f};
    if (rarity == "rare") return {0.35f, 0.60f, 1.00f, 1.0f};
    if (rarity == "very rare") return {0.75f, 0.45f, 1.00f, 1.0f};
    if (rarity == "legendary") return {1.00f, 0.65f, 0.20f, 1.0f};
    if (rarity == "artifact") return {0.95f, 0.30f, 0.30f, 1.0f};
    return ImGui::GetStyleColorVec4(ImGuiCol_Text);
}

void RenderTreasureGroups(const char* title, const std::vector<dnd::TreasureGroup>& groups) {
    if (groups.empty()) return;
    ImGui::SeparatorText(title);
    for (const auto& g : groups) {
        ImGui::Text("%zu x %d gp", g.entries.size(), g.gpEach);
        ImGui::Indent();
        for (const auto& e : g.entries) ImGui::BulletText("%s", e.c_str());
        ImGui::Unindent();
    }
}

std::string ResultAsText(const dnd::LootResult& r) {
    std::string text;
    for (const char* coin : dnd::kCoinOrder) {
        const auto it = r.coins.find(coin);
        if (it != r.coins.end() && it->second > 0) text += std::to_string(it->second) + " " + coin + "\n";
    }
    for (const auto* groups : {&r.gems, &r.artObjects})
        for (const auto& g : *groups)
            for (const auto& e : g.entries) text += e + " (" + std::to_string(g.gpEach) + " gp)\n";
    for (const auto& item : r.magicItems)
        text += item.name + (item.rarity.empty() ? "" : " [" + item.rarity + "]") + "\n";
    return text;
}
} // namespace

void RenderLootWindow(bool* open, dnd::Rng& rng) {
    static LootWindowState s;
    FiveToolsStore& store = fiveTools();

    if (!ImGui::Begin("Loot Generator", open)) {
        ImGui::End();
        return;
    }
    store.ensureLoaded();

    ImGui::RadioButton("Individual", &s.hoard, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Treasure hoard", &s.hoard, 1);
    for (int i = 0; i < static_cast<int>(std::size(dnd::kCrTiers)); ++i) {
        if (i > 0) ImGui::SameLine();
        ImGui::RadioButton(dnd::kCrTiers[i].label, &s.tier, i);
    }

    if (!store.hasLoot())
        ImGui::TextColored(ImVec4(0.9f, 0.7f, 0.3f, 1.0f),
                           "No 5etools loot data loaded: only coins will be generated.\n"
                           "Set up the data in Tools > 5etools Data.");

    if (ImGui::Button("Generate Loot", ImVec2(-FLT_MIN, 0))) {
        const int cr = dnd::kCrTiers[s.tier].representativeCr;
        s.usedFallback = !store.hasLoot();
        if (s.usedFallback)
            s.result = dnd::generateBasicLoot(cr, s.hoard != 0, rng);
        else if (s.hoard != 0)
            s.result = dnd::generateHoardLoot(*store.data.loot, store.hasItems() ? &*store.data.items : nullptr, cr, rng);
        else
            s.result = dnd::generateIndividualLoot(*store.data.loot, cr, rng);
    }

    if (!s.result) {
        ImGui::End();
        return;
    }
    const dnd::LootResult& r = *s.result;

    ImGui::SeparatorText("Coins");
    bool anyCoins = false;
    for (const char* coin : dnd::kCoinOrder) {
        const auto it = r.coins.find(coin);
        if (it == r.coins.end() || it->second == 0) continue;
        ImGui::Text("%8d %s", it->second, coin);
        anyCoins = true;
    }
    if (!anyCoins) ImGui::TextDisabled("None");

    RenderTreasureGroups("Gemstones", r.gems);
    RenderTreasureGroups("Art objects", r.artObjects);

    if (!r.magicItems.empty()) {
        ImGui::SeparatorText("Magic items");
        for (const auto& item : r.magicItems) {
            ImGui::TextColored(rarityColor(item.rarity), "%s", item.name.c_str());
            if (!item.rarity.empty()) {
                ImGui::SameLine();
                ImGui::TextDisabled("(%s)", item.rarity.c_str());
            }
            if (!item.note.empty()) {
                ImGui::SameLine();
                ImGui::TextDisabled("- %s", item.note.c_str());
            }
        }
    }

    ImGui::Separator();
    ImGui::Text("Total value (excluding magic items): %d gp", r.totalValueGp());
    for (const auto& w : r.warnings) ImGui::TextColored(ImVec4(0.9f, 0.5f, 0.4f, 1.0f), "%s", w.c_str());
    if (ImGui::SmallButton("Copy to clipboard")) ImGui::SetClipboardText(ResultAsText(r).c_str());

    ImGui::End();
}

} // namespace MyApp

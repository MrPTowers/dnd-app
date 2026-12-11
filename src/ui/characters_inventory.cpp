// Characters page: the Inventory tab (items, attunement, infusions).

#include "ui/characters_page_internal.h"

#include "core/party_stash.h"
#include "ui/campaign_store.h"

#include "core/effect_table.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>

namespace MyApp::chars {

// The 5etools item data's effect for an item ("name|edition" cached): its bonuses and whether it needs attunement.
const std::optional<std::pair<dnd::CharacterEffect, bool>>& itemDataFor(SheetState& s, const std::string& name,
                                                                        int edition) {
    const std::string key = name + "|" + std::to_string(edition);
    auto cached = s.itemData.find(key);
    if (cached == s.itemData.end()) {
        const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Item, name, edition);
        bool attune = false;
        auto e = dnd::itemEffect(name, entry ? entry->raw : "", &attune);
        cached = s.itemData.emplace(key, e ? std::optional(std::make_pair(*e, attune)) : std::nullopt).first;
    }
    return cached->second;
}
const std::vector<InfusionInfo>& infusionList() {
    static const dnd::ReferenceData* parsedFor = nullptr;
    static std::size_t parsedSize = 0; // the data can reload in place
    static std::vector<InfusionInfo> list;
    const dnd::ReferenceData* data = LoadedReference();
    const std::size_t size = data ? data->optionalFeaturesJson.size() : 0;
    if (data == parsedFor && size == parsedSize) return list;
    parsedFor = data;
    parsedSize = size;
    list.clear();
    if (!data || data->optionalFeaturesJson.empty()) return list;
    const auto all = nlohmann::json::parse(data->optionalFeaturesJson, nullptr, false);
    if (!all.is_array()) return list;
    for (const auto& o : all) {
        const auto types = o.value("types", nlohmann::json::array());
        if (std::find(types.begin(), types.end(), "AI") == types.end()) continue;
        InfusionInfo info{o.value("name", ""), o.value("source", ""), "", o.value("text", ""), 0};
        const auto& pre = o.contains("pre") ? o["pre"] : nlohmann::json();
        if (pre.is_array())
            for (const auto& p : pre) {
                if (!p.is_object()) continue;
                if (p.contains("level") && p["level"].is_object()) info.level = p["level"].value("level", 0);
                if (p.contains("item") && p["item"].is_array() && !p["item"].empty() && p["item"][0].is_string())
                    info.item = p["item"][0].get<std::string>();
            }
        list.push_back(std::move(info));
    }
    std::sort(list.begin(), list.end(), [](const InfusionInfo& a, const InfusionInfo& b) { return a.name < b.name; });
    return list;
}
const InfusionInfo* findInfusion(const std::string& name) {
    for (const auto& i : infusionList())
        if (i.name == name) return &i;
    return nullptr;
}
int artificerLevel(const dnd::Character& c) {
    for (const auto& k : c.classes)
        if (dnd::toLower(k.name) == "artificer") return k.level;
    return 0;
}

// The Infusions view (Artificers): the infusions known, each put in an item or not, and new ones to learn.
void DrawInfusions(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const auto [known, active] = dnd::infusionLimits(c);
    const auto infused =
        std::count_if(c.infusions.begin(), c.infusions.end(), [](const auto& x) { return !x.item.empty(); });
    ImGui::TextColored(p.textMuted, "Infusions known %zu of %d  \xc2\xb7  Infused items %d of %d", c.infusions.size(),
                       known, static_cast<int>(infused), active);
    int forget = -1;
    for (std::size_t i = 0; i < c.infusions.size(); ++i) {
        auto& inf = c.infusions[i];
        ImGui::PushID(static_cast<int>(i));
        ui::BeginCard("inf");
        if (ui::Selectable(inf.name.c_str(), false, 0,
                           ImVec2(ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 15, 0)))
            OpenDetails(s, "infusion", inf.name);
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFontSize() * 14);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
        if (ImGui::BeginCombo("##item", inf.item.empty() ? "Not in an item" : inf.item.c_str())) {
            if (ui::Selectable("Not in an item", inf.item.empty())) {
                inf.item.clear();
                markDirty(s);
            }
            for (const auto& it : c.items) {
                const bool taken = std::any_of(c.infusions.begin(), c.infusions.end(),
                                               [&](const auto& x) { return &x != &inf && x.item == it.name; });
                const bool full = inf.item.empty() && infused >= active;
                if (ui::Selectable(it.name.c_str(), inf.item == it.name,
                                   taken || full ? ImGuiSelectableFlags_Disabled : 0)) {
                    inf.item = it.name;
                    markDirty(s);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##forget")) forget = static_cast<int>(i);
        ui::Tooltip("Forget this infusion (you can replace one when you gain an Artificer level)");
        if (const InfusionInfo* info = findInfusion(inf.name); info && !info->item.empty())
            ImGui::TextColored(p.textMuted, "Item: %s", info->item.c_str());
        ui::EndCard();
        ImGui::PopID();
    }
    if (forget >= 0) {
        c.infusions.erase(c.infusions.begin() + forget);
        markDirty(s);
    }
    if (c.infusions.empty()) ImGui::TextColored(p.textMuted, "No infusions yet.");
    ImGui::BeginDisabled(static_cast<int>(c.infusions.size()) >= known);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
    if (ImGui::BeginCombo("##learn", ICON_FA_PLUS "  Learn an infusion", ImGuiComboFlags_HeightLarge)) {
        const int level = artificerLevel(c);
        if (infusionList().empty())
            ui::WrapText(p.textMuted, !LoadedReference()
                                          ? "The 5etools data is loading..."
                                          : "This 5etools data has no infusions (its optionalfeatures.json is "
                                            "missing). Download the data again in Settings.");
        for (const auto& info : infusionList()) {
            if (std::any_of(c.infusions.begin(), c.infusions.end(), [&](const auto& x) { return x.name == info.name; }))
                continue;
            const bool locked = info.level > level;
            const std::string label = info.name + (locked ? "  (level " + std::to_string(info.level) + ")" : "");
            if (ui::Selectable(label.c_str(), false, locked ? ImGuiSelectableFlags_Disabled : 0)) {
                c.infusions.push_back({info.name, ""});
                markDirty(s);
            }
            if (!info.item.empty()) ui::Tooltip(info.item.c_str());
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
}

// Whether an item can be attuned: D&D Beyond or its effect says so, it's attuned now, or the 5etools item
// requires attunement.
bool attunable(SheetState& s, const dnd::CharacterItem& item, int edition) {
    if (item.needsAttunement || item.attuned) return true;
    const std::string key = item.name + "|" + std::to_string(edition);
    auto cached = s.itemAttune.find(key);
    if (cached == s.itemAttune.end()) {
        bool attune = false;
        if (const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Item, item.name, edition)) {
            const auto j = nlohmann::json::parse(entry->raw, nullptr, false);
            attune = j.is_object() && j.contains("reqAttune") && (j["reqAttune"].is_string() || j["reqAttune"] == true);
        }
        cached = s.itemAttune.emplace(key, attune).first;
    }
    return cached->second;
}

// An item's rarity in lower case ("rare"), from D&D Beyond or the 5etools data; "" for mundane gear.
std::string rarityOf(SheetState& s, const dnd::CharacterItem& item, int edition) {
    std::string r = dnd::toLower(item.rarity);
    if (r.empty()) {
        const std::string key = item.name + "|" + std::to_string(edition);
        auto cached = s.itemRarity.find(key);
        if (cached == s.itemRarity.end()) {
            const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Item, item.name, edition);
            const auto f = entry ? entry->filters.find("rarity") : decltype(entry->filters.end()){};
            cached = s.itemRarity.emplace(key, entry && f != entry->filters.end() ? dnd::toLower(f->second) : "").first;
        }
        r = cached->second;
    }
    return r == "none" || r == "common" || r == "unknown" ? "" : r;
}

// An item's type line, D&D Beyond style: "Weapon (shortsword), rare (requires attunement by a wizard)".
std::string itemTypeLine(const dnd::CharacterItem& item, bool attune) {
    std::string line = item.type;
    if (!item.rarity.empty())
        line += (line.empty() ? "" : ", ") + (line.empty() ? item.rarity : dnd::toLower(item.rarity));
    if (attune)
        line += std::string(line.empty() ? "Requires attunement" : " (requires attunement") +
                (item.attunementNote.empty() ? "" : " " + item.attunementNote) + (line.empty() ? "" : ")");
    return line;
}

// An item's always-on effect: the wand applies its 5etools bonuses (or opens the effect to edit).
// Lit while the effect is on (equipped, and attuned when it needs it). True when it changed the item.
bool DrawItemEffectButton(SheetState& s, const dnd::Character& c, dnd::CharacterItem& item) {
    const Palette& p = palette();
    const auto& data = item.effect ? std::nullopt : itemDataFor(s, item.name, c.edition);
    const bool on = item.effect && item.equipped && (!item.needsAttunement || item.attuned);
    ImGui::PushStyleColor(ImGuiCol_Text, on ? p.accent : item.effect || data ? p.text : p.textMuted);
    const bool clicked = ui::SmallIconButton(ICON_FA_WAND_MAGIC_SPARKLES, "##fx");
    ImGui::PopStyleColor();
    bool changed = false;
    if (item.effect)
        ui::Tooltip((dnd::effectSummary(*item.effect) + (on ? "\nIn effect. Click to edit."
                                                         : item.needsAttunement
                                                             ? "\nEquip and attune it for this. Click to edit."
                                                             : "\nEquip it for this. Click to edit."))
                        .c_str());
    else if (data)
        ui::Tooltip(("Apply its bonuses from the item data:\n" + dnd::effectSummary(data->first) +
                     (data->second ? "\n(needs attunement)" : ""))
                        .c_str());
    else
        ui::Tooltip("Give it an always-on effect (AC, saves, ability scores...)");
    static dnd::CharacterEffect draft;
    static bool needsAttunement = false;
    if (clicked) {
        if (!item.effect && data) {
            item.effect = data->first;
            item.needsAttunement = data->second;
            Toast(item.name + ": " + dnd::effectSummary(data->first), ToastKind::Info);
            return true;
        }
        draft = item.effect.value_or(dnd::CharacterEffect{});
        if (draft.name.empty()) draft.name = item.name;
        if (draft.source.empty()) draft.source = "Item";
        needsAttunement = item.needsAttunement;
        ImGui::OpenPopup("item_effect");
    }
    if (ImGui::BeginPopup("item_effect")) {
        EditEffectFields(draft, false);
        ImGui::Checkbox("Needs attunement", &needsAttunement);
        if (ui::Button(ICON_FA_CHECK " Save")) {
            item.effect = draft;
            item.needsAttunement = needsAttunement;
            changed = true;
            ImGui::CloseCurrentPopup();
        }
        if (item.effect) {
            ImGui::SameLine();
            if (ui::Button(ICON_FA_TRASH " Remove the effect")) {
                item.effect.reset();
                changed = true;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    return changed;
}

void DrawItemCharges(SheetState& s, dnd::CharacterItem& item) {
    if (item.charges <= 0) return;
    const Palette& p = palette();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "Charges");
    if (item.charges <= 12) {
        DrawResourcePips(s, item.charges, item.chargesUsed, "charges");
    } else {
        ImGui::SameLine();
        int left = item.charges - item.chargesUsed;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        if (ui::InputInt("##charges", &left)) {
            item.chargesUsed = item.charges - std::clamp(left, 0, item.charges);
            markDirty(s);
        }
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "/ %d", item.charges);
    }
    const char* reset = item.chargesReset == "short"  ? "short rest"
                        : item.chargesReset == "long" ? "long rest"
                        : item.chargesReset == "dawn" ? "at dawn"
                                                      : "";
    if (*reset) {
        ui::FlowSameLine(ImGui::CalcTextSize(reset).x);
        ImGui::TextColored(p.textMuted, "%s", reset);
    }
}

void OpenItemDetails(SheetState& s, const dnd::Character& c, std::size_t index, bool edit) {
    if (index >= c.items.size()) return;
    const std::string& name = c.items[index].name;
    const bool sameName = s.detailKind == "item" && s.detailName == name;
    if (sameName && s.detailItem != static_cast<int>(index)) { // another item of that name: switch to it
        s.detailItem = static_cast<int>(index);
        s.detailEditing = edit;
        return;
    }
    OpenDetails(s, "item", name);
    if (s.detailKind == "item") {
        s.detailItem = static_cast<int>(index);
        s.detailEditing = edit;
    }
}

dnd::CharacterItem* DetailItem(SheetState& s, dnd::Character& c) {
    if (s.detailKind != "item") return nullptr;
    if (s.detailItem >= 0 && s.detailItem < static_cast<int>(c.items.size()) &&
        c.items[static_cast<std::size_t>(s.detailItem)].name == s.detailName)
        return &c.items[static_cast<std::size_t>(s.detailItem)];
    for (std::size_t i = 0; i < c.items.size(); ++i)
        if (c.items[i].name == s.detailName) {
            s.detailItem = static_cast<int>(i);
            return &c.items[i];
        }
    return nullptr;
}

bool DrawItemForm(SheetState& s, dnd::Character& c, dnd::CharacterItem& item) {
    const Palette& p = palette();
    bool changed = false;
    const auto label = [&p](const char* text) {
        ImGui::Spacing();
        ImGui::TextColored(p.textMuted, "%s", text);
        ImGui::SetNextItemWidth(-1);
    };
    const auto line = [&](const char* text, const char* id, std::string& value) {
        label(text);
        changed |= ImGui::InputText(id, &value);
    };
    const auto block = [&](const char* text, const char* id, std::string& value) {
        label(text);
        changed |= ImGui::InputTextMultiline(id, &value, ImVec2(-1, ImGui::GetTextLineHeight() * 7));
    };
    const std::string oldName = item.name;
    label("Name");
    if (ImGui::InputText("##name", &item.name)) {
        changed = true;
        dnd::renameContainer(c, oldName, item.name); // its contents follow
        s.detailName = item.name;
    }
    line("Type", "##type", item.type);
    label("Rarity");
    static const char* const rarities[] = {"", "Common", "Uncommon", "Rare", "Very Rare", "Legendary", "Artifact"};
    if (ImGui::BeginCombo("##rarity", item.rarity.empty() ? "None" : item.rarity.c_str())) {
        for (const char* r : rarities)
            if (ui::Selectable(*r ? r : "None", item.rarity == r)) {
                item.rarity = r;
                changed = true;
            }
        ImGui::EndCombo();
    }
    // Quantity and weight side by side.
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    ImGui::Spacing();
    ImGui::BeginGroup();
    ImGui::TextColored(p.textMuted, "Quantity");
    ImGui::SetNextItemWidth(half);
    if (ui::InputInt("##qty", &item.quantity)) {
        item.quantity = std::max(0, item.quantity);
        changed = true;
    }
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::TextColored(p.textMuted, "Weight (lb)");
    ImGui::SetNextItemWidth(half);
    if (ImGui::InputDouble("##weight", &item.weight, 0, 0, "%.2g")) {
        item.weight = std::max(0.0, item.weight);
        changed = true;
    }
    ImGui::EndGroup();
    line("Cost", "##cost", item.cost);
    line("Properties", "##props", item.properties);
    line("Tags", "##tags", item.tags);
    ImGui::Spacing();
    changed |= ImGui::Checkbox("Requires attunement", &item.needsAttunement);
    if (item.needsAttunement) line("Attunement by", "##attnote", item.attunementNote);
    label("Charges (0 = none)");
    if (ui::InputInt("##charges", &item.charges)) {
        item.charges = std::clamp(item.charges, 0, 999);
        item.chargesUsed = std::min(item.chargesUsed, item.charges);
        changed = true;
    }
    if (item.charges > 0) {
        label("Charges come back");
        static const char* const resets[][2] = {
            {"", "By hand"}, {"short", "On a short rest"}, {"long", "On a long rest"}, {"dawn", "At dawn"}};
        const char* shown = "By hand";
        for (const auto& r : resets)
            if (item.chargesReset == r[0]) shown = r[1];
        if (ImGui::BeginCombo("##reset", shown)) {
            for (const auto& r : resets)
                if (ui::Selectable(r[1], item.chargesReset == r[0])) {
                    item.chargesReset = r[0];
                    changed = true;
                }
            ImGui::EndCombo();
        }
        line("How they come back", "##chargenote", item.chargesNote);
    }
    block("Description", "##desc", item.description);
    block("Notes", "##notes", item.notes);
    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_CHECK "  Done")) s.detailEditing = false;
    if (changed) markDirty(s);
    return changed;
}

// The Attunement section, D&D Beyond style: the attuned items as three slots on the left (an empty one asks for an
// item from the right), the items that need attunement on the right. Narrow: one above the other.
void DrawAttunement(SheetState& s, dnd::Character& c, int attuned) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    const float pad = Px(ds::kSpace3);
    const float boxHeight = ImGui::GetTextLineHeight() * 2 + pad * 2 + Px(2);
    // One framed box: the item's name (its rarity's color) and type line, or `empty`; a button on the right.
    // Clicking the name opens its details. Returns true when the button was pressed.
    const auto box = [&](dnd::CharacterItem* item, std::size_t i, const char* button, const char* tip, bool disabled,
                         const char* empty) {
        ImGui::PushID(item ? static_cast<int>(i) : -1 - static_cast<int>(i));
        const float width = ImGui::GetContentRegionAvail().x;
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + width, a.y + boxHeight);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float buttonWidth = button ? ui::ButtonWidth(button) : 0.0f;
        bool pressed = false;
        if (item) {
            const bool open = DetailItem(s, c) == item;
            ImGui::InvisibleButton("##open", ImVec2(std::max(1.0f, width - buttonWidth - pad), boxHeight));
            const bool hover = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked()) OpenItemDetails(s, c, i);
            dl->AddRectFilled(a, b, ImGui::GetColorU32(hover || open ? p.surfaceHover : p.surfaceRaised),
                              Px(ds::kRadiusSm));
            dl->AddRect(a, b, ImGui::GetColorU32(open ? p.accent : p.border), Px(ds::kRadiusSm));
            const std::string rarity = rarityOf(s, *item, c.edition);
            const float maxX = b.x - pad - (button ? buttonWidth + pad : 0.0f);
            ui::DrawFittedText(dl, ImVec2(a.x + pad, a.y + pad), maxX,
                               ImGui::GetColorU32(rarity.empty() ? p.text : ui::RarityColor(rarity)),
                               item->name.c_str());
            const std::string line = itemTypeLine(*item, true);
            ui::DrawFittedText(dl, ImVec2(a.x + pad, a.y + pad + ImGui::GetTextLineHeight() + Px(2)), maxX,
                               ImGui::GetColorU32(p.textMuted), line.c_str());
            if (button) {
                ImGui::SetCursorScreenPos(
                    ImVec2(b.x - pad - buttonWidth, a.y + (boxHeight - ImGui::GetFrameHeight()) * 0.5f));
                ImGui::BeginDisabled(disabled);
                pressed = ui::Button(button);
                ImGui::EndDisabled();
                if (tip) ui::Tooltip(tip);
            }
        } else { // an empty slot
            ImGui::Dummy(ImVec2(width, boxHeight));
            dl->AddRect(a, b, ImGui::GetColorU32(p.border), Px(ds::kRadiusSm));
            const float textWidth = ImGui::CalcTextSize(empty).x;
            ui::DrawFittedText(dl,
                               ImVec2(a.x + std::max(pad, (width - textWidth) * 0.5f),
                                      a.y + (boxHeight - ImGui::GetTextLineHeight()) * 0.5f),
                               b.x - pad, ImGui::GetColorU32(p.textMuted), empty);
        }
        ImGui::SetCursorScreenPos(ImVec2(a.x, b.y + Px(ds::kSpace2)));
        ImGui::Dummy(ImVec2(0, 0));
        ImGui::PopID();
        return pressed;
    };
    const auto attunedColumn = [&] {
        ui::SectionLabel(("Attuned items (" + std::to_string(attuned) + "/3)").c_str());
        int shown = 0;
        for (std::size_t i = 0; i < c.items.size(); ++i)
            if (c.items[i].attuned) {
                if (box(&c.items[i], i, "Unattune", nullptr, false, nullptr)) {
                    c.items[i].attuned = false;
                    markDirty(s);
                }
                ++shown;
            }
        for (int slot = shown; slot < 3; ++slot)
            box(nullptr, static_cast<std::size_t>(slot), nullptr, nullptr, false, "Choose an item from the right");
        if (attuned > 3)
            ui::WrapText(p.danger, ICON_FA_TRIANGLE_EXCLAMATION "  Attuned to " + std::to_string(attuned) +
                                       " items: three at most. Unattune one.");
    };
    const auto requiringColumn = [&] {
        ui::SectionLabel("Items requiring attunement");
        bool any = false;
        for (std::size_t i = 0; i < c.items.size(); ++i)
            if (!c.items[i].attuned && attunable(s, c.items[i], c.edition)) {
                if (box(&c.items[i], i, "Attune",
                        attuned >= 3 ? "All three attunement slots are used: unattune an item first" : nullptr,
                        attuned >= 3, nullptr)) {
                    c.items[i].attuned = true;
                    markDirty(s);
                }
                any = true;
            }
        if (!any) ui::WrapText(p.textMuted, "No other items here require attunement.");
    };
    if (ImGui::GetContentRegionAvail().x >= em * 30 &&
        ImGui::BeginTable("attunement", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableNextColumn();
        attunedColumn();
        ImGui::TableNextColumn();
        requiringColumn();
        ImGui::EndTable();
    } else {
        attunedColumn();
        ImGui::Spacing();
        requiringColumn();
    }
}

void DrawInventory(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const char* coins[] = {"CP", "SP", "EP", "GP", "PP"};
    for (std::size_t i = 0; i < 5; ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "%s", coins[i]);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
        if (ui::InputInt("##coin", &c.coins[i], 0)) {
            c.coins[i] = std::max(0, c.coins[i]);
            markDirty(s);
        }
        ImGui::PopID();
        if (i < 4) // wraps when the next coin doesn't fit
            ui::FlowSameLine(ImGui::CalcTextSize(coins[i + 1]).x + ImGui::GetStyle().ItemSpacing.x +
                             ImGui::GetFontSize() * 5);
    }
    // Add or spend an amount; spending breaks larger coins (or uses smaller ones) when needed.
    {
        static int amount = 1, coin = 3;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
        ui::InputInt("##moneyAmt", &amount, 0);
        amount = std::max(1, amount);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4);
        ImGui::Combo("##moneyCoin", &coin, coins, 5);
        ImGui::SameLine();
        if (ui::Button(ICON_FA_PLUS " Add")) {
            dnd::changeCoins(c.coins, coin, amount);
            markDirty(s);
        }
        ImGui::SameLine();
        if (ui::Button(ICON_FA_MINUS " Spend")) {
            std::string note;
            if (dnd::changeCoins(c.coins, coin, -amount, &note)) {
                markDirty(s);
                if (!note.empty()) Toast(c.name + ": " + note, ToastKind::Info);
            } else {
                Toast(c.name + " doesn't have enough money for that", ToastKind::Error);
            }
        }
        ui::Tooltip("Breaks larger coins (or uses smaller ones) when there aren't enough of this one");
    }
    const double weight = dnd::carriedWeight(c);
    int attuned = 0;
    for (const auto& item : c.items) attuned += item.attuned ? 1 : 0;
    if (const int mode = dnd::encumbranceMode(c, s.encumbrance); mode > 0) {
        const int str = c.abilities[dnd::Str], capacity = str * 15;
        if (weight > capacity)
            ImGui::TextColored(p.danger,
                               ICON_FA_TRIANGLE_EXCLAMATION "  Carrying %.1f lb of %d lb: over the carrying capacity",
                               weight, capacity);
        else if (mode == 2 && weight > str * 10)
            ImGui::TextColored(p.danger,
                               ICON_FA_TRIANGLE_EXCLAMATION "  Carrying %.1f lb: heavily encumbered (speed -20 ft., "
                                                            "disadvantage on STR, DEX and CON rolls and attacks)",
                               weight);
        else if (mode == 2 && weight > str * 5)
            ImGui::TextColored(p.warning, "Carrying %.1f lb: encumbered (speed -10 ft.)", weight);
        else
            ImGui::TextColored(p.textMuted, "Carrying %.1f lb of %d lb (STR x 15)", weight, capacity);
        ImGui::SameLine(0, ImGui::GetFontSize() * 1.5f);
    }
    bool track = s.encumbrance;
    if (ImGui::Checkbox("Encumbrance", &track)) {
        std::string error;
        if (campaigns().campaign->setProperty("encumbrance", track ? "on" : "off", &error))
            s.encumbrance = track;
        else
            Toast("Couldn't save the encumbrance choice: " + error, ToastKind::Error);
    }
    ui::Tooltip("Track carried weight against carrying capacity, for every character in this campaign (also on the "
                "player pages)");
    if (ImGui::Checkbox("Track ammunition", &c.trackAmmo)) markDirty(s);
    ui::Tooltip("Attack rolls with an Ammunition weapon use one arrow, bolt or bullet from the inventory");
    const char* views[] = {"All items", "Attunement", "Infusions"};
    const bool artificer = dnd::infusionLimits(c).first > 0;
    if (!artificer && s.inventoryView == 2) s.inventoryView = 0;
    ui::SegmentedControl("##invview", views, artificer ? 3 : 2, &s.inventoryView);
    if (!c.items.empty()) {
        const char* label = ICON_FA_PRINT " Print cards";
        ui::FlowSameLine(ui::ButtonWidth(label), ImGui::GetFontSize() * 1.5f);
        ImGui::BeginDisabled(!CanPrintCards());
        if (ui::Button(label)) ImGui::OpenPopup("print_item_cards");
        ImGui::EndDisabled();
        ui::Tooltip("The items as printable cards (PDF), 2.5 x 3.5 in, nine to a page");
        if (ImGui::BeginPopup("print_item_cards")) {
            const auto equipped = static_cast<int>(
                std::count_if(c.items.begin(), c.items.end(), [](const auto& it) { return it.equipped; }));
            int pick = -1;
            if (ImGui::MenuItem(("All items (" + std::to_string(c.items.size()) + ")").c_str())) pick = 0;
            if (ImGui::MenuItem(("Equipped only (" + std::to_string(equipped) + ")").c_str(), nullptr, false,
                                equipped > 0))
                pick = 1;
            if (pick >= 0) {
                std::vector<dnd::PrintCard> cards;
                for (const auto& it : c.items)
                    if (pick == 0 || it.equipped)
                        cards.push_back(dnd::cardFromCharacterItem(
                            c, it, FindReferenceEntry(dnd::RefKind::Item, it.name, c.edition)));
                PrintCards(std::move(cards), c.name + " items");
            }
            ImGui::EndPopup();
        }
    }
    if (s.inventoryView == 1) {
        DrawAttunement(s, c, attuned);
        return;
    }
    if (s.inventoryView == 2) {
        DrawInfusions(s, c);
        return;
    }
    // Containers, like D&D Beyond: carried items first, then each container with what's in it ("Backpack (7)
    // 24/30 lb"). An item whose container is gone counts as carried.
    std::vector<std::size_t> boxes;
    for (std::size_t i = 0; i < c.items.size(); ++i)
        if (dnd::containerRule(c.items[i])) boxes.push_back(i);
    const auto boxOf = [&](const dnd::CharacterItem& item) -> int {
        for (std::size_t b : boxes)
            if (c.items[b].name == item.container && &c.items[b] != &item) return static_cast<int>(b);
        return -1;
    };
    int remove = -1;
    // Give to another character or the party stash (#387): the item and who ("" = the stash).
    std::pair<int, std::string> give{-1, ""};
    const bool canGive = campaigns().active();
    const auto drawTable = [&](const char* id, const std::vector<std::size_t>& rows) {
        if (ImGui::BeginTable(id, 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch, 3.0f);
            ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("Weight", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("Equipped", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("Attuned", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed,
                                    ImGui::GetFontSize() * ((boxes.empty() ? 3.4f : 5.6f) + (canGive ? 2.2f : 0)));
            ImGui::TableHeadersRow();
            for (std::size_t i : rows) {
                auto& item = c.items[i];
                const std::string oldName = item.name;
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                bool changed = false;
                ImGui::TableNextColumn();
                const bool recover = c.trackAmmo && item.spent > 1;
                const std::string recoverLabel = "Recover half (" + std::to_string(item.spent / 2) + ")";
                // The name opens its details (the pencil there edits it), like D&D Beyond.
                const float nameWidth =
                    ImGui::GetContentRegionAvail().x -
                    (recover ? ImGui::CalcTextSize(recoverLabel.c_str()).x + ImGui::GetStyle().FramePadding.x * 2 +
                                   ImGui::GetStyle().ItemSpacing.x
                             : 0.0f);
                const std::string rarity = rarityOf(s, item, c.edition);
                if (!rarity.empty()) ImGui::PushStyleColor(ImGuiCol_Text, ui::RarityColor(rarity));
                ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
                const bool open = DetailItem(s, c) == &item;
                if (ui::FitSelectable(item.name.empty() ? "(unnamed)##n" : item.name + "##n", open, 0,
                                      ImVec2(nameWidth, ImGui::GetFrameHeight())))
                    OpenItemDetails(s, c, i);
                ImGui::PopStyleVar();
                if (!rarity.empty()) ImGui::PopStyleColor();
                if (item.charges > 0) {
                    const int before = item.chargesUsed;
                    DrawItemCharges(s, item);
                    changed |= item.chargesUsed != before;
                }
                if (recover) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(recoverLabel.c_str())) {
                        item.quantity += item.spent / 2;
                        item.spent = 0;
                        changed = true;
                    }
                    ui::Tooltip(
                        (std::to_string(item.spent) + " used since the last recovery: get half of them back").c_str());
                }
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ui::InputInt("##q", &item.quantity, 0)) {
                    item.quantity = std::max(0, item.quantity);
                    changed = true;
                }
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputDouble("##w", &item.weight, 0, 0, "%.2g");
                ImGui::TableNextColumn();
                changed |= ImGui::Checkbox("##e", &item.equipped);
                ImGui::TableNextColumn();
                if (attunable(s, item, c.edition)) {
                    changed |= ImGui::Checkbox("##a", &item.attuned);
                    ui::Tooltip(item.attuned ? "Attuned" : "Requires attunement");
                } else {
                    ImGui::TextColored(p.textMuted, "-");
                }
                ImGui::TableNextColumn();
                changed |= DrawItemEffectButton(s, c, item);
                if (!boxes.empty() && !(boxes.size() == 1 && boxes[0] == i)) {
                    ImGui::SameLine(0, 2);
                    if (ui::SmallIconButton(ICON_FA_BOX_OPEN, "##move")) ImGui::OpenPopup("move");
                    ui::Tooltip("Move to a container");
                    if (ImGui::BeginPopup("move")) {
                        if (ui::Selectable("Equipment (carried)", boxOf(item) < 0)) {
                            item.container.clear();
                            changed = true;
                        }
                        for (std::size_t b : boxes) {
                            if (b == i) continue;
                            const std::string name = c.items[b].name;
                            const bool allowed = dnd::canPutInContainer(c, i, name);
                            if (ui::Selectable((name + "##" + std::to_string(b)).c_str(),
                                               boxOf(item) == static_cast<int>(b),
                                               allowed ? 0 : ImGuiSelectableFlags_Disabled)) {
                                item.container = name;
                                changed = true;
                            }
                        }
                        ImGui::EndPopup();
                    }
                }
                if (canGive) {
                    ImGui::SameLine(0, 2);
                    if (ui::SmallIconButton(ICON_FA_HAND_HOLDING, "##give")) ImGui::OpenPopup("give");
                    ui::Tooltip("Give to another character or the party stash");
                    if (ImGui::BeginPopup("give")) {
                        if (ui::Selectable(ICON_FA_SACK_DOLLAR "  Party stash")) give = {static_cast<int>(i), ""};
                        ImGui::Separator();
                        for (const auto& other : s.characters)
                            if (other.name != c.name && ui::FitSelectable(other.name))
                                give = {static_cast<int>(i), other.name};
                        ImGui::EndPopup();
                    }
                }
                ImGui::SameLine(0, 2);
                if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
                if (changed) markDirty(s);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    };
    std::vector<std::size_t> carried;
    for (std::size_t i = 0; i < c.items.size(); ++i)
        if (boxOf(c.items[i]) < 0) carried.push_back(i);
    if (!boxes.empty()) ui::SectionLabel("Equipment");
    drawTable("items", carried);
    for (std::size_t b : boxes) {
        std::vector<std::size_t> inside;
        for (std::size_t i = 0; i < c.items.size(); ++i)
            if (boxOf(c.items[i]) == static_cast<int>(b)) inside.push_back(i);
        const auto rule = *dnd::containerRule(c.items[b]);
        const double w = dnd::containerContentsWeight(c, c.items[b].name);
        const bool over = rule.capacity > 0 && w > rule.capacity;
        ImGui::PushID(static_cast<int>(b));
        ImGui::Spacing();
        ui::SectionLabel((c.items[b].name + " (" + std::to_string(inside.size()) + ")").c_str());
        ImGui::SameLine();
        char text[96];
        if (rule.capacity > 0)
            std::snprintf(text, sizeof text, "%.4g/%.4g lb%s%s", w, rule.capacity, over ? ": over capacity" : "",
                          rule.weightless ? " \xc2\xb7 contents weigh nothing" : "");
        else
            std::snprintf(text, sizeof text, "%.4g lb%s", w, rule.weightless ? " \xc2\xb7 contents weigh nothing" : "");
        ImGui::TextColored(over ? p.danger : p.textMuted, "%s", text);
        if (inside.empty())
            ui::WrapText(p.textMuted, "Empty. Use the box button on an item to put it here.");
        else
            drawTable("contents", inside);
        ImGui::PopID();
    }
    if (give.first >= 0) {
        // The same rules as the players' moves (core party_stash): the whole stack, which comes off.
        const auto& item = c.items[static_cast<std::size_t>(give.first)];
        nlohmann::json body{{"index", give.first}, {"name", item.name}};
        const auto indexOf = [&s](const dnd::Character& x) {
            return static_cast<std::size_t>(&x - s.characters.data());
        };
        dnd::PlayerActionResult r;
        dnd::Character* to = nullptr;
        if (give.second.empty()) {
            body["op"] = "stashPut";
            r = dnd::applyStashAction(c, campaigns().stash, body.dump());
            if (r.valid && !SavePartyStash()) r.valid = false;
        } else {
            for (auto& other : s.characters)
                if (other.name == give.second) to = &other;
            body["op"] = "giveItem";
            body["to"] = give.second;
            if (to) r = dnd::applyGiveAction(c, *to, body.dump());
        }
        if (!r.valid) {
            if (!r.refusal.empty()) Toast("Couldn't give it: " + r.refusal, ToastKind::Error);
        } else {
            saveNow(s, c, indexOf(c), false);
            if (to) saveNow(s, *to, indexOf(*to), false);
            s.partyEvents.push_back(c.name + " " + r.summary);
            s.publishedAt = -1;
            Toast(c.name + " " + r.summary, ToastKind::Success);
        }
    } else if (remove >= 0) {
        const std::string gone = c.items[static_cast<std::size_t>(remove)].name;
        c.items.erase(c.items.begin() + remove);
        dnd::renameContainer(c, gone, ""); // what was in it is carried
        markDirty(s);
    }
    if (ImGui::SmallButton(ICON_FA_PLUS " Add an item")) {
        c.items.push_back({"New item", 1,  0, false, false, "",    0, false, std::nullopt, "", "", "", "", "",
                           "",         "", 0, false, "",    false, 0, 0,     "",           ""});
        markDirty(s);
        OpenItemDetails(s, c, c.items.size() - 1, true); // straight to its form
    }
    // The Attunement section closes the list, as in D&D Beyond (the Attunement filter shows it alone).
    if (attuned > 0 || std::any_of(c.items.begin(), c.items.end(),
                                   [&](const dnd::CharacterItem& it) { return attunable(s, it, c.edition); })) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        DrawAttunement(s, c, attuned);
    }
}

} // namespace MyApp::chars

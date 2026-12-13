// Characters page: the party stash card in the Party view (#382), like D&D Beyond's Party Inventory: the
// party purse with Split (custom shares), the shared items, and moving items to or from a character. Saved
// with the campaign (DnD Toolbox/Party stash.json); the player pages show it in their Inventory tab.

#include "ui/characters_page_internal.h"

#include "core/effect_table.h"
#include "core/log.h"
#include "core/party_stash.h"
#include "core/reference.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cstdio>
#include <map>

namespace MyApp::chars {

namespace {

const char* const kCoins[5] = {"cp", "sp", "ep", "gp", "pp"};

std::string coinsText(const std::array<int, 5>& c) {
    std::string out;
    for (int i = 4; i >= 0; --i)
        if (c[static_cast<std::size_t>(i)] > 0)
            out += (out.empty() ? "" : " ") + std::to_string(c[static_cast<std::size_t>(i)]) + " " + kCoins[i];
    return out.empty() ? "nothing" : out;
}

// A move between the stash and a character, through the same rules as the players' (core applyStashAction).
void move(SheetState& s, std::size_t ci, const std::string& body) {
    auto& c = s.characters[ci];
    const auto r = dnd::applyStashAction(c, campaigns().stash, body);
    if (!r.valid) {
        Toast("Couldn't move it: " + r.refusal, ToastKind::Error);
        return;
    }
    if (!SavePartyStash()) return;
    saveNow(s, c, ci, false);
    s.partyEvents.push_back(c.name + " " + r.summary);
    s.publishedAt = -1;
}

// Split: custom shares per character (kept for the session, 1 each by default).
void DrawSplit(SheetState& s) {
    const Palette& p = palette();
    auto& purse = campaigns().stash.coins;
    static std::map<std::string, int> shares;
    if (ui::Button(ICON_FA_SCALE_BALANCED "  Split")) ImGui::OpenPopup("stash_split");
    ui::Tooltip("Hand out the purse by shares you set per character, converting coins as needed");
    if (!ImGui::BeginPopup("stash_split")) return;
    ui::WrapText(p.textMuted, "Each character's share (0 leaves them out). Each part is paid in gp, sp and cp; what "
                              "doesn't divide evenly stays in the purse.");
    std::vector<int> list;
    for (const auto& c : s.characters) {
        int& n = shares.emplace(c.name, 1).first->second;
        ImGui::PushID(c.name.c_str());
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        if (ui::InputInt("##share", &n, 1)) n = std::clamp(n, 0, 100);
        ImGui::SameLine();
        ui::FitText(c.name, ImGui::GetFontSize() * 9);
        ImGui::PopID();
        list.push_back(n);
    }
    auto preview = purse;
    const auto parts = dnd::splitPurse(preview, list);
    ImGui::Spacing();
    for (std::size_t i = 0; i < s.characters.size(); ++i)
        if (list[i] > 0)
            ImGui::TextColored(p.textMuted, "%s: %s", s.characters[i].name.c_str(), coinsText(parts[i]).c_str());
    ImGui::TextColored(p.textMuted, "Left in the purse: %s", coinsText(preview).c_str());
    const bool any = std::any_of(parts.begin(), parts.end(), [](const auto& c) { return c != std::array<int, 5>{}; });
    ImGui::BeginDisabled(!any);
    if (ui::PrimaryButton("Give it out")) {
        purse = preview;
        if (SavePartyStash()) {
            for (std::size_t i = 0; i < s.characters.size(); ++i) {
                if (parts[i] == std::array<int, 5>{}) continue;
                auto& c = s.characters[i];
                for (std::size_t k = 0; k < 5; ++k) c.coins[k] = std::min(99999999, c.coins[k] + parts[i][k]);
                saveNow(s, c, i, false);
                s.partyEvents.push_back(c.name + " got " + coinsText(parts[i]) + " from the party purse");
            }
            s.publishedAt = -1;
            Toast("The party purse was split", ToastKind::Success);
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::EndPopup();
}

} // namespace

void DrawPartyStash(SheetState& s) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    if (!campaigns().active()) return;
    auto& stash = campaigns().stash;
    ImGui::Spacing();
    ui::BeginPanel("party_stash", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
    {
        ScopedFont heading(fonts().heading, 1.25f);
        ImGui::TextUnformatted(ICON_FA_SACK_DOLLAR "  Party stash");
    }
    char weight[64];
    std::snprintf(weight, sizeof weight, "%.4g lb", dnd::partyStashWeight(stash));
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "%s", weight);
    ui::Tooltip("The stash's weight counts against no one (a cart, a bag of holding)");
    ui::WrapText(p.textMuted, "Shared by the party: players take and put items and coins from their Inventory tab.");
    bool changed = false;
    // The purse.
    ui::SectionLabel("Party purse");
    for (std::size_t i = 5; i-- > 0;) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetNextItemWidth(em * 6.5f);
        if (ui::InputInt(kCoins[i], &stash.coins[i], 0)) {
            stash.coins[i] = std::clamp(stash.coins[i], 0, 99999999);
            changed = true;
        }
        ImGui::PopID();
        if (i > 0) ui::FlowSameLine(em * 8.5f);
    }
    ui::FlowSameLine(em * 6);
    if (!s.characters.empty()) DrawSplit(s);
    // The items.
    ImGui::Spacing();
    ui::SectionLabel("Items");
    int remove = -1;
    std::pair<int, std::size_t> give{-1, 0}; // an item and the character it goes to
    if (stash.items.empty())
        ui::WrapText(p.textMuted, "Nothing yet. Add an item, or move one from a character.");
    else if (ImGui::BeginTable("stash_items", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthFixed, em * 5);
        ImGui::TableSetupColumn("Weight", ImGuiTableColumnFlags_WidthFixed, em * 4.5f);
        const ImGuiID actions = ui::MeasureKey("##stash_actions"); // sized to the buttons (#312)
        ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed, ui::MeasuredWidth(actions, em * 3.6f));
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < stash.items.size(); ++i) {
            auto& it = stash.items[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            changed |= ImGui::InputText("##name", &it.name);
            if (it.needsAttunement) {
                // Who could attune once they take it (#386): nobody attunes in the stash.
                std::string who;
                for (const auto& c : s.characters)
                    if (dnd::meetsAttunementNote(c, it.attunementNote)) {
                        const auto n =
                            std::count_if(c.items.begin(), c.items.end(), [](const auto& x) { return x.attuned; });
                        who += (who.empty() ? "" : ", ") + c.name + " (" +
                               (n < 3 ? std::to_string(3 - n) + " free" : std::string("no free slot")) + ")";
                    }
                const std::string tip =
                    "Requires attunement" + (it.attunementNote.empty() ? "" : " " + it.attunementNote) +
                    ". Nobody attunes in the stash.\nCould attune: " + (who.empty() ? "no one in the party" : who);
                ui::Tooltip(tip.c_str());
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            if (ui::InputInt("##q", &it.quantity, 0)) {
                it.quantity = std::clamp(it.quantity, 1, 99999);
                changed = true;
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            changed |= ImGui::InputDouble("##w", &it.weight, 0, 0, "%.2g");
            ImGui::TableNextColumn();
            ui::BeginMeasured();
            if (ui::SmallIconButton(ICON_FA_HAND_HOLDING, "##give")) ImGui::OpenPopup("give");
            ui::Tooltip("Give to a character");
            if (ImGui::BeginPopup("give")) {
                for (std::size_t ci = 0; ci < s.characters.size(); ++ci)
                    if (ui::FitSelectable(s.characters[ci].name)) give = {static_cast<int>(i), ci};
                ImGui::EndPopup();
            }
            ImGui::SameLine(0, 2);
            if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
            ui::Tooltip("Remove from the stash");
            ui::EndMeasured(actions);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (remove >= 0) {
        stash.items.erase(stash.items.begin() + remove);
        changed = true;
    } else if (give.first >= 0) {
        if (changed && SavePartyStash()) changed = false; // a name typed just before
        const auto& it = stash.items[static_cast<std::size_t>(give.first)];
        move(s, give.second, nlohmann::json{{"op", "stashTake"}, {"index", give.first}, {"name", it.name}}.dump());
    }
    if (ImGui::SmallButton(ICON_FA_PLUS " Add an item")) {
        dnd::CharacterItem item;
        item.name = "New item";
        stash.items.push_back(item);
        changed = true;
    }
    if (!s.characters.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_ARROW_RIGHT_TO_BRACKET " From a character")) ImGui::OpenPopup("from_char");
        ui::Tooltip("Move one of a character's items into the stash");
        if (ImGui::BeginPopup("from_char")) {
            for (std::size_t ci = 0; ci < s.characters.size(); ++ci) {
                auto& c = s.characters[ci];
                if (!ImGui::BeginMenu((c.name + "##" + std::to_string(ci)).c_str())) continue;
                if (c.items.empty()) ImGui::TextColored(p.textMuted, "No items");
                for (std::size_t k = 0; k < c.items.size(); ++k) {
                    const auto& it = c.items[k];
                    const std::string label =
                        (it.quantity > 1 ? std::to_string(it.quantity) + " " : "") + it.name + "##" + std::to_string(k);
                    if (ui::Selectable(label.c_str())) {
                        const nlohmann::json body{{"op", "stashPut"}, {"index", k}, {"name", it.name}};
                        move(s, ci, body.dump());
                        break;
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::EndPopup();
        }
    }
    if (changed && SavePartyStash()) s.publishedAt = -1;
    ui::EndPanel();
}

} // namespace MyApp::chars

namespace MyApp {

bool GiveItem(const std::string& to, const std::string& name, int quantity, int edition) {
    if (!campaigns().active() || name.empty()) return false;
    quantity = std::max(1, quantity);
    dnd::CharacterItem item;
    if (const dnd::RefEntry* e = FindReferenceEntry(dnd::RefKind::Item, name, edition))
        item = dnd::characterItemFromReference(*e, quantity);
    else {
        item.name = name;
        item.quantity = quantity;
    }
    const std::string what = (quantity > 1 ? std::to_string(quantity) + " " : "") + name;
    if (to.empty()) {
        campaigns().stash.items.push_back(item);
        if (!SavePartyStash()) return false;
        chars::state().publishedAt = -1;
        dnd::log::info(what + " went to the party stash");
        Toast(what + " went to the party stash", ToastKind::Success);
        return true;
    }
    const bool ok = WithCharacter(to, [&](dnd::Character& c) {
        c.items.push_back(item);
        return true;
    });
    if (!ok) return false;
    chars::state().partyEvents.push_back(to + " got " + what);
    chars::state().publishedAt = -1;
    dnd::log::info(to + " got " + what);
    Toast(to + " got " + what, ToastKind::Success);
    return true;
}

bool AddToPartyPurse(const std::array<int, 5>& coins) {
    if (!campaigns().active()) return false;
    auto& purse = campaigns().stash.coins;
    for (std::size_t i = 0; i < 5; ++i) purse[i] = std::min(99999999, purse[i] + std::max(0, coins[i]));
    if (!SavePartyStash()) return false;
    chars::state().publishedAt = -1;
    return true;
}

void DrawGiveMenu(const char* id, const std::string& name, int quantity, int edition) {
    if (!campaigns().active()) return;
    ImGui::PushID(id);
    if (ui::SmallIconButton(ICON_FA_HAND_HOLDING, "##give")) ImGui::OpenPopup("give_to");
    ui::Tooltip("Give to a character or the party stash (nothing is paid)");
    if (ImGui::BeginPopup("give_to")) {
        if (ui::Selectable(ICON_FA_SACK_DOLLAR "  Party stash")) GiveItem("", name, quantity, edition);
        ImGui::Separator();
        for (const auto& who : CampaignCharacterNames())
            if (ui::FitSelectable(who)) GiveItem(who, name, quantity, edition);
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

} // namespace MyApp

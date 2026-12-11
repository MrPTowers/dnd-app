// Characters page: party tools (leveling, rests, hit dice, party cards) and publishing (player links).

#include "ui/characters_page_internal.h"

#include "ui/campaign_store.h"
#include "ui/cloud_sync.h"
#include "ui/fonts.h"
#include "ui/internet_share.h"
#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>

namespace MyApp::chars {

// How the campaign levels up (milestone or XP, kept in Campaign.md) and, with XP, awarding it.
void DrawLevelingControls(SheetState& s) {
    if (!campaigns().active()) return;
    // The toggles wrap to a new line where the row runs out (#313).
    const auto segWidth = [](const char* const* labels) {
        const float pad = ImGui::GetStyle().FramePadding.x * 2;
        return ImGui::CalcTextSize(labels[0]).x + ImGui::CalcTextSize(labels[1]).x + pad * 2;
    };
    const char* modes[] = {"Milestone", "XP"};
    ui::FlowSameLine(segWidth(modes), ImGui::GetFontSize() * 1.5f);
    int mode = s.xpLeveling ? 1 : 0;
    if (ui::SegmentedControl("leveling", modes, 2, &mode)) {
        std::string error;
        if (campaigns().campaign->setProperty("leveling", mode == 1 ? "xp" : "milestone", &error))
            s.xpLeveling = mode == 1;
        else
            Toast("Couldn't save the leveling choice: " + error, ToastKind::Error);
    }
    ui::Tooltip("How this campaign levels up: at milestones the DM picks, or by experience points");
    const char* crits[] = {"Max + roll", "Double dice"};
    ui::FlowSameLine(segWidth(crits), ImGui::GetFontSize());
    int crit = s.critDouble ? 1 : 0;
    if (ui::SegmentedControl("crits", crits, 2, &crit)) {
        std::string error;
        if (campaigns().campaign->setProperty("crit", crit == 1 ? "double" : "max", &error))
            s.critDouble = crit == 1;
        else
            Toast("Couldn't save the critical hit rule: " + error, ToastKind::Error);
    }
    ui::Tooltip("Critical hits in this campaign: max + roll (the dice count as their maximum, plus one more set "
                "rolled) or double dice (the rules as written)");
    if (!s.xpLeveling || s.characters.empty()) return;
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_STAR "  Award XP").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button(ICON_FA_STAR "  Award XP")) {
        s.xpAward = 0;
        ImGui::OpenPopup("award_xp");
    }
    if (ImGui::BeginPopup("award_xp")) {
        ImGui::TextColored(palette().textMuted, "Experience for the whole party (%zu characters)", s.characters.size());
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ui::InputInt("##award", &s.xpAward, 50, 500);
        s.xpAward = std::clamp(s.xpAward, 0, 1000000);
        const int party = static_cast<int>(s.characters.size());
        const auto award = [&](int each) {
            std::vector<std::string> ready;
            for (std::size_t i = 0; i < s.characters.size(); ++i) {
                auto& c = s.characters[i];
                const int before = dnd::levelForXp(c.experience);
                c.experience = std::min(c.experience + each, 10000000);
                if (dnd::levelForXp(c.experience) > before && dnd::levelForXp(c.experience) > c.level())
                    ready.push_back(c.name);
                saveNow(s, c, i, false);
            }
            Toast("Each character gets " + std::to_string(each) + " XP", ToastKind::Success);
            for (const auto& name : ready) Toast(name + " can level up", ToastKind::Info);
            ImGui::CloseCurrentPopup();
        };
        ImGui::BeginDisabled(s.xpAward <= 0);
        if (ui::PrimaryButton(("Split: " + std::to_string(s.xpAward / party) + " each").c_str()))
            award(s.xpAward / party);
        ui::Tooltip("Divide it evenly (an encounter's XP)");
        ImGui::SameLine();
        if (ui::Button(("Each gets " + std::to_string(s.xpAward)).c_str())) award(s.xpAward);
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
}

// Arcane Recovery / Natural Recovery in the short rest popup: pick spent slots up to the budget.
void DrawSlotRecovery(SheetState& s, dnd::Character& c) {
    const dnd::SlotRecovery rule = dnd::slotRecovery(c);
    if (!rule.available()) return;
    const Palette& p = palette();
    ImGui::Spacing();
    ImGui::TextUnformatted(rule.feature.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "up to %d slot levels, none above %d (once per long rest)", rule.budget,
                       rule.maxLevel);
    int spent = 0;
    for (const int l : s.recoverPick) spent += l;
    bool any = false;
    for (int l = 1; l <= rule.maxLevel; ++l) {
        const int used = c.slotsUsed[static_cast<std::size_t>(l - 1)];
        if (used <= 0) continue;
        const int picked = static_cast<int>(std::count(s.recoverPick.begin(), s.recoverPick.end(), l));
        if (any) ImGui::SameLine();
        any = true;
        ImGui::BeginDisabled(picked >= used || spent + l > rule.budget);
        if (ImGui::SmallButton(("Level " + std::to_string(l) + (picked ? " x" + std::to_string(picked) : "") + "##rec" +
                                std::to_string(l))
                                   .c_str()))
            s.recoverPick.push_back(l);
        ImGui::EndDisabled();
    }
    if (!any) {
        ImGui::TextColored(p.textMuted, "No spent slots to recover.");
        return;
    }
    if (s.recoverPick.empty()) return;
    ImGui::SameLine(0, ImGui::GetFontSize());
    if (ImGui::SmallButton(
            ("Recover (" + std::to_string(spent) + " of " + std::to_string(rule.budget) + ")").c_str())) {
        if (dnd::recoverSlots(c, s.recoverPick)) {
            markDirty(s);
            s.partyEvents.push_back(c.name + " used " + rule.feature);
            Toast(c.name + " recovered " + std::to_string(s.recoverPick.size()) + " spell slots", ToastKind::Success);
        }
        s.recoverPick.clear();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear##rec")) s.recoverPick.clear();
}

// Short rest: roll one hit die of a class (+ CON) and heal that much.
void SpendHitDie(dnd::Character& c, dnd::CharacterClass& k) {
    const int con = c.modifier(dnd::Con);
    const std::string formula = "1d" + std::to_string(k.hitDie) + (con ? signedText(con) : "");
    const std::string result = RollInApp(formula, kPage, c.name + ": Hit die");
    const auto eq = result.rfind("= ");
    const int healed = eq == std::string::npos ? 0 : std::max(0, std::atoi(result.c_str() + eq + 2));
    ++k.hitDiceUsed;
    c.hp = std::min(c.currentMaxHp(), c.hp + healed);
}

// Hit dice chosen in the short rest windows, by "<character>|<class index>" (D&D Beyond style:
// click the boxes for how many to spend, then take the rest).
std::map<std::string, int>& chosenHitDice() {
    static std::map<std::string, int> chosen;
    return chosen;
}

// "Druid (Hit Die: 1d8+4 · Total: 5)" and a box per hit die: spent ones filled, click the others to
// choose how many to spend (click the last chosen box again to take one back).
void DrawHitDiceBoxes(const dnd::Character& c, std::size_t index) {
    const Palette& p = palette();
    const auto& k = c.classes[index];
    const int con = c.modifier(dnd::Con), left = k.level - k.hitDiceUsed;
    int& chosen = chosenHitDice()[c.name + "|" + std::to_string(index)];
    chosen = std::clamp(chosen, 0, std::max(0, left));
    ImGui::TextUnformatted(k.name.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "(Hit Die: 1d%d%s \xc2\xb7 Total: %d)", k.hitDie,
                       con ? signedText(con).c_str() : "", k.level);
    const float box = ImGui::GetFrameHeight() * 0.8f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    for (int i = 0; i < k.level; ++i) {
        ImGui::PushID(i);
        if (i > 0) ImGui::SameLine(0, 4);
        const bool spent = i >= left; // spent dice are shown last
        const bool picked = !spent && i < chosen;
        ImGui::BeginDisabled(spent);
        if (ImGui::InvisibleButton("##die", ImVec2(box, box))) chosen = chosen == i + 1 ? i : i + 1;
        ImGui::EndDisabled();
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const ImU32 line = ImGui::GetColorU32(ImGui::IsItemHovered() ? p.accent : p.textMuted);
        if (picked)
            draw->AddRectFilled(a, b, ImGui::GetColorU32(p.accent), 3.0f);
        else if (spent)
            draw->AddRectFilled(a, b, ImGui::GetColorU32(ImVec4(p.textMuted.x, p.textMuted.y, p.textMuted.z, 0.35f)),
                                3.0f);
        draw->AddRect(a, b, line, 3.0f, 0, 1.5f);
        if (ImGui::IsItemHovered())
            ui::ShowTooltip(spent ? "Already spent" : picked ? "Click to spend fewer" : "Click to spend this many");
        ImGui::PopID();
    }
}

// Rolls the chosen hit dice (each heals the die + CON) and clears the choice.
void SpendChosenHitDice(dnd::Character& c) {
    for (std::size_t i = 0; i < c.classes.size(); ++i) {
        int& chosen = chosenHitDice()[c.name + "|" + std::to_string(i)];
        for (int n = 0; n < chosen && c.classes[i].hitDiceUsed < c.classes[i].level; ++n) SpendHitDie(c, c.classes[i]);
        chosen = 0;
    }
}

void ResetChosenHitDice(const dnd::Character& c) {
    for (std::size_t i = 0; i < c.classes.size(); ++i) chosenHitDice().erase(c.name + "|" + std::to_string(i));
}

void saveAll(SheetState& s) {
    for (std::size_t i = 0; i < s.characters.size(); ++i) saveNow(s, s.characters[i], i, false);
}

// Short rest / Long rest for the whole party, from the Party overview.
void DrawPartyRests(SheetState& s) {
    const Palette& p = palette();
    if (ui::Button(ICON_FA_MUG_HOT "  Party short rest")) ImGui::OpenPopup("party_short_rest");
    ui::Tooltip("Everyone takes a short rest: spend hit dice for each, then pact slots and short-rest features "
                "come back");
    if (ImGui::BeginPopup("party_short_rest")) {
        ui::WrapText(p.textMuted, "Click the hit dice each character spends (die + CON each), then take the rest.");
        for (std::size_t ci = 0; ci < s.characters.size(); ++ci) {
            auto& c = s.characters[ci];
            ImGui::PushID(static_cast<int>(ci));
            ImGui::Spacing();
            ImGui::Text("%s", c.name.c_str());
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "HP %d / %d", c.hp, c.currentMaxHp());
            for (std::size_t i = 0; i < c.classes.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::Indent();
                DrawHitDiceBoxes(c, i);
                ImGui::Unindent();
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::Spacing();
        if (ui::PrimaryButton("Take short rest for everyone")) {
            for (auto& c : s.characters) {
                SpendChosenHitDice(c);
                dnd::shortRest(c);
                s.partyEvents.push_back(c.name + " took a short rest");
            }
            saveAll(s);
            Toast("The party took a short rest", ToastKind::Success);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_BED "  Party long rest").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button(ICON_FA_BED "  Party long rest")) ImGui::OpenPopup("party_long_rest");
    ui::Tooltip("Everyone takes a long rest: HP, slots, features and hit dice");
    if (ImGui::BeginPopup("party_long_rest")) {
        ui::WrapText(p.textMuted, "Hit dice back on this long rest, for everyone:");
        const auto take = [&](bool all) {
            for (auto& c : s.characters) {
                dnd::longRest(c, all);
                s.partyEvents.push_back(c.name + " took a long rest");
            }
            saveAll(s);
            Toast("The party took a long rest", ToastKind::Success);
            ImGui::CloseCurrentPopup();
        };
        const bool newer = std::any_of(s.characters.begin(), s.characters.end(),
                                       [](const dnd::Character& c) { return c.edition == 2024; });
        if (ui::PrimaryButton(newer ? "All of them (2024)" : "Half of them (2014)")) take(newer);
        ImGui::SameLine();
        if (ui::Button(newer ? "Half of them (2014)" : "All of them (2024)")) take(!newer);
        ImGui::EndPopup();
    }
}

// One card per character: HP, AC, conditions, passive scores, inspiration and languages.
// Clicking "Sheet" opens the character; `inWindow` is the pop-out window (no pop-out button).
void DrawPartyCards(SheetState& s, ToolContext& ctx, bool inWindow) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    if (ui::Button(ICON_FA_KHANDA "  Add party to encounter")) AddPartyToEncounter();
    ui::Tooltip("Adds the characters that aren't in the encounter yet. Their HP and conditions stay in step with "
                "the tracker.");
    const auto width = [](const char* label) {
        return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2;
    };
    if (!inWindow) {
        ui::FlowSameLine(width(ICON_FA_UP_RIGHT_FROM_SQUARE "  Pop out"));
        if (ui::Button(ICON_FA_UP_RIGHT_FROM_SQUARE "  Pop out")) s.partyWindow = true;
        ui::Tooltip("Open the party overview in its own window");
    }
    if (!s.characters.empty()) {
        ui::FlowSameLine(width(ICON_FA_MUG_HOT "  Party short rest"));
        DrawPartyRests(s);
    }
    DrawLevelingControls(s);
    if (s.characters.empty()) {
        ImGui::TextColored(p.textMuted, "No characters yet.");
        return;
    }
    const float cardWidth = std::min(em * 17, ImGui::GetContentRegionAvail().x);
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int columns =
        std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + spacing) / (cardWidth + spacing)));
    int column = 0;
    for (std::size_t index = 0; index < s.characters.size(); ++index) {
        dnd::Character& c = s.characters[index];
        if (column > 0) ImGui::SameLine();
        ImGui::PushID(c.name.c_str());
        ui::BeginPanel("card", ImVec2(cardWidth, 0), ImGuiChildFlags_AutoResizeY);
        {
            ScopedFont heading(fonts().heading, 1.25f);
            ImGui::TextUnformatted(c.name.c_str());
        }
        if (c.inspiration) {
            ImGui::SameLine();
            ImGui::TextColored(p.accent, ICON_FA_STAR);
            ui::Tooltip("Inspiration");
        }
        // Measured inside the card (its padding), so nothing runs past its edge (#313).
        const float inner = ImGui::GetContentRegionAvail().x;
        ImGui::SameLine();
        ui::BeginRightAligned("sheet_btn");
        if (ImGui::SmallButton("Sheet")) {
            s.selected = c.name;
            s.partyView = false;
            s.editing = false;
            if (inWindow) ctx.navigate(kPage);
        }
        ui::EndRightAligned();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner);
        ImGui::TextColored(p.textMuted, "%s%s", c.classLine().c_str(),
                           c.player.empty() ? "" : (" \xc2\xb7 " + c.player).c_str());
        ImGui::PopTextWrapPos();
        // HP
        ui::HpBar("hp", c.hp, c.currentMaxHp(), inner, false, c.tempHp);
        if (c.hp <= 0)
            ImGui::TextColored(p.danger, "Death saves: %d success%s, %d failure%s", c.deathSaveSuccesses,
                               c.deathSaveSuccesses == 1 ? "" : "es", c.deathSaveFailures,
                               c.deathSaveFailures == 1 ? "" : "s");
        ImGui::Text(ICON_FA_SHIELD_HALVED " %d   Init %s   Speed %d ft.", dnd::effectiveArmorClass(c),
                    signedText(c.initiative()).c_str(), dnd::currentSpeed(c));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner);
        ImGui::TextWrapped("Passive Perception %d \xc2\xb7 Investigation %d \xc2\xb7 Insight %d", c.passivePerception(),
                           10 + c.skillBonus("Investigation"), 10 + c.skillBonus("Insight"));
        ImGui::PopTextWrapPos();
        if (!c.spellcastingAbility.empty())
            ui::FitTextColored(p.info,
                               ICON_FA_WAND_SPARKLES "  Spell save DC " + std::to_string(8 + c.spellAttackBonus()) +
                                   " \xc2\xb7 Spell attack " + signedText(c.spellAttackBonus()),
                               inner);
        // Limited-use features: click a pip to spend it (or get it back).
        for (std::size_t r = 0; r < c.resources.size(); ++r) {
            auto& res = c.resources[r];
            if (res.max <= 0 || res.max > 12) continue;
            ImGui::PushID(static_cast<int>(r));
            ui::FitTextColored(p.textMuted, res.name, inner);
            const int before = res.used;
            DrawResourcePips(s, res.max, res.used, "res");
            if (res.used != before) saveNow(s, c, index, false);
            ImGui::PopID();
        }
        if (!c.concentration.empty())
            ImGui::TextColored(p.info, ICON_FA_BRAIN "  Concentrating: %s", c.concentration.c_str());
        if (!c.conditions.empty()) {
            for (std::size_t i = 0; i < c.conditions.size(); ++i) {
                if (i > 0) ImGui::SameLine();
                ui::Chip(c.conditions[i].c_str(), p.warning);
                conditionTooltip(s, c.conditions[i], c.edition);
            }
        }
        if (!c.languages.empty()) {
            std::string languages;
            for (const auto& l : c.languages) languages += (languages.empty() ? "" : ", ") + l;
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner);
            ImGui::TextColored(p.textMuted, ICON_FA_LANGUAGE " %s", languages.c_str());
            ImGui::PopTextWrapPos();
        }
        ui::EndPanel();
        ImGui::PopID();
        column = (column + 1) % columns;
    }
    DrawPartyStash(s);
}

// Reset (a new secret, the old link stops working) or remove a player link.
void DrawLinkButtons(SheetState& s, dnd::Character& c) {
    if (ui::Button(ICON_FA_ROTATE "  Reset the link")) {
        const std::string name = c.name;
        ui::RequestConfirm("Reset " + name + "'s link?", "The old link stops working; share the new one.", "Reset",
                           [name] {
                               SheetState& st = state();
                               for (auto& other : st.characters)
                                   if (other.name == name) {
                                       other.playerToken = dnd::newPlayerToken();
                                       markDirty(st);
                                   }
                           });
    }
    ImGui::SameLine();
    if (ui::Button("Remove the link")) {
        c.playerToken.clear();
        markDirty(s);
    }
}

// The "Player link" popup: create, share (cloud, LAN and internet, QR code) or reset the player's page.
void DrawPlayerLink(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const float wrap = ImGui::GetFontSize() * 24;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
    ui::SectionLabel("Player link");
    if (c.playerToken.empty()) {
        ImGui::TextWrapped("Give %s their own page: the sheet on their phone or laptop, where they can roll and "
                           "change HP, slots, inventory, money and notes. The rolls land in your history.",
                           (c.player.empty() ? c.name : c.player).c_str());
        if (ui::PrimaryButton(ICON_FA_LINK "  Create the link")) {
            c.playerToken = dnd::newPlayerToken();
            markDirty(s);
        }
        ImGui::PopTextWrapPos();
        return;
    }
    const std::string cloudBase = CloudPlayerBaseUrl();
    if (!cloudBase.empty()) {
        const std::string url = cloudBase + "c/" + c.playerToken + "/";
        ImGui::TextColored(p.success, ICON_FA_CLOUD "  Works anywhere, any time");
        ui::UrlLink(url);
        ImGui::SameLine();
        ui::CopyButton("copy_player_cloud", url, "Copy the link");
        DrawQrCode(url, ImGui::GetFontSize() * 9);
        ui::WrapText(p.textMuted, "This link stays the same. Changes made while the app is closed come in "
                                  "when you open the campaign.");
        ImGui::Spacing();
        DrawLinkButtons(s, c);
        ImGui::PopTextWrapPos();
        return;
    }
    const std::string base = PlayerSharingBaseUrl();
    if (base.empty()) {
        ImGui::TextWrapped("The page works while the app shares on the network (the same sharing as the Player "
                           "View). For a link that works any time, set up \"Player pages anywhere\" in Settings.");
        if (ui::PrimaryButton(ICON_FA_WIFI "  Start sharing")) StartPlayerViewSharing();
    } else {
        const std::string url = base + "c/" + c.playerToken + "/";
        ui::UrlLink(url);
        ImGui::SameLine();
        ui::CopyButton("copy_player_link", url, "Copy the link (same network)");
        DrawQrCode(url, ImGui::GetFontSize() * 9);
        const std::string internet = InternetSharingBaseUrl();
        if (!internet.empty()) {
            const std::string internetLink = internet + "c/" + c.playerToken + "/";
            ui::UrlLink(internetLink);
            ImGui::SameLine();
            ui::CopyButton("copy_player_internet", internetLink, "Copy the internet link");
            ImGui::TextColored(p.textMuted, "The internet link changes each session.");
        } else {
            ui::WrapText(p.textMuted, "For players at home: turn on \"Also share over the internet\" in the "
                                      "Player View controls (the TV icon).");
        }
    }
    ImGui::Spacing();
    DrawLinkButtons(s, c);
    ImGui::PopTextWrapPos();
}

} // namespace MyApp::chars

// Characters page: the details sidebar (what a clicked name means).

#include "ui/characters_page_internal.h"

#include "core/reference.h"
#include "core/text.h"

#include "ui/fonts.h"
#include "ui/reference_view.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <map>
#include <nlohmann/json.hpp>

namespace MyApp::chars {

namespace {
// An option's text from 5etools' optionalfeatures (Elemental Disciplines, invocations...) by name, "" if none.
std::string optionalFeatureText(const std::string& name) {
    static const dnd::ReferenceData* parsedFor = nullptr;
    static std::size_t parsedSize = 0; // the data can reload in place
    static std::map<std::string, std::string> texts;
    const dnd::ReferenceData* data = LoadedReference();
    const std::size_t size = data ? data->optionalFeaturesJson.size() : 0;
    if (data != parsedFor || size != parsedSize) {
        parsedFor = data;
        parsedSize = size;
        texts.clear();
        const auto all = size ? nlohmann::json::parse(data->optionalFeaturesJson, nullptr, false) : nlohmann::json();
        if (all.is_array())
            for (const auto& o : all) {
                std::string& text = texts[dnd::toLower(o.value("name", ""))];
                if (text.empty()) text = o.value("text", "");
            }
    }
    const auto it = texts.find(dnd::toLower(dnd::trim(name)));
    return it == texts.end() ? std::string() : it->second;
}
} // namespace

// The details sidebar, in place of the rolls column: what a clicked name means (a spell, feature, item,
// attack, condition or one of the sheet's rules), with this character's numbers.
void DrawDetails(SheetState& s, dnd::Character& c, ToolContext& ctx, float width) {
    const Palette& p = palette();
    ui::BeginPanel("details", ImVec2(width, 0));
    std::string title = s.detailName;
    for (const char* prefix : {"Ability:", "Save:", "Skill:"})
        if (title.rfind(prefix, 0) == 0) title = title.substr(std::strlen(prefix));
    dnd::CharacterItem* const shownItem = DetailItem(s, c);
    const float buttons =
        ImGui::GetFrameHeight() * (shownItem ? 2.0f : 1.0f) + (shownItem ? ImGui::GetStyle().ItemSpacing.x : 0.0f);
    { // the section label's look, cut to fit beside the buttons
        std::string upper = ICON_FA_CIRCLE_INFO "  " + title;
        for (char& ch : upper) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        ScopedFont small(nullptr, 0.82f);
        ui::FitTextColored(p.textMuted, upper,
                           ImGui::GetContentRegionAvail().x - buttons - ImGui::GetStyle().ItemSpacing.x);
    }
    ImGui::SameLine(ImGui::GetContentRegionMax().x - buttons);
    if (shownItem) { // the pencil: the details as a form, like D&D Beyond's Customize
        if (ui::IconButton(s.detailEditing ? ICON_FA_EYE : ICON_FA_PEN,
                           s.detailEditing ? "Back to the details" : "Edit this item"))
            s.detailEditing = !s.detailEditing;
        ImGui::SameLine();
    }
    if (ui::IconButton(ICON_FA_XMARK, "Close (back to the rolls)")) s.detailKind.clear();
    ImGui::BeginChild("details_body", ImVec2(0, 0));
    ImGui::PushTextWrapPos(0);
    const auto refBody = [&](const dnd::RefEntry* entry) {
        if (!entry) return false;
        if (!entry->subtitle.empty()) ImGui::TextColored(p.textMuted, "%s", entry->subtitle.c_str());
        for (const auto& [k, v] : entry->facts) ImGui::TextWrapped("%s: %s", k.c_str(), v.c_str());
        ImGui::Spacing();
        DrawEntryNodes(ctx, entry->body, c.name);
        return true;
    };
    const std::string& kind = s.detailKind;
    if (kind == "rule") {
        const auto rules = dnd::sheetRules(c);
        if (const auto it = rules.find(s.detailName); it != rules.end()) DrawFeatureText(it->second);
        // The rolls these rules have.
        const auto rollButton = [&](const std::string& what, int bonus) {
            ImGui::Spacing();
            if (ui::Button((ICON_FA_DICE_D20 " Roll " + what + " " + signedText(bonus)).c_str()))
                roll(c, what, d20(bonus));
            ui::Tooltip(kAdvantageTip + 1);
        };
        static const char* abbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
        for (int i = 0; i < 6; ++i) {
            const auto a = static_cast<dnd::Ability>(i);
            if (s.detailName == std::string("Ability:") + abbr[i])
                rollButton(std::string(abbr[i]) + " check", c.modifier(a));
            if (s.detailName == std::string("Save:") + abbr[i])
                rollButton(std::string(abbr[i]) + " save", c.saveBonus(a));
        }
        if (s.detailName.rfind("Skill:", 0) == 0) {
            const std::string skill = s.detailName.substr(6);
            rollButton(skill, c.skillBonus(skill));
        }
        if (s.detailName == "Initiative") rollButton("initiative", c.initiative());
    } else if (kind == "about") {
        for (const auto& [title, text] : c.descriptions) {
            ui::SectionLabel(title.c_str());
            DrawFeatureText(text);
            ImGui::Spacing();
        }
    } else if (kind == "spell") {
        const auto it = std::find_if(c.spells.begin(), c.spells.end(), [&](const dnd::CharacterSpell& x) {
            return x.name == s.detailName && dnd::spellEdition(c, x) == (s.detailEdition ? s.detailEdition : c.edition);
        });
        if (it != c.spells.end()) {
            std::string line = it->level == 0 ? "Cantrip" : "Level " + std::to_string(it->level);
            if (!it->source.empty()) line += " \xc2\xb7 " + it->source;
            if (dnd::spellEdition(c, *it) == 2014 && c.edition == 2024) line += " \xc2\xb7 Legacy";
            if (it->alwaysPrepared) line += " \xc2\xb7 always prepared";
            ImGui::TextColored(p.textMuted, "%s", line.c_str());
            // Level buttons (#495): the dice and Cast follow the picked slot level, like D&D Beyond's.
            const auto& row = spellRow(s, c, it->name, dnd::spellEdition(c, *it));
            int at = it->level;
            if (it->level > 0 && row.scaling.upcast) {
                std::vector<int> levels{it->level};
                for (int l = it->level + 1; l <= 9; ++l)
                    if (hasSlotLevel(c, l)) levels.push_back(l);
                if (std::find(levels.begin(), levels.end(), s.detailLevel) != levels.end()) at = s.detailLevel;
                if (levels.size() > 1) {
                    ImGui::TextColored(p.textMuted, "Cast at");
                    for (const int l : levels) {
                        static const char* const ord[] = {"1st", "2nd", "3rd", "4th", "5th",
                                                          "6th", "7th", "8th", "9th"};
                        const std::string label = std::string(ord[l - 1]) + "##lvl";
                        ui::FlowSameLine(ui::ButtonWidth(label.c_str()));
                        if (l == at ? ui::PrimaryButton(label.c_str()) : ui::Button(label.c_str())) s.detailLevel = l;
                    }
                }
            }
            if (!row.dice.empty()) {
                const std::string dice = dnd::scaledSpellDice(row.dice, row.scaling, it->level, at, c.level());
                if (ui::FramedButton(dice.c_str(), "##fx"))
                    roll(c, it->name + (at > it->level ? " (level " + std::to_string(at) + ")" : ""), dice);
                ImGui::SameLine();
            }
            drawCastControl(s, c, static_cast<std::size_t>(it - c.spells.begin()), at);
            if (!it->notes.empty()) ImGui::TextWrapped("Notes: %s", it->notes.c_str());
            ImGui::Separator();
        }
        if (it != c.spells.end() && !it->text.empty() &&
            !FindReferenceEntry(dnd::RefKind::Spell, s.detailName, s.detailEdition ? s.detailEdition : c.edition))
            DrawFeatureText(it->text); // a homebrew spell: D&D Beyond's own details
        else if (!refBody(FindReferenceEntry(dnd::RefKind::Spell, s.detailName,
                                             s.detailEdition ? s.detailEdition : c.edition)))
            ui::WrapText(p.textMuted, "No details: load the 5etools data in Settings (or it's homebrew).");
    } else if (kind == "feature") {
        const auto it = std::find_if(c.features.begin(), c.features.end(),
                                     [&](const dnd::CharacterFeature& f) { return f.name == s.detailName; });
        if (it != c.features.end()) {
            if (!it->source.empty()) ImGui::TextColored(p.textMuted, "%s", it->source.c_str());
            if (const int r = dnd::featureResource(c, *it); r >= 0) {
                auto& res = c.resources[static_cast<std::size_t>(r)];
                ImGui::TextColored(p.textMuted, "Uses");
                const int usedBefore = res.used;
                DrawResourcePips(s, res.max, res.used, "pips");
                if (res.used > usedBefore) offerEffects(s, c, res.name);
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, "%s", res.shortRest ? "short rest" : "long rest");
            }
            ImGui::Spacing();
            DrawFeatureText(it->text);
        }
    } else if (kind == "item" || kind == "attack") {
        if (kind == "attack") {
            const std::vector<dnd::CharacterAttack> attacks = dnd::sheetAttacks(c);
            const auto it = std::find_if(attacks.begin(), attacks.end(),
                                         [&](const dnd::CharacterAttack& a) { return a.name == s.detailName; });
            if (it != attacks.end()) {
                if (dnd::reducesDamage(c, *it))
                    ImGui::Text("Reduces the damage taken by %s", it->damage.c_str());
                else if (!it->versatile.empty())
                    ImGui::Text("To hit %s  \xc2\xb7  Damage %s / %s (two-handed)", it->toHit.c_str(),
                                it->damage.c_str(), it->versatile.c_str());
                else
                    ImGui::Text("To hit %s  \xc2\xb7  Damage %s", it->toHit.c_str(), it->damage.c_str());
                if (!it->range.empty()) ImGui::TextColored(p.textMuted, "Range %s", it->range.c_str());
                if (!it->notes.empty()) ImGui::TextWrapped("%s", it->notes.c_str());
                if (const std::string mastery = dnd::attackMastery(c, *it); !mastery.empty())
                    ImGui::TextWrapped("Mastery: %s. %s", mastery.c_str(), dnd::masteryRule(mastery).c_str());
                ImGui::Separator();
            }
        } else {
            if (shownItem && s.detailEditing) {
                DrawItemForm(s, c, *shownItem);
                ImGui::PopTextWrapPos();
                ImGui::EndChild();
                ui::EndPanel();
                return;
            }
            const auto it = shownItem ? c.items.begin() + (shownItem - c.items.data()) : c.items.end();
            if (it != c.items.end()) {
                if (const std::string line = itemTypeLine(*it, attunable(s, *it, c.edition)); !line.empty())
                    ImGui::TextColored(p.textMuted, "%s", line.c_str());
                ImGui::Text("Quantity %d  \xc2\xb7  %.2g lb", it->quantity, it->weight);
                std::string state;
                if (it->equipped) state += "Equipped";
                if (it->attuned) state += state.empty() ? "Attuned" : ", attuned";
                if (!state.empty()) ImGui::TextColored(p.textMuted, "%s", state.c_str());
                const auto field = [&p](const char* label, const std::string& v) {
                    if (v.empty()) return;
                    ImGui::TextColored(p.textMuted, "%s:", label);
                    ImGui::SameLine();
                    ImGui::TextWrapped("%s", v.c_str());
                };
                field("Properties", it->properties);
                field("Cost", it->cost);
                field("Tags", it->tags);
                if (it->homebrew) ImGui::TextColored(p.textMuted, "Homebrew");
                if (it->charges > 0) {
                    DrawItemCharges(s, *it);
                    if (!it->chargesNote.empty()) ui::WrapText(p.textMuted, it->chargesNote.c_str());
                }
                if (!it->notes.empty()) DrawFeatureText(it->notes);
                ImGui::Separator();
                if (!it->description.empty()) {
                    DrawFeatureText(it->description);
                    ImGui::PopTextWrapPos();
                    ImGui::EndChild();
                    ui::EndPanel();
                    return;
                }
            }
        }
        bool shown = refBody(FindReferenceEntry(dnd::RefKind::Item, s.detailName, c.edition));
        if (!shown && kind == "attack") {
            // An attack from a feature (Psychic Blades, Channel Divinity...) or a picked option (an Elemental
            // Discipline): the character's feature text, else the 5etools option, else a spell of that name.
            if (const dnd::CharacterFeature* f = dnd::featureForAttack(c, s.detailName)) {
                ImGui::TextColored(p.textMuted, "%s",
                                   (f->name + (f->source.empty() ? "" : " \xc2\xb7 " + f->source)).c_str());
                ImGui::Spacing();
                DrawFeatureText(f->text);
                shown = true;
            } else if (const std::string text = optionalFeatureText(s.detailName); !text.empty()) {
                DrawFeatureText(text);
                shown = true;
            } else {
                shown = refBody(FindReferenceEntry(dnd::RefKind::Spell, s.detailName, c.edition));
            }
        }
        if (!shown) ImGui::TextColored(p.textMuted, "No reference entry for this name.");
    } else if (kind == "infusion") {
        const InfusionInfo* info = findInfusion(s.detailName);
        if (!info) {
            ui::WrapText(p.textMuted, "No infusion by this name in the 5etools data.");
        } else {
            ImGui::TextColored(p.textMuted, "Artificer infusion%s (%s)",
                               info->level ? (", level " + std::to_string(info->level)).c_str() : "",
                               info->source.c_str());
            if (!info->item.empty()) ImGui::TextWrapped("Item: %s", info->item.c_str());
            const auto it = std::find_if(c.infusions.begin(), c.infusions.end(),
                                         [&](const auto& x) { return x.name == s.detailName; });
            if (it != c.infusions.end() && !it->item.empty()) ImGui::TextColored(p.accent, "In %s", it->item.c_str());
            ImGui::Separator();
            DrawFeatureText(info->text);
        }
    } else if (kind == "condition") {
        const std::string& text = conditionRules(s, s.detailName, c.edition);
        if (text.empty())
            ui::WrapText(p.textMuted, "No rules text: load the 5etools data in Settings.");
        else
            DrawFeatureText(text);
    }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ui::EndPanel();
}

} // namespace MyApp::chars

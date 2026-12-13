// NPC generator page: name, ancestry, occupation, looks, personality, motivation, mannerism,
// voice and quirk, with locks, per-field rerolls, a matching 5etools stat block, and
// "Save as NPC note". Tables: assets/data/npc.txt plus the campaign's "NPC Tables.md".

#include "core/fivetools.h"
#include "core/names.h"
#include "core/npc.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/campaign_store.h"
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

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace MyApp {

namespace {

constexpr const char* kTablesNote = "NPC Tables.md";

struct NpcPageState {
    bool loaded = false;
    std::vector<dnd::NameTable> names;
    dnd::NpcTables tables;
    int tablesFor = -1;   // campaign generation the vault tables were merged for
    int vaultEntries = 0; // entries added from the vault note
    std::vector<std::string> races;
    int race = -1;    // index into races, -1 = any ancestry
    int variant = -1; // index into the race's variants, -1 = any
    int gender = 0;   // 0 any, 1 male, 2 female
    std::optional<dnd::Npc> npc;
    std::array<bool, dnd::kNpcFieldCount> locked{};
    bool showStatblock = false;
    std::vector<dnd::Npc> recent; // newest first
};

std::string tablesNotePath() {
    const CampaignStore& camp = campaigns();
    return camp.active() ? camp.campaign->dataDir() + "/" + kTablesNote : "";
}

NpcPageState& state() {
    static NpcPageState s;
    if (!s.loaded) {
        s.loaded = true;
        s.names = dnd::loadNameTables(dnd::assetPath("data/names.txt"));
        s.races = dnd::nameRaces(s.names);
    }
    // Bundled tables plus the campaign's note, re-read when the campaign changes.
    const CampaignStore& camp = campaigns();
    if (s.tablesFor != camp.generation) {
        s.tablesFor = camp.generation;
        s.tables = dnd::loadNpcTables(dnd::assetPath("data/npc.txt"));
        s.vaultEntries = 0;
        if (const std::string path = tablesNotePath(); !path.empty())
            if (const auto text = dnd::readTextFile(path)) {
                const auto extra = dnd::parseNpcNote(*text);
                for (const auto& [key, list] : extra.lists) s.vaultEntries += static_cast<int>(list.size());
                s.tables.merge(extra);
            }
    }
    return s;
}

std::vector<std::string> variantNames(const NpcPageState& s) {
    std::vector<std::string> out;
    if (s.race < 0 || s.race >= static_cast<int>(s.races.size())) return out;
    for (const dnd::NameTable* t : dnd::raceTables(s.names, s.races[static_cast<std::size_t>(s.race)]))
        if (!t->variant.empty()) out.push_back(t->variant);
    return out;
}

dnd::NpcOptions options(const NpcPageState& s) {
    dnd::NpcOptions o;
    if (s.race >= 0 && s.race < static_cast<int>(s.races.size())) {
        o.ancestry = s.races[static_cast<std::size_t>(s.race)];
        const auto variants = variantNames(s);
        if (s.variant >= 0 && s.variant < static_cast<int>(variants.size()))
            o.variant = variants[static_cast<std::size_t>(s.variant)];
    }
    o.gender = s.gender == 1   ? dnd::NameGender::Masculine
               : s.gender == 2 ? dnd::NameGender::Feminine
                               : dnd::NameGender::Any;
    return o;
}

std::string oneLine(const dnd::Npc& n) {
    return n.get(dnd::NpcField::Name) + ", " + dnd::toLower(n.get(dnd::NpcField::Ancestry)) + " " +
           dnd::toLower(n.get(dnd::NpcField::Occupation));
}

void generate(ToolContext& ctx, NpcPageState& s) {
    const dnd::Npc* previous = s.npc ? &*s.npc : nullptr;
    dnd::Npc next = dnd::generateNpc(s.tables, s.names, options(s), ctx.rng, previous, s.locked);
    s.npc = next;
    s.recent.insert(s.recent.begin(), next);
    if (s.recent.size() > 12) s.recent.pop_back();
    PushHistory("npcs", ICON_FA_USER_SECRET, "NPC", oneLine(next));
}

std::string summaryText(const dnd::Npc& n) {
    std::string text = "**" + n.get(dnd::NpcField::Name) + "**\n";
    for (const auto& line : dnd::npcSummaryLines(n)) text += line + "\n";
    return text;
}

void DrawControls(ToolContext& ctx, NpcPageState& s) {
    const float comboW = ImGui::GetFontSize() * 11;
    if (ui::SearchCombo("##ancestry", s.races, &s.race, "Any ancestry", comboW)) s.variant = -1;
    ui::Tooltip("Every race from the published books. Type to search.");
    if (const auto variants = variantNames(s); !variants.empty()) {
        ui::FlowSameLine(comboW);
        const std::string any = "Any " + s.races[static_cast<std::size_t>(s.race)];
        ui::SearchCombo("##variant", variants, &s.variant, any.c_str(), comboW);
        ui::Tooltip("Subrace, lineage or legacy");
    }
    const char* genders[] = {"Any", ICON_FA_MARS "  Male", ICON_FA_VENUS "  Female"};
    ui::FlowSameLine(ui::SegmentedControlWidth(genders, 3));
    ui::SegmentedControl("gender", genders, 3, &s.gender);
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_USER_SECRET "  Generate NPC"), 24);
    if (ui::PrimaryButton(ICON_FA_USER_SECRET "  Generate NPC")) generate(ctx, s);
    ui::Tooltip("Locked fields are kept");
    if (s.npc) {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_XMARK "  Clear"));
        if (ui::Button(ICON_FA_XMARK "  Clear")) s.npc.reset();
    }

    const Palette& p = palette();
    ImGui::TextColored(
        p.textMuted, "Tables: built-in%s",
        s.vaultEntries > 0 ? (" + " + std::to_string(s.vaultEntries) + " entries from " + kTablesNote).c_str() : "");
    if (campaigns().active()) {
        const std::string path = tablesNotePath();
        const bool exists = RecentFileStamp(path).exists;
        ui::FlowSameLine(ui::ButtonWidth(exists ? ICON_FA_ROTATE "  Reload tables"
                                                : ICON_FA_FILE_CIRCLE_PLUS "  Create NPC Tables note"));
        if (!exists) {
            if (ImGui::SmallButton(ICON_FA_FILE_CIRCLE_PLUS "  Create NPC Tables note")) {
                std::string error;
                if (dnd::writeFileAtomic(path, dnd::npcNoteTemplate(), &error)) {
                    vaultStore().refreshSoon();
                    Toast("Created " + std::string(kTablesNote) + " in the campaign's DnD Toolbox folder",
                          ToastKind::Success);
                } else {
                    Toast("Couldn't create the note: " + error, ToastKind::Error);
                }
            }
            ui::Tooltip("A note in your vault where you can add your own occupations, quirks, voices...");
        } else if (ImGui::SmallButton(ICON_FA_ROTATE "  Reload tables")) {
            s.tablesFor = -1;
        }
    }
}

void DrawFieldRow(ToolContext& ctx, NpcPageState& s, dnd::NpcField field, ImGuiID tools) {
    const Palette& p = palette();
    dnd::Npc& npc = *s.npc;
    const auto i = static_cast<std::size_t>(field);
    ImGui::PushID(static_cast<int>(i));
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "%s", dnd::npcFieldLabel(field));
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    const std::string& value = npc.get(field);
    if (value.empty())
        ImGui::TextColored(p.textMuted, "-");
    else {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(value.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::TableNextColumn();
    ui::BeginMeasured();
    bool& locked = s.locked[i];
    if (ui::IconButton(locked ? ICON_FA_LOCK : ICON_FA_LOCK_OPEN, locked ? "Locked: kept when generating" : "Lock",
                       locked))
        locked = !locked;
    ImGui::SameLine();
    ImGui::BeginDisabled(locked);
    if (ui::IconButton(ICON_FA_DICE, "Reroll this")) {
        dnd::rerollNpcField(npc, field, s.tables, s.names, options(s), ctx.rng);
        // A new ancestry or gender gets a matching name unless the name is locked.
        if ((field == dnd::NpcField::Ancestry || field == dnd::NpcField::Gender) &&
            !s.locked[static_cast<std::size_t>(dnd::NpcField::Name)])
            dnd::rerollNpcField(npc, dnd::NpcField::Name, s.tables, s.names, options(s), ctx.rng);
    }
    ImGui::EndDisabled();
    ui::EndMeasured(tools);
    ImGui::PopID();
}

void DrawStatblock(ToolContext& ctx, NpcPageState& s) {
    const Palette& p = palette();
    const dnd::Npc& npc = *s.npc;
    const dnd::Monster* m = FindMonsterByName(npc.statblock);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, ICON_FA_DRAGON "  Stat block:");
    ImGui::SameLine();
    if (!m) {
        ImGui::TextUnformatted(npc.statblock.empty() ? "-" : npc.statblock.c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "(load the 5etools bestiary to see it)");
        return;
    }
    ImGui::Text("%s (%s)  CR %s, AC %d, HP %d", m->name.c_str(), m->source.c_str(), m->challenge.c_str(), m->armorClass,
                m->hitPoints);
    ImGui::SameLine();
    if (ImGui::SmallButton(s.showStatblock ? "Hide" : "Show")) s.showStatblock = !s.showStatblock;
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_KHANDA "  Add to encounter")) {
        if (AddMonsterToEncounter(ctx, m->key(), 1)) {
            // Name the combatant after the NPC.
            auto& list = CurrentEncounter().combatants();
            for (auto it = list.rbegin(); it != list.rend(); ++it)
                if (it->monster == m->key() && it->name == m->name) {
                    it->name = npc.get(dnd::NpcField::Name);
                    break;
                }
        }
    }
    if (s.showStatblock) {
        ui::BeginCard("npc_statblock");
        DrawMonsterCard(ctx, *m, npc.get(dnd::NpcField::Name));
        ui::EndCard();
    }
}

void DrawNpc(ToolContext& ctx, NpcPageState& s) {
    if (!s.npc) {
        ui::EmptyState(ICON_FA_USER_SECRET, "Generate an NPC to see them here.");
        return;
    }
    dnd::Npc& npc = *s.npc;
    {
        ScopedFont font(fonts().heading, 1.6f);
        ImGui::TextUnformatted(npc.get(dnd::NpcField::Name).c_str());
    }
    ImGui::TextColored(palette().textMuted, "%s %s, %s", npc.get(dnd::NpcField::Gender).c_str(),
                       dnd::toLower(npc.get(dnd::NpcField::Ancestry)).c_str(),
                       dnd::toLower(npc.get(dnd::NpcField::Occupation)).c_str());
    ImGui::Spacing();
    if (ImGui::BeginTable("##npc_fields", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 7);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
        const ImGuiID tools = ui::MeasureKey("##field_tools"); // sized to the buttons (#312)
        ImGui::TableSetupColumn("tools", ImGuiTableColumnFlags_WidthFixed,
                                ui::MeasuredWidth(tools, ImGui::GetFrameHeight() * 2.4f));
        for (std::size_t i = 0; i < dnd::kNpcFieldCount; ++i)
            DrawFieldRow(ctx, s, static_cast<dnd::NpcField>(i), tools);
        ImGui::EndTable();
    }
    ImGui::Spacing();
    DrawStatblock(ctx, s);
    ImGui::Spacing();
    ui::CopyButton("copy_npc", summaryText(npc), "Copy as markdown");
    ImGui::SameLine();
    if (vaultStore().ready()) {
        if (ui::Button(ICON_FA_USER_PLUS "  Save as NPC note")) {
            auto lines = dnd::npcSummaryLines(npc);
            OpenNpcNoteDialog(npc.get(dnd::NpcField::Name), lines,
                              {{"race", npc.get(dnd::NpcField::Ancestry)},
                               {"gender", npc.get(dnd::NpcField::Gender)},
                               {"occupation", npc.get(dnd::NpcField::Occupation)}});
        }
        ui::Tooltip("Creates an NPC note from your template, with these details");
    }
    ImGui::SameLine();
    if (ui::Button(ICON_FA_LOCK_OPEN "  Unlock all")) s.locked = {};
}

void DrawRecent(NpcPageState& s) {
    if (s.recent.size() < 2) return;
    ui::SectionLabel("Recent");
    for (std::size_t i = 1; i < s.recent.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ui::Selectable(oneLine(s.recent[i]).c_str())) s.npc = s.recent[i];
        ImGui::PopID();
    }
}

} // namespace

void DrawNpcPage(ToolContext& ctx) {
    NpcPageState& s = state();
    ui::BeginCard("npc_controls");
    DrawControls(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("npc_result");
    DrawNpc(ctx, s);
    ui::EndCard();
    if (s.recent.size() >= 2) {
        ImGui::Spacing();
        ui::BeginCard("npc_recent");
        DrawRecent(s);
        ui::EndCard();
    }
    DrawNpcNoteDialog(ctx);
}

// Sample NPC for --demo screenshots.
void DemoNpc(ToolContext& ctx) { generate(ctx, state()); }

} // namespace MyApp

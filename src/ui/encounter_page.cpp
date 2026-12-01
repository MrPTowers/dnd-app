#include "core/campaign.h"
#include "core/encounter.h"
#include "core/note.h"
#include "core/statblock.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/markdown_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace MyApp {

namespace {

constexpr const char* kConditionIcons[] = {ICON_FA_EYE_SLASH,
                                           ICON_FA_HEART,
                                           ICON_FA_EAR_DEAF,
                                           ICON_FA_FACE_TIRED,
                                           ICON_FA_GHOST,
                                           ICON_FA_HAND_FIST,
                                           ICON_FA_BAN,
                                           ICON_FA_USER_SECRET,
                                           ICON_FA_BOLT,
                                           ICON_FA_GEM,
                                           ICON_FA_SKULL_CROSSBONES,
                                           ICON_FA_PERSON_FALLING,
                                           ICON_FA_LINK,
                                           ICON_FA_FACE_DIZZY,
                                           ICON_FA_BED};
static_assert(std::size(kConditionIcons) == dnd::kConditionNames.size());

constexpr const char* kRowPayload = "DND_COMBATANT_ROW";

struct AddForm {
    std::string name;
    int initiativeModifier = 0;
    int hp = 10;
    int armorClass = 12;
    int quantity = 1;
    bool isPlayer = false;
};

struct EditBuffer {
    int id = 0;
    std::string name;
    int maxHp = 1, armorClass = 10, initiativeModifier = 0;
    bool isPlayer = false;
};

struct EncounterPageState {
    dnd::Encounter encounter;
    AddForm form;
    EditBuffer edit;
    int exactHp = 0;
    int lastActiveId = 0;  // for auto-scrolling to the active row
    std::string notePanel; // vault note shown beside the tracker ("" = closed)
    std::string statblockSearch;
    int statblockCount = 1;
};

EncounterPageState& state() {
    static EncounterPageState s;
    return s;
}

// Vault note for a combatant: "Medire Thorne" or "Goblin 2" -> the "Goblin" note.
const dnd::VaultNote* noteFor(const dnd::Combatant& c) {
    VaultStore& vault = vaultStore();
    if (!vault.ready()) return nullptr;
    if (const auto* n = vault.index().resolve(c.name)) return n;
    std::string base = c.name;
    while (!base.empty() && std::isdigit(static_cast<unsigned char>(base.back()))) base.pop_back();
    base = dnd::trim(base);
    return base.empty() || base == c.name ? nullptr : vault.index().resolve(base);
}

void addStatblock(const dnd::Statblock& sb, int count) {
    dnd::Encounter& e = state().encounter;
    for (int i = 1; i <= count; ++i) {
        dnd::Combatant c;
        c.name = count > 1 ? sb.name + " " + std::to_string(i) : sb.name;
        c.initiativeModifier = sb.initiativeModifier;
        c.maxHp = c.hp = sb.hitPoints;
        c.armorClass = sb.armorClass;
        e.add(c);
    }
    e.sortByInitiative();
    Toast("Added " + (count > 1 ? std::to_string(count) + "x " : std::string()) + sb.name + " to the encounter",
          ToastKind::Success);
}

// Saves a combatant as a Fantasy Statblocks note (campaign's DnD Toolbox/Monsters, or "Monsters").
void saveAsStatblockNote(const dnd::Combatant& c, bool overwrite) {
    VaultStore& vault = vaultStore();
    if (!vault.ready()) return;
    std::string base = c.name;
    while (!base.empty() && std::isdigit(static_cast<unsigned char>(base.back()))) base.pop_back();
    base = dnd::trim(base).empty() ? c.name : dnd::trim(base);
    const std::string folder =
        campaigns().active() ? campaigns().campaign->folder() + "/DnD Toolbox/Monsters" : std::string("Monsters");
    const std::string rel = folder + "/" + dnd::safeNoteName(base) + ".md";
    const std::string full = vault.index().absolutePath(rel);
    if (!overwrite && dnd::fileStamp(full).exists) {
        const dnd::Combatant copy = c;
        ui::RequestConfirm("Replace " + rel + "?", "A stat block note with that name already exists.", "Replace",
                           [copy] { saveAsStatblockNote(copy, true); });
        return;
    }
    dnd::Statblock sb;
    sb.name = base;
    sb.armorClass = c.armorClass;
    sb.hitPoints = c.maxHp;
    sb.initiativeModifier = c.initiativeModifier;
    const std::string text =
        "---\ntags:\n  - monster\n  - dnd-toolbox/monster\n---\n# " + base + "\n\n" + dnd::statblockBlock(sb);
    std::string error;
    if (dnd::writeFileAtomic(full, text, &error)) {
        vault.refreshSoon();
        Toast("Saved " + rel, ToastKind::Success);
    } else {
        Toast("Couldn't save the stat block: " + error, ToastKind::Error);
    }
}

void DrawStatblockPicker(EncounterPageState& s) {
    VaultStore& vault = vaultStore();
    static std::vector<dnd::VaultStatblock> blocks;
    static int builtFor = -1;
    if (vault.ready() && builtFor != vault.index().generation()) {
        blocks = dnd::findStatblocks(vault.index());
        builtFor = vault.index().generation();
    }
    if (!ImGui::BeginPopup("vault_statblocks")) return;
    ImGui::TextUnformatted("Monsters from your vault (```statblock notes)");
    ui::SearchBox("##sb_search", s.statblockSearch, "Filter", ImGui::GetFontSize() * 18);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ImGui::InputInt("How many", &s.statblockCount);
    s.statblockCount = std::clamp(s.statblockCount, 1, 20);
    if (blocks.empty()) ImGui::TextColored(palette().textMuted, "No stat blocks found in the vault yet.");
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const auto& b = blocks[i].statblock;
        if (!dnd::containsIgnoreCase(b.name, s.statblockSearch)) continue;
        ImGui::PushID(static_cast<int>(i));
        const std::string label = b.name + "   AC " + std::to_string(b.armorClass) + "  HP " +
                                  std::to_string(b.hitPoints) + (b.challenge.empty() ? "" : "  CR " + b.challenge);
        if (ImGui::Selectable(label.c_str())) {
            addStatblock(b, s.statblockCount);
            ImGui::CloseCurrentPopup();
        }
        ui::Tooltip(blocks[i].notePath.c_str());
        ImGui::PopID();
    }
    ImGui::EndPopup();
}

void DrawNotePanel(EncounterPageState& s, ToolContext& ctx) {
    if (s.notePanel.empty() || !vaultStore().ready()) return;
    const dnd::VaultIndex& vault = vaultStore().index();
    const dnd::VaultNote* note = vault.find(s.notePanel);
    if (!note) {
        s.notePanel.clear();
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 26, ImGui::GetFontSize() * 30), ImGuiCond_FirstUseEver);
    bool open = true;
    const std::string title = std::string(ICON_FA_NOTE_STICKY "  ") + note->title + "###encounter_note";
    if (ImGui::Begin(title.c_str(), &open)) {
        if (ImGui::SmallButton(ICON_FA_BOOK_OPEN "  Open in Notes")) OpenNoteInBrowser(ctx, note->path);
        ImGui::Separator();
        MarkdownContext md;
        md.vault = &vault;
        md.notePath = note->path;
        md.rng = &ctx.rng;
        md.openNote = [&s](const std::string& path) { s.notePanel = path; };
        md.customBlock = [](const std::string& language, const std::string& code) {
            return language == "statblock" && DrawStatblockCard(code);
        };
        if (const auto text = vault.text(note->path)) RenderMarkdown(dnd::Note::parse(*text).body, md);
    }
    ImGui::End();
    if (!open) s.notePanel.clear();
}

// "Goblin 2" -> "Goblin 3"; "Ogre" -> "Ogre 2".
std::string nextName(const std::string& name) {
    std::size_t digits = name.size();
    while (digits > 0 && std::isdigit(static_cast<unsigned char>(name[digits - 1]))) --digits;
    if (digits < name.size() && digits > 0 && name[digits - 1] == ' ')
        return name.substr(0, digits) + std::to_string(std::stoi(name.substr(digits)) + 1);
    return name + " 2";
}

void addFromForm(EncounterPageState& s) {
    AddForm& f = s.form;
    const int count = f.isPlayer ? 1 : f.quantity;
    for (int i = 1; i <= count; ++i) {
        dnd::Combatant c;
        c.name = count > 1 ? f.name + " " + std::to_string(i) : f.name;
        c.initiativeModifier = f.initiativeModifier;
        c.maxHp = c.hp = f.hp;
        c.armorClass = f.armorClass;
        c.isPlayer = f.isPlayer;
        s.encounter.add(std::move(c));
    }
    s.encounter.sortByInitiative();
    f.name.clear();
}

void removeWithUndo(EncounterPageState& s, int id) {
    const int index = s.encounter.indexOf(id);
    if (index < 0) return;
    const dnd::Combatant copy = s.encounter.combatants()[static_cast<std::size_t>(index)];
    s.encounter.remove(id);
    Toast("Removed " + copy.name, ToastKind::Info, [&s, copy, index] {
        const int newId = s.encounter.add(copy);
        const int last = static_cast<int>(s.encounter.combatants().size()) - 1;
        s.encounter.move(s.encounter.indexOf(newId), std::min(index, last));
    });
}

void DrawAddBar(EncounterPageState& s) {
    AddForm& f = s.form;
    const float num = ImGui::GetFontSize() * 4.5f;
    if (!ImGui::BeginTable("##addbar", 7, ImGuiTableFlags_SizingFixedFit)) return;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
    for (int i = 0; i < 4; ++i) ImGui::TableSetupColumn("num", ImGuiTableColumnFlags_WidthFixed, num);
    ImGui::TableSetupColumn("pc", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("add", ImGuiTableColumnFlags_WidthFixed);

    const char* labels[] = {"Name", "Init mod", "HP", "AC", f.isPlayer ? "" : "Quantity", "Type", ""};
    ImGui::TableNextRow();
    for (const char* label : labels) {
        ImGui::TableNextColumn();
        ui::SectionLabel(label);
    }
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool enter =
        ImGui::InputTextWithHint("##name", "Goblin, Elara, ...", &f.name, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputInt("##init", &f.initiativeModifier, 0);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputInt("##hp", &f.hp, 0);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputInt("##ac", &f.armorClass, 0);
    ImGui::TableNextColumn();
    if (!f.isPlayer) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputInt("##qty", &f.quantity, 0);
    }
    f.hp = std::max(1, f.hp);
    f.armorClass = std::max(0, f.armorClass);
    f.quantity = std::clamp(f.quantity, 1, 20);
    ImGui::TableNextColumn();
    int type = f.isPlayer ? 1 : 0;
    const char* types[] = {ICON_FA_DRAGON " NPC", ICON_FA_USER " PC"};
    if (ui::SegmentedControl("type", types, 2, &type)) f.isPlayer = type == 1;
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(f.name.empty());
    if (ui::PrimaryButton(ICON_FA_PLUS "  Add") || (enter && !f.name.empty())) {
        addFromForm(s);
        ImGui::SetKeyboardFocusHere(-1);
    }
    ImGui::EndDisabled();
    ImGui::EndTable();
    if (vaultStore().ready()) {
        if (ImGui::SmallButton(ICON_FA_SCROLL "  From vault stat blocks")) ImGui::OpenPopup("vault_statblocks");
        ui::Tooltip("Add monsters from ```statblock notes (Fantasy Statblocks) in your vault");
        DrawStatblockPicker(s);
    }
}

void DrawTurnBanner(EncounterPageState& s, ToolContext& ctx) {
    dnd::Encounter& e = s.encounter;
    const Palette& p = palette();
    const bool empty = e.combatants().empty();

    if (!e.started()) {
        ImGui::TextColored(p.textMuted, empty ? "Add combatants above, roll initiative, then start combat."
                                              : "Roll initiative (or type it in), then start combat.");
        ImGui::BeginDisabled(empty);
        if (ImGui::Button(ICON_FA_DICE_D20 "  Roll initiative (all)")) e.rollInitiative(ctx.rng, true);
        ui::Tooltip("Rolls d20 + modifier for everyone and sorts");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_DICE_D20 "  Roll for NPCs only")) e.rollInitiative(ctx.rng, false);
        ui::Tooltip("Keep the players' own rolls");
        ImGui::SameLine();
        if (ui::PrimaryButton(ICON_FA_PLAY "  Start combat")) {
            e.sortByInitiative();
            e.start();
        }
        ImGui::EndDisabled();
        return;
    }

    const dnd::Combatant& active = e.combatants()[static_cast<std::size_t>(e.activeIndex())];
    // Next combatant who can act, for the "up next" hint.
    std::string upNext;
    const int n = static_cast<int>(e.combatants().size());
    for (int step = 1; step <= n; ++step) {
        const auto& c = e.combatants()[static_cast<std::size_t>((e.activeIndex() + step) % n)];
        if (!c.isDefeated()) {
            upNext = c.name;
            break;
        }
    }

    ImGui::BeginGroup();
    ui::SectionLabel(("Round " + std::to_string(e.round())).c_str());
    {
        ScopedFont font(fonts().heading, 1.9f);
        ImGui::TextColored(p.accent, active.isPlayer ? ICON_FA_USER : ICON_FA_DRAGON);
        ImGui::SameLine();
        ImGui::TextUnformatted(active.name.c_str());
    }
    ImGui::TextColored(p.textMuted, "Up next: %s", upNext.c_str());
    ImGui::EndGroup();

    const float bw = ImGui::GetFontSize() * 7.5f;
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - bw * 3 - ImGui::GetStyle().ItemSpacing.x * 2 +
                    ImGui::GetCursorPosX() - ImGui::GetStyle().WindowPadding.x + 16.0f);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.8f));
    if (ImGui::Button(ICON_FA_BACKWARD "  Previous", ImVec2(bw, 0))) e.previousTurn();
    ui::Tooltip("Shift+Space");
    ImGui::SameLine();
    if (ui::PrimaryButton("Next turn  " ICON_FA_FORWARD, ImVec2(bw, 0))) e.nextTurn();
    ui::Tooltip("Space");
    ImGui::SameLine();
    if (ui::DangerButton(ICON_FA_FLAG_CHECKERED "  End combat", ImVec2(bw, 0)))
        ui::RequestConfirm("End combat?", "Initiative order and HP are kept; the round counter resets.", "End combat",
                           [&s] {
                               PushHistory("encounter", ICON_FA_KHANDA, "Encounter",
                                           "Combat ended after " + std::to_string(s.encounter.round()) + " rounds");
                               s.encounter.end();
                           });
    ImGui::EndGroup();
}

void DrawConditionsCell(dnd::Combatant& c, bool compact) {
    const Palette& p = palette();
    for (std::size_t i = 0; i < dnd::kConditionNames.size(); ++i) {
        if (!c.hasCondition(i)) continue;
        bool closed = false;
        const std::string label = compact ? std::string(kConditionIcons[i]) + "##" + dnd::kConditionNames[i]
                                          : std::string(kConditionIcons[i]) + " " + dnd::kConditionNames[i];
        ui::Chip(label.c_str(), p.warning, true, &closed);
        if (compact) ui::Tooltip(dnd::kConditionNames[i]);
        if (closed) c.toggleCondition(i);
        ImGui::SameLine();
    }
    if (ImGui::SmallButton(ICON_FA_PLUS "##cond")) ImGui::OpenPopup("conditions");
    ui::Tooltip("Add or remove conditions");
    if (ImGui::BeginPopup("conditions")) {
        for (std::size_t i = 0; i < dnd::kConditionNames.size(); ++i) {
            bool on = c.hasCondition(i);
            const std::string label = std::string(kConditionIcons[i]) + "  " + dnd::kConditionNames[i];
            if (ImGui::Checkbox(label.c_str(), &on)) c.toggleCondition(i);
        }
        ImGui::EndPopup();
    }
}

void DrawHpCell(EncounterPageState& s, dnd::Combatant& c, bool compact) {
    const int delta = ui::HpBar("hp", c.hp, c.maxHp, ImGui::GetFontSize() * (compact ? 5.0f : 6.5f), !compact);
    if (delta < 0)
        s.encounter.applyDamage(c.id, -delta);
    else if (delta > 0)
        s.encounter.heal(c.id, delta);
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_PLUS_MINUS)) {
        s.exactHp = 0;
        ImGui::OpenPopup("exact_hp");
    }
    ui::Tooltip("Damage or heal an exact amount");
    if (ImGui::BeginPopup("exact_hp")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ImGui::InputInt("Amount", &s.exactHp, 0);
        s.exactHp = std::max(0, s.exactHp);
        if (ui::DangerButton("Damage")) {
            s.encounter.applyDamage(c.id, s.exactHp);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Heal")) {
            s.encounter.heal(c.id, s.exactHp);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// Row "..." menu: edit, duplicate, remove (sets removeId).
void DrawRowMenu(EncounterPageState& s, dnd::Combatant& c, int& removeId) {
    if (ImGui::SmallButton(ICON_FA_ELLIPSIS_VERTICAL)) ImGui::OpenPopup("row_menu");
    bool openEdit = false;
    if (ImGui::BeginPopup("row_menu")) {
        if (ImGui::MenuItem(ICON_FA_PEN "  Edit...")) openEdit = true;
        if (ImGui::MenuItem(ICON_FA_CLONE "  Duplicate")) {
            dnd::Combatant copy = c;
            copy.name = nextName(c.name);
            copy.hp = copy.maxHp;
            copy.conditions = 0;
            s.encounter.add(copy);
            s.encounter.sortByInitiative();
        }
        if (vaultStore().ready() && ImGui::MenuItem(ICON_FA_SCROLL "  Save as stat block note"))
            saveAsStatblockNote(c, false);
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_FA_TRASH "  Remove")) removeId = c.id;
        ImGui::EndPopup();
    }
    if (openEdit) {
        s.edit = {c.id, c.name, c.maxHp, c.armorClass, c.initiativeModifier, c.isPlayer};
        ImGui::OpenPopup("edit_combatant");
    }
    if (ImGui::BeginPopup("edit_combatant")) {
        EditBuffer& b = s.edit;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
        ImGui::InputText("Name", &b.name);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ImGui::InputInt("Max HP", &b.maxHp, 0);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ImGui::InputInt("AC", &b.armorClass, 0);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ImGui::InputInt("Init mod", &b.initiativeModifier, 0);
        ImGui::Checkbox("Player character", &b.isPlayer);
        if (ui::PrimaryButton("Save")) {
            if (dnd::Combatant* target = s.encounter.find(b.id)) {
                if (!b.name.empty()) target->name = b.name;
                target->maxHp = std::max(1, b.maxHp);
                target->hp = std::min(target->hp, target->maxHp);
                target->armorClass = std::max(0, b.armorClass);
                target->initiativeModifier = b.initiativeModifier;
                target->isPlayer = b.isPlayer;
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void DrawCombatantRows(EncounterPageState& s, bool defeatedOnly, const char* tableId) {
    dnd::Encounter& e = s.encounter;
    const Palette& p = palette();
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX;
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8, 8));
    if (!ImGui::BeginTable(tableId, 7, flags)) {
        ImGui::PopStyleVar();
        return;
    }
    const float fs = ImGui::GetFontSize();
    // Narrow panes (e.g. a workspace tab): drop the quick HP buttons and condition labels.
    const bool compact = ImGui::GetContentRegionAvail().x < fs * 54;
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, fs * 1.2f);
    ImGui::TableSetupColumn("Init", ImGuiTableColumnFlags_WidthFixed, fs * 3.2f);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("AC", ImGuiTableColumnFlags_WidthFixed, fs * 3.2f);
    ImGui::TableSetupColumn("HP", ImGuiTableColumnFlags_WidthFixed, fs * (compact ? 7.0f : 16.5f));
    ImGui::TableSetupColumn("Conditions", ImGuiTableColumnFlags_WidthStretch, compact ? 0.8f : 1.4f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, fs * 1.4f);
    if (!defeatedOnly) {
        ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, ImVec4(0, 0, 0, 0));
        ImGui::TableHeadersRow();
        ImGui::PopStyleColor();
    }

    int removeId = 0, moveFrom = -1, moveTo = -1;
    auto& list = e.combatants();
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        dnd::Combatant& c = list[static_cast<std::size_t>(i)];
        if (c.isDefeated() != defeatedOnly) continue;
        const bool active = i == e.activeIndex();
        ImGui::PushID(c.id);
        ImGui::TableNextRow(ImGuiTableRowFlags_None, ImGui::GetFrameHeight() + 8.0f);
        if (active)
            ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ui::WithAlpha(p.accent, 0.16f)));

        // Drag handle (also the drop target for reordering).
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        if (active) {
            const ImVec2 cell = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(cell.x - 8.0f, cell.y - 8.0f),
                                                      ImVec2(cell.x - 5.0f, cell.y + ImGui::GetFrameHeight() + 8.0f),
                                                      ImGui::GetColorU32(p.accent));
            if (s.lastActiveId != c.id) {
                ImGui::SetScrollHereY(0.3f);
                s.lastActiveId = c.id;
            }
        }
        ImGui::TextColored(ui::WithAlpha(p.textMuted, 0.6f), ICON_FA_GRIP_VERTICAL);
        if (!defeatedOnly && ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
            ImGui::SetDragDropPayload(kRowPayload, &i, sizeof(int));
            ImGui::Text(ICON_FA_GRIP_VERTICAL "  %s", c.name.c_str());
            ImGui::EndDragDropSource();
        }
        ui::Tooltip("Drag to reorder (e.g. to break initiative ties)");

        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputInt("##init", &c.initiative, 0);
        if (ImGui::IsItemDeactivatedAfterEdit()) e.sortByInitiative();
        if (!defeatedOnly && ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kRowPayload)) {
                moveFrom = *static_cast<const int*>(payload->Data);
                moveTo = i;
            }
            ImGui::EndDragDropTarget();
        }

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        if (defeatedOnly) {
            ImGui::TextColored(p.textMuted, ICON_FA_SKULL "  %s", c.name.c_str());
        } else {
            ImGui::TextColored(c.isPlayer ? p.info : p.textMuted, "%s", c.isPlayer ? ICON_FA_USER : ICON_FA_DRAGON);
            ImGui::SameLine();
            {
                ScopedFont font(fonts().heading, 1.05f);
                ImGui::TextUnformatted(c.name.c_str());
            }
            if (const dnd::VaultNote* note = noteFor(c)) {
                ImGui::SameLine();
                if (ui::IconButton(ICON_FA_NOTE_STICKY, ("Show the note: " + note->title).c_str(),
                                   s.notePanel == note->path))
                    s.notePanel = s.notePanel == note->path ? "" : note->path;
            }
        }
        if (!defeatedOnly && ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kRowPayload)) {
                moveFrom = *static_cast<const int*>(payload->Data);
                moveTo = i;
            }
            ImGui::EndDragDropTarget();
        }

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, ICON_FA_SHIELD_HALVED);
        ImGui::SameLine(0, 4);
        ImGui::Text("%d", c.armorClass);

        ImGui::TableNextColumn();
        DrawHpCell(s, c, compact);

        ImGui::TableNextColumn();
        DrawConditionsCell(c, compact);

        ImGui::TableNextColumn();
        DrawRowMenu(s, c, removeId);
        ImGui::PopID();
    }
    ImGui::EndTable();
    ImGui::PopStyleVar();

    if (moveFrom >= 0 && moveTo >= 0) e.move(moveFrom, moveTo);
    if (removeId != 0) removeWithUndo(s, removeId);
}

} // namespace

dnd::Encounter& CurrentEncounter() { return state().encounter; }

std::string EncounterStatusLine() {
    const dnd::Encounter& e = state().encounter;
    if (!e.started()) return "";
    return "Round " + std::to_string(e.round()) + " - " +
           e.combatants()[static_cast<std::size_t>(e.activeIndex())].name + "'s turn";
}

bool EncounterNextTurn() {
    dnd::Encounter& e = state().encounter;
    if (!e.started()) return false;
    e.nextTurn();
    return true;
}

bool EncounterPreviousTurn() {
    dnd::Encounter& e = state().encounter;
    if (!e.started()) return false;
    e.previousTurn();
    return true;
}

// Sample encounter for --demo screenshots.
void DemoEncounter(ToolContext& ctx) {
    EncounterPageState& s = state();
    const struct {
        const char* name;
        int init, hp, ac, qty;
        bool pc;
    } rows[] = {{"Elara", 3, 24, 15, 1, true},
                {"Brom", 1, 38, 18, 1, true},
                {"Goblin", 2, 7, 15, 3, false},
                {"Hobgoblin Captain", 2, 39, 17, 1, false}};
    for (const auto& r : rows) {
        s.form = {r.name, r.init, r.hp, r.ac, r.qty, r.pc};
        addFromForm(s);
    }
    s.encounter.rollInitiative(ctx.rng, true);
    s.encounter.start();
    s.encounter.nextTurn();
    auto& list = s.encounter.combatants();
    for (auto& c : list) {
        if (c.name == "Goblin 2") s.encounter.applyDamage(c.id, 7);
        if (c.name == "Brom") {
            s.encounter.applyDamage(c.id, 21);
            c.toggleCondition(10); // poisoned
        }
        if (c.name == "Goblin 1") c.toggleCondition(11); // prone
    }
}

bool DrawStatblockCard(const std::string& yaml) {
    const auto sb = dnd::parseStatblock(yaml);
    if (!sb) return false;
    const Palette& p = palette();
    ImGui::PushID(yaml.c_str());
    ui::BeginCard("##statblock");
    {
        ScopedFont font(fonts().heading, 1.2f);
        ImGui::TextColored(p.danger, ICON_FA_DRAGON);
        ImGui::SameLine();
        ImGui::TextUnformatted(sb->name.c_str());
    }
    if (!sb->sizeType.empty()) ImGui::TextColored(p.textMuted, "%s", sb->sizeType.c_str());
    ImGui::Text(ICON_FA_SHIELD_HALVED " AC %d     " ICON_FA_HEART " HP %d%s     Init %+d%s", sb->armorClass,
                sb->hitPoints, sb->hitDice.empty() ? "" : (" (" + sb->hitDice + ")").c_str(), sb->initiativeModifier,
                sb->challenge.empty() ? "" : ("     CR " + sb->challenge).c_str());
    static const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    for (int i = 0; i < 6; ++i) {
        if (i) ImGui::SameLine(0, 18);
        ImGui::TextColored(p.textMuted, "%s", names[i]);
        ImGui::SameLine(0, 4);
        ImGui::Text("%d", sb->stats[static_cast<std::size_t>(i)]);
    }
    static int count = 1;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.5f);
    ImGui::InputInt("##count", &count, 1);
    count = std::clamp(count, 1, 20);
    ImGui::SameLine();
    if (ui::PrimaryButton(ICON_FA_KHANDA "  Add to encounter")) addStatblock(*sb, count);
    ui::EndCard();
    ImGui::PopID();
    return true;
}

void DrawEncounterPage(ToolContext& ctx) {
    EncounterPageState& s = state();
    dnd::Encounter& e = s.encounter;
    DrawNotePanel(s, ctx);

    // Space / Shift+Space advance turns while this page has focus and no text field is active.
    if (e.started() && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
        ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
        if (ImGui::GetIO().KeyShift)
            e.previousTurn();
        else
            e.nextTurn();
    }

    ui::BeginCard("add");
    DrawAddBar(s);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("turn");
    DrawTurnBanner(s, ctx);
    ui::EndCard();
    ImGui::Spacing();

    if (e.combatants().empty()) {
        ui::EmptyState(ICON_FA_USERS, "No combatants yet.");
        return;
    }

    // Toolbar.
    if (ImGui::Button(ICON_FA_ARROW_DOWN_9_1 "  Sort by initiative")) e.sortByInitiative();
    ImGui::SameLine();
    if (e.started()) {
        if (ImGui::Button(ICON_FA_DICE_D20 "  Re-roll initiative")) e.rollInitiative(ctx.rng, true);
        ImGui::SameLine();
    }
    if (campaigns().active()) {
        ImGui::BeginDisabled(campaigns().party.empty());
        if (ImGui::Button(ICON_FA_USERS "  Add party")) AddPartyToEncounter();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FEATHER_POINTED "  Add to session note"))
            AppendToSession("Combat (" + std::to_string(e.combatants().size()) + " combatants)", CombatSummaryLines());
        ui::Tooltip(
            "Appends a combat summary (outcome, party HP and conditions, loot logged today) to today's session note");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FLOPPY_DISK "  Save to campaign")) ImGui::OpenPopup("save_encounter");
        if (ImGui::BeginPopup("save_encounter")) {
            static std::string name;
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
            const bool enter =
                ImGui::InputTextWithHint("##name", "Encounter name", &name, ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::BeginDisabled(name.empty());
            if ((ui::PrimaryButton("Save") || (enter && !name.empty())) && SaveCurrentEncounter(name)) {
                name.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        ImGui::SameLine();
    }
    if (ui::DangerButton(ICON_FA_TRASH "  Clear all"))
        ui::RequestConfirm("Clear the encounter?", "All combatants will be removed.", "Clear all", [&s] {
            const dnd::Encounter snapshot = s.encounter;
            s.encounter.clear();
            Toast("Encounter cleared", ToastKind::Info, [&s, snapshot] { s.encounter = snapshot; });
        });

    DrawCombatantRows(s, false, "##active_rows");

    const auto defeated = std::count_if(e.combatants().begin(), e.combatants().end(),
                                        [](const dnd::Combatant& c) { return c.isDefeated(); });
    if (defeated > 0) {
        ImGui::Spacing();
        const std::string header =
            std::string(ICON_FA_SKULL "  Defeated (") + std::to_string(defeated) + ")###defeated";
        if (ImGui::CollapsingHeader(header.c_str())) DrawCombatantRows(s, true, "##defeated_rows");
    }
}

} // namespace MyApp

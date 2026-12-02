// Tables page: roll on your vault tables, 5etools' tables and tables made here. Results
// collect in a set where lines can be locked and the rest rerolled, then saved as a note.

#include "core/config.h"
#include "core/note.h"
#include "core/storage.h"
#include "core/tables.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/application.h"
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
#include <chrono>
#include <future>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct ResultLine {
    std::string tableKey;
    dnd::TableRollResult result;
    bool locked = false;
};

struct TablesPageState {
    // Sources
    std::vector<dnd::RandomTable> vaultTables;
    int vaultFor = -1;
    std::vector<dnd::RandomTable> toolsTables;
    bool toolsLoaded = false;
    std::future<std::vector<dnd::RandomTable>> toolsLoading; // parsed off the UI thread (items.json is big)
    std::map<std::string, const dnd::RandomTable*> byName;   // lower-case name -> table
    // UI
    int source = 0;  // 0 mine, 1 5etools, 2 all
    int edition = 0; // 0 both, 1 2014, 2 2024
    std::string search;
    std::string selected; // table key
    std::vector<ResultLine> results;
    // New table editor
    std::string newName, newRows;
    bool editorOpen = false;
};

TablesPageState& state() {
    static TablesPageState s;
    return s;
}

bool isTableNote(const dnd::VaultNote& n) {
    for (const auto& t : n.tags)
        if (dnd::containsIgnoreCase(t, "table")) return true;
    const std::string folder = dnd::toLower(n.folder);
    return folder.find("tables") != std::string::npos || folder.find("random") != std::string::npos;
}

// `wait`: for actions that need the 5etools tables now (rolling from another page).
void refresh(TablesPageState& s, bool wait = false) {
    bool changed = false;
    if (vaultStore().ready() && s.vaultFor != vaultStore().index().generation()) {
        const dnd::VaultIndex& vault = vaultStore().index();
        s.vaultFor = vault.generation();
        s.vaultTables.clear();
        for (const auto& n : vault.notes()) {
            if (!isTableNote(n)) continue;
            if (const auto text = vault.text(n.path)) {
                auto found = dnd::parseMarkdownTables(*text, n.title, n.path);
                for (auto& t : found) s.vaultTables.push_back(std::move(t));
            }
        }
        changed = true;
    }
    if (!s.toolsLoaded && !s.toolsLoading.valid())
        s.toolsLoading = std::async(std::launch::async, [dir = fiveTools().path()] {
            std::vector<dnd::RandomTable> tables;
            if (const auto text = dnd::readTextFile(dir + "/generated/gendata-tables.json"))
                tables = dnd::parse5etoolsTables(*text);
            if (const auto text = dnd::readTextFile(dir + "/items.json")) { // trinkets, Bag of Tricks, ...
                auto embedded = dnd::parse5etoolsEmbeddedTables(*text, "item");
                for (auto& t : embedded) tables.push_back(std::move(t));
                std::stable_sort(tables.begin(), tables.end(),
                                 [](const dnd::RandomTable& a, const dnd::RandomTable& b) {
                                     return dnd::toLower(a.name) < dnd::toLower(b.name);
                                 });
            }
            return tables;
        });
    if (!s.toolsLoaded && s.toolsLoading.valid() &&
        (wait || IsScreenshotMode() || s.toolsLoading.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
        s.toolsTables = s.toolsLoading.get();
        s.toolsLoaded = true;
        changed = true;
    }
    if (changed) {
        s.byName.clear();
        // 5etools first so the vault's own tables win on name clashes.
        for (const auto& t : s.toolsTables) s.byName[dnd::toLower(t.name)] = &t;
        for (const auto& t : s.vaultTables) {
            s.byName[dnd::toLower(t.name)] = &t;
            // [[Note]] -> the note's first table
            const auto title = dnd::toLower(t.name.substr(0, t.name.find(" > ")));
            s.byName.emplace(title, &t);
        }
    }
}

const dnd::RandomTable* findByKey(const TablesPageState& s, const std::string& key) {
    for (const auto* list : {&s.vaultTables, &s.toolsTables})
        for (const auto& t : *list)
            if (t.key() == key) return &t;
    return nullptr;
}

dnd::TableResolver resolver(const TablesPageState& s) {
    return [&s](const std::string& name) -> const dnd::RandomTable* {
        const auto it = s.byName.find(dnd::toLower(name));
        return it == s.byName.end() ? nullptr : it->second;
    };
}

void roll(ToolContext& ctx, TablesPageState& s, const dnd::RandomTable& t) {
    ResultLine line{t.key(), dnd::rollTable(t, ctx.rng, resolver(s)), false};
    PushHistory("tables", ICON_FA_TABLE_LIST, "Table",
                t.name + ": " + dnd::monsterPlainText(line.result.text) + " (" + std::to_string(line.result.roll) +
                    ")");
    s.results.push_back(std::move(line));
}

void DrawResultTree(ToolContext& ctx, const dnd::TableRollResult& r, int depth) {
    const Palette& p = palette();
    ImGui::TextColored(p.textMuted, "%s%s  (%d)", depth ? "\xe2\x86\xb3 " : "", r.table.c_str(), r.roll);
    ImGui::Indent(ImGui::GetFontSize());
    DrawTaggedText(ctx, r.text);
    for (const auto& n : r.nested) DrawResultTree(ctx, n, depth + 1);
    ImGui::Unindent(ImGui::GetFontSize());
}

void SaveResults(const TablesPageState& s) {
    if (!vaultStore().ready() || s.results.empty()) return;
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string folder = LayoutFolder("generated");
    std::string title = s.results.front().result.table;
    title = title.substr(title.rfind(" > ") == std::string::npos ? 0 : title.rfind(" > ") + 3);
    title = dnd::safeNoteName(title + " roll");
    const std::string prefix = folder.empty() ? title : folder + "/" + title;
    std::string rel = prefix + ".md";
    for (int n = 2; dnd::fileStamp(vault.absolutePath(rel)).exists; ++n) rel = prefix + " " + std::to_string(n) + ".md";
    dnd::Note note = dnd::Note::parse("");
    note.setList("tags", {"generated", "dnd-toolbox/generated"});
    std::string body = "# " + title + "\n\n";
    for (const auto& line : s.results)
        for (const auto& l : dnd::tableResultLines(line.result)) body += l + "\n";
    note.body = body;
    std::string error;
    if (dnd::writeFileAtomic(vault.absolutePath(rel), note.serialize(), &error)) {
        vaultStore().refreshSoon();
        Toast("Created " + rel, ToastKind::Success);
    } else {
        Toast("Couldn't create the note: " + error, ToastKind::Error);
    }
}

void DrawEditor(TablesPageState& s) {
    if (s.editorOpen) {
        ImGui::OpenPopup("New table");
        s.editorOpen = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("New table", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22);
    ImGui::InputTextWithHint("##name", "Table name, e.g. Tavern Rumors", &s.newName);
    ImGui::TextColored(palette().textMuted,
                       "One result per line. \"3x \" makes a line 3 times as likely; dice like 2d4 and\n"
                       "[[Other table]] are rolled when the result comes up.");
    ImGui::InputTextMultiline("##rows", &s.newRows, ImVec2(ImGui::GetFontSize() * 22, ImGui::GetFontSize() * 12));
    std::vector<std::pair<int, std::string>> rows;
    std::size_t start = 0;
    while (start <= s.newRows.size()) {
        const auto nl = s.newRows.find('\n', start);
        std::string line = dnd::trim(s.newRows.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
        if (!line.empty()) {
            int w = 1;
            std::size_t i = 0;
            while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i]))) ++i;
            if (i > 0 && i + 1 < line.size() && (line[i] == 'x' || line[i] == 'X') && line[i + 1] == ' ') {
                w = std::max(1, std::stoi(line.substr(0, i)));
                line = dnd::trim(line.substr(i + 2));
            }
            rows.emplace_back(w, line);
        }
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    int total = 0;
    for (const auto& [w, t] : rows) total += w;
    ImGui::TextColored(palette().textMuted, "%zu rows, rolled on a d%d", rows.size(), total);
    const std::string folder = LayoutFolder("table");
    ImGui::BeginDisabled(dnd::trim(s.newName).empty() || rows.empty() || !vaultStore().ready());
    if (ui::PrimaryButton("Save table")) {
        const dnd::VaultIndex& vault = vaultStore().index();
        const std::string rel = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(dnd::trim(s.newName)) + ".md";
        std::string error;
        if (dnd::fileStamp(vault.absolutePath(rel)).exists) {
            Toast("A note called " + rel + " already exists", ToastKind::Warning);
        } else if (dnd::writeFileAtomic(vault.absolutePath(rel), dnd::tableNoteText(dnd::trim(s.newName), rows),
                                        &error)) {
            vaultStore().refreshSoon();
            Toast("Saved " + rel, ToastKind::Success);
            s.newName.clear();
            s.newRows.clear();
            ImGui::CloseCurrentPopup();
        } else {
            Toast("Couldn't save: " + error, ToastKind::Error);
        }
    }
    ImGui::EndDisabled();
    ui::Tooltip(("Saved as a note in " + folder).c_str());
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    if (!vaultStore().ready()) ImGui::TextColored(palette().warning, "Connect your Obsidian vault to save tables.");
    ImGui::EndPopup();
}

void DrawList(TablesPageState& s) {
    const Palette& p = palette();
    const char* sources[] = {"My tables", "5etools", "All"};
    ui::SegmentedControl("tbl_source", sources, 3, &s.source);
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_PLUS, "New table (saved as a vault note)")) s.editorOpen = true;
    if (s.source != 0) {
        const char* editions[] = {"Both", "2014", "2024"};
        ui::SegmentedControl("tbl_edition", editions, 3, &s.edition);
    }
    ui::SearchBox("##tbl_search", s.search, "Search tables");
    std::vector<const dnd::RandomTable*> shown;
    auto consider = [&](const std::vector<dnd::RandomTable>& list, bool tools) {
        for (const auto& t : list) {
            if (!s.search.empty() && !dnd::containsIgnoreCase(t.name, s.search)) continue;
            if (tools && s.edition == 1 && dnd::is2024Source(t.source)) continue;
            if (tools && s.edition == 2 && !dnd::is2024Source(t.source)) continue;
            shown.push_back(&t);
        }
    };
    if (s.source != 1) consider(s.vaultTables, false);
    if (s.source != 0) consider(s.toolsTables, true);
    ImGui::TextColored(p.textMuted, "%zu tables", shown.size());
    if (s.source != 0 && !s.toolsLoaded) {
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "(loading 5etools tables...)");
    }
    if (shown.empty() && s.source == 0)
        ImGui::TextWrapped(
            "No tables in your vault yet. Tag a note #table (or put it in a Tables folder): its markdown "
            "tables and lists become rollable. Or click + to make one.");
    ImGui::BeginChild("##tables", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(shown.size()));
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const auto& t = *shown[static_cast<std::size_t>(i)];
            ImGui::PushID(i);
            const std::string tag = t.origin == "vault" ? "vault" : t.source;
            const float tagW = ImGui::CalcTextSize(tag.c_str()).x;
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const float width = ImGui::GetContentRegionAvail().x;
            if (ImGui::Selectable("##t", s.selected == t.key(), 0, ImVec2(width, 0))) s.selected = t.key();
            if (ImGui::IsItemHovered() && ImGui::CalcTextSize(t.name.c_str()).x > width - tagW - 12)
                ui::ShowTooltip(t.name.c_str());
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float clipRight = pos.x + width - tagW - 10;
            dl->PushClipRect(pos, ImVec2(clipRight, pos.y + ImGui::GetTextLineHeight()), true);
            dl->AddText(pos, ImGui::GetColorU32(p.text), t.name.c_str());
            dl->PopClipRect();
            dl->AddText(ImVec2(pos.x + width - tagW, pos.y),
                        ImGui::GetColorU32(t.origin == "vault"           ? p.accent
                                           : dnd::is2024Source(t.source) ? p.info
                                                                         : p.textMuted),
                        tag.c_str());
            ImGui::PopID();
        }
    ImGui::EndChild();
}

void DrawSelected(ToolContext& ctx, TablesPageState& s) {
    const Palette& p = palette();
    const dnd::RandomTable* t = findByKey(s, s.selected);
    if (!t) {
        ui::EmptyState(ICON_FA_TABLE_LIST, "Pick a table to roll on.");
        return;
    }
    {
        ScopedFont font(fonts().heading, 1.3f);
        ImGui::TextUnformatted(t->name.c_str());
    }
    ImGui::TextColored(p.textMuted, "d%d, %zu rows - %s", t->die, t->rows.size(),
                       t->origin == "vault" ? t->source.c_str() : ("5etools " + t->source).c_str());
    if (ui::PrimaryButton((std::string(ICON_FA_DICE "  Roll d") + std::to_string(t->die)).c_str())) roll(ctx, s, *t);
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_DICE "  Roll 3")) {
        for (int i = 0; i < 3; ++i) roll(ctx, s, *t);
    }
    if (ImGui::CollapsingHeader("Rows")) {
        if (ImGui::BeginTable("##rows", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
            ImGui::TableSetupColumn("d", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 4);
            ImGui::TableSetupColumn("Result", ImGuiTableColumnFlags_WidthStretch);
            for (std::size_t i = 0; i < t->rows.size(); ++i) {
                const auto& r = t->rows[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(p.textMuted, "%s",
                                   r.min == r.max ? std::to_string(r.min).c_str()
                                                  : (std::to_string(r.min) + "-" + std::to_string(r.max)).c_str());
                ImGui::TableNextColumn();
                ImGui::PushID(static_cast<int>(i));
                DrawTaggedText(ctx, r.text);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
}

void DrawResults(ToolContext& ctx, TablesPageState& s) {
    const Palette& p = palette();
    ui::SectionLabel("Results");
    if (s.results.empty()) {
        ImGui::TextColored(p.textMuted, "Rolls collect here. Lock the ones you like and reroll the rest.");
        return;
    }
    if (ImGui::Button(ICON_FA_ROTATE "  Reroll unlocked")) {
        for (auto& line : s.results)
            if (!line.locked)
                if (const auto* t = findByKey(s, line.tableKey)) line.result = dnd::rollTable(*t, ctx.rng, resolver(s));
    }
    ImGui::SameLine();
    std::string text;
    for (const auto& line : s.results)
        for (const auto& l : dnd::tableResultLines(line.result)) text += l + "\n";
    ui::CopyButton("copy_results", text, "Copy as markdown");
    if (vaultStore().ready()) {
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FILE_CIRCLE_PLUS "  Save as note")) SaveResults(s);
        ui::Tooltip(("Saved in " + LayoutFolder("generated")).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_BROOM "  Clear unlocked"))
        s.results.erase(
            std::remove_if(s.results.begin(), s.results.end(), [](const ResultLine& l) { return !l.locked; }),
            s.results.end());
    int remove = -1;
    for (std::size_t i = 0; i < s.results.size(); ++i) {
        auto& line = s.results[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::Separator();
        if (ui::IconButton(line.locked ? ICON_FA_LOCK : ICON_FA_LOCK_OPEN, line.locked ? "Locked" : "Lock",
                           line.locked))
            line.locked = !line.locked;
        ImGui::SameLine();
        if (ui::IconButton(ICON_FA_XMARK, "Remove")) remove = static_cast<int>(i);
        ImGui::SameLine();
        ImGui::BeginGroup();
        DrawResultTree(ctx, line.result, 0);
        ImGui::EndGroup();
        ImGui::PopID();
    }
    if (remove >= 0) s.results.erase(s.results.begin() + remove);
}

} // namespace

void DrawTablesPage(ToolContext& ctx) {
    TablesPageState& s = state();
    refresh(s);
    if (ImGui::BeginTable("##tables_layout", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("list", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 19);
        ImGui::TableSetupColumn("main", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextColumn();
        ImGui::BeginChild("##tl", ImVec2(0, ImGui::GetContentRegionAvail().y));
        DrawList(s);
        ImGui::EndChild();
        ImGui::TableNextColumn();
        ImGui::BeginChild("##tm", ImVec2(0, ImGui::GetContentRegionAvail().y));
        DrawSelected(ctx, s);
        ImGui::Spacing();
        DrawResults(ctx, s);
        ImGui::EndChild();
        ImGui::EndTable();
    }
    DrawEditor(s);
}

std::optional<dnd::TableRollResult> RollNamedTable(ToolContext& ctx, const std::string& name) {
    TablesPageState& s = state();
    refresh(s, true);
    const auto it = s.byName.find(dnd::toLower(name));
    if (it == s.byName.end()) return std::nullopt;
    return dnd::rollTable(*it->second, ctx.rng, resolver(s));
}

std::vector<const dnd::RandomTable*> FindTables(const std::string& nameContains) {
    TablesPageState& s = state();
    refresh(s, true);
    std::vector<const dnd::RandomTable*> out;
    for (const auto* list : {&s.vaultTables, &s.toolsTables})
        for (const auto& t : *list)
            if (dnd::containsIgnoreCase(t.name, nameContains)) out.push_back(&t);
    return out;
}

void DemoTables(ToolContext& ctx) {
    TablesPageState& s = state();
    refresh(s, true);
    for (const auto& t : s.toolsTables)
        if (t.name == "Wild Magic Surge" && t.source == "XPHB") {
            s.source = 1;
            s.selected = t.key();
            roll(ctx, s, t);
            roll(ctx, s, t);
            s.results.front().locked = true;
            break;
        }
}

} // namespace MyApp

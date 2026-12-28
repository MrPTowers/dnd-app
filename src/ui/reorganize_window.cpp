// "Reorganize vault" window: pick the folders to tidy, preview where each note would go
// (grouped by destination), approve notes one by one and choose folders for the ones the
// app isn't sure about. Nothing is moved until the plan is applied.

#include "core/campaign.h"
#include "core/log.h"
#include "core/note.h"
#include "core/reorganize.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"
#include "ui/world_settings.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace MyApp {

namespace {

struct ReorgState {
    bool open = false;
    std::set<std::string> folders; // ticked folders ("" = vault root)
    std::vector<dnd::PlannedMove> plan;
    std::vector<bool> approved;
    std::map<std::string, std::string> sessionGroups;
    int planFor = -1; // vault generation the plan was made for
    bool dirty = true;
    bool groupsLoaded = false;
    std::string filter;
    bool showPlan = false;  // go to the second tab
    std::string lastResult; // summary of the last apply / undo
};

ReorgState& state() {
    static ReorgState s;
    return s;
}

// Session group -> campaign folder for every campaign with a DnD Toolbox folder.
std::map<std::string, std::string> loadSessionGroups() {
    std::map<std::string, std::string> groups;
    const std::string root = settings().vaultPath;
    for (const auto& folder : campaigns().campaignFolders)
        if (const auto c = dnd::Campaign::open(root, folder, false))
            if (const std::string g = c->sessionGroup(); !g.empty()) groups[g] = folder;
    return groups;
}

void replan(ReorgState& s) {
    const dnd::VaultIndex& vault = vaultStore().index();
    dnd::ReorgOptions options;
    options.includedFolders.assign(s.folders.begin(), s.folders.end());
    options.scope = CurrentWorldScope();
    options.sessionGroups = s.sessionGroups;
    options.campaignFolders = campaigns().campaignFolders;
    options.folderRules = CurrentWorldSettings().folders;
    s.plan = s.folders.empty() ? std::vector<dnd::PlannedMove>{} : dnd::planReorganization(vault, options);
    s.approved.assign(s.plan.size(), true);
    for (std::size_t i = 0; i < s.plan.size(); ++i)
        if (s.plan[i].unsure) s.approved[i] = false;
    s.planFor = vault.generation();
    s.dirty = false;
}

std::string folderOf(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

std::string fileOf(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

void DrawFolderPicker(ReorgState& s, const dnd::VaultIndex& vault) {
    const Palette& p = palette();
    ui::SectionLabel("Folders to tidy");
    ui::WrapText(p.textMuted, "Only notes inside ticked folders can move.");
    // Top-level folders, plus the world folder's sections and campaigns so they can be picked
    // separately. Root notes are DM tools and never move.
    const std::string world = CurrentWorldFolder();
    const auto& campaignList = campaigns().campaignFolders;
    std::map<std::string, int> counts;
    auto sectionOf = [&](const std::string& folder) {
        for (const auto& c : campaignList)
            if (folder == c || folder.rfind(c + "/", 0) == 0) return c;
        std::string top = folder.substr(0, folder.find('/'));
        if (top != world || folder == world) return top;
        const auto second = folder.find('/', world.size() + 1);
        return folder.substr(0, second);
    };
    for (const auto& n : vault.notes()) {
        if (n.folder.empty() || dnd::isProtectedFolder(n.folder) || !CurrentWorldScope().has(n.folder)) continue;
        ++counts[sectionOf(n.folder)];
    }
    ui::BeginPanel("##folders", ImVec2(0, ImGui::GetFontSize() * 11));
    for (const auto& [folder, count] : counts) {
        bool on = s.folders.count(folder) > 0;
        const bool isCampaign = std::find(campaignList.begin(), campaignList.end(), folder) != campaignList.end();
        const bool inWorld = !world.empty() && folder.rfind(world + "/", 0) == 0;
        const std::string shown = isCampaign ? "    " + folder.substr(folder.rfind('/') + 1)
                                  : inWorld  ? "    " + folder.substr(world.size() + 1)
                                             : folder;
        std::string label = shown;
        label += isCampaign ? "  (campaign, " : inWorld ? "  (world, " : "  (";
        label += std::to_string(count) + ")##";
        label += folder;
        if (ui::CheckboxWrapped(label.c_str(), &on)) {
            if (on)
                s.folders.insert(folder);
            else
                s.folders.erase(folder);
            s.dirty = true;
        }
    }
    ui::EndPanel();
    ImGui::PushTextWrapPos(0.0f);
    ui::WrapText(p.textMuted, "Notes at the vault root (DM tools), Templates, attachments, .obsidian and DnD "
                              "Toolbox folders are never moved. Shared world notes never move into a campaign.");
    ImGui::PopTextWrapPos();
}

std::string backupRoot() { return dnd::userFile("vault-backups"); }

std::string summarize(const dnd::ReorgResult& r, bool undo) {
    std::string text = undo ? "Undone: " + std::to_string(r.moved) + " notes moved back"
                            : "Moved " + std::to_string(r.moved) + " notes";
    if (!undo && r.attachmentsMoved) text += " and " + std::to_string(r.attachmentsMoved) + " attachments";
    if (!undo && r.linksRewritten) text += ", updated " + std::to_string(r.linksRewritten) + " links";
    text += ".";
    if (!r.errors.empty()) text += " " + std::to_string(r.errors.size()) + " problems (see the log file).";
    return text;
}

void ApplyPlan(ReorgState& s) {
    if (dnd::isObsidianRunning()) {
        Toast("Close Obsidian first: moving notes while it's open can make it lose or duplicate them.",
              ToastKind::Warning);
        return;
    }
    std::vector<dnd::PlannedMove> approved;
    for (std::size_t i = 0; i < s.plan.size(); ++i)
        if (s.approved[i] && !s.plan[i].to.empty()) approved.push_back(s.plan[i]);
    ui::RequestConfirm("Move " + std::to_string(approved.size()) + " notes?",
                       "A backup of every file that moves or changes is kept, and the whole reorganization can be "
                       "undone from this window.",
                       "Move notes", [approved] {
                           ReorgState& st = state();
                           MapMakerClose(); // its file may change or move
                           const auto result = dnd::applyReorganization(vaultStore().index(), approved, backupRoot());
                           if (campaigns().active()) campaigns().handouts = campaigns().campaign->loadHandouts();
                           for (const auto& e : result.errors) dnd::log::warning("Reorganize: " + e);
                           st.lastResult = summarize(result, false);
                           Toast(st.lastResult, result.errors.empty() ? ToastKind::Success : ToastKind::Warning);
                           vaultStore().refreshSoon();
                           st.dirty = true;
                       });
}

void DrawPlan(ReorgState& s, const dnd::VaultIndex& vault) {
    const Palette& p = palette();
    if (s.folders.empty()) {
        ui::EmptyState(ICON_FA_FOLDER_TREE, "Tick the folders you want to tidy.");
        return;
    }
    if (s.plan.empty()) {
        if (!s.lastResult.empty()) ui::WrapText(p.success, s.lastResult);
        ui::EmptyState(ICON_FA_CIRCLE_CHECK, "Every note in the ticked folders is where it belongs.");
        return;
    }
    int sure = 0, chosen = 0, unsure = 0;
    for (std::size_t i = 0; i < s.plan.size(); ++i) {
        if (s.plan[i].unsure && s.plan[i].to.empty())
            ++unsure;
        else
            ++sure;
        if (s.approved[i]) ++chosen;
    }
    ImGui::Text("%d notes would move, %d need a folder from you.", sure, unsure);
    ImGui::SameLine();
    ImGui::TextColored(p.accent, "%d approved", chosen);
    ImGui::SameLine(0, 16);
    if (ImGui::SmallButton("Approve all")) {
        for (std::size_t i = 0; i < s.plan.size(); ++i) s.approved[i] = !s.plan[i].to.empty();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Approve none")) s.approved.assign(s.plan.size(), false);
    ImGui::BeginDisabled(chosen == 0);
    const std::string apply = std::string(ICON_FA_TRUCK_RAMP_BOX "  Move ") + std::to_string(chosen) + " notes";
    if (ui::PrimaryButton(apply.c_str())) ApplyPlan(s);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ui::WrapText(p.textMuted, "Close Obsidian first. A backup is kept and it can be undone.");
    if (!s.lastResult.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(p.success, "%s", s.lastResult.c_str());
        ImGui::PopTextWrapPos();
    }
    ui::SearchBox("##plan_filter", s.filter, "Filter notes", ImGui::GetFontSize() * 16);

    // After: destination folders with the notes moving into them.
    std::map<std::string, std::vector<std::size_t>> byFolder;
    std::vector<std::size_t> pending;
    for (std::size_t i = 0; i < s.plan.size(); ++i) {
        if (!s.filter.empty() && !dnd::containsIgnoreCase(s.plan[i].from, s.filter)) continue;
        if (s.plan[i].to.empty())
            pending.push_back(i);
        else
            byFolder[folderOf(s.plan[i].to)].push_back(i);
    }
    ui::BeginPanel("##plan", ImVec2(0, 0));
    if (!pending.empty()) {
        ImGui::SetNextItemOpen(true, ImGuiCond_Once);
        if (ImGui::TreeNode((std::string(ICON_FA_CIRCLE_QUESTION "  Needs a folder (") +
                             std::to_string(pending.size()) + ")###pending")
                                .c_str())) {
            const auto folders = vault.folders();
            for (std::size_t i : pending) {
                auto& m = s.plan[i];
                ImGui::PushID(static_cast<int>(i));
                ImGui::TextUnformatted(m.from.c_str());
                ImGui::SameLine();
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(p.textMuted, "(%s)", m.reason.c_str());
                ImGui::PopTextWrapPos();
                ImGui::Indent();
                ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
                if (ImGui::BeginCombo("##to", "Choose a folder...", ImGuiComboFlags_HeightLarge)) {
                    for (const auto& f : folders) {
                        if (dnd::isProtectedFolder(f) || f == folderOf(m.from)) continue;
                        if (ui::Selectable(f.c_str())) {
                            m.to = f + "/" + fileOf(m.from);
                            m.unsure = false;
                            m.reason = "chosen by you";
                            s.approved[i] = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::Unindent();
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
    }
    const auto existing = vault.folders();
    for (const auto& [folder, indices] : byFolder) {
        const bool exists = std::find(existing.begin(), existing.end(), folder) != existing.end();
        ImGui::SetNextItemOpen(true, ImGuiCond_Once);
        std::string label = exists ? ICON_FA_FOLDER "  " : ICON_FA_FOLDER_PLUS "  ";
        label += folder;
        label += "  (" + std::to_string(indices.size()) + ")###";
        label += folder;
        if (!ImGui::TreeNode(label.c_str())) continue;
        const std::string& scope = s.plan[indices.front()].scope;
        if (!scope.empty()) {
            ImGui::SameLine();
            ui::Chip(scope == "world" ? ICON_FA_EARTH_AMERICAS " world" : (ICON_FA_BOOK_ATLAS " " + scope).c_str(),
                     scope == "world" ? p.info : p.accent);
        }
        if (!exists) {
            ImGui::SameLine();
            ImGui::TextColored(p.info, "new folder");
        }
        for (std::size_t i : indices) {
            const auto& m = s.plan[i];
            ImGui::PushID(static_cast<int>(i));
            bool on = s.approved[i];
            if (ImGui::Checkbox(fileOf(m.to).c_str(), &on)) s.approved[i] = on;
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "from %s  -  %s",
                               folderOf(m.from).empty() ? "(root)" : folderOf(m.from).c_str(), m.reason.c_str());
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    ui::EndPanel();
}

// The world's part of a path: "Sagar/Places" -> "Places".
std::string inWorld(const std::string& folder) {
    const std::string world = CurrentWorldFolder();
    return !world.empty() && folder.rfind(world + "/", 0) == 0 ? folder.substr(world.size() + 1) : folder;
}

struct TypeRow {
    const dnd::LayoutType* type;
    int notes = 0;
    std::string now; // where most of them are, "" when they're in several places or there are none
};

const std::vector<TypeRow>& typeRows() {
    static std::vector<TypeRow> rows;
    static int generation = -3;
    if (generation == WorldViewGeneration()) return rows;
    generation = WorldViewGeneration();
    const dnd::VaultIndex& vault = vaultStore().index();
    rows.clear();
    for (const auto& type : dnd::layoutTypes()) {
        TypeRow row{&type, 0, ""};
        std::map<std::string, int> folders;
        for (const auto& n : vault.notes())
            if (!dnd::isProtectedFolder(n.folder) && CurrentWorldScope().inside(n.path) &&
                dnd::FolderLayout::typeOf(n) == type.id) {
                ++row.notes;
                for (std::string f = n.folder; !f.empty(); f = folderOf(f)) ++folders[f];
            }
        for (const auto& [folder, count] : folders)
            if (count * 4 >= row.notes * 3 && folder.size() > row.now.size()) row.now = folder;
        row.now = row.now == CurrentWorldFolder() ? "" : inWorld(row.now);
        rows.push_back(std::move(row));
    }
    return rows;
}

void setRules(ReorgState& s, std::map<std::string, std::string> rules) {
    dnd::WorldSettings world = CurrentWorldSettings();
    world.folders = std::move(rules);
    if (SaveWorldSettings(world)) s.dirty = true;
}

// Each type's folder: as the vault has it now, by the app's layout, or one of the user's choice.
void DrawTypeFolders(ReorgState& s, const dnd::VaultIndex& vault) {
    const Palette& p = palette();
    const auto& rules = CurrentWorldSettings().folders;
    ui::WrapText(p.textMuted, "Pick where each type of note belongs in this world. New notes go there from now on; "
                              "the ones you have only move when you say so, in the next tab.");
    if (ui::Button("New layout for all")) setRules(s, dnd::nestedLayoutRules());
    ui::Tooltip("Places inside their landmass, buildings and shops inside their town, and the rest by type");
    ui::FlowSameLine(ui::ButtonWidth("Keep all as now"));
    if (ui::Button("Keep all as now")) setRules(s, {});
    const char* next = "See what moves  " ICON_FA_ARROW_RIGHT;
    ui::FlowSameLine(ui::ButtonWidth(next));
    if (ui::PrimaryButton(next)) {
        s.showPlan = true;
        if (s.folders.empty()) // everything of the world's but its campaigns
            for (const auto& f : vault.folders()) {
                const std::string rest = inWorld(f);
                if (rest != f && rest.find('/') == std::string::npos && rest != "Campaigns" &&
                    !dnd::isProtectedFolder(f) && CurrentWorldScope().inside(f))
                    s.folders.insert(f);
            }
        s.dirty = true;
    }
    ImGui::Spacing();
    std::map<std::string, std::string> changed = rules;
    if (ImGui::BeginTable("##types", 4,
                          ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY |
                              ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Type", 0, 1.1f);
        ImGui::TableSetupColumn("Now", 0, 1.8f);
        ImGui::TableSetupColumn("New layout", 0, 2.1f);
        ImGui::TableSetupColumn("Use", 0, 1.6f);
        ImGui::TableHeadersRow();
        for (const auto& row : typeRows()) {
            const std::string id = row.type->id;
            const auto rule = rules.find(id);
            ImGui::PushID(id.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ui::FitText(row.type->plural);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            const std::string count = " (" + std::to_string(row.notes) + ")";
            ui::FitTextColored(p.textMuted, row.notes == 0    ? "no notes yet"
                                            : row.now.empty() ? "in several places" + count
                                                              : row.now + count);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ui::FitTextColored(p.textMuted, row.type->shown);
            ImGui::TableNextColumn();
            const std::string shown = rule == rules.end()                  ? "As now"
                                      : rule->second == dnd::kNestedLayout ? "New layout"
                                                                           : rule->second;
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##use", shown.c_str(), ImGuiComboFlags_HeightLarge)) {
                if (ui::Selectable("As now", rule == rules.end())) changed.erase(id);
                ui::Tooltip("Where most notes of this type are");
                if (ui::Selectable("New layout", shown == "New layout")) changed[id] = dnd::kNestedLayout;
                ImGui::Separator();
                for (const auto& f : vault.folders()) {
                    const std::string folder = inWorld(f);
                    if (!CurrentWorldScope().inside(f) || dnd::isProtectedFolder(f) || f == CurrentWorldFolder() ||
                        folder == "Campaigns" || folder.rfind("Campaigns/", 0) == 0)
                        continue;
                    if (ui::Selectable(folder.c_str(), rule != rules.end() && rule->second == folder))
                        changed[id] = folder;
                }
                ImGui::EndCombo();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (changed != rules) setRules(s, std::move(changed));
}

// Where notes the app creates will go (follows the layout; Campaign.md can override).
void DrawNewNoteFolders() {
    ImGui::Spacing();
    ui::SectionLabel("New notes go to");
    static const char* kinds[][2] = {{"npc", "NPCs"},   {"monster", "Monsters"}, {"session", "Sessions"},
                                     {"shop", "Shops"}, {"item", "Items"},       {"route", "Routes"},
                                     {"slab", "Slabs"}, {"map", "Maps"}};
    for (const auto& k : kinds) {
        const std::string folder = LayoutFolder(k[0]);
        ImGui::TextColored(palette().textMuted, "%s:", k[1]);
        ImGui::SameLine(ImGui::GetFontSize() * 5.5f);
        ui::FitText(folder.empty() ? "(vault root)" : folder);
    }
    ui::HelpMarker("By the folders you picked for this world, else learned from where your notes already live. For "
                   "sessions, routes and slabs, add a property such as\nfolder-route: World/Routes to the campaign's "
                   "DnD Toolbox/Campaign.md.");
}

// Earlier reorganizations that can still be undone.
void DrawHistory(ReorgState& s) {
    const auto logs = dnd::listReorganizations(backupRoot());
    if (logs.empty()) return;
    ImGui::Spacing();
    ui::SectionLabel("Past reorganizations");
    for (const auto& dir : logs) {
        ImGui::PushID(dir.c_str());
        const int moves = dnd::reorganizationSize(dir);
        const std::string name = std::filesystem::u8path(dir).filename().u8string();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name.c_str());
        ImGui::SameLine();
        ImGui::TextColored(palette().textMuted, "%d files", moves);
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_ROTATE_LEFT "  Undo")) {
            if (dnd::isObsidianRunning()) {
                Toast("Close Obsidian first, then undo.", ToastKind::Warning);
            } else {
                ui::RequestConfirm("Undo this reorganization?",
                                   "Files go back where they were and their original links are restored. Notes edited "
                                   "since are moved back but keep their edits.",
                                   "Undo", [dir] {
                                       ReorgState& st = state();
                                       MapMakerClose();
                                       const auto result = dnd::undoReorganization(settings().vaultPath, dir);
                                       if (campaigns().active())
                                           campaigns().handouts = campaigns().campaign->loadHandouts();
                                       for (const auto& e : result.errors) dnd::log::warning("Reorganize undo: " + e);
                                       st.lastResult = summarize(result, true);
                                       Toast(st.lastResult,
                                             result.errors.empty() ? ToastKind::Success : ToastKind::Warning);
                                       vaultStore().refreshSoon();
                                       st.dirty = true;
                                   });
            }
        }
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_FOLDER_OPEN, "##backup")) OpenExternal(dir);
        ui::Tooltip("Open the backup folder (originals of every moved or changed file, and log.json)");
        ImGui::PopID();
    }
    (void)s;
}

// Session groups found in session notes, each mapped to a campaign (editable).
void DrawSessionGroups(ReorgState& s, const dnd::VaultIndex& vault) {
    std::set<std::string> groups;
    for (const auto* n : vault.withTag("dnd/session"))
        if (const auto text = vault.text(n->path)) {
            const auto note = dnd::Note::parse(*text);
            const std::string g = note.get("session-group", note.get("group", ""));
            if (!g.empty()) groups.insert(g);
        }
    for (const auto& [g, folder] : s.sessionGroups) groups.insert(g);
    if (groups.empty()) return;
    ImGui::Spacing();
    ui::SectionLabel("Session groups");
    for (const auto& g : groups) {
        ImGui::PushID(g.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s", g.c_str());
        ImGui::SameLine(ImGui::GetFontSize() * 3);
        const auto it = s.sessionGroups.find(g);
        const std::string current =
            it == s.sessionGroups.end() ? "Which campaign?" : it->second.substr(it->second.rfind('/') + 1);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##campaign", current.c_str())) {
            for (const auto& folder : campaigns().campaignFolders)
                if (ui::Selectable(folder.c_str(), it != s.sessionGroups.end() && it->second == folder)) {
                    s.sessionGroups[g] = folder;
                    s.dirty = true;
                }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
}

} // namespace

void OpenReorganizeWindow(const std::vector<std::string>& tick) {
    ReorgState& s = state();
    s.open = true;
    for (const auto& f : tick) s.folders.insert(f);
    s.dirty = true;
    s.groupsLoaded = false;
}

void DrawReorganizeWindow(ToolContext&) {
    ReorgState& s = state();
    if (!s.open) return;
    VaultStore& store = vaultStore();
    if (!store.ready()) {
        if (settings().vaultPath.empty()) s.open = false; // no vault: nothing to reorganize
        return;                                           // still indexing
    }
    if (!s.groupsLoaded) {
        campaigns().ensureOpened();
        s.sessionGroups = loadSessionGroups();
        s.groupsLoaded = true;
    }
    const dnd::VaultIndex& vault = store.index();
    if (s.dirty || s.planFor != vault.generation()) replan(s);

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 most(vp->WorkSize.x * 0.96f, vp->WorkSize.y * 0.94f);
    ImGui::SetNextWindowSize(
        ImVec2(std::min(ImGui::GetFontSize() * 78, most.x), std::min(ImGui::GetFontSize() * 46, most.y)),
        ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(ImGui::GetFontSize() * 30, most.x), 0), most);
    ImGui::SetNextWindowPos(vp->GetWorkCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    if (ImGui::Begin(ICON_FA_FOLDER_TREE "  Reorganize vault###reorganize", &s.open)) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(palette().textMuted,
                           "Notes go to the folder of their type, and session notes into <campaign>/Sessions. "
                           "Nothing moves until you apply the plan.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ImGui::BeginTable("##reorg", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("folders", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 16);
            ImGui::TableSetupColumn("plan", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableNextColumn();
            DrawFolderPicker(s, vault);
            DrawSessionGroups(s, vault);
            DrawNewNoteFolders();
            DrawHistory(s);
            ImGui::TableNextColumn();
            if (ImGui::BeginTabBar("##steps")) {
                if (ImGui::BeginTabItem("1. Folders by type")) {
                    DrawTypeFolders(s, vault);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("2. What moves", nullptr,
                                        std::exchange(s.showPlan, false) ? ImGuiTabItemFlags_SetSelected : 0)) {
                    DrawPlan(s, vault);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::EndTable();
        }
    }
    ImGui::End();
}

} // namespace MyApp

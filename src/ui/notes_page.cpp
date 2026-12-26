// Notes page: browse, search and read the Obsidian vault (and create notes for missing links).

#include "core/campaign.h"
#include "core/clock.h"
#include "core/handout.h"
#include "core/markdown_table.h"
#include "core/note.h"
#include "core/note_picker.h"
#include "core/settlements.h"
#include "core/statblock.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/markdown_view.h"
#include "ui/note_move.h"
#include "ui/note_picker.h"
#include "ui/shortcuts.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"
#include "ui/world_settings.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct NotesPageState {
    std::vector<std::string> history; // visited note paths
    int historyIndex = -1;
    std::string query;
    std::string tagFilter;
    // "Create note" dialog
    bool openCreate = false;
    std::string createName, createFolder, createTemplate, createIn;
    bool folderChosen = false, templateChosen = false; // picked by hand: the other no longer follows it (#451)
    // Editing
    bool editing = false;
    std::string editPath;
    std::string editBuffer;   // text being edited
    std::string editOriginal; // text when editing started (to detect unsaved changes)
    dnd::FileStamp editStamp; // file stamp when editing started (to detect outside changes)
    // Text just saved, shown until the background index catches up.
    std::string movedTo; // the open note's new path, until the vault is read again
    std::string savedPath, savedText;
    dnd::FileStamp savedStamp;
    // Table of contents (#362): where the note's headings were drawn last frame, the note's scroll, a jump.
    std::vector<float> headingY;
    float bodyScroll = 0;
    float scrollTo = -1;
    std::string tocPath; // the note the positions belong to
    // Open at a heading (#445): scrolls there once the note has been drawn and its headings measured.
    std::string jumpPath, jumpHeading;
};

// A heading compared by its letters and digits only, so "Session 21 *" finds "Session 21" (#445).
std::string headingKey(const std::string& text) {
    std::string key;
    for (unsigned char c : text)
        if (std::isalnum(c) || c >= 0x80) key += static_cast<char>(std::tolower(c));
    return key;
}

NotesPageState& state() {
    static NotesPageState s;
    return s;
}

std::string currentPath() {
    const NotesPageState& s = state();
    return s.historyIndex >= 0 && s.historyIndex < static_cast<int>(s.history.size())
               ? s.history[static_cast<std::size_t>(s.historyIndex)]
               : "";
}

void goToPath(const std::string& path) {
    NotesPageState& s = state();
    if (path == currentPath()) return;
    s.editing = false;
    s.history.resize(static_cast<std::size_t>(s.historyIndex) + 1);
    s.history.push_back(path);
    s.historyIndex = static_cast<int>(s.history.size()) - 1;
}

bool hasUnsavedEdits() {
    const NotesPageState& s = state();
    return s.editing && s.editBuffer != s.editOriginal;
}

// Runs `action` now, or after the user agrees to discard unsaved edits.
void leaveEditor(const std::function<void()>& action) {
    if (!hasUnsavedEdits()) {
        state().editing = false;
        action();
        return;
    }
    ui::RequestConfirm("Discard your changes?", "The note you're editing has unsaved changes.", "Discard", [action] {
        state().editing = false;
        action();
    });
}

void openPath(const std::string& path) {
    if (path == currentPath()) return;
    leaveEditor([path] { goToPath(path); });
}

std::string urlEncode(const std::string& text) {
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/')
            out += static_cast<char>(c);
        else {
            char buffer[4];
            std::snprintf(buffer, sizeof(buffer), "%%%02X", c);
            out += buffer;
        }
    }
    return out;
}

std::vector<const dnd::VaultNote*> templates(const dnd::VaultIndex& vault) {
    std::vector<const dnd::VaultNote*> list;
    for (const auto& n : vault.notes())
        if (n.folder == "Templates" || n.folder.rfind("Templates/", 0) == 0) list.push_back(&n);
    return list;
}

// ---- Left pane -----------------------------------------------------------------------------

void DrawNoteRow(const dnd::VaultNote& note, const char* icon = ICON_FA_FILE_LINES) {
    const bool selected = note.path == currentPath();
    ImGui::PushID(note.path.c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, palette().textMuted);
    ImGui::TextUnformatted(icon);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ui::FitSelectable(note.title, selected)) openPath(note.path);
    ImGui::PopID();
}

void DrawFolder(const dnd::VaultIndex& vault, const std::string& folder,
                const std::map<std::string, std::vector<std::string>>& children, const std::string& label,
                bool defaultOpen) {
    ImGui::SetNextItemOpen(defaultOpen, ImGuiCond_Once);
    // The name is drawn after the arrow so a long one ends in "..." (full name on hover).
    const bool open = ImGui::TreeNodeEx(folder.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth, "%s", "");
    ImGui::SameLine(0, 0);
    ui::FitText(std::string(ICON_FA_FOLDER "  ") + label);
    if (!open) return;
    if (const auto it = children.find(folder); it != children.end())
        for (const auto& child : it->second) {
            const auto slash = child.find_last_of('/');
            DrawFolder(vault, child, children, slash == std::string::npos ? child : child.substr(slash + 1), false);
        }
    for (const auto& note : vault.notes())
        if (note.folder == folder) DrawNoteRow(note);
    ImGui::TreePop();
}

void DrawNavigator(const dnd::VaultIndex& vault) {
    NotesPageState& s = state();
    const Palette& p = palette();
    ui::SearchBox("##notes_search", s.query, "Search notes");
    DrawAllWorldsSwitch(false);

    if (!dnd::trim(s.query).empty()) {
        // Searched again only when the query or the vault changes, not every frame (#463).
        static std::string lastQuery;
        static int lastGeneration = -1;
        static const void* lastNotes = nullptr;
        static std::vector<dnd::VaultIndex::SearchHit> hits;
        if (s.query != lastQuery || WorldViewGeneration() != lastGeneration || vault.notes().data() != lastNotes) {
            hits = vault.search(s.query, CurrentWorldScope().several() ? 300 : 60);
            hits.erase(std::remove_if(hits.begin(), hits.end(),
                                      [](const dnd::VaultIndex::SearchHit& h) { return !InShownWorld(h.note->path); }),
                       hits.end());
            if (hits.size() > 60) hits.resize(60);
            lastQuery = s.query;
            lastGeneration = WorldViewGeneration();
            lastNotes = vault.notes().data();
        }
        ImGui::TextColored(p.textMuted, "%zu results", hits.size());
        ImGui::BeginChild("##results");
        for (const auto& hit : hits) {
            ImGui::PushID(hit.note->path.c_str());
            if (ui::Selectable(hit.note->title.c_str(), hit.note->path == currentPath())) openPath(hit.note->path);
            ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(hit.snippet.empty() ? hit.note->folder.c_str() : hit.snippet.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
            ImGui::Spacing();
            ImGui::PopID();
        }
        ImGui::EndChild();
        return;
    }

    // Tag filter chips: the most common note types.
    static std::vector<std::pair<std::string, int>> topTags;
    static int builtFor = -1;
    if (builtFor != WorldViewGeneration()) {
        std::map<std::string, int> counts;
        for (const auto& n : vault.notes())
            if (InShownWorld(n.path))
                for (const auto& t : n.tags) ++counts[t];
        topTags.assign(counts.begin(), counts.end());
        std::sort(topTags.begin(), topTags.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        if (topTags.size() > 10) topTags.resize(10);
        builtFor = WorldViewGeneration();
    }
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (std::size_t i = 0; i < topTags.size(); ++i) {
        const std::string label = "#" + topTags[i].first;
        if (i > 0) {
            ImGui::SameLine();
            if (ImGui::GetCursorScreenPos().x + ImGui::CalcTextSize(label.c_str()).x + ImGui::GetFontSize() * 1.4f >
                right)
                ImGui::NewLine();
        }
        if (ui::Chip(label.c_str(), s.tagFilter == topTags[i].first ? p.accent : p.textMuted))
            s.tagFilter = s.tagFilter == topTags[i].first ? "" : topTags[i].first;
    }
    ImGui::Spacing();

    ImGui::BeginChild("##tree");
    if (!s.tagFilter.empty()) {
        for (const auto* n : vault.withTag(s.tagFilter))
            if (InShownWorld(n->path)) DrawNoteRow(*n, ICON_FA_HASHTAG);
        ImGui::EndChild();
        return;
    }
    std::map<std::string, std::vector<std::string>> children;
    for (const auto& folder : vault.folders()) {
        const auto slash = folder.find_last_of('/');
        children[slash == std::string::npos ? "" : folder.substr(0, slash)].push_back(folder);
    }
    // Campaign and its world first.
    const CampaignStore& camp = campaigns();
    if (camp.active()) {
        const std::string folder = camp.campaign->folder();
        ImGui::PushID("pinned");
        DrawFolder(vault, folder, children, ICON_FA_BOOK_ATLAS "  " + camp.campaign->name(), true);
        const std::string world = folder.substr(0, folder.find('/'));
        if (world != folder) DrawFolder(vault, world, children, ICON_FA_EARTH_AMERICAS "  " + world, false);
        ImGui::PopID();
        ImGui::Separator();
    }
    ImGui::PushID("all");
    if (const auto it = children.find(""); it != children.end())
        for (const auto& top : it->second)
            if (InShownWorld(top)) DrawFolder(vault, top, children, top, false);
    for (const auto& note : vault.notes())
        if (note.folder.empty()) DrawNoteRow(note);
    ImGui::PopID();
    ImGui::EndChild();
}

// ---- Note view -----------------------------------------------------------------------------

void DrawProperties(const dnd::Note& note) {
    const Palette& p = palette();
    const auto tags = note.tags();
    for (std::size_t i = 0; i < tags.size(); ++i) {
        if (i) ImGui::SameLine();
        ui::Chip(("#" + tags[i]).c_str(), p.accent);
    }
    std::vector<const dnd::NoteProperty*> others;
    for (const auto& prop : note.properties())
        if (!prop.key.empty() && prop.key != "tags" && prop.kind != dnd::NoteProperty::Kind::Raw)
            others.push_back(&prop);
    if (others.empty()) return;
    if (ImGui::BeginTable("##props", 2, ImGuiTableFlags_SizingFixedFit)) {
        for (const auto* prop : others) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored(p.textMuted, "%s", prop->key.c_str());
            ImGui::TableNextColumn();
            std::string value = prop->value;
            if (prop->kind == dnd::NoteProperty::Kind::List) {
                value.clear();
                for (const auto& item : prop->items) value += (value.empty() ? "" : ", ") + item;
            }
            ImGui::TextUnformatted(value.c_str());
        }
        ImGui::EndTable();
    }
}

void DrawCreateDialog(VaultStore& store) {
    NotesPageState& s = state();
    const dnd::VaultIndex& vault = store.index();
    if (s.openCreate) {
        ImGui::OpenPopup("Create note");
        s.openCreate = false;
        s.folderChosen = s.templateChosen = false;
        s.createIn.clear();
        if (s.createTemplate.empty()) s.createTemplate = dnd::templateForFolder(vault, s.createFolder);
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Create note", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    const float w = ImGui::GetFontSize() * 18;
    ImGui::SetNextItemWidth(w);
    ImGui::InputText("Name", &s.createName);
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("Folder", s.createFolder.empty() ? "(vault root)" : s.createFolder.c_str(),
                          ImGuiComboFlags_HeightLarge)) {
        // A folder brings the template its notes use, until a template is picked by hand (#451).
        const auto pickFolder = [&s, &vault](const std::string& f) {
            s.createFolder = f;
            s.folderChosen = true;
            if (!s.templateChosen) s.createTemplate = dnd::templateForFolder(vault, f);
        };
        if (ui::Selectable("(vault root)", s.createFolder.empty())) pickFolder("");
        for (const auto& f : vault.folders())
            if (ui::Selectable(f.c_str(), f == s.createFolder)) pickFolder(f);
        ImGui::EndCombo();
    }
    ImGui::SetNextItemWidth(w);
    const std::string tplLabel =
        s.createTemplate.empty() ? "Blank note" : std::filesystem::u8path(s.createTemplate).stem().u8string();
    if (ImGui::BeginCombo("Template", tplLabel.c_str())) {
        // A template brings the folder where its kind of note lives, until a folder is picked by hand.
        const auto pickTemplate = [&s, &vault](const std::string& t) {
            s.createTemplate = t;
            s.templateChosen = true;
            if (!s.folderChosen && !t.empty())
                if (const std::string f = dnd::folderForTemplate(vault, t, CurrentWorldScope()); !f.empty())
                    s.createFolder = f;
        };
        if (ui::Selectable("Blank note", s.createTemplate.empty())) pickTemplate("");
        for (const auto* t : templates(vault))
            if (ui::Selectable(t->title.c_str(), t->path == s.createTemplate)) pickTemplate(t->path);
        ImGui::EndCombo();
    }
    const std::string name = dnd::safeNoteName(s.createName);
    const auto* t = vault.find(s.createTemplate);
    const std::string type = t ? dnd::FolderLayout::typeOf(*t) : "";
    const auto around = dnd::typesAround(type);
    const auto in = [&]() -> const dnd::VaultNote* {
        return around.empty() || s.createIn.empty() ? nullptr : vault.resolve(s.createIn);
    };
    if (!around.empty()) { // a building's town, a town's nation
        NotePickerOptions of;
        of.types = around;
        of.none = "Not known";
        of.make = false;
        of.width = w;
        NotePicker("##in", s.createIn, in(), of);
        ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::TextUnformatted("In");
    }
    if (t && s.templateChosen && !s.folderChosen) // by the world's layout
        if (const auto place = CurrentFolderLayout().placeForNew(type, name, in())) s.createFolder = place->folder;
    const std::string rel = (s.createFolder.empty() ? "" : s.createFolder + "/") + name + ".md";
    const bool exists = vault.find(rel) != nullptr;
    if (exists) ImGui::TextColored(palette().warning, "A note with that name already exists there.");
    if (ui::DialogButtons("Create", !(dnd::trim(s.createName).empty() || exists))) {
        std::string text = "# " + name + "\n";
        if (!s.createTemplate.empty())
            if (const auto tpl = vault.text(s.createTemplate))
                text = dnd::putNoteIn(vault, CurrentFolderLayout(), type,
                                      dnd::applyTemplate(*tpl, name, dnd::todayDate()), in());
        if (CreateVaultNote(rel, text)) openPath(rel);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void SaveEdit(VaultStore& store, const std::string& path, bool overwrite) {
    NotesPageState& s = state();
    const std::string full = store.index().absolutePath(path);
    std::string error;
    dnd::SaveResult result = dnd::SaveResult::Saved;
    if (overwrite) {
        if (!dnd::writeFileAtomic(full, s.editBuffer, &error)) result = dnd::SaveResult::Error;
    } else {
        result = dnd::saveIfUnchanged(full, s.editBuffer, s.editStamp, nullptr, &error);
    }
    if (result == dnd::SaveResult::Conflict) {
        ui::RequestConfirm("This note changed in Obsidian",
                           "It was edited outside DnD Toolbox while you were editing. "
                           "Overwrite it with your version?",
                           "Overwrite", [&store, path] { SaveEdit(store, path, true); });
        return;
    }
    if (result == dnd::SaveResult::Error) {
        Toast("Couldn't save: " + error, ToastKind::Error);
        return;
    }
    s.savedPath = path;
    s.savedText = s.editBuffer;
    s.savedStamp = store.index().find(path) ? store.index().find(path)->stamp : dnd::FileStamp{};
    s.editing = false;
    store.refreshSoon();
    Toast("Saved " + std::filesystem::u8path(path).stem().u8string(), ToastKind::Success);
}

void DrawEditor(VaultStore& store, const std::string& path) {
    NotesPageState& s = state();
    const Palette& p = palette();
    const dnd::VaultNote* note = store.index().find(path);
    // Someone changed the file while we were editing (the index re-read it).
    if (note && RecentFileStamp(store.index().absolutePath(path)) != s.editStamp) {
        ui::WrapText(p.warning,
                     ICON_FA_TRIANGLE_EXCLAMATION "  This note was changed in Obsidian while you were editing.");
        ImGui::SameLine();
        if (ImGui::SmallButton("Load their version")) {
            s.editBuffer = s.editOriginal = store.index().text(path).value_or(s.editBuffer);
            s.editStamp = dnd::fileStamp(store.index().absolutePath(path));
        }
        ui::Tooltip("Discards your unsaved edits");
    }
    const bool dirty = s.editBuffer != s.editOriginal;
    if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK "  Save") || (ShortcutPressed("notes.save") && dirty))
        SaveEdit(store, path, false);
    ImGui::SameLine();
    if (ui::Button("Cancel")) leaveEditor([] {});
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, dirty ? "Unsaved changes - Ctrl+S to save" : "Markdown source");
    ImGui::InputTextMultiline("##source", &s.editBuffer, ImVec2(-FLT_MIN, -FLT_MIN), ImGuiInputTextFlags_AllowTabInput);
}

// Preview of the note as players would see it, with Show to players and Copy as text.
void DrawHandoutPopup(const std::string& path, const std::string& title, const std::string& text) {
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34, ImGui::GetFontSize() * 26), ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("Player handout")) return;
    const std::string safe = dnd::playerSafeText(text, title);
    ImGui::TextColored(palette().textMuted, dnd::hasDmComments(text)
                                                ? "%%%% DM comments %%%% are removed. Links become plain text."
                                                : "No %%%% DM comments %%%% in this note. Links become plain text.");
    if (ui::PrimaryButton(ICON_FA_TV "  Show to players")) {
        ShowTextHandout(title, safe);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ui::Button(ICON_FA_COPY "  Copy as text")) {
        ImGui::SetClipboardText((title + "\n\n" + safe).c_str());
        Toast("Copied the player handout", ToastKind::Success);
    }
    DrawNoteRevealControls(path, title, safe);
    ImGui::Separator();
    ImGui::BeginChild("##handout_preview");
    MarkdownContext md;
    RenderMarkdown(safe.empty() ? "*Nothing left to show.*" : safe, md);
    ImGui::EndChild();
    ImGui::EndPopup();
}

// The maps a note is on: a click shows it there.
void DrawOnMaps(ToolContext& ctx, const std::string& path) {
    const std::vector<NoteOnMap> maps = NoteOnMaps(path); // a copy: a click can change it
    if (maps.empty()) return;
    ImGui::Spacing();
    ImGui::Separator();
    ui::SectionLabel(("On maps (" + std::to_string(maps.size()) + ")").c_str());
    for (std::size_t i = 0; i < maps.size(); ++i) {
        const NoteOnMap& at = maps[i];
        std::string label = at.map, more;
        const char* tip = "Show it on the map";
        if (at.picture.empty()) {
            more = "not published there yet";
            tip = "Open it in the map maker";
        } else if (at.pin < 0) {
            more = "its city map";
            tip = "Open the map";
        } else {
            if (at.number > 0) more = "number " + std::to_string(at.number);
            if (!at.place.empty() && at.place != std::filesystem::u8path(path).stem().u8string())
                more += (more.empty() ? "as " : ", as ") + at.place;
            if (at.hidden) more += more.empty() ? "hidden from players" : ", hidden from players";
        }
        if (!more.empty()) label += "  -  " + more;
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(palette().textMuted, "%s", at.hidden ? ICON_FA_EYE_SLASH : ICON_FA_MAP_LOCATION_DOT);
        ImGui::SameLine();
        if (ui::FitSelectable(label)) ShowOnMap(ctx, at);
        ui::Tooltip(tip);
        ImGui::PopID();
    }
}

void DrawNoteView(ToolContext& ctx, VaultStore& store) {
    NotesPageState& s = state();
    const dnd::VaultIndex& vault = store.index();
    const Palette& p = palette();
    const std::string path = currentPath();
    const dnd::VaultNote* note = vault.find(path);
    if (!note) {
        if (!path.empty() && path == s.movedTo) {
            ui::EmptyState(ICON_FA_HOURGLASS_HALF, "Reading the vault...");
            return;
        }
        ui::EmptyState(ICON_FA_BOOK_OPEN, path.empty() ? "Pick a note on the left, or search the vault."
                                                       : "That note was moved or deleted.");
        return;
    }
    s.movedTo.clear();
    std::string text = vault.text(path).value_or("");
    // Just saved: show our text until the background index has re-read the file.
    if (s.savedPath == path && note->stamp != s.savedStamp) text = s.savedText;
    const dnd::Note parsed = dnd::Note::parse(text);

    // Header: navigation, title, actions.
    ImGui::BeginDisabled(s.historyIndex <= 0);
    if (ui::IconButton(ICON_FA_ARROW_LEFT, "Back")) leaveEditor([] { --state().historyIndex; });
    ImGui::EndDisabled();
    ImGui::SameLine(0, 2);
    ImGui::BeginDisabled(s.historyIndex + 1 >= static_cast<int>(s.history.size()));
    if (ui::IconButton(ICON_FA_ARROW_RIGHT, "Forward")) leaveEditor([] { ++state().historyIndex; });
    ImGui::EndDisabled();
    ImGui::SameLine();
    { // the title, cut with "..." before the buttons (as wide as they measured, #312)
        const float tools = ui::RightAlignedWidth("note_tools");
        ScopedFont font(fonts().heading, 1.5f);
        ui::FitText(note->title, ImGui::GetContentRegionAvail().x -
                                     (tools > 0 ? tools : ImGui::GetFrameHeight() * 6 + 10.0f) -
                                     ImGui::GetStyle().ItemSpacing.x);
    }
    ImGui::SameLine();
    ui::BeginRightAligned("note_tools");
    if (ui::IconButton(ICON_FA_USERS, "Player handout: this note without the %% DM comments %%"))
        ImGui::OpenPopup("Player handout");
    DrawHandoutPopup(note->path, note->title, text);
    ImGui::SameLine(0, 2);
    {
        const bool pinned = SessionPinned("note", note->path);
        if (ui::IconButton(ICON_FA_THUMBTACK, pinned ? "Unpin from the Session page" : "Pin to the Session page",
                           pinned))
            ToggleSessionPin("note", note->path);
    }
    ImGui::SameLine(0, 2);
    if (ui::IconButton(ICON_FA_PEN, s.editing ? "Back to reading view" : "Edit this note", s.editing)) {
        if (s.editing)
            leaveEditor([] {});
        else {
            s.editing = true;
            s.editPath = path;
            s.editBuffer = s.editOriginal = text;
            s.editStamp = dnd::fileStamp(vault.absolutePath(path));
        }
    }
    ImGui::SameLine(0, 2);
    if (ui::IconButton(ICON_FA_FILE_EXPORT, "Rename or move this note")) leaveEditor([path] { OpenNoteMove(path); });
    ImGui::SameLine(0, 2);
    if (ui::IconButton(ICON_FA_LINK, "Copy [[link]]")) {
        ImGui::SetClipboardText(("[[" + note->title + "]]").c_str());
        Toast("Copied [[" + note->title + "]]", ToastKind::Success);
    }
    ImGui::SameLine(0, 2);
    if (ui::IconButton(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE, "Open in Obsidian")) {
        const std::string vaultName = std::filesystem::u8path(vault.root()).filename().u8string();
        std::string file = note->path.substr(0, note->path.size() - 3);
        if (!OpenExternal("obsidian://open?vault=" + urlEncode(vaultName) + "&file=" + urlEncode(file)))
            Toast("Couldn't start Obsidian", ToastKind::Error);
    }
    ui::EndRightAligned();
    ui::FitTextColored(p.textMuted, note->path);
    DrawProperties(parsed);
    ImGui::Separator();

    if (s.editing && s.editPath == path) {
        DrawEditor(store, path);
        return;
    }

    // "On this page" beside the note when it has 2+ headings and there's room (#362).
    const auto headings = dnd::markdownHeadings(parsed.body);
    const float em = ImGui::GetFontSize();
    const float tocWidth = std::clamp(ImGui::GetContentRegionAvail().x * 0.24f, em * 10, em * 15);
    const bool toc = headings.size() >= 2 && ImGui::GetContentRegionAvail().x > em * 38;
    if (s.tocPath != path) {
        s.tocPath = path;
        s.headingY.clear();
        s.scrollTo = -1;
    }
    ImGui::BeginChild("##note_body", ImVec2(toc ? ImGui::GetContentRegionAvail().x - tocWidth - em * 0.75f : 0, 0));
    if (s.jumpPath == path && !s.headingY.empty()) {
        const std::string want = headingKey(s.jumpHeading);
        for (std::size_t i = 0; i < headings.size() && i < s.headingY.size(); ++i)
            if (headingKey(headings[i].text) == want) {
                s.scrollTo = std::max(0.0f, s.headingY[i]);
                break;
            }
        s.jumpPath.clear();
    }
    if (s.scrollTo >= 0) {
        ImGui::SetScrollY(s.scrollTo);
        s.scrollTo = -1;
    }
    std::vector<float> headingY;
    MarkdownContext md;
    md.headingY = &headingY;
    md.vault = &vault;
    md.notePath = note->path;
    md.rng = &ctx.rng;
    md.openNote = [](const std::string& target) { openPath(target); };
    md.createNote = [&s, folder = note->folder](const std::string& target) {
        s.createName = target;
        s.createFolder = folder;
        s.createTemplate.clear();
        s.openCreate = true;
    };
    md.customBlock = [](const std::string& language, const std::string& code) {
        return language == "statblock" && DrawStatblockCard(code);
    };
    md.openTag = [&s](const std::string& tag) {
        s.query.clear();
        s.tagFilter = tag;
    };
    RenderMarkdown(parsed.body, md);

    DrawOnMaps(ctx, note->path);

    // The people of a settlement (#452) or another place: the NPCs whose location links it.
    if (std::any_of(note->tags.begin(), note->tags.end(), [](const std::string& t) {
            return dnd::equalsIgnoreCase(t, "settlement") || dnd::equalsIgnoreCase(t, "building") ||
                   dnd::equalsIgnoreCase(t, "district") || dnd::equalsIgnoreCase(t, "landmark");
        })) {
        static std::string peopleFor;
        static int peopleGen = -1;
        static std::vector<const dnd::VaultNote*> people;
        if (peopleFor != note->path || peopleGen != vault.generation()) {
            people = dnd::settlementPeople(vault, note->path);
            peopleFor = note->path;
            peopleGen = vault.generation();
        }
        if (!people.empty()) {
            ImGui::Spacing();
            ImGui::Separator();
            ui::SectionLabel(("People here (" + std::to_string(people.size()) + ")").c_str());
            for (const auto* n : people) DrawNoteRow(*n, ICON_FA_USER);
        }
    }

    const auto back = vault.backlinks(note->path);
    if (!back.empty()) {
        ImGui::Spacing();
        ImGui::Separator();
        ui::SectionLabel(("Linked from (" + std::to_string(back.size()) + ")").c_str());
        for (const auto* b : back) DrawNoteRow(*b, ICON_FA_LINK);
    }
    s.headingY = std::move(headingY);
    s.bodyScroll = ImGui::GetScrollY();
    ImGui::EndChild();
    if (!toc) return;
    ImGui::SameLine(0, em * 0.75f);
    ImGui::BeginChild("##toc", ImVec2(tocWidth, 0));
    ui::SectionLabel("On this page");
    int top = 6;
    for (const auto& h : headings) top = std::min(top, h.level);
    // The current heading: the last one at or above the top of the view.
    int current = 0;
    for (std::size_t i = 0; i < headings.size() && i < s.headingY.size(); ++i)
        if (s.headingY[i] <= s.bodyScroll + em * 2) current = static_cast<int>(i);
    for (std::size_t i = 0; i < headings.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const float indent = (headings[i].level - top) * em * 0.8f;
        if (indent > 0) ImGui::Indent(indent);
        if (ui::FitSelectable(headings[i].text, static_cast<int>(i) == current) && i < s.headingY.size())
            s.scrollTo = std::max(0.0f, s.headingY[i]);
        if (indent > 0) ImGui::Unindent(indent);
        ImGui::PopID();
    }
    ImGui::EndChild();
}

} // namespace

void SelectNoteForBrowser(const std::string& path, const std::string& heading) {
    NotesPageState& s = state();
    if (!heading.empty()) {
        if (path == currentPath()) s.headingY.clear(); // measure again before jumping
        s.jumpPath = path;
        s.jumpHeading = heading;
    }
    openPath(path);
}

void OpenNoteInBrowser(ToolContext& ctx, const std::string& path, const std::string& heading) {
    SelectNoteForBrowser(path, heading);
    ctx.navigate("notes");
}

void DrawNotesPage(ToolContext& ctx) {
    VaultStore& store = vaultStore();
    if (settings().vaultPath.empty()) {
        if (ui::EmptyState(ICON_FA_BOOK_ATLAS, "Connect your Obsidian vault to browse your notes here.",
                           "Connect vault"))
            ctx.navigate("campaign");
        return;
    }
    if (!store.ready()) {
        ui::EmptyState(ICON_FA_HOURGLASS_HALF, store.busy() ? "Indexing your vault..." : "Opening the vault...");
        return;
    }
    const float avail = ImGui::GetContentRegionAvail().x;
    const float navWidth = std::clamp(avail * 0.28f, ImGui::GetFontSize() * 14, ImGui::GetFontSize() * 22);
    ImGui::BeginChild("##nav", ImVec2(navWidth, 0), ImGuiChildFlags_ResizeX);
    DrawNavigator(store.index());
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##view", ImVec2(0, 0));
    DrawNoteView(ctx, store);
    ImGui::EndChild();
    DrawCreateDialog(store);
    DrawNoteMove();
}

std::string CurrentNotePath() { return currentPath(); }

void NoteFilesMoved(const std::map<std::string, std::string>& moved) {
    NotesPageState& s = state();
    for (std::string& path : s.history)
        if (const auto it = moved.find(path); it != moved.end()) path = it->second;
    s.movedTo = currentPath();
}

void ShowNotePath(const std::string& path) { openPath(path); }

} // namespace MyApp

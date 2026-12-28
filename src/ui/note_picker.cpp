#include "ui/note_picker.h"

#include "core/campaign.h" // safeNoteName
#include "core/clock.h"
#include "core/note_picker.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_settings.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cctype>

namespace MyApp {

namespace {

using Group = dnd::NotePick::Group;

struct PickerState { // only one is open at a time
    std::string query;
    std::vector<dnd::NotePick> picks;
    // "New note"
    std::string name, type, folder, in;
    bool folderChosen = false;
    std::string made; // the link to the note that was just made, until the vault is read again
};
PickerState& state() {
    static PickerState s;
    return s;
}

std::string shownName(const std::string& link) { return link.substr(link.rfind('/') + 1); }

const char* listName(const dnd::NotePick& first, const std::vector<std::string>& types) {
    switch (first.group) {
    case Group::Fits: {
        const auto* type = dnd::layoutType(types[static_cast<std::size_t>(first.type)]);
        return type ? type->plural : "Notes";
    }
    case Group::Placed: return "On the map already";
    case Group::Other: return types.empty() ? "Notes" : "Other notes";
    case Group::OtherWorld: return "Other worlds";
    }
    return "";
}

// The folder a new note goes to by the world's layout, and why.
dnd::FolderLayout::Place placeFor(const std::string& type, const std::string& name, const dnd::VaultNote* in) {
    if (type.empty()) return {CurrentWorldFolder(), ""};
    if (const auto place = CurrentFolderLayout().placeForNew(type, name, in)) return *place;
    return {LayoutFolder(type == "creature" ? "monster" : type), ""};
}

void startNew(const NotePickerOptions& o) {
    PickerState& s = state();
    const std::string typed = dnd::trim(s.query), name = dnd::trim(o.name);
    s.name = typed.empty() ? name : typed;
    std::replace(s.name.begin(), s.name.end(), '\n', ' '); // a label of several lines
    s.type = o.types.empty() ? "" : o.types.front();
    const dnd::VaultNote* in = o.in ? o.in() : nullptr;
    s.in = in ? vaultStore().index().linkName(*in) : "";
    s.folderChosen = false;
}

void label(const char* text) {
    ImGui::Spacing();
    ImGui::TextColored(palette().textMuted, "%s", text);
}

// True once the note is made: `link` is it.
bool drawNew(std::string& link, const NotePickerOptions& o) {
    PickerState& s = state();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("New note", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return false;
    const dnd::VaultIndex& vault = vaultStore().index();
    const Palette& p = palette();
    const float w = std::min(ImGui::GetFontSize() * 24, vp->WorkSize.x * 0.8f);
    ImGui::TextColored(p.textMuted, "Name");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(w);
    const bool enter = ImGui::InputText("##name", &s.name, ImGuiInputTextFlags_EnterReturnsTrue);
    label("Type");
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("##type", s.type.empty() ? "Blank note" : NoteTypeName(s.type).c_str(),
                          ImGuiComboFlags_HeightLarge)) {
        const auto row = [&s](const std::string& type) {
            if (ui::Selectable(type.empty() ? "Blank note" : NoteTypeName(type).c_str(), type == s.type)) {
                s.type = type;
                s.folderChosen = false;
            }
        };
        for (const auto& type : o.types) row(type);
        if (!o.types.empty()) ImGui::Separator();
        for (const auto& type : dnd::layoutTypes())
            if (std::string(type.id) != "map" && !std::count(o.types.begin(), o.types.end(), type.id)) row(type.id);
        row("");
        ImGui::EndCombo();
    }
    const auto around = dnd::typesAround(s.type);
    const dnd::VaultNote* in = s.in.empty() || around.empty() ? nullptr : vault.resolve(s.in);
    if (!around.empty()) {
        label("In");
        NotePickerOptions of;
        of.types = around;
        of.none = "Not known";
        of.make = false;
        of.width = w;
        if (NotePicker("##in", s.in, in, of)) s.folderChosen = false;
        in = s.in.empty() ? nullptr : vault.resolve(s.in);
    }
    const std::string name = dnd::safeNoteName(s.name);
    if (!s.folderChosen) s.folder = placeFor(s.type, name, in).folder;
    label("Folder");
    std::vector<std::string> folders;
    for (auto& f : vault.folders())
        if (InShownWorld(f)) folders.push_back(std::move(f));
    auto at = std::find(folders.begin(), folders.end(), s.folder);
    if (at == folders.end() && !s.folder.empty()) at = folders.insert(folders.begin(), s.folder); // it will be made
    int index = at == folders.end() ? -1 : static_cast<int>(at - folders.begin());
    if (ui::SearchCombo("##folder", folders, &index, "(the vault's top)", w)) {
        s.folder = index < 0 ? "" : folders[static_cast<std::size_t>(index)];
        s.folderChosen = true;
    }
    const std::string rel = (s.folder.empty() ? "" : s.folder + "/") + name + ".md";
    const bool named = !dnd::trim(s.name).empty();
    const bool exists = named && (vault.find(rel) || dnd::fileStamp(vault.absolutePath(rel)).exists);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    ImGui::Spacing();
    if (named) ImGui::TextColored(p.textMuted, "%s", ("Makes " + rel).c_str());
    if (exists)
        ImGui::TextColored(p.warning, "There's a note with that name in that folder already.");
    else if (named && dnd::newLinkName(vault, rel) != name)
        ImGui::TextColored(p.textMuted, "Another note has this name too: links to the new one say its folder.");
    ImGui::PopTextWrapPos();
    bool made = false;
    const bool ready = named && !exists;
    if (ui::DialogButtons(ICON_FA_PLUS "  Create", ready, enter && ready)) {
        const std::string text = dnd::newNoteText(vault, CurrentFolderLayout(), s.type, name, dnd::todayDate(), in);
        const std::string to = dnd::newLinkName(vault, rel);
        if (CreateVaultNote(rel, text)) {
            link = s.made = to;
            made = true;
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return made;
}

} // namespace

std::string NoteTypeName(const std::string& type) {
    if (type == "npc") return "NPC";
    std::string name = type;
    std::replace(name.begin(), name.end(), '-', ' ');
    if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    return name;
}

bool NotePicker(const char* id, std::string& link, const dnd::VaultNote* now, const NotePickerOptions& o) {
    if (!vaultStore().ready()) {
        ui::FitTextColored(palette().textMuted, "Open a vault to link a note");
        return false;
    }
    PickerState& s = state();
    const Palette& p = palette();
    const float width = o.width > 0 ? o.width : ImGui::GetContentRegionAvail().x;
    ImGui::PushID(id);
    bool changed = false, make = false;
    const std::string preview = link.empty() ? o.none : now ? now->title : shownName(link);
    const float line = ImGui::GetTextLineHeightWithSpacing(), room = ImGui::GetMainViewport()->WorkSize.x * 0.9f;
    const float wide = std::min(std::max(width, ImGui::GetFontSize() * 24), room);
    ImGui::SetNextWindowSizeConstraints(ImVec2(wide, 0), ImVec2(wide, FLT_MAX));
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo("##pick", preview.c_str(), ImGuiComboFlags_HeightLargest)) {
        if (ImGui::IsWindowAppearing()) {
            s.query.clear();
            s.picks = dnd::notePicks(vaultStore().index(), CurrentWorldScope(), o.types,
                                     o.placed ? *o.placed : std::set<std::string>{});
            ImGui::SetKeyboardFocusHere();
        }
        ui::SearchBox("##search", s.query, "Search the notes...");
        const bool submitted = (ImGui::IsItemActive() || ImGui::IsItemDeactivated()) &&
                               (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
        const std::string typed = dnd::trim(s.query);
        if (o.make && ui::Selectable(typed.empty() ? ICON_FA_PLUS "  New note..."
                                                   : (ICON_FA_PLUS "  New note \"" + typed + "\"...###new").c_str()))
            make = true;
        if (typed.empty() && ui::Selectable(o.none, link.empty())) {
            changed = !link.empty();
            link.clear();
        }
        ImGui::Separator();
        const auto pick = [&](const dnd::NotePick& n) {
            const dnd::VaultNote* note = vaultStore().index().find(n.path);
            if (!note) return; // gone since the list was made
            changed = !now || now->path != n.path;
            if (changed) link = vaultStore().index().linkName(*note);
        };
        struct Row {
            const dnd::NotePick* note;
            bool heading; // of the list this note is the first of
        };
        std::vector<Row> rows;
        for (const std::size_t i : dnd::searchPicks(s.picks, s.query)) {
            const dnd::NotePick& n = s.picks[i];
            if (rows.empty() || !rows.back().note->sameList(n)) rows.push_back({&n, true});
            rows.push_back({&n, false});
        }
        if (rows.empty()) {
            ui::WrapText(p.textMuted, "No note is called that.");
            if (o.missing && !typed.empty() && ui::Selectable(("Link to \"" + typed + "\" anyway###missing").c_str())) {
                changed = link != typed;
                link = typed;
            }
        }
        const float most = std::max(4.0f, std::min(14.0f, ImGui::GetMainViewport()->WorkSize.y * 0.45f / line));
        const float height = std::min(static_cast<float>(rows.size()), most) * line;
        if (!rows.empty() && ImGui::BeginChild("##notes", ImVec2(0, height))) {
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(rows.size()), line);
            while (clip.Step())
                for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                    const Row& row = rows[static_cast<std::size_t>(i)];
                    if (row.heading) {
                        ui::FitTextColored(p.textMuted, listName(*row.note, o.types));
                        continue;
                    }
                    const float indent = ImGui::GetFontSize() * 0.8f, all = ImGui::GetContentRegionAvail().x - indent;
                    const ImVec2 at(ImGui::GetCursorScreenPos().x + indent, ImGui::GetCursorScreenPos().y);
                    ImGui::PushID(row.note->path.c_str());
                    if (ui::Selectable("##note", now && now->path == row.note->path)) {
                        pick(*row.note);
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::PopID();
                    ImDrawList* draw = ImGui::GetWindowDrawList();
                    const bool placed = !row.note->where.empty();
                    const float title =
                        std::min(ImGui::CalcTextSize(row.note->title.c_str()).x + 1, placed ? all * 0.55f : all);
                    const float gap = ImGui::GetFontSize();
                    bool cut = ui::DrawFittedText(draw, at, at.x + title, ImGui::GetColorU32(ImGuiCol_Text),
                                                  row.note->title.c_str());
                    if (placed)
                        cut |= ui::DrawFittedText(draw, ImVec2(at.x + title + gap, at.y), at.x + all,
                                                  ImGui::GetColorU32(p.textMuted), row.note->where.c_str());
                    if (cut) ui::Tooltip(row.note->path.c_str());
                }
        }
        if (!rows.empty()) ImGui::EndChild();
        if (submitted) {
            if (rows.size() > 1)
                pick(*rows[1].note);
            else if (o.make)
                make = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndCombo();
    }
    if (make) {
        startNew(o);
        ImGui::OpenPopup("New note");
    }
    if (o.make && drawNew(link, o)) changed = true;
    if (now && link == s.made) s.made.clear();
    if (!link.empty() && !now && !changed && link != s.made)
        ui::WrapText(p.warning, o.missing ? "No note by that name yet: it's linked all the same."
                                          : "There's no note by that name any more.");
    ImGui::PopID();
    return changed;
}

} // namespace MyApp

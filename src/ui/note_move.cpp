#include "ui/note_move.h"

#include "core/log.h"
#include "core/note_move.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/application.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <map>
#include <string>
#include <vector>

namespace MyApp {

namespace {

constexpr const char* kTitle = "Rename or move";
using Moved = std::map<std::string, std::string>;

struct MoveState {
    bool ask = false;
    std::string path, name, folder, own;
    std::string around[2]; // the folder it's in, without and with its own (kept: they're read from the disk)
    bool withFolder = true;
    int links = 0; // notes that link to it
    dnd::NoteMovePlan plan;
    std::string planned; // what the plan is for
    // Whether Obsidian is open, looked up again every few seconds.
    std::future<bool> looking;
    bool known = false, open = false;
    double lookAt = 0;
};
MoveState& state() {
    static MoveState s;
    return s;
}

void lookForObsidian(MoveState& s) {
    if (s.looking.valid()) {
        if (s.looking.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        s.open = s.looking.get();
        s.known = true;
        s.lookAt = ImGui::GetTime() + 2;
    } else if (ImGui::GetTime() >= s.lookAt)
        s.looking = std::async(std::launch::async, [] { return dnd::isObsidianRunning(); });
}

void after(const dnd::ReorgResult& result) {
    for (const auto& e : result.errors) dnd::log::warning("Rename or move: " + e);
    if (campaigns().active()) campaigns().reload(); // handouts, and the characters' notes
    vaultStore().refreshSoon();
}

void undo(const std::string& log, const Moved& back) {
    if (dnd::isObsidianRunning()) {
        Toast("Close Obsidian first. Then undo it in Settings, Reorganize vault.", ToastKind::Warning);
        return;
    }
    MapMakerClose();
    const auto result = dnd::undoReorganization(vaultStore().root(), log);
    after(result);
    NoteFilesMoved(back);
    Toast(result.errors.empty() ? "It's back as it was" : result.errors.front(),
          result.errors.empty() ? ToastKind::Success : ToastKind::Warning);
}

void apply(MoveState& s) {
    if (dnd::isObsidianRunning()) { // opened just now
        s.known = s.open = true;
        return;
    }
    MapMakerClose(); // its file may change or move
    const auto result = dnd::moveNote(vaultStore().index(), s.plan, dnd::userFile("vault-backups"));
    after(result);
    if (result.moved == 0) {
        Toast("Nothing was moved: " + (result.errors.empty() ? "the files changed" : result.errors.front()),
              ToastKind::Error);
        return;
    }
    Moved there, back;
    for (const auto& m : s.plan.moves) there[m.from] = m.to, back[m.to] = m.from;
    NoteFilesMoved(there);
    std::string text = "It's " + s.plan.to + " now";
    if (result.linksRewritten == 1) text += ", and 1 link was updated";
    if (result.linksRewritten > 1) text += ", and " + std::to_string(result.linksRewritten) + " links were updated";
    if (!result.errors.empty()) text += ". " + result.errors.front();
    Toast(text, result.errors.empty() ? ToastKind::Success : ToastKind::Warning,
          [log = result.logDir, back] { undo(log, back); });
    ImGui::CloseCurrentPopup();
}

} // namespace

void OpenNoteMove(const std::string& path) {
    MoveState& s = state();
    const dnd::VaultIndex& vault = vaultStore().index();
    const dnd::VaultNote* note = vault.find(path);
    if (!note) return;
    s.ask = s.withFolder = true;
    s.path = path;
    s.name = note->title;
    s.own = dnd::ownFolderOf(vault, *note);
    for (const bool with : {false, true}) s.around[with] = dnd::folderAround(vault, *note, with);
    s.folder = s.around[1];
    s.links = static_cast<int>(vault.backlinks(path).size());
    s.planned.clear();
    s.known = false;
    s.lookAt = 0;
}

void DrawNoteMove() {
    MoveState& s = state();
    if (s.ask) {
        ImGui::OpenPopup(kTitle);
        s.ask = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    const dnd::VaultIndex& vault = vaultStore().index();
    const dnd::VaultNote* note = vault.find(s.path);
    if (!note) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    lookForObsidian(s);
    const Palette& p = palette();
    const float w = std::min(ImGui::GetFontSize() * 26, vp->WorkSize.x * 0.8f);
    ImGui::TextColored(p.textMuted, "Name");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(w);
    const bool enter = ImGui::InputText("##name", &s.name, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::Spacing();
    ImGui::TextColored(p.textMuted, "Folder");
    std::vector<std::string> folders;
    for (auto& f : vault.folders())
        if (InShownWorld(f) && !dnd::isProtectedFolder(f)) folders.push_back(std::move(f));
    auto at = std::find(folders.begin(), folders.end(), s.folder);
    if (at == folders.end() && !s.folder.empty()) at = folders.insert(folders.begin(), s.folder);
    int index = at == folders.end() ? -1 : static_cast<int>(at - folders.begin());
    if (ui::SearchCombo("##folder", folders, &index, "(the vault's top)", w))
        s.folder = index < 0 ? "" : folders[static_cast<std::size_t>(index)];
    if (!s.own.empty()) {
        ImGui::Spacing();
        const std::string old = s.around[s.withFolder];
        if (ImGui::Checkbox("With its own folder", &s.withFolder) && s.folder == old) s.folder = s.around[s.withFolder];
        ui::Tooltip(("Everything in " + s.own + " goes along").c_str());
    }
    const std::string wanted = s.name + '\n' + s.folder + (s.withFolder ? "\n1" : "\n0");
    if (wanted != s.planned) {
        s.planned = wanted;
        s.plan = dnd::planNoteMove(vault, *note, s.name, s.folder, s.withFolder);
    }
    ImGui::Spacing();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    const bool same = s.plan.to == s.path;
    if (!s.plan.problem.empty())
        ImGui::TextColored(same ? p.textMuted : p.warning, "%s", s.plan.problem.c_str());
    else {
        ImGui::TextColored(p.textMuted, "Becomes %s", s.plan.to.c_str());
        if (const std::size_t more = s.plan.moves.size() - 1; more > 0)
            ImGui::TextColored(p.textMuted, "%zu more %s in its folder go%s along.", more, more == 1 ? "file" : "files",
                               more == 1 ? "es" : "");
        if (s.links > 0)
            ImGui::TextColored(p.textMuted, "%d %s to it: the links stay right, on maps too.", s.links,
                               s.links == 1 ? "note links" : "notes link");
    }
    if (s.known && s.open)
        ImGui::TextColored(p.warning, "%s",
                           ICON_FA_TRIANGLE_EXCLAMATION
                           "  Close Obsidian first: it can lose or duplicate notes that move while it's open.");
    ImGui::PopTextWrapPos();
    const bool ready = s.known && !s.open && s.plan.problem.empty();
    ImGui::Spacing();
    const char* button = s.known && s.open ? "Waiting for Obsidian to close" : "Rename or move";
    if (note->title != s.name && s.around[s.withFolder] == s.folder && !s.open)
        button = "Rename";
    else if (note->title == s.name && !s.open)
        button = "Move";
    ImGui::BeginDisabled(!ready);
    if (ui::PrimaryButton(button) || (enter && ready)) apply(s);
    ImGui::EndDisabled();
    ui::FlowSameLine(ui::ButtonWidth("Cancel"));
    if (ui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace MyApp

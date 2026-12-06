#include "ui/ddb_import_dialog.h"

#include "core/campaign.h"
#include "core/character.h"
#include "core/ddb_import.h"
#include "core/log.h"
#include "core/player_sheet.h"
#include "core/process.h"
#include "core/storage.h"
#include "core/user_paths.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include "ui/file_picker.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace MyApp {

namespace {

struct Fetch {
    std::atomic<bool> done{false};
    std::mutex mutex;
    std::string error, text;
};

struct ImportState {
    bool open = false;
    std::string link;
    std::string error;
    std::shared_ptr<Fetch> fetch;
    FilePicker picker;
    std::optional<dnd::Character> pending; // waiting for "Replace?"
    int pendingManage = 0;                 // Manage character changes the replace would undo (#359)
    bool close = false;                    // imported: close the dialog
};

ImportState& self() {
    static ImportState s;
    return s;
}

struct ReimportState {
    std::string name;
    std::shared_ptr<Fetch> fetch;
};

ReimportState& reimportState() {
    static ReimportState s;
    return s;
}

void fetchCharacter(const std::shared_ptr<Fetch>& fetch, const std::string& id) {
    const std::string path = dnd::userFile("ddb/" + id + ".json");
    std::string error = dnd::downloadFile(dnd::ddbCharacterApiUrl(id), path);
    if (error.find("refused") != std::string::npos)
        error = "D&D Beyond didn't share it. Set the character to Public (in D&D Beyond: the character's "
                "Settings, Character Privacy) and try again.";
    std::string text = error.empty() ? dnd::readFile(path).value_or("") : "";
    std::error_code ec;
    std::filesystem::remove(std::filesystem::u8path(path), ec); // only kept until it's imported
    std::lock_guard<std::mutex> lock(fetch->mutex);
    fetch->error = error;
    fetch->text = std::move(text);
    fetch->done = true;
}

void save(dnd::Character c) {
    CampaignStore& store = campaigns();
    // Link the PC note of the same name, if there is one.
    if (c.pcNote.empty())
        for (const auto& ref : store.pcNotes)
            if (ref.title == c.name) c.pcNote = ref.title;
    dnd::FileStamp stamp;
    for (const auto& m : store.party)
        if (m.name == dnd::safeNoteName(c.name)) {
            // Replacing: a reimport, keeping what only the app has (the player's link, notes, portrait...).
            for (const auto& current : store.campaign->loadCharacters())
                if (current.file == m.file) {
                    if (!dnd::saveSnapshot(current, "Before reimport", ""))
                        dnd::log::warning("No snapshot of " + c.name);
                    c = dnd::reimportedFromDdb(current, c);
                }
            c.file = m.file;
            stamp = m.stamp;
            if (c.pcNote.empty()) c.pcNote = m.pcNote;
        }
    std::string error;
    const auto result = store.campaign->saveCharacter(c, stamp, true, &error);
    if (result != dnd::SaveResult::Saved) {
        Toast("Couldn't save " + c.name + ": " + error, ToastKind::Error);
        return;
    }
    dnd::log::info("Imported " + c.name + " from D&D Beyond");
    store.reload();
    Toast("Imported " + c.name + " (" + c.classLine() + ")" +
              (c.pcNote.empty() ? "" : "; its PC note now has a Sheet section"),
          ToastKind::Success);
    self().close = true;
    self().link.clear();
    if (c.pcNote.empty()) AskForPcNote(c.name);
}

// Asks before replacing a character of the same name.
void importText(const std::string& text) {
    ImportState& s = self();
    std::string error;
    auto c = dnd::characterFromDdb(text, &error);
    if (!c) {
        s.error = "That isn't a D&D Beyond character (" + error + ").";
        return;
    }
    s.error.clear();
    bool exists = false;
    for (const auto& m : campaigns().party) exists = exists || m.name == dnd::safeNoteName(c->name);
    if (!exists) {
        save(std::move(*c));
        return;
    }
    s.pendingManage = 0;
    CampaignStore& store = campaigns();
    for (const auto& m : store.party)
        if (m.name == dnd::safeNoteName(c->name))
            for (auto& current : store.campaign->loadCharacters())
                if (current.file == m.file) {
                    current.snapshots = dnd::listSnapshots(current);
                    s.pendingManage = dnd::manageChangesSinceImport(current);
                }
    s.pending = std::move(*c);
}

} // namespace

void StartDdbReimport(const std::string& name, const std::string& ddbId) {
    ReimportState& r = reimportState();
    if (r.fetch) return;
    r.name = name;
    r.fetch = std::make_shared<Fetch>();
    std::thread(fetchCharacter, r.fetch, ddbId).detach();
}

bool DdbReimportBusy() { return reimportState().fetch != nullptr; }

std::optional<DdbReimport> TakeDdbReimport() {
    ReimportState& r = reimportState();
    if (!r.fetch || !r.fetch->done) return std::nullopt;
    const auto fetch = std::move(r.fetch);
    std::lock_guard<std::mutex> lock(fetch->mutex);
    DdbReimport result{r.name, std::nullopt, fetch->error};
    if (result.error.empty()) {
        std::string error;
        result.fresh = dnd::characterFromDdb(fetch->text, &error);
        if (!result.fresh) result.error = "D&D Beyond's answer isn't a character (" + error + ").";
    }
    return result;
}

void OpenDdbImport() {
    self().open = true;
    self().error.clear();
    self().pending.reset();
}

void DrawDdbImportDialog() {
    ImportState& s = self();
    if (s.fetch && s.fetch->done) {
        const auto fetch = std::move(s.fetch);
        std::lock_guard<std::mutex> lock(fetch->mutex);
        if (!fetch->error.empty())
            s.error = fetch->error;
        else
            importText(fetch->text);
    }
    if (std::string file; s.picker.done(file)) {
        if (!file.empty()) {
            if (const auto text = dnd::readFile(file))
                importText(*text);
            else
                s.error = "Couldn't read " + file;
        }
    }

    if (s.open) {
        ImGui::OpenPopup("Import from D&D Beyond");
        s.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Import from D&D Beyond", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const Palette& p = palette();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
    ImGui::TextWrapped("Paste the character's link. D&D Beyond only shares characters set to Public (the "
                       "character's Settings, Character Privacy); you can set it back afterwards.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    const bool busy = s.fetch != nullptr;
    ImGui::SetNextItemWidth(-1);
    bool go = ImGui::InputTextWithHint("##ddb_link", "https://www.dndbeyond.com/characters/12345678", &s.link,
                                       ImGuiInputTextFlags_EnterReturnsTrue);
    const auto id = dnd::ddbCharacterId(s.link);
    ImGui::BeginDisabled(busy || !id);
    go = ui::PrimaryButton(ICON_FA_DOWNLOAD "  Import") || go;
    ImGui::EndDisabled();
    if (go && id && !busy) {
        s.error.clear();
        s.fetch = std::make_shared<Fetch>();
        std::thread(fetchCharacter, s.fetch, *id).detach();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(busy || s.picker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_FILE_IMPORT "  Choose a JSON file..."))
        s.picker.openFile("Choose a D&D Beyond character file", "", std::vector<std::string>{"JSON", "*.json"});
    ImGui::EndDisabled();
    ui::Tooltip("If you'd rather not make the character public: open "
                "character-service.dndbeyond.com/character/v5/character/<id> while logged in, save the page as a "
                ".json file and pick it here.");
    ImGui::SameLine();
    if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
    if (busy) ImGui::TextColored(p.textMuted, "Asking D&D Beyond...");
    if (s.pending) {
        ImGui::Spacing();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
        ImGui::TextColored(p.warning,
                           "%s is already in the party. Importing replaces the sheet (stats, items, spells, HP and "
                           "slots) with the D&D Beyond version; the player's link, portrait, notes, journal and DM "
                           "notes stay, and the current sheet is saved as a snapshot first.",
                           s.pending->name.c_str());
        if (s.pendingManage > 0)
            ImGui::TextColored(p.warning, "%s", dnd::manageChangesWarning(s.pendingManage).c_str());
        ImGui::PopTextWrapPos();
        if (ui::Button(("Replace " + s.pending->name).c_str())) {
            auto c = std::move(*s.pending);
            s.pending.reset();
            save(std::move(c));
        }
        ImGui::SameLine();
        if (ui::Button("Keep the current one")) s.pending.reset();
    }
    if (!s.error.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
        ImGui::TextColored(p.danger, "%s", s.error.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Spacing();
    ui::WrapText(p.textMuted, "Afterwards the app's sheet is the character; the sheet's reimport button brings it back "
                              "in line with D&D Beyond.");
    if (!campaigns().active() || s.close) ImGui::CloseCurrentPopup();
    s.close = false;
    ImGui::EndPopup();
}

} // namespace MyApp

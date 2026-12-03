#include "ui/ddb_import_dialog.h"

#include "core/campaign.h"
#include "core/character.h"
#include "core/ddb_import.h"
#include "core/log.h"
#include "core/process.h"
#include "core/storage.h"
#include "core/user_paths.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <portable-file-dialogs.h>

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
    std::unique_ptr<pfd::open_file> picker;
    std::optional<dnd::Character> pending; // waiting for "Replace?"
    bool close = false;                    // imported: close the dialog
};

ImportState& self() {
    static ImportState s;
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
            // Replacing: keep the link to the PC note chosen earlier.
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
    s.pending = std::move(*c);
}

} // namespace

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
    if (s.picker && s.picker->ready(0)) {
        const auto files = s.picker->result();
        s.picker.reset();
        if (!files.empty()) {
            if (const auto text = dnd::readFile(files[0]))
                importText(*text);
            else
                s.error = "Couldn't read " + files[0];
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
    ImGui::BeginDisabled(busy || s.picker != nullptr || !pfd::settings::available());
    if (ImGui::Button(ICON_FA_FILE_IMPORT "  Choose a JSON file..."))
        s.picker = std::make_unique<pfd::open_file>("Choose a D&D Beyond character file", "",
                                                    std::vector<std::string>{"JSON", "*.json"});
    ImGui::EndDisabled();
    ui::Tooltip("If you'd rather not make the character public: open "
                "character-service.dndbeyond.com/character/v5/character/<id> while logged in, save the page as a "
                ".json file and pick it here.");
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    if (busy) ImGui::TextColored(p.textMuted, "Asking D&D Beyond...");
    if (s.pending) {
        ImGui::Spacing();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
        ImGui::TextColored(p.warning,
                           "%s is already in the party. Importing replaces the whole character (stats, HP, slots, "
                           "items and notes) with the D&D Beyond version.",
                           s.pending->name.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button(("Replace " + s.pending->name).c_str())) {
            auto c = std::move(*s.pending);
            s.pending.reset();
            save(std::move(c));
        }
        ImGui::SameLine();
        if (ImGui::Button("Keep the current one")) s.pending.reset();
    }
    if (!s.error.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
        ImGui::TextColored(p.danger, "%s", s.error.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Spacing();
    ImGui::TextColored(p.textMuted, "The import is one-time: afterwards the app's sheet is the character.");
    if (!campaigns().active() || s.close) ImGui::CloseCurrentPopup();
    s.close = false;
    ImGui::EndPopup();
}

} // namespace MyApp

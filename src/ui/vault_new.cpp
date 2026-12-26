// "New vault" (#527), in three steps: where and from what, what comes along, and its first world. Also "Save vault as a
// template": the same choices, kept as a .dndvault file in the app's settings folder.

#include "core/campaign.h"
#include "core/new_campaign.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "core/vault_template.h"
#include "core/worlds.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/file_picker.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace MyApp {

namespace {
using dnd::VaultPart;
constexpr const char* kStepNames[] = {"Where and from what", "What comes along", "First world"};

// A template being read from a vault in the background, and which of it is ticked.
struct Choice {
    std::string vault; // read from here
    std::vector<std::string> worlds;
    std::string world;
    std::future<std::pair<std::optional<dnd::VaultTemplate>, std::string>> reading;
    std::optional<dnd::VaultTemplate> found;
    std::set<VaultPart> parts;
    std::string error;

    void set(dnd::VaultTemplate t, bool pluginSettings) {
        parts = t.parts();
        if (!pluginSettings) parts.erase(VaultPart::PluginSettings);
        found = std::move(t);
    }
    void read(const std::string& root, const std::string& fromWorld) {
        vault = root;
        world = fromWorld;
        found.reset();
        error.clear();
        reading = std::async(std::launch::async, [root, fromWorld] {
            std::string why;
            auto t = dnd::templateFromVault(root, fromWorld, &why);
            return std::make_pair(std::move(t), why);
        });
    }
    void openVault(const std::string& root, const std::string& preferred = "") {
        std::vector<std::string> campaignsFolders;
        dnd::findCampaignFolders(root, &campaignsFolders);
        worlds = dnd::worldsOf(campaignsFolders);
        const bool known = std::find(worlds.begin(), worlds.end(), preferred) != worlds.end();
        read(root, known ? preferred : worlds.empty() ? "" : worlds.front());
    }
    // True once, when it's read.
    bool poll(bool pluginSettings) {
        if (!reading.valid() || reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
        auto [t, why] = reading.get();
        error = why;
        if (t) set(std::move(*t), pluginSettings);
        return true;
    }
};

struct SavedTemplate {
    std::string name, path;
};
std::string templatesDir() { return dnd::userConfigDir() + "/vault-templates"; }
std::vector<SavedTemplate> savedTemplates() {
    std::vector<SavedTemplate> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(fs::u8path(templatesDir()), ec))
        if (e.path().extension() == dnd::kVaultTemplateExtension)
            out.push_back({e.path().stem().u8string(), e.path().u8string()});
    std::sort(out.begin(), out.end(), [](const SavedTemplate& a, const SavedTemplate& b) { return a.name < b.name; });
    return out;
}

enum class From { Starter, Vault, Saved };

struct NewVaultState {
    bool open = false;
    int step = 0;
    std::string folder;
    From from = From::Starter;
    std::string vault; // the one to copy
    std::vector<std::string> vaults;
    std::string saved; // the path of the template picked
    std::vector<SavedTemplate> templates;
    std::string loaded; // what `choice` holds: "" = nothing yet
    Choice choice;
    dnd::NewWorld world;
    std::string campaign, error;
    FilePicker folderPicker, vaultPicker, addPicker, exportPicker;
    std::string exporting;
    bool inSetup = false; // drawn as a step of the setup, not in its own dialog
};
NewVaultState& st() {
    static NewVaultState s;
    return s;
}

struct SaveState {
    bool open = false;
    std::string name, error;
    Choice choice;
};
SaveState& saveState() {
    static SaveState s;
    return s;
}

std::string fileName(const std::string& path) { return fs::u8path(path).filename().u8string(); }

bool browse(FilePicker& picker, const char* id) {
    ImGui::PushID(id);
    ImGui::BeginDisabled(picker.busy() || !FilePicker::available());
    const bool clicked = ui::Button(ICON_FA_FOLDER_OPEN "  Browse");
    ImGui::EndDisabled();
    ImGui::PopID();
    return clicked;
}

// ---- What comes along --------------------------------------------------------------------------

bool within(const std::string& path, const std::string& folder) { return path.rfind(folder + "/", 0) == 0; }

void drawFolders(std::vector<dnd::TemplateFolder>& folders, bool inWorld) {
    const float em = ImGui::GetFontSize();
    for (auto& f : folders) {
        if (f.inWorld != inWorld) continue;
        const float indent = static_cast<float>(std::count(f.path.begin(), f.path.end(), '/')) * em * 1.4f;
        if (indent > 0) ImGui::Indent(indent);
        ImGui::PushID(f.path.c_str());
        const std::string name = fileName(f.path);
        if (ui::CheckboxWrapped(name.c_str(), &f.ticked))
            for (auto& o : folders) // a folder needs the ones above it, and without it there's nothing inside
                if (o.inWorld == inWorld && (f.ticked ? within(f.path, o.path) : within(o.path, f.path)))
                    o.ticked = f.ticked;
        ImGui::PopID();
        if (indent > 0) ImGui::Unindent(indent);
    }
}

void drawChoice(Choice& c, bool saving) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    if (c.worlds.size() > 1) {
        ui::FitTextColored(p.textMuted, "Which of its worlds");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##world", c.world.c_str())) {
            for (const auto& w : c.worlds)
                if (ui::Selectable(w.c_str(), w == c.world) && w != c.world) c.read(c.vault, w);
            ImGui::EndCombo();
        }
        ImGui::Spacing();
    }
    if (c.reading.valid()) {
        ui::FitTextColored(p.textMuted, "Reading the vault...");
        return;
    }
    if (!c.found) {
        ui::WrapText(p.danger, c.error + ".");
        return;
    }
    dnd::VaultTemplate& t = *c.found;
    float widest = 0;
    for (const VaultPart part : t.parts()) widest = std::max(widest, ui::CheckboxWidth(dnd::vaultPartLabel(part)));
    const bool two = widest * 2 + ImGui::GetStyle().CellPadding.x * 4 <= ImGui::GetContentRegionAvail().x;
    if (ImGui::BeginTable("##parts", two ? 2 : 1, ImGuiTableFlags_SizingStretchSame)) {
        for (const VaultPart part : t.parts()) {
            ImGui::TableNextColumn();
            bool on = c.parts.count(part) > 0;
            if (ui::CheckboxWrapped(dnd::vaultPartLabel(part), &on)) {
                if (on)
                    c.parts.insert(part);
                else
                    c.parts.erase(part);
            }
            if (part == VaultPart::Settings)
                ui::Tooltip("Obsidian's theme, CSS snippets, hotkeys, editor and link settings, and which built-in "
                            "features are "
                            "on. Never the workspace, sync or account files.");
            if (part == VaultPart::PluginSettings)
                ui::Tooltip("Only the settings: install the plugins themselves in Obsidian");
            if (part == VaultPart::Calendar) ui::Tooltip("Months, weekdays and seasons, without holidays or events");
            if (part == VaultPart::Tags) ui::Tooltip("The list of tags and what each one means");
        }
        ImGui::EndTable();
    }
    if (saving && c.parts.count(VaultPart::PluginSettings))
        ui::WrapText(p.warning, "Plugin settings can hold private keys and tokens. Leave them out of a template you "
                                "want to share.");
    if (t.folders.empty()) return;
    ImGui::Spacing();
    ui::SectionLabel("Folders");
    if (ui::Button("Tick all"))
        for (auto& f : t.folders) f.ticked = true;
    ui::FlowSameLine(ui::ButtonWidth("Untick all"));
    if (ui::Button("Untick all"))
        for (auto& f : t.folders) f.ticked = false;
    ui::WrapText(p.textMuted, "Folders that seem to be named after places start unticked. They're made empty.");
    ui::BeginPanel("##folders", ImVec2(0, em * 14));
    const auto any = [&t](bool inWorld) {
        return std::any_of(t.folders.begin(), t.folders.end(),
                           [inWorld](const dnd::TemplateFolder& f) { return f.inWorld == inWorld; });
    };
    if (any(false)) {
        ui::FitTextColored(p.textMuted, "In the vault");
        drawFolders(t.folders, false);
    }
    if (any(true)) {
        ImGui::PushID("world");
        ui::FitTextColored(p.textMuted, "In the world");
        drawFolders(t.folders, true);
        ImGui::PopID();
    }
    ui::EndPanel();
}

// ---- Step 1 ------------------------------------------------------------------------------------

void pollPickers(NewVaultState& s) {
    std::string path;
    if (s.folderPicker.done(path) && !path.empty()) s.folder = path;
    if (s.vaultPicker.done(path) && !path.empty()) {
        if (dnd::isObsidianVault(path)) {
            if (std::find(s.vaults.begin(), s.vaults.end(), path) == s.vaults.end()) s.vaults.push_back(path);
            s.vault = path;
            s.error.clear();
        } else
            s.error = "That folder isn't an Obsidian vault (no .obsidian folder inside)";
    }
    if (s.addPicker.done(path) && !path.empty()) {
        std::string why;
        const auto data = dnd::readFile(path);
        std::error_code ec;
        fs::create_directories(fs::u8path(templatesDir()), ec);
        const std::string stem = fs::u8path(path).stem().u8string();
        std::string to = templatesDir() + "/" + stem + dnd::kVaultTemplateExtension;
        for (int i = 2; fs::exists(fs::u8path(to), ec); ++i)
            to = templatesDir() + "/" + stem + " " + std::to_string(i) + dnd::kVaultTemplateExtension;
        if (!data || !dnd::loadVaultTemplate(path, &why))
            s.error = data ? why : "Couldn't open the file";
        else if (!dnd::writeFileAtomic(to, *data, &why))
            s.error = why;
        else {
            s.templates = savedTemplates();
            s.saved = to;
            s.error.clear();
        }
    }
    if (s.exportPicker.done(path) && !path.empty()) {
        if (fs::u8path(path).extension() != dnd::kVaultTemplateExtension) path += dnd::kVaultTemplateExtension;
        std::string why = "couldn't read it";
        const auto data = dnd::readFile(s.exporting);
        if (data && dnd::writeFileAtomic(path, *data, &why))
            Toast("Saved " + path, ToastKind::Success);
        else
            Toast("Couldn't save the template: " + why, ToastKind::Error);
    }
}

void drawSaved(NewVaultState& s) {
    const Palette& p = palette();
    if (s.templates.empty())
        ui::WrapText(p.textMuted, "None yet. \"Save as template\" next to a connected vault in Settings makes one.");
    std::string gone;
    for (const auto& t : s.templates) {
        ImGui::PushID(t.path.c_str());
        const float buttons =
            (ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x) * 2;
        const float w = std::max(ImGui::GetFontSize() * 6, ImGui::GetContentRegionAvail().x - buttons);
        if (ui::FitSelectable(t.name, s.saved == t.path, ImGuiSelectableFlags_NoAutoClosePopups, ImVec2(w, 0)))
            s.saved = t.path;
        ImGui::SameLine();
        ImGui::BeginDisabled(s.exportPicker.busy() || !FilePicker::available());
        if (ui::SmallIconButton(ICON_FA_FILE_EXPORT, "##copy")) {
            s.exporting = t.path;
            s.exportPicker.saveFile("Save a copy of the template", fileName(t.path),
                                    {"Vault template", std::string("*") + dnd::kVaultTemplateExtension});
        }
        ImGui::EndDisabled();
        ui::Tooltip("Save a copy, to share it or keep it elsewhere");
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_TRASH, "##delete")) gone = t.path;
        ui::Tooltip("Delete this template");
        ImGui::PopID();
    }
    if (!gone.empty()) {
        const auto data = dnd::readFile(gone);
        std::error_code ec;
        if (data && fs::remove(fs::u8path(gone), ec))
            OfferUndo("Deleted the template " + fs::u8path(gone).stem().u8string(), [gone, data = *data] {
                std::string why;
                if (!dnd::writeFileAtomic(gone, data, &why)) Toast("Couldn't undo: " + why, ToastKind::Error);
                st().templates = savedTemplates();
            });
        else
            Toast("Couldn't delete the template", ToastKind::Error);
        s.templates = savedTemplates();
        if (s.saved == gone) s.saved.clear();
    }
    ImGui::BeginDisabled(s.addPicker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_PLUS "  Add a template file"))
        s.addPicker.openFile("Add a vault template", "",
                             {"Vault template", std::string("*") + dnd::kVaultTemplateExtension});
    ImGui::EndDisabled();
}

// What's wrong with the folder ("" = fine), and a note about it.
struct FolderCheck {
    std::string of, problem, note;
    double at = -1e9;
};
const FolderCheck& checkFolder(const std::string& folder) {
    static FolderCheck c;
    if (c.of == folder && ImGui::GetTime() - c.at < 1.0) return c;
    c = {folder, "", "", ImGui::GetTime()};
    const fs::path path = fs::u8path(folder);
    std::error_code ec;
    if (folder.empty()) return c;
    if (!path.is_absolute())
        c.problem = "That isn't a full path to a folder.";
    else if (const std::string vault = dnd::vaultAround(folder); !vault.empty())
        c.problem = "That's in a vault already: " + vault;
    else if (fs::exists(path, ec) && !fs::is_directory(path, ec))
        c.problem = "That's a file, not a folder.";
    else if (!fs::exists(path, ec))
        c.note = "This folder will be made.";
    else {
        int vaults = 0;
        bool empty = true;
        for (fs::directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end; it != end;
             it.increment(ec)) {
            empty = false;
            if (dnd::isObsidianVault(it->path().u8string())) ++vaults;
        }
        if (vaults > 0)
            c.problem = "There are vaults inside this folder. Add a name for the new one at the end, like " +
                        (path / "My Vault").u8string();
        else if (!empty)
            c.note = "This folder has files in it. They stay as they are: only what's missing is added.";
    }
    return c;
}

bool drawWhere(NewVaultState& s) {
    const Palette& p = palette();
    ui::FitTextColored(p.textMuted, "Folder (it becomes the vault)");
    const float browseW = ui::ButtonWidth(ICON_FA_FOLDER_OPEN "  Browse");
    ImGui::SetNextItemWidth(std::max(ImGui::GetFontSize() * 12,
                                     ImGui::GetContentRegionAvail().x - browseW - ImGui::GetStyle().ItemSpacing.x));
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##folder", "Where the new vault goes, with its name at the end", &s.folder);
    ui::FlowSameLine(browseW);
    if (browse(s.folderPicker, "folder")) s.folderPicker.selectFolder("Choose the new vault's folder", s.folder);
    const FolderCheck& check = checkFolder(dnd::trim(s.folder));
    if (!check.problem.empty()) ui::WrapText(p.danger, check.problem);
    if (!check.note.empty()) ui::WrapText(p.textMuted, check.note);

    ImGui::Spacing();
    ui::SectionLabel("Start from");
    const auto radio = [&s](const char* label, From from) {
        if (ImGui::RadioButton(label, s.from == from)) {
            s.from = from;
            s.error.clear();
        }
    };
    radio("Built-in starter", From::Starter);
    ui::Tooltip("Folders, a template for every kind of note, and a list of tags. No lore.");
    radio("The structure of one of my vaults", From::Vault);
    ui::Tooltip("Its folders, note templates and settings, and none of its notes");
    if (s.from == From::Vault) {
        ImGui::Indent();
        for (const auto& v : s.vaults) {
            ImGui::PushID(v.c_str());
            if (ui::FitSelectable(v, s.vault == v, ImGuiSelectableFlags_NoAutoClosePopups)) s.vault = v;
            ImGui::PopID();
        }
        if (browse(s.vaultPicker, "vault")) s.vaultPicker.selectFolder("Choose the vault to copy the structure of");
        ImGui::Unindent();
    }
    radio("A saved template", From::Saved);
    if (s.from == From::Saved) {
        ImGui::Indent();
        drawSaved(s);
        ImGui::Unindent();
    }
    return !dnd::trim(s.folder).empty() && check.problem.empty() &&
           (s.from == From::Starter || !(s.from == From::Vault ? s.vault : s.saved).empty());
}

// Gets what was picked ready for the second step; what's already ticked stays when it's the same as before.
bool load(NewVaultState& s) {
    const std::string what = s.from == From::Starter ? "starter" : s.from == From::Vault ? "vault:" + s.vault : s.saved;
    if (s.loaded == what && (s.choice.found || s.choice.reading.valid())) return true;
    s.choice = {};
    s.loaded = what;
    if (s.from == From::Vault) {
        s.choice.openVault(s.vault, s.vault == settings().vaultPath ? CurrentWorldFolder() : "");
        return true;
    }
    if (s.from == From::Starter) {
        s.choice.set(dnd::starterTemplate(), true);
        return true;
    }
    auto t = dnd::loadVaultTemplate(s.saved, &s.error);
    if (!t) return false;
    s.choice.set(std::move(*t), true);
    return true;
}

// ---- Step 3 ------------------------------------------------------------------------------------

bool drawWorld(NewVaultState& s) {
    const Palette& p = palette();
    ui::FitTextColored(p.textMuted, "The world's name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##world", "My World", &s.world.name);
    std::string why;
    bool ready = dnd::validWorldName(s.world.name, &why);
    std::error_code ec;
    if (ready && fs::exists(fs::u8path(dnd::trim(s.folder)) / fs::u8path(s.world.name), ec)) {
        ready = false;
        why = "The chosen folder already has one called \"" + s.world.name + "\"";
    }
    if (!s.world.name.empty() && !ready) ui::WrapText(p.danger, why + ".");

    ImGui::Spacing();
    ui::SectionLabel("Calendar");
    if (s.choice.found && s.choice.found->has(VaultPart::Calendar) && s.choice.parts.count(VaultPart::Calendar))
        ui::WrapText(p.textMuted, "It comes along with the template.");
    else
        DrawNewWorldCalendar(s.world);

    if (s.inSetup) return ready; // it asks for the campaign later
    ImGui::Spacing();
    ui::SectionLabel("First campaign");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##campaign", "Its name, or leave it empty to add one later", &s.campaign);
    if (!s.campaign.empty() && !dnd::validCampaignName(s.campaign, &why)) {
        ui::WrapText(p.danger, why + ".");
        ready = false;
    }
    ImGui::Spacing();
    ui::WrapText(p.textMuted, campaigns().vaultConnected()
                                  ? "The app switches to the new vault. The one it has now stays as it is, and you can "
                                    "go back to it in Settings."
                                  : "The app connects to the new vault.");
    ui::WrapText(p.textMuted, "To see it in Obsidian, use \"Open folder as vault\" there.");
    return ready;
}

bool create(NewVaultState& s) {
    dnd::NewVault spec;
    spec.folder = dnd::trim(s.folder);
    spec.from = *s.choice.found;
    spec.parts = s.choice.parts;
    spec.world = s.world;
    if (!dnd::createVault(spec, &s.error)) return false;
    std::string made, why;
    if (!s.campaign.empty()) {
        dnd::NewCampaign campaign;
        campaign.parent = s.world.name + "/Campaigns";
        campaign.name = s.campaign;
        campaign.copySettings = false;
        made = dnd::createCampaign(spec.folder, campaign, &why);
        if (made.empty()) Toast("Made the vault, but not its campaign: " + why, ToastKind::Error);
    }
    if (!campaigns().setVault(spec.folder)) {
        Toast("Made the vault, but couldn't connect to it: " + campaigns().error, ToastKind::Error);
        return true;
    }
    if (!made.empty() && !campaigns().open(made, true)) return true;
    Toast("Made the vault " + fileName(spec.folder), ToastKind::Success);
    return true;
}

bool beginDialog(const char* id, bool& open) {
    if (open) {
        ImGui::OpenPopup(id);
        open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    const float width = std::min(vp->WorkSize.x * 0.9f, ImGui::GetFontSize() * 36);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, vp->WorkSize.y * 0.9f));
    return ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
}

// True when it's made, or given up.
bool drawForm(NewVaultState& s) {
    const Palette& p = palette();
    pollPickers(s);
    s.choice.poll(true);
    // The setup takes the whole starter: a first vault has nothing to choose there.
    const bool whole = s.inSetup && s.from == From::Starter;
    const std::string part = std::to_string(whole && s.step == 2 ? 2 : s.step + 1) + " of " + (whole ? "2" : "3") +
                             ": " + kStepNames[s.step];
    const std::string title = s.inSetup ? "New vault, " + part : "Step " + part;
    ui::FitTextColored(p.accent, title);
    ImGui::Spacing();
    bool ready = false;
    if (s.step == 0) ready = drawWhere(s);
    if (s.step == 1) {
        drawChoice(s.choice, false);
        ready = s.choice.found.has_value() && !s.choice.reading.valid();
    }
    if (s.step == 2) ready = drawWorld(s);
    if (!s.error.empty()) ui::WrapText(p.danger, s.error + ".");

    ImGui::Spacing();
    bool close = false;
    if (s.step > 0) {
        if (ui::Button(ICON_FA_ARROW_LEFT "  Back")) {
            s.step -= whole ? 2 : 1;
            s.error.clear();
        }
        ImGui::SameLine();
    }
    ImGui::BeginDisabled(!ready);
    if (s.step < 2) {
        if (ui::PrimaryButton("Next")) {
            s.error.clear();
            if (s.step == 1 || load(s)) s.step += whole ? 2 : 1;
        }
    } else if (ui::PrimaryButton(ICON_FA_PLUS "  Create the vault"))
        close = create(s);
    ImGui::EndDisabled();
    ImGui::SameLine();
    return ui::Button("Cancel") || (!s.inSetup && ImGui::IsKeyPressed(ImGuiKey_Escape)) || close;
}

void drawNewVault() {
    NewVaultState& s = st();
    if (!beginDialog("New vault", s.open)) return;
    if (drawForm(s)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// Documents/DnD Vault, or the first name like it that's free; "" when there's no Documents folder.
std::string suggestedFolder() {
    for (const char* variable : {"USERPROFILE", "HOME"}) {
        const char* home = std::getenv(variable);
        std::error_code ec;
        if (!home || !*home) continue;
        const fs::path documents = fs::u8path(home) / "Documents";
        if (!fs::is_directory(documents, ec) || !dnd::vaultAround(documents.u8string()).empty()) continue;
        fs::path folder = documents / "DnD Vault";
        for (int i = 2; fs::exists(folder, ec); ++i) folder = documents / ("DnD Vault " + std::to_string(i));
        return folder.u8string();
    }
    return "";
}

void drawSaveTemplate() {
    SaveState& s = saveState();
    if (!beginDialog("Save vault as a template", s.open)) return;
    const Palette& p = palette();
    s.choice.poll(false);
    ui::WrapText(p.textMuted, "Keeps this vault's folders, note templates and settings to start new vaults from. None "
                              "of its notes are in it, but folder names, tag meanings and homebrew are: look them over "
                              "before sharing it.");
    ImGui::Spacing();
    ui::FitTextColored(p.textMuted, "Name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##name", "My template", &s.name);
    std::string why;
    const bool valid = dnd::validWorldName(s.name, &why); // a file name has the same rules
    if (!s.name.empty() && !valid) ui::WrapText(p.danger, why + ".");
    const std::string path = templatesDir() + "/" + s.name + dnd::kVaultTemplateExtension;
    std::error_code ec;
    const bool replaces = valid && fs::exists(fs::u8path(path), ec);
    if (replaces) ui::WrapText(p.warning, "There's a template with this name. Saving replaces it.");
    ImGui::Spacing();
    drawChoice(s.choice, true);
    if (!s.error.empty()) ui::WrapText(p.danger, s.error + ".");
    ImGui::Spacing();
    bool close = false;
    ImGui::BeginDisabled(!valid || !s.choice.found || s.choice.reading.valid());
    if (ui::PrimaryButton(replaces ? ICON_FA_FLOPPY_DISK "  Replace template"
                                   : ICON_FA_FLOPPY_DISK "  Save template")) {
        fs::create_directories(fs::u8path(templatesDir()), ec);
        dnd::VaultTemplate t = s.choice.found->only(s.choice.parts);
        t.name = s.name;
        close = dnd::saveVaultTemplate(path, t, &s.error);
        if (close) Toast("Saved the template " + s.name + ". Pick it in New vault.", ToastKind::Success);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) close = true;
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
} // namespace

void OpenNewVaultDialog() {
    NewVaultState& s = st();
    if (s.folderPicker.busy() || s.vaultPicker.busy() || s.addPicker.busy() || s.exportPicker.busy()) return;
    s.open = true;
    s.inSetup = false;
    s.step = 0;
    s.from = From::Starter;
    s.folder.clear();
    s.campaign.clear();
    s.error.clear();
    s.loaded.clear();
    s.choice = {};
    s.world = {};
    s.world.withCalendar = true;
    s.saved.clear();
    s.templates = savedTemplates();
    s.vaults = dnd::detectObsidianVaults();
    s.vault.clear();
    if (campaigns().vaultConnected()) {
        s.vault = settings().vaultPath;
        s.vaults.erase(std::remove(s.vaults.begin(), s.vaults.end(), s.vault), s.vaults.end());
        s.vaults.insert(s.vaults.begin(), s.vault);
    }
}

void StartNewVaultForm() {
    OpenNewVaultDialog(); // the same start, without the dialog
    NewVaultState& s = st();
    s.open = false;
    s.inSetup = true;
    s.folder = suggestedFolder();
}

bool DrawNewVaultForm() { return drawForm(st()); }

void OpenSaveVaultTemplateDialog() {
    SaveState& s = saveState();
    if (!campaigns().vaultConnected()) return;
    s.open = true;
    s.error.clear();
    s.name = fileName(settings().vaultPath);
    s.choice = {};
    s.choice.openVault(settings().vaultPath, CurrentWorldFolder());
}

void DrawVaultDialogs() {
    drawNewVault();
    drawSaveTemplate();
}

} // namespace MyApp

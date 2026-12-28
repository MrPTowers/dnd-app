#include "ui/setup_window.h"

#include "core/campaign.h"
#include "core/new_campaign.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/campaign_store.h"
#include "ui/cloud_guide.h"
#include "ui/cloud_sync.h"
#include "ui/ddb_import_dialog.h"
#include "ui/file_picker.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/help_panel.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/tour.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <filesystem>
#include <string>
#include <vector>

namespace MyApp {

namespace {
enum class VaultView { Choose, New };

struct SetupState {
    bool open = false;
    int step = 0;
    bool changeVault = false, changeCampaign = false; // the choice again, though there's one already
    VaultView vault = VaultView::Choose;
    std::vector<std::string> found; // Obsidian's vaults
    FilePicker folder;
    std::string world, campaign, error;
    int guide = -1; // the page of the Cloudflare guide (-1 = not in it)
};
SetupState& st() {
    static SetupState s;
    return s;
}

struct Step {
    const char* name;
    const char* title;
    const char* about;
    bool (*done)();
    std::string (*detail)(); // under its name in the list
    void (*draw)(SetupState&);
};

void keep(const char* state) {
    if (settings().setup == state) return;
    settings().setup = state;
    saveSettings();
}

void doneLine(const std::string& text) {
    ImGui::TextColored(palette().success, ICON_FA_CIRCLE_CHECK);
    ImGui::SameLine();
    ui::WrapText(palette().text, text);
}

// ---- Vault and world ---------------------------------------------------------------------------

std::string vaultName() { return std::filesystem::u8path(settings().vaultPath).filename().u8string(); }

void connect(SetupState& s, const std::string& path) {
    if (campaigns().setVault(path)) {
        s.changeVault = false;
        s.error.clear();
    } else
        s.error = campaigns().error + " To start a vault in it, use \"Make a new vault\".";
}

void drawVaultChoice(SetupState& s) {
    const Palette& p = palette();
    ui::BeginCard("new", "Make a new vault", ICON_FA_PLUS);
    ui::WrapText(p.textMuted, "A folder with a place and a template for every kind of note. You choose where it goes "
                              "and name your world.");
    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_PLUS "  New vault")) {
        StartNewVaultForm();
        s.vault = VaultView::New;
    }
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("have", "Use an Obsidian vault I have", ICON_FA_FOLDER_OPEN);
    ui::WrapText(p.textMuted, "Your notes stay as they are. The app adds a folder called \"DnD Toolbox\" to a campaign "
                              "you open.");
    ImGui::Spacing();
    std::string use;
    for (const auto& vault : s.found) {
        ImGui::PushID(vault.c_str());
        if (ui::Button(ICON_FA_LINK "  Use")) use = vault;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ui::FitText(vault);
        ImGui::PopID();
    }
    ImGui::BeginDisabled(s.folder.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_FOLDER_OPEN "  Choose its folder...")) s.folder.selectFolder("Choose your Obsidian vault");
    ImGui::EndDisabled();
    if (!FilePicker::available()) ui::Tooltip("No native dialog tool found (install zenity or kdialog on Linux)");
    if (!s.error.empty()) ui::WrapText(p.danger, s.error);
    ui::EndCard();
    ImGui::Spacing();
    if (ImGui::TextLink("About Obsidian")) OpenExternal("https://obsidian.md");
    ui::Tooltip("obsidian.md, in your browser");
    if (!use.empty()) connect(s, use);
}

void drawVault(SetupState& s) {
    const Palette& p = palette();
    CampaignStore& store = campaigns();
    if (std::string path; s.folder.done(path) && !path.empty()) connect(s, path);
    if (s.vault == VaultView::New) {
        ui::BeginCard("form");
        if (DrawNewVaultForm()) {
            s.vault = VaultView::Choose;
            s.changeVault = false;
        }
        ui::EndCard();
        return;
    }
    if (!store.vaultConnected() || s.changeVault) {
        drawVaultChoice(s);
        if (s.changeVault) {
            ImGui::Spacing();
            if (ui::Button(("Keep " + vaultName()).c_str())) s.changeVault = false;
        }
        return;
    }
    ui::BeginCard("vault");
    doneLine("Connected to " + vaultName());
    ui::FitTextColored(p.textMuted, settings().vaultPath);
    ImGui::Spacing();
    if (ui::Button("Use another vault")) {
        s.changeVault = true;
        s.found = dnd::detectObsidianVaults();
        s.found.erase(std::remove(s.found.begin(), s.found.end(), settings().vaultPath), s.found.end());
    }
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("worlds", store.worlds.size() > 1 ? "Worlds" : "World", ICON_FA_EARTH_AMERICAS);
    if (store.worlds.empty())
        ui::WrapText(p.textMuted, "There's no world in it yet. A world is a folder with its own places, characters, "
                                  "calendar and campaigns.");
    for (const auto& world : store.worlds) doneLine(world);
    ImGui::Spacing();
    const bool make =
        store.worlds.empty() ? ui::PrimaryButton(ICON_FA_PLUS "  New world") : ui::Button(ICON_FA_PLUS "  New world");
    if (make) OpenNewWorldDialog();
    ui::EndCard();
}

// ---- 5etools data ------------------------------------------------------------------------------

// Not by its monsters: a vault can have its own.
bool haveData() { return HasDownloadedData() || fiveTools().hasSpells(); }

std::string dataDetail() {
    if (dataUpdater().running()) {
        const auto now = dataUpdater().status();
        return now.total > 0 ? "Downloading, " + std::to_string(now.done * 100 / now.total) + "%" : "Downloading";
    }
    if (haveData()) return "Ready";
    return "";
}

void drawData(SetupState&) {
    const Palette& p = palette();
    ui::BeginCard("download");
    if (haveData() && !dataUpdater().running()) {
        const auto& data = fiveTools().data;
        doneLine(data.monsters.empty() ? std::string("The rules data is here")
                                       : "The rules data is here: " + std::to_string(data.monsters.size()) +
                                             " monsters, " + std::to_string(data.spells.size()) + " spells and more");
        ImGui::Spacing();
    }
    DrawDataDownload();
    if (dataUpdater().running()) {
        ImGui::Spacing();
        ui::WrapText(p.textMuted, "You can go on: it keeps downloading.");
    }
    ui::EndCard();
    ImGui::Spacing();
    ui::WrapText(p.textMuted, "About 26 MB, from the 5etools mirror on GitHub. The app checks for changes once a week. "
                              "If you have a copy already, choose its folder in Settings.");
}

// ---- Campaign and characters -------------------------------------------------------------------

std::string campaignDetail() { return campaigns().active() ? campaigns().campaign->name() : ""; }

// The first campaign of a vault that has none: only a name to give.
void drawFirstCampaign(SetupState& s) {
    const Palette& p = palette();
    const auto& worlds = campaigns().worlds;
    if (std::find(worlds.begin(), worlds.end(), s.world) == worlds.end()) s.world = worlds.front();
    if (worlds.size() > 1) {
        ui::FitTextColored(p.textMuted, "World");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##world", s.world.c_str())) {
            for (const auto& world : worlds)
                if (ui::Selectable(world.c_str(), world == s.world)) s.world = world;
            ImGui::EndCombo();
        }
    }
    ui::FitTextColored(p.textMuted, "Its name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool enter =
        ImGui::InputTextWithHint("##name", "The Next Adventure", &s.campaign, ImGuiInputTextFlags_EnterReturnsTrue);
    std::string why;
    const bool valid = dnd::validCampaignName(s.campaign, &why);
    if (!s.campaign.empty() && !valid) ui::WrapText(p.danger, why + ".");
    if (valid || s.campaign.empty()) ui::WrapText(p.textMuted, "It goes in " + s.world + ". You can add more later.");
    ImGui::Spacing();
    ImGui::BeginDisabled(!valid);
    if (ui::PrimaryButton(ICON_FA_PLUS "  Create and open") || (enter && valid)) {
        dnd::NewCampaign spec;
        spec.parent = s.world + "/Campaigns";
        spec.name = s.campaign;
        spec.copySettings = false;
        const std::string made = dnd::createCampaign(settings().vaultPath, spec, &why);
        if (made.empty())
            Toast("Couldn't make the campaign: " + why, ToastKind::Error);
        else if (campaigns().open(made, true))
            s.campaign.clear();
    }
    ImGui::EndDisabled();
}

void drawCampaign(SetupState& s) {
    const Palette& p = palette();
    CampaignStore& store = campaigns();
    if (!store.vaultConnected()) {
        ui::BeginCard("first");
        ui::WrapText(p.textMuted, "Campaigns are folders in your vault, so that comes first.");
        ImGui::Spacing();
        if (ui::PrimaryButton(ICON_FA_ARROW_LEFT "  Choose the vault")) s.step = 0;
        ui::EndCard();
        return;
    }
    if (!store.active() || s.changeCampaign) {
        const bool first = store.campaignFolders.empty() && !store.worlds.empty();
        const std::string before = settings().campaignFolder;
        ui::BeginCard("campaign", first ? "Your first campaign" : "Choose a campaign", ICON_FA_BOOK_ATLAS);
        if (first)
            drawFirstCampaign(s);
        else
            DrawCampaignChooser();
        ui::EndCard();
        if (s.changeCampaign) {
            ImGui::Spacing();
            if (ui::Button(("Keep " + campaignDetail()).c_str()) || settings().campaignFolder != before)
                s.changeCampaign = false;
        }
        return;
    }
    ui::BeginCard("campaign", "Campaign", ICON_FA_BOOK_ATLAS);
    doneLine(campaignDetail() + " is open");
    ImGui::Spacing();
    if (ui::Button("Choose another")) s.changeCampaign = true;
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("characters", "Characters", ICON_FA_USERS);
    const auto names = CampaignCharacterNames();
    if (names.empty())
        ui::WrapText(p.textMuted, "Add your players' characters now, or later on the Characters page. Players can also "
                                  "build their own.");
    for (const auto& name : names) doneLine(name);
    ImGui::Spacing();
    if (ui::Button(ICON_FA_FILE_IMPORT "  Import from D&D Beyond")) OpenDdbImport();
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_USER_PLUS "  New character"));
    if (ui::Button(ICON_FA_USER_PLUS "  New character")) OpenNewCharacterDialog();
    ui::EndCard();
    DrawCharacterDialogs();
}

// ---- Player pages ------------------------------------------------------------------------------

std::string pagesDetail() {
    if (!settings().cloudUrl.empty()) return "Anywhere";
    return PlayerSharingBaseUrl().empty() ? "" : "On your network";
}

void drawNetworkSharing() {
    const Palette& p = palette();
    ui::BeginCard("network", "On your network", ICON_FA_WIFI);
    if (PlayerSharingBaseUrl().empty()) {
        ui::WrapText(p.textMuted, "For players on the same Wi-Fi as this computer, while the app is open. Nothing to "
                                  "set up, no account.");
        ImGui::Spacing();
        if (ui::PrimaryButton(ICON_FA_WIFI "  Share on the network")) StartPlayerViewSharing();
    } else {
        doneLine("Sharing on your network, until you close the app. Turn it on again from Home.");
        ImGui::Spacing();
        if (ui::Button("Stop sharing")) StopPlayerViewSharing();
        DrawSharingHelp();
    }
    ui::EndCard();
}

void drawPages(SetupState& s) {
    const Palette& p = palette();
    const bool cloud = !settings().cloudUrl.empty();
    if (s.guide >= 0 && !cloud) {
        ui::BeginCard("guide", "Player pages anywhere", ICON_FA_CLOUD);
        DrawCloudGuide(s.guide);
        ui::EndCard();
        return;
    }
    s.guide = -1;
    drawNetworkSharing();
    ImGui::Spacing();
    ui::BeginCard("anywhere", "Anywhere", ICON_FA_CLOUD);
    if (cloud) {
        doneLine("The pages are online, also while this app is closed");
        if (CloudSyncActive() && !CloudSyncReachable())
            ui::WrapText(p.warning, "The app can't reach them right now. It keeps trying.");
        DrawCloudProgress();
    } else {
        ui::WrapText(
            p.textMuted,
            "The pages work from home too, and while the app is closed. They live in your own free Cloudflare account. "
            "It takes about five minutes, once. Handout pictures and the battle map only show on your network.");
        ImGui::Spacing();
        if (ui::PrimaryButton(ICON_FA_CLOUD_ARROW_UP "  Set it up")) s.guide = 0;
    }
    ui::EndCard();
    if (!cloud && PlayerSharingBaseUrl().empty()) return;
    ImGui::Spacing();
    ui::BeginCard("invite", "Invite the players", ICON_FA_ENVELOPE_OPEN_TEXT);
    if (campaigns().active()) {
        ui::WrapText(p.textMuted, "One link for everyone. A player opens it, writes their name and picks a character, "
                                  "and you let them in on the Characters page.");
        ImGui::Spacing();
        CampaignCharacterNames(); // reads the characters, so the invite knows them
        DrawInviteLink();
    } else
        ui::WrapText(p.textMuted, "Open a campaign first: the invite is for its players.");
    ui::EndCard();
}

// ---- The window --------------------------------------------------------------------------------

const std::vector<Step>& steps() {
    static const std::vector<Step> list{
        {"Vault and world", "Where your notes live",
         "The app keeps your campaign as plain notes in a folder on this computer, called a vault. Obsidian, a "
         "free "
         "notes app, can open the same folder, but you don't need it.",
         [] { return campaigns().vaultConnected() && !campaigns().worlds.empty(); },
         [] { return campaigns().vaultConnected() ? vaultName() : std::string(); }, drawVault},
        {"Rules data", "Monsters, spells and items",
         "The Reference, encounters, loot and character options use data from 5etools. It isn't part of the app, "
         "so it "
         "has to be downloaded once.",
         haveData, dataDetail, drawData},
        {"Campaign and characters", "Your campaign",
         "A campaign has its own sessions, party and quests. It shares its world with the other campaigns there.",
         [] { return campaigns().active(); }, campaignDetail, drawCampaign},
        {"Player pages", "Pages for your players",
         "Each player can have a page on their phone or computer, with their sheet, the initiative order, handouts and "
         "maps. They install nothing.",
         [] { return !settings().cloudUrl.empty() || settings().sharedPages; }, pagesDetail, drawPages},
    };
    return list;
}

bool allDone() {
    return std::all_of(steps().begin(), steps().end(), [](const Step& step) { return step.done(); });
}

void finish() {
    st().open = false;
    CloseHelp();
    if (settings().setup == "open") OfferTour(); // the first time
    if (allDone())
        keep("done");
    else if (settings().setup == "open")
        keep("later"); // someone who only had a look at it gets no reminder
}

void drawList(SetupState& s) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    {
        ScopedFont font(fonts().heading, 1.25f);
        ui::WrapText(p.accent, "Set up DnD Toolbox");
    }
    ImGui::Dummy(ImVec2(0, em * 0.5f));
    for (int i = 0; i < static_cast<int>(steps().size()); ++i) {
        const Step& step = steps()[static_cast<std::size_t>(i)];
        const std::string detail = step.detail();
        ImGui::PushID(i);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float height = em * 3.0f, width = ImGui::GetContentRegionAvail().x;
        if (ui::Selectable("##step", s.step == i, 0, ImVec2(0, height))) {
            s.step = i;
            s.guide = -1;
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const bool done = step.done();
        const std::string mark = done ? std::string(ICON_FA_CIRCLE_CHECK) : std::to_string(i + 1);
        const ImVec2 size = ImGui::CalcTextSize(mark.c_str());
        const ImVec2 center(at.x + em * 1.1f, at.y + height * 0.5f);
        if (!done)
            draw->AddCircle(center, em * 0.75f, ImGui::GetColorU32(s.step == i ? p.accent : p.textMuted), 0, Px(1.5f));
        draw->AddText(ImVec2(center.x - size.x * 0.5f, center.y - size.y * 0.5f),
                      ImGui::GetColorU32(done          ? p.success
                                         : s.step == i ? p.accent
                                                       : p.textMuted),
                      mark.c_str());
        const float x = at.x + em * 2.4f, room = width - em * 2.6f;
        const float y = at.y + (detail.empty() ? height - em : height - em * 2.2f) * 0.5f;
        ui::DrawFittedText(draw, ImVec2(x, y), at.x + em * 2.4f + room, ImGui::GetColorU32(p.text), step.name);
        if (!detail.empty())
            ui::DrawFittedText(draw, ImVec2(x, y + em * 1.2f), at.x + em * 2.4f + room, ImGui::GetColorU32(p.textMuted),
                               detail.c_str());
        ImGui::PopID();
    }
}

void drawFooter(SetupState& s, bool list) {
    const Step& step = steps()[static_cast<std::size_t>(s.step)];
    const bool last = s.step + 1 == static_cast<int>(steps().size());
    const bool done = step.done() || (s.step == 1 && dataUpdater().running());
    if (s.step > 0) {
        if (ui::Button(ICON_FA_ARROW_LEFT "  Back")) --s.step;
        ImGui::SameLine();
    }
    const char* next = last ? "Finish" : done ? "Next" : "Skip this step";
    if (done ? ui::PrimaryButton(next) : ui::Button(next)) {
        if (last)
            finish();
        else
            ++s.step;
    }
    if (!list && !last) { // it's under the list otherwise
        ImGui::SameLine();
        if (ui::Button("Set up later")) LeaveSetup();
    }
}
} // namespace

void OpenSetup(int step) {
    SetupState& s = st();
    s.open = true;
    s.step = std::clamp(step, 0, static_cast<int>(steps().size()) - 1);
    s.changeVault = s.changeCampaign = false;
    s.vault = VaultView::Choose;
    s.guide = -1;
    s.error.clear();
    s.found = dnd::detectObsidianVaults();
}

void OpenSetupOnFirstStart() {
    const bool halfway = settings().setup == "open"; // the app was closed during it
    if (IsScreenshotMode() || (!halfway && (!settings().setup.empty() || !settings().vaultPath.empty()))) return;
    const auto next = std::find_if(steps().begin(), steps().end(), [](const Step& step) { return !step.done(); });
    OpenSetup(static_cast<int>(next - steps().begin()));
    keep("open"); // closing the app halfway brings it back
}

void OpenSetupCloudGuide(int page) {
    OpenSetup(static_cast<int>(steps().size()) - 1);
    st().guide = page;
}

bool SetupUnfinished() { return !st().open && settings().setup == "later" && !allDone(); }

void DrawSetupCard() {
    int i = 0;
    bool first = true;
    for (const Step& step : steps()) {
        const int at = i++;
        if (step.done()) continue;
        if (!first) ui::FlowSameLine(ui::ButtonWidth(step.name));
        first = false;
        if (ui::Button(step.name)) OpenSetup(at);
    }
    ui::FlowSameLine(ui::ButtonWidth("Don't remind me"));
    if (ui::Button("Don't remind me")) keep("done");
    ui::Tooltip("The setup stays in Settings");
}

bool SetupOpen() { return st().open; }
const char* SetupHelpTopic() {
    return std::array{"campaign", "settings", "characters", "playerpages"}[static_cast<std::size_t>(st().step)];
}

void LeaveSetup() {
    if (!st().open) return;
    finish();
}

void DrawSetupWindow(const ImVec2& pos, const ImVec2& size) {
    SetupState& s = st();
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, p.background);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##setup", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    const bool list = size.x > em * 50;
    if (list) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, p.surface);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em, em * 1.5f));
        ImGui::BeginChild("steps", ImVec2(em * 17, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        drawList(s);
        const float bottom = ImGui::GetWindowHeight() - ImGui::GetFrameHeight() - em * 1.5f;
        if (ImGui::GetCursorPosY() < bottom) ImGui::SetCursorPosY(bottom);
        if (ui::Button(allDone() ? "Close" : "Set up later", ImVec2(-FLT_MIN, 0))) LeaveSetup();
        ImGui::EndChild();
        ImGui::SameLine(0, 0);
    }

    // The step in a column of its own, with its buttons always in view.
    const float side = std::max(em * 1.2f, (ImGui::GetContentRegionAvail().x - em * 42) * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(side, em * 1.5f));
    ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    const Step& step = steps()[static_cast<std::size_t>(s.step)];
    const float button = ImGui::GetFrameHeight();
    ui::FitTextColored(p.textMuted, "Step " + std::to_string(s.step + 1) + " of " + std::to_string(steps().size()));
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - side - button));
    if (ui::SmallIconButton(ICON_FA_CIRCLE_QUESTION, "##help")) ToggleHelpFor(SetupHelpTopic());
    ui::Tooltip("Help (F1)");
    const float footer = ImGui::GetFrameHeight() + em * 0.4f + ImGui::GetStyle().ItemSpacing.y * 2;
    // A little to the left, and its content back again: letters that reach out to the left stay whole.
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() - Px(3));
    ImGui::BeginChild("body", ImVec2(0, -footer));
    ImGui::Indent(Px(3));
    {
        ScopedFont font(fonts().heading, 1.7f);
        ui::WrapText(p.accent, step.title);
    }
    ui::WrapText(p.textMuted, step.about);
    ImGui::Dummy(ImVec2(0, em * 0.5f));
    ImGui::PushID(s.step);
    step.draw(s);
    ImGui::PopID();
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(0, em * 0.4f));
    if (s.guide < 0) drawFooter(s, list); // the guide has its own Back and Next
    ImGui::EndChild();
    ImGui::End();
}

} // namespace MyApp

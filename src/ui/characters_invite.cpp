// Joining the campaign by invite (core/invite.h): the Invite players dialog (code, links, QR, expiry,
// reset) and the players' join requests, which the DM accepts or declines.

#include "ui/characters_page_internal.h"

#include "core/log.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/cloud_sync.h"
#include "ui/history.h"
#include "ui/internet_share.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <ctime>
#include <filesystem>

namespace MyApp::chars {

namespace {
long long now() { return static_cast<long long>(std::time(nullptr)); }

// The choices for when the invite stops working, in days (0 = never).
constexpr int kExpiryDays[] = {0, 1, 3, 7, 14, 30};
constexpr const char* kExpiryNames[] = {"Never", "In 1 day", "In 3 days", "In a week", "In 2 weeks", "In 30 days"};

dnd::Character* findCharacter(SheetState& s, const std::string& name) {
    const auto it =
        std::find_if(s.characters.begin(), s.characters.end(), [&name](const auto& c) { return c.name == name; });
    return it == s.characters.end() ? nullptr : &*it;
}

void accept(SheetState& s, const dnd::JoinRequest& request) {
    if (request.character.empty()) { // a new character: the New character dialog, filled in for them
        NewCharacterForm& f = newForm();
        f = NewCharacterForm{};
        f.open = true;
        f.mode = 0;
        f.player = request.player;
        f.joinRequest = request.id;
        return;
    }
    dnd::Character* c = findCharacter(s, request.character);
    if (!c || !c->playerToken.empty() || !c->buildState.empty()) {
        Toast(request.character + " already has a player link: decline this one", ToastKind::Warning);
        return;
    }
    c->playerToken = dnd::newPlayerToken();
    c->player = request.player;
    saveNow(s, *c, static_cast<std::size_t>(c - s.characters.data()), false);
    dnd::acceptJoinRequest(s.invite, request.id, c->playerToken);
    saveInvite(s);
    Toast(request.player + " now plays " + c->name, ToastKind::Success);
}

std::string requestText(const dnd::JoinRequest& r) {
    return r.player + (r.character.empty() ? " wants to build a new character" : " wants to play " + r.character);
}
} // namespace

void loadInvite(SheetState& s) {
    CampaignStore& store = campaigns();
    const std::string file =
        store.active() ? (std::filesystem::u8path(store.campaign->dataDir()) / "Invite.json").u8string() : "";
    if (file == s.inviteFile) return;
    s.inviteFile = file;
    s.invite = file.empty() ? dnd::CampaignInvite{} : dnd::parseInvite(dnd::readFile(file).value_or(""));
}

void saveInvite(SheetState& s) {
    if (s.inviteFile.empty()) return;
    dnd::pruneJoinRequests(s.invite, now());
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(s.inviteFile).parent_path(), ec);
    SaveOrToast(s.inviteFile, dnd::inviteJson(s.invite), "the invite");
}

bool takeJoinRequest(SheetState& s, const std::string& body) {
    if (body.find("\"join\"") == std::string::npos) return false;
    if (const dnd::JoinRequest* r = dnd::addJoinRequest(s.invite, body, s.characters, now())) {
        const std::string text = requestText(*r);
        saveInvite(s);
        Toast(ICON_FA_USER_PLUS "  " + text + " (Characters > Invite players)", ToastKind::Info);
        PushHistory(kPage, ICON_FA_USER_PLUS, "Invite", text);
        dnd::log::info("Join request: " + text);
    }
    return true;
}

std::string invitePagesJson(const SheetState& s) { return dnd::invitePageJson(s.invite, s.characters); }

void DrawInviteButton(SheetState& s) {
    const int pending = s.invite.pending();
    const std::string label = std::string(ICON_FA_ENVELOPE_OPEN_TEXT "  Invite players") +
                              (pending > 0 ? " (" + std::to_string(pending) + ")" : "") + "###invite_players";
    if (pending > 0) ImGui::PushStyleColor(ImGuiCol_Text, palette().warning);
    if (ui::FitButton(label.c_str())) s.inviteOpen = true;
    if (pending > 0) ImGui::PopStyleColor();
    ui::Tooltip(pending > 0 ? "Players are waiting for you to let them in"
                            : "One code or link for the whole campaign: players join and pick or build a character");
}

void DrawInviteDialog(SheetState& s) {
    if (std::exchange(s.inviteOpen, false)) ImGui::OpenPopup("Invite players###invite_dialog");
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowSize(ImVec2(em * 30, 0), ImGuiCond_Always); // the height follows what's in it
    bool open = true;
    if (!ImGui::BeginPopupModal("Invite players###invite_dialog", &open,
                                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize))
        return;
    const Palette& p = palette();
    dnd::CampaignInvite& inv = s.invite;
    const long long t = now();
    bool enabled = inv.enabled;
    if (ImGui::Checkbox("Players can join with the invite", &enabled)) {
        inv.enabled = enabled;
        if (enabled && inv.code.empty()) inv.code = dnd::newInviteCode();
        saveInvite(s);
    }
    ui::WrapText(p.textMuted, "A player opens the link (or types the code), writes their name and picks a character "
                              "without a player link, or asks to build a new one. You let them in here.");
    if (inv.enabled) {
        ImGui::Spacing();
        DrawInviteLink();
        // Expiry and reset.
        ImGui::AlignTextToFramePadding();
        ui::FitTextColored(inv.open(t) ? p.textMuted : p.warning, dnd::inviteExpiryText(inv, t), em * 13);
        ImGui::SameLine(em * 14);
        ImGui::SetNextItemWidth(em * 8);
        if (ImGui::BeginCombo("##expiry", "Change...")) {
            for (std::size_t i = 0; i < std::size(kExpiryDays); ++i)
                if (ui::Selectable(kExpiryNames[i])) {
                    inv.expires = kExpiryDays[i] == 0 ? 0 : t + kExpiryDays[i] * 24LL * 3600;
                    saveInvite(s);
                }
            ImGui::EndCombo();
        }
        ui::Tooltip("When the invite stops working");
        if (ui::Button(ICON_FA_ROTATE "  New code")) {
            ui::RequestConfirm("Make a new invite code?", "The old code and link stop working.", "New code", [] {
                SheetState& st = state();
                st.invite.code = dnd::newInviteCode();
                saveInvite(st);
            });
        }
        // Who can be claimed.
        std::string claimable;
        for (const dnd::Character* c : dnd::claimableCharacters(s.characters))
            claimable += (claimable.empty() ? "" : ", ") + c->name;
        ImGui::Spacing();
        ui::WrapText(p.textMuted, claimable.empty()
                                      ? std::string("Every character has a player link, so players can only ask to "
                                                    "build a new one.")
                                      : "Players can claim: " + claimable + ".");
    }
    // Requests.
    ImGui::Spacing();
    ui::SectionLabel("Waiting to join");
    std::vector<dnd::JoinRequest> pending;
    for (const auto& r : inv.requests)
        if (r.status == "pending") pending.push_back(r);
    if (pending.empty()) ImGui::TextColored(p.textMuted, "Nobody right now.");
    for (const auto& r : pending) {
        ImGui::PushID(r.id.c_str());
        const float buttons = ui::RightAlignedWidth("join_buttons");
        ImGui::AlignTextToFramePadding();
        ui::FitText(requestText(r), ImGui::GetContentRegionAvail().x - buttons - em);
        ImGui::SameLine();
        ui::BeginRightAligned("join_buttons");
        if (ui::PrimaryButton("Accept")) accept(s, r);
        ImGui::SameLine();
        if (ui::Button("Decline")) {
            dnd::declineJoinRequest(inv, r.id);
            saveInvite(s);
        }
        ui::EndRightAligned();
        ImGui::PopID();
    }
    ImGui::Spacing();
    if (ui::Button("Close")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace MyApp::chars

namespace MyApp {

void DrawInviteLink() {
    using namespace chars;
    SheetState& s = state();
    loadInvite(s);
    dnd::CampaignInvite& inv = s.invite;
    if (!inv.enabled) {
        if (ui::PrimaryButton(ICON_FA_ENVELOPE_OPEN_TEXT "  Make the invite")) {
            inv.enabled = true;
            if (inv.code.empty()) inv.code = dnd::newInviteCode();
            saveInvite(s);
        }
        return;
    }
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    const long long t = now();
    ImGui::PushFont(nullptr, em * 1.8f);
    ImGui::TextColored(inv.open(t) ? p.accent : p.textMuted, "%s", inv.code.c_str());
    ImGui::PopFont();
    ImGui::SameLine();
    ui::CopyButton("copy_invite_code", inv.code, "Copy the code");
    // Where players open it: the cloud's short link works any time; the network ones while sharing.
    std::string link;
    const std::string cloud = CloudPlayerBaseUrl();
    if (!cloud.empty() && !settings().cloudUrl.empty()) {
        link = settings().cloudUrl + "j/" + inv.code;
        ImGui::TextColored(p.success, ICON_FA_CLOUD "  Works anywhere, any time");
        ui::UrlLink(link);
        ImGui::SameLine();
        ui::CopyButton("copy_invite_cloud", link, "Copy the link");
        ui::WrapText(p.textMuted, "Or open " + settings().cloudUrl + "j and type the code.");
    }
    const std::string base = PlayerSharingBaseUrl();
    if (!base.empty()) {
        const std::string lan = base + "j/" + inv.code + "/";
        if (link.empty()) link = lan;
        ui::UrlLink(lan);
        ImGui::SameLine();
        ui::CopyButton("copy_invite_lan", lan, "Copy the link (same network)");
        if (const std::string internet = InternetSharingBaseUrl(); !internet.empty()) {
            ui::UrlLink(internet + "j/" + inv.code + "/");
            ImGui::SameLine();
            ui::CopyButton("copy_invite_internet", internet + "j/" + inv.code + "/", "Copy the internet link");
        }
    } else if (link.empty()) {
        ui::WrapText(p.textMuted, "The join page works while the app shares on the network, or any time with "
                                  "\"Player pages anywhere\" in Settings.");
        if (ui::PrimaryButton(ICON_FA_WIFI "  Start sharing")) StartPlayerViewSharing();
    }
    if (!link.empty()) DrawQrCode(link, em * 8);
}

} // namespace MyApp

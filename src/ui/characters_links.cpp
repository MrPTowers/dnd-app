// Player links of the campaigns that aren't open (#469): a player's link keeps working whichever campaign the DM
// has open. Their characters are loaded here, players' changes are applied and saved at once, and their pages get
// their own campaign's party and roll feed (on the network and online). The open campaign's table stays its own:
// combat, the Player View, handouts, the party stash and whispers are refused or left out until it's opened.
// Campaign.md "player-links: off" turns a campaign's links off (Settings > Player links).

#include "characters_page_internal.h"

#include "core/campaign.h"
#include "core/dice_roller.h"
#include "core/log.h"
#include "core/own_background.h"
#include "core/party_stash.h"
#include "core/player_sheet.h"
#include "core/reports.h"
#include "core/text.h"
#include "core/whispers.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/cloud_sync.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <ctime>
#include <map>
#include <optional>

namespace MyApp::chars {

namespace {

struct OtherCampaign {
    dnd::Campaign campaign;
    std::vector<dnd::Character> characters;
    std::vector<dnd::FileStamp> stamps;
    PartyRules rules;
    std::vector<dnd::FeedRoll> feed; // newest first
    std::vector<dnd::PartySheet> sheets;
    double loadedAt = 0;
};

struct OthersState {
    std::map<std::string, OtherCampaign> list;                   // by folder
    std::vector<std::pair<std::string, std::string>> lanActions; // token, body
    double scannedAt = -100, publishedAt = -100;
    dnd::Rng rng;
};

OthersState& others() {
    static OthersState s;
    return s;
}

long long nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string clockText() {
    const std::time_t t = std::time(nullptr);
    char buf[8];
    std::strftime(buf, sizeof buf, "%H:%M", std::localtime(&t));
    return buf;
}

PartyRules rulesOf(const dnd::Campaign& c) {
    const auto is = [&c](const char* key, const char* value) {
        return dnd::toLower(dnd::trim(c.property(key))) == value;
    };
    return {is("leveling", "xp"), is("encumbrance", "on"), is("crit", "double")};
}

void load(OtherCampaign& o) {
    o.characters = o.campaign.loadCharacters();
    o.stamps.clear();
    for (const auto& c : o.characters) o.stamps.push_back(dnd::fileStamp(c.file));
    o.rules = rulesOf(o.campaign);
    o.loadedAt = ImGui::GetTime();
}

// Re-reads the characters when one of their files changed (an edit in another copy of the app, a restore), and
// now and then for new ones.
void refresh(OtherCampaign& o) {
    bool changed = ImGui::GetTime() - o.loadedAt > 30;
    for (std::size_t i = 0; !changed && i < o.characters.size(); ++i)
        changed = !(RecentFileStamp(o.characters[i].file) == o.stamps[i]);
    if (changed) load(o);
}

// Which campaigns stay live: every campaign but the open one, unless its links are off.
void scan() {
    OthersState& st = others();
    st.scannedAt = ImGui::GetTime();
    const CampaignStore& store = campaigns();
    const std::string open = store.active() ? store.campaign->folder() : std::string();
    std::vector<std::string> wanted;
    for (const auto& folder : store.campaignFolders) {
        if (folder == open) continue;
        auto campaign = dnd::Campaign::open(settings().vaultPath, folder, false);
        if (!campaign || !LinksOn(*campaign)) continue;
        wanted.push_back(folder);
        auto it = st.list.find(folder);
        if (it == st.list.end()) {
            OtherCampaign o{*campaign, {}, {}, {}, {}, {}, 0};
            load(o);
            st.list.emplace(folder, std::move(o));
        } else {
            it->second.campaign = *campaign;
            it->second.rules = rulesOf(*campaign);
            refresh(it->second);
        }
    }
    for (auto it = st.list.begin(); it != st.list.end();)
        it = std::find(wanted.begin(), wanted.end(), it->first) == wanted.end() ? st.list.erase(it) : std::next(it);
    CloudSyncCampaigns(wanted);
}

void refuse(SheetState& s, const std::string& token, const std::string& op, const std::string& why) {
    dnd::notePlayerRefusal(s.playerRefusals[token], op, why, nowMs());
}

// One player's action on a campaign that isn't open: the same rules as the open one's, saved at once.
void apply(SheetState& s, OtherCampaign& o, std::size_t index, const std::string& token, const std::string& body,
           const std::string& rolled, bool offline) {
    dnd::Character& c = o.characters[index];
    const auto j = nlohmann::json::parse(body, nullptr, false);
    const std::string op = j.is_object() ? j.value("op", std::string()) : "";
    if (dnd::isReportAction(body)) {
        SavePlayerReport(c.name + " (" + o.campaign.name() + ")", body);
        return;
    }
    if (dnd::isWhisperAction(body) || dnd::isStashAction(body)) {
        refuse(s, token, op,
               std::string(dnd::isWhisperAction(body) ? "whispers" : "the party stash") +
                   " work while your campaign is open in the DM's app");
        return;
    }
    dnd::Character* receiver = nullptr;
    dnd::PlayerActionResult result;
    if (dnd::isGiveAction(body)) {
        const std::string to = dnd::giveActionTarget(body);
        for (auto& other : o.characters)
            if (other.name == to && &other != &c) receiver = &other;
        if (receiver)
            result = dnd::applyGiveAction(c, *receiver, body);
        else
            result.refusal = "that character isn't in the party";
    } else if (dnd::isLookUploadAction(body)) {
        result = saveLookUpload(c, body);
    } else {
        result = dnd::applyPlayerAction(c, body);
    }
    if (!result.valid) {
        refuse(s, token, op, result.refusal);
        dnd::log::info(c.name + " (" + o.campaign.name() + "): " + (op.empty() ? "an action" : op) +
                       " refused: " + result.refusal);
        return;
    }
    std::vector<std::string> made;
    if (offline) { // the cloud rolled it already
        if (!rolled.empty()) made.push_back(rolled);
    } else if (!result.rollFormula.empty()) {
        const std::string label = result.rollLabel.empty() ? result.rollFormula : result.rollLabel;
        if (result.rollInTaleSpire) {
            made.push_back(label + " sent to TaleSpire (" + result.rollFormula + ")");
        } else {
            const std::string formula =
                result.rollWithoutEffects ? result.rollFormula : dnd::withEffects(c, label, result.rollFormula);
            if (const auto expression = dnd::DiceExpression::parse(formula)) {
                const auto r = expression->roll(others().rng);
                made.push_back(label + ": " + r.breakdown);
                if (result.rollHeals && r.total > 0) { // hit dice on a short rest
                    c.hp = std::min(c.currentMaxHp(), c.hp + r.total);
                    result.changed = true;
                }
            }
        }
    }
    for (const auto& line : made) o.feed.insert(o.feed.begin(), {clockText(), "", c.name + ": " + line});
    if (o.feed.size() > 25) o.feed.resize(25);
    if (!result.snapshotLabel.empty()) {
        std::string error;
        if (dnd::saveSnapshot(c, result.snapshotLabel, "", &error, result.snapshotManage))
            c.snapshots = dnd::listSnapshots(c);
    }
    auto& rolls = s.playerRolls[token];
    for (const auto& line : made) rolls.insert(rolls.begin(), line);
    if (rolls.size() > 10) rolls.resize(10);
    if (!result.summary.empty()) dnd::log::info(c.name + " (" + o.campaign.name() + ") " + result.summary);
    const auto save = [&o](dnd::Character& who) {
        const auto i = static_cast<std::size_t>(&who - o.characters.data());
        std::string error;
        if (o.campaign.saveCharacter(who, o.stamps[i], true, &error) != dnd::SaveResult::Saved)
            dnd::log::warning("Couldn't save " + who.name + " (" + o.campaign.name() + "): " + error);
    };
    if (result.changed) save(c);
    if (receiver && result.changed) save(*receiver);
}

bool applyTo(SheetState& s, const std::string& token, const std::string& body, const std::string& rolled, bool offline,
             OtherCampaign* only = nullptr) {
    for (auto& [folder, o] : others().list) {
        if (only && &o != only) continue;
        for (std::size_t i = 0; i < o.characters.size(); ++i)
            if (!token.empty() && o.characters[i].playerToken == token) {
                apply(s, o, i, token, body, rolled, offline);
                return true;
            }
    }
    return false;
}

} // namespace

bool LinksOn(const dnd::Campaign& campaign) {
    return dnd::toLower(dnd::trim(campaign.property("player-links"))) != "off";
}

void QueueOtherCampaignAction(const std::string& token, const std::string& body) {
    if (others().lanActions.size() < 500) others().lanActions.emplace_back(token, body);
}

void OtherCampaignsTick(SheetState& s, bool lanSharing) {
    OthersState& st = others();
    const double now = ImGui::GetTime();
    if (now - st.scannedAt > 5) scan();
    bool changed = false;
    for (auto& [token, body] : std::exchange(st.lanActions, {})) changed |= applyTo(s, token, body, "", false);
    for (auto& [folder, o] : st.list) {
        long long seq = 0;
        for (const auto& a : TakeCloudCampaignActions(folder)) {
            seq = std::max(seq, a.seq);
            changed |= applyTo(s, a.token, a.body, a.rolled, a.offline, &o);
        }
        if (seq > 0) CloudCampaignActionsApplied(folder, seq);
    }
    if (!changed && now - st.publishedAt < 0.5) return;
    st.publishedAt = now;
    std::map<std::string, std::string> feeds;
    for (auto& [folder, o] : st.list) {
        o.sheets = buildPartySheets(s, o.characters, o.rules, false);
        for (auto& sheet : o.sheets) sheet.group = folder;
        const std::string feed = dnd::rollFeedJson(o.feed);
        feeds[folder] = feed;
        CloudPublishCampaign(folder, o.sheets, feed);
    }
    if (lanSharing) SetGroupFeeds(std::move(feeds));
}

void AddOtherCampaignsTo(std::vector<dnd::PartySheet>& party) {
    for (const auto& [folder, o] : others().list) party.insert(party.end(), o.sheets.begin(), o.sheets.end());
}

std::vector<dnd::Character> OtherCampaignCharacters() {
    std::vector<dnd::Character> out;
    for (const auto& [folder, o] : others().list) out.insert(out.end(), o.characters.begin(), o.characters.end());
    return out;
}

} // namespace MyApp::chars

namespace MyApp {

// Settings > Player links (#469): every campaign's links on or off. Off keeps the links (turning them back on brings
// the same ones back) but nobody can open them: a finished or paused campaign.
void DrawPlayerLinksSettings() {
    struct Row {
        std::string folder;
        bool on = true;
    };
    static std::vector<Row> rows;
    static double readAt = -100;
    const CampaignStore& store = campaigns();
    if (ImGui::GetTime() - readAt > 3) {
        readAt = ImGui::GetTime();
        rows.clear();
        for (const auto& folder : store.campaignFolders)
            if (auto c = dnd::Campaign::open(settings().vaultPath, folder, false))
                rows.push_back({folder, chars::LinksOn(*c)});
    }
    ui::WrapText(palette().textMuted,
                 "Players' links work whichever campaign is open: a campaign that isn't open keeps its sheets, party "
                 "and rolls live (combat, handouts, whispers and the party stash wait until it's opened). Turn a "
                 "campaign's links off when it ends or pauses; turning them back on brings the same links back.");
    if (rows.empty()) {
        ui::WrapText(palette().textMuted, "No campaigns in the vault yet.");
        return;
    }
    const std::string open = store.active() ? store.campaign->folder() : std::string();
    for (auto& row : rows) {
        ImGui::PushID(row.folder.c_str());
        bool on = row.on;
        if (ImGui::Checkbox("##on", &on)) {
            auto c = dnd::Campaign::open(settings().vaultPath, row.folder, false);
            std::string error;
            if (c && c->setProperty("player-links", on ? "on" : "off", &error)) {
                row.on = on;
                if (row.folder == open)
                    chars::state().linksOn = on;
                else if (!on)
                    CloudShutCampaign(row.folder);
                Toast(std::string(on ? "Player links on: " : "Player links off: ") + c->name(), ToastKind::Success);
            } else {
                Toast("Couldn't save the campaign's player links: " + error, ToastKind::Error);
            }
        }
        ImGui::SameLine();
        const std::string name = row.folder.substr(row.folder.find_last_of('/') + 1);
        ui::FitText(name + (row.folder == open ? "  (open)" : "") + (row.on ? "" : "  - links off"));
        ImGui::PopID();
    }
}

} // namespace MyApp

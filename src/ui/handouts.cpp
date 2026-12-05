// Revealed handouts: notes and images the DM reveals to every player or chosen ones. They are
// kept with the campaign (DnD Toolbox/Handouts.json) and listed on the players' pages; Show now
// pops one open on their pages (and on the Player View when everyone sees it).

#include "core/handout.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <ctime>
#include <filesystem>
#include <set>

namespace MyApp {

namespace {

std::vector<dnd::Handout>& list() { return campaigns().handouts; }

bool save() {
    if (!campaigns().active()) return false;
    std::string error;
    if (!campaigns().campaign->saveHandouts(list(), &error)) {
        Toast("Couldn't save the handouts: " + error, ToastKind::Error);
        return false;
    }
    return true;
}

std::string nowText() {
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char buffer[24];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", &local);
    return buffer;
}

void showNow(dnd::Handout& h) {
    h.shown = static_cast<long long>(std::time(nullptr));
    if (h.players.empty()) { // everyone: the table's screen too
        if (!h.image.empty())
            ShowHandout(h.image);
        else
            ShowTextHandout(h.title, h.text);
    } else {
        Toast("Showing " + h.title + " to " + dnd::handoutAudience(h), ToastKind::Info);
    }
}

// Who sees it: Everyone, or ticked characters. True when it changed.
bool audiencePicker(const char* id, std::vector<std::string>& players) {
    bool changed = false;
    ImGui::PushID(id);
    bool everyone = players.empty();
    if (ImGui::RadioButton("Everyone", everyone) && !everyone) {
        players.clear();
        changed = true;
    }
    const auto names = CampaignCharacterNames();
    ImGui::SameLine();
    if (ImGui::RadioButton("Chosen players", !everyone) && everyone && !names.empty()) {
        players = {names.front()};
        changed = true;
    }
    if (!players.empty()) {
        std::set<std::string> chosen(players.begin(), players.end());
        for (const auto& n : names) {
            bool on = chosen.count(n) > 0;
            ImGui::SameLine();
            if (ImGui::Checkbox(n.c_str(), &on)) {
                if (on)
                    chosen.insert(n);
                else if (chosen.size() > 1)
                    chosen.erase(n);
                players.assign(chosen.begin(), chosen.end());
                changed = true;
            }
        }
    }
    if (names.empty()) ImGui::TextColored(palette().textMuted, "No characters in the campaign yet.");
    ImGui::PopID();
    return changed;
}

} // namespace

void DrawNoteRevealControls(const std::string& notePath, const std::string& title, const std::string& safeText) {
    const Palette& p = palette();
    ImGui::SeparatorText(ICON_FA_BOOK_OPEN "  Players' handouts");
    if (!campaigns().active()) {
        ImGui::TextColored(p.textMuted, "Open a campaign to reveal notes to the players' pages.");
        return;
    }
    dnd::Handout* h = dnd::findNoteHandout(list(), notePath);
    if (!h) {
        static std::vector<std::string> players;
        ImGui::TextColored(p.textMuted, "Reveal it to:");
        audiencePicker("new", players);
        const auto reveal = [&](bool now) {
            dnd::Handout made;
            made.id = dnd::newHandoutId();
            made.title = title;
            made.text = safeText;
            made.note = notePath;
            made.players = players;
            made.revealed = nowText();
            list().push_back(made);
            if (now) showNow(list().back());
            if (save()) Toast("Revealed " + title + " to " + dnd::handoutAudience(made), ToastKind::Success);
        };
        if (ui::PrimaryButton(ICON_FA_EYE "  Reveal")) reveal(false);
        ui::Tooltip("It joins the Handouts tab on their pages. DM comments stay hidden.");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_BOLT "  Reveal and show now")) reveal(true);
        ui::Tooltip("Also opens it on their pages right away");
        return;
    }
    ImGui::TextColored(p.success, ICON_FA_EYE "  Revealed %s to %s", h->revealed.c_str(),
                       dnd::handoutAudience(*h).c_str());
    if (audiencePicker("edit", h->players)) save();
    const bool outdated = h->text != safeText || h->title != title;
    if (outdated) {
        ImGui::TextColored(p.warning, ICON_FA_TRIANGLE_EXCLAMATION "  The note changed since it was revealed.");
        if (ui::PrimaryButton(ICON_FA_ROTATE "  Update")) {
            h->text = safeText;
            h->title = title;
            if (save()) Toast("Updated " + title + " for the players", ToastKind::Success);
        }
        ui::Tooltip("Players see the note as it was when revealed until you update it");
        ImGui::SameLine();
    }
    if (ImGui::Button(ICON_FA_BOLT "  Show now")) {
        showNow(*h);
        save();
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_EYE_SLASH "  Hide from players")) {
        const std::string name = h->title;
        list().erase(list().begin() + (h - list().data()));
        if (save()) Toast(name + " is hidden from the players again", ToastKind::Info);
    }
}

void RevealImageHandout(const std::string& absolutePath, bool now) {
    if (!campaigns().active()) {
        Toast("Open a campaign to keep handouts for the players", ToastKind::Warning);
        return;
    }
    for (auto& h : list())
        if (h.image == absolutePath) {
            if (now) showNow(h);
            save();
            return;
        }
    dnd::Handout h;
    h.id = dnd::newHandoutId();
    h.title = std::filesystem::u8path(absolutePath).stem().u8string();
    h.image = absolutePath;
    h.revealed = nowText();
    list().push_back(h);
    if (now) showNow(list().back());
    if (save()) Toast("Added " + h.title + " to the players' handouts", ToastKind::Success);
}

void ShareTextHandout(const std::string& title, const std::string& markdown, const std::string& key, bool now) {
    if (!campaigns().active()) {
        Toast("Open a campaign to keep handouts for the players", ToastKind::Warning);
        return;
    }
    const std::string text = dnd::playerSafeText(markdown);
    for (auto& h : list())
        if (h.note == key) { // shared before: update it
            h.title = title;
            h.text = text;
            h.revealed = nowText();
            if (now) showNow(h);
            if (save()) Toast("Updated " + title + " in the players' handouts", ToastKind::Success);
            return;
        }
    dnd::Handout h;
    h.id = dnd::newHandoutId();
    h.title = title;
    h.text = text;
    h.note = key;
    h.revealed = nowText();
    list().push_back(h);
    if (now) showNow(list().back());
    if (save()) Toast("Added " + title + " to the players' handouts", ToastKind::Success);
}

void DrawRevealedHandouts() {
    const Palette& p = palette();
    ImGui::Spacing();
    ImGui::TextColored(p.textMuted, "Players' handouts (%d)", static_cast<int>(list().size()));
    ui::Tooltip("Notes and images revealed to the players' pages. Reveal a note from its Player handout button.");
    if (list().empty()) {
        ImGui::TextColored(p.textMuted, "None yet: reveal a note from its " ICON_FA_USERS " Player handout button.");
        return;
    }
    int remove = -1;
    for (int i = static_cast<int>(list().size()) - 1; i >= 0; --i) {
        dnd::Handout& h = list()[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        if (ui::IconButton(ICON_FA_BOLT, "Show now: opens it on their pages")) {
            showNow(h);
            save();
        }
        ImGui::SameLine(0, 2);
        if (ui::IconButton(ICON_FA_EYE_SLASH, "Hide from the players")) remove = i;
        ImGui::SameLine();
        ImGui::TextUnformatted(((h.image.empty() ? ICON_FA_FILE_LINES "  " : ICON_FA_IMAGE "  ") + h.title).c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s", dnd::handoutAudience(h).c_str());
        ImGui::PopID();
    }
    if (remove >= 0) {
        list().erase(list().begin() + remove);
        save();
    }
}

std::string HandoutsPageJson(const std::string& character) { return dnd::handoutsPageJson(list(), character); }

std::map<std::string, std::string> HandoutImages() {
    std::map<std::string, std::string> out;
    for (const auto& h : list())
        if (!h.image.empty()) out[h.id] = h.image;
    return out;
}

} // namespace MyApp

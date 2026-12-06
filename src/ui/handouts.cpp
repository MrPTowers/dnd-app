// Revealed handouts: notes and images the DM reveals to every player or chosen ones. They are
// kept with the campaign (DnD Toolbox/Handouts.json) and listed on the players' pages; Show now
// pops one open on their pages (and on the Player View when everyone sees it).

#include "core/handout.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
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
        ui::WrapText(p.textMuted, "Open a campaign to reveal notes to the players' pages.");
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
        ui::WrapText(p.warning, ICON_FA_TRIANGLE_EXCLAMATION "  The note changed since it was revealed.");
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
        ui::WrapText(p.textMuted, "None yet: reveal a note from its " ICON_FA_USERS " Player handout button.");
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

// ---- One character's handouts (the sheet's DM tab) ---------------------------------------------

namespace {
bool isImage(const std::string& path) {
    const std::string ext = dnd::toLower(std::filesystem::u8path(path).extension().u8string());
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".gif" || ext == ".webp" || ext == ".bmp";
}

// Sent to this character only, and opened on their page right away.
void sendTo(const std::string& character, dnd::Handout h) {
    h.id = dnd::newHandoutId();
    h.players = {character};
    h.revealed = nowText();
    list().push_back(std::move(h));
    showNow(list().back());
    if (save()) Toast("Sent " + list().back().title + " to " + character, ToastKind::Success);
}

// The note and image pickers' searches, and the quick handout being written.
struct SendState {
    std::string noteQuery, imageQuery, title, text;
};
SendState& sendState() {
    static SendState st;
    return st;
}

bool sameName(const std::string& a, const std::string& b) { return dnd::toLower(a) == dnd::toLower(b); }
} // namespace

void DrawCharacterHandouts(const std::string& character) {
    if (!campaigns().active()) return;
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    SendState& st = sendState();
    // Send: a vault note, an image from the vault, or a few lines written here.
    if (ImGui::Button(ICON_FA_FILE_LINES "  Send a note")) ImGui::OpenPopup("send_note");
    ui::Tooltip(("A vault note, for " + character + " only (DM comments and DM notes stay hidden)").c_str());
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_IMAGE "  Send an image").x + em);
    if (ImGui::Button(ICON_FA_IMAGE "  Send an image")) ImGui::OpenPopup("send_image");
    ui::Tooltip(("An image from the vault, for " + character + " only").c_str());
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_PEN "  Write one").x + em);
    if (ImGui::Button(ICON_FA_PEN "  Write one")) ImGui::OpenPopup("send_text");
    ui::Tooltip("A secret, a vision, a letter: a few lines for this player only");
    const auto picker = [&](const char* id, std::string& query, bool images) {
        if (!ImGui::BeginPopup(id)) return;
        ImGui::SetNextItemWidth(em * 18);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##q", images ? "Search images..." : "Search notes...", &query);
        const dnd::VaultIndex& vault = vaultStore().index();
        const std::string q = dnd::toLower(dnd::trim(query));
        int shown = 0;
        ImGui::BeginChild("list", ImVec2(em * 18, em * 14));
        if (images) {
            for (const auto& rel : vault.attachments()) {
                if (!isImage(rel) || (!q.empty() && dnd::toLower(rel).find(q) == std::string::npos)) continue;
                if (++shown > 200) break;
                if (ui::FitSelectable(rel)) {
                    dnd::Handout h;
                    h.title = std::filesystem::u8path(rel).stem().u8string();
                    h.image = vault.absolutePath(rel);
                    sendTo(character, h);
                    ImGui::CloseCurrentPopup();
                }
            }
        } else {
            for (const auto& n : vault.notes()) {
                if (!q.empty() && dnd::toLower(n.title).find(q) == std::string::npos) continue;
                if (++shown > 200) break;
                if (ui::FitSelectable(n.title)) {
                    dnd::Handout h;
                    h.title = n.title;
                    h.text = dnd::playerSafeText(vault.text(n.path).value_or(""), n.title);
                    h.note = n.path;
                    sendTo(character, h);
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        if (shown == 0) ImGui::TextColored(p.textMuted, "%s", vault.isOpen() ? "Nothing matches." : "No vault open.");
        ImGui::EndChild();
        ImGui::EndPopup();
    };
    picker("send_note", st.noteQuery, false);
    picker("send_image", st.imageQuery, true);
    if (ImGui::BeginPopup("send_text")) {
        ImGui::SetNextItemWidth(em * 22);
        ImGui::InputTextWithHint("##title", "Title: \"A letter from your sister\"", &st.title);
        ImGui::InputTextMultiline("##text", &st.text, ImVec2(em * 22, em * 8));
        ImGui::BeginDisabled(dnd::trim(st.text).empty());
        if (ui::PrimaryButton(ICON_FA_PAPER_PLANE "  Send")) {
            dnd::Handout h;
            h.title = dnd::trim(st.title).empty() ? std::string("A note from the DM") : dnd::trim(st.title);
            h.text = dnd::playerSafeText(st.text);
            sendTo(character, h);
            st.title.clear();
            st.text.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    // What they see now, newest first.
    ImGui::Spacing();
    int seen = 0, remove = -1;
    for (int i = static_cast<int>(list().size()) - 1; i >= 0; --i) {
        dnd::Handout& h = list()[static_cast<std::size_t>(i)];
        if (!dnd::handoutVisibleTo(h, character)) continue;
        ++seen;
        ImGui::PushID(i);
        if (ui::IconButton(ICON_FA_BOLT, "Show now: opens it on their page")) {
            showNow(h);
            save();
        }
        ImGui::SameLine(0, 2);
        if (ui::IconButton(ICON_FA_EYE_SLASH, ("Hide it from " + character).c_str())) {
            if (h.players.empty()) { // everyone's: everyone else keeps it
                for (const auto& n : CampaignCharacterNames())
                    if (!sameName(n, character)) h.players.push_back(n);
            } else {
                h.players.erase(std::remove_if(h.players.begin(), h.players.end(),
                                               [&](const std::string& n) { return sameName(n, character); }),
                                h.players.end());
            }
            if (h.players.empty()) remove = i;
            save();
        }
        ImGui::SameLine();
        const std::string audience = h.players.empty()       ? "everyone"
                                     : h.players.size() == 1 ? "only them"
                                                             : dnd::handoutAudience(h);
        const float right = ImGui::CalcTextSize(audience.c_str()).x + em;
        ImGui::AlignTextToFramePadding();
        ui::FitText((h.image.empty() ? ICON_FA_FILE_LINES "  " : ICON_FA_IMAGE "  ") + h.title,
                    std::max(em * 4, ImGui::GetContentRegionAvail().x - right));
        ImGui::SameLine();
        ui::FitTextColored(p.textMuted, audience, std::max(em * 2, ImGui::GetContentRegionAvail().x));
        ImGui::PopID();
    }
    if (remove >= 0) {
        list().erase(list().begin() + remove);
        save();
    }
    if (seen == 0) ui::WrapText(p.textMuted, character + " has no handouts yet.");
}

std::string HandoutsPageJson(const std::string& character) { return dnd::handoutsPageJson(list(), character); }

std::map<std::string, std::string> HandoutImages() {
    std::map<std::string, std::string> out;
    for (const auto& h : list())
        if (!h.image.empty()) out[h.id] = h.image;
    return out;
}

} // namespace MyApp

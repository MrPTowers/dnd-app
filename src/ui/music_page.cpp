// Music: a soundboard over the vault's Music note. Moods come from the note's headings (plus
// extra tags on tracks); clicking a track copies its link for the Discord music bot, and each
// mood can shuffle a random track. Tracks can be added, edited and removed (written to the note).

#include "core/music.h"
#include "core/process.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace MyApp {

namespace {

// Looks up a link's title in the background (oEmbed).
struct TitleJob {
    std::atomic<bool> done{false};
    std::mutex mutex;
    std::optional<std::string> title;
};

struct TrackDraft {
    bool open = false;
    int editing = -1; // track index being edited, -1 = adding
    dnd::MusicTrack track;
    std::string tags;       // comma separated
    std::string fetchedFor; // link whose title was fetched (or is being fetched)
    std::shared_ptr<TitleJob> job;
};

struct MusicState {
    int generation = -1;
    std::string notePath;
    std::vector<dnd::MusicTrack> tracks;
    std::vector<dnd::MusicMood> moods;
    int mood = -1;        // selected mood (index into moods)
    int highlighted = -1; // track picked by shuffle
    int lastShuffled = -1;
    TrackDraft draft;
    int removeIndex = -1;
    std::string usageVault;
    bool usageLoaded = false;
    dnd::MusicUsage usage;
    std::string query;         // the search box (#474)
    bool moodRestored = false; // the mood opened last time was picked again
};

MusicState& state() {
    static MusicState s;
    return s;
}

std::string usagePath() { return dnd::userFile("music_usage.json"); }

void ensureUsage(MusicState& s) {
    const std::string& vault = settings().vaultPath;
    if (s.usageLoaded && s.usageVault == vault) return;
    s.usageVault = vault;
    s.usageLoaded = true;
    s.usage = dnd::parseMusicUsage(dnd::readFile(usagePath()).value_or(""), vault);
}

void saveUsage(const MusicState& s) {
    if (s.usageVault.empty()) return;
    const std::string existing = dnd::readFile(usagePath()).value_or("");
    dnd::writeFileAtomic(usagePath(), dnd::serializeMusicUsage(existing, s.usageVault, s.usage));
}

void togglePin(MusicState& s, const std::string& trackName) {
    ensureUsage(s);
    s.usage.togglePin(trackName);
    saveUsage(s);
}

// Out of Frequently used: unpinned and its plays forgotten, so it doesn't come back on its own (#370).
void forgetTrack(MusicState& s, const std::string& trackName) {
    ensureUsage(s);
    s.usage.forget(trackName);
    saveUsage(s);
}

void load(MusicState& s) {
    ensureUsage(s);
    if (!vaultStore().ready()) {
        s.tracks.clear();
        s.moods.clear();
        s.notePath.clear();
        return;
    }
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.generation == WorldViewGeneration()) return;
    s.generation = WorldViewGeneration();
    // Keep the open mood across reloads; on the first load, open the one used last time (#474).
    const std::string selected = s.mood >= 0 && s.mood < static_cast<int>(s.moods.size())
                                     ? dnd::musicMoodKey(s.moods[static_cast<std::size_t>(s.mood)])
                                 : s.moodRestored ? ""
                                                  : s.usage.lastMood;
    s.moodRestored = true;
    s.tracks.clear();
    const dnd::VaultNote* note = dnd::worldNoteCalled(index, CurrentWorldScope(), "Music");
    s.notePath = note ? note->path : "";
    if (note)
        if (const auto text = index.text(note->path)) s.tracks = dnd::parseMusicNote(*text);
    s.moods = dnd::musicMoods(s.tracks);
    s.mood = -1;
    for (std::size_t i = 0; i < s.moods.size(); ++i)
        if (dnd::musicMoodKey(s.moods[i]) == selected) s.mood = static_cast<int>(i);
    s.highlighted = -1;
}

// Opens a mood (-1: none, all tracks) and remembers it for next time (#474).
void selectMood(MusicState& s, int mood) {
    s.mood = mood;
    const std::string key = mood >= 0 && mood < static_cast<int>(s.moods.size())
                                ? dnd::musicMoodKey(s.moods[static_cast<std::size_t>(mood)])
                                : "";
    if (key == s.usage.lastMood) return;
    s.usage.lastMood = key;
    saveUsage(s);
}

std::string lowerText(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Moods to highlight from what's happening: the battle moods in combat, boss moods when a
// legendary creature is in the fight.
bool suggested(const dnd::MusicMood& mood) {
    const dnd::Encounter& e = CurrentEncounter();
    if (e.activeIndex() < 0) return false;
    const std::string group = lowerText(mood.group), name = lowerText(mood.name);
    const bool legendary = std::any_of(e.combatants().begin(), e.combatants().end(), [](const dnd::Combatant& c) {
        return !c.isDefeated() && (c.legendaryActions > 0 || c.legendaryResistances > 0);
    });
    if (name.find("boss") != std::string::npos) return legendary;
    for (const char* word : {"battle", "combat", "fight"})
        if (group.find(word) != std::string::npos || name.find(word) != std::string::npos) return true;
    return false;
}

void copyTrack(const dnd::MusicTrack& t) { CopyMusicTrack(t.name, t.url); }

// What's playing, for the status bar (#472): the last track sent, the mood it came from, and how it was sent.
struct NowPlaying {
    std::string name, url;
    std::string moodKey; // musicMoodKey of the mood it came from ("" = unknown)
    bool played = false; // opened on this PC (else copied for the bot)
};
NowPlaying& nowPlaying() {
    static NowPlaying now;
    return now;
}

// The mood a track was sent from: the open mood when it holds the track, else the first mood that does.
std::string moodOf(const MusicState& s, const std::string& name) {
    const auto holds = [&](const dnd::MusicMood& m) {
        return std::any_of(m.tracks.begin(), m.tracks.end(), [&](std::size_t i) { return s.tracks[i].name == name; });
    };
    if (s.mood >= 0 && s.mood < static_cast<int>(s.moods.size()) && holds(s.moods[static_cast<std::size_t>(s.mood)]))
        return dnd::musicMoodKey(s.moods[static_cast<std::size_t>(s.mood)]);
    for (const auto& m : s.moods)
        if (holds(m)) return dnd::musicMoodKey(m);
    return "";
}

void setNowPlaying(const std::string& name, const std::string& url, bool played) {
    NowPlaying& now = nowPlaying();
    now.name = name;
    now.url = url;
    now.played = played;
    now.moodKey = moodOf(state(), name);
}

int shuffle(MusicState& s, const dnd::MusicMood& mood) {
    if (mood.tracks.empty()) return -1;
    static std::mt19937 rng{std::random_device{}()};
    std::vector<std::size_t> pool = mood.tracks;
    if (pool.size() > 1) // don't pick the same track twice in a row
        pool.erase(std::remove(pool.begin(), pool.end(), static_cast<std::size_t>(s.lastShuffled)), pool.end());
    std::uniform_int_distribution<std::size_t> pick(0, pool.size() - 1);
    const int index = static_cast<int>(pool[pick(rng)]);
    s.lastShuffled = s.highlighted = index;
    copyTrack(s.tracks[static_cast<std::size_t>(index)]);
    return index;
}

// ---- Writing the note ---------------------------------------------------------------------------

// Applies `change` to the note's current text on disk (not the cached index) and saves it.
template <typename Change>
bool editNote(MusicState& s, const char* done, Change change) {
    VaultStore& vault = vaultStore();
    std::string rel = s.notePath.empty() ? "Music.md" : s.notePath;
    const std::string full = vault.index().absolutePath(rel);
    const std::string text = dnd::readFile(full).value_or("---\ntags:\n  - utility\n---\nSong choices\n");
    const std::optional<std::string> updated = change(text);
    if (!updated) {
        Toast("The Music note changed on disk: try again", ToastKind::Warning);
        vault.refreshSoon();
        return false;
    }
    if (!SaveOrToast(full, *updated, "the Music note")) {
        return false;
    }
    vault.refreshSoon();
    Toast(done, ToastKind::Success);
    return true;
}

// The track as it is in `text` now (matched by name and link), so edits use fresh line numbers.
std::optional<dnd::MusicTrack> currentTrack(const std::string& text, const dnd::MusicTrack& t) {
    for (const auto& fresh : dnd::parseMusicNote(text))
        if (fresh.name == t.name && fresh.url == t.url && fresh.group == t.group && fresh.mood == t.mood) return fresh;
    return std::nullopt;
}

std::vector<std::string> splitTags(const std::string& text) {
    std::vector<std::string> tags;
    std::string part;
    for (const char c : text + ",") {
        if (c == ',') {
            if (!dnd::trim(part).empty()) tags.push_back(dnd::trim(part));
            part.clear();
        } else {
            part += c;
        }
    }
    return tags;
}

void openDraft(MusicState& s, int editing) {
    TrackDraft& d = s.draft;
    d = {};
    d.open = true;
    d.editing = editing;
    if (editing >= 0) {
        d.track = s.tracks[static_cast<std::size_t>(editing)];
        for (std::size_t i = 0; i < d.track.tags.size(); ++i) d.tags += (i ? ", " : "") + d.track.tags[i];
        d.fetchedFor = d.track.url;
    } else if (s.mood >= 0) {
        const dnd::MusicMood& m = s.moods[static_cast<std::size_t>(s.mood)];
        if (m.group != "Other") {
            d.track.group = m.group;
            d.track.mood = m.name;
        }
    }
}

void startTitleFetch(TrackDraft& d) {
    const std::string api = dnd::musicOEmbedUrl(d.track.url);
    d.fetchedFor = d.track.url;
    if (api.empty()) return;
    auto job = std::make_shared<TitleJob>();
    d.job = job;
    std::thread([job, api] {
        const std::string temp = dnd::userFile("music_title.json");
        std::optional<std::string> title;
        if (dnd::downloadFile(api, temp).empty())
            if (const auto text = dnd::readFile(temp)) title = dnd::musicOEmbedTitle(*text);
        std::error_code ec;
        std::filesystem::remove(std::filesystem::u8path(temp), ec);
        {
            const std::lock_guard<std::mutex> lock(job->mutex);
            job->title = title;
        }
        job->done = true;
    }).detach();
}

// An input with a dropdown of existing values (shown as `labels` when given). Returns the option picked, or -1.
int suggestInput(const char* label, std::string* value, const std::vector<std::string>& options,
                 const std::vector<std::string>& labels = {}) {
    int picked = -1;
    const float arrow = ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16 - arrow - ImGui::GetStyle().ItemInnerSpacing.x);
    ImGui::InputText((std::string("##") + label).c_str(), value);
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::BeginCombo((std::string("##pick_") + label).c_str(), nullptr, ImGuiComboFlags_NoPreview)) {
        if (options.empty()) ImGui::TextDisabled("None yet: type one");
        for (std::size_t i = 0; i < options.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            const std::string& shown = i < labels.size() ? labels[i] : options[i];
            if (ui::Selectable(shown.c_str(), options[i] == *value)) {
                *value = options[i];
                picked = static_cast<int>(i);
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
    return picked;
}

void DrawTrackDialog(MusicState& s) {
    TrackDraft& d = s.draft;
    if (d.open) {
        ImGui::OpenPopup("Music track");
        d.open = false;
    }
    if (!ImGui::BeginPopupModal("Music track", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const Palette& p = palette();
    dnd::MusicTrack& t = d.track;

    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    if (ImGui::IsWindowAppearing() && d.editing < 0) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("Link", "Spotify or YouTube link", &t.url);
    t.url = dnd::trim(t.url);
    if (!t.url.empty() && t.url != d.fetchedFor && !dnd::musicService(t.url).empty()) startTitleFetch(d);
    if (d.job) {
        if (d.job->done) {
            {
                const std::lock_guard<std::mutex> lock(d.job->mutex);
                if (d.job->title && t.name.empty()) t.name = *d.job->title;
                if (!d.job->title) Toast("Couldn't look up the title: type the name", ToastKind::Info);
            }
            d.job.reset();
        } else {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "Looking up the title...");
        }
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    ImGui::InputText("Name", &t.name);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    ImGui::InputTextWithHint("Description", "When to play it", &t.description);

    // Moods of the group typed; with none (no group yet, or a new one) every mood, as "Group > Mood" (#481).
    std::vector<std::string> groups, moods, moodLabels, moodGroups;
    for (const auto& m : s.moods) {
        if (m.group == "Other") continue;
        if (std::find(groups.begin(), groups.end(), m.group) == groups.end()) groups.push_back(m.group);
        if (m.group == t.group) moods.push_back(m.name);
    }
    if (moods.empty())
        for (const auto& m : s.moods) {
            if (m.group == "Other") continue;
            moods.push_back(m.name);
            moodGroups.push_back(m.group);
            moodLabels.push_back(m.group + "  " ICON_FA_ANGLE_RIGHT "  " + m.name);
        }
    suggestInput("Group", &t.group, groups);
    if (const int pick = suggestInput("Mood", &t.mood, moods, moodLabels);
        pick >= 0 && static_cast<std::size_t>(pick) < moodGroups.size())
        t.group = moodGroups[static_cast<std::size_t>(pick)];
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    ImGui::InputTextWithHint("Tags", "Other moods it fits: tavern, night", &d.tags);
    ImGui::SameLine();
    ui::HelpMarker("Tags put the track in other moods too (a tag that matches no heading becomes its own mood).");

    ImGui::Spacing();
    const bool valid = !t.url.empty() && !dnd::trim(t.name).empty() && !dnd::trim(t.mood).empty();
    if (ui::DialogButtons(d.editing >= 0 ? "Save" : "Add track", valid)) {
        t.name = dnd::trim(t.name);
        t.group = dnd::trim(t.group);
        t.mood = dnd::trim(t.mood);
        t.description = dnd::trim(t.description);
        t.tags = splitTags(d.tags);
        bool ok = false;
        if (d.editing >= 0) {
            const dnd::MusicTrack old = s.tracks[static_cast<std::size_t>(d.editing)];
            ok = editNote(s, "Track saved in the Music note",
                          [&](const std::string& text) -> std::optional<std::string> {
                              const auto fresh = currentTrack(text, old);
                              if (!fresh) return std::nullopt;
                              return dnd::musicNoteWithEdit(text, *fresh, t);
                          });
        } else {
            ok = editNote(s, "Track added to the Music note",
                          [&](const std::string& text) -> std::optional<std::string> {
                              return dnd::musicNoteWithTrack(text, t);
                          });
        }
        if (ok) ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// ---- Drawing ------------------------------------------------------------------------------------

// Lays out fixed-width items in rows: call before each item.
struct Flow {
    float width, x = 0;
    bool first = true;
    void next(float itemWidth) {
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        if (!first && x + spacing + itemWidth <= width) {
            ImGui::SameLine();
            x += spacing + itemWidth;
        } else {
            x = itemWidth;
        }
        first = false;
    }
};

void DrawMoodButton(MusicState& s, std::size_t i, Flow& flow) {
    const Palette& p = palette();
    const dnd::MusicMood& m = s.moods[i];
    const bool selected = s.mood == static_cast<int>(i);
    const bool hint = suggested(m);
    const std::string label = m.name + "  (" + std::to_string(m.tracks.size()) + ")";
    const float shuffleWidth = ImGui::GetFrameHeight() * 1.2f;
    const float w = std::max(ImGui::GetFontSize() * 7.0f,
                             ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().FramePadding.x * 2) +
                    shuffleWidth;
    const float h = ImGui::GetFrameHeight() * 1.6f;
    flow.next(w);
    ImGui::PushID(static_cast<int>(i));
    ImGui::BeginGroup();
    ImGui::PushStyleColor(ImGuiCol_Button, selected ? p.accent : ui::WithAlpha(p.accent, hint ? 0.35f : 0.12f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::WithAlpha(p.accent, selected ? 0.9f : 0.45f));
    ImGui::PushStyleColor(ImGuiCol_Text, selected ? p.background : p.text);
    if (hint) ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 2.0f);
    ImGui::PushStyleColor(ImGuiCol_Border, p.accent);
    if (ui::Button(label.c_str(), ImVec2(w - shuffleWidth - ImGui::GetStyle().ItemInnerSpacing.x, h))) {
        selectMood(s, selected ? -1 : static_cast<int>(i));
        s.highlighted = -1;
    }
    ImGui::PopStyleColor();
    if (hint) ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    if (hint) ui::Tooltip("Suggested: an encounter is running");
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
    if (ui::Button(ICON_FA_SHUFFLE, ImVec2(shuffleWidth, h))) {
        selectMood(s, static_cast<int>(i));
        shuffle(s, m);
    }
    ui::Tooltip(("Copy a random " + m.name + " track").c_str());
    ImGui::EndGroup();
    ImGui::PopID();
}

void DrawTrackCard(MusicState& s, std::size_t index, Flow& flow, float cardWidth, bool showMood = false) {
    const Palette& p = palette();
    const dnd::MusicTrack& t = s.tracks[index];
    const float h = ImGui::GetFontSize() * 4.6f;
    flow.next(cardWidth);
    ImGui::PushID(static_cast<int>(index));
    ImGui::BeginGroup();
    const ImVec2 min = ImGui::GetCursorScreenPos();
    ImGui::SetNextItemAllowOverlap();
    const bool clicked = ImGui::InvisibleButton("##card", ImVec2(cardWidth, h));
    const bool hovered = ImGui::IsItemHovered();
    const float pad = ImGui::GetFontSize() * 0.6f;
    const float starSize = ImGui::GetFontSize() * 1.25f;
    const ImVec2 max(min.x + cardWidth, min.y + h);
    const ImVec2 starMin(max.x - starSize - pad * 0.6f, min.y + pad * 0.55f);
    const ImVec2 starMax(starMin.x + starSize, starMin.y + starSize);
    // ▶ beside the star: open the track on this PC (#473).
    const ImVec2 playMin(starMin.x - starSize - pad * 0.3f, starMin.y), playMax(playMin.x + starSize, starMax.y);
    const bool pinned = s.usage.isPinned(t.name);
    const int plays = s.usage.playCount(t.name);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool lit = s.highlighted == static_cast<int>(index);
    dl->AddRectFilled(min, max, ImGui::GetColorU32(hovered ? p.surfaceRaised : p.surface), ds::kRadiusMd);
    dl->AddRect(min, max, ImGui::GetColorU32(lit ? p.accent : p.border), ds::kRadiusMd, 0, lit ? 2.0f : 1.0f);
    const std::string service = dnd::musicService(t.url);
    const char* icon = service == "youtube" ? ICON_FA_CIRCLE_PLAY : ICON_FA_MUSIC;
    dl->AddText(ImVec2(min.x + pad, min.y + pad), ImGui::GetColorU32(p.accent), icon);
    const float textX = min.x + pad * 1.7f + ImGui::CalcTextSize(icon).x;
    const float nameMaxX = std::max(textX, playMin.x - pad * 0.5f);
    const float lineMaxX = std::max(textX, max.x - pad);
    ui::DrawFittedText(dl, ImVec2(textX, min.y + pad), nameMaxX, ImGui::GetColorU32(p.text), t.name.c_str());
    if (!t.description.empty()) {
        ui::DrawFittedText(dl, ImVec2(textX, min.y + pad + ImGui::GetTextLineHeightWithSpacing()), lineMaxX,
                           ImGui::GetColorU32(p.textMuted), t.description.c_str());
    }
    std::string footer;
    if (showMood) {
        footer = t.heading.empty() ? t.mood : t.heading;
        if (plays > 0) footer += "  \xc2\xb7  " + std::to_string(plays) + (plays == 1 ? " play" : " plays");
    } else {
        for (const auto& tag : t.tags) footer += (footer.empty() ? "" : "  ") + ("#" + tag);
    }
    if (!footer.empty()) {
        ui::DrawFittedText(dl, ImVec2(textX, max.y - pad - ImGui::GetTextLineHeight()), lineMaxX,
                           ImGui::GetColorU32(p.info), footer.c_str());
    }
    if (clicked) {
        s.highlighted = static_cast<int>(index);
        copyTrack(t);
    }
    if (hovered) {
        const std::string moodLine = t.heading.empty() ? t.mood : t.heading;
        ui::ShowTooltip((t.name + (moodLine.empty() ? "" : " (" + moodLine + ")") +
                         (t.description.empty() ? "" : "\n" + t.description) +
                         (plays > 0 ? "\nPlayed " + std::to_string(plays) + (plays == 1 ? " time" : " times") : "") +
                         "\nClick: copy for the Discord bot\n" ICON_FA_PLAY
                         ": play it on this PC\nRight-click: pin, edit, "
                         "remove" +
                         std::string(showMood ? " (from Frequently used or the note)" : ""))
                            .c_str());
    }
    if (ImGui::BeginPopupContextItem("##track_menu")) {
        if (ImGui::MenuItem(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  Open", service == "youtube"   ? "YouTube"
                                                                         : service == "spotify" ? "Spotify"
                                                                                                : nullptr)) {
            PlayMusicTrack(t.name, t.url);
        }
        if (ImGui::MenuItem(ICON_FA_LINK "  Copy for the bot")) copyTrack(t);
        if (ImGui::MenuItem(pinned ? ICON_FA_STAR "  Unpin" : ICON_FA_STAR "  Pin")) togglePin(s, t.name);
        if (showMood && ImGui::MenuItem(ICON_FA_XMARK "  Remove from Frequently used")) forgetTrack(s, t.name);
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_FA_PEN "  Edit...")) openDraft(s, static_cast<int>(index));
        if (ImGui::MenuItem(ICON_FA_TRASH "  Remove")) s.removeIndex = static_cast<int>(index);
        ImGui::EndPopup();
    }

    ImGui::SetCursorScreenPos(playMin);
    if (ImGui::InvisibleButton("##play", ImVec2(starSize, starSize))) {
        s.highlighted = static_cast<int>(index);
        PlayMusicTrack(t.name, t.url);
    }
    const bool playHovered = ImGui::IsItemHovered();
    const float playEase = ui::Ease(ImGui::GetItemID(), playHovered ? 1.0f : 0.0f);
    ui::DrawCenteredIcon(ICON_FA_PLAY, playMin, playMax,
                         ImGui::GetColorU32(ui::Mix(ui::WithAlpha(p.textMuted, 0.6f), p.accent, playEase)));
    if (playHovered)
        ui::ShowTooltip(("Play on this PC (opens " +
                         std::string(service == "youtube"   ? "YouTube"
                                     : service == "spotify" ? "Spotify"
                                                            : "the link") +
                         ")")
                            .c_str());

    ImGui::SetCursorScreenPos(starMin);
    if (ImGui::InvisibleButton("##star", ImVec2(starSize, starSize))) togglePin(s, t.name);
    const bool starHovered = ImGui::IsItemHovered();
    const float starEase = ui::Ease(ImGui::GetItemID(), (pinned || starHovered) ? 1.0f : 0.0f);
    const ImVec4 starColor = ui::Mix(ui::WithAlpha(p.textMuted, 0.45f), p.accent, starEase);
    ui::DrawCenteredIcon(ICON_FA_STAR, starMin, starMax, ImGui::GetColorU32(starColor));
    if (starHovered) ui::ShowTooltip(pinned ? "Unpin from Frequently used" : "Pin to Frequently used");
    ImGui::EndGroup();

    ImGui::PopID();
}

} // namespace

void CopyMusicTrack(const std::string& name, const std::string& url) {
    setNowPlaying(name, url, false);
    const std::string command = dnd::trim(settings().musicBotCommand);
    ImGui::SetClipboardText(dnd::musicCopyText(command, url).c_str());
    RecordMusicPlay(name);
    Toast(command.empty() ? ICON_FA_LINK "  Copied the link for " + name
                          : ICON_FA_LINK "  Copied " + command + " " + name + ": paste it in Discord",
          ToastKind::Success);
}

void PlayMusicTrack(const std::string& name, const std::string& url) {
    if (OpenExternal(url)) {
        setNowPlaying(name, url, true);
        RecordMusicPlay(name);
    } else
        Toast("Couldn't open the link", ToastKind::Error);
}

bool NowPlayingActive() { return !nowPlaying().name.empty(); }

namespace {
// Sends a track the way the last one went (copied for the bot, or played here), keeping the mood it came from.
void sendTrack(MusicState& s, std::size_t index, const std::string& moodKey) {
    const dnd::MusicTrack& t = s.tracks[index];
    if (nowPlaying().played)
        PlayMusicTrack(t.name, t.url);
    else
        CopyMusicTrack(t.name, t.url);
    if (!moodKey.empty()) nowPlaying().moodKey = moodKey;
    s.highlighted = static_cast<int>(index);
}

// A random track of the mood with this key (not the one playing now). Looked up at click time: the note may have
// changed since the toast went up.
void sendFromMood(const std::string& moodKey) {
    MusicState& s = state();
    load(s);
    for (const auto& m : s.moods) {
        if (dnd::musicMoodKey(m) != moodKey) continue;
        std::vector<std::size_t> pool;
        for (const std::size_t i : m.tracks)
            if (s.tracks[i].name != nowPlaying().name) pool.push_back(i);
        if (pool.empty()) pool = m.tracks;
        if (pool.empty()) return;
        static std::mt19937 rng{std::random_device{}()};
        sendTrack(s, pool[std::uniform_int_distribution<std::size_t>(0, pool.size() - 1)(rng)], moodKey);
        return;
    }
    Toast("That mood isn't in the Music note any more", ToastKind::Warning);
}

std::string sendLabel(bool oneTrack) {
    if (nowPlaying().played) return oneTrack ? "Play it" : "Play one";
    return oneTrack ? "Copy it" : "Copy one";
}

void offerMood(const std::string& why, const dnd::MusicMood& mood) {
    const std::string key = dnd::musicMoodKey(mood);
    Toast(
        std::string(ICON_FA_MUSIC "  ") + why + ": " + key + "?", ToastKind::Info, [key] { sendFromMood(key); },
        sendLabel(false));
}
} // namespace

void TickMusicCues() {
    // Combat: battle music when it starts (boss music if a legendary creature is in it); boss music once per fight
    // when a legendary creature joins later.
    static bool inCombat = false, bossOffered = false;
    const dnd::Encounter& e = CurrentEncounter();
    const bool active = e.activeIndex() >= 0;
    if (!active) {
        inCombat = bossOffered = false;
        return;
    }
    if (!vaultStore().ready()) return; // wait for the Music note (a fight restored at start is offered once it's in)
    const bool legendary = std::any_of(e.combatants().begin(), e.combatants().end(), [](const dnd::Combatant& c) {
        return !c.isDefeated() && (c.legendaryActions > 0 || c.legendaryResistances > 0);
    });
    const bool starting = !inCombat;
    inCombat = true;
    if (!starting && (bossOffered || !legendary)) return;
    MusicState& s = state();
    load(s);
    if (legendary && !bossOffered) {
        bossOffered = true;
        if (const int boss = dnd::combatMusicMood(s.moods, true); boss >= 0) {
            offerMood(starting ? "Combat with a legendary foe" : "A legendary foe joined",
                      s.moods[static_cast<std::size_t>(boss)]);
            return;
        }
    }
    if (starting)
        if (const int battle = dnd::combatMusicMood(s.moods, false); battle >= 0)
            offerMood("Combat started", s.moods[static_cast<std::size_t>(battle)]);
}

void CueSceneMusic(const std::string& sceneTitle, const std::string& music, const std::string& ambience) {
    if (!vaultStore().ready()) return;
    MusicState& s = state();
    load(s);
    // What the scene names: a track or a mood from the Music note, and an ambience preset (#476). One toast, one
    // click for both.
    const dnd::MusicCue cue = dnd::trim(music).empty() ? dnd::MusicCue{} : dnd::findMusicCue(s.tracks, s.moods, music);
    std::string preset;
    for (const auto& name : AmbiencePresetNames())
        if (dnd::toLower(name) == dnd::toLower(dnd::trim(ambience))) preset = name;
    std::string what, label;
    std::function<void()> sendMusic;
    if (cue.track >= 0) {
        const std::string name = s.tracks[static_cast<std::size_t>(cue.track)].name;
        what = name;
        label = sendLabel(true);
        sendMusic = [name] {
            MusicState& st = state();
            load(st);
            for (std::size_t i = 0; i < st.tracks.size(); ++i)
                if (st.tracks[i].name == name) return sendTrack(st, i, moodOf(st, name));
        };
    } else if (cue.mood >= 0) {
        const std::string key = dnd::musicMoodKey(s.moods[static_cast<std::size_t>(cue.mood)]);
        what = key;
        label = sendLabel(false);
        sendMusic = [key] { sendFromMood(key); };
    }
    if (!sendMusic && preset.empty()) return;
    if (!preset.empty()) {
        what += (what.empty() ? "" : " + ") + preset + " ambience";
        label = sendMusic ? label + " + ambience" : "Fade it in";
    }
    Toast(
        std::string(sendMusic ? ICON_FA_MUSIC "  " : ICON_FA_CLOUD_RAIN "  ") + sceneTitle + ": " + what + "?",
        ToastKind::Info,
        [sendMusic, preset] {
            if (sendMusic) sendMusic();
            if (!preset.empty()) StartAmbiencePreset(preset);
        },
        label);
}

void ShowNowPlayingForScreenshot(const std::string& trackName) {
    MusicState& s = state();
    load(s);
    for (const auto& t : s.tracks)
        if (t.name == trackName) setNowPlaying(t.name, t.url, false);
}

void DrawNowPlaying(float maxWidth) {
    NowPlaying& now = nowPlaying();
    if (now.name.empty()) return;
    MusicState& s = state();
    load(s); // the tracks, even when the Music tab hasn't been open (a scene sent the track)
    const Palette& p = palette();
    const dnd::MusicMood* mood = nullptr;
    for (const auto& m : s.moods)
        if (!now.moodKey.empty() && dnd::musicMoodKey(m) == now.moodKey) mood = &m;
    // Another track of the mood, sent the same way as this one; Next goes in note order, Shuffle at random.
    const auto send = [&](std::size_t index) {
        const dnd::MusicTrack& t = s.tracks[index];
        const std::string key = now.moodKey;
        if (now.played)
            PlayMusicTrack(t.name, t.url);
        else
            CopyMusicTrack(t.name, t.url);
        now.moodKey = key; // stay in the mood it was moving through
        s.highlighted = static_cast<int>(index);
    };
    ImGui::PushID("now_playing");
    ImGui::BeginGroup();
    const ImGuiID buttonsKey = ui::MeasureKey("np_buttons");
    const float buttons = ui::MeasuredWidth(buttonsKey, ImGui::GetFontSize() * 4);
    const std::string label = std::string(now.played ? ICON_FA_PLAY : ICON_FA_MUSIC) + "  " + now.name +
                              (now.moodKey.empty() ? "" : "  \xc2\xb7  " + now.moodKey);
    ui::FitTextColored(p.accent, label, std::max(ImGui::GetFontSize() * 4, maxWidth - buttons - 6.0f));
    ui::Tooltip((std::string(now.played ? "Playing on this PC: " : "Sent to the music bot: ") + now.name +
                 (now.moodKey.empty() ? "" : " (" + now.moodKey + ")"))
                    .c_str());
    ImGui::SameLine(0, 6);
    ui::BeginMeasured();
    if (mood && mood->tracks.size() > 1) {
        if (ui::SmallIconButton(ICON_FA_FORWARD_STEP, "##next")) {
            std::size_t at = 0;
            for (std::size_t k = 0; k < mood->tracks.size(); ++k)
                if (s.tracks[mood->tracks[k]].name == now.name) at = k;
            send(mood->tracks[(at + 1) % mood->tracks.size()]);
        }
        ui::Tooltip(("Next " + mood->name + " track (" + (now.played ? "plays it here" : "copies it for the bot") + ")")
                        .c_str());
        ImGui::SameLine(0, 2);
        if (ui::SmallIconButton(ICON_FA_SHUFFLE, "##shuffle")) {
            std::vector<std::size_t> pool;
            for (const std::size_t i : mood->tracks)
                if (s.tracks[i].name != now.name) pool.push_back(i);
            static std::mt19937 rng{std::random_device{}()};
            if (!pool.empty()) send(pool[std::uniform_int_distribution<std::size_t>(0, pool.size() - 1)(rng)]);
        }
        ui::Tooltip(("A random " + mood->name + " track").c_str());
        ImGui::SameLine(0, 2);
    }
    if (ui::SmallIconButton(ICON_FA_XMARK, "##clear")) now = NowPlaying{};
    ui::Tooltip("Clear Now playing (the music itself plays on in Discord or the player)");
    ui::EndMeasured(buttonsKey);
    ImGui::EndGroup();
    ImGui::PopID();
}

void RecordMusicPlay(const std::string& trackName) {
    MusicState& s = state();
    ensureUsage(s);
    if (s.usageVault.empty() || trackName.empty()) return;
    s.usage.recordPlay(trackName);
    saveUsage(s);
}

void DrawMusicPage(ToolContext& /*ctx*/) {
    MusicState& s = state();
    const Palette& p = palette();
    if (!vaultStore().ready()) {
        ui::EmptyState(ICON_FA_MUSIC, "Connect your vault to use the tracks in your Music note.");
        return;
    }
    load(s);

    if (ui::PrimaryButton(ICON_FA_PLUS "  Add track")) openDraft(s, -1);
    if (!s.tracks.empty()) { // search every track (#474)
        const float searchWidth = ImGui::GetFontSize() * 16;
        ui::FlowSameLine(searchWidth);
        ui::SearchBox("##music_search", s.query, "Search tracks, moods, tags...", searchWidth);
    }
    ui::WrapText(p.textMuted, settings().musicBotCommand.empty()
                                  ? "Click a track to copy its link for the music bot (set the bot's command in "
                                    "Settings to copy it ready to paste); " ICON_FA_PLAY " plays it on this PC."
                                  : "Click a track to copy \"" + dnd::trim(settings().musicBotCommand) +
                                        " <link>\" for the music bot; " ICON_FA_PLAY " plays it on this PC.");
    DrawTrackDialog(s);
    if (s.removeIndex >= 0 && s.removeIndex < static_cast<int>(s.tracks.size())) {
        const dnd::MusicTrack t = s.tracks[static_cast<std::size_t>(s.removeIndex)];
        s.removeIndex = -1;
        ui::RequestConfirm("Remove " + t.name + "?", "It's taken out of your Music note.", "Remove", [t] {
            editNote(state(), "Track removed from the Music note",
                     [&](const std::string& text) -> std::optional<std::string> {
                         const auto fresh = currentTrack(text, t);
                         if (!fresh) return std::nullopt;
                         return dnd::musicNoteWithout(text, *fresh);
                     });
        });
    }

    DrawAmbienceSection(ImGui::GetContentRegionAvail().x); // local sound files (#338), above the tracks

    if (s.tracks.empty()) {
        ImGui::Spacing();
        ui::EmptyState(ICON_FA_MUSIC, "No tracks yet. Add one, or write a note called \"Music\" with headings for "
                                      "moods and numbered \"Name: description\" items with their link below.");
        return;
    }

    const float width = ImGui::GetContentRegionAvail().x;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int columns = std::max(1, static_cast<int>((width + spacing) / (ImGui::GetFontSize() * 17.0f + spacing)));
    const float cardWidth = (width - spacing * static_cast<float>(columns - 1)) / static_cast<float>(columns) - 1.0f;

    // Searching: the matches, best first, in place of the moods.
    if (!dnd::trim(s.query).empty()) {
        const std::vector<std::size_t> found = dnd::searchMusicTracks(s.tracks, s.query);
        ImGui::Spacing();
        ui::SectionLabel((std::to_string(found.size()) + (found.size() == 1 ? " track" : " tracks")).c_str());
        if (found.empty())
            ui::WrapText(p.textMuted, "No track matches. Search looks in names, descriptions, moods and tags.");
        ImGui::PushID("search");
        Flow searchFlow{width};
        for (const std::size_t index : found) DrawTrackCard(s, index, searchFlow, cardWidth, true);
        ImGui::PopID();
        return;
    }

    // Frequently used tracks (pinned first, then most played).
    const std::vector<std::size_t> frequent = dnd::frequentMusicTracks(s.tracks, s.usage, 8);
    if (!frequent.empty()) {
        ImGui::Spacing();
        ui::SectionLabel("Frequently used");
        ImGui::PushID("frequent");
        Flow freqFlow{width};
        for (const std::size_t index : frequent) DrawTrackCard(s, index, freqFlow, cardWidth, true);
        ImGui::PopID();
        ImGui::Spacing();
        ImGui::Separator();
    }

    // Mood buttons, grouped by top heading.
    std::vector<std::string> groups;
    for (const auto& m : s.moods)
        if (std::find(groups.begin(), groups.end(), m.group) == groups.end()) groups.push_back(m.group);
    for (const auto& group : groups) {
        ImGui::Spacing();
        ui::SectionLabel(group.empty() ? "Moods" : group.c_str());
        Flow flow{width};
        for (std::size_t i = 0; i < s.moods.size(); ++i)
            if (s.moods[i].group == group) DrawMoodButton(s, i, flow);
    }

    // The selected mood's tracks.
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (s.mood < 0 || s.mood >= static_cast<int>(s.moods.size())) { // no mood open: every track, with its mood
        ui::SectionLabel(("All tracks (" + std::to_string(s.tracks.size()) + ")").c_str());
        ImGui::PushID("all_tracks");
        Flow allFlow{width};
        for (std::size_t index = 0; index < s.tracks.size(); ++index) DrawTrackCard(s, index, allFlow, cardWidth, true);
        ImGui::PopID();
        return;
    }
    const dnd::MusicMood& mood = s.moods[static_cast<std::size_t>(s.mood)];
    ui::SectionLabel((mood.group.empty() ? mood.name : mood.group + " / " + mood.name).c_str());
    ImGui::PushID("mood_tracks");
    Flow flow{width};
    for (const std::size_t index : mood.tracks) DrawTrackCard(s, index, flow, cardWidth, false);
    ImGui::PopID();
}

} // namespace MyApp

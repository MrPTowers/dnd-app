// Characters page: the campaign's characters on the left, the open character's sheet on the right
// (header with HP, AC, scores, saves and skills; tabs for actions, spells, inventory, features and
// notes). Everything is editable; changes are saved to the character file shortly after.
// This file: the page itself, loading and saving, the character list, new characters, the per-frame tick
// and the functions other pages call. The tabs and panels are in the other characters_*.cpp files.

#include "ui/characters_page_internal.h"

#include "core/campaign_stats.h"
#include "core/ddb_import.h"
#include "core/log.h"
#include "core/own_background.h"
#include "core/process.h"
#include "core/reports.h"
#include "core/statblock.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/cloud_sync.h"
#include "ui/ddb_import_dialog.h"
#include "ui/fonts.h"
#include "ui/markdown_view.h"
#include "ui/monsters.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <functional>
#include <thread>

namespace MyApp::chars {

// A feature's text (markdown: bold, lists and tables from the imports and the 5etools data).
void DrawFeatureText(const std::string& text) {
    MarkdownContext md;
    RenderMarkdown(text, md);
}

SheetState& state() {
    static SheetState s;
    return s;
}

std::string signedText(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }

void reload(SheetState& s) {
    CampaignStore& store = campaigns();
    s.generation = store.generation;
    s.characters = store.active() ? store.campaign->loadCharacters() : std::vector<dnd::Character>{};
    for (auto& c : s.characters) c.snapshots = dnd::listSnapshots(c); // for the snapshot lists and the pages
    s.xpLeveling = store.active() && dnd::toLower(dnd::trim(store.campaign->property("leveling"))) == "xp";
    s.encumbrance = store.active() && dnd::toLower(dnd::trim(store.campaign->property("encumbrance"))) == "on";
    s.critDouble = store.active() && dnd::toLower(dnd::trim(store.campaign->property("crit"))) == "double";
    s.linksOn = !store.active() || LinksOn(*store.campaign);
    s.stamps.clear();
    for (const auto& c : s.characters) {
        s.stamps.push_back(dnd::fileStamp(c.file));
        s.levelsAtStart.emplace(c.name, c.level()); // the first time only
    }
    if (!s.characters.empty() &&
        std::none_of(s.characters.begin(), s.characters.end(), [&s](const auto& c) { return c.name == s.selected; }))
        s.selected = s.characters.front().name;
    loadInvite(s);
}

std::shared_ptr<PortraitJobs> portraitJobs() {
    static const auto jobs = std::make_shared<PortraitJobs>(); // shared: a download may outlive the page
    return jobs;
}

void downloadPortrait(const std::shared_ptr<PortraitJobs>& jobs, const std::string& url,
                      const std::filesystem::path& folder, const std::string& file) {
    std::thread([jobs, url, folder, file] {
        const std::filesystem::path target = folder / std::filesystem::u8path(file);
        const std::string part = target.u8string() + ".part";
        std::string error = dnd::downloadFile(dnd::portraitDownloadUrl(url), part);
        std::error_code ec;
        if (error.empty()) {
            std::filesystem::rename(std::filesystem::u8path(part), target, ec);
            if (ec) error = ec.message();
        }
        if (!error.empty()) dnd::log::warning("Couldn't download a portrait: " + error);
        const std::lock_guard<std::mutex> lock(jobs->mutex);
        jobs->finished.emplace_back(url, error.empty() ? file : "");
    }).detach();
}

void markDirty(SheetState& s) {
    s.dirty = true;
    s.dirtyAt = ImGui::GetTime();
}

void saveNow(SheetState& s, dnd::Character& c, std::size_t index, bool select) {
    std::string error;
    if (campaigns().campaign->saveCharacter(c, s.stamps[index], true, &error) != dnd::SaveResult::Saved) {
        Toast("Couldn't save " + c.name + ": " + error, ToastKind::Error);
        return;
    }
    if (select) s.selected = c.name; // follows a rename
    s.dirty = false;
    campaigns().reload(); // the party card and encounter tracker see the change
    s.generation = campaigns().generation;
}

// Starts downloads for web portraits and points the characters at the files once they're in.
void downloadPortraits(SheetState& s) {
    const auto jobs = portraitJobs();
    std::vector<std::pair<std::string, std::string>> finished;
    {
        const std::lock_guard<std::mutex> lock(jobs->mutex);
        for (const auto& c : s.characters)
            if (dnd::isWebPortrait(c.portrait) && !c.file.empty() && jobs->started.insert(c.portrait).second)
                downloadPortrait(jobs, c.portrait, std::filesystem::u8path(c.file).parent_path(),
                                 dnd::portraitFileFor(c.name, c.portrait));
        if (!s.dirty) finished.swap(jobs->finished); // saving below would drop the DM's pending edit
    }
    for (const auto& [url, file] : finished) {
        if (file.empty()) continue;
        for (std::size_t i = 0; i < s.characters.size(); ++i)
            if (s.characters[i].portrait == url) {
                s.characters[i].portrait = file;
                saveNow(s, s.characters[i], i, false);
            }
    }
}

// The DM's chosen image, copied next to the character files.
void takePortraitPick(SheetState& s) {
    std::string picked;
    if (!s.portraitPicker.done(picked) || picked.empty()) return;
    for (auto& c : s.characters) {
        if (c.name != s.portraitFor || c.file.empty()) continue;
        const std::filesystem::path from = std::filesystem::u8path(picked);
        const std::string file = dnd::portraitFileFor(c.name, from.filename().u8string());
        const std::filesystem::path to = std::filesystem::u8path(c.file).parent_path() / std::filesystem::u8path(file);
        std::error_code ec;
        std::filesystem::create_directories(to.parent_path(), ec);
        std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            Toast("Couldn't copy the image: " + ec.message(), ToastKind::Error);
            return;
        }
        c.portrait = file;
        markDirty(s);
    }
}

// A roll for the character. From the player's page (`playerRolls` set) it's always rolled in the
// app, so the result can go back to the page, and it's added to the combat log; then it returns the result.
std::optional<dnd::DiceRollResult> roll(const dnd::Character& c, const std::string& what, const std::string& rawFormula,
                                        std::vector<std::string>* playerRolls, bool effects) {
    // Bless, Bane, advantage from effects (not for a companion's rolls)
    const std::string formula = effects ? dnd::withEffects(c, what, rawFormula) : rawFormula;
    if (!playerRolls) {
        const std::string note = formula.rfind("2d20kh1", 0) == 0   ? " (advantage)"
                                 : formula.rfind("2d20kl1", 0) == 0 ? " (disadvantage)"
                                                                    : "";
        RollToHistory(formula, kPage, RollTarget::Default, c.name + ": " + what + note);
        return std::nullopt;
    }
    const std::string label = what.empty() ? formula : what;
    dnd::DiceRollResult rolled;
    const std::string result = RollInApp(formula, kPage, c.name + ": " + label, &rolled);
    if (result.empty()) return std::nullopt;
    playerRolls->push_back(label + ": " + result);
    LogCombatEvent(c.name + ": " + label + " " + result);
    return rolled;
}

std::string upper(std::string text) {
    for (auto& ch : text) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return text;
}

// A d20 roll: Shift-click rolls with advantage, Ctrl-click with disadvantage.
std::string d20(int bonus) {
    const ImGuiIO& io = ImGui::GetIO();
    const char* dice = io.KeyShift ? "2d20kh1" : io.KeyCtrl ? "2d20kl1" : "1d20";
    bonus -= state().d20Penalty;
    return dice + (bonus != 0 ? signedText(bonus) : std::string());
}

NewCharacterForm& newForm() {
    static NewCharacterForm f;
    return f;
}

void newCharacter(SheetState& /*s*/) {
    NewCharacterForm& f = newForm();
    const NewCharacterForm defaults;
    f = defaults;
    f.open = true;
}

void createCharacter(SheetState& s, const NewCharacterForm& f) {
    dnd::Character c;
    const bool builder = f.mode == 0;
    int n = 1;
    const std::string base = dnd::trim(f.name).empty() ? std::string("New Character") : dnd::trim(f.name);
    do {
        c.name = base + (n > 1 ? " " + std::to_string(n) : std::string());
        ++n;
    } while (std::any_of(s.characters.begin(), s.characters.end(),
                         [&c](const auto& other) { return other.name == c.name; }));
    c.player = dnd::trim(f.player);
    c.edition = f.edition;
    if (builder) { // the player makes it on their page
        c.buildState = "building";
        c.playerToken = dnd::newPlayerToken();
        nlohmann::json rules{{"level", f.level},
                             {"methods", nlohmann::json::array()},
                             {"books", f.books == 1 ? "core" : "all"},
                             {"worldHomebrew", f.worldHomebrew},
                             {"otherHomebrew", f.otherHomebrew}};
        for (std::size_t i = 0; i < dnd::builderMethods().size(); ++i)
            if (f.methods[i]) rules["methods"].push_back(dnd::builderMethods()[i]);
        c.buildRules = rules.dump();
    } else {
        c.classes = {{"Fighter", "", 1, 10, 0}};
    }
    dnd::FileStamp stamp;
    std::string error;
    if (campaigns().campaign->saveCharacter(c, stamp, true, &error) == dnd::SaveResult::Saved) {
        campaigns().reload();
        reload(s);
        s.selected = c.name;
        s.editing = !builder;
        if (!f.joinRequest.empty() && dnd::acceptJoinRequest(s.invite, f.joinRequest, c.playerToken)) {
            saveInvite(s);
            Toast(c.player + " can build their character now", ToastKind::Success);
        }
        AskForPcNote(c.name);
    } else {
        Toast("Couldn't create the character: " + error, ToastKind::Error);
    }
}

// ---- List ------------------------------------------------------------------------------------

void DrawList(SheetState& s) {
    const Palette& p = palette();
    if (ui::FitSelectable(ICON_FA_USERS "  Party overview", s.partyView, 0, ImVec2(0, ImGui::GetFontSize() * 1.6f)))
        s.partyView = true;
    ImGui::Separator();
    for (const auto& c : s.characters) {
        const bool open = !s.partyView && c.name == s.selected;
        const std::string label = "##char" + c.name;
        if (ui::Selectable(label.c_str(), open, 0, ImVec2(0, ImGui::GetFontSize() * 2.8f))) {
            s.selected = c.name;
            s.editing = false;
            s.partyView = false;
        }
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        // Name and AC on the first row, the class line below; both end in "..." when the list is narrow.
        const float em = ImGui::GetFontSize();
        const std::string ac = ICON_FA_SHIELD_HALVED " " + std::to_string(c.armorClass);
        const float acWidth = ImGui::CalcTextSize(ac.c_str()).x;
        draw->AddText(ImVec2(max.x - acWidth - 8, min.y + 2), ImGui::GetColorU32(p.textMuted), ac.c_str());
        ui::DrawFittedText(draw, ImVec2(min.x + 6, min.y + 2), max.x - acWidth - 8 - em * 0.5f,
                           ImGui::GetColorU32(p.text), c.name.c_str());
        const std::string line = c.buildState == "building"  ? ICON_FA_HAMMER " Being built"
                                 : c.buildState == "pending" ? ICON_FA_HOURGLASS_HALF " Waiting for your approval"
                                                             : c.classLine();
        ui::DrawFittedText(draw, ImVec2(min.x + 6, min.y + em * 1.15f), max.x - 8,
                           ImGui::GetColorU32(c.buildState.empty() ? p.textMuted : p.warning), line.c_str());
        // A thin HP bar along the bottom.
        const float fraction = std::clamp(static_cast<float>(c.hp) / static_cast<float>(c.currentMaxHp()), 0.0f, 1.0f);
        const ImVec4 hpColor = fraction > 0.5f ? p.success : fraction > 0.25f ? p.warning : p.danger;
        const ImVec2 bar0(min.x + 6, max.y - em * 0.32f), bar1(max.x - 8, max.y - em * 0.32f + 4);
        draw->AddRectFilled(bar0, bar1, ImGui::GetColorU32(ui::WithAlpha(p.textMuted, 0.25f)), 2.0f);
        // Solid above half HP, dashed below, dotted at a quarter or less: not by color alone (#409).
        const float fillEnd = bar0.x + (bar1.x - bar0.x) * fraction;
        if (fraction > 0.5f) {
            draw->AddRectFilled(bar0, ImVec2(fillEnd, bar1.y), ImGui::GetColorU32(hpColor), 2.0f);
        } else if (fraction > 0) {
            const float dash = em * (fraction > 0.25f ? 0.6f : 0.2f), gap = em * 0.2f;
            for (float x = bar0.x; x < fillEnd; x += dash + gap)
                draw->AddRectFilled(ImVec2(x, bar0.y), ImVec2(std::min(x + dash, fillEnd), bar1.y),
                                    ImGui::GetColorU32(hpColor), 1.0f);
        }
        ui::Tooltip(
            (c.name + "\n" + c.classLine() + "\nHP " + std::to_string(c.hp) + " / " + std::to_string(c.currentMaxHp()) +
             (c.tempHp > 0 ? " (+" + std::to_string(c.tempHp) + " temp)" : "") + ", AC " + std::to_string(c.armorClass))
                .c_str());
    }
    if (s.characters.empty()) ImGui::TextColored(p.textMuted, "No characters yet.");
    ImGui::Spacing();
    if (ui::FitButton(ICON_FA_USER_PLUS "  New character")) newCharacter(s);
    if (ui::FitButton(ICON_FA_FILE_IMPORT "  Import from D&D Beyond")) OpenDdbImport();
    DrawInviteButton(s);
}

// ---- Header ----------------------------------------------------------------------------------

bool EditInt(const char* label, int& value, int min, int max, float width) {
    ImGui::SetNextItemWidth(width > 0 ? width : ImGui::GetFontSize() * 6);
    if (!ui::InputInt(label, &value)) return false;
    value = std::clamp(value, min, max);
    return true;
}

std::string& sheetTabToOpen() {
    static std::string id;
    return id;
}

bool& newRequested() {
    static bool requested = false;
    return requested;
}

std::string& characterToOpen() {
    static std::string name;
    return name;
}

std::string& pcNotePromptFor() {
    static std::string name;
    return name;
}

// The vault's PC template ("Template, PC" in a Templates folder), filled in for the title and today.
std::string filledPcTemplate(const std::string& title) {
    if (!vaultStore().ready()) return "";
    const dnd::VaultIndex& vault = vaultStore().index();
    for (const auto& folder : vault.folders()) {
        if (folder != "Templates" && folder.rfind("Templates/", 0) != 0) continue;
        if (const auto text = vault.text(folder + "/Template, PC.md")) {
            char date[16];
            const std::time_t now = std::time(nullptr);
            std::strftime(date, sizeof(date), "%Y-%m-%d", std::localtime(&now));
            return dnd::applyTemplate(*text, title, date);
        }
    }
    return "";
}

// After New character or an import: create the PC note in the campaign, link an existing one, or skip.
void DrawPcNotePrompt(SheetState& s) {
    if (!pcNotePromptFor().empty() && !ImGui::IsPopupOpen("PC note###pc_note_prompt")) {
        s.pcPromptName = pcNotePromptFor();
        s.pcPromptLink = -1;
        ImGui::OpenPopup("PC note###pc_note_prompt");
    }
    pcNotePromptFor().clear();
    if (!ImGui::BeginPopupModal("PC note###pc_note_prompt", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const Palette& p = palette();
    CampaignStore& store = campaigns();
    auto it = std::find_if(s.characters.begin(), s.characters.end(),
                           [&s](const dnd::Character& c) { return c.name == s.pcPromptName; });
    if (it == s.characters.end() || !store.active()) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    dnd::Character& c = *it;
    const std::string folder = LayoutFolder("pc");
    const std::string title = dnd::safeNoteName(c.name);
    ImGui::Text("Give %s a PC note in the vault?", c.name.c_str());
    ui::WrapText(p.textMuted, "Its summary (class, level, AC, HP, scores) stays in sync with the sheet.");
    ImGui::Spacing();
    const auto link = [&](const std::string& note) {
        c.pcNote = note;
        markDirty(s);
        Toast(c.name + " is linked to [[" + note + "]]", ToastKind::Success);
        ImGui::CloseCurrentPopup();
    };
    if (ui::PrimaryButton((ICON_FA_PLUS "  Create " + folder + "/" + title + ".md").c_str())) {
        const std::string rel = folder + "/" + title + ".md";
        const std::string path =
            (std::filesystem::u8path(settings().vaultPath) / std::filesystem::u8path(rel)).u8string();
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::u8path(path).parent_path(), ec);
        std::string error;
        if (std::filesystem::exists(std::filesystem::u8path(path), ec)) {
            link(title); // already there: just link it
        } else if (dnd::writeFileAtomic(path, dnd::newPcNoteText(filledPcTemplate(title), c), &error)) {
            vaultStore().refreshSoon();
            store.reload();
            link(title);
        } else {
            Toast("Couldn't create the PC note: " + error, ToastKind::Error);
        }
    }
    if (!store.pcNotes.empty()) {
        if (s.pcPromptLink < 0)
            for (std::size_t i = 0; i < store.pcNotes.size(); ++i)
                if (store.pcNotes[i].title == title) s.pcPromptLink = static_cast<int>(i);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        const char* shown = s.pcPromptLink >= 0 && s.pcPromptLink < static_cast<int>(store.pcNotes.size())
                                ? store.pcNotes[static_cast<std::size_t>(s.pcPromptLink)].title.c_str()
                                : "An existing PC note...";
        if (ImGui::BeginCombo("##pc_link", shown)) {
            for (std::size_t i = 0; i < store.pcNotes.size(); ++i)
                if (ui::Selectable(store.pcNotes[i].title.c_str(), static_cast<int>(i) == s.pcPromptLink))
                    s.pcPromptLink = static_cast<int>(i);
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(s.pcPromptLink < 0);
        if (ui::Button(ICON_FA_LINK "  Link")) link(store.pcNotes[static_cast<std::size_t>(s.pcPromptLink)].title);
        ImGui::EndDisabled();
    }
    if (ui::Button("Skip")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// Keeps HP, temporary HP, death saves and conditions in step with the encounter tracker; what the
// tracker changed is saved a moment later.
void syncWithEncounter(SheetState& s) {
    const auto changed = dnd::syncPartyWithEncounter(s.characters, CurrentEncounter(), s.synced);
    const double now = ImGui::GetTime();
    for (const std::size_t i : changed) {
        const std::string& name = s.characters[i].name;
        if (std::find(s.pendingSave.begin(), s.pendingSave.end(), name) == s.pendingSave.end())
            s.pendingSave.push_back(name);
        s.pendingAt = now;
    }
    if (s.pendingSave.empty() || now - s.pendingAt < 1.0) return;
    const auto pending = std::exchange(s.pendingSave, {});
    if (s.dirty) { // the DM's pending edit goes first: saving clears the flag
        const auto it = std::find_if(s.characters.begin(), s.characters.end(),
                                     [&s](const auto& c) { return c.name == s.selected; });
        if (it != s.characters.end()) saveNow(s, *it, static_cast<std::size_t>(it - s.characters.begin()));
    }
    for (const auto& name : pending)
        for (std::size_t i = 0; i < s.characters.size(); ++i)
            if (s.characters[i].name == name) saveNow(s, s.characters[i], i, false);
}

// Subclass spells (Armorer, Life Domain...) are always prepared: added when the class, subclass or
// level changes, or the 5etools data loads.
void grantSubclassSpells(SheetState& s) {
    const dnd::ReferenceData* data = LoadedReference();
    if (!data || s.dirty) return;
    for (std::size_t i = 0; i < s.characters.size(); ++i) {
        dnd::Character& c = s.characters[i];
        std::string signature = std::to_string(data->entries.size()) + "@" + std::to_string(c.edition);
        for (const auto& k : c.classes) signature += "|" + k.name + "/" + k.subclass + "/" + std::to_string(k.level);
        std::string& seen = s.subclassSpellsFor[c.name];
        if (seen == signature) continue;
        seen = signature;
        bool changed = false;
        for (const auto& spell : dnd::subclassSpells(*data, c)) {
            const auto it = std::find_if(c.spells.begin(), c.spells.end(), [&](const dnd::CharacterSpell& o) {
                return dnd::toLower(o.name) == dnd::toLower(spell.name);
            });
            if (it == c.spells.end()) {
                c.spells.push_back(spell);
                changed = true;
            } else if (!it->alwaysPrepared || !it->prepared) {
                it->alwaysPrepared = it->prepared = true;
                changed = true;
            }
        }
        if (changed) saveNow(s, c, i, false);
    }
}

void DrawNewCharacterDialog(SheetState& s) {
    NewCharacterForm& f = newForm();
    if (std::exchange(f.open, false)) ImGui::OpenPopup("New character");
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 30, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("New character", nullptr, ImGuiWindowFlags_NoSavedSettings)) return;
    const Palette& p = palette();
    const float label = ImGui::GetFontSize() * 9;
    const auto row = [label](const char* text) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(palette().textMuted, "%s", text);
        ImGui::SameLine(label);
    };
    ImGui::RadioButton("The player builds it step by step", &f.mode, 0);
    ImGui::RadioButton("A blank sheet to fill in by hand", &f.mode, 1);
    ImGui::Spacing();
    row("Name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##name", f.mode == 0 ? "the player can pick it" : "New Character", &f.name);
    row("Player");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputText("##player", &f.player);
    row("Rules");
    ImGui::RadioButton("2024", &f.edition, 2024);
    ImGui::SameLine();
    ImGui::RadioButton("2014", &f.edition, 2014);
    if (f.mode == 0) {
        row("Starting level");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        if (ui::InputInt("##level", &f.level)) f.level = std::clamp(f.level, 1, 20);
        static const char* const methodNames[] = {"Point buy", "Standard array", "Rolled (4d6)", "Manual"};
        row("Ability scores");
        for (int i = 0; i < 4; ++i) {
            if (i == 2)
                row("");
            else if (i)
                ImGui::SameLine(label + ImGui::GetFontSize() * 9);
            ImGui::Checkbox(methodNames[i], &f.methods[i]);
        }
        row("Books");
        ImGui::RadioButton("All", &f.books, 0);
        ImGui::SameLine();
        ImGui::RadioButton("Core rules only", &f.books, 1);
        row("Homebrew");
        ImGui::Checkbox("The world's own", &f.worldHomebrew);
        row("");
        ImGui::Checkbox("Other enabled homebrew", &f.otherHomebrew);
        ImGui::Spacing();
        ImGui::PushTextWrapPos(0);
        ui::WrapText(p.textMuted, "You get the player's link to send them; you can also open it to build the "
                                  "character yourself. When they finish, you approve it here.");
        ImGui::PopTextWrapPos();
    }
    ImGui::Spacing();
    const bool anyMethod =
        f.mode == 1 || std::any_of(std::begin(f.methods), std::end(f.methods), [](bool b) { return b; });
    if (ui::DialogButtons(ICON_FA_USER_PLUS "  Create", anyMethod)) {
        createCharacter(s, f);
        ImGui::CloseCurrentPopup();
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// A builder slot: the player link while they build it, or the DM's approval once they're done.
void DrawBuilderCard(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    ui::BeginPanel("builder_card", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
    if (c.buildState == "building") {
        ImGui::TextColored(p.accent, ICON_FA_HAMMER "  %s is being built",
                           c.player.empty() ? "This character" : (c.player + "'s character").c_str());
        ImGui::TextColored(p.textMuted, "%s", dnd::builderRulesText(c).c_str());
        if (!c.buildNote.empty()) ImGui::TextWrapped("Sent back with your note: %s", c.buildNote.c_str());
        ImGui::Spacing();
        DrawPlayerLink(s, c);
        ImGui::Spacing();
        if (ui::Button("Fill it in by hand instead")) {
            c.buildState.clear();
            c.buildNote.clear();
            c.buildDraft.clear();
            c.buildRules.clear();
            if (c.classes.empty()) c.classes = {{"Fighter", "", 1, 10, 0}};
            s.editing = true;
            markDirty(s);
        }
    } else {
        ImGui::TextColored(p.warning, ICON_FA_HOURGLASS_HALF "  %s finished building: check the sheet below",
                           c.player.empty() ? "The player" : c.player.c_str());
        ImGui::TextColored(p.textMuted, "%s  ·  %s", c.classLine().c_str(), dnd::builderRulesText(c).c_str());
        static std::string note;
        if (ui::PrimaryButton(ICON_FA_CHECK "  Approve")) {
            c.buildState.clear();
            c.buildNote.clear();
            c.buildDraft.clear();
            c.buildRules.clear();
            markDirty(s);
            Toast(c.name + " is ready to play", ToastKind::Success);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
        ImGui::InputTextWithHint("##sendback_note", "What to change (optional)", &note);
        ImGui::SameLine();
        if (ui::Button(ICON_FA_ROTATE_LEFT "  Send back")) {
            c.buildState = "building";
            c.buildNote = dnd::trim(note);
            note.clear();
            markDirty(s);
            Toast("Sent back to " + (c.player.empty() ? c.name : c.player), ToastKind::Info);
        }
    }
    ui::EndPanel();
}

} // namespace MyApp::chars

namespace MyApp {

using namespace chars;

void OpenCharacterSheet(const std::string& name) { characterToOpen() = name; }
void OpenNewCharacterDialog() { newCharacter(state()); }
void DrawCharacterDialogs() {
    SheetState& s = state();
    if (!campaigns().active()) return;
    if (s.generation != campaigns().generation && !s.dirty) reload(s);
    DrawPcNotePrompt(s);
    DrawNewCharacterDialog(s);
    DrawDdbImportDialog();
}
void AskForPcNote(const std::string& name) { pcNotePromptFor() = name; }

std::string CharacterPortraitPath(const std::string& name) {
    for (const auto& c : state().characters)
        if (c.name == name) return dnd::portraitPath(c);
    return "";
}

const dnd::Character* FindCampaignCharacter(const std::string& name) {
    SheetState& s = state();
    if (!campaigns().active()) return nullptr;
    if (s.generation != campaigns().generation && !s.dirty) reload(s);
    for (const auto& c : s.characters)
        if (c.name == name) return &c;
    return nullptr;
}

std::vector<std::string> PartyRecapLines() {
    SheetState& s = state();
    if (!campaigns().active()) return {};
    if (s.generation != campaigns().generation && !s.dirty) reload(s);
    std::vector<std::string> rolls;
    for (const auto& e : History())
        if (!e.hidden && e.pageId == kPage) rolls.push_back(e.text);
    return dnd::partyRecap(s.characters, s.levelsAtStart, s.partyEvents, rolls);
}

void DrawHomeParty(ToolContext& ctx) {
    SheetState& s = state();
    const Palette& p = palette();
    if (!campaigns().active()) {
        ImGui::TextColored(p.textMuted, "Open a campaign to see the party.");
        return;
    }
    if (s.generation != campaigns().generation && !s.dirty) reload(s);
    if (s.characters.empty()) {
        ImGui::TextColored(p.textMuted, "No characters yet.");
        if (ui::Button(ICON_FA_USER_PLUS "  New character")) ctx.navigate("characters");
        return;
    }
    // One row each: the name (ends in "..." when long), AC, then the HP bar in the space left; conditions on a
    // line of their own under it.
    const float em = ImGui::GetFontSize();
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float width = ImGui::GetContentRegionAvail().x;
    const float acWidth = ImGui::CalcTextSize("AC 20").x;
    const float barWidth = std::clamp(width * 0.42f, em * 5, em * 9);
    const float nameWidth = std::max(em * 3, width - acWidth - barWidth - gap * 2);
    for (std::size_t i = 0; i < s.characters.size(); ++i) {
        const auto& c = s.characters[i];
        ImGui::PushID(static_cast<int>(i));
        const float x = ImGui::GetCursorPosX();
        if (ui::Selectable("##who", false, ImGuiSelectableFlags_AllowOverlap,
                           ImVec2(nameWidth + gap + acWidth, ImGui::GetFrameHeight()))) {
            OpenCharacterSheet(c.name);
            ctx.navigate("characters");
        }
        ui::Tooltip(("Open " + c.name + "'s sheet").c_str());
        ImGui::SameLine(x);
        ImGui::AlignTextToFramePadding();
        ui::FitText(c.name, nameWidth);
        ImGui::SameLine(x + nameWidth + gap);
        ImGui::TextColored(p.textMuted, "AC %d", dnd::effectiveArmorClass(c));
        ImGui::SameLine(x + nameWidth + acWidth + gap * 2);
        ui::HpBar("hp", c.hp, c.currentMaxHp(), barWidth, false, c.tempHp);
        std::string extra;
        for (const auto& cond : c.conditions) extra += (extra.empty() ? "" : ", ") + cond;
        if (c.exhaustion > 0)
            extra += (extra.empty() ? "" : ", ") + std::string("exhaustion ") + std::to_string(c.exhaustion);
        if (!c.concentration.empty())
            extra += (extra.empty() ? "" : ", ") + std::string("concentrating on ") + c.concentration;
        if (!extra.empty()) {
            ScopedFont small(nullptr, ds::kTextCaption);
            ui::WrapText(p.warning, extra);
        }
        ImGui::PopID();
    }
}

std::vector<std::string> CampaignCharacterNames() {
    SheetState& s = state();
    if (!campaigns().active()) return {};
    if (s.generation != campaigns().generation && !s.dirty) reload(s);
    std::vector<std::string> names;
    names.reserve(s.characters.size());
    for (const auto& c : s.characters) names.push_back(c.name);
    return names;
}

std::vector<std::string> CampaignPlayerNames() {
    SheetState& s = state();
    if (!campaigns().active()) return {};
    std::vector<std::string> names;
    for (const auto& c : s.characters)
        if (!c.playerToken.empty()) names.push_back(c.name);
    return names;
}

void RepublishPlayerPages() { state().publishedAt = -1; }

std::optional<SheetCombatInfo> SheetCombatInfoFor(const std::string& name) {
    SheetState& s = state();
    if (!campaigns().active()) return std::nullopt;
    for (const auto& c : s.characters)
        if (c.name == name)
            return SheetCombatInfo{dnd::effectiveArmorClass(c), c.wildShape ? c.wildShape->name : "", c.companions};
    return std::nullopt;
}

bool SetCompanionHp(const std::string& owner, const std::string& companion, int hp, int tempHp) {
    SheetState& s = state();
    if (!campaigns().active()) return false;
    for (std::size_t i = 0; i < s.characters.size(); ++i) {
        dnd::Character& c = s.characters[i];
        if (c.name != owner) continue;
        for (auto& m : c.companions)
            if (m.name == companion) {
                m.hp = std::clamp(hp, 0, m.maxHp);
                m.tempHp = std::max(0, tempHp);
                saveNow(s, c, i, false);
                s.publishedAt = -1;
                return true;
            }
    }
    return false;
}

void RequestConcentrationSave(const std::string& name, int dc) {
    SheetState& s = state();
    if (!campaigns().active() || dc <= 0) return;
    for (std::size_t i = 0; i < s.characters.size(); ++i) {
        dnd::Character& c = s.characters[i];
        if (c.name != name || c.concentration.empty()) continue;
        c.concentrationSaveDc = dc;
        saveNow(s, c, i, false);
        s.publishedAt = -1;
        return;
    }
}

std::vector<std::string> TickCharacterEffects(const std::string& name, int rounds) {
    SheetState& s = state();
    if (!campaigns().active()) return {};
    if (s.generation != campaigns().generation && !s.dirty) reload(s);
    for (std::size_t i = 0; i < s.characters.size(); ++i) {
        dnd::Character& c = s.characters[i];
        if (c.name != name) continue;
        const bool timed =
            std::any_of(c.effects.begin(), c.effects.end(), [](const dnd::CharacterEffect& e) { return e.rounds > 0; });
        if (!timed) return {};
        auto ended = dnd::passTime(c, rounds);
        saveNow(s, c, i, false);
        return ended;
    }
    return {};
}

int GiveCoinsToCharacters(const std::vector<std::string>& names, const std::array<int, 5>& each,
                          const std::string& extraTo, const std::array<int, 5>& extra) {
    SheetState& s = state();
    if (!campaigns().active()) return 0;
    if (s.generation != campaigns().generation && !s.dirty) reload(s);
    int saved = 0;
    for (std::size_t i = 0; i < s.characters.size(); ++i) {
        dnd::Character& c = s.characters[i];
        const bool share = std::find(names.begin(), names.end(), c.name) != names.end();
        const bool rest = c.name == extraTo;
        if (!share && !rest) continue;
        std::array<int, 5> got{};
        for (std::size_t k = 0; k < 5; ++k) got[k] = (share ? each[k] : 0) + (rest ? extra[k] : 0);
        for (std::size_t k = 0; k < 5; ++k) c.coins[k] += got[k];
        RecordGold(c.name, dnd::coinsInCopper(got[0], got[1], got[2], got[3], got[4]));
        saveNow(s, c, i, false);
        ++saved;
    }
    return saved;
}

bool WithCharacter(const std::string& name, const std::function<bool(dnd::Character&)>& change) {
    SheetState& s = state();
    if (!campaigns().active()) return false;
    if (s.generation != campaigns().generation && !s.dirty) reload(s);
    for (std::size_t i = 0; i < s.characters.size(); ++i) {
        dnd::Character& c = s.characters[i];
        if (c.name != name) continue;
        if (change(c)) saveNow(s, c, i, false);
        return true;
    }
    return false;
}
void StartNewCharacter() { newRequested() = true; }
void OpenInviteDialog() { state().inviteOpen = true; }
void OpenPartyOverview() { state().partyView = true; }
void OpenSheetTab(const std::string& id) { sheetTabToOpen() = id; }
bool& SheetLookToOpen() {
    static bool open = false;
    return open;
}
std::string TakeCharacterToOpen() { return std::exchange(characterToOpen(), std::string()); }

// Milliseconds since 1970: refused actions' ids (#380).
static long long wallClockMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}
Texture chars::SheetPicture(const dnd::Character& c) {
    if (!dnd::isOwnBackgroundId(c.lookImage)) return BackgroundTexture(c.lookImage);
    if (c.file.empty()) return {};
    const auto file =
        std::filesystem::u8path(c.file).parent_path() / std::filesystem::u8path(dnd::ownBackgroundFile(c.lookImage));
    return LoadTexture(file.u8string());
}

// A player's own background picture (#428): saved next to the characters as backgrounds/<id>.jpg, and the
// character's look shows it.
dnd::PlayerActionResult chars::saveLookUpload(dnd::Character& c, const std::string& body) {
    dnd::PlayerActionResult r;
    const auto jpeg = dnd::lookUploadJpeg(body);
    if (!jpeg || c.file.empty()) {
        r.refusal = "that picture couldn't be read (a JPEG of 2 MB at most)";
        return r;
    }
    const std::string id = dnd::ownBackgroundId(*jpeg);
    const std::filesystem::path file =
        std::filesystem::u8path(c.file).parent_path() / std::filesystem::u8path(dnd::ownBackgroundFile(id));
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::string error;
    if (!dnd::writeFileAtomic(file.u8string(), *jpeg, &error)) {
        r.refusal = "the DM's app couldn't save the picture";
        dnd::log::warning("Background picture for " + c.name + ": " + error);
        return r;
    }
    r.valid = true;
    r.changed = c.lookImage != id;
    c.lookImage = id;
    r.summary = r.changed ? "set their own background picture" : "";
    return r;
}

// The pages' copy of each character (#469: also for a campaign that isn't open, `open` false: no stash, whispers or
// handouts, which belong to the open campaign's table).
std::vector<dnd::PartySheet> chars::buildPartySheets(SheetState& s, const std::vector<dnd::Character>& characters,
                                                     const PartyRules& rules, bool open) {
    std::vector<dnd::PartySheet> party;
    for (const auto& c : characters) {
        std::map<std::string, std::string> spellText;
        for (const auto& spell : c.spells) {
            const std::string key = spell.name + "|" + std::to_string(dnd::spellEdition(c, spell));
            auto cached = s.spellText.find(key);
            if (cached == s.spellText.end()) {
                const dnd::RefEntry* entry =
                    FindReferenceEntry(dnd::RefKind::Spell, spell.name, dnd::spellEdition(c, spell));
                cached = s.spellText.emplace(key, entry ? dnd::referenceNoteText(*entry) : "").first;
            }
            if (!cached->second.empty()) spellText[spell.name] = cached->second;
        }
        std::map<std::string, std::string> conditionText;
        for (const auto& name : c.conditions)
            if (const std::string& text = conditionRules(s, name, c.edition); !text.empty()) conditionText[name] = text;
        std::map<std::string, std::pair<dnd::CharacterEffect, bool>> itemData; // offered as "Apply its bonuses"
        for (const auto& item : c.items)
            if (!item.effect)
                if (const auto& data = itemDataFor(s, item.name, c.edition)) itemData[item.name] = *data;
        dnd::PartySheet sheet{c.playerToken, "",
                              dnd::playerSheetJson(c, spellText, {}, false, rules.xpLeveling, conditionText,
                                                   rules.encumbrance, rules.critDouble)};
        // Stat blocks for the details panel (#360): companions and the Wild Shape form for everyone, the forms the
        // Druid can take on the owner's page too. Markdown, cached by monster.
        const auto statBlocks = [&](bool owner) {
            nlohmann::json out = nlohmann::json::object();
            const auto add = [&](const std::string& key) {
                if (key.empty() || out.contains(key)) return;
                auto cached = s.spellText.find("monster|" + key);
                if (cached == s.spellText.end()) {
                    const dnd::Monster* m = FindMonster(key);
                    cached = s.spellText.emplace("monster|" + key, m ? dnd::monsterStatBlockMarkdown(*m) : "").first;
                }
                if (!cached->second.empty()) out[key] = cached->second;
            };
            for (const auto& m : c.companions) add(m.monster);
            if (c.wildShape) add(c.wildShape->monster);
            if (owner)
                for (const auto& w : wildShapesFor(s, c)) add(w.monster);
            return out.dump();
        };
        sheet.publicJson = dnd::withJsonField(sheet.publicJson, "statBlocks", statBlocks(false));
        if (!c.playerToken.empty())
            sheet.ownerJson = dnd::withJsonField(
                dnd::playerSheetJson(c, spellText, s.playerRolls[c.playerToken], true, rules.xpLeveling, conditionText,
                                     rules.encumbrance, rules.critDouble, itemData, wildShapesFor(s, c)),
                "statBlocks", statBlocks(true));
        if (!sheet.ownerJson.empty()) {
            sheet.ownerJson = dnd::withJsonField(
                sheet.ownerJson, "refused", dnd::playerRefusalsJson(s.playerRefusals[c.playerToken], wallClockMs()));
        }
        if (!sheet.ownerJson.empty()) {
            if (open) // handouts are the open campaign's (#469)
                sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "handouts", HandoutsPageJson(c.name));
            if (open) // the party stash (#223), shown in the Inventory tab
                sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "stash",
                                                     dnd::partyStashPageJson(campaigns().stash, characters));
            if (open) // their whisper thread with the DM (#391)
                sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "whispers",
                                                     dnd::whisperThreadJson(campaigns().whispers, c.name));
            // Reference collections shared with this character (everyone's come with the Player View).
            sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "collections", CollectionsPageJson(c.name));
            // What their token sees on a battle map with line of sight (#504): only on their own page.
            if (const std::string sight = BattleMapPlayerSightJson(c.name); !sight.empty())
                sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "mapSight", sight);
            sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "suggestedDetails", suggestedDetailsFor(s, c).dump());
            // Item and weapon descriptions for the details panel (5etools text, by name).
            nlohmann::json itemText = nlohmann::json::object();
            const auto addText = [&](const std::string& name) {
                const std::string key = "item|" + name + "|" + std::to_string(c.edition);
                auto cached = s.spellText.find(key);
                if (cached == s.spellText.end()) {
                    const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Item, name, c.edition);
                    cached = s.spellText.emplace(key, entry ? dnd::referenceNoteText(*entry) : "").first;
                }
                if (!cached->second.empty()) itemText[name] = cached->second;
            };
            for (const auto& item : c.items) addText(item.name);
            for (const auto& attack : c.attacks) addText(attack.name);
            sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "itemText", itemText.dump());
            nlohmann::json rarities = nlohmann::json::object(); // name colors on the page
            for (const auto& item : c.items)
                if (const std::string r = rarityOf(s, item, c.edition); !r.empty()) rarities[item.name] = r;
            sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "itemRarity", rarities.dump());
            if (dnd::infusionLimits(c).first > 0) { // the Infusions view's list (5etools)
                nlohmann::json infusions = nlohmann::json::array();
                for (const auto& info : infusionList())
                    infusions.push_back(
                        {{"name", info.name}, {"level", info.level}, {"item", info.item}, {"text", info.text}});
                sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "infusionList", infusions.dump());
            }
            nlohmann::json attunableItems = nlohmann::json::array(); // the 5etools data says these need attunement
            for (const auto& item : c.items)
                if (!item.needsAttunement && attunable(s, item, c.edition)) attunableItems.push_back(item.name);
            sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "attunable", attunableItems.dump());
        }
        party.push_back(std::move(sheet));
    }
    return party;
}

void CharactersTick() {
    SheetState& s = state();
    CampaignStore& store = campaigns();
    const bool lanSharing = !PlayerSharingBaseUrl().empty();
    const bool sharing = lanSharing || CloudSyncActive();
    if (!store.active()) {
        if (lanSharing) {
            TakePlayerActions();
            SetPlayerParty({});
            SetInviteData("");
        }
        return;
    }
    if (s.generation != store.generation && !s.dirty && s.pendingSave.empty()) reload(s);
    if (auto r = TakeDdbReimport()) {
        const auto it =
            std::find_if(s.characters.begin(), s.characters.end(), [&r](const auto& c) { return c.name == r->name; });
        std::string error = r->error;
        if (error.empty() && it == s.characters.end()) error = r->name + " is no longer in the party.";
        if (error.empty() && !dnd::saveSnapshot(*it, "Before reimport", "", &error))
            error = "Couldn't save the current sheet first: " + error;
        if (!error.empty()) {
            Toast("Reimport of " + r->name + " failed: " + error, ToastKind::Error);
        } else {
            dnd::Character& c = *it;
            c = dnd::reimportedFromDdb(c, *r->fresh);
            c.snapshots = dnd::listSnapshots(c);
            saveNow(s, c, static_cast<std::size_t>(it - s.characters.begin()), false);
            Toast("Reimported " + c.name + " from D&D Beyond (" + c.classLine() +
                      "); the old sheet is in its snapshots",
                  ToastKind::Success);
        }
    }
    syncWithEncounter(s);
    grantSubclassSpells(s);
    takePortraitPick(s);
    downloadPortraits(s);
    if (!sharing) return;
    // Players' actions from the network pages and from the cloud ones (some made while the app was
    // closed: the cloud already showed those and rolled their dice).
    struct Incoming {
        std::string token, body, rolled;
        bool offline = false;
        long long seq = 0; // cloud only
    };
    std::vector<Incoming> actions;
    for (auto& [token, body] : TakePlayerActions()) actions.push_back({token, body, "", false, 0});
    for (auto& a : TakeCloudActions()) actions.push_back({a.token, a.body, a.rolled, a.offline, a.seq});
    if (!actions.empty() && s.dirty) { // save the DM's pending edit first: saving clears the flag
        const auto it = std::find_if(s.characters.begin(), s.characters.end(),
                                     [&s](const auto& c) { return c.name == s.selected; });
        if (it != s.characters.end()) saveNow(s, *it, static_cast<std::size_t>(it - s.characters.begin()));
    }
    if (s.generation != store.generation && !s.dirty && s.pendingSave.empty()) reload(s);
    long long cloudSeq = 0;
    for (const auto& action : actions) {
        cloudSeq = std::max(cloudSeq, action.seq);
        const std::string& token = action.token;
        if (token.empty() && takeJoinRequest(s, action.body)) continue; // the invite's join page
        const auto it = std::find_if(s.characters.begin(), s.characters.end(),
                                     [&t = token](const auto& c) { return !t.empty() && c.playerToken == t; });
        if (it == s.characters.end()) { // another campaign's link (#469), on the network
            if (action.seq == 0) QueueOtherCampaignAction(token, action.body);
            continue;
        }
        dnd::Character& c = *it;
        const auto index = static_cast<std::size_t>(it - s.characters.begin());
        // A problem report (#461): filed for the DM, the sheet stays as it is.
        if (dnd::isReportAction(action.body)) {
            SavePlayerReport(c.name, action.body);
            continue;
        }
        // Whispers (#391): private, so never in the party feed; the DM gets a toast and the inbox's badge.
        if (dnd::isWhisperAction(action.body)) {
            if (!campaigns().active()) continue;
            std::string refusal;
            const bool read = nlohmann::json::parse(action.body).value("op", std::string()) == "whisperRead";
            if (dnd::applyWhisperAction(campaigns().whispers, c.name, action.body, wallClockMs(), &refusal)) {
                SaveWhispers();
                if (!read) WhisperArrived(c.name, campaigns().whispers.list.back().text);
                s.publishedAt = -1;
            } else if (!refusal.empty()) {
                dnd::notePlayerRefusal(s.playerRefusals[token], "whisper", refusal, wallClockMs());
                s.publishedAt = -1;
            }
            continue;
        }
        // The party stash (#223): the character and the campaign's stash change together.
        const bool stashAction = dnd::isStashAction(action.body);
        if (stashAction && !campaigns().active()) continue;
        // Giving an item to another party member (#387): both characters change.
        dnd::Character* receiver = nullptr;
        if (dnd::isGiveAction(action.body)) {
            const std::string to = dnd::giveActionTarget(action.body);
            for (auto& other : s.characters)
                if (other.name == to) receiver = &other;
        }
        dnd::PlayerActionResult result;
        if (stashAction)
            result = dnd::applyStashAction(c, campaigns().stash, action.body);
        else if (dnd::isGiveAction(action.body))
            result = receiver ? dnd::applyGiveAction(c, *receiver, action.body) : dnd::PlayerActionResult{};
        else if (dnd::isLookUploadAction(action.body))
            result = saveLookUpload(c, action.body);
        else
            result = dnd::applyPlayerAction(c, action.body);
        if (dnd::isGiveAction(action.body) && !receiver) result.refusal = "that character isn't in the party";
        if (stashAction && result.valid && result.changed && !SavePartyStash()) result.summary.clear();
        if (receiver && result.valid && result.changed)
            saveNow(s, *receiver, static_cast<std::size_t>(receiver - s.characters.data()), false);
        if (!result.valid) { // the page shows why (#380); the DM only gets a log line
            std::string op;
            const auto j = nlohmann::json::parse(action.body, nullptr, false); // no throw: bad JSON is discarded
            if (j.is_object()) op = j.value("op", std::string());
            dnd::notePlayerRefusal(s.playerRefusals[token], op, result.refusal, wallClockMs());
            dnd::log::info(c.name + ": " + (op.empty() ? "an action" : op) + " refused: " + result.refusal);
            s.publishedAt = -1;
            continue;
        }
        // A built character's new name must not take over another character's file.
        const auto taken = [&s, &c](const std::string& name) {
            return std::any_of(s.characters.begin(), s.characters.end(),
                               [&](const auto& other) { return &other != &c && other.name == name; });
        };
        if (taken(c.name)) {
            const std::string base = c.name;
            for (int n = 2; taken(c.name); ++n) c.name = base + " " + std::to_string(n);
        }
        std::vector<std::string> made;
        if (action.offline) { // the cloud rolled it already; casts roll nothing while away
            if (!action.rolled.empty()) {
                PushHistory(kPage, ICON_FA_DICE, "Dice", c.name + ": " + action.rolled + " (while you were away)");
                made.push_back(action.rolled);
                const auto eq = action.rolled.rfind("= ");
                if (result.rollHeals && eq != std::string::npos) { // hit dice: the total the cloud rolled heals
                    c.hp = std::min(c.currentMaxHp(), c.hp + std::max(0, std::atoi(action.rolled.c_str() + eq + 2)));
                    result.changed = true;
                }
            }
        } else if (!result.rollFormula.empty()) {
            if (result.rollInTaleSpire) {
                const std::string text = (result.rollLabel.empty() ? result.rollFormula : result.rollLabel) +
                                         " sent to TaleSpire (" + result.rollFormula + ")";
                PushHistory(kPage, ICON_FA_DICE, "Dice", c.name + ": " + text);
                made.push_back(text);
            } else {
                const auto rolled = roll(c, result.rollLabel, result.rollFormula, &made, !result.rollWithoutEffects);
                if (rolled && result.rollHeals && rolled->total > 0) { // hit dice on a short rest
                    c.hp = std::min(c.currentMaxHp(), c.hp + rolled->total);
                    result.changed = true;
                }
                // The Initiative roll sets the character's initiative in the encounter.
                if (rolled && dnd::toLower(result.rollLabel).rfind("initiative", 0) == 0)
                    SetEncounterInitiative(c.name, rolled->total);
                // At a target: an attack is checked against its AC; damage goes to the DM.
                if (rolled && result.rollTarget > 0) {
                    std::string outcome;
                    if (result.rollDamage) {
                        const std::string to =
                            QueuePlayerDamage(c.name, result.rollTarget, rolled->total, result.rollDamageType);
                        if (!to.empty()) outcome = std::to_string(rolled->total) + " damage sent to the DM for " + to;
                    } else {
                        outcome = CheckPlayerAttack(c.name, result.rollTarget, rolled->total, rolled->critical,
                                                    rolled->fumble);
                    }
                    if (!outcome.empty()) {
                        made.push_back(outcome); // shown above its roll (newest first)
                        PushHistory(kPage, ICON_FA_CROSSHAIRS, "Dice", c.name + ": " + outcome);
                    }
                }
            }
        }
        if (result.initiative && !action.offline) SetEncounterInitiative(c.name, *result.initiative);
        // A token moved while the app was closed is stale: the map may have changed since.
        if (result.moveToken && !action.offline && BattleMapShown())
            MoveBattleMapToken(c.name, result.moveToken->first, result.moveToken->second);
        if (result.door && !action.offline) // a door next to their token (#504); the page says why when it can't
            if (const std::string why = ToggleBattleMapDoor(c.name, result.door->first, result.door->second);
                !why.empty()) {
                dnd::notePlayerRefusal(s.playerRefusals[token], "door", why, wallClockMs());
                s.publishedAt = -1;
            }
        if (!result.questTitle.empty() && !AddPlayerQuestNote(result.questTitle, c.name, result.questNote))
            result.summary.clear();
        if (!result.snapshotLabel.empty()) {
            std::string error;
            if (dnd::saveSnapshot(c, result.snapshotLabel, "", &error, result.snapshotManage))
                c.snapshots = dnd::listSnapshots(c);
            else
                result.summary = "couldn't save a snapshot: " + error;
        }
        if (!result.castSpell.empty() && !action.offline)
            for (const auto& spell : c.spells)
                if (spell.name == result.castSpell) {
                    castRolls(c, spell, result.castLevel, &made);
                    break;
                }
        auto& rolls = s.playerRolls[token];
        for (const auto& line : made) rolls.insert(rolls.begin(), line);
        if (rolls.size() > 10) rolls.resize(10);
        if (!result.summary.empty()) {
            if (action.offline) {
                dnd::log::info("While the app was closed, " + c.name + " " + result.summary);
            } else {
                Toast(ICON_FA_USER "  " + c.name + " " + result.summary, ToastKind::Info);
                LogCombatEvent(c.name + " " + result.summary);
                s.partyEvents.push_back(c.name + " " + result.summary);
            }
        }
        if (action.offline) ++s.offlineChanges;
        if (result.changed) saveNow(s, c, index, false);
        s.publishedAt = -1; // show the change right away
    }
    if (cloudSeq > 0) CloudActionsApplied(cloudSeq);

    if (s.offlineChanges > 0) {
        Toast(ICON_FA_CLOUD "  " + std::to_string(s.offlineChanges) + " change" + (s.offlineChanges == 1 ? "" : "s") +
                  " from players while the app was closed",
              ToastKind::Info);
        s.offlineChanges = 0;
    }

    OtherCampaignsTick(s, lanSharing); // the other campaigns' links stay live (#469)

    // Keep the pages current (a couple of times a second; the DM's edits show too).
    const double now = ImGui::GetTime();
    if (now - s.publishedAt < 0.5) return;
    s.publishedAt = now;
    if (now - s.spellTextAt > 60) { // spells missing before the 5etools data loaded get another look
        s.spellText.clear();
        s.itemData.clear();
        s.wildShapes.clear();
        s.conditionText.clear();
        s.spellTextAt = now;
    }
    std::vector<dnd::PartySheet> party =
        buildPartySheets(s, s.characters, {s.xpLeveling, s.encumbrance, s.critDouble}, true);
    if (!s.linksOn) // Player links off for this campaign (#469): its sheets show, its links don't work
        for (auto& m : party) {
            m.token.clear();
            m.ownerJson.clear();
        }
    // Every campaign's characters: the other campaigns' pages use the same level-up data and portraits.
    std::vector<dnd::Character> everyone = s.characters;
    for (auto& c : OtherCampaignCharacters()) everyone.push_back(std::move(c));
    // What Level up on the player pages needs (rebuilt when the party's classes change).
    if (const dnd::ReferenceData* data = LoadedReference()) {
        const std::string signature = dnd::levelUpSignature(everyone) + "@" + std::to_string(data->entries.size()) +
                                      "@" + std::to_string(WorldHomebrewVersion());
        if (signature != s.levelUpSignature) {
            s.levelUpSignature = signature;
            // The world homebrew's source ids, so the builder can tell it from other homebrew.
            std::vector<std::string> worldSources;
            const auto world = nlohmann::json::parse(WorldHomebrewText(), nullptr, false);
            if (world.is_object() && world.contains("_meta"))
                for (const auto& src : world["_meta"].value("sources", nlohmann::json::array()))
                    if (src.is_object() && src.contains("json") && src["json"].is_string())
                        worldSources.push_back(src["json"].get<std::string>());
            auto json = std::make_shared<const std::string>(dnd::levelUpDataJson(*data, everyone, worldSources));
            SetLevelUpData(json);
            CloudPublishLevelUp(json);
        }
    }
    // The portraits (sent again when one changes).
    std::string portraits;
    for (const auto& c : everyone) {
        const std::string path = dnd::portraitPath(c);
        std::error_code ec;
        const auto time = path.empty() ? std::filesystem::file_time_type{}
                                       : std::filesystem::last_write_time(std::filesystem::u8path(path), ec);
        portraits += c.name + "|" + path + "|" +
                     std::to_string(static_cast<long long>(time.time_since_epoch().count())) + "|" + c.lookImage +
                     ";"; // a player's own background picture rides along (#428)
    }
    if (portraits != s.portraitSignature) {
        s.portraitSignature = portraits;
        auto json = std::make_shared<const std::string>(dnd::portraitsJson(everyone));
        SetPortraitData(json);
        CloudPublishPortraits(json);
    }
    const std::string invite = invitePagesJson(s);
    SetInviteData(invite);
    CloudPublishInvite(invite);
    const std::string feed = dnd::rollFeedJson(rollFeed());
    CloudPublishParty(party, feed);
    AddOtherCampaignsTo(party); // the network site serves every campaign's links (#469)
    SetPlayerParty(std::move(party));
    SetRollFeed(feed);
}

void DrawPartyWindow(ToolContext& ctx) {
    SheetState& s = state();
    if (!s.partyWindow) return;
    if (!campaigns().active()) {
        s.partyWindow = false;
        return;
    }
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowSize(ImVec2(em * 39, em * 32), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(ICON_FA_USERS "  Party###party_window", &s.partyWindow)) DrawPartyCards(s, ctx, true);
    ImGui::End();
}

// The narrowest the sheet gets beside a sidebar, in font sizes; below it the sidebar overlays the sheet.
constexpr float kMinSheetEm = 44;

void DrawCharactersPage(ToolContext& ctx) {
    SheetState& s = state();
    const Palette& p = palette();
    CampaignStore& store = campaigns();
    if (!store.active()) {
        ui::EmptyState(ICON_FA_USERS, "Open a campaign on the Campaign page to see its characters.");
        return;
    }
    if (s.generation != store.generation && !s.dirty && s.pendingSave.empty()) reload(s);
    DrawPcNotePrompt(s);
    DrawNewCharacterDialog(s);
    DrawInviteDialog(s);
    if (getenv("DND_CHANGES") && ImGui::GetFrameCount() == 5) OpenCharacterSheet(getenv("DND_CHANGES"));
    if (const auto wanted = TakeCharacterToOpen(); !wanted.empty()) {
        s.selected = wanted;
        s.editing = false;
        s.partyView = false;
    }
    if (std::exchange(newRequested(), false)) {
        newCharacter(s);
        s.partyView = false;
    }

    // Wide enough for the longest button label ("Import from D&D Beyond") at any font size, unless that leaves the
    // sheet under 30 em (a narrow window, or zoomed in): then the list gives way, down to 10 em, and its buttons end
    // in "...".
    const ImGuiStyle& style = ImGui::GetStyle();
    const float em = ImGui::GetFontSize();
    const float listWidth =
        std::min(std::max(em * 13, ImGui::CalcTextSize(ICON_FA_FILE_IMPORT "  Import from D&D Beyond").x +
                                       style.FramePadding.x * 2 + style.WindowPadding.x * 2 + style.ScrollbarSize),
                 std::max(em * 10, ImGui::GetContentRegionAvail().x - em * 30));
    ui::BeginPanel("char_list", ImVec2(listWidth, 0));
    DrawList(s);
    ui::EndPanel();
    ImGui::SameLine();
    const auto selected =
        std::find_if(s.characters.begin(), s.characters.end(), [&s](const auto& c) { return c.name == s.selected; });
    const bool managing = s.manageSpells && !s.partyView && selected != s.characters.end();
    const bool detailing = !managing && !s.detailKind.empty() && !s.partyView && selected != s.characters.end();
    const float feedWidth = ImGui::GetFontSize() * (managing || detailing ? 24 : 16);
    const bool showFeed = managing || detailing ||
                          (s.feedOpen && !s.partyView && selected != s.characters.end() &&
                           ImGui::GetContentRegionAvail().x > ImGui::GetFontSize() * 68);
    // Below a readable sheet width, the details or Manage spells sidebar floats over the sheet's right edge,
    // like D&D Beyond's, instead of squeezing the sheet (#353). The roll feed hides there instead (above).
    const bool overlay =
        (managing || detailing) && ImGui::GetContentRegionAvail().x - feedWidth - ImGui::GetStyle().ItemSpacing.x <
                                       ImGui::GetFontSize() * kMinSheetEm;
    // The character's own look (#425): its theme and colors for the sheet, as on its player page.
    const bool look =
        !s.partyView && selected != s.characters.end() &&
        (!selected->lookTheme.empty() || !selected->lookAccent.empty() || !selected->lookBackground.empty() ||
         !selected->lookFrame.empty() || !selected->lookImage.empty());
    if (look) {
        PushLook(selected->lookTheme, selected->lookAccent, selected->lookBackground, selected->lookFrame);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, p.background);
    }
    ImGui::BeginChild("sheet", ImVec2(showFeed && !overlay ? -(feedWidth + ImGui::GetStyle().ItemSpacing.x) : 0, 0),
                      look ? ImGuiChildFlags_AlwaysUseWindowPadding : 0);
    if (look) ImGui::PopStyleColor();
    if (look && !selected->lookImage.empty()) {
        // The background picture (#427), as the page has it: fixed behind the sheet (it fills the panel and doesn't
        // scroll), dimmed by the look's background color.
        const Texture pic = chars::SheetPicture(*selected);
        if (pic.valid()) {
            const ImVec2 a = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
            const ImVec2 b(a.x + size.x, a.y + size.y);
            const float scale =
                std::max(size.x / static_cast<float>(pic.width), size.y / static_cast<float>(pic.height));
            const float u = size.x / (static_cast<float>(pic.width) * scale),
                        v = size.y / (static_cast<float>(pic.height) * scale);
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddImage(pic.id, a, b, ImVec2((1 - u) * 0.5f, (1 - v) * 0.5f),
                           ImVec2((1 + u) * 0.5f, (1 + v) * 0.5f));
            draw->AddRectFilled(a, b, ImGui::GetColorU32(ui::WithAlpha(p.background, 0.72f)));
        }
    }
    if (s.partyView) {
        DrawPartyCards(s, ctx, false);
        ImGui::EndChild();
        DrawDdbImportDialog();
        return;
    }
    const auto it = selected;
    if (it == s.characters.end()) {
        ImGui::TextColored(p.textMuted, "Pick a character, or make a new one.");
        ImGui::EndChild();
        DrawDdbImportDialog();
        return;
    }
    dnd::Character& c = *it;
    const auto index = static_cast<std::size_t>(it - s.characters.begin());
    s.d20Penalty = dnd::exhaustionD20Penalty(c);

    DrawSheetHeader(s, c, index);
    ImGui::Spacing();
    if (!c.buildState.empty()) {
        DrawBuilderCard(s, c);
        ImGui::Spacing();
    }
    if (c.buildState != "building") {
        if (s.editing) {
            DrawIdentity(s, c);
            ImGui::Spacing();
        }

        ImGui::Spacing();
        DrawCombatNumbers(s, c, ctx.dpiScale);
        DrawStatusAndScores(s, c, ctx.dpiScale);
        ImGui::Spacing();
        DrawSkills(s, c);
        ImGui::Spacing();
        if (!s.editing) {
            DrawProficiencies(c);
            ImGui::Spacing();
        }

        const std::string companions =
            c.companions.empty() ? "Companions" : "Companions (" + std::to_string(c.companions.size()) + ")";
        const bool iconsOnly = !ui::TabNamesFit({ICON_FA_KHANDA "  Actions", ICON_FA_WAND_SPARKLES "  Spells",
                                                 ICON_FA_SACK_DOLLAR "  Inventory", ICON_FA_SCROLL "  Features",
                                                 ICON_FA_PAW "  " + companions, ICON_FA_ID_CARD "  Background",
                                                 ICON_FA_FEATHER "  Notes", ICON_FA_USER_SECRET "  DM"});
        const std::string wantTab = std::exchange(sheetTabToOpen(), std::string());
        const auto pick = [&wantTab](const char* id) {
            return wantTab == id ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        };
        if (ImGui::BeginTabBar("sheet_tabs")) {
            if (ui::TabItem(ICON_FA_KHANDA, "Actions", "actions", iconsOnly, pick("actions"))) {
                DrawActions(s, c);
                ImGui::EndTabItem();
            }
            if (ui::TabItem(ICON_FA_WAND_SPARKLES, "Spells", "spells", iconsOnly, pick("spells"))) {
                DrawSpells(s, c, ctx);
                ImGui::EndTabItem();
            }
            if (ui::TabItem(ICON_FA_SACK_DOLLAR, "Inventory", "inventory", iconsOnly, pick("inventory"))) {
                DrawInventory(s, c);
                ImGui::EndTabItem();
            }
            if (ui::TabItem(ICON_FA_SCROLL, "Features", "features", iconsOnly, pick("features"))) {
                DrawFeatures(s, c, ctx);
                ImGui::EndTabItem();
            }
            if (ui::TabItem(ICON_FA_PAW, companions, "companions", iconsOnly, pick("companions"))) {
                DrawCompanions(s, c, ctx);
                ImGui::EndTabItem();
            }
            if (ui::TabItem(ICON_FA_ID_CARD, "Background", "background", iconsOnly, pick("background"))) {
                DrawBackground(s, c);
                ImGui::EndTabItem();
            }
            if (ui::TabItem(ICON_FA_FEATHER, "Notes", "notes", iconsOnly, pick("notes"))) {
                DrawNotes(s, c);
                ImGui::EndTabItem();
            }
            if (ui::TabItem(ICON_FA_USER_SECRET, "DM", "dm", iconsOnly, pick("dm"))) {
                DrawDmTab(s, c);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    } // not while the player builds it
    ImGui::EndChild();
    if (look) PopLook();
    if (overlay) {
        // A transparent window over the sheet, drawn after it (so on top, and first to take the mouse); the
        // margin on its left holds the panel's shadow over the sheet.
        const ImVec2 sheetMax = ImGui::GetItemRectMax();
        const float margin = Px(ds::kSpace2);
        ImGui::SetCursorScreenPos(ImVec2(sheetMax.x - feedWidth - margin, ImGui::GetItemRectMin().y));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::BeginChild("sidebar_overlay", ImVec2(feedWidth + margin, ImGui::GetItemRectSize().y), 0,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::SetCursorPos(ImVec2(margin, 0));
        if (managing)
            DrawManageSpells(s, c, ctx, feedWidth);
        else
            DrawDetails(s, c, ctx, feedWidth);
        ImGui::EndChild();
    } else if (showFeed) {
        ImGui::SameLine();
        if (managing)
            DrawManageSpells(s, c, ctx, feedWidth);
        else if (detailing)
            DrawDetails(s, c, ctx, feedWidth);
        else
            DrawRollFeed(s, c, feedWidth);
    }

    // Save shortly after the last change (not while a text field is being typed in).
    if (s.dirty && ImGui::GetTime() - s.dirtyAt > 0.8 && !ImGui::IsAnyItemActive()) saveNow(s, c, index);
    DrawDdbImportDialog();
}

} // namespace MyApp

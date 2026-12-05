// Characters page: the campaign's characters on the left, the open character's sheet on the right
// (header with HP, AC, scores, saves and skills; tabs for actions, spells, inventory, features and
// notes). Everything is editable; changes are saved to the character file shortly after.

#include "core/campaign.h"
#include "core/campaign_stats.h"
#include "core/character.h"
#include "core/character_pdf.h"
#include "core/companion.h"
#include "core/dice_roller.h"
#include "core/effect_table.h"
#include "core/encounter.h"
#include "core/handout.h"
#include "core/level_up.h"
#include "core/log.h"
#include "core/party_sync.h"
#include "core/player_sheet.h"
#include "core/process.h"
#include "core/reference.h"
#include "core/statblock.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/cloud_sync.h"
#include "ui/ddb_import_dialog.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/internet_share.h"
#include "ui/markdown_view.h"
#include "ui/monsters.h"
#include "ui/reference_view.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <portable-file-dialogs.h>

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace MyApp {

namespace {

// A feature's text (markdown: bold, lists and tables from the imports and the 5etools data).
void DrawFeatureText(const std::string& text) {
    MarkdownContext md;
    RenderMarkdown(text, md);
}

constexpr const char* kPage = "characters";

struct SheetState {
    int generation = -1;                       // campaign store generation the list was loaded for
    std::unique_ptr<pfd::save_file> pdfPicker; // Export PDF: where to save it
    std::string pdfCharacter;                  // ...for this character
    std::vector<dnd::Character> characters;
    std::vector<dnd::FileStamp> stamps;
    std::string selected; // character name
    bool editing = false;
    bool dirty = false;
    double dirtyAt = 0;
    int hpAmount = 1;
    int damageType = 0;       // 0 untyped, else 1 + an index in kDamageTypes
    int maxHpChange = 0;      // the Max HP popup's value
    int xpAward = 0;          // the Award XP / Add XP popups' value
    bool xpLeveling = false;  // the campaign levels by XP (Campaign.md "leveling: xp"), else by milestone
    bool encumbrance = false; // the campaign tracks carried weight (Campaign.md "encumbrance: on")
    bool critDouble = false;  // crits roll double dice (Campaign.md "crit: double"), else max + roll
    std::string newSpell;
    std::string openSpell; // spell whose details are shown
    // Player pages
    std::map<std::string, std::vector<std::string>> playerRolls; // token -> latest rolls, newest first
    std::map<std::string, std::string> spellText;                // "name|edition" -> details (markdown)
    std::map<std::string, std::optional<std::pair<dnd::CharacterEffect, bool>>> itemData; // "name|edition" -> effect
    std::map<std::string, bool> itemAttune;        // "name|edition" -> the 5etools item requires attunement
    std::map<std::string, std::string> itemRarity; // "name|edition" -> the 5etools item's rarity ("" = mundane)
    int inventoryView = 0;                         // 0 all items, 1 attunement
    std::map<std::string, std::vector<dnd::WildShape>> wildShapes; // druid "name|limit" -> the beasts allowed now
    std::map<std::string, std::string> conditionText;              // "name|edition" -> rules (5etools)
    double spellTextAt = 0;                                        // when the cache was started
    int actionFilter = 0;                                          // Actions tab chip (ActionFilter)
    struct SpellRow {
        bool found = false;
        std::string time, range, school, save, dice; // save: "DEX" for a saving throw spell
        bool attack = false;                         // a spell attack
        bool concentration = false;                  // its duration is "Concentration, ..."
        bool ritual = false;
        std::string components;    // "V, S, M (a pinch of salt)"
        std::string duration;      // "Concentration, up to 1 minute"
        dnd::SpellScaling scaling; // upcasting and cantrip growth
    };
    std::string pcPromptName;               // the PC note prompt's character
    int pcPromptLink = -1;                  // the existing PC note picked in it
    bool removePcNote = false;              // the Remove dialog's "also the PC note"
    std::string spellSearch, featureSearch; // filters on the Spells and Features tabs
    int d20Penalty = 0;                     // exhaustion (2024) on the sheet being drawn
    std::vector<int> recoverPick;           // slot levels picked for Arcane / Natural Recovery
    std::vector<std::string> partyEvents;   // this run's notable events for the party recap ("Icarus took a long rest")
    std::map<std::string, int> levelsAtStart;      // each character's level when this run first saw them
    std::string effectOfferFor;                    // the character offered built-in effects (after a cast)
    std::vector<dnd::CharacterEffect> effectOffer; // Bless, Rage... from the effect table
    std::string concCheckFor;                      // the character who must make a concentration save (after damage)
    int concCheckDc = 0;
    std::map<std::string, SpellRow> spellRows;            // "name|edition" -> the table's columns
    std::string levelUpSignature;                         // what the level-up data was built for
    std::map<std::string, std::string> subclassSpellsFor; // name -> what its subclass spells were granted for
    std::string portraitSignature;                        // what the portraits sent to the pages were built from
    double publishedAt = -1;
    int offlineChanges = 0;                         // players' changes from while the app was closed, not yet announced
    std::unique_ptr<pfd::open_file> portraitPicker; // the DM choosing a portrait
    std::string portraitFor;                        // ...for this character
    std::string detailKind,
        detailName;            // the details sidebar: "rule", "spell", "feature", "item", "attack", "condition"
    int detailEdition = 0;     // a spell's edition (0 = the character's)
    bool manageSpells = false; // the Manage spells sidebar (in place of the rolls)
    std::string manageQuery, manageDetails;                         // its search; the spell row opened ("ed|name")
    int manageEdition = 0;                                          // 0 = both, else 2014 or 2024
    std::map<std::string, std::vector<dnd::ClassSpell>> classLists; // "ed|class" -> its spells
    std::size_t classListsAt = 0;                                   // the reference data size they were read at
    bool feedOpen = true;                                           // the roll feed beside the sheet
    int backgroundFilter = 0; // the Background tab's chips: all, background, characteristics, appearance
    int feedKind = 0;         // its filter: all, attacks, damage...
    // Party overview and the encounter sync
    bool partyView = false;
    bool partyWindow = false;
    std::map<std::string, dnd::CombatState> synced; // character name -> state at the last sync
    std::vector<std::string> pendingSave;           // characters changed by the encounter tracker
    double pendingAt = 0;
};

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
    s.stamps.clear();
    for (const auto& c : s.characters) {
        s.stamps.push_back(dnd::fileStamp(c.file));
        s.levelsAtStart.emplace(c.name, c.level()); // the first time only
    }
    if (!s.characters.empty() &&
        std::none_of(s.characters.begin(), s.characters.end(), [&s](const auto& c) { return c.name == s.selected; }))
        s.selected = s.characters.front().name;
}

// Portrait downloads (D&D Beyond avatars), off the UI thread. Each address is tried once a session.
struct PortraitJobs {
    std::mutex mutex;
    std::set<std::string> started;                             // addresses
    std::vector<std::pair<std::string, std::string>> finished; // address, file in the characters folder ("" = failed)
};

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

void saveNow(SheetState& s, dnd::Character& c, std::size_t index, bool select = true) {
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
    if (!s.portraitPicker || !s.portraitPicker->ready(0)) return;
    const auto files = s.portraitPicker->result();
    s.portraitPicker.reset();
    if (files.empty()) return;
    for (auto& c : s.characters) {
        if (c.name != s.portraitFor || c.file.empty()) continue;
        const std::filesystem::path from = std::filesystem::u8path(files.front());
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
                                        std::vector<std::string>* playerRolls = nullptr, bool effects = true) {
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
constexpr const char* kAdvantageTip = "\nShift-click: advantage, Ctrl-click: disadvantage";

// The "New character" dialog: a builder slot with its rules, or a blank sheet.
struct NewCharacterForm {
    bool open = false;
    int mode = 0; // 0 = the player builds it step by step, 1 = a blank sheet
    std::string name, player;
    int edition = 2024;
    int level = 1;
    bool methods[4] = {true, true, true, true}; // builderMethods() order
    int books = 0;                              // 0 = all books, 1 = core books
    bool worldHomebrew = true, otherHomebrew = true;
};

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
        AskForPcNote(c.name);
    } else {
        Toast("Couldn't create the character: " + error, ToastKind::Error);
    }
}

// ---- List ------------------------------------------------------------------------------------

void DrawList(SheetState& s) {
    const Palette& p = palette();
    if (ImGui::Selectable(ICON_FA_USERS "  Party overview", s.partyView, 0, ImVec2(0, ImGui::GetFontSize() * 1.6f)))
        s.partyView = true;
    ImGui::Separator();
    for (const auto& c : s.characters) {
        const bool open = !s.partyView && c.name == s.selected;
        std::string label = c.name + "##char";
        if (ImGui::Selectable(label.c_str(), open, 0, ImVec2(0, ImGui::GetFontSize() * 2.8f))) {
            s.selected = c.name;
            s.editing = false;
            s.partyView = false;
        }
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(min, ImVec2(max.x - 4, max.y), true);
        const std::string line = c.buildState == "building"  ? ICON_FA_HAMMER " Being built"
                                 : c.buildState == "pending" ? ICON_FA_HOURGLASS_HALF " Waiting for your approval"
                                                             : c.classLine();
        draw->AddText(ImVec2(min.x + 6, min.y + ImGui::GetFontSize() * 1.15f),
                      ImGui::GetColorU32(c.buildState.empty() ? p.textMuted : p.warning), line.c_str());
        draw->PopClipRect();
        // At a glance: AC on the name's row, and a thin HP bar along the bottom.
        const float em = ImGui::GetFontSize();
        const std::string ac = ICON_FA_SHIELD_HALVED " " + std::to_string(c.armorClass);
        const float acWidth = ImGui::CalcTextSize(ac.c_str()).x;
        draw->AddText(ImVec2(max.x - acWidth - 8, min.y + 2), ImGui::GetColorU32(p.textMuted), ac.c_str());
        const float fraction = std::clamp(static_cast<float>(c.hp) / static_cast<float>(c.currentMaxHp()), 0.0f, 1.0f);
        const ImVec4 hpColor = fraction > 0.5f ? p.success : fraction > 0.25f ? p.warning : p.danger;
        const ImVec2 bar0(min.x + 6, max.y - em * 0.32f), bar1(max.x - 8, max.y - em * 0.32f + 4);
        draw->AddRectFilled(bar0, bar1, ImGui::GetColorU32(ui::WithAlpha(p.textMuted, 0.25f)), 2.0f);
        if (fraction > 0)
            draw->AddRectFilled(bar0, ImVec2(bar0.x + (bar1.x - bar0.x) * fraction, bar1.y),
                                ImGui::GetColorU32(hpColor), 2.0f);
        ui::Tooltip((c.classLine() + "\nHP " + std::to_string(c.hp) + " / " + std::to_string(c.currentMaxHp()) +
                     (c.tempHp > 0 ? " (+" + std::to_string(c.tempHp) + " temp)" : "") + ", AC " +
                     std::to_string(c.armorClass))
                        .c_str());
    }
    if (s.characters.empty()) ImGui::TextColored(p.textMuted, "No characters yet.");
    ImGui::Spacing();
    if (ImGui::Button(ICON_FA_USER_PLUS "  New character", ImVec2(-1, 0))) newCharacter(s);
    if (ImGui::Button(ICON_FA_FILE_IMPORT "  Import from D&D Beyond", ImVec2(-1, 0))) OpenDdbImport();
}

// ---- Header ----------------------------------------------------------------------------------

bool EditInt(const char* label, int& value, int min, int max, float width = 0) {
    ImGui::SetNextItemWidth(width > 0 ? width : ImGui::GetFontSize() * 6);
    if (!ImGui::InputInt(label, &value)) return false;
    value = std::clamp(value, min, max);
    return true;
}

void DrawIdentity(SheetState& s, dnd::Character& c) { // edit mode (the header bar shows these otherwise)
    bool changed = false;
    const float w = ImGui::GetFontSize() * 12;
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Name", &c.name);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Player", &c.player);
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Species", &c.species);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Background", &c.background);
    ImGui::SetNextItemWidth(w);
    changed |= ImGui::InputText("Alignment", &c.alignment);
    ImGui::SameLine();
    int edition = c.edition == 2024 ? 1 : 0;
    const char* editions[] = {"2014 rules", "2024 rules"};
    if (ui::SegmentedControl("sheet_edition", editions, 2, &edition)) {
        c.edition = edition == 1 ? 2024 : 2014;
        changed = true;
    }
    ImGui::BeginDisabled(s.portraitPicker != nullptr || !pfd::settings::available());
    if (ImGui::Button(ICON_FA_IMAGE "  Portrait...")) {
        s.portraitFor = c.name;
        s.portraitPicker =
            std::make_unique<pfd::open_file>("Choose a portrait for " + c.name, "",
                                             std::vector<std::string>{"Images", "*.png *.jpg *.jpeg *.gif *.bmp"});
    }
    ImGui::EndDisabled();
    if (!c.portrait.empty()) {
        ImGui::SameLine();
        if (ImGui::Button("Remove portrait")) {
            c.portrait.clear();
            changed = true;
        }
    }
    ui::SectionLabel("Classes");
    int remove = -1;
    for (std::size_t i = 0; i < c.classes.size(); ++i) {
        auto& k = c.classes[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        changed |= ImGui::InputText("##class", &k.name);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
        changed |= ImGui::InputTextWithHint("##sub", "Subclass", &k.subclass);
        ImGui::SameLine();
        changed |= EditInt("Level", k.level, 1, 20, ImGui::GetFontSize() * 5.5f);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4);
        const char* dice[] = {"d6", "d8", "d10", "d12"};
        int die = k.hitDie == 6 ? 0 : k.hitDie == 10 ? 2 : k.hitDie == 12 ? 3 : 1;
        if (ImGui::Combo("Hit die", &die, dice, 4)) {
            k.hitDie = die == 0 ? 6 : die == 2 ? 10 : die == 3 ? 12 : 8;
            changed = true;
        }
        if (c.classes.size() > 1) {
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##remove_class")) remove = static_cast<int>(i);
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.classes.erase(c.classes.begin() + remove);
        changed = true;
    }
    if (ImGui::SmallButton(ICON_FA_PLUS " Add a class")) {
        c.classes.push_back({"Wizard", "", 1, 6, 0});
        changed = true;
    }
    if (changed) markDirty(s);
}

void DrawResourcePips(SheetState& s, int max, int& used, const char* id);

// A condition's rules from the 5etools data ("" when it isn't loaded or has none).
const std::string& conditionRules(SheetState& s, const std::string& name, int edition) {
    const std::string key = name + "|" + std::to_string(edition);
    auto it = s.conditionText.find(key);
    if (it == s.conditionText.end()) {
        const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Condition, name, edition);
        std::string text = entry ? dnd::nodesMarkdown(entry->body) : "";
        while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
        it = s.conditionText.emplace(key, text).first;
    }
    return it->second;
}

void conditionTooltip(SheetState& s, const std::string& name, int edition) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) return;
    const std::string& text = conditionRules(s, name, edition);
    if (text.empty()) return;
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 26, 0));
    ImGui::BeginTooltip();
    ImGui::TextColored(palette().accent, "%s", name.c_str());
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}
void SpendHitDie(dnd::Character& c, dnd::CharacterClass& k);
void DrawHitDiceBoxes(const dnd::Character& c, std::size_t index);
void SpendChosenHitDice(dnd::Character& c);
void ResetChosenHitDice(const dnd::Character& c);
void DrawSlotRecovery(SheetState& s, dnd::Character& c);

// HP changes on the sheet: Undo in the toast, and a concentration save after damage.
struct HpSnapshot {
    std::string name;
    int hp, tempHp, successes, failures;
    std::string concentration;
};

void afterHpChange(SheetState& s, dnd::Character& c, const HpSnapshot& before, int damage) {
    markDirty(s);
    if (damage > 0 && !before.concentration.empty()) {
        if (dnd::checkConcentration(c)) {
            Toast(c.name + " lost concentration on " + before.concentration, ToastKind::Warning);
        } else {
            s.concCheckFor = c.name;
            s.concCheckDc = dnd::concentrationDc(damage);
        }
    }
    const int change = (c.hp + c.tempHp) - (before.hp + before.tempHp);
    if (change == 0 && c.tempHp == before.tempHp) return;
    const std::string what = c.tempHp != before.tempHp && c.hp == before.hp
                                 ? std::to_string(c.tempHp) + " temp HP"
                                 : (change > 0 ? "+" : "") + std::to_string(change) + " HP";
    Toast(c.name + ": " + what, ToastKind::Info, [before]() {
        SheetState& st = state();
        for (auto& ch : st.characters)
            if (ch.name == before.name) {
                ch.hp = before.hp;
                ch.tempHp = before.tempHp;
                ch.deathSaveSuccesses = before.successes;
                ch.deathSaveFailures = before.failures;
                ch.concentration = before.concentration;
                if (st.concCheckFor == ch.name) st.concCheckFor.clear();
                st.selected = ch.name;
                markDirty(st);
            }
    });
}

std::optional<dnd::DiceRollResult> roll(const dnd::Character& c, const std::string& what, const std::string& formula,
                                        std::vector<std::string>* made, bool effects);

// The fields of an effect, for "+ Effect" and an item's effect (`timed`: rounds, rest and concentration).
void EditEffectFields(dnd::CharacterEffect& e, bool timed) {
    const float w = ImGui::GetFontSize() * 14;
    const auto text = [&](const char* label, std::string& value, const char* hint) {
        ImGui::SetNextItemWidth(w);
        ImGui::InputTextWithHint(label, hint, &value);
    };
    const auto number = [&](const char* label, int& value, int step, int lo, int hi) {
        ImGui::SetNextItemWidth(w);
        ImGui::InputInt(label, &value, step);
        value = std::clamp(value, lo, hi);
    };
    text("Name", e.name, "Bless");
    text("Source", e.source, "Spell, Feature, Item, Custom");
    number("AC bonus", e.ac, 1, -20, 20);
    number("Speed (ft.)", e.speed, 5, -200, 200);
    number("Speed %", e.speedPercent, 50, 0, 400);
    text("Attack rolls", e.attack, "+1d4");
    text("Damage rolls", e.damage, "+1d6");
    text("Saving throws", e.save, "+1d4");
    text("Ability checks", e.check, "+2");
    text("Advantage on", e.advantage, "attacks, dex saves, checks");
    text("Disadvantage on", e.disadvantage, "attacks, saves");
    text("Resistance to", e.resist, "fire, cold");
    text("Notes", e.notes, "");
    if (ImGui::TreeNode("Ability scores")) {
        static const char* kNames[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
        for (std::size_t i = 0; i < 6; ++i) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
            ImGui::InputInt((std::string(kNames[i]) + " at least").c_str(), &e.abilitySet[i], 0);
            e.abilitySet[i] = std::clamp(e.abilitySet[i], 0, 30);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
            ImGui::InputInt("bonus", &e.abilityBonus[i], 0);
            e.abilityBonus[i] = std::clamp(e.abilityBonus[i], -10, 10);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    if (!timed) return;
    number("Rounds", e.rounds, 1, 0, 14400);
    int until = e.until == "short" ? 1 : e.until == "long" ? 2 : 0;
    ImGui::SetNextItemWidth(w);
    if (ImGui::Combo("Ends", &until, "When removed\0On a short rest\0On a long rest\0"))
        e.until = until == 1 ? "short" : until == 2 ? "long" : "";
    ImGui::Checkbox("Ends with concentration on a spell of this name", &e.concentration);
}

// The beasts a Druid can Wild Shape into now (for the player page), cached by name, limit and edition.
const std::vector<dnd::WildShape>& wildShapesFor(SheetState& s, const dnd::Character& c) {
    static const std::vector<dnd::WildShape> kNone;
    if (std::none_of(c.classes.begin(), c.classes.end(),
                     [](const dnd::CharacterClass& k) { return dnd::toLower(k.name) == "druid" && k.level >= 2; }))
        return kNone;
    const std::string key = c.name + "|" + dnd::wildShapeLimit(c) + "|" + std::to_string(c.edition);
    auto cached = s.wildShapes.find(key);
    if (cached == s.wildShapes.end()) {
        std::vector<dnd::WildShape> list;
        for (const dnd::Monster* m : MonstersForEdition())
            if (list.size() < 150 && dnd::canWildShapeInto(c, *m)) list.push_back(dnd::wildShapeFrom(*m));
        cached = s.wildShapes.emplace(key, std::move(list)).first;
    }
    return cached->second;
}

// The 5etools item data's effect for an item ("name|edition" cached): its bonuses and whether it needs attunement.
const std::optional<std::pair<dnd::CharacterEffect, bool>>& itemDataFor(SheetState& s, const std::string& name,
                                                                        int edition) {
    const std::string key = name + "|" + std::to_string(edition);
    auto cached = s.itemData.find(key);
    if (cached == s.itemData.end()) {
        const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Item, name, edition);
        bool attune = false;
        auto e = dnd::itemEffect(name, entry ? entry->raw : "", &attune);
        cached = s.itemData.emplace(key, e ? std::optional(std::make_pair(*e, attune)) : std::nullopt).first;
    }
    return cached->second;
}

void OpenDetails(SheetState& s, const std::string& kind, const std::string& name, int edition = 0);

// Artificer infusions from the 5etools data (optional features of type "AI"), parsed once per data load.
struct InfusionInfo {
    std::string name, source, item, text; // item: what it can go in ("A suit of armor or a shield")
    int level = 0;                        // the Artificer level it needs
};
const std::vector<InfusionInfo>& infusionList() {
    static const dnd::ReferenceData* parsedFor = nullptr;
    static std::size_t parsedSize = 0; // the data can reload in place
    static std::vector<InfusionInfo> list;
    const dnd::ReferenceData* data = LoadedReference();
    const std::size_t size = data ? data->optionalFeaturesJson.size() : 0;
    if (data == parsedFor && size == parsedSize) return list;
    parsedFor = data;
    parsedSize = size;
    list.clear();
    if (!data || data->optionalFeaturesJson.empty()) return list;
    const auto all = nlohmann::json::parse(data->optionalFeaturesJson, nullptr, false);
    if (!all.is_array()) return list;
    for (const auto& o : all) {
        const auto types = o.value("types", nlohmann::json::array());
        if (std::find(types.begin(), types.end(), "AI") == types.end()) continue;
        InfusionInfo info{o.value("name", ""), o.value("source", ""), "", o.value("text", ""), 0};
        const auto& pre = o.contains("pre") ? o["pre"] : nlohmann::json();
        if (pre.is_array())
            for (const auto& p : pre) {
                if (!p.is_object()) continue;
                if (p.contains("level") && p["level"].is_object()) info.level = p["level"].value("level", 0);
                if (p.contains("item") && p["item"].is_array() && !p["item"].empty() && p["item"][0].is_string())
                    info.item = p["item"][0].get<std::string>();
            }
        list.push_back(std::move(info));
    }
    std::sort(list.begin(), list.end(), [](const InfusionInfo& a, const InfusionInfo& b) { return a.name < b.name; });
    return list;
}
const InfusionInfo* findInfusion(const std::string& name) {
    for (const auto& i : infusionList())
        if (i.name == name) return &i;
    return nullptr;
}
int artificerLevel(const dnd::Character& c) {
    for (const auto& k : c.classes)
        if (dnd::toLower(k.name) == "artificer") return k.level;
    return 0;
}

// The Infusions view (Artificers): the infusions known, each put in an item or not, and new ones to learn.
void DrawInfusions(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const auto [known, active] = dnd::infusionLimits(c);
    const auto infused =
        std::count_if(c.infusions.begin(), c.infusions.end(), [](const auto& x) { return !x.item.empty(); });
    ImGui::TextColored(p.textMuted, "Infusions known %zu of %d  \xc2\xb7  Infused items %d of %d", c.infusions.size(),
                       known, static_cast<int>(infused), active);
    int forget = -1;
    for (std::size_t i = 0; i < c.infusions.size(); ++i) {
        auto& inf = c.infusions[i];
        ImGui::PushID(static_cast<int>(i));
        ui::BeginCard("inf");
        if (ImGui::Selectable(inf.name.c_str(), false, 0,
                              ImVec2(ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 15, 0)))
            OpenDetails(s, "infusion", inf.name);
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFontSize() * 14);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
        if (ImGui::BeginCombo("##item", inf.item.empty() ? "Not in an item" : inf.item.c_str())) {
            if (ImGui::Selectable("Not in an item", inf.item.empty())) {
                inf.item.clear();
                markDirty(s);
            }
            for (const auto& it : c.items) {
                const bool taken = std::any_of(c.infusions.begin(), c.infusions.end(),
                                               [&](const auto& x) { return &x != &inf && x.item == it.name; });
                const bool full = inf.item.empty() && infused >= active;
                if (ImGui::Selectable(it.name.c_str(), inf.item == it.name,
                                      taken || full ? ImGuiSelectableFlags_Disabled : 0)) {
                    inf.item = it.name;
                    markDirty(s);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##forget")) forget = static_cast<int>(i);
        ui::Tooltip("Forget this infusion (you can replace one when you gain an Artificer level)");
        if (const InfusionInfo* info = findInfusion(inf.name); info && !info->item.empty())
            ImGui::TextColored(p.textMuted, "Item: %s", info->item.c_str());
        ui::EndCard();
        ImGui::PopID();
    }
    if (forget >= 0) {
        c.infusions.erase(c.infusions.begin() + forget);
        markDirty(s);
    }
    if (c.infusions.empty()) ImGui::TextColored(p.textMuted, "No infusions yet.");
    ImGui::BeginDisabled(static_cast<int>(c.infusions.size()) >= known);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
    if (ImGui::BeginCombo("##learn", ICON_FA_PLUS "  Learn an infusion", ImGuiComboFlags_HeightLarge)) {
        const int level = artificerLevel(c);
        if (infusionList().empty()) ImGui::TextColored(p.textMuted, "Load the 5etools data in Settings.");
        for (const auto& info : infusionList()) {
            if (std::any_of(c.infusions.begin(), c.infusions.end(), [&](const auto& x) { return x.name == info.name; }))
                continue;
            const bool locked = info.level > level;
            const std::string label = info.name + (locked ? "  (level " + std::to_string(info.level) + ")" : "");
            if (ImGui::Selectable(label.c_str(), false, locked ? ImGuiSelectableFlags_Disabled : 0)) {
                c.infusions.push_back({info.name, ""});
                markDirty(s);
            }
            if (!info.item.empty()) ui::Tooltip(info.item.c_str());
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
}

// Whether an item can be attuned: D&D Beyond or its effect says so, it's attuned now, or the 5etools item
// requires attunement.
bool attunable(SheetState& s, const dnd::CharacterItem& item, int edition) {
    if (item.needsAttunement || item.attuned) return true;
    const std::string key = item.name + "|" + std::to_string(edition);
    auto cached = s.itemAttune.find(key);
    if (cached == s.itemAttune.end()) {
        bool attune = false;
        if (const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Item, item.name, edition)) {
            const auto j = nlohmann::json::parse(entry->raw, nullptr, false);
            attune = j.is_object() && j.contains("reqAttune") && (j["reqAttune"].is_string() || j["reqAttune"] == true);
        }
        cached = s.itemAttune.emplace(key, attune).first;
    }
    return cached->second;
}

// An item's rarity in lower case ("rare"), from D&D Beyond or the 5etools data; "" for mundane gear.
std::string rarityOf(SheetState& s, const dnd::CharacterItem& item, int edition) {
    std::string r = dnd::toLower(item.rarity);
    if (r.empty()) {
        const std::string key = item.name + "|" + std::to_string(edition);
        auto cached = s.itemRarity.find(key);
        if (cached == s.itemRarity.end()) {
            const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Item, item.name, edition);
            const auto f = entry ? entry->filters.find("rarity") : decltype(entry->filters.end()){};
            cached = s.itemRarity.emplace(key, entry && f != entry->filters.end() ? dnd::toLower(f->second) : "").first;
        }
        r = cached->second;
    }
    return r == "none" || r == "common" || r == "unknown" ? "" : r;
}

// An item's type line, D&D Beyond style: "Weapon (shortsword), rare (requires attunement by a wizard)".
std::string itemTypeLine(const dnd::CharacterItem& item, bool attune) {
    std::string line = item.type;
    if (!item.rarity.empty())
        line += (line.empty() ? "" : ", ") + (line.empty() ? item.rarity : dnd::toLower(item.rarity));
    if (attune)
        line += std::string(line.empty() ? "Requires attunement" : " (requires attunement") +
                (item.attunementNote.empty() ? "" : " " + item.attunementNote) + (line.empty() ? "" : ")");
    return line;
}

// A duration in rounds as text: "7 rnd", "10 min", "8 h".
std::string roundsText(int rounds) {
    if (rounds >= 600 && rounds % 600 == 0) return std::to_string(rounds / 600) + " h";
    if (rounds >= 10 && rounds % 10 == 0) return std::to_string(rounds / 10) + " min";
    return std::to_string(rounds) + " rnd";
}

// After casting a spell or using a feature with a built-in effect: offer to apply it (not when it's already on).
void offerEffects(SheetState& s, const dnd::Character& c, const std::string& name) {
    auto found = dnd::builtInEffects(c, name);
    found.erase(std::remove_if(found.begin(), found.end(),
                               [&c](const dnd::CharacterEffect& e) {
                                   return std::any_of(c.effects.begin(), c.effects.end(),
                                                      [&e](const dnd::CharacterEffect& x) { return x.name == e.name; });
                               }),
                found.end());
    if (found.empty()) return;
    s.effectOfferFor = c.name;
    s.effectOffer = std::move(found);
}

// Active effects as chips (x ends one), and "+ Effect" for a custom one: a buff, a curse, a homebrew boon.
void DrawEffects(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    int remove = -1;
    for (std::size_t i = 0; i < c.effects.size(); ++i) {
        bool closed = false;
        ImGui::PushID(1000 + static_cast<int>(i));
        const auto& e = c.effects[i];
        ui::Chip((ICON_FA_WAND_MAGIC_SPARKLES " " + e.name + (e.rounds > 0 ? " " + roundsText(e.rounds) : "")).c_str(),
                 p.accent, true, &closed);
        ui::Tooltip(dnd::effectSummary(c.effects[i]).c_str());
        ImGui::PopID();
        if (closed) remove = static_cast<int>(i);
        ImGui::SameLine();
    }
    if (remove >= 0) {
        c.effects.erase(c.effects.begin() + remove);
        markDirty(s);
    }
    for (std::size_t i = 0; i < c.items.size(); ++i) { // items' always-on effects (edited in the inventory)
        const auto& item = c.items[i];
        if (!item.effect || !item.equipped || (item.needsAttunement && !item.attuned)) continue;
        ImGui::PushID(3000 + static_cast<int>(i));
        ui::Chip((ICON_FA_WAND_MAGIC_SPARKLES " " + item.name).c_str(), p.textMuted, false, nullptr);
        ui::Tooltip(
            (dnd::effectSummary(*item.effect) + "\nFrom an equipped item (change it in the inventory)").c_str());
        ImGui::PopID();
        ImGui::SameLine();
    }
    if (std::any_of(c.effects.begin(), c.effects.end(), [](const dnd::CharacterEffect& e) { return e.rounds > 0; })) {
        if (ImGui::SmallButton(ICON_FA_HOURGLASS_HALF)) ImGui::OpenPopup("pass_time");
        ui::Tooltip("Pass time: count down the effects' durations (outside combat; the encounter tracker counts "
                    "rounds on its own)");
        if (ImGui::BeginPopup("pass_time")) {
            const std::pair<const char*, int> steps[] = {
                {"1 round", 1}, {"1 minute", 10}, {"10 minutes", 100}, {"1 hour", 600}};
            for (const auto& [label, rounds] : steps)
                if (ImGui::Selectable(label)) {
                    for (const auto& name : dnd::passTime(c, rounds))
                        Toast(c.name + ": " + name + " ended", ToastKind::Info);
                    markDirty(s);
                }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
    }
    if (s.effectOfferFor == c.name && !s.effectOffer.empty()) {
        int apply = -1;
        for (std::size_t i = 0; i < s.effectOffer.size(); ++i) {
            ImGui::PushID(2000 + static_cast<int>(i));
            if (ImGui::SmallButton((ICON_FA_WAND_MAGIC_SPARKLES " Apply " + s.effectOffer[i].name).c_str()))
                apply = static_cast<int>(i);
            ui::Tooltip(dnd::effectSummary(s.effectOffer[i]).c_str());
            ImGui::PopID();
            ImGui::SameLine();
        }
        if (apply >= 0) {
            c.effects.push_back(s.effectOffer[static_cast<std::size_t>(apply)]);
            markDirty(s);
            s.effectOffer.clear();
        }
        if (ImGui::SmallButton("Not now")) s.effectOffer.clear();
        ImGui::SameLine();
    }
    // One button: a window with the common effects (one click applies) and a Custom tab.
    static dnd::CharacterEffect draft;
    if (ImGui::SmallButton(ICON_FA_PLUS " Effect")) {
        draft = dnd::CharacterEffect{};
        draft.source = "Custom";
        ImGui::OpenPopup("add_effect");
    }
    ui::Tooltip("Add an active effect: pick a common one (Bless, Haste, Rage...) or make your own");
    if (ImGui::BeginPopup("add_effect")) {
        const bool full = c.effects.size() >= 50;
        if (ImGui::BeginTabBar("##effect_tabs")) {
            if (ImGui::BeginTabItem("From the list")) {
                const auto table = dnd::effectTable(c);
                if (table.empty()) ImGui::TextColored(palette().textMuted, "No effects in the list.");
                ImGui::BeginChild("##effect_list", ImVec2(ImGui::GetFontSize() * 20, ImGui::GetFontSize() * 18));
                for (std::size_t i = 0; i < table.size(); ++i) {
                    ImGui::PushID(static_cast<int>(i));
                    std::string label = table[i].name;
                    label.append("  (").append(table[i].source).append(")");
                    ImGui::BeginDisabled(full);
                    if (ImGui::Selectable(label.c_str())) {
                        c.effects.push_back(table[i]);
                        markDirty(s);
                        Toast(c.name + ": " + table[i].name, ToastKind::Success);
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndDisabled();
                    ui::Tooltip(dnd::effectSummary(table[i]).c_str());
                    ImGui::PopID();
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Custom")) {
                EditEffectFields(draft, true);
                ImGui::BeginDisabled(draft.name.empty() || full);
                if (ImGui::Button(ICON_FA_PLUS " Add")) {
                    c.effects.push_back(draft);
                    markDirty(s);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndDisabled();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::EndPopup();
    }
}

// After damage while concentrating: the save to make, with Roll save and Lost it.
void DrawConcentrationCheck(SheetState& s, dnd::Character& c) {
    if (s.concCheckFor != c.name || c.concentration.empty()) return;
    const Palette& p = palette();
    ImGui::TextColored(p.warning, ICON_FA_BRAIN "  CON save DC %d to keep concentrating on %s", s.concCheckDc,
                       c.concentration.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Roll save")) {
        const int bonus = c.saveBonus(dnd::Con);
        roll(c, "Concentration (DC " + std::to_string(s.concCheckDc) + ")", d20(bonus), nullptr);
        s.concCheckFor.clear();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Lost it")) {
        Toast(c.name + " stops concentrating on " + c.concentration, ToastKind::Info);
        dnd::endConcentration(c);
        s.concCheckFor.clear();
        markDirty(s);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_XMARK "##conc")) s.concCheckFor.clear();
    ui::Tooltip("Dismiss");
}

// XP leveling: progress to the next level, Add XP, and a note once the next level is reached.
void DrawExperience(SheetState& s, dnd::Character& c, float dpi) {
    const Palette& p = palette();
    const int level = c.level();
    const int from = dnd::xpForLevel(level), to = dnd::xpForLevel(level + 1);
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "Experience");
    ImGui::SameLine(0, 12 * dpi);
    char text[64];
    if (to > 0) {
        std::snprintf(text, sizeof(text), "%d / %d XP", c.experience, to);
        const float fraction =
            std::clamp(static_cast<float>(c.experience - from) / static_cast<float>(to - from), 0.0f, 1.0f);
        ImGui::ProgressBar(fraction, ImVec2(ImGui::GetFontSize() * 10, 0), text);
    } else {
        std::snprintf(text, sizeof(text), "%d XP (level 20)", c.experience);
        ImGui::TextUnformatted(text);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_PLUS " XP")) {
        s.xpAward = 0;
        ImGui::OpenPopup("add_xp");
    }
    ui::Tooltip("Add experience to this character (Award XP on the party overview gives it to everyone)");
    if (ImGui::BeginPopup("add_xp")) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputInt("##add_xp", &s.xpAward, 50, 500, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ui::PrimaryButton("Add") || enter) {
            c.experience = std::clamp(c.experience + s.xpAward, 0, 10000000);
            markDirty(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (const int reached = dnd::levelForXp(c.experience); reached > level) {
        ImGui::SameLine(0, 12 * dpi);
        ImGui::TextColored(p.accent, ICON_FA_ARROW_UP " Ready for level %d", reached > level + 1 ? reached : level + 1);
        ui::Tooltip("Level up on the player page, or add the level to the classes in Edit");
    }
}

// Opens a name's details in the sidebar (in place of the rolls); the same name again closes it.
void OpenDetails(SheetState& s, const std::string& kind, const std::string& name, int edition) {
    const bool same = s.detailKind == kind && s.detailName == name && s.detailEdition == edition;
    s.detailKind = same ? "" : kind;
    s.detailName = same ? "" : name;
    s.detailEdition = edition;
    if (!same) s.manageSpells = false;
}
// Whether the last item was clicked on its top part (a tile's label): there it opens the details,
// below it rolls.
bool ClickedTop(float part = 0.36f) {
    if (!ImGui::IsItemClicked()) return false;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    return ImGui::GetIO().MousePos.y < a.y + (b.y - a.y) * part;
}
// Whether the last item was clicked left of `width` from its start (a row's name, not its number).
bool ClickedLeft(float width) {
    return ImGui::IsItemClicked() && ImGui::GetIO().MousePos.x < ImGui::GetItemRectMin().x + width;
}

void DrawCombatNumbers(SheetState& s, dnd::Character& c, float dpi) {
    const Palette& p = palette();
    const ImVec2 tile(ImGui::GetFontSize() * 5.2f, ImGui::GetFontSize() * 3.6f);
    // HP
    ImGui::BeginGroup();
    ui::SectionLabel("Hit points");
    if (ImGui::IsItemClicked()) OpenDetails(s, "rule", "Hit Points");
    ImGui::Text("%d / %d", c.hp, c.currentMaxHp());
    if (c.maxHpChange != 0) {
        ImGui::SameLine();
        ImGui::TextColored(c.maxHpChange > 0 ? p.accent : p.danger, "(%+d max)", c.maxHpChange);
        ui::Tooltip("A temporary change to max HP (a long rest ends it)");
    }
    if (c.tempHp > 0) {
        ImGui::SameLine();
        ImGui::TextColored(p.accent, "+%d temp", c.tempHp);
    }
    const HpSnapshot before{c.name, c.hp, c.tempHp, c.deathSaveSuccesses, c.deathSaveFailures, c.concentration};
    if (c.wildShape) { // the form, with its own HP under 2014 rules
        ImGui::TextColored(palette().accent, ICON_FA_PAW " %s", c.wildShape->name.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Revert")) {
            dnd::endWildShape(c);
            markDirty(s);
        }
        ui::Tooltip("End Wild Shape and return to your normal form");
        if (c.wildShape && c.wildShape->ownHp) {
            if (const int delta = ui::HpBar("form_hp", c.wildShape->hp, c.wildShape->maxHp, ImGui::GetFontSize() * 10);
                delta != 0) {
                if (delta < 0)
                    dnd::damageCharacter(c, -delta);
                else
                    dnd::healCharacter(c, delta);
                afterHpChange(s, c, before, delta < 0 ? -delta : 0);
            }
        }
    }
    if (const int delta = ui::HpBar("sheet_hp", c.hp, c.currentMaxHp(), ImGui::GetFontSize() * 10, true, c.tempHp);
        delta != 0) {
        c.hp = std::clamp(c.hp + delta, 0, c.currentMaxHp());
        afterHpChange(s, c, before, delta < 0 ? -delta : 0);
    }
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
    ImGui::InputInt("##hp_amount", &s.hpAmount, 0);
    s.hpAmount = std::max(0, s.hpAmount);
    ImGui::SameLine();
    static const char* const kDamageTypes[] = {"Type",    "Acid",      "Bludgeoning", "Cold",     "Fire",
                                               "Force",   "Lightning", "Necrotic",    "Piercing", "Poison",
                                               "Psychic", "Radiant",   "Slashing",    "Thunder"};
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ImGui::Combo("##dmgtype", &s.damageType, kDamageTypes, IM_ARRAYSIZE(kDamageTypes));
    ui::Tooltip("Damage type: applies resistances, immunities and vulnerabilities");
    ImGui::SameLine();
    if (ImGui::Button("Damage")) {
        std::string defense;
        const int taken =
            dnd::damageAfterDefenses(c, s.hpAmount, s.damageType > 0 ? kDamageTypes[s.damageType] : "", &defense);
        if (!defense.empty())
            Toast(c.name + ": " + defense + " (" + std::to_string(s.hpAmount) + " → " + std::to_string(taken) + ")",
                  ToastKind::Info);
        dnd::damageCharacter(c, taken); // temp HP, then a 2014 Wild Shape form's own HP
        afterHpChange(s, c, before, taken);
    }
    ImGui::SameLine();
    if (ImGui::Button("Heal")) {
        dnd::healCharacter(c, s.hpAmount);
        afterHpChange(s, c, before, 0);
    }
    ImGui::SameLine();
    if (ImGui::Button("Temp")) {
        c.tempHp = std::max(c.tempHp, s.hpAmount);
        afterHpChange(s, c, before, 0);
    }
    ImGui::SameLine();
    if (ImGui::Button("Max HP")) {
        s.maxHpChange = c.maxHpChange;
        ImGui::OpenPopup("max_hp_change");
    }
    ui::Tooltip("A temporary change to max HP, like Aid or a max HP reduction");
    if (ImGui::BeginPopup("max_hp_change")) {
        ImGui::TextColored(p.textMuted, "Temporary change to max HP (Aid: +5, a reduction: -8).\nA long rest ends it.");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputInt("##max_change", &s.maxHpChange, 1, 5, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "max %d", std::max(1, c.maxHp + s.maxHpChange));
        if (ui::PrimaryButton("Apply") || enter) {
            dnd::setMaxHpChange(c, s.maxHpChange);
            markDirty(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(c.maxHpChange == 0);
        if (ImGui::Button("End it")) {
            dnd::setMaxHpChange(c, 0);
            markDirty(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    if (s.editing) {
        bool changed = EditInt("Max HP", c.maxHp, 1, 999);
        if (changed) c.hp = std::min(c.hp, c.currentMaxHp());
        changed |= EditInt("Temp HP", c.tempHp, 0, 999);
        if (changed) markDirty(s);
    }
    ImGui::EndGroup();
    ImGui::SameLine(0, 24 * dpi);

    // Tiles
    const auto tileButton = [&](const char* id, const char* label, const std::string& value, const char* sub,
                                const std::string& what, const std::string& formula, const char* rule,
                                ui::TileShape shape = ui::TileShape::Framed) {
        ui::StatTile(id, label, value.c_str(), sub, tile, false, shape);
        if (!formula.empty()) { // the number rolls, the label opens the details
            if (ClickedTop())
                OpenDetails(s, "rule", rule);
            else if (ImGui::IsItemClicked())
                roll(c, what, formula);
            ui::Tooltip(("Roll " + what + (formula.find("d20") != std::string::npos ? kAdvantageTip : "") +
                         "\nClick the name for the details")
                            .c_str());
        } else if (ImGui::IsItemClicked()) {
            OpenDetails(s, "rule", rule);
        }
        ImGui::SameLine();
    };
    const int armorClass = dnd::effectiveArmorClass(c);
    tileButton("t_ac", "AC", std::to_string(armorClass), armorClass != c.armorClass ? "with effects" : "", "", "",
               "Armor Class", ui::TileShape::Shield);
    if (armorClass != c.armorClass && ImGui::IsItemHovered()) ImGui::SetTooltip("AC %d without effects", c.armorClass);
    tileButton("t_init", "Initiative", signedText(c.initiative()), "click to roll", "initiative", d20(c.initiative()),
               "Initiative");
    const int speed = dnd::currentSpeed(c);
    tileButton("t_speed", "Speed", std::to_string(speed), speed != c.speed ? "ft. *" : "ft.", "", "", "Speed");
    if (speed != c.speed && ImGui::IsItemHovered())
        ImGui::SetTooltip("Exhaustion and effects: %d ft. normally", c.speed);
    tileButton("t_prof", "Proficiency", signedText(c.proficiencyBonus()), "", "", "", "Proficiency Bonus");
    const int insight = 10 + c.skillBonus("Insight"), investigation = 10 + c.skillBonus("Investigation");
    const std::string passives = "Ins " + std::to_string(insight) + " \xc2\xb7 Inv " + std::to_string(investigation);
    tileButton("t_pp", "Passive Perc.", std::to_string(c.passivePerception()), passives.c_str(), "", "",
               "Passive Perception");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Passive Perception %d\nPassive Insight %d\nPassive Investigation %d", c.passivePerception(),
                          insight, investigation);
    ImGui::NewLine();
    if (s.editing) {
        bool changed = EditInt("AC", c.armorClass, 0, 40);
        ImGui::SameLine();
        changed |= EditInt("Speed", c.speed, 0, 200);
        int init = c.initiative();
        ImGui::SameLine();
        if (EditInt("Initiative", init, -10, 20)) {
            c.initiativeOverride = init;
            changed = true;
        }
        if (changed) markDirty(s);
    }

    // Inspiration, conditions, death saves
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
    if (ImGui::Checkbox("Inspiration", &c.inspiration)) markDirty(s);
    if (ImGui::IsItemClicked() && ImGui::GetIO().MousePos.x > ImGui::GetItemRectMin().x + ImGui::GetFrameHeight())
        OpenDetails(s, "rule", "Inspiration");
    ImGui::SameLine(0, 18 * dpi);
    {
        ImGui::BeginGroup();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(c.exhaustion > 0 ? p.warning : p.textMuted, "Exhaustion %d", c.exhaustion);
        if (ImGui::IsItemClicked()) OpenDetails(s, "rule", "Exhaustion");
        ImGui::SameLine(0, 4);
        ImGui::BeginDisabled(c.exhaustion <= 0);
        if (ImGui::SmallButton("-##exh")) {
            --c.exhaustion;
            markDirty(s);
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0, 2);
        ImGui::BeginDisabled(c.exhaustion >= 6);
        if (ImGui::SmallButton("+##exh")) {
            ++c.exhaustion;
            markDirty(s);
        }
        ImGui::EndDisabled();
        ImGui::EndGroup();
        ui::Tooltip(c.exhaustion > 0 ? dnd::exhaustionEffects(c).c_str()
                                     : "Exhaustion level (a long rest removes one)");
        ImGui::SameLine(0, 18 * dpi);
    }
    if (!c.concentration.empty()) {
        bool closed = false;
        ui::Chip((ICON_FA_BRAIN " " + c.concentration).c_str(), p.info, true, &closed);
        ui::Tooltip("Concentrating (casting another concentration spell, 0 HP or being incapacitated ends it)");
        if (closed) {
            dnd::endConcentration(c);
            markDirty(s);
        }
        ImGui::SameLine();
    }
    int removeCondition = -1;
    for (std::size_t i = 0; i < c.conditions.size(); ++i) {
        bool closed = false;
        ImGui::PushID(static_cast<int>(i));
        if (ui::Chip(c.conditions[i].c_str(), p.warning, true, &closed) && !closed)
            OpenDetails(s, "condition", c.conditions[i]);
        conditionTooltip(s, c.conditions[i], c.edition);
        ImGui::PopID();
        if (closed) removeCondition = static_cast<int>(i);
        ImGui::SameLine();
    }
    if (removeCondition >= 0) {
        c.conditions.erase(c.conditions.begin() + removeCondition);
        markDirty(s);
    }
    if (ImGui::SmallButton(ICON_FA_PLUS " Condition")) ImGui::OpenPopup("add_condition");
    if (ImGui::BeginPopup("add_condition")) {
        for (const char* name : dnd::kConditionNames)
            if (std::find(c.conditions.begin(), c.conditions.end(), name) == c.conditions.end() &&
                ImGui::Selectable(name)) {
                c.conditions.emplace_back(name);
                const std::string spell = c.concentration;
                if (dnd::checkConcentration(c)) Toast(c.name + " lost concentration on " + spell, ToastKind::Warning);
                markDirty(s);
            }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    DrawEffects(s, c);
    DrawConcentrationCheck(s, c);
    // Defenses (D&D Beyond's box): resistances (with effects' and items'), immunities, vulnerabilities.
    {
        const auto join = [](const std::vector<std::string>& list) {
            std::string out;
            for (const auto& v : list) out += (out.empty() ? "" : ", ") + v;
            return out;
        };
        std::string text;
        if (const auto r = dnd::characterDefenses(c, 0); !r.empty()) text += "Resist " + join(r);
        if (!c.immunities.empty())
            text += (text.empty() ? "" : "  \xc2\xb7  ") + std::string("Immune ") + join(c.immunities);
        if (!c.vulnerabilities.empty())
            text += (text.empty() ? "" : "  \xc2\xb7  ") + std::string("Vulnerable ") + join(c.vulnerabilities);
        if (!text.empty()) {
            ImGui::TextColored(p.info, ICON_FA_SHIELD_HALVED "  %s", text.c_str());
            ui::Tooltip("Defenses: applied when damage of that type is taken (pick the type beside Damage)");
        }
    }
    if (c.hp == 0) {
        ImGui::SameLine(0, 18 * dpi);
        ImGui::TextColored(p.danger, "Death saves");
        for (int i = 0; i < 3; ++i) {
            ImGui::SameLine();
            ImGui::PushID(i);
            bool on = i < c.deathSaveSuccesses;
            if (ImGui::Checkbox("##ok", &on)) {
                c.deathSaveSuccesses = on ? i + 1 : i;
                markDirty(s);
            }
            ImGui::PopID();
        }
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "/");
        for (int i = 0; i < 3; ++i) {
            ImGui::SameLine();
            ImGui::PushID(10 + i);
            bool on = i < c.deathSaveFailures;
            if (ImGui::Checkbox("##fail", &on)) {
                c.deathSaveFailures = on ? i + 1 : i;
                markDirty(s);
            }
            ImGui::PopID();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Roll")) roll(c, "death save", d20(0));
    }
    // Hit dice: click a pip to mark it used or back, Reset brings them all back (rests do it too).
    if (!c.classes.empty()) {
        ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "Hit dice");
        bool anyUsed = false;
        for (std::size_t i = 0; i < c.classes.size(); ++i) {
            auto& k = c.classes[i];
            ImGui::SameLine(0, 12 * dpi);
            ImGui::TextUnformatted(
                (c.classes.size() > 1 ? k.name + " d" + std::to_string(k.hitDie) : "d" + std::to_string(k.hitDie))
                    .c_str());
            ImGui::SameLine();
            DrawResourcePips(s, k.level, k.hitDiceUsed, ("hd" + std::to_string(i)).c_str());
            anyUsed |= k.hitDiceUsed > 0;
        }
        ImGui::SameLine(0, 12 * dpi);
        ImGui::BeginDisabled(!anyUsed);
        if (ImGui::SmallButton("Reset##hit_dice")) {
            for (auto& k : c.classes) k.hitDiceUsed = 0;
            markDirty(s);
        }
        ImGui::EndDisabled();
        ui::Tooltip("Bring back every hit die (without resting)");
    }
    if (s.xpLeveling) DrawExperience(s, c, dpi);
}

// Saving throws in their own card: a filled circle for proficiency, click to roll.
void EditList(SheetState& s, const char* label, std::vector<std::string>& list);

void DrawSaves(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    const float em = ImGui::GetFontSize();
    ImGui::Spacing();
    ui::BeginCard("saves", "Saving throws");
    if (ImGui::BeginTable("saves_table", 3, ImGuiTableFlags_SizingStretchSame)) {
        for (std::size_t i = 0; i < 6; ++i) {
            const auto a = static_cast<dnd::Ability>(i);
            ImGui::TableNextColumn();
            ImGui::PushID(static_cast<int>(i));
            bool proficient = c.saveProficient[i];
            if (s.editing) {
                if (ImGui::Checkbox("##saveprof", &proficient)) {
                    c.saveProficient[i] = proficient;
                    markDirty(s);
                }
                ui::Tooltip("Proficient in this saving throw");
                ImGui::SameLine();
            } else {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                const ImVec2 centre(at.x + em * 0.35f, at.y + ImGui::GetTextLineHeight() / 2 + 1);
                ImDrawList* draw = ImGui::GetWindowDrawList();
                if (proficient)
                    draw->AddCircleFilled(centre, em * 0.22f, ImGui::GetColorU32(p.accent));
                else
                    draw->AddCircle(centre, em * 0.22f, ImGui::GetColorU32(p.textMuted), 0, 1.2f);
                ImGui::Dummy(ImVec2(em * 0.7f, 0));
                ImGui::SameLine(0, em * 0.3f);
            }
            const std::string label = std::string(names[i]) + "  " + signedText(c.saveBonus(a));
            ImGui::PushStyleColor(ImGuiCol_Text, proficient ? p.text : p.textMuted);
            const bool clicked = ImGui::Selectable(label.c_str(), false, 0, ImVec2(em * 4.5f, 0));
            if (ClickedLeft(ImGui::CalcTextSize(names[i]).x + em * 0.3f))
                OpenDetails(s, "rule", std::string("Save:") + names[i]);
            else if (clicked && !dnd::saveNotesFor(c, static_cast<int>(i)).empty() && !ImGui::GetIO().KeyShift &&
                     !ImGui::GetIO().KeyCtrl)
                ImGui::OpenPopup("save_note"); // Danger Sense and the like: offer advantage
            else if (clicked)
                roll(c, std::string(names[i]) + " save", d20(c.saveBonus(a)));
            ImGui::PopStyleColor();
            if (ImGui::BeginPopup("save_note")) {
                for (const auto& note : dnd::saveNotesFor(c, static_cast<int>(i)))
                    ImGui::TextColored(p.info, ICON_FA_SHIELD_HALVED "  %s", note.c_str());
                const int bonus = c.saveBonus(a) - s.d20Penalty;
                const std::string b = bonus != 0 ? signedText(bonus) : "";
                if (ImGui::Button("Advantage")) {
                    roll(c, std::string(names[i]) + " save (advantage)", "2d20kh1" + b);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Normal")) {
                    roll(c, std::string(names[i]) + " save", "1d20" + b);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Disadvantage")) {
                    roll(c, std::string(names[i]) + " save (disadvantage)", "2d20kl1" + b);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ui::Tooltip(
                (std::string("Click the number: saving throw") + kAdvantageTip + "\nClick the name: details").c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    for (const auto& note : c.saveNotes) ImGui::TextColored(p.info, ICON_FA_SHIELD_HALVED "  %s", note.c_str());
    if (s.editing) EditList(s, "Saving throw notes", c.saveNotes);
    ui::EndCard();
}

void DrawScores(SheetState& s, dnd::Character& c) {
    const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    const ImVec2 tile(ImGui::GetFontSize() * 4.6f, ImGui::GetFontSize() * 3.6f);
    for (std::size_t i = 0; i < 6; ++i) {
        const auto a = static_cast<dnd::Ability>(i);
        ImGui::PushID(static_cast<int>(i));
        ImGui::BeginGroup();
        const std::string mod = signedText(c.modifier(a));
        ui::StatTile("score", names[i], mod.c_str(), std::to_string(c.abilities[i]).c_str(), tile);
        if (ClickedTop())
            OpenDetails(s, "rule", std::string("Ability:") + names[i]);
        else if (ImGui::IsItemClicked())
            roll(c, std::string(names[i]) + " check", d20(c.modifier(a)));
        ui::Tooltip(
            (std::string("Click the number: ability check") + kAdvantageTip + "\nClick the name: details").c_str());
        if (s.editing) {
            ImGui::SetNextItemWidth(tile.x);
            if (ImGui::InputInt("##score", &c.abilities[i], 0)) {
                c.abilities[i] = std::clamp(c.abilities[i], 1, 30);
                markDirty(s);
            }
        }
        ImGui::EndGroup();
        ImGui::PopID();
        if (i < 5) ImGui::SameLine();
    }
    DrawSaves(s, c);
}

void DrawSkills(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    if (!ImGui::BeginTable("skills", 3, ImGuiTableFlags_SizingStretchSame)) return;
    const auto& skills = dnd::characterSkills();
    for (std::size_t i = 0; i < skills.size(); ++i) {
        if (i % 6 == 0) ImGui::TableNextColumn();
        const auto& info = skills[i];
        const int level = c.skillLevel(info.name);
        ImGui::PushID(info.name);
        if (s.editing) {
            const char* levels[] = {"-", "P", "E"};
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.4f);
            int lv = level;
            if (ImGui::Combo("##lvl", &lv, levels, 3)) {
                c.skills.erase(std::remove_if(c.skills.begin(), c.skills.end(),
                                              [&info](const auto& sk) { return sk.first == info.name; }),
                               c.skills.end());
                if (lv > 0) c.skills.emplace_back(info.name, lv);
                markDirty(s);
            }
            ImGui::SameLine();
        }
        // Room on the left for a small proficiency mark (dot) or expertise mark (star).
        const std::string label = std::string("     ") + info.name + "  " + signedText(c.skillBonus(info.name));
        ImGui::PushStyleColor(ImGuiCol_Text, level > 0 ? p.text : p.textMuted);
        const bool clicked = ImGui::Selectable(label.c_str());
        if (ClickedLeft(ImGui::CalcTextSize((std::string("     ") + info.name).c_str()).x))
            OpenDetails(s, "rule", std::string("Skill:") + info.name);
        else if (clicked)
            roll(c, info.name, d20(c.skillBonus(info.name)));
        ui::Tooltip("Click the number: roll it. Click the name: details");
        ImGui::PopStyleColor();
        if (level > 0) {
            const float em = ImGui::GetFontSize();
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            const ImVec2 mark(a.x + em * 0.55f, (a.y + b.y) / 2);
            ImDrawList* draw = ImGui::GetWindowDrawList();
            if (level == 1) {
                draw->AddCircleFilled(mark, em * 0.2f, ImGui::GetColorU32(p.text));
            } else {
                const float size = em * 0.62f;
                const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, ICON_FA_STAR);
                draw->AddText(ImGui::GetFont(), size, ImVec2(mark.x - ts.x / 2, mark.y - ts.y / 2),
                              ImGui::GetColorU32(p.accent), ICON_FA_STAR);
            }
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (s.editing && ImGui::Checkbox("Jack of All Trades (half proficiency on other checks)", &c.jackOfAllTrades))
        markDirty(s);
}

// Snapshots: save the character as it is, then see what changed since, restore it (after saving the current
// state as "Before restore") or delete it.
void DrawSnapshots(SheetState& s, dnd::Character& c, std::size_t index) {
    const Palette& p = palette();
    static std::string label;
    ImGui::TextUnformatted("Snapshots");
    ImGui::TextColored(p.textMuted, "A copy of the sheet to compare with or go back to (before a level up, say).");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    ImGui::InputTextWithHint("##snaplabel", "Label (Before level 5)", &label);
    ImGui::SameLine();
    if (ui::PrimaryButton(ICON_FA_CAMERA " Save a snapshot")) {
        std::string error;
        if (c.file.empty())
            Toast("Save the character first", ToastKind::Warning);
        else if (dnd::saveSnapshot(c, dnd::trim(label).empty() ? "Snapshot" : dnd::trim(label), "", &error)) {
            c.snapshots = dnd::listSnapshots(c);
            Toast("Saved a snapshot of " + c.name, ToastKind::Success);
            label.clear();
        } else {
            Toast("Couldn't save the snapshot: " + error, ToastKind::Error);
        }
    }
    ImGui::Separator();
    if (c.snapshots.empty()) ImGui::TextColored(p.textMuted, "No snapshots yet.");
    const float width = ImGui::GetFontSize() * 30;
    std::optional<std::size_t> restore, remove;
    for (std::size_t i = 0; i < c.snapshots.size(); ++i) {
        const auto& snap = c.snapshots[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextUnformatted(snap.label.empty() ? "Snapshot" : snap.label.c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s", snap.time.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_ROTATE_LEFT " Restore")) restore = i;
        ui::Tooltip("Go back to this snapshot (the sheet as it is now is saved as a snapshot first)");
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_TRASH)) remove = i;
        ui::Tooltip("Delete this snapshot");
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        ImGui::TextColored(p.textMuted, "Since then: %s", snap.changes.empty() ? "no changes" : snap.changes.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Separator();
        ImGui::PopID();
    }
    if (restore) {
        const auto snap = dnd::loadSnapshot(c.snapshots[*restore].file);
        std::string error;
        if (!snap)
            Toast("Couldn't read that snapshot", ToastKind::Error);
        else if (!dnd::saveSnapshot(c, "Before restore", "", &error))
            Toast("Couldn't save the current sheet first: " + error, ToastKind::Error);
        else {
            const std::string when = c.snapshots[*restore].time;
            c = dnd::restoredFromSnapshot(c, *snap);
            c.snapshots = dnd::listSnapshots(c);
            saveNow(s, c, index);
            Toast("Restored " + c.name + " to " + when, ToastKind::Success);
            ImGui::CloseCurrentPopup();
        }
    }
    if (remove) {
        const std::string file = c.snapshots[*remove].file, what = c.snapshots[*remove].label;
        ImGui::CloseCurrentPopup(); // the list is read again when it opens
        ui::RequestConfirm("Delete the snapshot " + what + "?", "It can't be brought back.", "Delete", [file] {
            std::error_code ec;
            std::filesystem::remove(std::filesystem::u8path(file), ec);
        });
    }
}

// Character settings, like D&D Beyond's: optional rules for one character. The DM sets them here; the
// player page and its level up follow them.
bool DrawCharacterSettings(dnd::CharacterSettings& set) {
    const Palette& p = palette();
    bool changed = false;
    ImGui::TextUnformatted("Character settings");
    ImGui::TextColored(p.textMuted, "Optional rules for this character; the player page follows them.");
    ImGui::Separator();
    const float w = ImGui::GetFontSize() * 14;
    {
        const char* labels[] = {"Player's choice", "Fixed (average)", "Rolled"};
        const char* values[] = {"", "fixed", "rolled"};
        int at = set.hpType == "fixed" ? 1 : set.hpType == "rolled" ? 2 : 0;
        ImGui::SetNextItemWidth(w);
        if (ImGui::Combo("Level-up hit points", &at, labels, 3)) {
            set.hpType = values[at];
            changed = true;
        }
        ui::Tooltip("What level up on the player page offers for new hit points");
    }
    {
        const char* labels[] = {"Campaign setting", "Off", "Carrying capacity (15 x STR)", "Variant (5x / 10x STR)"};
        const char* values[] = {"", "off", "on", "variant"};
        int at = set.encumbrance == "off" ? 1 : set.encumbrance == "on" ? 2 : set.encumbrance == "variant" ? 3 : 0;
        ImGui::SetNextItemWidth(w);
        if (ImGui::Combo("Encumbrance", &at, labels, 4)) {
            set.encumbrance = values[at];
            changed = true;
        }
        ui::Tooltip("Variant: over 5 x STR lb is encumbered (speed -10 ft.), over 10 x STR heavily encumbered "
                    "(speed -20 ft., disadvantage on STR, DEX and CON rolls and attacks)");
    }
    changed |= ImGui::Checkbox("Coins have weight (50 per lb)", &set.coinWeight);
    changed |= ImGui::Checkbox("Multiclass requirements (13 in the class's abilities)", &set.multiclassRules);
    ImGui::SetNextItemWidth(w);
    if (ImGui::SliderInt("Ability score cap", &set.abilityCap, 10, 30)) changed = true;
    ui::Tooltip("The highest an ability score goes with Ability Score Improvements at level up (normally 20)");
    if (!(set == dnd::CharacterSettings{}) && ImGui::SmallButton("Reset to the defaults")) {
        set = dnd::CharacterSettings{};
        changed = true;
    }
    return changed;
}

// Proficiencies & Training, like D&D Beyond's panel: always on the main sheet (edited on the Features tab).
void DrawProficiencies(const dnd::Character& c) {
    const Palette& p = palette();
    ui::BeginCard("proficiencies_training", "Proficiencies & Training");
    if (ImGui::BeginTable("prof", 2, ImGuiTableFlags_SizingStretchSame)) {
        const auto line = [&p](const char* label, const std::vector<std::string>& list) {
            ImGui::TableNextColumn();
            ImGui::TextColored(p.textMuted, "%s", label);
            std::string text;
            for (const auto& v : list) text += (text.empty() ? "" : ", ") + v;
            if (text.empty())
                ImGui::TextColored(p.textMuted, "None");
            else
                ImGui::TextWrapped("%s", text.c_str());
        };
        line("Armor", c.armorProficiencies);
        line("Weapons", c.weaponProficiencies);
        line("Tools", c.toolProficiencies);
        line("Languages", c.languages);
        ImGui::EndTable();
    }
    if (!c.senses.empty()) {
        std::string text;
        for (const auto& v : c.senses) text += (text.empty() ? "" : ", ") + v;
        ImGui::TextColored(p.textMuted, "Senses:");
        ImGui::SameLine();
        ImGui::TextWrapped("%s", text.c_str());
    }
    // 2024 Weapon Mastery: the weapons picked and their properties (edited on the Features tab).
    if (const int limit = dnd::masteryLimit(c); c.edition == 2024 && (limit > 0 || !c.masteries.empty())) {
        ImGui::TextColored(p.textMuted, "Weapon Mastery (%d / %d):", static_cast<int>(c.masteries.size()), limit);
        if (c.masteries.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "none picked");
        }
        for (std::size_t i = 0; i < c.masteries.size(); ++i) {
            const std::string& w = c.masteries[i];
            const std::string property = dnd::weaponMasteryProperty(w);
            ImGui::SameLine();
            ImGui::TextUnformatted(
                (w + (property.empty() ? "" : " (" + property + ")") + (i + 1 < c.masteries.size() ? "," : ""))
                    .c_str());
            if (!property.empty()) ui::Tooltip((property + ": " + dnd::masteryRule(property)).c_str());
        }
    }
    ui::EndCard();
}

// ---- Tabs ------------------------------------------------------------------------------------

// "1d8+3 slashing" -> "1d8+3" (the dice part of a damage text).
std::string damageFormula(const std::string& damage) {
    std::string out;
    for (char ch : damage) {
        if (std::isdigit(static_cast<unsigned char>(ch)) || ch == 'd' || ch == '+' || ch == '-')
            out.push_back(ch);
        else if (!out.empty())
            break;
    }
    return out;
}

void DrawResourcePips(SheetState& s, int max, int& used, const char* id) {
    const Palette& p = palette();
    ImGui::PushID(id);
    for (int i = 0; i < max; ++i) {
        ImGui::SameLine();
        ImGui::PushID(i);
        const bool spent = i < used;
        ImGui::PushStyleColor(ImGuiCol_Text, spent ? p.textMuted : p.accent);
        if (ImGui::SmallButton(spent ? ICON_FA_CIRCLE_XMARK : ICON_FA_CIRCLE)) {
            used = spent ? i : i + 1;
            markDirty(s);
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::PopID();
}

// Saved rolls ("Sneak Attack: 3d6"); the player can add them from their page too.
void DrawCustomRolls(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    ui::SectionLabel("Saved rolls");
    int remove = -1;
    for (std::size_t i = 0; i < c.customRolls.size(); ++i) {
        auto& r = c.customRolls[i];
        ImGui::PushID(static_cast<int>(i));
        if (s.editing) {
            bool changed = false;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
            changed |= ImGui::InputTextWithHint("##name", "Name", &r.name);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
            changed |= ImGui::InputTextWithHint("##formula", "2d6+3", &r.formula);
            if (!r.formula.empty() && !dnd::DiceExpression::parse(r.formula)) {
                ImGui::SameLine();
                ImGui::TextColored(p.danger, ICON_FA_TRIANGLE_EXCLAMATION);
                ui::Tooltip("This formula doesn't roll");
            }
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
            if (changed) markDirty(s);
        } else {
            if (ImGui::SmallButton((r.name + "##roll").c_str())) roll(c, r.name, r.formula);
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "%s", r.formula.c_str());
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.customRolls.erase(c.customRolls.begin() + remove);
        markDirty(s);
    }
    if (c.customRolls.empty() && !s.editing) ImGui::TextColored(p.textMuted, "None.");
    if (s.editing && ImGui::SmallButton(ICON_FA_PLUS " Add a roll")) {
        c.customRolls.push_back({"New roll", "1d6"});
        markDirty(s);
    }
}

const SheetState::SpellRow& spellRow(SheetState& s, const dnd::Character& c, const std::string& name, int edition = 0);
void drawCastControl(SheetState& s, dnd::Character& c, std::size_t idx);

enum ActionFilter { kAll, kAttack, kAction, kBonus, kReaction, kOther, kLimited };

// The standard actions anyone can take, in short (2024 adds Influence, Magic, Study and Utilize).
void DrawStandardActions(const dnd::Character& c) {
    const Palette& p = palette();
    static const std::pair<const char*, const char*> common[] = {
        {"Attack", "Make a weapon or unarmed attack."},
        {"Dash", "Move up to your speed again this turn."},
        {"Disengage", "Moving doesn't provoke opportunity attacks this turn."},
        {"Dodge", "Attacks against you have disadvantage and you have advantage on DEX saves until your next turn."},
        {"Help", "Give an ally advantage on their next check or attack."},
        {"Hide", "Make a DEX (Stealth) check to hide."},
        {"Ready", "Choose an action and a trigger; use your reaction to take it when the trigger happens."},
        {"Search", "Make a WIS (Perception) or INT (Investigation) check."}};
    static const std::pair<const char*, const char*> older[] = {
        {"Use an Object", "Use an object that needs an action."}};
    static const std::pair<const char*, const char*> newer[] = {
        {"Influence", "Make a CHA or WIS check to sway a creature."},
        {"Magic", "Cast a spell, use a magic item or a magical feature."},
        {"Study", "Make an INT check to recall or work out something."},
        {"Utilize", "Use an object that needs an action."}};
    if (!ImGui::TreeNodeEx("Actions in combat", ImGuiTreeNodeFlags_SpanAvailWidth)) return;
    const auto row = [&p](const std::pair<const char*, const char*>& a) {
        ImGui::TextUnformatted(a.first);
        ImGui::SameLine(ImGui::GetFontSize() * 7);
        ImGui::TextColored(p.textMuted, "%s", a.second);
    };
    for (const auto& a : common) row(a);
    if (c.edition == 2024)
        for (const auto& a : newer) row(a);
    else
        for (const auto& a : older) row(a);
    ImGui::TreePop();
}

// One feature on the Actions tab: its name, uses as pips (when a limited-use resource goes with it),
// a one-line summary, and the full text when opened. Marks the resource as shown.
void DrawActionFeature(SheetState& s, dnd::Character& c, std::size_t index, std::vector<bool>& shownResources) {
    const Palette& p = palette();
    const auto& f = c.features[index];
    ImGui::PushID(static_cast<int>(index));
    const bool open = s.detailKind == "feature" && s.detailName == f.name;
    ImGui::PushStyleColor(ImGuiCol_Text, p.text);
    if (ImGui::Selectable(f.name.c_str(), open, ImGuiSelectableFlags_AllowOverlap,
                          ImVec2(ImGui::CalcTextSize(f.name.c_str()).x, 0)))
        OpenDetails(s, "feature", f.name);
    ImGui::PopStyleColor();
    ui::Tooltip("Details");
    if (const int r = dnd::featureResource(c, f); r >= 0) {
        auto& res = c.resources[static_cast<std::size_t>(r)];
        shownResources[static_cast<std::size_t>(r)] = true;
        const int usedBefore = res.used;
        DrawResourcePips(s, res.max, res.used, "pips");
        if (res.used > usedBefore) offerEffects(s, c, res.name);
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s", res.shortRest ? "short rest" : "long rest");
    }
    if (const std::string line = dnd::featureSummary(f.text); !line.empty()) {
        ImGui::Indent();
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(p.textMuted, "%s", line.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Unindent();
    }
    ImGui::PopID();
}

// The Actions, Bonus actions and Reactions sections: features only (spells are in the attack table and
// on the Spells tab), plus the standard actions and Opportunity Attack.
void DrawActivationGroups(SheetState& s, dnd::Character& c, int filter, std::vector<bool>& shownResources) {
    const Palette& p = palette();
    static const std::tuple<int, dnd::Activation, const char*> groups[] = {
        {kAction, dnd::Activation::Action, "Actions"},
        {kBonus, dnd::Activation::BonusAction, "Bonus actions"},
        {kReaction, dnd::Activation::Reaction, "Reactions"}};
    for (const auto& [id, kind, title] : groups) {
        if (filter != kAll && filter != id) continue;
        std::vector<std::size_t> features;
        for (std::size_t i = 0; i < c.features.size(); ++i)
            if (dnd::activationOf(c.features[i].text) == kind) features.push_back(i);
        if (features.empty() && kind == dnd::Activation::BonusAction) {
            if (filter == id) ImGui::TextColored(p.textMuted, "No bonus actions.");
            continue;
        }
        ImGui::Spacing();
        ui::SectionLabel(title);
        ImGui::PushID(title);
        for (const std::size_t i : features) DrawActionFeature(s, c, i, shownResources);
        if (kind == dnd::Activation::Action) DrawStandardActions(c);
        if (kind == dnd::Activation::Reaction) {
            ImGui::Bullet();
            ImGui::TextUnformatted("Opportunity Attack");
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "When a creature you can see leaves your reach, make one melee attack.");
        }
        ImGui::PopID();
    }
}

// A character's rolls on the sheet and their page, newest first, without the "Name: " prefix.
std::vector<std::string> characterRolls(const dnd::Character& c) {
    std::vector<std::string> out;
    const std::string prefix = c.name + ": ";
    for (const auto& e : History()) {
        if (out.size() >= 30) break;
        if (e.pageId == kPage && e.text.rfind(prefix, 0) == 0) out.push_back(e.text.substr(prefix.size()));
    }
    return out;
}

// An attack roll used one piece of ammunition: take it from the item, with Undo in the toast.
void UseAmmunition(SheetState& s, dnd::Character& c, std::size_t index) {
    auto& item = c.items[index];
    if (item.quantity <= 0) {
        Toast(c.name + " is out of " + item.name, ToastKind::Warning);
        return;
    }
    --item.quantity;
    ++item.spent;
    markDirty(s);
    const std::string name = c.name, itemName = item.name;
    Toast(itemName + ": " + std::to_string(item.quantity) + " left", ToastKind::Info, [name, itemName]() {
        SheetState& st = state();
        for (auto& ch : st.characters)
            if (ch.name == name)
                for (auto& it : ch.items)
                    if (it.name == itemName && it.spent > 0) {
                        ++it.quantity;
                        --it.spent;
                        markDirty(st);
                        return;
                    }
    });
}

void DrawActions(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const int filter = s.editing ? kAll : s.actionFilter;
    if (!s.editing) {
        static const char* names[] = {"All", "Attack", "Action", "Bonus action", "Reaction", "Other", "Limited use"};
        for (int i = 0; i < 7; ++i) {
            if (i > 0) ImGui::SameLine();
            ImGui::PushID(i);
            if (ui::Chip(names[i], i == filter ? p.accent : p.textMuted)) s.actionFilter = i;
            ImGui::PopID();
        }
        ImGui::Spacing();
    }
    if (c.wildShape && !s.editing && (filter == kAll || filter == kAttack)) { // the beast form's attacks
        ui::SectionLabel(("Wild Shape: " + c.wildShape->name).c_str());
        for (std::size_t k = 0; k < c.wildShape->attacks.size(); ++k) {
            const auto& a = c.wildShape->attacks[k];
            ImGui::PushID(static_cast<int>(k) + 900);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(a.name.c_str());
            ImGui::SameLine();
            if (!a.toHit.empty() && ImGui::SmallButton(a.toHit.c_str()))
                roll(c, a.name + " attack", d20(std::atoi(a.toHit.c_str())));
            ui::Tooltip(("Roll " + a.name + " attack" + kAdvantageTip).c_str());
            const std::string dice = a.damage.substr(0, a.damage.find(' '));
            if (!a.damage.empty()) {
                ImGui::SameLine();
                if (ImGui::SmallButton((a.damage + "##wsd").c_str()) && !dice.empty())
                    roll(c, a.name + " damage", dice);
            }
            ImGui::PopID();
        }
        ImGui::Spacing();
    }
    // The attack table, D&D Beyond style: weapons and the ready spells that hit or force a save. The
    // Action / Bonus action / Reaction filters show the rows that take that action.
    const bool weapons = filter == kAll || filter == kAttack || filter == kAction;
    std::vector<std::size_t> attackSpells;
    if (!s.editing && filter <= kReaction)
        for (std::size_t i = 0; i < c.spells.size(); ++i) {
            const auto& sp = c.spells[i];
            if (sp.level > 0 && !sp.prepared && !sp.alwaysPrepared && dnd::spellCasterKind(c, sp) != "known") continue;
            const auto& row = spellRow(s, c, sp.name, dnd::spellEdition(c, sp));
            if (!row.found || row.dice.empty() || (!row.attack && row.save.empty())) continue;
            const dnd::Activation a = dnd::activationOf(row.time);
            if (filter == kAction && a != dnd::Activation::Action) continue;
            if (filter == kBonus && a != dnd::Activation::BonusAction) continue;
            if (filter == kReaction && a != dnd::Activation::Reaction) continue;
            attackSpells.push_back(i);
        }
    if ((weapons || !attackSpells.empty()) && (s.editing || !c.attacks.empty() || !attackSpells.empty()) &&
        ImGui::BeginTable("attacks", s.editing ? 6 : 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Attack", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Range", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Hit / DC", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Damage", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableSetupColumn("Notes", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        if (s.editing) ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 1.6f);
        ImGui::TableHeadersRow();
        int remove = -1;
        for (std::size_t i = 0; weapons && i < c.attacks.size(); ++i) {
            auto& a = c.attacks[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            if (s.editing) {
                bool changed = false;
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##n", &a.name);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##r", &a.range);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##h", &a.toHit);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##d", &a.damage);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##o", &a.notes);
                ImGui::TableNextColumn();
                if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
                if (changed) markDirty(s);
            } else {
                ImGui::TableNextColumn();
                if (ImGui::Selectable(a.name.c_str(), s.detailKind == "attack" && s.detailName == a.name, 0,
                                      ImVec2(ImGui::CalcTextSize(a.name.c_str()).x, 0)))
                    OpenDetails(s, "attack", a.name);
                if (a.toHit.rfind("DC", 0) != 0) {
                    const std::string mastery = dnd::attackMastery(c, a);
                    ImGui::TextColored(p.textMuted, "%s",
                                       mastery.empty() ? "Weapon" : ("Weapon \xc2\xb7 Mastery: " + mastery).c_str());
                    if (!mastery.empty()) ui::Tooltip((mastery + ": " + dnd::masteryRule(mastery)).c_str());
                }
                ImGui::TableNextColumn();
                ImGui::TextColored(p.textMuted, "%s", a.range.c_str());
                ImGui::TableNextColumn();
                const bool isSave = a.toHit.rfind("DC", 0) == 0;
                const float em = ImGui::GetFontSize();
                const int ammo = c.trackAmmo ? dnd::ammunitionFor(c, a) : -1;
                if (!a.toHit.empty() && !isSave) {
                    if (ui::FramedButton(a.toHit.c_str(), "##hit", em * 2.6f)) {
                        roll(c, a.name + " attack", d20(std::atoi(a.toHit.c_str())));
                        if (ammo >= 0) UseAmmunition(s, c, static_cast<std::size_t>(ammo));
                    }
                    ui::Tooltip(("Roll " + a.name + " attack" + kAdvantageTip).c_str());
                } else {
                    ImGui::TextUnformatted(a.toHit.c_str());
                }
                ImGui::TableNextColumn();
                const std::string formula = damageFormula(a.damage);
                if (!formula.empty() && formula.find('d') != std::string::npos) {
                    if (ui::FramedButton(a.damage.c_str(), "##dmg")) roll(c, a.name + " damage", formula);
                    ui::Tooltip(("Roll " + a.name + " damage").c_str());
                    if (dnd::critDue(characterRolls(c), a.name)) {
                        const std::string crit = dnd::critFormula(formula, s.critDouble);
                        ImGui::SameLine();
                        ImGui::PushStyleColor(ImGuiCol_Text, p.accent);
                        if (ImGui::SmallButton(ICON_FA_BURST " Crit")) roll(c, a.name + " damage (critical)", crit);
                        ImGui::PopStyleColor();
                        ui::Tooltip(("Natural 20: roll critical damage, " + crit +
                                     (s.critDouble ? " (double dice)" : " (max + roll)"))
                                        .c_str());
                    }
                } else {
                    ImGui::TextUnformatted(a.damage.c_str());
                }
                ImGui::TableNextColumn();
                ImGui::TextColored(p.textMuted, "%s", a.notes.c_str());
                if (c.trackAmmo && dnd::usesAmmunition(a)) {
                    if (ammo >= 0) {
                        const auto& item = c.items[static_cast<std::size_t>(ammo)];
                        ImGui::TextColored(item.quantity > 0 ? p.textMuted : p.danger, "%s: %d left", item.name.c_str(),
                                           item.quantity);
                    } else {
                        ImGui::TextColored(p.danger, "No ammunition in the inventory");
                    }
                }
            }
            ImGui::PopID();
        }
        const int spellAttack = c.spellAttackBonus();
        for (const std::size_t idx : attackSpells) {
            const auto& sp = c.spells[idx];
            const auto& row = spellRow(s, c, sp.name, dnd::spellEdition(c, sp));
            const float em = ImGui::GetFontSize();
            ImGui::PushID(static_cast<int>(idx) + 2000);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(sp.name.c_str(), false, 0, ImVec2(ImGui::CalcTextSize(sp.name.c_str()).x, 0)))
                OpenDetails(s, "spell", sp.name, dnd::spellEdition(c, sp));
            ImGui::TextColored(p.textMuted, "%s",
                               sp.level == 0 ? "Cantrip" : ("Level " + std::to_string(sp.level)).c_str());
            ImGui::TableNextColumn();
            ImGui::TextColored(p.textMuted, "%s", row.range.c_str());
            ImGui::TableNextColumn();
            if (row.attack) {
                if (ui::FramedButton(signedText(spellAttack).c_str(), "##hit", em * 2.6f))
                    roll(c, sp.name + " attack", d20(spellAttack));
                ui::Tooltip(("Roll " + sp.name + " attack" + kAdvantageTip).c_str());
            } else {
                ImGui::Text("%s %d", row.save.c_str(), 8 + spellAttack);
            }
            ImGui::TableNextColumn();
            const std::string dice = dnd::scaledSpellDice(row.dice, row.scaling, sp.level, sp.level, c.level());
            if (ui::FramedButton(dice.c_str(), "##fx")) roll(c, sp.name, dice);
            if (!row.scaling.perSlot.empty())
                ui::Tooltip(
                    ("+" + row.scaling.perSlot + " for each slot level above " + std::to_string(sp.level)).c_str());
            ImGui::TableNextColumn();
            const dnd::Activation act = dnd::activationOf(row.time);
            std::string notes = act == dnd::Activation::BonusAction ? "Bonus action"
                                : act == dnd::Activation::Reaction  ? "Reaction"
                                                                    : "";
            if (row.concentration) notes += notes.empty() ? "Concentration" : ", concentration";
            if (!notes.empty()) ImGui::TextColored(p.textMuted, "%s", notes.c_str());
            drawCastControl(s, c, idx);
            ImGui::PopID();
        }
        ImGui::EndTable();
        if (remove >= 0) {
            c.attacks.erase(c.attacks.begin() + remove);
            markDirty(s);
        }
    }
    if (s.editing && ImGui::SmallButton(ICON_FA_PLUS " Add an attack")) {
        c.attacks.push_back(
            {"New attack", signedText(c.proficiencyBonus() + c.modifier(dnd::Str)), "1d6", "5 ft.", ""});
        markDirty(s);
    }
    std::vector<bool> shownResources(c.resources.size(), false);
    if (!s.editing) DrawActivationGroups(s, c, filter, shownResources);
    if (!s.editing && (filter == kAll || filter == kOther || filter == kLimited)) {
        // Other: limited-use features and custom actions with no action of their own. Limited use: every
        // feature with uses.
        bool any = false;
        for (std::size_t i = 0; i < c.features.size(); ++i) {
            const auto& f = c.features[i];
            const bool limited = dnd::featureResource(c, f) >= 0;
            if (!limited && (filter == kLimited || f.source != "Custom")) continue;
            if (filter != kLimited && dnd::activationOf(f.text) != dnd::Activation::None) continue;
            if (!any) {
                ImGui::Spacing();
                ui::SectionLabel(filter == kLimited ? "Limited use" : "Other");
                any = true;
            }
            ImGui::PushID("other");
            DrawActionFeature(s, c, i, shownResources);
            ImGui::PopID();
        }
    }
    if (filter == kAll || filter == kOther) {
        ImGui::Spacing();
        DrawCustomRolls(s, c);
    }
    if (filter != kAll && filter != kLimited) return;
    // The resources no feature above showed (or all of them while editing).
    bool header = false;
    int remove = -1;
    for (std::size_t i = 0; i < c.resources.size(); ++i) {
        auto& r = c.resources[i];
        if (!s.editing && shownResources[i]) continue;
        if (!header) {
            ImGui::Spacing();
            ui::SectionLabel(s.editing ? "Limited-use features" : "More limited uses");
            header = true;
        }
        ImGui::PushID(static_cast<int>(i));
        if (s.editing) {
            bool changed = false;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
            changed |= ImGui::InputText("##name", &r.name);
            ImGui::SameLine();
            changed |= EditInt("Max", r.max, 1, 50, ImGui::GetFontSize() * 5);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("Short rest", &r.shortRest);
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
            if (changed) markDirty(s);
        } else {
            ImGui::Text("%s", r.name.c_str());
            const int usedBefore = r.used;
            DrawResourcePips(s, r.max, r.used, "pips");
            if (r.used > usedBefore) offerEffects(s, c, r.name);
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "%s", r.shortRest ? "short rest" : "long rest");
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.resources.erase(c.resources.begin() + remove);
        markDirty(s);
    }
    if (s.editing && !header) ui::SectionLabel("Limited-use features");
    if (s.editing && ImGui::SmallButton(ICON_FA_PLUS " Add a feature with uses")) {
        c.resources.push_back({"New feature", 1, 0, false});
        markDirty(s);
    }
}

// The first dice of a spell's text: "{@damage 8d6}" / "{@dice 1d8}" -> "8d6".
std::string firstDice(const std::vector<dnd::EntryNode>& nodes) {
    for (const auto& n : nodes) {
        for (const char* tag : {"{@damage ", "{@dice "}) {
            const auto at = n.text.find(tag);
            if (at != std::string::npos) {
                const auto start = at + std::string(tag).size();
                const auto end = n.text.find_first_of("|}", start);
                if (end != std::string::npos) return n.text.substr(start, end - start);
            }
        }
        if (auto inner = firstDice(n.children); !inner.empty()) return inner;
    }
    return "";
}

bool mentions(const std::vector<dnd::EntryNode>& nodes, const char* text) {
    for (const auto& n : nodes)
        if (dnd::containsIgnoreCase(n.text, text) || mentions(n.children, text)) return true;
    return false;
}

// Logs the cast and rolls its attack and first dice (the slot is already spent).
void castRolls(const dnd::Character& c, const dnd::CharacterSpell& spell, int slotLevel,
               std::vector<std::string>* playerRolls = nullptr) {
    const std::string cast = spell.name + (slotLevel > 0 ? " (level " + std::to_string(slotLevel) + ")" : "");
    PushHistory(kPage, ICON_FA_WAND_SPARKLES, "Spell", c.name + " casts " + cast);
    if (playerRolls) {
        playerRolls->push_back("Cast " + cast);
        LogCombatEvent(c.name + " casts " + cast);
    }
    const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Spell, spell.name, dnd::spellEdition(c, spell));
    if (!entry) return;
    if (mentions(entry->body, "spell attack")) roll(c, spell.name + " attack", d20(c.spellAttackBonus()), playerRolls);
    // Upcasting and cantrip scaling: Fireball with a 4th-level slot rolls 9d6, Fire Bolt at level 5 2d10.
    if (const std::string dice =
            dnd::scaledSpellDice(firstDice(entry->body), dnd::spellScaling(dnd::nodesMarkdown(entry->body)),
                                 spell.level, slotLevel > 0 ? slotLevel : spell.level, c.level());
        !dice.empty())
        roll(c, spell.name, dice, playerRolls);
}

const SheetState::SpellRow& spellRow(SheetState& s, const dnd::Character& c, const std::string& name, int edition);

void castSpell(SheetState& s, dnd::Character& c, const dnd::CharacterSpell& spell, int slotLevel, int freeIndex = -1) {
    if (freeIndex >= 0) { // without a slot: spends one of its uses or one from its resource
        const bool limited = dnd::spellUsesLeft(c, spell) >= 0;
        if (!dnd::castWithoutSlot(c, static_cast<std::size_t>(freeIndex))) {
            Toast("No uses of " + spell.name + " left", ToastKind::Warning);
            return;
        }
        if (limited) markDirty(s);
        slotLevel = spell.level;
    } else if (slotLevel > 0) {
        if (!dnd::spendSpellSlot(c, slotLevel)) {
            Toast("No level " + std::to_string(slotLevel) + " slots left", ToastKind::Warning);
            return;
        }
        markDirty(s);
    }
    if (spellRow(s, c, spell.name, dnd::spellEdition(c, spell)).concentration && c.concentration != spell.name) {
        if (!c.concentration.empty()) Toast(c.name + " stops concentrating on " + c.concentration, ToastKind::Info);
        dnd::endConcentration(c);
        c.concentration = spell.name;
        markDirty(s);
    }
    offerEffects(s, c, spell.name);
    castRolls(c, spell, slotLevel);
}

// The Cast button for spell `idx`: a cantrip casts at once; otherwise a menu of slot levels, plus
// "Without a slot" when the spell has its own uses or a linked resource (or when there are no
// slots at all). Its own uses show as pips next to it.
// Editing a spell's slotless casts: its own uses and rest, or a limited-use feature it spends from.
void drawSpellUsesPopup(SheetState& s, dnd::Character& c, dnd::CharacterSpell& spell) {
    if (!ImGui::BeginPopup("spell_uses")) return;
    ImGui::TextDisabled("Casting %s without a slot", spell.name.c_str());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    if (ImGui::InputInt("Own uses", &spell.uses)) {
        spell.uses = std::clamp(spell.uses, 0, 99);
        spell.used = std::min(spell.used, spell.uses);
        if (spell.uses > 0) spell.resource.clear();
        markDirty(s);
    }
    if (spell.uses > 0 && ImGui::Checkbox("Back on a short rest", &spell.shortRest)) markDirty(s);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    if (ImGui::BeginCombo("Or spends from", spell.resource.empty() ? "Nothing" : spell.resource.c_str())) {
        if (ImGui::Selectable("Nothing", spell.resource.empty())) {
            spell.resource.clear();
            markDirty(s);
        }
        for (const auto& r : c.resources)
            if (ImGui::Selectable(r.name.c_str(), spell.resource == r.name)) {
                spell.resource = r.name;
                spell.uses = spell.used = 0;
                markDirty(s);
            }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Neither: casting it without a slot is unlimited.");
    ImGui::EndPopup();
}

void drawCastControl(SheetState& s, dnd::Character& c, std::size_t idx) {
    auto& spell = c.spells[idx];
    if (spell.level == 0) {
        if (ImGui::SmallButton("Cast")) castSpell(s, c, spell, 0);
        return;
    }
    const int poolLeft = dnd::spellUsesLeft(c, spell);
    if (spell.uses > 0) {
        for (int u = 0; u < spell.uses; ++u) {
            ImGui::PushID(u);
            bool on = u >= spell.used;
            if (ImGui::Checkbox("##use", &on)) {
                spell.used = on ? u : u + 1;
                markDirty(s);
            }
            ui::Tooltip(spell.shortRest ? "Uses without a slot, back on a short rest"
                                        : "Uses without a slot, back on a long rest");
            ImGui::PopID();
            ImGui::SameLine(0, 2);
        }
        ImGui::SameLine();
    } else if (const dnd::CharacterResource* r = dnd::spellResource(c, spell)) {
        ImGui::TextDisabled("%s %d/%d", r->name.c_str(), r->max - r->used, r->max);
        ui::Tooltip("Casts without a slot spend from this");
        ImGui::SameLine();
    }
    bool anySlots = false;
    for (int lv = spell.level; lv <= 9; ++lv)
        anySlots = anySlots || c.slotsMax[static_cast<std::size_t>(lv - 1)] > 0 || c.pactLevel == lv;
    if (!anySlots) {
        ImGui::BeginDisabled(poolLeft == 0);
        if (ImGui::SmallButton("Cast")) castSpell(s, c, spell, 0, static_cast<int>(idx));
        ImGui::EndDisabled();
        ui::Tooltip("Cast without a spell slot");
        return;
    }
    if (ImGui::SmallButton("Cast")) ImGui::OpenPopup("cast_level");
    if (ImGui::BeginPopup("cast_level")) {
        if (poolLeft >= 0 && ImGui::Selectable(("Without a slot (" + std::to_string(poolLeft) + " left)").c_str(),
                                               false, poolLeft > 0 ? 0 : ImGuiSelectableFlags_Disabled))
            castSpell(s, c, spell, 0, static_cast<int>(idx));
        for (int lv = spell.level; lv <= 9; ++lv) {
            const auto i = static_cast<std::size_t>(lv - 1);
            const int left = c.slotsMax[i] - c.slotsUsed[i] + (c.pactLevel == lv ? c.pactSlots - c.pactUsed : 0);
            if (c.slotsMax[i] == 0 && c.pactLevel != lv) continue;
            const auto& row = spellRow(s, c, spell.name, dnd::spellEdition(c, spell));
            const std::string upcast =
                lv > spell.level && !row.scaling.perSlot.empty()
                    ? "  \xc2\xb7  " + dnd::scaledSpellDice(row.dice, row.scaling, spell.level, lv, c.level())
                    : "";
            if (ImGui::Selectable(
                    ("Level " + std::to_string(lv) + " (" + std::to_string(left) + " left)" + upcast).c_str(), false,
                    left > 0 ? 0 : ImGuiSelectableFlags_Disabled))
                castSpell(s, c, spell, lv);
        }
        ImGui::EndPopup();
    }
}

// The spells table's columns for one spell (cached; empty until the 5etools data has it).
const SheetState::SpellRow& spellRow(SheetState& s, const dnd::Character& c, const std::string& name, int edition) {
    if (edition == 0) edition = c.edition;
    const std::string key = name + "|" + std::to_string(edition);
    auto it = s.spellRows.find(key);
    if (it != s.spellRows.end() && it->second.found) return it->second;
    SheetState::SpellRow row;
    if (const dnd::RefEntry* e = FindReferenceEntry(dnd::RefKind::Spell, name, edition)) {
        row.found = true;
        for (const auto& [k, v] : e->facts) {
            if (k == "Casting Time") row.time = v;
            if (k == "Range") row.range = v;
            if (k == "Duration") {
                row.duration = v;
                row.concentration = v.find("Concentration") != std::string::npos;
            }
            if (k == "Components") row.components = v;
        }
        row.ritual = e->filters.count("ritual") > 0;
        if (const auto school = e->filters.find("school"); school != e->filters.end()) row.school = school->second;
        row.attack = mentions(e->body, "spell attack");
        static const std::pair<const char*, const char*> saves[] = {
            {"Strength saving throw", "STR"},     {"Dexterity saving throw", "DEX"},
            {"Constitution saving throw", "CON"}, {"Intelligence saving throw", "INT"},
            {"Wisdom saving throw", "WIS"},       {"Charisma saving throw", "CHA"}};
        for (const auto& [text, ability] : saves)
            if (row.save.empty() && mentions(e->body, text)) row.save = ability;
        row.dice = firstDice(e->body);
        row.scaling = dnd::spellScaling(dnd::nodesMarkdown(e->body));
    }
    return s.spellRows[key] = row;
}

// Concentration and Ritual badges and the components (the material on hover).
void DrawSpellBadges(const SheetState::SpellRow& row, bool sameLine) {
    const Palette& p = palette();
    const auto badge = [&](const char* text, const ImVec4& color, const char* tip) {
        if (sameLine) ImGui::SameLine(0, ImGui::GetFontSize() * 0.5f);
        sameLine = true;
        ImGui::TextColored(color, "%s", text);
        ui::Tooltip(tip);
    };
    if (row.concentration) badge("[C]", p.info, "Concentration");
    if (row.ritual) badge("[R]", p.accent, "Ritual: can be cast in 10 more minutes without a slot");
    if (row.components.empty()) return;
    // "V, S, M (a pinch of salt)" -> "V S M" (the material's text has commas too: only the parts' first letters).
    std::string shortForm;
    std::size_t at = 0;
    while (at < row.components.size()) {
        const char letter = row.components[at];
        const bool part =
            (letter == 'V' || letter == 'S' || letter == 'M') &&
            (at + 1 == row.components.size() || row.components[at + 1] == ',' || row.components[at + 1] == ' ');
        if (part) shortForm += (shortForm.empty() ? "" : " ") + std::string(1, letter);
        if (letter == 'M') break; // the material comes last (before R, which isn't shown)
        const auto comma = row.components.find(", ", at);
        if (comma == std::string::npos) break;
        at = comma + 2;
    }
    if (!shortForm.empty()) badge(shortForm.c_str(), p.textMuted, ("Components: " + row.components).c_str());
}

// View mode: a table per level with its slots in the header row.
void DrawSpellTable(SheetState& s, dnd::Character& c, ToolContext& /*ctx*/) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    const int attack = c.spellAttackBonus();
    if (!c.spellcastingAbility.empty()) {
        ImGui::TextColored(p.textMuted, "Spell attack");
        ImGui::SameLine();
        if (ui::FramedButton(signedText(attack).c_str(), "##spellattack", em * 2.6f))
            roll(c, "Spell attack", d20(attack));
        ui::Tooltip((std::string("Roll a spell attack") + kAdvantageTip).c_str());
        ImGui::SameLine(0, em);
        ImGui::TextColored(p.textMuted, "Save DC");
        ImGui::SameLine();
        ImGui::Text("%d", 8 + attack);
        ImGui::SameLine(0, em);
        ImGui::TextColored(p.textMuted, "Ability %s", upper(c.spellcastingAbility).c_str());
    }
    if (c.spells.size() > 8) {
        if (!c.spellcastingAbility.empty()) ImGui::SameLine(0, em * 2);
        ui::SearchBox("##spellsearch", s.spellSearch, "Search spells...", em * 14);
    }
    if (!c.spells.empty() || !c.spellcastingAbility.empty()) {
        ImGui::SameLine(0, em * 2);
        if (ImGui::Button(ICON_FA_BOOK_OPEN " Manage spells")) {
            s.manageSpells = !s.manageSpells;
            s.detailKind.clear();
        }
        ui::Tooltip("Prepare, learn and remove spells from the class lists (both editions), like D&D Beyond");
    }
    // Only what can be cast: cantrips, prepared and always-prepared spells, a known caster's spells.
    // The rest (a Wizard's unprepared spellbook) lives in Manage spells.
    const auto shown = [&s, &c](const dnd::CharacterSpell& sp) {
        const bool ready = sp.level == 0 || sp.prepared || sp.alwaysPrepared || dnd::spellCasterKind(c, sp) == "known";
        return ready && (s.spellSearch.empty() || dnd::containsIgnoreCase(sp.name, s.spellSearch));
    };
    std::vector<int> levels;
    levels.reserve(c.spells.size() + 9);
    for (const auto& sp : c.spells)
        if (shown(sp)) levels.push_back(sp.level);
    for (int i = 0; i < 9; ++i)
        if (c.slotsMax[static_cast<std::size_t>(i)] > 0 || (c.pactSlots > 0 && c.pactLevel == i + 1))
            levels.push_back(i + 1);
    std::sort(levels.begin(), levels.end());
    levels.erase(std::unique(levels.begin(), levels.end()), levels.end());
    for (const int level : levels) {
        ImGui::PushID(level);
        ImGui::Spacing();
        ui::SectionLabel(level == 0 ? "Cantrips" : ("Level " + std::to_string(level)).c_str());
        if (level > 0) {
            const auto i = static_cast<std::size_t>(level - 1);
            if (c.slotsMax[i] > 0) {
                ImGui::SameLine(em * 6);
                DrawResourcePips(s, c.slotsMax[i], c.slotsUsed[i], "slots");
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, "slots");
            }
            if (c.pactSlots > 0 && c.pactLevel == level) {
                ImGui::SameLine(0, em);
                DrawResourcePips(s, c.pactSlots, c.pactUsed, "pact");
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, "pact");
            }
        }
        const bool any = std::any_of(c.spells.begin(), c.spells.end(),
                                     [&](const auto& sp) { return sp.level == level && shown(sp); });
        if (any && ImGui::BeginTable("spells", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 2.4f);
            ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthStretch, 1.1f);
            ImGui::TableSetupColumn("Range", ImGuiTableColumnFlags_WidthStretch, 1.1f);
            ImGui::TableSetupColumn("Hit / DC", ImGuiTableColumnFlags_WidthStretch, 0.9f);
            ImGui::TableSetupColumn("Effect", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableSetupColumn("Notes", ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, em * 3.2f);
            ImGui::TableHeadersRow();
            for (std::size_t idx = 0; idx < c.spells.size(); ++idx) {
                auto& spell = c.spells[idx];
                if (spell.level != level || !shown(spell)) continue;
                const auto& row = spellRow(s, c, spell.name, dnd::spellEdition(c, spell));
                ImGui::PushID(static_cast<int>(idx));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const int spellEd = dnd::spellEdition(c, spell);
                const bool open = s.detailKind == "spell" && s.detailName == spell.name && s.detailEdition == spellEd;
                if (ImGui::Selectable((spell.name + "##name").c_str(), open, ImGuiSelectableFlags_AllowOverlap))
                    OpenDetails(s, "spell", spell.name, spellEd);
                bool line = false;
                if (!spell.source.empty() || !row.school.empty()) {
                    ImGui::TextColored(
                        p.textMuted, "%s",
                        (row.school + (row.school.empty() || spell.source.empty() ? "" : " \xc2\xb7 ") + spell.source)
                            .c_str());
                    line = true;
                }
                if (dnd::spellEdition(c, spell) == 2014 && c.edition == 2024) {
                    if (line) ImGui::SameLine(0, em * 0.5f);
                    ImGui::TextColored(p.textMuted, "\xc2\xb7 Legacy");
                    ui::Tooltip("A 2014 spell (D&D Beyond calls these Legacy)");
                    line = true;
                }
                DrawSpellBadges(row, line);
                ImGui::TableNextColumn();
                ImGui::TextColored(p.textMuted, "%s", row.time.c_str());
                ImGui::TableNextColumn();
                ImGui::TextColored(p.textMuted, "%s", row.range.c_str());
                ImGui::TableNextColumn();
                if (row.attack) {
                    if (ui::FramedButton(signedText(attack).c_str(), "##hit", em * 2.6f))
                        roll(c, spell.name + " attack", d20(attack));
                } else if (!row.save.empty()) {
                    ImGui::Text("%s %d", row.save.c_str(), 8 + attack);
                }
                ImGui::TableNextColumn();
                if (!row.dice.empty()) {
                    const std::string dice =
                        dnd::scaledSpellDice(row.dice, row.scaling, spell.level, spell.level, c.level());
                    if (ui::FramedButton(dice.c_str(), "##fx")) roll(c, spell.name, dice);
                }
                ImGui::TableNextColumn();
                {
                    std::string notes = row.duration;
                    if (notes.rfind("Concentration, up to ", 0) == 0) notes = "C, " + notes.substr(21);
                    if (!spell.notes.empty()) notes += (notes.empty() ? "" : " \xc2\xb7 ") + spell.notes;
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextColored(p.textMuted, "%s", notes.c_str());
                    ImGui::PopTextWrapPos();
                }
                ImGui::TableNextColumn();
                drawCastControl(s, c, idx);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        ImGui::PopID();
    }
    if (c.spells.empty()) ImGui::TextColored(p.textMuted, "No spells.");
}

void DrawSpells(SheetState& s, dnd::Character& c, ToolContext& ctx) {
    if (!s.editing) {
        DrawSpellTable(s, c, ctx);
        return;
    }
    const Palette& p = palette();
    const int attack = c.spellAttackBonus();
    if (!c.spellcastingAbility.empty())
        ImGui::Text("Spell attack %s  \xc2\xb7  Save DC %d  \xc2\xb7  Ability %s", signedText(attack).c_str(),
                    8 + attack, upper(c.spellcastingAbility).c_str());
    if (s.editing) {
        const char* abilities[] = {"None", "STR", "DEX", "CON", "INT", "WIS", "CHA"};
        int current = 0;
        for (std::size_t i = 0; i < 6; ++i)
            if (c.spellcastingAbility == dnd::kAbilityKeys[i]) current = static_cast<int>(i) + 1;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        if (ImGui::Combo("Spellcasting ability", &current, abilities, 7)) {
            c.spellcastingAbility = current == 0 ? "" : dnd::kAbilityKeys[static_cast<std::size_t>(current - 1)];
            markDirty(s);
        }
    }
    // Slots
    for (std::size_t i = 0; i < 9; ++i) {
        if (s.editing) {
            ImGui::PushID(static_cast<int>(i));
            if (EditInt(("Level " + std::to_string(i + 1) + " slots").c_str(), c.slotsMax[i], 0, 9)) markDirty(s);
            ImGui::PopID();
            continue;
        }
        if (c.slotsMax[i] == 0) continue;
        ImGui::Text("Level %zu", i + 1);
        DrawResourcePips(s, c.slotsMax[i], c.slotsUsed[i], ("slot" + std::to_string(i)).c_str());
        ImGui::SameLine(0, 18);
    }
    if (c.pactSlots > 0 && !s.editing) {
        ImGui::Text("Pact (level %d)", c.pactLevel);
        DrawResourcePips(s, c.pactSlots, c.pactUsed, "pact");
    }
    if (!s.editing) ImGui::NewLine();

    // Spells by level
    std::vector<int> order(c.spells.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&c](int a, int b) {
        return c.spells[static_cast<std::size_t>(a)].level < c.spells[static_cast<std::size_t>(b)].level;
    });
    int lastLevel = -1, remove = -1;
    for (int idx : order) {
        auto& spell = c.spells[static_cast<std::size_t>(idx)];
        if (spell.level != lastLevel) {
            lastLevel = spell.level;
            ImGui::Spacing();
            ui::SectionLabel(spell.level == 0 ? "Cantrips" : ("Level " + std::to_string(spell.level)).c_str());
        }
        ImGui::PushID(idx);
        // Same columns for every row: a compact "prepared" box (a blank for cantrips), name, class, Cast.
        const float rowX = ImGui::GetCursorPosX();
        const float em = ImGui::GetFontSize();
        if (spell.level > 0 && dnd::spellCasterKind(c, spell) != "known") {
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
            if (ImGui::Checkbox("##prep", &spell.prepared)) markDirty(s);
            ImGui::PopStyleVar();
            ui::Tooltip(spell.alwaysPrepared ? "Always prepared" : "Prepared");
        } else {
            ImGui::Dummy(ImVec2(em, em));
        }
        ImGui::SameLine(rowX + em * 1.6f);
        const bool open = s.openSpell == spell.name;
        if (ImGui::Selectable((spell.name + "##name").c_str(), open, 0, ImVec2(em * 14, 0)))
            s.openSpell = open ? "" : spell.name;
        ImGui::SameLine(rowX + em * 16.2f);
        ImGui::TextColored(p.textMuted, "%s", spell.source.c_str());
        ImGui::SameLine(rowX + em * 24);
        drawCastControl(s, c, static_cast<std::size_t>(idx));
        if (s.editing) {
            if (spell.level > 0) {
                ImGui::SameLine();
                if (ui::SmallIconButton(ICON_FA_HOURGLASS_HALF, "##uses")) ImGui::OpenPopup("spell_uses");
                ui::Tooltip("Uses without a slot (from a feat or species)");
                drawSpellUsesPopup(s, c, spell);
            }
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = idx;
        }
        if (open) {
            ImGui::Indent();
            if (const dnd::RefEntry* entry =
                    FindReferenceEntry(dnd::RefKind::Spell, spell.name, dnd::spellEdition(c, spell))) {
                if (!entry->subtitle.empty()) ImGui::TextColored(p.textMuted, "%s", entry->subtitle.c_str());
                for (const auto& [k, v] : entry->facts) ImGui::TextWrapped("%s: %s", k.c_str(), v.c_str());
                DrawEntryNodes(ctx, entry->body, c.name);
            } else {
                ImGui::TextColored(p.textMuted, "No details: load the 5etools data in Settings (or it's homebrew).");
            }
            ImGui::Unindent();
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.spells.erase(c.spells.begin() + remove);
        markDirty(s);
    }
    if (c.spells.empty()) ImGui::TextColored(p.textMuted, "No spells.");
    if (s.editing) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        const bool enter = ImGui::InputTextWithHint("##newspell", "Add a spell by name", &s.newSpell,
                                                    ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((ImGui::Button("Add") || enter) && !dnd::trim(s.newSpell).empty()) {
            dnd::CharacterSpell spell;
            spell.name = dnd::trim(s.newSpell);
            if (const dnd::RefEntry* e =
                    FindReferenceEntry(dnd::RefKind::Spell, spell.name, dnd::spellEdition(c, spell))) {
                spell.name = e->name;
                const auto it = e->filters.find("level");
                if (it != e->filters.end()) spell.level = std::atoi(it->second.c_str());
            }
            spell.prepared = true;
            c.spells.push_back(spell);
            s.newSpell.clear();
            markDirty(s);
        }
    }
}

// An item's always-on effect: the wand applies its 5etools bonuses (or opens the effect to edit).
// Lit while the effect is on (equipped, and attuned when it needs it). True when it changed the item.
bool DrawItemEffectButton(SheetState& s, const dnd::Character& c, dnd::CharacterItem& item) {
    const Palette& p = palette();
    const auto& data = item.effect ? std::nullopt : itemDataFor(s, item.name, c.edition);
    const bool on = item.effect && item.equipped && (!item.needsAttunement || item.attuned);
    ImGui::PushStyleColor(ImGuiCol_Text, on ? p.accent : item.effect || data ? p.text : p.textMuted);
    const bool clicked = ui::SmallIconButton(ICON_FA_WAND_MAGIC_SPARKLES, "##fx");
    ImGui::PopStyleColor();
    bool changed = false;
    if (item.effect)
        ui::Tooltip((dnd::effectSummary(*item.effect) + (on ? "\nIn effect. Click to edit."
                                                         : item.needsAttunement
                                                             ? "\nEquip and attune it for this. Click to edit."
                                                             : "\nEquip it for this. Click to edit."))
                        .c_str());
    else if (data)
        ui::Tooltip(("Apply its bonuses from the item data:\n" + dnd::effectSummary(data->first) +
                     (data->second ? "\n(needs attunement)" : ""))
                        .c_str());
    else
        ui::Tooltip("Give it an always-on effect (AC, saves, ability scores...)");
    static dnd::CharacterEffect draft;
    static bool needsAttunement = false;
    if (clicked) {
        if (!item.effect && data) {
            item.effect = data->first;
            item.needsAttunement = data->second;
            Toast(item.name + ": " + dnd::effectSummary(data->first), ToastKind::Info);
            return true;
        }
        draft = item.effect.value_or(dnd::CharacterEffect{});
        if (draft.name.empty()) draft.name = item.name;
        if (draft.source.empty()) draft.source = "Item";
        needsAttunement = item.needsAttunement;
        ImGui::OpenPopup("item_effect");
    }
    if (ImGui::BeginPopup("item_effect")) {
        EditEffectFields(draft, false);
        ImGui::Checkbox("Needs attunement", &needsAttunement);
        if (ImGui::Button(ICON_FA_CHECK " Save")) {
            item.effect = draft;
            item.needsAttunement = needsAttunement;
            changed = true;
            ImGui::CloseCurrentPopup();
        }
        if (item.effect) {
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_TRASH " Remove the effect")) {
                item.effect.reset();
                changed = true;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    return changed;
}

// The Attunement view, D&D Beyond style: three slots with the attuned items, then the items that could be.
void DrawAttunement(SheetState& s, dnd::Character& c, int attuned) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    const auto row = [&](dnd::CharacterItem& item, std::size_t i, bool on) {
        ImGui::PushID(static_cast<int>(i));
        ui::BeginCard("att");
        if (ImGui::Selectable(item.name.c_str(), false, 0, ImVec2(ImGui::GetContentRegionAvail().x - em * 6, 0)))
            OpenDetails(s, "item", item.name);
        ImGui::SameLine(ImGui::GetContentRegionMax().x - em * 5.5f);
        if (on) {
            if (ImGui::Button("Unattune", ImVec2(em * 5.5f, 0))) {
                item.attuned = false;
                markDirty(s);
            }
        } else {
            ImGui::BeginDisabled(attuned >= 3);
            if (ImGui::Button("Attune", ImVec2(em * 5.5f, 0))) {
                item.attuned = true;
                markDirty(s);
            }
            ImGui::EndDisabled();
            if (attuned >= 3) ui::Tooltip("All three attunement slots are used: unattune an item first");
        }
        const std::string line = itemTypeLine(item, true);
        ImGui::TextColored(p.textMuted, "%s", line.c_str());
        ui::EndCard();
        ImGui::PopID();
    };
    ui::SectionLabel("Attuned items");
    int shown = 0;
    for (std::size_t i = 0; i < c.items.size(); ++i)
        if (c.items[i].attuned) {
            row(c.items[i], i, true);
            ++shown;
        }
    for (int slot = shown; slot < 3; ++slot) ImGui::TextColored(p.textMuted, "  %d. Empty attunement slot", slot + 1);
    if (attuned > 3)
        ImGui::TextColored(p.danger, ICON_FA_TRIANGLE_EXCLAMATION "  Attuned to %d items (3 at most)", attuned);
    ImGui::Spacing();
    ui::SectionLabel("Attunable items");
    bool any = false;
    for (std::size_t i = 0; i < c.items.size(); ++i)
        if (!c.items[i].attuned && attunable(s, c.items[i], c.edition)) {
            row(c.items[i], i, false);
            any = true;
        }
    if (!any) ImGui::TextColored(p.textMuted, "No other items here require attunement.");
}

void DrawInventory(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const char* coins[] = {"CP", "SP", "EP", "GP", "PP"};
    for (std::size_t i = 0; i < 5; ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "%s", coins[i]);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
        if (ImGui::InputInt("##coin", &c.coins[i], 0)) {
            c.coins[i] = std::max(0, c.coins[i]);
            markDirty(s);
        }
        ImGui::PopID();
        if (i < 4) ImGui::SameLine();
    }
    // Add or spend an amount; spending breaks larger coins (or uses smaller ones) when needed.
    {
        static int amount = 1, coin = 3;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
        ImGui::InputInt("##moneyAmt", &amount, 0);
        amount = std::max(1, amount);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4);
        ImGui::Combo("##moneyCoin", &coin, coins, 5);
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_PLUS " Add")) {
            dnd::changeCoins(c.coins, coin, amount);
            markDirty(s);
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_MINUS " Spend")) {
            std::string note;
            if (dnd::changeCoins(c.coins, coin, -amount, &note)) {
                markDirty(s);
                if (!note.empty()) Toast(c.name + ": " + note, ToastKind::Info);
            } else {
                Toast(c.name + " doesn't have enough money for that", ToastKind::Error);
            }
        }
        ui::Tooltip("Breaks larger coins (or uses smaller ones) when there aren't enough of this one");
    }
    const double weight = dnd::carriedWeight(c);
    int attuned = 0;
    for (const auto& item : c.items) attuned += item.attuned ? 1 : 0;
    if (const int mode = dnd::encumbranceMode(c, s.encumbrance); mode > 0) {
        const int str = c.abilities[dnd::Str], capacity = str * 15;
        if (weight > capacity)
            ImGui::TextColored(p.danger,
                               ICON_FA_TRIANGLE_EXCLAMATION "  Carrying %.1f lb of %d lb: over the carrying capacity",
                               weight, capacity);
        else if (mode == 2 && weight > str * 10)
            ImGui::TextColored(p.danger,
                               ICON_FA_TRIANGLE_EXCLAMATION "  Carrying %.1f lb: heavily encumbered (speed -20 ft., "
                                                            "disadvantage on STR, DEX and CON rolls and attacks)",
                               weight);
        else if (mode == 2 && weight > str * 5)
            ImGui::TextColored(p.warning, "Carrying %.1f lb: encumbered (speed -10 ft.)", weight);
        else
            ImGui::TextColored(p.textMuted, "Carrying %.1f lb of %d lb (STR x 15)", weight, capacity);
        ImGui::SameLine(0, ImGui::GetFontSize() * 1.5f);
    }
    if (attuned > 3)
        ImGui::TextColored(p.danger, ICON_FA_TRIANGLE_EXCLAMATION "  Attuned to %d items (3 at most)", attuned);
    else
        ImGui::TextColored(p.textMuted, "Attuned to %d of 3", attuned);
    ImGui::SameLine(0, ImGui::GetFontSize() * 1.5f);
    bool track = s.encumbrance;
    if (ImGui::Checkbox("Encumbrance", &track)) {
        std::string error;
        if (campaigns().campaign->setProperty("encumbrance", track ? "on" : "off", &error))
            s.encumbrance = track;
        else
            Toast("Couldn't save the encumbrance choice: " + error, ToastKind::Error);
    }
    ui::Tooltip("Track carried weight against carrying capacity, for every character in this campaign (also on the "
                "player pages)");
    if (ImGui::Checkbox("Track ammunition", &c.trackAmmo)) markDirty(s);
    ui::Tooltip("Attack rolls with an Ammunition weapon use one arrow, bolt or bullet from the inventory");
    const char* views[] = {"All items", "Attunement", "Infusions"};
    const bool artificer = dnd::infusionLimits(c).first > 0;
    if (!artificer && s.inventoryView == 2) s.inventoryView = 0;
    ui::SegmentedControl("##invview", views, artificer ? 3 : 2, &s.inventoryView);
    if (s.inventoryView == 1) {
        DrawAttunement(s, c, attuned);
        return;
    }
    if (s.inventoryView == 2) {
        DrawInfusions(s, c);
        return;
    }
    // Containers, like D&D Beyond: carried items first, then each container with what's in it ("Backpack (7)
    // 24/30 lb"). An item whose container is gone counts as carried.
    std::vector<std::size_t> boxes;
    for (std::size_t i = 0; i < c.items.size(); ++i)
        if (dnd::containerRule(c.items[i])) boxes.push_back(i);
    const auto boxOf = [&](const dnd::CharacterItem& item) -> int {
        for (std::size_t b : boxes)
            if (c.items[b].name == item.container && &c.items[b] != &item) return static_cast<int>(b);
        return -1;
    };
    int remove = -1;
    const auto drawTable = [&](const char* id, const std::vector<std::size_t>& rows) {
        if (ImGui::BeginTable(id, 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch, 3.0f);
            ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("Weight", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("Equipped", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("Attuned", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed,
                                    ImGui::GetFontSize() * (boxes.empty() ? 3.4f : 5.0f));
            ImGui::TableHeadersRow();
            for (std::size_t i : rows) {
                auto& item = c.items[i];
                const std::string oldName = item.name;
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                bool changed = false;
                ImGui::TableNextColumn();
                const bool recover = c.trackAmmo && item.spent > 1;
                const std::string recoverLabel = "Recover half (" + std::to_string(item.spent / 2) + ")";
                if (ui::SmallIconButton(ICON_FA_CIRCLE_INFO, "##info")) OpenDetails(s, "item", item.name);
                ui::Tooltip("Details");
                ImGui::SameLine(0, 2);
                ImGui::SetNextItemWidth(recover
                                            ? -(ImGui::CalcTextSize(recoverLabel.c_str()).x +
                                                ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetStyle().ItemSpacing.x)
                                            : -1);
                const std::string rarity = rarityOf(s, item, c.edition);
                if (!rarity.empty()) ImGui::PushStyleColor(ImGuiCol_Text, ui::RarityColor(rarity));
                if (ImGui::InputText("##n", &item.name)) {
                    changed = true;
                    dnd::renameContainer(c, oldName, item.name); // its contents follow
                }
                if (!rarity.empty()) ImGui::PopStyleColor();
                if (const std::string line = itemTypeLine(item, attunable(s, item, c.edition));
                    !line.empty() && ImGui::IsItemHovered() && !ImGui::IsItemActive())
                    ui::ShowTooltip(line.c_str());
                if (recover) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(recoverLabel.c_str())) {
                        item.quantity += item.spent / 2;
                        item.spent = 0;
                        changed = true;
                    }
                    ui::Tooltip(
                        (std::to_string(item.spent) + " used since the last recovery: get half of them back").c_str());
                }
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputInt("##q", &item.quantity, 0)) {
                    item.quantity = std::max(0, item.quantity);
                    changed = true;
                }
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputDouble("##w", &item.weight, 0, 0, "%.2g");
                ImGui::TableNextColumn();
                changed |= ImGui::Checkbox("##e", &item.equipped);
                ImGui::TableNextColumn();
                if (attunable(s, item, c.edition)) {
                    changed |= ImGui::Checkbox("##a", &item.attuned);
                    ui::Tooltip(item.attuned ? "Attuned" : "Requires attunement");
                } else {
                    ImGui::TextColored(p.textMuted, "-");
                }
                ImGui::TableNextColumn();
                changed |= DrawItemEffectButton(s, c, item);
                if (!boxes.empty() && !(boxes.size() == 1 && boxes[0] == i)) {
                    ImGui::SameLine(0, 2);
                    if (ui::SmallIconButton(ICON_FA_BOX_OPEN, "##move")) ImGui::OpenPopup("move");
                    ui::Tooltip("Move to a container");
                    if (ImGui::BeginPopup("move")) {
                        if (ImGui::Selectable("Equipment (carried)", boxOf(item) < 0)) {
                            item.container.clear();
                            changed = true;
                        }
                        for (std::size_t b : boxes) {
                            if (b == i) continue;
                            const std::string name = c.items[b].name;
                            const bool allowed = dnd::canPutInContainer(c, i, name);
                            if (ImGui::Selectable((name + "##" + std::to_string(b)).c_str(),
                                                  boxOf(item) == static_cast<int>(b),
                                                  allowed ? 0 : ImGuiSelectableFlags_Disabled)) {
                                item.container = name;
                                changed = true;
                            }
                        }
                        ImGui::EndPopup();
                    }
                }
                ImGui::SameLine(0, 2);
                if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
                if (changed) markDirty(s);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    };
    std::vector<std::size_t> carried;
    for (std::size_t i = 0; i < c.items.size(); ++i)
        if (boxOf(c.items[i]) < 0) carried.push_back(i);
    if (!boxes.empty()) ui::SectionLabel("Equipment");
    drawTable("items", carried);
    for (std::size_t b : boxes) {
        std::vector<std::size_t> inside;
        for (std::size_t i = 0; i < c.items.size(); ++i)
            if (boxOf(c.items[i]) == static_cast<int>(b)) inside.push_back(i);
        const auto rule = *dnd::containerRule(c.items[b]);
        const double w = dnd::containerContentsWeight(c, c.items[b].name);
        const bool over = rule.capacity > 0 && w > rule.capacity;
        ImGui::PushID(static_cast<int>(b));
        ImGui::Spacing();
        ui::SectionLabel((c.items[b].name + " (" + std::to_string(inside.size()) + ")").c_str());
        ImGui::SameLine();
        char text[96];
        if (rule.capacity > 0)
            std::snprintf(text, sizeof text, "%.4g/%.4g lb%s%s", w, rule.capacity, over ? ": over capacity" : "",
                          rule.weightless ? " \xc2\xb7 contents weigh nothing" : "");
        else
            std::snprintf(text, sizeof text, "%.4g lb%s", w, rule.weightless ? " \xc2\xb7 contents weigh nothing" : "");
        ImGui::TextColored(over ? p.danger : p.textMuted, "%s", text);
        if (inside.empty())
            ImGui::TextColored(p.textMuted, "Empty. Use the box button on an item to put it here.");
        else
            drawTable("contents", inside);
        ImGui::PopID();
    }
    if (remove >= 0) {
        const std::string gone = c.items[static_cast<std::size_t>(remove)].name;
        c.items.erase(c.items.begin() + remove);
        dnd::renameContainer(c, gone, ""); // what was in it is carried
        markDirty(s);
    }
    if (ImGui::SmallButton(ICON_FA_PLUS " Add an item")) {
        c.items.push_back(
            {"New item", 1, 0, false, false, "", 0, false, std::nullopt, "", "", "", "", "", "", "", 0, false});
        markDirty(s);
    }
}

void EditList(SheetState& s, const char* label, std::vector<std::string>& list) {
    std::string text;
    for (const auto& v : list) text += (text.empty() ? "" : ", ") + v;
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize(label).x - ImGui::GetStyle().ItemInnerSpacing.x * 2);
    if (ImGui::InputText(label, &text, ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit()) {
        list.clear();
        std::size_t start = 0;
        while (start <= text.size()) {
            auto end = text.find(',', start);
            if (end == std::string::npos) end = text.size();
            const std::string v = dnd::trim(text.substr(start, end - start));
            if (!v.empty()) list.push_back(v);
            start = end + 1;
        }
        markDirty(s);
    }
}

void DrawFeatures(SheetState& s, dnd::Character& c, ToolContext& ctx) {
    (void)ctx;
    const Palette& p = palette();
    if (s.editing) { // shown on the main sheet (Proficiencies & Training) when not editing
        ui::SectionLabel("Proficiencies and languages");
        EditList(s, "Armor", c.armorProficiencies);
        EditList(s, "Weapons", c.weaponProficiencies);
        EditList(s, "Tools", c.toolProficiencies);
        EditList(s, "Languages", c.languages);
        EditList(s, "Senses", c.senses);
        EditList(s, "Resistances", c.resistances);
        EditList(s, "Immunities", c.immunities);
        EditList(s, "Vulnerabilities", c.vulnerabilities);
        if (c.edition == 2024) {
            EditList(s, "Weapon masteries", c.masteries);
            ui::Tooltip(("Weapons the character mastered (up to " + std::to_string(dnd::masteryLimit(c)) +
                         "), comma-separated: Longsword, Shortbow")
                            .c_str());
        }
    }
    ImGui::Spacing();
    if (!s.editing && c.features.size() > 6)
        ui::SearchBox("##featsearch", s.featureSearch, "Search features...", ImGui::GetFontSize() * 16);
    if (!s.editing) { // grouped by where they come from
        static const std::pair<dnd::FeatureGroup, const char*> groups[] = {
            {dnd::FeatureGroup::Class, "Class features"},
            {dnd::FeatureGroup::Species, "Species traits"},
            {dnd::FeatureGroup::Feat, "Feats"},
            {dnd::FeatureGroup::Background, "Background"},
            {dnd::FeatureGroup::Other, "Other"}};
        for (const auto& [group, title] : groups) {
            bool any = false;
            for (std::size_t i = 0; i < c.features.size(); ++i) {
                const auto& f = c.features[i];
                if (dnd::featureGroup(c, f) != group) continue;
                if (!s.featureSearch.empty() && !dnd::containsIgnoreCase(f.name, s.featureSearch) &&
                    !dnd::containsIgnoreCase(f.text, s.featureSearch))
                    continue;
                if (!any) {
                    ImGui::Spacing();
                    ui::SectionLabel(title);
                    any = true;
                }
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::CollapsingHeader((f.name + (f.source.empty() ? "" : "  \xc2\xb7  " + f.source)).c_str())) {
                    DrawFeatureText(f.text);
                }
                ImGui::PopID();
            }
        }
        if (c.features.empty()) ImGui::TextColored(p.textMuted, "No features.");
        return;
    }
    ui::SectionLabel("Features and traits");
    int remove = -1;
    for (std::size_t i = 0; i < c.features.size(); ++i) {
        auto& f = c.features[i];
        ImGui::PushID(static_cast<int>(i));
        if (s.editing) {
            bool changed = false;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
            changed |= ImGui::InputText("##name", &f.name);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
            changed |= ImGui::InputTextWithHint("##src", "Source", &f.source);
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
            changed |= ImGui::InputTextMultiline("##text", &f.text, ImVec2(-1, ImGui::GetFontSize() * 5));
            if (changed) markDirty(s);
        } else if (ImGui::CollapsingHeader((f.name + (f.source.empty() ? "" : "  \xc2\xb7  " + f.source)).c_str())) {
            DrawFeatureText(f.text);
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.features.erase(c.features.begin() + remove);
        markDirty(s);
    }
    if (s.editing && ImGui::SmallButton(ICON_FA_PLUS " Add a feature")) {
        c.features.push_back({"New feature", "", ""});
        markDirty(s);
    }
}

// "Add a companion": any bestiary creature (search) or a class companion built for the owner.
void DrawAddCompanion(SheetState& s, dnd::Character& c) {
    static std::string query;
    static int kind = 0;
    static const char* kKinds[] = {"Companion", "Familiar", "Summon", "Mount"};
    if (ImGui::Button(ICON_FA_PLUS " Add a companion")) {
        query.clear();
        ImGui::OpenPopup("add_companion");
    }
    if (!ImGui::BeginPopup("add_companion")) return;
    const auto add = [&](const dnd::Companion& m) {
        if (c.companions.size() >= 20) return;
        c.companions.push_back(m);
        markDirty(s);
        ImGui::CloseCurrentPopup();
    };
    ui::SectionLabel("Class companions (scale with your level)");
    for (const auto& name : dnd::classCompanionNames())
        if (ImGui::Selectable(name.c_str()))
            if (auto m = dnd::classCompanion(name, c)) add(*m);
    ImGui::Separator();
    ui::SectionLabel("From the bestiary");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    ImGui::Combo("as", &kind, kKinds, 4);
    ImGui::SameLine();
    ui::SearchBox("##companion_search", query, "Owl, Wolf, Riding Horse...", ImGui::GetFontSize() * 14);
    if (query.size() >= 2) {
        const std::string q = dnd::toLower(query);
        int shown = 0;
        ImGui::BeginChild("##companion_results", ImVec2(ImGui::GetFontSize() * 24, ImGui::GetFontSize() * 12));
        for (const dnd::Monster* m : MonstersForEdition()) {
            if (dnd::toLower(m->name).find(q) == std::string::npos) continue;
            if (++shown > 60) break;
            if (ImGui::Selectable((m->name + "  (CR " + m->challenge + ", " + m->source + ")").c_str()))
                add(dnd::companionFromMonster(*m, kKinds[kind]));
        }
        if (shown == 0) ImGui::TextDisabled("No creature matches.");
        ImGui::EndChild();
    }
    ImGui::EndPopup();
}

// Wild Shape (Druids): the beasts allowed now, searched; the form shows on the HP card with Revert.
void DrawWildShape(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    bool druid = false;
    for (const auto& k : c.classes) druid = druid || dnd::toLower(k.name) == "druid";
    if (!druid && !c.wildShape) return;
    ui::SectionLabel("Wild Shape");
    if (c.wildShape) {
        const auto& w = *c.wildShape;
        ImGui::Text(ICON_FA_PAW " %s   " ICON_FA_SHIELD_HALVED " %d   %s   STR %d DEX %d CON %d", w.name.c_str(),
                    w.armorClass, w.speed.c_str(), w.physical[0], w.physical[1], w.physical[2]);
        if (w.ownHp) ImGui::TextColored(p.textMuted, "Form HP %d / %d (damage past 0 carries over)", w.hp, w.maxHp);
        if (ImGui::Button("Revert")) {
            dnd::endWildShape(c);
            markDirty(s);
        }
        ImGui::Spacing();
        return;
    }
    static std::string query;
    ImGui::TextColored(p.textMuted, "Allowed: %s", dnd::wildShapeLimit(c).c_str());
    ui::SearchBox("##wildshape_search", query, "Beast: Wolf, Brown Bear...", ImGui::GetFontSize() * 14);
    if (query.size() < 2) return;
    const std::string q = dnd::toLower(query);
    int shown = 0;
    for (const dnd::Monster* m : MonstersForEdition()) {
        if (dnd::toLower(m->name).find(q) == std::string::npos) continue;
        std::string why;
        if (!dnd::canWildShapeInto(c, *m, &why)) {
            if (dnd::toLower(m->sizeType).find("beast") == std::string::npos) continue;
            ImGui::TextDisabled("%s (CR %s): %s", m->name.c_str(), m->challenge.c_str(), why.c_str());
        } else if (ImGui::Selectable((ICON_FA_PAW " " + m->name + "  (CR " + m->challenge + ", AC " +
                                      std::to_string(m->armorClass) + ", " + std::to_string(m->hitPoints) + " HP, " +
                                      m->speed + ")")
                                         .c_str())) {
            if (dnd::startWildShape(c, dnd::wildShapeFrom(*m))) {
                markDirty(s);
                query.clear();
            } else {
                Toast("No Wild Shape uses left", ToastKind::Warning);
            }
            break;
        }
        if (++shown >= 12) break;
    }
}

// The Companions tab: each companion's mini sheet (HP, conditions, attacks, notes, stat block),
// editable in edit mode; scaling class companions offer "Rescale" when the owner's level changes them.
void DrawCompanions(SheetState& s, dnd::Character& c, ToolContext& ctx) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    DrawWildShape(s, c);
    if (c.companions.empty())
        ImGui::TextColored(p.textMuted, "No companions. Familiars, beast companions, summons and mounts go here.");
    int remove = -1;
    for (std::size_t i = 0; i < c.companions.size(); ++i) {
        dnd::Companion& m = c.companions[i];
        ImGui::PushID(static_cast<int>(i) + 500);
        const std::string who = c.name + "'s " + m.name;
        const auto rollFor = [&](const std::string& what, const std::string& formula) {
            RollToHistory(formula, kPage, RollTarget::Default, std::string(who).append(": ").append(what));
        };
        ImGui::Spacing();
        ImGui::PushFont(nullptr, em * 1.15f);
        ImGui::TextUnformatted(m.name.c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s   " ICON_FA_SHIELD_HALVED " %d   %s", m.kind.c_str(), m.armorClass,
                           m.speed.c_str());
        if (dnd::companionNeedsRescale(m, c)) {
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_FA_ARROWS_ROTATE " Rescale")) {
                dnd::rescaleCompanion(m, c);
                markDirty(s);
            }
            ui::Tooltip(("Your level or scores changed its numbers: update its AC, HP and attacks for level " +
                         std::to_string(c.level()) + " (other edits stay)")
                            .c_str());
        }
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##rmc")) ImGui::OpenPopup("remove_companion");
        ui::Tooltip("Remove this companion");
        if (ImGui::BeginPopup("remove_companion")) {
            ImGui::Text("Remove %s?", m.name.c_str());
            if (ImGui::Button("Remove")) {
                remove = static_cast<int>(i);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        // HP
        if (const int change = ui::HpBar("##chp", m.hp, m.maxHp, em * 14, true, m.tempHp); change != 0) {
            if (change < 0) {
                const int fromTemp = std::min(m.tempHp, -change);
                m.tempHp -= fromTemp;
                m.hp = std::max(0, m.hp + change + fromTemp);
            } else {
                m.hp = std::min(m.maxHp, m.hp + change);
            }
            markDirty(s);
        }
        // Conditions
        int removeCondition = -1;
        for (std::size_t k = 0; k < m.conditions.size(); ++k) {
            bool closed = false;
            ImGui::PushID(static_cast<int>(k));
            ui::Chip(m.conditions[k].c_str(), p.warning, true, &closed);
            ImGui::PopID();
            if (closed) removeCondition = static_cast<int>(k);
            ImGui::SameLine();
        }
        if (removeCondition >= 0) {
            m.conditions.erase(m.conditions.begin() + removeCondition);
            markDirty(s);
        }
        if (ImGui::SmallButton(ICON_FA_PLUS " Condition")) ImGui::OpenPopup("companion_condition");
        if (ImGui::BeginPopup("companion_condition")) {
            for (const char* name : dnd::kConditionNames)
                if (std::find(m.conditions.begin(), m.conditions.end(), name) == m.conditions.end() &&
                    ImGui::Selectable(name)) {
                    m.conditions.emplace_back(name);
                    markDirty(s);
                }
            ImGui::EndPopup();
        }
        // Scores: click for a check
        static const char* kNames[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
        for (std::size_t a = 0; a < 6; ++a) {
            const int mod = m.abilities[a] >= 10 ? (m.abilities[a] - 10) / 2 : -((11 - m.abilities[a]) / 2);
            if (a > 0) ImGui::SameLine();
            ImGui::PushID(static_cast<int>(a));
            if (s.editing) {
                ImGui::SetNextItemWidth(em * 3.2f);
                if (ImGui::InputInt(kNames[a], &m.abilities[a], 0)) {
                    m.abilities[a] = std::clamp(m.abilities[a], 1, 30);
                    markDirty(s);
                }
            } else if (ImGui::SmallButton((std::string(kNames[a]) + " " + std::to_string(m.abilities[a]) + " (" +
                                           signedText(mod) + ")")
                                              .c_str())) {
                rollFor(std::string(kNames[a]) + " check", d20(mod));
            }
            ImGui::PopID();
        }
        // Attacks
        int removeAttack = -1;
        for (std::size_t k = 0; k < m.attacks.size(); ++k) {
            auto& a = m.attacks[k];
            ImGui::PushID(static_cast<int>(k) + 100);
            if (s.editing) {
                bool changed = false;
                ImGui::SetNextItemWidth(em * 9);
                changed |= ImGui::InputTextWithHint("##an", "Attack", &a.name);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(em * 3.5f);
                changed |= ImGui::InputTextWithHint("##ah", "+4", &a.toHit);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(em * 9);
                changed |= ImGui::InputTextWithHint("##ad", "1d6+2 piercing", &a.damage);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(em * 5);
                changed |= ImGui::InputTextWithHint("##ar", "5 ft.", &a.range);
                ImGui::SameLine();
                if (ui::SmallIconButton(ICON_FA_XMARK, "##rma")) removeAttack = static_cast<int>(k);
                if (changed) markDirty(s);
            } else {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(a.name.c_str());
                ImGui::SameLine();
                if (!a.toHit.empty() && ImGui::SmallButton(a.toHit.c_str()))
                    rollFor(a.name + " attack", d20(std::atoi(a.toHit.c_str())));
                ui::Tooltip(("Roll " + a.name + " attack" + kAdvantageTip).c_str());
                std::string dice = a.damage.substr(0, a.damage.find(' '));
                if (!a.damage.empty()) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton((a.damage + "##dmg").c_str()) && !dice.empty())
                        rollFor(a.name + " damage", dice);
                }
                if (!a.range.empty()) {
                    ImGui::SameLine();
                    ImGui::TextColored(p.textMuted, "%s", a.range.c_str());
                }
            }
            ImGui::PopID();
        }
        if (removeAttack >= 0) {
            m.attacks.erase(m.attacks.begin() + removeAttack);
            markDirty(s);
        }
        if (s.editing) {
            bool changed = false;
            if (ImGui::SmallButton(ICON_FA_PLUS " Attack")) {
                m.attacks.push_back({"Attack", "+0", "1d4 bludgeoning", "5 ft.", ""});
                changed = true;
            }
            ImGui::SetNextItemWidth(em * 12);
            changed |= ImGui::InputText("Name", &m.name);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em * 8);
            changed |= ImGui::InputText("Kind", &m.kind);
            ImGui::SetNextItemWidth(em * 5);
            if (ImGui::InputInt("AC", &m.armorClass, 0)) {
                m.armorClass = std::clamp(m.armorClass, 0, 50);
                changed = true;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em * 5);
            if (ImGui::InputInt("Max HP", &m.maxHp, 0)) {
                m.maxHp = std::clamp(m.maxHp, 1, 9999);
                m.hp = std::min(m.hp, m.maxHp);
                changed = true;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em * 5);
            if (ImGui::InputInt("Temp HP", &m.tempHp, 0)) {
                m.tempHp = std::clamp(m.tempHp, 0, 999);
                changed = true;
            }
            ImGui::SetNextItemWidth(em * 14);
            changed |= ImGui::InputText("Speed", &m.speed);
            changed |= ImGui::InputTextMultiline("Notes", &m.notes, ImVec2(-em * 4, em * 5));
            if (changed) markDirty(s);
        } else if (!m.notes.empty() && ImGui::TreeNode("Traits and notes")) {
            ImGui::PushTextWrapPos(0);
            ImGui::TextUnformatted(m.notes.c_str());
            ImGui::PopTextWrapPos();
            ImGui::TreePop();
        }
        if (const dnd::Monster* monster = m.monster.empty() ? nullptr : FindMonster(m.monster))
            if (ImGui::TreeNode("Stat block")) {
                DrawMonsterCard(ctx, *monster, who);
                ImGui::TreePop();
            }
        ImGui::Separator();
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.companions.erase(c.companions.begin() + remove);
        markDirty(s);
    }
    DrawAddCompanion(s, c);
}

// The background's suggested characteristics (5etools tables), cached like the spell texts.
nlohmann::json suggestedDetailsFor(SheetState& s, const dnd::Character& c) {
    if (c.background.empty()) return nlohmann::json::object();
    const std::string key = "background|" + c.background + "|" + std::to_string(c.edition);
    auto cached = s.spellText.find(key);
    if (cached == s.spellText.end()) {
        const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Background, c.background, c.edition);
        cached = s.spellText.emplace(key, entry ? dnd::suggestedCharacteristicsJson(*entry) : "{}").first;
    }
    return nlohmann::json::parse(cached->second, nullptr, false);
}

// The Background tab (D&D Beyond's): the background and its feature, characteristics, personality
// (traits, ideals, bonds, flaws, with picks from the background's tables), appearance and connections.
void DrawBackground(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    static const char* const kFilters[] = {"All", "Background", "Characteristics", "Appearance"};
    ui::SegmentedControl("##bgfilter", kFilters, 4, &s.backgroundFilter);
    const int f = s.backgroundFilter;
    auto& d = c.details;
    const auto heading = [&p](const char* text) {
        ImGui::Spacing();
        ImGui::TextColored(p.accent, "%s", text);
        ImGui::Separator();
    };
    const auto area = [&s](const char* id, std::string& value, float lines) {
        if (ImGui::InputTextMultiline(id, &value, ImVec2(-1, ImGui::GetTextLineHeightWithSpacing() * lines + 8),
                                      ImGuiInputTextFlags_WordWrap))
            markDirty(s);
    };
    if (f == 0 || f == 1) {
        heading("BACKGROUND");
        ImGui::TextUnformatted(c.background.empty() ? "No background" : c.background.c_str());
        for (const auto& feature : c.features)
            if (!c.background.empty() && feature.source == c.background) {
                ImGui::TextColored(p.accent, "%s", feature.name.c_str());
                ImGui::PushTextWrapPos(0);
                ImGui::TextColored(p.textMuted, "%s", feature.text.c_str());
                ImGui::PopTextWrapPos();
            }
    }
    if (f == 0 || f == 2) {
        heading("CHARACTERISTICS");
        static const std::pair<const char*, std::string dnd::CharacterDetails::*> kGrid[] = {
            {"Alignment", nullptr},
            {"Faith", &dnd::CharacterDetails::faith},
            {"Gender", &dnd::CharacterDetails::gender},
            {"Hair", &dnd::CharacterDetails::hair},
            {"Eyes", &dnd::CharacterDetails::eyes},
            {"Skin", &dnd::CharacterDetails::skin},
            {"Size", &dnd::CharacterDetails::size},
            {"Age", &dnd::CharacterDetails::age},
            {"Height", &dnd::CharacterDetails::height},
            {"Weight", &dnd::CharacterDetails::weight}};
        if (ImGui::BeginTable("##chars", 4, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("l1", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5.5f);
            ImGui::TableSetupColumn("v1", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("l2", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5.5f);
            ImGui::TableSetupColumn("v2", ImGuiTableColumnFlags_WidthStretch);
            for (const auto& [label, member] : kGrid) {
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(p.textMuted, "%s", label);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputText((std::string("##") + label).c_str(), member ? &(d.*member) : &c.alignment))
                    markDirty(s);
            }
            ImGui::EndTable();
        }
        const nlohmann::json suggested = suggestedDetailsFor(s, c);
        static const std::pair<const char*, std::string dnd::CharacterDetails::*> kLists[] = {
            {"traits", &dnd::CharacterDetails::traits},
            {"ideals", &dnd::CharacterDetails::ideals},
            {"bonds", &dnd::CharacterDetails::bonds},
            {"flaws", &dnd::CharacterDetails::flaws}};
        static const char* const kTitles[] = {"PERSONALITY TRAITS", "IDEALS", "BONDS", "FLAWS"};
        for (int i = 0; i < 4; ++i) {
            const auto& [key, member] = kLists[i];
            ImGui::PushID(key);
            heading(kTitles[i]);
            const auto& options =
                suggested.is_object() && suggested.contains(key) ? suggested[key] : nlohmann::json::array();
            if (!options.empty()) {
                ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 4.0f);
                if (ImGui::SmallButton(ICON_FA_PLUS " Add")) ImGui::OpenPopup("##pick");
                if (ImGui::BeginPopup("##pick")) {
                    ImGui::TextColored(p.textMuted, "From the %s background", c.background.c_str());
                    for (const auto& option : options) {
                        const std::string text = option.get<std::string>();
                        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
                        if (ImGui::Selectable(text.c_str())) {
                            std::string& value = d.*member;
                            if (!value.empty() && value.back() != '\n') value += '\n';
                            value += text;
                            markDirty(s);
                        }
                        ImGui::PopTextWrapPos();
                    }
                    ImGui::EndPopup();
                }
            }
            area("##v", d.*member, 3);
            ImGui::PopID();
        }
    }
    if (f == 0 || f == 3) {
        heading("APPEARANCE");
        area("##appearance", d.appearance, 4);
    }
    if (f == 0 || f == 1) {
        heading("ORGANIZATIONS");
        area("##orgs", d.organizations, 3);
        heading("ALLIES");
        area("##allies", d.allies, 3);
        heading("ENEMIES");
        area("##enemies", d.enemies, 3);
        heading("BACKSTORY");
        area("##backstory", d.backstory, 8);
    }
}

void DrawNotes(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    ImGui::TextColored(p.textMuted,
                       "Anything else (markdown); the backstory and personality are on the Background tab.");
    if (ImGui::InputTextMultiline("##notes", &c.notes, ImVec2(-1, ImGui::GetFontSize() * 14))) markDirty(s);
    if (!c.pcNote.empty()) ImGui::TextColored(p.textMuted, "PC note: [[%s]]", c.pcNote.c_str());
    ImGui::Spacing();
    ImGui::TextColored(p.accent, ICON_FA_EYE_SLASH "  DM notes");
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "secrets, hooks and reminders: never shown on the player's page");
    if (ImGui::InputTextMultiline("##dmnotes", &c.dmNotes, ImVec2(-1, ImGui::GetFontSize() * 8))) markDirty(s);
    ImGui::Spacing();
    ImGui::TextColored(p.accent, ICON_FA_BOOK "  Journal");
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "the player's dated entries (they write them on their page)");
    if (ui::IconButton(ICON_FA_PLUS, "New entry")) {
        const std::time_t t = std::time(nullptr);
        std::tm local{};
#if defined(_WIN32)
        localtime_s(&local, &t);
#else
        localtime_r(&t, &local);
#endif
        char date[16];
        std::strftime(date, sizeof(date), "%Y-%m-%d", &local);
        c.journal.push_back({date, "New entry", ""});
        markDirty(s);
    }
    if (c.journal.empty()) ImGui::TextColored(p.textMuted, "No entries yet.");
    int remove = -1;
    for (int i = static_cast<int>(c.journal.size()) - 1; i >= 0; --i) {
        dnd::JournalEntry& e = c.journal[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        std::string header = e.title.empty() ? std::string("Untitled") : e.title;
        header += "  (";
        header += e.date;
        header += ")###j";
        if (ImGui::CollapsingHeader(header.c_str())) {
            ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - 8.0f);
            if (ImGui::InputText("##title", &e.title)) markDirty(s);
            ImGui::SameLine();
            if (ui::IconButton(ICON_FA_TRASH, "Delete this entry")) remove = i;
            if (ImGui::InputTextMultiline("##text", &e.text, ImVec2(-1, ImGui::GetFontSize() * 8))) markDirty(s);
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.journal.erase(c.journal.begin() + remove);
        markDirty(s);
    }
}

void DrawPlayerLink(SheetState& s, dnd::Character& c);

// The header bar: portrait, name and class line; rests and the sheet's tools on the right.

// Moves a vault note to the vault's .trash folder (like Obsidian's "move to Obsidian trash").
bool moveNoteToVaultTrash(const std::string& relativePath, std::string* error) {
    namespace fs = std::filesystem;
    const fs::path vault = fs::u8path(settings().vaultPath);
    const fs::path from = vault / fs::u8path(relativePath);
    const fs::path trash = vault / ".trash";
    std::error_code ec;
    fs::create_directories(trash, ec);
    fs::path to = trash / from.filename();
    for (int n = 2; fs::exists(to, ec) && n < 1000; ++n)
        to = trash / fs::u8path(from.stem().u8string() + " " + std::to_string(n) + from.extension().u8string());
    fs::rename(from, to, ec);
    if (ec) {
        fs::copy_file(from, to, ec);
        if (!ec) fs::remove(from, ec);
    }
    if (ec && error) *error = ec.message();
    return !ec;
}

// Removing a character: the file, and (if asked) its PC note to the vault's .trash.
void DrawRemoveCharacter(SheetState& s, const dnd::Character& c) {
    if (!ImGui::BeginPopupModal("Remove character###remove_character", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    const Palette& p = palette();
    CampaignStore& store = campaigns();
    const dnd::VaultNoteRef* note = nullptr;
    for (const auto& ref : store.pcNotes)
        if (!c.pcNote.empty() && ref.title == c.pcNote) note = &ref;
    ImGui::Text("Remove %s?", c.name.c_str());
    ImGui::TextColored(p.textMuted, "Deletes the character file.");
    if (note)
        ImGui::Checkbox(("Also move the PC note (" + note->relativePath + ") to the vault's .trash").c_str(),
                        &s.removePcNote);
    else
        s.removePcNote = false;
    ImGui::Spacing();
    if (ui::DangerButton("Remove")) {
        std::string error;
        if (s.removePcNote && note && !moveNoteToVaultTrash(note->relativePath, &error))
            Toast("Couldn't move the PC note: " + error, ToastKind::Error);
        else if (s.removePcNote && note)
            Toast("Moved " + note->relativePath + " to the vault's .trash", ToastKind::Info);
        dnd::PartyMember m;
        m.file = c.file;
        store.campaign->removeMember(m);
        store.reload();
        vaultStore().refreshSoon();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void DrawSheetHeader(SheetState& s, dnd::Character& c, std::size_t index) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    ui::BeginHeaderBar("sheet_header", em * 5.0f);
    // Portrait (initials without one).
    const float d = em * 3.2f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 centre(at.x + d / 2, at.y + d / 2);
    draw->AddCircleFilled(centre, d / 2, ImGui::GetColorU32(p.surfaceRaised));
    const std::string portrait = dnd::portraitPath(c);
    const Texture image = portrait.empty() ? Texture{} : LoadTexture(portrait);
    if (image.valid() && image.width > 0 && image.height > 0) {
        // Fill the circle: crop the longer side.
        const float aspect = static_cast<float>(image.width) / static_cast<float>(image.height);
        const ImVec2 uv0(aspect > 1 ? (1 - 1 / aspect) / 2 : 0, aspect < 1 ? (1 - aspect) / 2 : 0);
        const ImVec2 uv1(1 - uv0.x, 1 - uv0.y);
        draw->AddImageRounded(image.id, at, ImVec2(at.x + d, at.y + d), uv0, uv1, IM_COL32_WHITE, d / 2);
    }
    draw->AddCircle(centre, d / 2, ImGui::GetColorU32(p.accent), 0, 1.5f);
    std::string initials;
    for (std::size_t i = 0; i < c.name.size() && initials.size() < 2; ++i)
        if ((i == 0 || c.name[i - 1] == ' ') && std::isalpha(static_cast<unsigned char>(c.name[i])))
            initials += static_cast<char>(std::toupper(static_cast<unsigned char>(c.name[i])));
    if (!image.valid()) {
        ScopedFont heading(fonts().heading, 1.3f);
        const ImVec2 size = ImGui::CalcTextSize(initials.c_str());
        draw->AddText(ImVec2(centre.x - size.x / 2, centre.y - size.y / 2), ImGui::GetColorU32(p.accent),
                      initials.c_str());
    }
    ImGui::Dummy(ImVec2(d, d));
    ImGui::SameLine(0, em * 0.9f);
    ImGui::BeginGroup();
    {
        ScopedFont heading(fonts().heading, 1.6f);
        ImGui::TextUnformatted(c.name.c_str());
    }
    ImGui::Dummy(ImVec2(0, em * 0.35f)); // room between the name row (with the buttons) and the class line
    // classLine already has the level for one class: "Warlock (The Fathomless) 4".
    std::string line =
        c.classes.size() > 1 ? "Level " + std::to_string(c.level()) + " " + c.classLine() : c.classLine();
    if (!c.species.empty()) line += " \xc2\xb7 " + c.species;
    if (!c.background.empty()) line += " \xc2\xb7 " + c.background;
    if (!c.player.empty()) line += " \xc2\xb7 played by " + c.player;
    ImGui::TextColored(p.textMuted, "%s", line.c_str());
    if (s.dirty) ImGui::TextColored(p.textMuted, "Saving...");
    ImGui::EndGroup();

    // Right side: rests, then the tools.
    const ImGuiStyle& st = ImGui::GetStyle();
    const char* shortLabel = ICON_FA_MUG_HOT "  Short rest";
    const char* longLabel = ICON_FA_BED "  Long rest";
    const float icon = ImGui::GetFrameHeight();
    // Feed, edit, snapshots, PDF, settings and the player link (plus player changes): keep in step with the
    // buttons below, or the last ones end up past the window's edge.
    const int icons = 6 + (c.playerChanges.empty() ? 0 : 1);
    const float width = ImGui::CalcTextSize(shortLabel).x + ImGui::CalcTextSize(longLabel).x + st.FramePadding.x * 4 +
                        icons * (icon + st.ItemSpacing.x) + st.ItemSpacing.x * 3;
    // On the name's row, so a long class line below never runs under them.
    ImGui::SetCursorPos(
        ImVec2(std::max(d + em * 8, ImGui::GetWindowWidth() - width - st.WindowPadding.x), st.WindowPadding.y));
    if (ImGui::Button(shortLabel)) ImGui::OpenPopup("short_rest");
    ui::Tooltip("Short rest: spend hit dice, then pact slots and short-rest features come back");
    if (ImGui::BeginPopup("short_rest")) {
        ImGui::TextColored(p.textMuted, "Click the hit dice to spend (each heals the die + CON), then take the rest.");
        for (std::size_t i = 0; i < c.classes.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            DrawHitDiceBoxes(c, i);
            ImGui::PopID();
        }
        DrawSlotRecovery(s, c);
        ImGui::Spacing();
        if (ui::PrimaryButton("Take short rest")) {
            SpendChosenHitDice(c);
            dnd::shortRest(c);
            markDirty(s);
            s.partyEvents.push_back(c.name + " took a short rest");
            Toast(c.name + " took a short rest", ToastKind::Success);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset")) ResetChosenHitDice(c);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(longLabel)) ImGui::OpenPopup("long_rest");
    ui::Tooltip("Long rest: HP, slots, features and hit dice");
    if (ImGui::BeginPopup("long_rest")) {
        ImGui::TextColored(p.textMuted, "Hit dice back on this long rest:");
        const auto take = [&](bool all) {
            dnd::longRest(c, all);
            markDirty(s);
            s.partyEvents.push_back(c.name + " took a long rest");
            Toast(c.name + " took a long rest", ToastKind::Success);
            ImGui::CloseCurrentPopup();
        };
        // The character's own rules first.
        const bool newer = c.edition == 2024;
        if (ui::PrimaryButton(newer ? "All of them (2024)" : "Half of them (2014)")) take(newer);
        ImGui::SameLine();
        if (ImGui::Button(newer ? "Half of them (2014)" : "All of them (2024)")) take(!newer);
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, st.ItemSpacing.x * 3);
    if (ui::IconButton(ICON_FA_DICE, s.feedOpen ? "Hide the roll feed" : "Show the roll feed", s.feedOpen))
        s.feedOpen = !s.feedOpen;
    ImGui::SameLine();
    if (ui::IconButton(s.editing ? ICON_FA_CHECK : ICON_FA_PEN, s.editing ? "Done editing" : "Edit the sheet",
                       s.editing))
        s.editing = !s.editing;
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_CAMERA, "Snapshots: save the character as it is now, compare or restore later",
                       !c.snapshots.empty())) {
        c.snapshots = dnd::listSnapshots(c);
        ImGui::OpenPopup("snapshots");
    }
    if (ImGui::BeginPopup("snapshots")) {
        DrawSnapshots(s, c, index);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(s.pdfPicker != nullptr || !pfd::settings::available());
    if (ui::IconButton(ICON_FA_FILE_PDF, "Export PDF: the sheet as a printable PDF (the DM's notes stay out)")) {
        s.pdfCharacter = c.name;
        s.pdfPicker = std::make_unique<pfd::save_file>("Export " + c.name + " as a PDF", c.name + ".pdf",
                                                       std::vector<std::string>{"PDF", "*.pdf"});
    }
    ImGui::EndDisabled();
    if (s.pdfPicker && s.pdfPicker->ready(0)) {
        std::string target = s.pdfPicker->result();
        s.pdfPicker.reset();
        if (!target.empty() && c.name == s.pdfCharacter) {
            if (std::filesystem::u8path(target).extension().empty()) target += ".pdf";
            std::string error;
            if (dnd::writeFileAtomic(target, dnd::characterSheetPdf(c), &error)) {
                Toast("Saved " + c.name + "'s sheet as " + target, ToastKind::Success);
                OpenExternal(target);
            } else {
                Toast("Couldn't save the PDF: " + error, ToastKind::Error);
            }
        }
    }
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_SLIDERS, "Character settings: optional rules for this character",
                       !(c.settings == dnd::CharacterSettings{})))
        ImGui::OpenPopup("character_settings");
    if (ImGui::BeginPopup("character_settings")) {
        if (DrawCharacterSettings(c.settings)) markDirty(s);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_LINK, "Player link: the player's own page for this character", !c.playerToken.empty()))
        ImGui::OpenPopup("player_link");
    if (ImGui::BeginPopup("player_link")) {
        DrawPlayerLink(s, c);
        ImGui::EndPopup();
    }
    if (!c.playerChanges.empty()) {
        ImGui::SameLine();
        const std::string tip = "Player changes (" + std::to_string(c.playerChanges.size()) +
                                "): what the player changed on their page, with Undo";
        if (ui::IconButton(ICON_FA_CLOCK_ROTATE_LEFT, tip.c_str(), true)) ImGui::OpenPopup("player_changes");
    }
    if (ImGui::BeginPopup("player_changes")) {
        ImGui::TextColored(p.textMuted, "Changes the player made, newest first. Undo puts those fields back.");
        ImGui::Separator();
        std::optional<std::size_t> undo;
        const float width = ImGui::GetFontSize() * 30;
        for (std::size_t i = c.playerChanges.size(); i-- > 0;) {
            const auto& change = c.playerChanges[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TextColored(p.textMuted, "%s", change.time.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_FA_ROTATE_LEFT " Undo")) undo = i;
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
            ImGui::TextUnformatted(change.summary.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Separator();
            ImGui::PopID();
        }
        if (undo) {
            const std::string summary = c.playerChanges[*undo].summary;
            if (dnd::undoPlayerChange(c, *undo)) {
                saveNow(s, c, index);
                Toast("Undid: " + summary, ToastKind::Success);
            }
            if (c.playerChanges.empty()) ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_TRASH, "Remove this character")) {
        s.removePcNote = false;
        ImGui::OpenPopup("Remove character###remove_character");
    }
    DrawRemoveCharacter(s, c);
    ui::EndHeaderBar();
}

bool& newRequested() {
    static bool requested = false;
    return requested;
}

std::string& characterToOpen() {
    static std::string name;
    return name;
}

} // namespace

void OpenCharacterSheet(const std::string& name) { characterToOpen() = name; }

std::string& pcNotePromptFor() {
    static std::string name;
    return name;
}
void AskForPcNote(const std::string& name) { pcNotePromptFor() = name; }

std::string CharacterPortraitPath(const std::string& name) {
    for (const auto& c : state().characters)
        if (c.name == name) return dnd::portraitPath(c);
    return "";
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
        if (ImGui::Button(ICON_FA_USER_PLUS "  New character")) ctx.navigate("characters");
        return;
    }
    const float em = ImGui::GetFontSize();
    for (std::size_t i = 0; i < s.characters.size(); ++i) {
        const auto& c = s.characters[i];
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Selectable(("##who" + c.name).c_str(), false, ImGuiSelectableFlags_AllowOverlap,
                              ImVec2(em * 8, 0))) {
            OpenCharacterSheet(c.name);
            ctx.navigate("characters");
        }
        ui::Tooltip(("Open " + c.name + "'s sheet").c_str());
        ImGui::SameLine(ImGui::GetCursorStartPos().x);
        ImGui::TextUnformatted(c.name.c_str());
        ImGui::SameLine(em * 8.5f);
        ImGui::TextColored(p.textMuted, "AC %d", dnd::effectiveArmorClass(c));
        ImGui::SameLine(em * 12);
        ui::HpBar("hp", c.hp, c.currentMaxHp(), em * 8, false, c.tempHp);
        std::string extra;
        for (const auto& cond : c.conditions) extra += (extra.empty() ? "" : ", ") + cond;
        if (c.exhaustion > 0)
            extra += (extra.empty() ? "" : ", ") + std::string("exhaustion ") + std::to_string(c.exhaustion);
        if (!c.concentration.empty())
            extra += (extra.empty() ? "" : ", ") + std::string("concentrating on ") + c.concentration;
        if (!extra.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(p.warning, "%s", extra.c_str());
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
    ImGui::TextColored(p.textMuted, "Its summary (class, level, AC, HP, scores) stays in sync with the sheet.");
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
                if (ImGui::Selectable(store.pcNotes[i].title.c_str(), static_cast<int>(i) == s.pcPromptLink))
                    s.pcPromptLink = static_cast<int>(i);
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(s.pcPromptLink < 0);
        if (ImGui::Button(ICON_FA_LINK "  Link")) link(store.pcNotes[static_cast<std::size_t>(s.pcPromptLink)].title);
        ImGui::EndDisabled();
    }
    if (ImGui::Button("Skip")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
void StartNewCharacter() { newRequested() = true; }
std::string TakeCharacterToOpen() { return std::exchange(characterToOpen(), std::string()); }

namespace {

// One card per character: HP, AC, conditions, passive scores, inspiration and languages.
// Clicking "Sheet" opens the character; `inWindow` is the pop-out window (no pop-out button).
// How the campaign levels up (milestone or XP, kept in Campaign.md) and, with XP, awarding it.
void DrawLevelingControls(SheetState& s) {
    if (!campaigns().active()) return;
    ImGui::SameLine(0, ImGui::GetFontSize() * 1.5f);
    const char* modes[] = {"Milestone", "XP"};
    int mode = s.xpLeveling ? 1 : 0;
    if (ui::SegmentedControl("leveling", modes, 2, &mode)) {
        std::string error;
        if (campaigns().campaign->setProperty("leveling", mode == 1 ? "xp" : "milestone", &error))
            s.xpLeveling = mode == 1;
        else
            Toast("Couldn't save the leveling choice: " + error, ToastKind::Error);
    }
    ui::Tooltip("How this campaign levels up: at milestones the DM picks, or by experience points");
    ImGui::SameLine(0, ImGui::GetFontSize());
    const char* crits[] = {"Max + roll", "Double dice"};
    int crit = s.critDouble ? 1 : 0;
    if (ui::SegmentedControl("crits", crits, 2, &crit)) {
        std::string error;
        if (campaigns().campaign->setProperty("crit", crit == 1 ? "double" : "max", &error))
            s.critDouble = crit == 1;
        else
            Toast("Couldn't save the critical hit rule: " + error, ToastKind::Error);
    }
    ui::Tooltip("Critical hits in this campaign: max + roll (the dice count as their maximum, plus one more set "
                "rolled) or double dice (the rules as written)");
    if (!s.xpLeveling || s.characters.empty()) return;
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_STAR "  Award XP")) {
        s.xpAward = 0;
        ImGui::OpenPopup("award_xp");
    }
    if (ImGui::BeginPopup("award_xp")) {
        ImGui::TextColored(palette().textMuted, "Experience for the whole party (%zu characters)", s.characters.size());
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputInt("##award", &s.xpAward, 50, 500);
        s.xpAward = std::clamp(s.xpAward, 0, 1000000);
        const int party = static_cast<int>(s.characters.size());
        const auto award = [&](int each) {
            std::vector<std::string> ready;
            for (std::size_t i = 0; i < s.characters.size(); ++i) {
                auto& c = s.characters[i];
                const int before = dnd::levelForXp(c.experience);
                c.experience = std::min(c.experience + each, 10000000);
                if (dnd::levelForXp(c.experience) > before && dnd::levelForXp(c.experience) > c.level())
                    ready.push_back(c.name);
                saveNow(s, c, i, false);
            }
            Toast("Each character gets " + std::to_string(each) + " XP", ToastKind::Success);
            for (const auto& name : ready) Toast(name + " can level up", ToastKind::Info);
            ImGui::CloseCurrentPopup();
        };
        ImGui::BeginDisabled(s.xpAward <= 0);
        if (ui::PrimaryButton(("Split: " + std::to_string(s.xpAward / party) + " each").c_str()))
            award(s.xpAward / party);
        ui::Tooltip("Divide it evenly (an encounter's XP)");
        ImGui::SameLine();
        if (ImGui::Button(("Each gets " + std::to_string(s.xpAward)).c_str())) award(s.xpAward);
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
}

// Arcane Recovery / Natural Recovery in the short rest popup: pick spent slots up to the budget.
void DrawSlotRecovery(SheetState& s, dnd::Character& c) {
    const dnd::SlotRecovery rule = dnd::slotRecovery(c);
    if (!rule.available()) return;
    const Palette& p = palette();
    ImGui::Spacing();
    ImGui::TextUnformatted(rule.feature.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "up to %d slot levels, none above %d (once per long rest)", rule.budget,
                       rule.maxLevel);
    int spent = 0;
    for (const int l : s.recoverPick) spent += l;
    bool any = false;
    for (int l = 1; l <= rule.maxLevel; ++l) {
        const int used = c.slotsUsed[static_cast<std::size_t>(l - 1)];
        if (used <= 0) continue;
        const int picked = static_cast<int>(std::count(s.recoverPick.begin(), s.recoverPick.end(), l));
        if (any) ImGui::SameLine();
        any = true;
        ImGui::BeginDisabled(picked >= used || spent + l > rule.budget);
        if (ImGui::SmallButton(("Level " + std::to_string(l) + (picked ? " x" + std::to_string(picked) : "") + "##rec" +
                                std::to_string(l))
                                   .c_str()))
            s.recoverPick.push_back(l);
        ImGui::EndDisabled();
    }
    if (!any) {
        ImGui::TextColored(p.textMuted, "No spent slots to recover.");
        return;
    }
    if (s.recoverPick.empty()) return;
    ImGui::SameLine(0, ImGui::GetFontSize());
    if (ImGui::SmallButton(
            ("Recover (" + std::to_string(spent) + " of " + std::to_string(rule.budget) + ")").c_str())) {
        if (dnd::recoverSlots(c, s.recoverPick)) {
            markDirty(s);
            s.partyEvents.push_back(c.name + " used " + rule.feature);
            Toast(c.name + " recovered " + std::to_string(s.recoverPick.size()) + " spell slots", ToastKind::Success);
        }
        s.recoverPick.clear();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear##rec")) s.recoverPick.clear();
}

// Short rest: roll one hit die of a class (+ CON) and heal that much.
void SpendHitDie(dnd::Character& c, dnd::CharacterClass& k) {
    const int con = c.modifier(dnd::Con);
    const std::string formula = "1d" + std::to_string(k.hitDie) + (con ? signedText(con) : "");
    const std::string result = RollInApp(formula, kPage, c.name + ": Hit die");
    const auto eq = result.rfind("= ");
    const int healed = eq == std::string::npos ? 0 : std::max(0, std::atoi(result.c_str() + eq + 2));
    ++k.hitDiceUsed;
    c.hp = std::min(c.currentMaxHp(), c.hp + healed);
}

// Hit dice chosen in the short rest windows, by "<character>|<class index>" (D&D Beyond style:
// click the boxes for how many to spend, then take the rest).
std::map<std::string, int>& chosenHitDice() {
    static std::map<std::string, int> chosen;
    return chosen;
}

// "Druid (Hit Die: 1d8+4 · Total: 5)" and a box per hit die: spent ones filled, click the others to
// choose how many to spend (click the last chosen box again to take one back).
void DrawHitDiceBoxes(const dnd::Character& c, std::size_t index) {
    const Palette& p = palette();
    const auto& k = c.classes[index];
    const int con = c.modifier(dnd::Con), left = k.level - k.hitDiceUsed;
    int& chosen = chosenHitDice()[c.name + "|" + std::to_string(index)];
    chosen = std::clamp(chosen, 0, std::max(0, left));
    ImGui::TextUnformatted(k.name.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "(Hit Die: 1d%d%s \xc2\xb7 Total: %d)", k.hitDie,
                       con ? signedText(con).c_str() : "", k.level);
    const float box = ImGui::GetFrameHeight() * 0.8f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    for (int i = 0; i < k.level; ++i) {
        ImGui::PushID(i);
        if (i > 0) ImGui::SameLine(0, 4);
        const bool spent = i >= left; // spent dice are shown last
        const bool picked = !spent && i < chosen;
        ImGui::BeginDisabled(spent);
        if (ImGui::InvisibleButton("##die", ImVec2(box, box))) chosen = chosen == i + 1 ? i : i + 1;
        ImGui::EndDisabled();
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const ImU32 line = ImGui::GetColorU32(ImGui::IsItemHovered() ? p.accent : p.textMuted);
        if (picked)
            draw->AddRectFilled(a, b, ImGui::GetColorU32(p.accent), 3.0f);
        else if (spent)
            draw->AddRectFilled(a, b, ImGui::GetColorU32(ImVec4(p.textMuted.x, p.textMuted.y, p.textMuted.z, 0.35f)),
                                3.0f);
        draw->AddRect(a, b, line, 3.0f, 0, 1.5f);
        if (ImGui::IsItemHovered())
            ui::ShowTooltip(spent ? "Already spent" : picked ? "Click to spend fewer" : "Click to spend this many");
        ImGui::PopID();
    }
}

// Rolls the chosen hit dice (each heals the die + CON) and clears the choice.
void SpendChosenHitDice(dnd::Character& c) {
    for (std::size_t i = 0; i < c.classes.size(); ++i) {
        int& chosen = chosenHitDice()[c.name + "|" + std::to_string(i)];
        for (int n = 0; n < chosen && c.classes[i].hitDiceUsed < c.classes[i].level; ++n) SpendHitDie(c, c.classes[i]);
        chosen = 0;
    }
}

void ResetChosenHitDice(const dnd::Character& c) {
    for (std::size_t i = 0; i < c.classes.size(); ++i) chosenHitDice().erase(c.name + "|" + std::to_string(i));
}

void saveAll(SheetState& s) {
    for (std::size_t i = 0; i < s.characters.size(); ++i) saveNow(s, s.characters[i], i, false);
}

// Short rest / Long rest for the whole party, from the Party overview.
void DrawPartyRests(SheetState& s) {
    const Palette& p = palette();
    if (ImGui::Button(ICON_FA_MUG_HOT "  Party short rest")) ImGui::OpenPopup("party_short_rest");
    ui::Tooltip("Everyone takes a short rest: spend hit dice for each, then pact slots and short-rest features "
                "come back");
    if (ImGui::BeginPopup("party_short_rest")) {
        ImGui::TextColored(p.textMuted,
                           "Click the hit dice each character spends (die + CON each), then take the rest.");
        for (std::size_t ci = 0; ci < s.characters.size(); ++ci) {
            auto& c = s.characters[ci];
            ImGui::PushID(static_cast<int>(ci));
            ImGui::Spacing();
            ImGui::Text("%s", c.name.c_str());
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "HP %d / %d", c.hp, c.currentMaxHp());
            for (std::size_t i = 0; i < c.classes.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::Indent();
                DrawHitDiceBoxes(c, i);
                ImGui::Unindent();
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::Spacing();
        if (ui::PrimaryButton("Take short rest for everyone")) {
            for (auto& c : s.characters) {
                SpendChosenHitDice(c);
                dnd::shortRest(c);
                s.partyEvents.push_back(c.name + " took a short rest");
            }
            saveAll(s);
            Toast("The party took a short rest", ToastKind::Success);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_BED "  Party long rest")) ImGui::OpenPopup("party_long_rest");
    ui::Tooltip("Everyone takes a long rest: HP, slots, features and hit dice");
    if (ImGui::BeginPopup("party_long_rest")) {
        ImGui::TextColored(p.textMuted, "Hit dice back on this long rest, for everyone:");
        const auto take = [&](bool all) {
            for (auto& c : s.characters) {
                dnd::longRest(c, all);
                s.partyEvents.push_back(c.name + " took a long rest");
            }
            saveAll(s);
            Toast("The party took a long rest", ToastKind::Success);
            ImGui::CloseCurrentPopup();
        };
        const bool newer = std::any_of(s.characters.begin(), s.characters.end(),
                                       [](const dnd::Character& c) { return c.edition == 2024; });
        if (ui::PrimaryButton(newer ? "All of them (2024)" : "Half of them (2014)")) take(newer);
        ImGui::SameLine();
        if (ImGui::Button(newer ? "Half of them (2014)" : "All of them (2024)")) take(!newer);
        ImGui::EndPopup();
    }
}

void DrawPartyCards(SheetState& s, ToolContext& ctx, bool inWindow) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    if (ImGui::Button(ICON_FA_KHANDA "  Add party to encounter")) AddPartyToEncounter();
    ui::Tooltip("Adds the characters that aren't in the encounter yet. Their HP and conditions stay in step with "
                "the tracker.");
    if (!inWindow) {
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_UP_RIGHT_FROM_SQUARE "  Pop out")) s.partyWindow = true;
        ui::Tooltip("Open the party overview in its own window");
    }
    if (!s.characters.empty()) {
        ImGui::SameLine();
        DrawPartyRests(s);
    }
    DrawLevelingControls(s);
    if (s.characters.empty()) {
        ImGui::TextColored(p.textMuted, "No characters yet.");
        return;
    }
    const float cardWidth = em * 17;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int columns =
        std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + spacing) / (cardWidth + spacing)));
    int column = 0;
    for (std::size_t index = 0; index < s.characters.size(); ++index) {
        dnd::Character& c = s.characters[index];
        if (column > 0) ImGui::SameLine();
        ImGui::PushID(c.name.c_str());
        ui::BeginPanel("card", ImVec2(cardWidth, 0), ImGuiChildFlags_AutoResizeY);
        {
            ScopedFont heading(fonts().heading, 1.25f);
            ImGui::TextUnformatted(c.name.c_str());
        }
        if (c.inspiration) {
            ImGui::SameLine();
            ImGui::TextColored(p.accent, ICON_FA_STAR);
            ui::Tooltip("Inspiration");
        }
        ImGui::SameLine(cardWidth - em * 3.6f);
        if (ImGui::SmallButton("Sheet")) {
            s.selected = c.name;
            s.partyView = false;
            s.editing = false;
            if (inWindow) ctx.navigate(kPage);
        }
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cardWidth - em * 1.2f);
        ImGui::TextColored(p.textMuted, "%s%s", c.classLine().c_str(),
                           c.player.empty() ? "" : (" \xc2\xb7 " + c.player).c_str());
        ImGui::PopTextWrapPos();
        // HP
        ui::HpBar("hp", c.hp, c.currentMaxHp(), cardWidth - em * 1.4f, false, c.tempHp);
        if (c.hp <= 0)
            ImGui::TextColored(p.danger, "Death saves: %d success%s, %d failure%s", c.deathSaveSuccesses,
                               c.deathSaveSuccesses == 1 ? "" : "es", c.deathSaveFailures,
                               c.deathSaveFailures == 1 ? "" : "s");
        ImGui::Text(ICON_FA_SHIELD_HALVED " %d   Init %s   Speed %d ft.", dnd::effectiveArmorClass(c),
                    signedText(c.initiative()).c_str(), dnd::currentSpeed(c));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cardWidth - em * 1.2f);
        ImGui::TextWrapped("Passive Perception %d \xc2\xb7 Investigation %d \xc2\xb7 Insight %d", c.passivePerception(),
                           10 + c.skillBonus("Investigation"), 10 + c.skillBonus("Insight"));
        ImGui::PopTextWrapPos();
        if (!c.spellcastingAbility.empty())
            ImGui::TextColored(p.info, ICON_FA_WAND_SPARKLES "  Spell save DC %d \xc2\xb7 Spell attack %s",
                               8 + c.spellAttackBonus(), signedText(c.spellAttackBonus()).c_str());
        // Limited-use features: click a pip to spend it (or get it back).
        for (std::size_t r = 0; r < c.resources.size(); ++r) {
            auto& res = c.resources[r];
            if (res.max <= 0 || res.max > 12) continue;
            ImGui::PushID(static_cast<int>(r));
            ImGui::TextColored(p.textMuted, "%s", res.name.c_str());
            const int before = res.used;
            DrawResourcePips(s, res.max, res.used, "res");
            if (res.used != before) saveNow(s, c, index, false);
            ImGui::PopID();
        }
        if (!c.concentration.empty())
            ImGui::TextColored(p.info, ICON_FA_BRAIN "  Concentrating: %s", c.concentration.c_str());
        if (!c.conditions.empty()) {
            for (std::size_t i = 0; i < c.conditions.size(); ++i) {
                if (i > 0) ImGui::SameLine();
                ui::Chip(c.conditions[i].c_str(), p.warning);
                conditionTooltip(s, c.conditions[i], c.edition);
            }
        }
        if (!c.languages.empty()) {
            std::string languages;
            for (const auto& l : c.languages) languages += (languages.empty() ? "" : ", ") + l;
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cardWidth - em * 1.2f);
            ImGui::TextColored(p.textMuted, ICON_FA_LANGUAGE " %s", languages.c_str());
            ImGui::PopTextWrapPos();
        }
        ui::EndPanel();
        ImGui::PopID();
        column = (column + 1) % columns;
    }
}

// Reset (a new secret, the old link stops working) or remove a player link.
void DrawLinkButtons(SheetState& s, dnd::Character& c) {
    if (ImGui::Button(ICON_FA_ROTATE "  Reset the link")) {
        const std::string name = c.name;
        ui::RequestConfirm("Reset " + name + "'s link?", "The old link stops working; share the new one.", "Reset",
                           [name] {
                               SheetState& st = state();
                               for (auto& other : st.characters)
                                   if (other.name == name) {
                                       other.playerToken = dnd::newPlayerToken();
                                       markDirty(st);
                                   }
                           });
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove the link")) {
        c.playerToken.clear();
        markDirty(s);
    }
}

// The "Player link" popup: create, share (cloud, LAN and internet, QR code) or reset the player's page.
void DrawPlayerLink(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const float wrap = ImGui::GetFontSize() * 24;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
    ui::SectionLabel("Player link");
    if (c.playerToken.empty()) {
        ImGui::TextWrapped("Give %s their own page: the sheet on their phone or laptop, where they can roll and "
                           "change HP, slots, inventory, money and notes. The rolls land in your history.",
                           (c.player.empty() ? c.name : c.player).c_str());
        if (ui::PrimaryButton(ICON_FA_LINK "  Create the link")) {
            c.playerToken = dnd::newPlayerToken();
            markDirty(s);
        }
        ImGui::PopTextWrapPos();
        return;
    }
    const std::string cloudBase = CloudPlayerBaseUrl();
    if (!cloudBase.empty()) {
        const std::string url = cloudBase + "c/" + c.playerToken + "/";
        ImGui::TextColored(p.success, ICON_FA_CLOUD "  Works anywhere, any time");
        ui::UrlLink(url);
        ImGui::SameLine();
        ui::CopyButton("copy_player_cloud", url, "Copy the link");
        DrawQrCode(url, ImGui::GetFontSize() * 9);
        ImGui::TextColored(p.textMuted, "This link stays the same. Changes made while the app is closed come in "
                                        "when you open the campaign.");
        ImGui::Spacing();
        DrawLinkButtons(s, c);
        ImGui::PopTextWrapPos();
        return;
    }
    const std::string base = PlayerSharingBaseUrl();
    if (base.empty()) {
        ImGui::TextWrapped("The page works while the app shares on the network (the same sharing as the Player "
                           "View). For a link that works any time, set up \"Player pages anywhere\" in Settings.");
        if (ui::PrimaryButton(ICON_FA_WIFI "  Start sharing")) StartPlayerViewSharing();
    } else {
        const std::string url = base + "c/" + c.playerToken + "/";
        ui::UrlLink(url);
        ImGui::SameLine();
        ui::CopyButton("copy_player_link", url, "Copy the link (same network)");
        DrawQrCode(url, ImGui::GetFontSize() * 9);
        const std::string internet = InternetSharingBaseUrl();
        if (!internet.empty()) {
            const std::string internetLink = internet + "c/" + c.playerToken + "/";
            ui::UrlLink(internetLink);
            ImGui::SameLine();
            ui::CopyButton("copy_player_internet", internetLink, "Copy the internet link");
            ImGui::TextColored(p.textMuted, "The internet link changes each session.");
        } else {
            ImGui::TextColored(p.textMuted, "For players at home: turn on \"Also share over the internet\" in the "
                                            "Player View controls (the TV icon).");
        }
    }
    ImGui::Spacing();
    DrawLinkButtons(s, c);
    ImGui::PopTextWrapPos();
}

} // namespace

namespace {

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

} // namespace

namespace {

// The party's roll feed from the roll history: the characters' rolls and casts, TaleSpire rolls,
// and the DM's own dice rolls when the setting allows. Hidden (GM) rolls never.
std::vector<dnd::FeedRoll> rollFeed() {
    std::vector<dnd::FeedRoll> feed;
    for (const auto& e : History()) {
        if (feed.size() >= 25) break;
        if (e.hidden || (e.tool != "Dice" && e.tool != "Spell" && e.tool != "TaleSpire")) continue;
        const bool party = e.pageId == kPage || e.tool == "TaleSpire";
        if (!party && !settings().shareDmRolls) continue;
        feed.push_back({e.time, party ? "" : "DM", e.text});
    }
    return feed;
}

} // namespace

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

void CharactersTick() {
    SheetState& s = state();
    CampaignStore& store = campaigns();
    const bool lanSharing = !PlayerSharingBaseUrl().empty();
    const bool sharing = lanSharing || CloudSyncActive();
    if (!store.active()) {
        if (lanSharing) {
            TakePlayerActions();
            SetPlayerParty({});
        }
        return;
    }
    if (s.generation != store.generation && !s.dirty && s.pendingSave.empty()) reload(s);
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
        const auto it = std::find_if(s.characters.begin(), s.characters.end(),
                                     [&t = token](const auto& c) { return !t.empty() && c.playerToken == t; });
        if (it == s.characters.end()) continue;
        dnd::Character& c = *it;
        const auto index = static_cast<std::size_t>(it - s.characters.begin());
        dnd::PlayerActionResult result = dnd::applyPlayerAction(c, action.body);
        if (!result.valid) continue;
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
        if (!result.questTitle.empty() && !AddPlayerQuestNote(result.questTitle, c.name, result.questNote))
            result.summary.clear();
        if (!result.snapshotLabel.empty()) {
            std::string error;
            if (dnd::saveSnapshot(c, result.snapshotLabel, "", &error))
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
    std::vector<dnd::PartySheet> party;
    for (const auto& c : s.characters) {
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
        dnd::PartySheet sheet{
            c.playerToken, "",
            dnd::playerSheetJson(c, spellText, {}, false, s.xpLeveling, conditionText, s.encumbrance, s.critDouble)};
        if (!c.playerToken.empty())
            sheet.ownerJson =
                dnd::playerSheetJson(c, spellText, s.playerRolls[c.playerToken], true, s.xpLeveling, conditionText,
                                     s.encumbrance, s.critDouble, itemData, wildShapesFor(s, c));
        if (!sheet.ownerJson.empty()) {
            sheet.ownerJson = dnd::withJsonField(sheet.ownerJson, "handouts", HandoutsPageJson(c.name));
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
    // What Level up on the player pages needs (rebuilt when the party's classes change).
    if (const dnd::ReferenceData* data = LoadedReference()) {
        const std::string signature = dnd::levelUpSignature(s.characters) + "@" + std::to_string(data->entries.size()) +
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
            auto json = std::make_shared<const std::string>(dnd::levelUpDataJson(*data, s.characters, worldSources));
            SetLevelUpData(json);
            CloudPublishLevelUp(json);
        }
    }
    // The portraits (sent again when one changes).
    std::string portraits;
    for (const auto& c : s.characters) {
        const std::string path = dnd::portraitPath(c);
        std::error_code ec;
        const auto time = path.empty() ? std::filesystem::file_time_type{}
                                       : std::filesystem::last_write_time(std::filesystem::u8path(path), ec);
        portraits +=
            c.name + "|" + path + "|" + std::to_string(static_cast<long long>(time.time_since_epoch().count())) + ";";
    }
    if (portraits != s.portraitSignature) {
        s.portraitSignature = portraits;
        auto json = std::make_shared<const std::string>(dnd::portraitsJson(s.characters));
        SetPortraitData(json);
        CloudPublishPortraits(json);
    }
    const std::string feed = dnd::rollFeedJson(rollFeed());
    CloudPublishParty(party, feed);
    SetPlayerParty(std::move(party));
    SetRollFeed(feed);
}

// The details sidebar, in place of the rolls column: what a clicked name means (a spell, feature, item,
// attack, condition or one of the sheet's rules), with this character's numbers.
void DrawDetails(SheetState& s, dnd::Character& c, ToolContext& ctx, float width) {
    const Palette& p = palette();
    ui::BeginPanel("details", ImVec2(width, 0));
    std::string title = s.detailName;
    for (const char* prefix : {"Ability:", "Save:", "Skill:"})
        if (title.rfind(prefix, 0) == 0) title = title.substr(std::strlen(prefix));
    ui::SectionLabel((ICON_FA_CIRCLE_INFO "  " + title).c_str());
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
    if (ui::IconButton(ICON_FA_XMARK, "Close (back to the rolls)")) s.detailKind.clear();
    ImGui::BeginChild("details_body", ImVec2(0, 0));
    ImGui::PushTextWrapPos(0);
    const auto refBody = [&](const dnd::RefEntry* entry) {
        if (!entry) return false;
        if (!entry->subtitle.empty()) ImGui::TextColored(p.textMuted, "%s", entry->subtitle.c_str());
        for (const auto& [k, v] : entry->facts) ImGui::TextWrapped("%s: %s", k.c_str(), v.c_str());
        ImGui::Spacing();
        DrawEntryNodes(ctx, entry->body, c.name);
        return true;
    };
    const std::string& kind = s.detailKind;
    if (kind == "rule") {
        const auto rules = dnd::sheetRules(c);
        if (const auto it = rules.find(s.detailName); it != rules.end()) DrawFeatureText(it->second);
        // The rolls these rules have.
        const auto rollButton = [&](const std::string& what, int bonus) {
            ImGui::Spacing();
            if (ImGui::Button((ICON_FA_DICE_D20 " Roll " + what + " " + signedText(bonus)).c_str()))
                roll(c, what, d20(bonus));
            ui::Tooltip(kAdvantageTip + 1);
        };
        static const char* abbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
        for (int i = 0; i < 6; ++i) {
            const auto a = static_cast<dnd::Ability>(i);
            if (s.detailName == std::string("Ability:") + abbr[i])
                rollButton(std::string(abbr[i]) + " check", c.modifier(a));
            if (s.detailName == std::string("Save:") + abbr[i])
                rollButton(std::string(abbr[i]) + " save", c.saveBonus(a));
        }
        if (s.detailName.rfind("Skill:", 0) == 0) {
            const std::string skill = s.detailName.substr(6);
            rollButton(skill, c.skillBonus(skill));
        }
        if (s.detailName == "Initiative") rollButton("initiative", c.initiative());
    } else if (kind == "spell") {
        const auto it = std::find_if(c.spells.begin(), c.spells.end(), [&](const dnd::CharacterSpell& x) {
            return x.name == s.detailName && dnd::spellEdition(c, x) == (s.detailEdition ? s.detailEdition : c.edition);
        });
        if (it != c.spells.end()) {
            std::string line = it->level == 0 ? "Cantrip" : "Level " + std::to_string(it->level);
            if (!it->source.empty()) line += " \xc2\xb7 " + it->source;
            if (dnd::spellEdition(c, *it) == 2014 && c.edition == 2024) line += " \xc2\xb7 Legacy";
            if (it->alwaysPrepared) line += " \xc2\xb7 always prepared";
            ImGui::TextColored(p.textMuted, "%s", line.c_str());
            drawCastControl(s, c, static_cast<std::size_t>(it - c.spells.begin()));
            if (!it->notes.empty()) ImGui::TextWrapped("Notes: %s", it->notes.c_str());
            ImGui::Separator();
        }
        if (!refBody(
                FindReferenceEntry(dnd::RefKind::Spell, s.detailName, s.detailEdition ? s.detailEdition : c.edition)))
            ImGui::TextColored(p.textMuted, "No details: load the 5etools data in Settings (or it's homebrew).");
    } else if (kind == "feature") {
        const auto it = std::find_if(c.features.begin(), c.features.end(),
                                     [&](const dnd::CharacterFeature& f) { return f.name == s.detailName; });
        if (it != c.features.end()) {
            if (!it->source.empty()) ImGui::TextColored(p.textMuted, "%s", it->source.c_str());
            if (const int r = dnd::featureResource(c, *it); r >= 0) {
                auto& res = c.resources[static_cast<std::size_t>(r)];
                ImGui::TextColored(p.textMuted, "Uses");
                const int usedBefore = res.used;
                DrawResourcePips(s, res.max, res.used, "pips");
                if (res.used > usedBefore) offerEffects(s, c, res.name);
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, "%s", res.shortRest ? "short rest" : "long rest");
            }
            ImGui::Spacing();
            DrawFeatureText(it->text);
        }
    } else if (kind == "item" || kind == "attack") {
        if (kind == "attack") {
            const auto it = std::find_if(c.attacks.begin(), c.attacks.end(),
                                         [&](const dnd::CharacterAttack& a) { return a.name == s.detailName; });
            if (it != c.attacks.end()) {
                ImGui::Text("To hit %s  \xc2\xb7  Damage %s", it->toHit.c_str(), it->damage.c_str());
                if (!it->range.empty()) ImGui::TextColored(p.textMuted, "Range %s", it->range.c_str());
                if (!it->notes.empty()) ImGui::TextWrapped("%s", it->notes.c_str());
                if (const std::string mastery = dnd::attackMastery(c, *it); !mastery.empty())
                    ImGui::TextWrapped("Mastery: %s. %s", mastery.c_str(), dnd::masteryRule(mastery).c_str());
                ImGui::Separator();
            }
        } else {
            const auto it = std::find_if(c.items.begin(), c.items.end(),
                                         [&](const dnd::CharacterItem& i) { return i.name == s.detailName; });
            if (it != c.items.end()) {
                if (const std::string line = itemTypeLine(*it, attunable(s, *it, c.edition)); !line.empty())
                    ImGui::TextColored(p.textMuted, "%s", line.c_str());
                ImGui::Text("Quantity %d  \xc2\xb7  %.2g lb", it->quantity, it->weight);
                std::string state;
                if (it->equipped) state += "Equipped";
                if (it->attuned) state += state.empty() ? "Attuned" : ", attuned";
                if (!state.empty()) ImGui::TextColored(p.textMuted, "%s", state.c_str());
                const auto field = [&p](const char* label, const std::string& v) {
                    if (v.empty()) return;
                    ImGui::TextColored(p.textMuted, "%s:", label);
                    ImGui::SameLine();
                    ImGui::TextWrapped("%s", v.c_str());
                };
                field("Properties", it->properties);
                field("Cost", it->cost);
                if (!it->notes.empty()) DrawFeatureText(it->notes);
                ImGui::Separator();
                if (!it->description.empty()) {
                    DrawFeatureText(it->description);
                    ImGui::PopTextWrapPos();
                    ImGui::EndChild();
                    ui::EndPanel();
                    return;
                }
            }
        }
        if (!refBody(FindReferenceEntry(dnd::RefKind::Item, s.detailName, c.edition)))
            ImGui::TextColored(p.textMuted, "No reference entry for this name.");
    } else if (kind == "infusion") {
        const InfusionInfo* info = findInfusion(s.detailName);
        if (!info) {
            ImGui::TextColored(p.textMuted, "No infusion by this name in the 5etools data.");
        } else {
            ImGui::TextColored(p.textMuted, "Artificer infusion%s (%s)",
                               info->level ? (", level " + std::to_string(info->level)).c_str() : "",
                               info->source.c_str());
            if (!info->item.empty()) ImGui::TextWrapped("Item: %s", info->item.c_str());
            const auto it = std::find_if(c.infusions.begin(), c.infusions.end(),
                                         [&](const auto& x) { return x.name == s.detailName; });
            if (it != c.infusions.end() && !it->item.empty()) ImGui::TextColored(p.accent, "In %s", it->item.c_str());
            ImGui::Separator();
            DrawFeatureText(info->text);
        }
    } else if (kind == "condition") {
        const std::string& text = conditionRules(s, s.detailName, c.edition);
        if (text.empty())
            ImGui::TextColored(p.textMuted, "No rules text: load the 5etools data in Settings.");
        else
            DrawFeatureText(text);
    }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ui::EndPanel();
}

// Manage spells, D&D Beyond style, in place of the rolls column: the slots; per class the spells on the
// sheet (prepared / known / spellbook, with Unprepare or Delete) and the class list in both editions
// (2014 spells tagged Legacy, with a filter) to Prepare, Learn or copy into the spellbook. A spell's
// name opens its details.
void DrawManageSpells(SheetState& s, dnd::Character& c, ToolContext& ctx, float width) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    ui::BeginPanel("manage_spells", ImVec2(width, 0));
    ui::SectionLabel(ICON_FA_BOOK_OPEN "  Manage spells");
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
    if (ui::IconButton(ICON_FA_XMARK, "Close (back to the rolls)")) s.manageSpells = false;
    std::string slots;
    for (std::size_t i = 0; i < 9; ++i)
        if (c.slotsMax[i] > 0)
            slots += std::to_string(i + 1) + ": " + std::to_string(c.slotsMax[i] - c.slotsUsed[i]) + "/" +
                     std::to_string(c.slotsMax[i]) + "   ";
    if (c.pactSlots > 0)
        slots += "Pact " + std::to_string(c.pactLevel) + ": " + std::to_string(c.pactSlots - c.pactUsed) + "/" +
                 std::to_string(c.pactSlots);
    if (!slots.empty()) ImGui::TextColored(p.textMuted, "Spell slots  %s", slots.c_str());
    static const std::pair<int, const char*> editions[] = {{0, "Both"}, {2024, "2024"}, {2014, "2014 (Legacy)"}};
    for (const auto& [ed, label] : editions) {
        if (ed != 0) ImGui::SameLine();
        ImGui::PushID(ed);
        if (ui::Chip(label, s.manageEdition == ed ? p.accent : p.textMuted)) s.manageEdition = ed;
        ImGui::PopID();
    }
    ui::SearchBox("##managesearch", s.manageQuery, "Search spells...", -1);
    const dnd::ReferenceData* data = LoadedReference();
    if (!data) {
        ImGui::TextColored(p.textMuted, "Load the 5etools data in Settings for the class spell lists.");
        ui::EndPanel();
        return;
    }
    if (s.classListsAt != data->entries.size()) {
        s.classLists.clear();
        s.classListsAt = data->entries.size();
    }
    const auto listOf = [&](int ed, const std::string& cls) -> const std::vector<dnd::ClassSpell>& {
        const std::string key = std::to_string(ed) + "|" + dnd::toLower(cls);
        auto it = s.classLists.find(key);
        if (it == s.classLists.end()) it = s.classLists.emplace(key, dnd::classSpells(*data, cls, ed)).first;
        return it->second;
    };
    int top = c.pactSlots > 0 ? c.pactLevel : 0;
    for (int l = 1; l <= 9; ++l)
        if (c.slotsMax[static_cast<std::size_t>(l - 1)] > 0) top = std::max(top, l);
    const auto matches = [&s](const std::string& name) {
        return s.manageQuery.empty() || dnd::containsIgnoreCase(name, s.manageQuery);
    };
    bool changed = false;
    // One row: name (opens the details), level, Legacy; then the buttons the caller draws.
    const auto row = [&](const std::string& id, const std::string& name, int level, int ed) {
        const std::string key = std::to_string(ed) + "|" + name;
        const bool open = s.manageDetails == key;
        ImGui::PushID(id.c_str());
        // The whole row up to the buttons opens the details; name, then level and Legacy, muted.
        const float x0 = ImGui::GetCursorPosX(), buttons = ImGui::GetContentRegionMax().x - em * 5.6f;
        const ImVec2 start = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##n", open, ImGuiSelectableFlags_AllowOverlap, ImVec2(buttons - x0 - em * 0.4f, 0)))
            s.manageDetails = open ? "" : key;
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(start);
        ImGui::TextUnformatted(name.c_str());
        ImGui::SameLine(0, em * 0.4f);
        ImGui::TextColored(p.textMuted, "%s%s", level == 0 ? "(Cantrip)" : ("(" + std::to_string(level) + ")").c_str(),
                           ed == 2014 ? " Legacy" : "");
        ImGui::SameLine(buttons);
        return open;
    };
    const auto details = [&](const std::string& name, int ed) {
        ImGui::Indent();
        if (const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Spell, name, ed)) {
            if (!entry->subtitle.empty()) ImGui::TextColored(p.textMuted, "%s", entry->subtitle.c_str());
            for (const auto& [k, v] : entry->facts) ImGui::TextWrapped("%s: %s", k.c_str(), v.c_str());
            DrawEntryNodes(ctx, entry->body, c.name);
        } else {
            ImGui::TextColored(p.textMuted, "No details.");
        }
        ImGui::Unindent();
    };
    const auto findSpell = [&c](const std::string& name, int ed) {
        return std::find_if(c.spells.begin(), c.spells.end(), [&](const dnd::CharacterSpell& x) {
            return dnd::equalsIgnoreCase(x.name, name) && dnd::spellEdition(c, x) == ed;
        });
    };
    int removeAt = -1;
    std::vector<std::string> classNames;
    classNames.reserve(c.classes.size());
    for (const auto& k : c.classes) classNames.push_back(dnd::toLower(k.name));
    ImGui::BeginChild("manage_body", ImVec2(0, 0));
    for (const auto& k : c.classes) {
        const std::string kind = dnd::casterKind(k.name);
        std::vector<dnd::ClassSpell> list;
        if (s.manageEdition != 2014)
            for (const auto& x : listOf(2024, k.name))
                if (x.edition == 2024) list.push_back(x);
        if (s.manageEdition != 2024)
            for (const auto& x : listOf(2014, k.name)) list.push_back(x);
        std::sort(list.begin(), list.end(), [](const dnd::ClassSpell& a, const dnd::ClassSpell& b) {
            return a.level != b.level ? a.level < b.level : a.name != b.name ? a.name < b.name : a.edition > b.edition;
        });
        const auto ofClass = [&](const dnd::CharacterSpell& x) {
            if (c.classes.size() == 1)
                return x.source.empty() || dnd::equalsIgnoreCase(x.source, k.name) ||
                       std::find(classNames.begin(), classNames.end(), dnd::toLower(x.source)) != classNames.end();
            return dnd::equalsIgnoreCase(x.source, k.name);
        };
        std::vector<std::size_t> mine;
        for (std::size_t i = 0; i < c.spells.size(); ++i)
            if (ofClass(c.spells[i])) mine.push_back(i);
        if (list.empty() && mine.empty()) continue;
        int leveled = 0, prepared = 0;
        for (const std::size_t i : mine)
            if (c.spells[i].level > 0 && !c.spells[i].alwaysPrepared) {
                ++leveled;
                prepared += c.spells[i].prepared ? 1 : 0;
            }
        const int count = kind == "known" ? leveled : prepared;
        const int limit = dnd::classSpellLimit(*data, c, k);
        ImGui::PushID(k.name.c_str());
        ImGui::Spacing();
        ui::SectionLabel(k.name.c_str());
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(p.textMuted, "%s",
                           kind == "known" ? "Knows a set number of spells: learns new ones on a level-up."
                           : kind == "spellbook"
                               ? "Copies spells into the spellbook, prepares from it after a long rest."
                           : kind == "prepared" ? "Prepares any spell on the class list after a long rest."
                                                : "");
        ImGui::PopTextWrapPos();
        std::string title = std::string(kind == "known"       ? "Known spells"
                                        : kind == "spellbook" ? "Spellbook"
                                                              : "Prepared spells") +
                            " (" + std::to_string(count) + (limit >= 0 ? " / " + std::to_string(limit) : "") + ")";
        if (kind == "spellbook") title += " \xc2\xb7 " + std::to_string(leveled) + " in the book";
        if (limit >= 0 && count > limit) ImGui::PushStyleColor(ImGuiCol_Text, p.warning);
        const bool sheetOpen = ImGui::CollapsingHeader((title + "###sheet").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (limit >= 0 && count > limit) ImGui::PopStyleColor();
        if (sheetOpen) {
            std::sort(mine.begin(), mine.end(), [&c](std::size_t a, std::size_t b) {
                return c.spells[a].level != c.spells[b].level ? c.spells[a].level < c.spells[b].level
                                                              : c.spells[a].name < c.spells[b].name;
            });
            for (const std::size_t i : mine) {
                auto& sp = c.spells[i];
                if (!matches(sp.name)) continue;
                const int ed = dnd::spellEdition(c, sp);
                const bool open = row("m" + std::to_string(i), sp.name, sp.level, ed);
                if (sp.alwaysPrepared) {
                    ImGui::TextColored(p.textMuted, "Always");
                } else if (sp.level == 0 || kind == "known" || kind.empty()) {
                    if (ImGui::SmallButton("Delete")) removeAt = static_cast<int>(i);
                } else if (kind == "spellbook") {
                    if (ImGui::SmallButton(sp.prepared ? "Unprepare" : "Prepare")) {
                        sp.prepared = !sp.prepared;
                        changed = true;
                    }
                    ImGui::SameLine();
                    if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) removeAt = static_cast<int>(i);
                    ui::Tooltip("Remove from the spellbook");
                } else if (ImGui::SmallButton("Unprepare")) {
                    removeAt = static_cast<int>(i);
                }
                ImGui::PopID();
                if (open) details(sp.name, ed);
            }
            if (mine.empty()) ImGui::TextColored(p.textMuted, "None yet.");
        }
        const char* addTitle = kind == "known"       ? "Learn spells"
                               : kind == "spellbook" ? "Add to the spellbook"
                                                     : "Prepare spells";
        if (!list.empty() && ImGui::CollapsingHeader((std::string(addTitle) + " (" + k.name + " list)###list").c_str(),
                                                     s.manageQuery.empty() ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) {
            int level = -1;
            for (std::size_t n = 0; n < list.size(); ++n) {
                const auto& x = list[n];
                if (x.level > top || !matches(x.name)) continue;
                if (x.level != level) {
                    level = x.level;
                    ImGui::TextColored(p.textMuted, "%s",
                                       level == 0 ? "CANTRIPS" : ("LEVEL " + std::to_string(level)).c_str());
                }
                const auto it = findSpell(x.name, x.edition);
                const bool open = row("l" + std::to_string(n), x.name, x.level, x.edition);
                const auto add = [&](bool prep) {
                    dnd::CharacterSpell spell;
                    spell.name = x.name;
                    spell.level = x.level;
                    spell.source = k.name;
                    spell.edition = x.edition == c.edition ? 0 : x.edition;
                    spell.prepared = prep && x.level > 0;
                    c.spells.push_back(spell);
                    changed = true;
                };
                if (it != c.spells.end() && it->alwaysPrepared) {
                    ImGui::TextColored(p.textMuted, "Always");
                } else if (it != c.spells.end()) {
                    if (kind == "spellbook" && x.level > 0) {
                        if (ImGui::SmallButton(it->prepared ? "Unprepare" : "Prepare")) {
                            it->prepared = !it->prepared;
                            changed = true;
                        }
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Text, p.danger);
                        if (ImGui::SmallButton(x.level == 0 || kind == "known" ? "Delete" : "Unprepare"))
                            removeAt = static_cast<int>(it - c.spells.begin());
                        ImGui::PopStyleColor();
                    }
                } else if (x.level == 0 || kind == "known" || kind.empty()) {
                    if (ImGui::SmallButton("Learn")) add(true);
                } else if (kind == "spellbook") {
                    if (ImGui::SmallButton("+ Book")) add(false);
                    ui::Tooltip("Copy it into the spellbook");
                } else if (ImGui::SmallButton("Prepare")) {
                    add(true);
                }
                ImGui::PopID();
                if (open) details(x.name, x.edition);
            }
        }
        ImGui::PopID();
    }
    // Spells from feats, species and items.
    bool otherHeader = false;
    for (std::size_t i = 0; i < c.spells.size(); ++i) {
        const auto& sp = c.spells[i];
        if (sp.source.empty() ||
            std::find(classNames.begin(), classNames.end(), dnd::toLower(sp.source)) != classNames.end() ||
            !matches(sp.name))
            continue;
        if (!otherHeader) {
            ImGui::Spacing();
            ui::SectionLabel("From features");
            otherHeader = true;
        }
        const int ed = dnd::spellEdition(c, sp);
        const bool open = row("o" + std::to_string(i), sp.name, sp.level, ed);
        ImGui::TextColored(p.textMuted, "%s", sp.alwaysPrepared ? "Always" : sp.source.c_str());
        ImGui::PopID();
        if (open) details(sp.name, ed);
    }
    ImGui::EndChild();
    if (removeAt >= 0) {
        c.spells.erase(c.spells.begin() + removeAt);
        changed = true;
    }
    if (changed) markDirty(s);
    ui::EndPanel();
}

// The character's rolls, newest first: the DM's from the sheet and the player's from their page.
void DrawRollFeed(SheetState& s, const dnd::Character& c, float width) {
    const Palette& p = palette();
    ui::BeginPanel("roll_feed", ImVec2(width, 0));
    ui::SectionLabel(ICON_FA_DICE "  Rolls");
    const std::string prefix = c.name + ": ";
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight() * 2 - 4.0f);
    if (ui::IconButton(ICON_FA_BROOM, "Clear the roll log")) ImGui::OpenPopup("clear_rolls");
    if (ImGui::BeginPopup("clear_rolls")) {
        if (ImGui::MenuItem(("Clear " + c.name + "'s rolls").c_str())) {
            const std::string name = c.name, token = c.playerToken;
            ui::RequestConfirm("Clear " + name + "'s rolls?",
                               "They leave this feed, the roll history and the players' pages.", "Clear",
                               [name, token, prefix] {
                                   RemoveHistoryIf([&](const HistoryEntry& e) { return e.text.rfind(prefix, 0) == 0; });
                                   state().playerRolls.erase(token);
                                   state().publishedAt = -1;
                                   Toast(name + "'s rolls cleared", ToastKind::Info);
                               });
        }
        if (ImGui::MenuItem("Clear the whole roll log")) {
            ui::RequestConfirm("Clear the whole roll log?",
                               "Every roll leaves the roll history, the sheets and the players' shared feed.", "Clear",
                               [] {
                                   ClearHistory();
                                   state().playerRolls.clear();
                                   state().publishedAt = -1;
                                   Toast("Roll log cleared", ToastKind::Info);
                               });
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 4);
    if (ui::IconButton(ICON_FA_XMARK, "Hide the roll feed (the dice button in the header brings it back)"))
        s.feedOpen = false;
    // Filters by kind, like D&D Beyond's game log.
    static const char* kinds[] = {"All", "Attacks", "Damage", "Saves", "Checks", "Other"};
    static const char* keys[] = {"", "attack", "damage", "save", "check", "other"};
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##feedkind", &s.feedKind, kinds, 6);
    int shown = 0;
    for (const auto& entry : History()) {
        if (entry.text.rfind(prefix, 0) != 0) continue;
        if (s.feedKind > 0) {
            const std::string rest = entry.text.substr(prefix.size());
            if (dnd::rollKind(rest.substr(0, rest.find(": "))) != keys[s.feedKind]) continue;
        }
        ImGui::PushID(shown);
        ImGui::TextColored(p.textMuted, "%s", entry.time.c_str());
        ImGui::PushTextWrapPos(0);
        const std::string text = entry.text.substr(prefix.size());
        const auto colon = text.find(": ");
        if (colon != std::string::npos) { // "Arcana: 1d20+5 [12] + 5 = 17": the name, then the roll
            ImGui::TextUnformatted(text.substr(0, colon).c_str());
            ImGui::TextColored(p.accent, "%s", text.substr(colon + 2).c_str());
        } else {
            ImGui::TextUnformatted(text.c_str());
        }
        if (!entry.awaitingResult.empty()) ImGui::TextColored(p.textMuted, "Waiting for TaleSpire...");
        ImGui::PopTextWrapPos();
        ImGui::Separator();
        ImGui::PopID();
        if (++shown >= 60) break;
    }
    if (shown == 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
        ImGui::TextWrapped("No rolls yet. Rolls from the sheet and the player's page show here.");
        ImGui::PopStyleColor();
    }
    ui::EndPanel();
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
        if (ImGui::InputInt("##level", &f.level)) f.level = std::clamp(f.level, 1, 20);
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
        ImGui::SameLine();
        ImGui::Checkbox("Other enabled homebrew", &f.otherHomebrew);
        ImGui::Spacing();
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(p.textMuted, "You get the player's link to send them; you can also open it to build the "
                                        "character yourself. When they finish, you approve it here.");
        ImGui::PopTextWrapPos();
    }
    ImGui::Spacing();
    const bool anyMethod =
        f.mode == 1 || std::any_of(std::begin(f.methods), std::end(f.methods), [](bool b) { return b; });
    ImGui::BeginDisabled(!anyMethod);
    if (ui::PrimaryButton(ICON_FA_USER_PLUS "  Create")) {
        createCharacter(s, f);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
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
        if (ImGui::Button("Fill it in by hand instead")) {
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
        if (ImGui::Button(ICON_FA_ROTATE_LEFT "  Send back")) {
            c.buildState = "building";
            c.buildNote = dnd::trim(note);
            note.clear();
            markDirty(s);
            Toast("Sent back to " + (c.player.empty() ? c.name : c.player), ToastKind::Info);
        }
    }
    ui::EndPanel();
}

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

    // Wide enough for the longest button label ("Import from D&D Beyond") at any font size.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float listWidth = std::max(ImGui::GetFontSize() * 13,
                                     ImGui::CalcTextSize(ICON_FA_FILE_IMPORT "  Import from D&D Beyond").x +
                                         style.FramePadding.x * 2 + style.WindowPadding.x * 2 + style.ScrollbarSize);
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
    ImGui::BeginChild("sheet", ImVec2(showFeed ? -(feedWidth + ImGui::GetStyle().ItemSpacing.x) : 0, 0));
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
        ImGui::Spacing();
        DrawScores(s, c);
        ImGui::Spacing();
        DrawSkills(s, c);
        ImGui::Spacing();
        if (!s.editing) {
            DrawProficiencies(c);
            ImGui::Spacing();
        }

        if (ImGui::BeginTabBar("sheet_tabs")) {
            if (ImGui::BeginTabItem(ICON_FA_KHANDA "  Actions")) {
                DrawActions(s, c);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(ICON_FA_WAND_SPARKLES "  Spells")) {
                DrawSpells(s, c, ctx);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(ICON_FA_SACK_DOLLAR "  Inventory")) {
                DrawInventory(s, c);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(ICON_FA_SCROLL "  Features")) {
                DrawFeatures(s, c, ctx);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(c.companions.empty() ? ICON_FA_PAW "  Companions###companions"
                                                         : (ICON_FA_PAW "  Companions (" +
                                                            std::to_string(c.companions.size()) + ")###companions")
                                                               .c_str())) {
                DrawCompanions(s, c, ctx);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(ICON_FA_ID_CARD "  Background")) {
                DrawBackground(s, c);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(ICON_FA_FEATHER "  Notes")) {
                DrawNotes(s, c);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    } // not while the player builds it
    ImGui::EndChild();
    if (showFeed) {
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

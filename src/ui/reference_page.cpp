// Reference page: search the 5etools data (spells, items, monsters, conditions, rules,
// character options...), read entries with clickable rolls and links, send them to the
// tools, save them as vault notes and pin favorites.

#include "core/config.h"
#include "core/effect_table.h"
#include "core/homebrew.h"
#include "core/reference.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/monsters.h"
#include "ui/reference_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <thread>
#include <unordered_map>

namespace MyApp {

namespace {

// Loads the reference data on a background thread (about a second for everything).
struct ReferenceStore {
    std::unique_ptr<dnd::ReferenceData> data;
    std::shared_ptr<dnd::ReferenceData> loading;
    std::shared_ptr<std::atomic<bool>> done;
    int monstersFor = -1;                                // fiveTools generation the monster entries were added for
    std::unordered_map<std::string, std::size_t> byName; // lower-case name -> first entry (current version)

    void start() {
        if (data || loading) return;
        loading = std::make_shared<dnd::ReferenceData>();
        done = std::make_shared<std::atomic<bool>>(false);
        const std::string dir = fiveTools().path();
        std::thread([dir, brew = EnabledHomebrewTexts(), out = loading, flag = done] {
            *out = dnd::loadReference(dir);
            for (const auto& text : brew) dnd::addReferenceDocument(*out, text);
            flag->store(true);
        }).detach();
    }

    // Moves finished data in and keeps the monster entries in sync with the bestiary.
    bool ready() {
        // Load the 5etools data first: its first load resets this store (ReloadReference).
        FiveToolsStore& five = fiveTools();
        five.ensureLoaded();
        start();
        // Screenshots render too fast for a background load: wait for it.
        if (IsScreenshotMode() && !data && done)
            while (!done->load()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if (!data && loading && done && done->load()) {
            data = std::make_unique<dnd::ReferenceData>(std::move(*loading));
            loading.reset();
        }
        if (!data) return false;
        if (monstersFor != five.generation) {
            dnd::addMonsters(*data, five.data.monsters);
            monstersFor = five.generation;
            byName.clear();
            for (std::size_t i = 0; i < data->entries.size(); ++i) {
                const auto& e = data->entries[i];
                const auto [it, added] = byName.emplace(dnd::toLower(e.name), i);
                if (!added && data->entries[it->second].reprinted && !e.reprinted) it->second = i; // prefer current
            }
        }
        return true;
    }

    void reload() {
        data.reset();
        loading.reset();
        monstersFor = -1;
        byName.clear();
    }
};

ReferenceStore& store() {
    static ReferenceStore s;
    return s;
}

struct Pin {
    dnd::RefKind kind;
    std::string name, source;
};

// The Books tab's value for ReferencePageState::kind (the other tabs are RefKinds).
constexpr int kBooksTab = 100;
constexpr int kCollectionsTab = 101;

// A viewer history step: an entry, or a place in the book reader (Back returns to it).
struct HistoryItem {
    ReferenceLink link;
    std::optional<BookMark> book;
};

struct ReferencePageState {
    int kind = static_cast<int>(dnd::RefKind::QuickRef);
    int edition = 0; // 0 both, 1 = 2014, 2 = 2024
    std::string query;
    std::map<int, std::map<std::string, dnd::RefFacet>> facets; // per kind: "school" -> included / excluded values
    // Viewer history: entries and book places.
    std::vector<HistoryItem> history;
    int position = -1;
    bool pinsLoaded = false;
    std::vector<Pin> pins;
    bool scrollToSelection = false;
    bool selectBooksTab = false; // switch the tab bar to Books next frame
    // "Add to..." > a character: the item being given, to whom, how many.
    ReferenceLink give{dnd::RefKind::Item, "", ""};
    std::string giveTo;
    int giveQuantity = 1;
    bool openGive = false;
};

ReferencePageState& state() {
    static ReferencePageState s;
    return s;
}

std::string pinsPath() { return dnd::userFile("reference_pins.txt"); }

void loadPins(ReferencePageState& s) {
    s.pinsLoaded = true;
    std::ifstream in(pinsPath());
    std::string line;
    while (std::getline(in, line)) {
        const auto a = line.find('\t'), b = line.find('\t', a + 1);
        if (a == std::string::npos || b == std::string::npos) continue;
        const int k = std::atoi(line.substr(0, a).c_str());
        if (k < 0 || k >= dnd::kRefKindCount) continue;
        s.pins.push_back({static_cast<dnd::RefKind>(k), line.substr(a + 1, b - a - 1), line.substr(b + 1)});
    }
}

void savePins(const ReferencePageState& s) {
    std::string text;
    for (const auto& p : s.pins)
        text += std::to_string(static_cast<int>(p.kind)) + "\t" + p.name + "\t" + p.source + "\n";
    dnd::writeFileAtomic(pinsPath(), text);
}

bool isPinned(const ReferencePageState& s, const dnd::RefEntry& e) {
    return std::any_of(s.pins.begin(), s.pins.end(),
                       [&e](const Pin& p) { return p.kind == e.kind && p.name == e.name && p.source == e.source; });
}

const HistoryItem* currentItem(const ReferencePageState& s) {
    if (s.position < 0 || s.position >= static_cast<int>(s.history.size())) return nullptr;
    return &s.history[static_cast<std::size_t>(s.position)];
}

// Before leaving the book reader: remember where it is, so Back returns there.
void markBookPlace(ReferencePageState& s) {
    if (s.kind != kBooksTab) return;
    const auto mark = CurrentBookMark();
    if (!mark) return;
    if (s.position >= 0 && s.position < static_cast<int>(s.history.size()) &&
        s.history[static_cast<std::size_t>(s.position)].book) {
        s.history[static_cast<std::size_t>(s.position)].book = mark; // update the step we're on
        return;
    }
    const auto keep = static_cast<std::size_t>(s.position) + 1;
    if (keep < s.history.size()) s.history.resize(keep);
    s.history.push_back({ReferenceLink{}, mark});
    s.position = static_cast<int>(s.history.size()) - 1;
}

void push(ReferencePageState& s, HistoryItem item) {
    // Drop "forward" history when opening something new.
    const auto keep = static_cast<std::size_t>(s.position) + 1;
    if (keep < s.history.size()) s.history.resize(keep);
    s.history.push_back(std::move(item));
    if (s.history.size() > 100) s.history.erase(s.history.begin());
    s.position = static_cast<int>(s.history.size()) - 1;
}

void show(ReferencePageState& s, const ReferenceLink& link) {
    markBookPlace(s);
    push(s, {link, std::nullopt});
    s.kind = static_cast<int>(link.kind);
    s.scrollToSelection = true;
}

// Opens a place in the book reader (a {@book} link), as a history step.
void showBook(ReferencePageState& s, const BookMark& mark) {
    markBookPlace(s);
    push(s, {ReferenceLink{}, mark});
    s.kind = kBooksTab;
    s.selectBooksTab = true;
    s.scrollToSelection = false;
    OpenBookMark(mark);
}

// Back / Forward: to the history step at `position`.
void goToStep(ReferencePageState& s, int position) {
    markBookPlace(s);
    s.position = position;
    const HistoryItem* item = currentItem(s);
    if (!item) return;
    if (item->book) {
        s.kind = kBooksTab;
        s.selectBooksTab = true;
        s.scrollToSelection = false;
        OpenBookMark(*item->book);
    } else {
        s.kind = static_cast<int>(item->link.kind);
        s.scrollToSelection = true;
    }
}

const dnd::RefEntry* current(const ReferencePageState& s, const dnd::ReferenceData& data) {
    const HistoryItem* item = currentItem(s);
    if (!item || item->book) return nullptr;
    const auto& link = item->link;
    // Links without a book pick the edition chosen here, or the rules setting when "Both".
    const bool prefer2024 = s.edition == 2 || (s.edition == 0 && settings().rulesEdition == 2024);
    return data.find(link.kind, link.name, link.source, prefer2024);
}

// Distinct values of a facet for a kind, in a sensible order (levels and CRs by number, sizes by size).
std::vector<std::string> facetValues(const dnd::ReferenceData& data, dnd::RefKind kind, const std::string& key) {
    std::set<std::string> values;
    for (const auto& e : data.entries)
        if (e.kind == kind)
            for (auto& v : dnd::refFacetValues(e, key)) values.insert(std::move(v));
    std::vector<std::string> out(values.begin(), values.end());
    if (key == "level" || key == "cr")
        std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
            auto v = [](const std::string& x) { return x == "Cantrip" ? 0.0 : std::max(0.0, dnd::challengeValue(x)); };
            return v(a) < v(b);
        });
    if (key == "size") {
        static const std::vector<std::string> order = {"Tiny", "Small", "Medium", "Large", "Huge", "Gargantuan"};
        std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
            const auto ia = std::find(order.begin(), order.end(), a) - order.begin();
            const auto ib = std::find(order.begin(), order.end(), b) - order.begin();
            return ia != ib ? ia < ib : a < b;
        });
    }
    if (key == "rarity") {
        static const std::vector<std::string> order = {"none",      "common",   "uncommon", "rare",   "very rare",
                                                       "legendary", "artifact", "varies",   "unknown"};
        std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
            const auto ia = std::find(order.begin(), order.end(), dnd::toLower(a)) - order.begin();
            const auto ib = std::find(order.begin(), order.end(), dnd::toLower(b)) - order.begin();
            return ia != ib ? ia < ib : a < b;
        });
    }
    return out;
}

int activeFacetCount(const std::map<std::string, dnd::RefFacet>& facets) {
    int n = 0;
    for (const auto& [key, f] : facets) n += static_cast<int>(f.include.size() + f.exclude.size());
    return n;
}

// One facet group, 5etools style: a pill per value that cycles off -> include -> exclude, and All / Clear /
// None / Default buttons (plus AND / OR for groups whose entries can have several values).
void DrawFacetGroup(const char* label, bool list, const std::vector<std::string>& values, dnd::RefFacet& f) {
    const Palette& p = palette();
    ImGui::PushID(label);
    ui::SectionLabel(label);
    ImGui::SameLine();
    if (ImGui::SmallButton("All")) {
        f.include = values;
        f.exclude.clear();
    }
    ui::Tooltip("Include every value");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear")) f = dnd::RefFacet{};
    ui::Tooltip("No filter on this group");
    ImGui::SameLine();
    if (ImGui::SmallButton("None")) {
        f.include.clear();
        f.exclude = values;
    }
    ui::Tooltip("Exclude every value");
    ImGui::SameLine();
    if (ImGui::SmallButton("Default")) f = dnd::RefFacet{};
    ui::Tooltip("Back to the default (everything shown)");
    if (list) {
        ImGui::SameLine();
        if (ImGui::SmallButton(f.matchAll ? "AND" : "OR")) f.matchAll = !f.matchAll;
        ui::Tooltip(f.matchAll ? "Entries must have every included value (click for any)"
                               : "Entries need any included value (click for all)");
    }
    const float right = ImGui::GetContentRegionMax().x;
    for (std::size_t i = 0; i < values.size(); ++i) {
        const std::string& v = values[i];
        const bool in = std::find(f.include.begin(), f.include.end(), v) != f.include.end();
        const bool out = std::find(f.exclude.begin(), f.exclude.end(), v) != f.exclude.end();
        const float w = ImGui::CalcTextSize(v.c_str()).x + ImGui::GetStyle().FramePadding.x * 2;
        if (i > 0) {
            ImGui::SameLine();
            if (ImGui::GetCursorPosX() + w > right) ImGui::NewLine();
        }
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_Button, in    ? ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.55f)
                                               : out ? ImVec4(p.danger.x, p.danger.y, p.danger.z, 0.55f)
                                                     : p.surfaceHover);
        if (ImGui::SmallButton(v.c_str())) {
            if (in) { // include -> exclude
                f.include.erase(std::remove(f.include.begin(), f.include.end(), v), f.include.end());
                f.exclude.push_back(v);
            } else if (out) { // exclude -> off
                f.exclude.erase(std::remove(f.exclude.begin(), f.exclude.end(), v), f.exclude.end());
            } else {
                f.include.push_back(v);
            }
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::Spacing();
    ImGui::PopID();
}

std::vector<std::string> booksFor(const dnd::ReferenceData& data, dnd::RefKind kind) {
    std::map<std::string, int> counts;
    for (const auto& e : data.entries)
        if (e.kind == kind) ++counts[e.source];
    std::vector<std::pair<std::string, int>> sorted(counts.begin(), counts.end());
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::vector<std::string> out;
    out.reserve(sorted.size());
    for (const auto& [book, n] : sorted) out.push_back(book);
    return out;
}

// "Add to..." for an entry: what fits its kind. Monsters go to the encounter, spells to the spell list, items
// to the loot log or a character's inventory (asks how many first).
bool HasAddTo(const dnd::RefEntry& e) {
    return CollectionsAvailable() || e.kind == dnd::RefKind::Monster || e.kind == dnd::RefKind::Spell ||
           (e.kind == dnd::RefKind::Item && campaigns().active());
}

void DrawAddToItems(ToolContext& ctx, ReferencePageState& s, const dnd::RefEntry& e) {
    if (e.kind == dnd::RefKind::Monster) {
        if (ImGui::MenuItem(ICON_FA_KHANDA "  The encounter")) AddMonsterToEncounter(ctx, e.key(), 1);
        if (const dnd::Monster* m = FindMonster(e.key())) DrawAddToSetupMenu(*m);
    } else if (e.kind == dnd::RefKind::Spell) {
        if (ImGui::MenuItem(ICON_FA_BOOK_OPEN "  The spell list")) AddSpellToCurrentList(e.name);
    } else if (e.kind == dnd::RefKind::Item && campaigns().active()) {
        const std::vector<std::string> names = CampaignCharacterNames();
        if (ImGui::BeginMenu(ICON_FA_USER "  A character", !names.empty())) {
            for (const auto& name : names)
                if (ui::FitSelectable(name)) {
                    s.give = {e.kind, e.name, e.source};
                    s.giveTo = name;
                    s.giveQuantity = 1;
                    s.openGive = true;
                    ImGui::CloseCurrentPopup();
                }
            ImGui::EndMenu();
        }
        if (names.empty()) ui::Tooltip("The campaign has no characters yet");
        if (ImGui::MenuItem(ICON_FA_COINS "  The loot log")) {
            if (AddLootToLog("Item: " + e.name, {e.name + (e.subtitle.empty() ? "" : " (" + e.subtitle + ")")}))
                Toast("Added " + e.name + " to the loot log", ToastKind::Success);
        }
    }
    DrawAddToCollectionMenu(e); // any entry
}

// The quantity dialog for giving an item to a character; the player's page feed says the DM gave it.
void DrawGiveDialog(ReferencePageState& s, const dnd::ReferenceData& data) {
    if (std::exchange(s.openGive, false)) ImGui::OpenPopup("Give an item");
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 24, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Give an item", nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize))
        return;
    const Palette& p = palette();
    const dnd::RefEntry* e = data.find(s.give.kind, s.give.name, s.give.source);
    if (!e) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    ui::WrapText(p.text, "Give " + e->name + " to " + s.giveTo + ".");
    if (!e->subtitle.empty()) ui::WrapText(p.textMuted, e->subtitle);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "Quantity");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ui::InputInt("##qty", &s.giveQuantity);
    s.giveQuantity = std::clamp(s.giveQuantity, 1, 9999);
    ImGui::Spacing();
    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
    if (ui::PrimaryButton(ICON_FA_GIFT "  Give") || enter) {
        const dnd::CharacterItem item = dnd::characterItemFromReference(*e, s.giveQuantity);
        const std::string who = s.giveTo;
        const bool done = WithCharacter(who, [&item](dnd::Character& c) {
            if (c.items.size() >= 1000) return false;
            c.items.push_back(item);
            return true;
        });
        const std::string what = item.name + (item.quantity > 1 ? " \xc3\x97" + std::to_string(item.quantity) : "");
        if (done) {
            PushHistory("characters", ICON_FA_GIFT, "Gift", "The DM gave " + who + " " + what);
            Toast("Gave " + who + " " + what, ToastKind::Success);
        } else {
            Toast("Couldn't find " + who + " in this campaign", ToastKind::Error);
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void DrawSearchPanel(ToolContext& ctx, ReferencePageState& s, const dnd::ReferenceData& data) {
    const Palette& p = palette();
    const auto kind = static_cast<dnd::RefKind>(s.kind);
    ui::SearchBox("##ref_search", s.query, (std::string("Search ") + dnd::toLower(dnd::refKindName(kind))).c_str());
    const char* editions[] = {"Both", "2014", "2024"};
    ui::SegmentedControl("ref_edition", editions, 3, &s.edition);
    ui::Tooltip("2024 hides older entries that were reprinted in a 2024 book");
    ImGui::SameLine();
    auto& facets = s.facets[s.kind];
    const int active = activeFacetCount(facets);
    const std::string filterLabel =
        std::string(ICON_FA_FILTER "  Filters") + (active ? " (" + std::to_string(active) + ")" : "") + "###filters";
    if (ui::Button(filterLabel.c_str(), ImVec2(-FLT_MIN, 0))) ImGui::OpenPopup("ref_filters");
    const ImVec2 belowFilters(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 2);
    ui::Tooltip("Filter by book and by kind-specific facets. Click a value to include it, again to exclude it.\n"
                "The search box also takes tags: school:evocation cr:5 damage:fire source:XPHB");
    ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetFontSize() * 30, 0),
                                        ImVec2(ImGui::GetFontSize() * 46, ImGui::GetMainViewport()->Size.y * 0.8f));
    ImGui::SetNextWindowPos(belowFilters, ImGuiCond_Appearing);
    if (ImGui::BeginPopup("ref_filters")) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 44);
        if (ImGui::SmallButton(ICON_FA_ROTATE_LEFT " Reset all")) facets.clear();
        ImGui::Separator();
        DrawFacetGroup("Source", false, booksFor(data, kind), facets["source"]);
        for (const auto& d : dnd::refFacets(kind))
            DrawFacetGroup(d.label, d.list, facetValues(data, kind, d.key), facets[d.key]);
        ImGui::PopTextWrapPos();
        ImGui::EndPopup();
    }
    // The active filters as chips (x removes one).
    if (active) {
        std::map<std::string, std::string> labels = {{"source", "Source"}};
        for (const auto& d : dnd::refFacets(kind)) labels[d.key] = d.label;
        int n = 0;
        for (auto& [key, f] : facets) {
            for (int pass = 0; pass < 2; ++pass) {
                auto& list = pass == 0 ? f.include : f.exclude;
                for (std::size_t i = 0; i < list.size(); ++i) {
                    const std::string text = labels[key] + (pass == 0 ? ": " : ": not ") + list[i];
                    if (n++ > 0) {
                        ImGui::SameLine();
                        if (ImGui::GetCursorPosX() + ImGui::CalcTextSize(text.c_str()).x + ImGui::GetFontSize() * 2 >
                            ImGui::GetContentRegionMax().x)
                            ImGui::NewLine();
                    }
                    bool closed = false;
                    ImGui::PushID(n);
                    ui::Chip(text.c_str(), pass == 0 ? p.accent : p.danger, true, &closed);
                    ImGui::PopID();
                    if (closed) {
                        list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
                        break;
                    }
                }
            }
        }
    }

    // Pinned entries of this kind first.
    if (!s.pins.empty()) {
        bool header = false;
        for (const auto& pin : s.pins) {
            if (pin.kind != kind) continue;
            if (!header) {
                ui::SectionLabel("Pinned");
                header = true;
            }
            ImGui::PushID(("pin" + pin.name + pin.source).c_str());
            if (ui::Selectable((std::string(ICON_FA_STAR "  ") + pin.name).c_str()))
                show(s, {pin.kind, pin.name, pin.source});
            ImGui::PopID();
        }
    }

    const int edition = s.edition == 1 ? 2014 : s.edition == 2 ? 2024 : 0;
    const auto results = dnd::searchReferenceFacets(data, kind, dnd::trim(s.query), edition, facets);
    ImGui::TextColored(p.textMuted, "%zu results", results.size());
    if ((kind == dnd::RefKind::Spell || kind == dnd::RefKind::Item) && !results.empty()) {
        // Every entry the search and filters show, as printable cards.
        constexpr std::size_t kMaxCards = 500;
        const float textEnd = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
        ImGui::SameLine();
        ui::BeginRightAligned("print_results", textEnd + ImGui::GetStyle().ItemSpacing.x);
        ImGui::BeginDisabled(!CanPrintCards() || results.size() > kMaxCards);
        const std::string tip =
            results.size() > kMaxCards
                ? "Print these as cards: narrow the search to " + std::to_string(kMaxCards) + " entries or fewer first"
                : "Print these " + std::to_string(results.size()) + " entries as cards (PDF)";
        if (ui::SmallIconButton(ICON_FA_PRINT, "##print_results")) {
            std::vector<dnd::PrintCard> cards;
            cards.reserve(results.size());
            for (const auto* e : results) cards.push_back(dnd::cardFromReference(*e));
            const std::string name = std::string(dnd::refKindName(kind)) + " cards";
            if (cards.size() > 100) {
                const std::size_t pages = (cards.size() + 8) / 9;
                ui::RequestConfirm("Print " + std::to_string(cards.size()) + " cards?",
                                   "That's at least " + std::to_string(pages) +
                                       " pages. Narrow the search or the filters for fewer.",
                                   "Print", [cards, name] { PrintCards(cards, name); });
            } else {
                PrintCards(std::move(cards), name);
            }
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ui::ShowTooltip(tip.c_str());
        ImGui::EndDisabled();
        ui::EndRightAligned();
    }
    const dnd::RefEntry* selected = current(s, data);
    // Quick reference without a search: topics grouped by section, in book order.
    if (kind == dnd::RefKind::QuickRef && dnd::trim(s.query).empty() && active == 0) {
        ui::BeginPanel("##sections", ImVec2(0, 0));
        std::map<int, std::string> sections; // book order -> name
        for (const auto* e : results) sections.emplace(e->sectionOrder, e->section);
        std::vector<std::string> order;
        order.reserve(sections.size());
        for (const auto& [n, name] : sections) order.push_back(name);
        for (const auto& section : order) {
            // Opened from a link or Back: its section opens and scrolls into view.
            if (s.scrollToSelection && selected && selected->section == section) ImGui::SetNextItemOpen(true);
            if (!ImGui::TreeNodeEx(section.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) continue;
            for (const auto* e : results) {
                if (e->section != section) continue;
                ImGui::PushID(e);
                if (ui::Selectable(e->name.c_str(), selected == e)) show(s, {e->kind, e->name, e->source});
                if (selected == e && s.scrollToSelection) ImGui::SetScrollHereY(0.3f);
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        // Done: left set, the tab bar kept selecting Quick reference and no other tab could be clicked (#369).
        s.scrollToSelection = false;
        ui::EndPanel();
        return;
    }
    ui::BeginPanel("##results", ImVec2(0, 0));
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(results.size()));
    if (s.scrollToSelection && selected)
        for (std::size_t i = 0; i < results.size(); ++i)
            if (results[i] == selected) clipper.IncludeItemByIndex(static_cast<int>(i));
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const dnd::RefEntry& e = *results[static_cast<std::size_t>(i)];
            ImGui::PushID(i);
            const bool isSelected = selected == &e;
            // The name is clipped before the source so long names don't run into it.
            const ImVec2 rowStart = ImGui::GetCursorScreenPos();
            if (ui::Selectable("##entry", isSelected)) show(s, {e.kind, e.name, e.source});
            if (HasAddTo(e) && ImGui::BeginPopupContextItem("add_to")) {
                ImGui::TextColored(p.textMuted, "Add to...");
                ImGui::Separator();
                DrawAddToItems(ctx, s, e);
                ImGui::EndPopup();
            }
            if (ImGui::IsItemHovered() && ImGui::CalcTextSize(e.name.c_str()).x > ImGui::GetItemRectSize().x * 0.7f)
                ui::ShowTooltip(e.name.c_str());
            {
                const float clipRight =
                    ImGui::GetItemRectMax().x - ui::SourceTextWidth(e.source) - ImGui::GetStyle().ItemSpacing.x;
                ImGui::PushClipRect(rowStart, ImVec2(clipRight, ImGui::GetItemRectMax().y), true);
                ImGui::GetWindowDrawList()->AddText(rowStart, ImGui::GetColorU32(ImGuiCol_Text), e.name.c_str());
                ImGui::PopClipRect();
            }
            if (isSelected && s.scrollToSelection) {
                ImGui::SetScrollHereY(0.3f);
                s.scrollToSelection = false;
            }
            ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ui::SourceTextWidth(e.source));
            ui::SourceText(e.source, e.edition() == 2024 ? p.info : p.textMuted);
            ImGui::PopID();
        }
    }
    // An entry this list doesn't show (filtered out) mustn't keep the flag set: that locks the tabs (#369).
    s.scrollToSelection = false;
    ui::EndPanel();
}

void SaveNote(const dnd::RefEntry& e) {
    if (!vaultStore().ready()) return;
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string folder = LayoutFolder(e.kind == dnd::RefKind::Monster ? "monster"
                                            : e.kind == dnd::RefKind::Item  ? "item"
                                                                            : dnd::refKindSingular(e.kind));
    const std::string rel = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(e.name) + ".md";
    if (dnd::fileStamp(vault.absolutePath(rel)).exists) {
        Toast("A note called " + rel + " already exists", ToastKind::Warning);
        return;
    }
    CreateVaultNote(rel, dnd::referenceNoteText(e));
}

// What a history step is called, for the Back / Forward tooltips.
std::string stepName(const ReferencePageState& s, int position) {
    if (position < 0 || position >= static_cast<int>(s.history.size())) return "";
    const HistoryItem& item = s.history[static_cast<std::size_t>(position)];
    return item.book ? item.book->id + " (book)" : item.link.name;
}

void DrawHistoryButtons(ReferencePageState& s) {
    const bool canBack = s.position > 0;
    const bool canForward = s.position + 1 < static_cast<int>(s.history.size());
    const std::string back = canBack ? "Back to " + stepName(s, s.position - 1) : "Back";
    const std::string forward = canForward ? "Forward to " + stepName(s, s.position + 1) : "Forward";
    ImGui::BeginDisabled(!canBack);
    if (ui::IconButton(ICON_FA_ARROW_LEFT, back.c_str())) goToStep(s, s.position - 1);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!canForward);
    if (ui::IconButton(ICON_FA_ARROW_RIGHT, forward.c_str())) goToStep(s, s.position + 1);
    ImGui::EndDisabled();
}

void DrawViewer(ToolContext& ctx, ReferencePageState& s, const dnd::ReferenceData& data) {
    const Palette& p = palette();
    DrawHistoryButtons(s);
    const dnd::RefEntry* e = current(s, data);
    if (!e) {
        if (s.position >= 0 && !s.history[static_cast<std::size_t>(s.position)].book) {
            ImGui::SameLine();
            ImGui::TextColored(p.warning, "Not found: %s",
                               s.history[static_cast<std::size_t>(s.position)].link.name.c_str());
        }
        ui::EmptyState(ICON_FA_BOOK_OPEN, "Pick an entry, or click a link in any text.");
        return;
    }
    if (s.history[static_cast<std::size_t>(s.position)].link.kind != static_cast<dnd::RefKind>(s.kind))
        s.kind = static_cast<int>(e->kind);

    // Actions.
    ImGui::SameLine(0, 16);
    const bool pinned = isPinned(s, *e);
    if (ui::IconButton(pinned ? ICON_FA_STAR : ICON_FA_STAR_HALF_STROKE,
                       pinned ? "Unpin" : "Pin to the top of the list", pinned)) {
        if (pinned)
            s.pins.erase(std::remove_if(s.pins.begin(), s.pins.end(),
                                        [e](const Pin& pin) {
                                            return pin.kind == e->kind && pin.name == e->name &&
                                                   pin.source == e->source;
                                        }),
                         s.pins.end());
        else
            s.pins.push_back({e->kind, e->name, e->source});
        savePins(s);
    }
    ImGui::SameLine();
    {
        const std::string key = CurrentReferenceKey();
        const bool onSession = SessionPinned("ref", key);
        if (ui::IconButton(ICON_FA_THUMBTACK, onSession ? "Unpin from the Session page" : "Pin to the Session page",
                           onSession))
            ToggleSessionPin("ref", key);
    }
    ImGui::SameLine();
    ui::CopyButton("copy_ref", dnd::referenceNoteText(*e), "Copy as markdown");
    if (e->kind == dnd::RefKind::Spell || e->kind == dnd::RefKind::Item) {
        ImGui::SameLine();
        ImGui::BeginDisabled(!CanPrintCards());
        if (ui::IconButton(ICON_FA_PRINT, "Print as a card (PDF)")) PrintCards({dnd::cardFromReference(*e)}, e->name);
        ImGui::EndDisabled();
    }
    if (HasAddTo(*e)) {
        const char* addLabel = ICON_FA_PLUS "  Add to...";
        ui::FlowSameLine(ImGui::CalcTextSize(addLabel).x + ImGui::GetStyle().FramePadding.x * 2);
        if (ImGui::SmallButton(addLabel)) ImGui::OpenPopup("add_to_menu");
        if (ImGui::BeginPopup("add_to_menu")) {
            DrawAddToItems(ctx, s, *e);
            ImGui::EndPopup();
        }
    }
    if (vaultStore().ready() && e->kind != dnd::RefKind::Monster) {
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_FILE_CIRCLE_PLUS "  Save as note")) SaveNote(*e);
    }
    ImGui::Separator();

    ImGui::BeginChild("##entry", ImVec2(0, 0));
    if (e->kind == dnd::RefKind::Monster) {
        if (const dnd::Monster* m = FindMonster(e->key()))
            DrawMonsterCard(ctx, *m, m->name);
        else
            ui::WrapText(p.textMuted, "Load the 5etools bestiary to see this monster.");
        ImGui::EndChild();
        return;
    }
    DrawReferenceEntry(ctx, *e);
    ImGui::EndChild();
}

} // namespace

void DrawReferencePage(ToolContext& ctx) {
    ReferencePageState& s = state();
    if (!s.pinsLoaded) loadPins(s);
    ReferenceStore& st = store();
    if (!st.ready()) {
        ui::EmptyState(ICON_FA_HOURGLASS_HALF, "Loading the reference data...");
        return;
    }
    const dnd::ReferenceData& data = *st.data;
    if (data.entries.empty()) {
        ui::EmptyState(ICON_FA_BOOK_OPEN,
                       "No 5etools data found. Run scripts/fetch_5etools.sh, then reload in Settings.");
        return;
    }
    if (const auto link = TakePendingReferenceLink()) show(s, *link);
    if (const auto place = TakePendingBookPlace()) showBook(s, BookMark{place->id, place->chapter, -1, place->header});

    // Category tabs: quick reference, the books, then the kinds (icons with the names on hover when the names
    // don't all fit).
    static const char* const kindIcons[dnd::kRefKindCount] = {
        ICON_FA_WAND_SPARKLES, ICON_FA_GEM,         ICON_FA_DRAGON,         ICON_FA_FACE_DIZZY,
        ICON_FA_VIRUS,         ICON_FA_HEART_PULSE, ICON_FA_PERSON_RUNNING, ICON_FA_SCALE_BALANCED,
        ICON_FA_PEOPLE_GROUP,  ICON_FA_HAT_WIZARD,  ICON_FA_MEDAL,          ICON_FA_SCROLL,
        ICON_FA_BOLT};
    static constexpr int kTabCount = dnd::kRefKindCount + 2; // static: lambdas use it without a capture (MSVC)
    auto tabKind = [](int t) {
        return t == 0               ? static_cast<int>(dnd::RefKind::QuickRef)
               : t == 1             ? kBooksTab
               : t == kTabCount - 1 ? kCollectionsTab
                                    : t - 2;
    };
    auto tabName = [](int k) {
        return std::string(k == kBooksTab         ? "Books"
                           : k == kCollectionsTab ? "Collections"
                                                  : dnd::refKindName(static_cast<dnd::RefKind>(k)));
    };
    std::vector<std::string> names;
    names.reserve(kTabCount);
    for (int t = 0; t < kTabCount; ++t) names.push_back(tabName(tabKind(t)));
    const bool iconsOnly = !ui::TabNamesFit(names);
    if (ImGui::BeginTabBar("##ref_kinds", ImGuiTabBarFlags_FittingPolicyMixed)) {
        for (int t = 0; t < kTabCount; ++t) {
            const int k = tabKind(t);
            const bool select = k == kBooksTab ? s.selectBooksTab : s.scrollToSelection && k == s.kind;
            const ImGuiTabItemFlags flags = select ? ImGuiTabItemFlags_SetSelected : 0;
            const std::string name = tabName(k);
            const char* icon = k == kBooksTab         ? ICON_FA_BOOK
                               : k == kCollectionsTab ? ICON_FA_LAYER_GROUP
                                                      : kindIcons[k];
            const std::string id = "kind" + std::to_string(k);
            const bool open =
                iconsOnly ? ui::TabItem(icon, name, id.c_str(), true, flags)
                          : ImGui::BeginTabItem(std::string(name).append("###").append(id).c_str(), nullptr, flags);
            if (open) {
                if (s.kind != k && !s.scrollToSelection && !s.selectBooksTab) {
                    s.kind = k;
                    s.query.clear();
                }
                ImGui::EndTabItem();
            }
        }
        s.selectBooksTab = false;
        ImGui::EndTabBar();
    }
    if (s.kind == kBooksTab) {
        if (ImGui::BeginTable("##ref", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("list", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 18);
            ImGui::TableSetupColumn("entry", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableNextColumn();
            ImGui::BeginChild("##ref_left", ImVec2(0, ImGui::GetContentRegionAvail().y));
            DrawBooksPanel(ctx);
            ImGui::EndChild();
            ImGui::TableNextColumn();
            ImGui::BeginChild("##ref_right", ImVec2(0, ImGui::GetContentRegionAvail().y));
            if (!s.history.empty()) {
                DrawHistoryButtons(s);
                ImGui::SameLine();
            }
            DrawBookReader(ctx);
            ImGui::EndChild();
            ImGui::EndTable();
        }
        DrawGiveDialog(s, data);
        DrawCollectionDialogs();
        return;
    }
    if (s.kind == kCollectionsTab) {
        if (ImGui::BeginTable("##ref", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("list", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 18);
            ImGui::TableSetupColumn("entry", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableNextColumn();
            ImGui::BeginChild("##ref_left", ImVec2(0, ImGui::GetContentRegionAvail().y));
            DrawCollectionsPanel(ctx);
            ImGui::EndChild();
            ImGui::TableNextColumn();
            ImGui::BeginChild("##ref_right", ImVec2(0, ImGui::GetContentRegionAvail().y));
            DrawCollectionView(ctx);
            ImGui::EndChild();
            ImGui::EndTable();
        }
        DrawCollectionDialogs();
        return;
    }
    if (ImGui::BeginTable("##ref", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("list", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 18);
        ImGui::TableSetupColumn("entry", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextColumn();
        ImGui::BeginChild("##ref_left", ImVec2(0, ImGui::GetContentRegionAvail().y));
        DrawSearchPanel(ctx, s, data);
        ImGui::EndChild();
        ImGui::TableNextColumn();
        ImGui::BeginChild("##ref_right", ImVec2(0, ImGui::GetContentRegionAvail().y));
        DrawViewer(ctx, s, data);
        ImGui::EndChild();
        ImGui::EndTable();
    }
    DrawGiveDialog(s, data);
    DrawCollectionDialogs();
}

bool ReferenceHas(const std::string& name) {
    ReferenceStore& st = store();
    return st.ready() && st.byName.count(dnd::toLower(dnd::trim(name))) > 0;
}

const dnd::ReferenceData* LoadedReference() {
    ReferenceStore& st = store();
    return st.ready() ? st.data.get() : nullptr;
}

const dnd::RefEntry* FindReferenceEntry(dnd::RefKind kind, const std::string& name, int edition) {
    ReferenceStore& st = store();
    if (!st.ready()) return nullptr;
    return st.data->find(kind, dnd::trim(name), "", edition == 2024);
}

void OpenReferenceByName(const std::string& name) {
    ReferenceStore& st = store();
    if (!st.ready()) return;
    const auto it = st.byName.find(dnd::toLower(dnd::trim(name)));
    if (it == st.byName.end()) return;
    const auto& e = st.data->entries[it->second];
    std::string tag = dnd::refKindSingular(e.kind);
    if (tag == "monster") tag = "creature";
    if (tag == "rule") tag = "variantrule";
    OpenReferenceLink(tag + ":" + e.name + "|"); // no book: the viewer picks the edition
}

void DrawReferenceEntry(ToolContext& ctx, const dnd::RefEntry& entry) {
    const Palette& p = palette();
    const dnd::RefEntry* e = &entry;
    {
        ScopedFont font(fonts().heading, 1.45f);
        ImGui::TextUnformatted(e->name.c_str());
    }
    ImGui::SameLine();
    if (dnd::homebrewTitle(e->source).empty())
        ui::Chip(
            (std::to_string(e->edition()) + " " + e->source + (e->page ? " p." + std::to_string(e->page) : "")).c_str(),
            e->edition() == 2024 ? p.info : p.textMuted);
    else
        ui::Chip(e->source.c_str(), p.textMuted);
    ui::HomebrewMark(e->source);
    if (e->reprinted) {
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "(reprinted in 2024)");
    }
    if (!e->subtitle.empty()) {
        ImGui::PushFont(fonts().italic ? fonts().italic : fonts().ui, 0.0f);
        ImGui::TextColored(p.textMuted, "%s", e->subtitle.c_str());
        ImGui::PopFont();
    }
    if (!e->facts.empty()) {
        ImGui::Spacing();
        for (const auto& [label, value] : e->facts) {
            ImGui::PushFont(fonts().bold ? fonts().bold : fonts().ui, 0.0f);
            ImGui::TextColored(p.danger, "%s", label.c_str());
            ImGui::PopFont();
            ImGui::SameLine();
            DrawTaggedText(ctx, value, e->name);
        }
    }
    ImGui::Separator();
    DrawEntryNodes(ctx, e->body, e->name);
}

void ReloadReference() { store().reload(); }

void ShowReferenceHoverCard(ToolContext& ctx, const std::string& link) {
    static bool drawing = false; // links inside the card don't open cards of their own
    if (drawing) return;
    const Palette& p = palette();
    const float fs = ImGui::GetFontSize();
    dnd::BookPlace place;
    if (dnd::parseBookLink(link, place)) {
        ui::ShowTooltip(
            ("Open " + place.id + (place.header.empty() ? "" : ": " + place.header) + " in the book reader").c_str());
        return;
    }
    const auto parsed = parseReferenceLink(link);
    ReferenceStore& st = store();
    const dnd::RefEntry* e = nullptr;
    if (parsed && st.ready())
        e = st.data->find(parsed->kind, parsed->name, parsed->source, settings().rulesEdition == 2024);
    const dnd::Monster* m = e && e->kind == dnd::RefKind::Monster ? FindMonster(e->key()) : nullptr;
    if (!e) {
        ui::ShowTooltip(("Open " + link.substr(link.find(':') + 1)).c_str());
        return;
    }
    drawing = true;
    // A fixed width, and at most 60% of the window tall (the rest is a click away).
    ImGui::SetNextWindowSizeConstraints(ImVec2(fs * 26, 0), ImVec2(fs * 26, ImGui::GetMainViewport()->Size.y * 0.6f));
    ui::BeginContainedTooltip();
    ImGui::TextColored(p.textMuted, "Click to open in the Reference");
    if (m)
        DrawMonsterCard(ctx, *m, m->name);
    else
        DrawReferenceEntry(ctx, *e);
    ImGui::EndTooltip();
    drawing = false;
}

std::vector<std::pair<std::string, std::string>> ReferenceLookups(const std::string& rawQuery, std::size_t limit) {
    std::vector<std::pair<std::string, std::string>> out;
    std::string query = dnd::trim(rawQuery);
    std::optional<dnd::RefKind> only;
    bool explicitRef = false;
    if (const auto colon = query.find(':'); colon != std::string::npos) {
        std::string prefix = dnd::toLower(dnd::trim(query.substr(0, colon)));
        // Short prefixes in the command palette (#456): s: spells, i: items, m: monsters.
        if (prefix == "s") prefix = "spell";
        if (prefix == "i") prefix = "item";
        if (prefix == "m") prefix = "monster";
        if (prefix == "ref" || prefix == "reference") {
            explicitRef = true;
        } else {
            for (int k = 0; k < dnd::kRefKindCount; ++k)
                if (prefix == dnd::refKindSingular(static_cast<dnd::RefKind>(k)) ||
                    prefix == dnd::toLower(dnd::refKindName(static_cast<dnd::RefKind>(k))))
                    only = static_cast<dnd::RefKind>(k);
            explicitRef = only.has_value();
        }
        if (explicitRef) query = dnd::trim(query.substr(colon + 1));
    }
    if (query.size() < (explicitRef ? 1u : 3u)) return out;
    ReferenceStore& st = store();
    if (!st.ready()) return out;
    // Exact names first, then names starting with the query, then anything containing it.
    std::vector<std::pair<int, const dnd::RefEntry*>> hits;
    for (const auto& e : st.data->entries) {
        if (only && e.kind != *only) continue;
        if (e.reprinted) continue; // one entry per name: the current version
        const std::string name = dnd::toLower(e.name), q = dnd::toLower(query);
        const int rank = name == q ? 0 : name.rfind(q, 0) == 0 ? 1 : name.find(q) != std::string::npos ? 2 : -1;
        if (rank >= 0) hits.emplace_back(rank, &e);
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [rank, e] : hits) {
        if (out.size() >= limit) break;
        std::string tag = dnd::refKindSingular(e->kind);
        if (tag == "monster") tag = "creature";
        if (tag == "rule") tag = "variantrule";
        out.emplace_back(std::string("Look up ") + e->name + "  (" + dnd::refKindSingular(e->kind) + ", " + e->source +
                             ")",
                         tag + ":" + e->name + "|" + e->source);
    }
    return out;
}

void DemoReference() { QueueReferenceLink("spell:Fireball|XPHB"); }

std::string CurrentReferenceKey() {
    const ReferencePageState& s = state();
    const HistoryItem* item = currentItem(s);
    if (!item || item->book) return "";
    const ReferenceLink& link = item->link;
    return std::to_string(static_cast<int>(link.kind)) + "|" + link.source + "|" + link.name;
}

void ShowReferenceKey(const std::string& key) {
    const auto a = key.find('|');
    const auto b = a == std::string::npos ? std::string::npos : key.find('|', a + 1);
    if (b == std::string::npos || key == CurrentReferenceKey()) return;
    ReferenceLink link;
    try {
        link.kind = static_cast<dnd::RefKind>(std::stoi(key.substr(0, a)));
    } catch (...) {
        return;
    }
    link.source = key.substr(a + 1, b - a - 1);
    link.name = key.substr(b + 1);
    show(state(), link);
}

std::string ReferenceKeyName(const std::string& key) {
    const auto a = key.find('|');
    const auto b = a == std::string::npos ? std::string::npos : key.find('|', a + 1);
    return b == std::string::npos ? key : key.substr(b + 1);
}

} // namespace MyApp

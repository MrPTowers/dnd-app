#include "core/campaign.h"
#include "core/clock.h"
#include "core/config.h"
#include "core/names.h"
#include "core/note.h"
#include "core/spells.h" // line-list load/save helpers
#include "core/statblock.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <ctime>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace MyApp {

namespace {
struct NamePageState {
    bool initialized = false;
    std::vector<dnd::NameTable> tables;
    std::vector<std::string> races; // from tables, plus "Invented" last
    int race = 0;                   // index into races
    int variant = -1;               // index into the race's variants, -1 = any
    int gender = 0;                 // dnd::NameGender
    int count = 6;
    std::vector<std::string> results;
    std::vector<std::string> favorites;
    std::string openNote; // vault note to open (set by the "already exists" button)
};

std::string favoritesPath() { return dnd::userFile("favorite_names.txt"); }

NamePageState& state() {
    static NamePageState s;
    if (!s.initialized) {
        s.initialized = true;
        s.tables = dnd::loadNameTables(dnd::assetPath("data/names.txt"));
        s.races = dnd::nameRaces(s.tables);
        s.races.emplace_back(ICON_FA_FEATHER_POINTED "  Invented");
        if (const auto it = std::find(s.races.begin(), s.races.end(), "Human"); it != s.races.end())
            s.race = static_cast<int>(it - s.races.begin());
        s.favorites = dnd::loadSpellList(favoritesPath()).value_or(std::vector<std::string>{});
    }
    return s;
}

bool isFavorite(const NamePageState& s, const std::string& name) {
    return std::find(s.favorites.begin(), s.favorites.end(), name) != s.favorites.end();
}

void toggleFavorite(NamePageState& s, const std::string& name) {
    const auto it = std::find(s.favorites.begin(), s.favorites.end(), name);
    if (it == s.favorites.end()) {
        s.favorites.push_back(name);
        Toast("Saved \"" + name + "\" to favourites", ToastKind::Success);
    } else {
        const auto index = it - s.favorites.begin();
        s.favorites.erase(it);
        OfferUndo("Removed \"" + name + "\" from favourites", [&s, name, index] {
            s.favorites.insert(s.favorites.begin() +
                                   std::min<std::ptrdiff_t>(index, static_cast<std::ptrdiff_t>(s.favorites.size())),
                               name);
            dnd::saveSpellList(favoritesPath(), s.favorites);
        });
    }
    dnd::saveSpellList(favoritesPath(), s.favorites);
}

bool inventedSelected(const NamePageState& s) { return s.race >= static_cast<int>(s.races.size()) - 1; }

// Variant names of the selected race (the race's own table isn't listed: it's part of "Any").
std::vector<std::string> variantNames(const NamePageState& s) {
    std::vector<std::string> out;
    if (inventedSelected(s)) return out;
    for (const dnd::NameTable* t : dnd::raceTables(s.tables, s.races[static_cast<std::size_t>(s.race)]))
        if (!t->variant.empty()) out.push_back(t->variant);
    return out;
}

std::string ancestryLabel(const NamePageState& s) {
    if (inventedSelected(s)) return "Invented";
    std::string label = s.races[static_cast<std::size_t>(s.race)];
    const auto variants = variantNames(s);
    if (s.variant >= 0 && s.variant < static_cast<int>(variants.size()))
        label += " (" + variants[static_cast<std::size_t>(s.variant)] + ")";
    return label;
}

void generate(ToolContext& ctx, NamePageState& s) {
    s.results.clear();
    const bool invented = inventedSelected(s);
    const auto variants = variantNames(s);
    const std::string race = invented ? "" : s.races[static_cast<std::size_t>(s.race)];
    const std::string variant = s.variant >= 0 && s.variant < static_cast<int>(variants.size())
                                    ? variants[static_cast<std::size_t>(s.variant)]
                                    : "";
    for (int i = 0; i < s.count; ++i) {
        std::string name;
        if (invented) {
            name = dnd::generateSyllableName(ctx.rng) + " " + dnd::generateSyllableName(ctx.rng);
        } else if (const dnd::NameTable* table = dnd::findNameTable(s.tables, race, variant, ctx.rng)) {
            // "Any variant" picks a variant per name, so a batch mixes their naming customs.
            name = dnd::generateName(*table, static_cast<dnd::NameGender>(s.gender), ctx.rng);
        }
        if (!name.empty()) s.results.push_back(std::move(name));
    }
    if (!s.results.empty())
        PushHistory("names", ICON_FA_SIGNATURE, "Names",
                    ancestryLabel(s) + ": " + s.results.front() +
                        (s.results.size() > 1 ? " and " + std::to_string(s.results.size() - 1) + " more" : ""));
}

std::string joinLines(const std::vector<std::string>& v) {
    std::string out;
    for (const auto& line : v) out += line + "\n";
    return out;
}

void DrawGenerator(ToolContext& ctx, NamePageState& s) {
    const Palette& p = palette();
    ui::SectionLabel("Ancestry");
    const float comboW = ImGui::GetFontSize() * 13;
    if (ui::SearchCombo("##race", s.races, &s.race, nullptr, comboW)) s.variant = -1;
    ui::Tooltip("Every race from the published books. Type to search.");
    if (const auto variants = variantNames(s); !variants.empty()) {
        ui::FlowSameLine(comboW);
        const std::string any = "Any " + s.races[static_cast<std::size_t>(s.race)];
        ui::SearchCombo("##variant", variants, &s.variant, any.c_str(), comboW);
        ui::Tooltip("Subrace, lineage or legacy. \"Any\" mixes them.");
    }
    if (s.tables.empty()) ui::WrapText(p.warning, "assets/data/names.txt not found - only invented names.");

    ImGui::Spacing();
    const bool invented = inventedSelected(s);
    ImGui::BeginDisabled(invented);
    ui::SectionLabel("Gender");
    const char* genders[] = {"Any", "Masculine", "Feminine"};
    ui::SegmentedControl("gender", genders, 3, &s.gender);
    ImGui::EndDisabled();
    ImGui::SameLine(0, 24);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ui::InputInt("How many", &s.count);
    s.count = std::clamp(s.count, 1, 30);

    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_FEATHER_POINTED "  Generate names", ImVec2(ImGui::GetFontSize() * 13, 0)))
        generate(ctx, s);
    if (!s.results.empty()) {
        ImGui::SameLine();
        if (ui::Button(ICON_FA_XMARK "  Clear")) s.results.clear();
    }
}

// ---- Vault: existing names and "Save as NPC note" ------------------------------------------

struct NpcNoteDialog {
    bool open = false;
    std::string name, folder, templatePath;
    std::vector<std::string> lines;                              // appended to the body
    std::vector<std::pair<std::string, std::string>> properties; // set in the frontmatter
};

NpcNoteDialog& npcDialog() {
    static NpcNoteDialog d;
    return d;
}

void OpenNpcDialog(const std::string& name, const std::vector<std::string>& lines = {},
                   const std::vector<std::pair<std::string, std::string>>& properties = {}) {
    const dnd::VaultIndex& vault = vaultStore().index();
    NpcNoteDialog& d = npcDialog();
    d.name = name;
    d.lines = lines;
    d.properties = properties;
    std::string at; // where they live
    for (const auto& [key, value] : properties)
        if (key == "location")
            if (const auto links = dnd::parseWikiLinks(value); !links.empty()) at = links.front().target;
    d.folder = LayoutFolder("npc", at);
    d.templatePath.clear();
    for (const auto& n : vault.notes()) // prefer the vault's NPC template
        if ((n.folder == "Templates" || n.folder.rfind("Templates/", 0) == 0) &&
            dnd::containsIgnoreCase(n.title, "npc"))
            d.templatePath = n.path;
    d.open = true;
}

void DrawNpcDialog(ToolContext& ctx) {
    NpcNoteDialog& d = npcDialog();
    VaultStore& store = vaultStore();
    if (d.open) {
        ImGui::OpenPopup("Save as NPC note");
        d.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Save as NPC note", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return;
    const dnd::VaultIndex& vault = store.index();
    const float w = ImGui::GetFontSize() * 18;
    ImGui::SetNextItemWidth(w);
    ImGui::InputText("Name", &d.name);
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("Folder", d.folder.empty() ? "(vault root)" : d.folder.c_str(),
                          ImGuiComboFlags_HeightLarge)) {
        for (const auto& f : vault.folders())
            if (ui::Selectable(f.c_str(), f == d.folder)) d.folder = f;
        ImGui::EndCombo();
    }
    ImGui::SetNextItemWidth(w);
    const std::string tplLabel =
        d.templatePath.empty() ? "Blank note" : std::filesystem::u8path(d.templatePath).stem().u8string();
    if (ImGui::BeginCombo("Template", tplLabel.c_str())) {
        if (ui::Selectable("Blank note", d.templatePath.empty())) d.templatePath.clear();
        for (const auto& n : vault.notes())
            if ((n.folder == "Templates" || n.folder.rfind("Templates/", 0) == 0) &&
                ui::Selectable(n.title.c_str(), n.path == d.templatePath))
                d.templatePath = n.path;
        ImGui::EndCombo();
    }
    const std::string title = dnd::safeNoteName(d.name);
    const std::string rel = (d.folder.empty() ? "" : d.folder + "/") + title + ".md";
    const bool exists = vault.resolve(title) != nullptr;
    if (exists)
        ImGui::TextColored(palette().warning, ICON_FA_TRIANGLE_EXCLAMATION "  A note called %s already exists.",
                           title.c_str());
    if (ui::DialogButtons("Create note",
                          !(dnd::trim(d.name).empty() || dnd::fileStamp(vault.absolutePath(rel)).exists))) {
        std::string text = "---\ntags:\n  - npc\n---\n# " + title + "\n";
        if (!d.templatePath.empty())
            if (const auto tpl = vault.text(d.templatePath)) text = dnd::applyTemplate(*tpl, title, dnd::todayDate());
        if (!d.properties.empty() || !d.lines.empty()) {
            dnd::Note note = dnd::Note::parse(text);
            for (const auto& [key, value] : d.properties)
                if (!value.empty()) note.set(key, value);
            if (!d.lines.empty()) {
                if (!note.body.empty() && note.body.back() != '\n') note.body += '\n';
                note.body += "\n## NPC details\n\n";
                for (const auto& l : d.lines) note.body += l + "\n";
            }
            text = note.serialize();
        }
        std::string error;
        if (dnd::writeFileAtomic(vault.absolutePath(rel), text, &error)) {
            store.refreshSoon();
            Toast(
                "Created " + rel, ToastKind::Success,
                [navigate = ctx.navigate, rel] {
                    SelectNoteForBrowser(rel);
                    navigate("notes");
                },
                "Open");
        } else {
            Toast("Couldn't create the note: " + error, ToastKind::Error);
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawResults(NamePageState& s) {
    if (s.results.empty()) {
        ui::EmptyState(ICON_FA_SIGNATURE, "Generated names will appear here.");
        return;
    }
    ui::SectionLabel("Results");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight());
    ui::CopyButton("copy_all", joinLines(s.results), "Copy all names");

    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float avail = ImGui::GetContentRegionAvail().x;
    const int columns = std::max(1, static_cast<int>(avail / (ImGui::GetFontSize() * 15)));
    const float cardW = (avail - spacing * (columns - 1)) / columns;
    const Palette& p = palette();
    // Room for the name left of the buttons; long names wrap to two lines (taller cards).
    const bool vaultReady = vaultStore().ready();
    // Each card's buttons: as wide as the widest group of them drawn (#312).
    const ImGuiID cardButtons = ui::MeasureKey("##name_buttons");
    const float buttonsW = ui::MeasuredWidth(cardButtons, ImGui::GetFrameHeight() * (vaultReady ? 3 : 2) +
                                                              spacing * (vaultReady ? 2 : 1)) +
                           10.0f;
    const float nameW = std::max(ImGui::GetFontSize() * 4, cardW - buttonsW - ImGui::GetStyle().WindowPadding.x * 2);
    bool wrap = false;
    {
        ScopedFont font(fonts().heading, 1.1f);
        for (const auto& name : s.results) wrap = wrap || ImGui::CalcTextSize(name.c_str()).x > nameW;
    }
    const float cardH = ImGui::GetFontSize() * (wrap ? 4.4f : 3.2f);
    for (std::size_t i = 0; i < s.results.size(); ++i) {
        if (i % static_cast<std::size_t>(columns) != 0) ImGui::SameLine();
        const std::string& name = s.results[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::Mix(p.surfaceRaised, p.border, 0.2f));
        ui::BeginPanel("##name", ImVec2(cardW, cardH), 0, ImGuiWindowFlags_NoScrollbar);
        ImGui::PopStyleColor();
        {
            ScopedFont font(fonts().heading, 1.1f);
            const ImVec2 size = ImGui::CalcTextSize(name.c_str(), nullptr, false, nameW);
            ImGui::SetCursorPosY((ImGui::GetWindowHeight() - size.y) * 0.5f);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + nameW);
            ImGui::TextUnformatted(name.c_str());
            ImGui::PopTextWrapPos();
        }
        const bool vault = vaultReady;
        const dnd::VaultNote* existing = vault ? vaultStore().index().resolve(name) : nullptr;
        ImGui::SameLine(ImGui::GetWindowWidth() - buttonsW);
        ImGui::SetCursorPosY((ImGui::GetWindowHeight() - ImGui::GetFrameHeight()) * 0.5f);
        ui::BeginMeasured();
        if (existing) {
            ImGui::PushStyleColor(ImGuiCol_Text, palette().warning);
            if (ui::IconButton(ICON_FA_TRIANGLE_EXCLAMATION,
                               ("Already in your vault: " + existing->path + " (click to open)").c_str()))
                s.openNote = existing->path;
            ImGui::PopStyleColor();
            ImGui::SameLine();
        } else if (vault) {
            if (ui::IconButton(ICON_FA_USER_PLUS, "Save as an NPC note in your vault")) OpenNpcDialog(name);
            ImGui::SameLine();
        }
        const bool fav = isFavorite(s, name);
        if (ui::IconButton(ICON_FA_STAR, fav ? "Remove from favourites" : "Save to favourites", fav))
            toggleFavorite(s, name);
        ImGui::SameLine();
        ui::CopyButton("copy", name);
        ui::EndMeasured(cardButtons);
        ui::EndPanel();
        ImGui::PopID();
    }
}

void DrawFavorites(NamePageState& s) {
    if (s.favorites.empty()) {
        ImGui::TextColored(palette().textMuted, "Star a name to keep it here.");
        return;
    }
    std::string toRemove;
    for (const auto& name : s.favorites) {
        ImGui::PushID(name.c_str());
        if (ui::IconButton(ICON_FA_XMARK, "Remove")) toRemove = name;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ui::Selectable(name.c_str());
        if (ImGui::IsItemClicked()) {
            ImGui::SetClipboardText(name.c_str());
            Toast("Copied \"" + name + "\"", ToastKind::Success);
        }
        ui::Tooltip("Click to copy");
        ImGui::PopID();
    }
    if (!toRemove.empty()) toggleFavorite(s, toRemove);
    ImGui::Spacing();
    ui::CopyButton("copy_favs", joinLines(s.favorites), "Copy all favourites");
}
} // namespace

void QuickGenerateNames(ToolContext& ctx) { generate(ctx, state()); }

void DrawNamePage(ToolContext& ctx) {
    NamePageState& s = state();
    DrawNpcNoteDialog(ctx);
    if (!s.openNote.empty()) {
        OpenNoteInBrowser(ctx, s.openNote);
        s.openNote.clear();
        return;
    }
    const float avail = ImGui::GetContentRegionAvail().x;
    const bool twoColumns = avail > ImGui::GetFontSize() * 44;
    const float sideWidth = ImGui::GetFontSize() * 15;

    ImGui::BeginGroup();
    if (twoColumns) ImGui::PushItemWidth(-1);
    ImGui::BeginChild("##names_main", ImVec2(twoColumns ? avail - sideWidth - ImGui::GetStyle().ItemSpacing.x : 0, 0),
                      ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("generator");
    DrawGenerator(ctx, s);
    ui::EndCard();
    ImGui::Spacing();
    ui::BeginCard("results");
    DrawResults(s);
    ui::EndCard();
    ImGui::EndChild();
    if (twoColumns) ImGui::PopItemWidth();
    ImGui::EndGroup();

    if (twoColumns) ImGui::SameLine();
    ImGui::BeginGroup();
    ui::BeginCard("favorites", "Favourites", ICON_FA_STAR);
    DrawFavorites(s);
    ui::EndCard();
    ImGui::EndGroup();
}

void OpenNpcNoteDialog(const std::string& name, const std::vector<std::string>& lines,
                       const std::vector<std::pair<std::string, std::string>>& properties) {
    OpenNpcDialog(name, lines, properties);
}

void DrawNpcNoteDialog(ToolContext& ctx) { DrawNpcDialog(ctx); }

} // namespace MyApp

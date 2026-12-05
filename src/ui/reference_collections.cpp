// Reference collections: named lists of entries kept in the world (<world>/DnD Toolbox/Collections.json),
// made with "Add to... > A collection" and the Reference's Collections tab, and shared with players' pages.

#include "core/cards.h"
#include "core/collections.h"
#include "core/cr_calc.h"
#include "core/reorganize.h" // detectWorldFolder
#include "core/storage.h"
#include "core/text.h"
#include "core/world_homebrew.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/monsters.h"
#include "ui/reference_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <map>

namespace MyApp {

namespace {

struct CollectionsState {
    std::string key; // vault root | world: reload when it changes
    std::string rel, abs;
    dnd::FileStamp stamp;
    double checked = 0.0;
    std::vector<dnd::Collection> list;
    std::string error;
    int version = 0; // bumped on every load and change (page JSON cache)

    std::string selected;     // the collection open in the tab
    std::string renameBuffer; // its name being edited
    std::string renameFor;    // ...for this id
    // "New collection..." from Add to: the entry to put in it, and the name typed.
    dnd::CollectionEntry pendingEntry;
    bool openNew = false;
    std::string newName;
    // The page JSON per character ("" = everyone's), for this version.
    std::map<std::string, std::string> pageJson;
    int pageVersion = -1;
    const void* pageData = nullptr;
};

CollectionsState& state() {
    static CollectionsState s;
    return s;
}

std::string worldFolder() {
    std::string world;
    if (campaigns().active() && dnd::worldFolderOfCampaign(campaigns().campaign->folder(), world)) return world;
    return vaultStore().ready() ? dnd::detectWorldFolder(vaultStore().index()) : "";
}

void load(CollectionsState& s) {
    ++s.version;
    s.error.clear();
    s.stamp = dnd::fileStamp(s.abs);
    s.list.clear();
    if (!s.stamp.exists) return;
    std::string error;
    s.list = dnd::parseCollections(dnd::readFile(s.abs).value_or(""), &error);
    if (!error.empty()) s.error = "Couldn't read " + s.rel + " (" + error + "). Saving will replace it.";
}

// Follows the vault and the world, and the file changing on disk (a sync).
void refresh(CollectionsState& s) {
    if (!vaultStore().ready()) {
        if (!s.key.empty()) {
            s.key.clear();
            s.list.clear();
            ++s.version;
        }
        return;
    }
    const std::string world = worldFolder();
    const std::string key = vaultStore().root() + "|" + world;
    if (key != s.key) {
        s.key = key;
        s.rel = dnd::collectionsPath(world);
        s.abs = vaultStore().index().absolutePath(s.rel);
        load(s);
        return;
    }
    const double now = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    if (now - s.checked < 2.0) return;
    s.checked = now;
    if (dnd::fileStamp(s.abs) != s.stamp) load(s);
}

bool save(CollectionsState& s) {
    ++s.version;
    if (s.abs.empty()) {
        Toast("Connect your Obsidian vault first: collections live in the world folder.", ToastKind::Error);
        return false;
    }
    std::string error;
    if (!dnd::writeFileAtomic(s.abs, dnd::collectionsJson(s.list), &error)) {
        Toast("Couldn't save " + s.rel + ": " + error, ToastKind::Error);
        return false;
    }
    s.stamp = dnd::fileStamp(s.abs);
    s.error.clear();
    return true;
}

dnd::Collection* find(CollectionsState& s, const std::string& id) {
    for (auto& c : s.list)
        if (c.id == id) return &c;
    return nullptr;
}

std::string tagFor(dnd::RefKind kind) {
    if (kind == dnd::RefKind::Monster) return "creature";
    if (kind == dnd::RefKind::Rule) return "variantrule";
    return dnd::refKindSingular(kind);
}

void addTo(CollectionsState& s, dnd::Collection& c, const dnd::CollectionEntry& e) {
    if (!c.add(e)) {
        Toast(e.name + " is already in " + c.name, ToastKind::Info);
        return;
    }
    if (save(s)) Toast("Added " + e.name + " to " + c.name, ToastKind::Success);
}

// An entry's text for the player page: markdown (a monster's stat block).
std::string entryText(const dnd::CollectionEntry& e) {
    const auto kind = dnd::refKindForTag(e.kind);
    if (!kind) return "";
    if (*kind == dnd::RefKind::Monster)
        if (const dnd::Monster* m = FindMonster(e.name + "|" + e.source))
            return dnd::statblockMarkdown(dnd::statblockFromMonster(*m));
    const dnd::ReferenceData* data = LoadedReference();
    const dnd::RefEntry* r = data ? data->find(*kind, e.name, e.source) : nullptr;
    if (!r) return "";
    std::string md;
    if (!r->subtitle.empty()) md += "*" + r->subtitle + "*\n\n";
    for (const auto& [label, value] : r->facts) md += "**" + label + ":** " + dnd::monsterPlainText(value) + "  \n";
    if (!r->facts.empty()) md += "\n";
    return md + dnd::nodesMarkdown(r->body, 3);
}

void drawNewDialog(CollectionsState& s) {
    if (std::exchange(s.openNew, false)) ImGui::OpenPopup("New collection");
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 22, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("New collection", nullptr,
                                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize))
        return;
    const Palette& p = palette();
    if (!s.pendingEntry.name.empty()) ui::WrapText(p.textMuted, "With " + s.pendingEntry.name + " in it.");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool enter =
        ImGui::InputTextWithHint("##name", "Name, e.g. Shop stock", &s.newName, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_PLUS "  Create") || enter) {
        dnd::Collection c;
        c.id = dnd::newCollectionId(s.list);
        c.name = dnd::uniqueCollectionName(s.list, s.newName);
        if (!s.pendingEntry.name.empty()) c.add(s.pendingEntry);
        s.list.push_back(c);
        if (save(s)) {
            s.selected = c.id;
            Toast(s.pendingEntry.name.empty() ? "Made the collection " + c.name
                                              : "Added " + s.pendingEntry.name + " to the new collection " + c.name,
                  ToastKind::Success);
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void startNew(CollectionsState& s, const dnd::CollectionEntry& entry) {
    s.pendingEntry = entry;
    s.newName.clear();
    s.openNew = true;
}

// "Share with": nobody, everyone, or some of the campaign's characters.
void drawSharing(CollectionsState& s, dnd::Collection& c) {
    const Palette& p = palette();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "Share with");
    ImGui::SameLine();
    const char* options[] = {"Nobody", "Everyone", "Some players"};
    int share = static_cast<int>(c.share);
    if (ui::SegmentedControl("share", options, 3, &share)) {
        c.share = static_cast<dnd::CollectionShare>(share);
        save(s);
    }
    if (c.share == dnd::CollectionShare::Nobody) {
        ui::WrapText(p.textMuted, "Only you see it. Share it to show it on players' pages (their Collections tab).");
        return;
    }
    if (c.share == dnd::CollectionShare::Everyone) {
        ui::WrapText(p.textMuted, "Every player sees it on their page, in the Collections tab.");
        return;
    }
    // The campaign's characters, plus names picked before that aren't in this campaign.
    std::vector<std::string> names = CampaignCharacterNames();
    for (const auto& n : c.sharedWith)
        if (std::none_of(names.begin(), names.end(),
                         [&n](const std::string& x) { return dnd::equalsIgnoreCase(x, n); }))
            names.push_back(n);
    if (names.empty()) ui::WrapText(p.textMuted, "The campaign has no characters yet.");
    for (std::size_t i = 0; i < names.size(); ++i) {
        const std::string& n = names[i];
        bool on = c.sharedWithCharacter(n);
        const float w =
            ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(n.c_str()).x;
        if (i > 0) ui::FlowSameLine(w);
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Checkbox(n.c_str(), &on)) {
            if (on)
                c.sharedWith.push_back(n);
            else
                c.sharedWith.erase(std::remove_if(c.sharedWith.begin(), c.sharedWith.end(),
                                                  [&n](const std::string& x) { return dnd::equalsIgnoreCase(x, n); }),
                                   c.sharedWith.end());
            save(s);
        }
        ImGui::PopID();
    }
}

} // namespace

bool CollectionsAvailable() { return vaultStore().ready(); }

void DrawAddToCollectionMenu(const dnd::RefEntry& e) {
    CollectionsState& s = state();
    refresh(s);
    if (!CollectionsAvailable()) return;
    const dnd::CollectionEntry entry{tagFor(e.kind), e.name, e.source};
    if (!ImGui::BeginMenu(ICON_FA_LAYER_GROUP "  A collection")) return;
    for (auto& c : s.list) {
        ImGui::PushID(c.id.c_str());
        const bool in = c.contains(entry);
        if (ImGui::MenuItem(c.name.c_str(), nullptr, in, !in)) addTo(s, c, entry);
        ImGui::PopID();
    }
    if (!s.list.empty()) ImGui::Separator();
    if (ImGui::MenuItem(ICON_FA_PLUS "  New collection...")) startNew(s, entry);
    ImGui::EndMenu();
}

void DrawCollectionsPanel(ToolContext&) {
    CollectionsState& s = state();
    refresh(s);
    const Palette& p = palette();
    if (!CollectionsAvailable()) {
        ui::WrapText(p.textMuted, "Connect your Obsidian vault (Settings) to make collections: they're saved in the "
                                  "world folder, for every campaign in it.");
        return;
    }
    if (ImGui::Button(ICON_FA_PLUS "  New collection", ImVec2(-FLT_MIN, 0))) startNew(s, {});
    if (!s.error.empty()) ui::WrapText(p.warning, s.error);
    ui::BeginPanel("##collections", ImVec2(0, 0));
    if (s.list.empty())
        ui::WrapText(p.textMuted, "No collections yet. Make one here, or use Add to... > A collection on any entry.");
    for (const auto& c : s.list) {
        ImGui::PushID(c.id.c_str());
        const std::string count =
            (c.share != dnd::CollectionShare::Nobody ? ICON_FA_SHARE_NODES " " : "") + std::to_string(c.entries.size());
        const float countWidth = ImGui::CalcTextSize(count.c_str()).x;
        const ImVec2 start = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##c", s.selected == c.id)) s.selected = c.id;
        const float right = ImGui::GetItemRectMax().x;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ui::ShowTooltip((c.name + "\n" + std::to_string(c.entries.size()) + " entries" +
                             (c.share == dnd::CollectionShare::Everyone ? ", shared with every player"
                              : c.share == dnd::CollectionShare::Some   ? ", shared with some players"
                                                                        : ""))
                                .c_str());
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ui::DrawFittedText(dl, start, right - countWidth - ImGui::GetStyle().ItemSpacing.x, ImGui::GetColorU32(p.text),
                           c.name.c_str());
        dl->AddText(ImVec2(right - countWidth, start.y), ImGui::GetColorU32(p.textMuted), count.c_str());
        ImGui::PopID();
    }
    ui::EndPanel();
}

void DrawCollectionView(ToolContext& ctx) {
    CollectionsState& s = state();
    refresh(s);
    const Palette& p = palette();
    dnd::Collection* c = find(s, s.selected);
    if (!c) {
        ui::EmptyState(ICON_FA_LAYER_GROUP,
                       "Pick a collection, or make one: named lists of spells, items, monsters "
                       "and rules (Shop stock, Dragon lair loot) that you can share with players.");
        return;
    }
    // The name (renamed when you leave the field) and Delete.
    if (s.renameFor != c->id) {
        s.renameFor = c->id;
        s.renameBuffer = c->name;
    }
    const float deleteWidth = ui::ButtonWidth(ICON_FA_TRASH "  Delete");
    ImGui::SetNextItemWidth(std::max(ImGui::GetFontSize() * 6,
                                     ImGui::GetContentRegionAvail().x - deleteWidth - ImGui::GetStyle().ItemSpacing.x));
    {
        ScopedFont font(fonts().heading, 1.2f);
        ImGui::InputText("##name", &s.renameBuffer);
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        const std::string name = dnd::trim(s.renameBuffer);
        if (!name.empty() && name != c->name) {
            c->name = name;
            save(s);
        }
        s.renameBuffer = c->name;
    }
    ImGui::SameLine();
    if (ui::DangerButton(ICON_FA_TRASH "  Delete")) {
        const std::string id = c->id, name = c->name;
        ui::RequestConfirm("Delete " + name + "?",
                           "The collection goes away for every campaign in the world, and from players' pages. The "
                           "entries themselves stay in the Reference.",
                           "Delete", [id] {
                               CollectionsState& st = state();
                               st.list.erase(std::remove_if(st.list.begin(), st.list.end(),
                                                            [&id](const dnd::Collection& x) { return x.id == id; }),
                                             st.list.end());
                               save(st);
                           });
    }
    drawSharing(s, *c);
    ImGui::Separator();

    // Spells and items as printable cards, like the Reference's own print button.
    std::vector<dnd::PrintCard> cards;
    if (const dnd::ReferenceData* data = LoadedReference())
        for (const auto& e : c->entries)
            if (e.kind == "spell" || e.kind == "item")
                if (const dnd::RefEntry* r = data->find(*dnd::refKindForTag(e.kind), e.name, e.source))
                    cards.push_back(dnd::cardFromReference(*r));
    ImGui::TextColored(p.textMuted, "%zu entries", c->entries.size());
    if (!cards.empty()) {
        ImGui::SameLine();
        ui::BeginRightAligned("print");
        ImGui::BeginDisabled(!CanPrintCards());
        if (ImGui::SmallButton(ICON_FA_PRINT "  Print cards")) PrintCards(cards, c->name);
        ImGui::EndDisabled();
        ui::Tooltip("The spells and items in it as printable cards (PDF)");
        ui::EndRightAligned();
    }
    ui::BeginPanel("##entries", ImVec2(0, 0));
    if (c->entries.empty())
        ui::WrapText(p.textMuted, "Empty. Add entries with Add to... > A collection on any Reference entry (or "
                                  "right-click one in a results list).");
    int remove = -1;
    for (std::size_t i = 0; i < c->entries.size(); ++i) {
        const auto& e = c->entries[i];
        ImGui::PushID(static_cast<int>(i));
        const std::string meta = dnd::collectionKindLabel(e.kind) + (e.source.empty() ? "" : ", " + e.source);
        const float removeWidth = ImGui::GetFrameHeight();
        const float metaWidth = ImGui::CalcTextSize(meta.c_str()).x;
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float rowWidth = ImGui::GetContentRegionAvail().x - removeWidth - ImGui::GetStyle().ItemSpacing.x;
        if (ImGui::Selectable("##e", false, 0, ImVec2(rowWidth, 0))) OpenReferenceLink(e.link());
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_NoSharedDelay))
            ShowReferenceHoverCard(ctx, e.link());
        const float right = ImGui::GetItemRectMax().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ui::DrawFittedText(dl, start, right - metaWidth - ImGui::GetStyle().ItemSpacing.x, ImGui::GetColorU32(p.text),
                           e.name.c_str());
        dl->AddText(ImVec2(right - metaWidth, start.y), ImGui::GetColorU32(p.textMuted), meta.c_str());
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##remove")) remove = static_cast<int>(i);
        ui::Tooltip(("Take " + e.name + " out of the collection").c_str());
        ImGui::PopID();
    }
    if (remove >= 0) {
        c->entries.erase(c->entries.begin() + remove);
        save(s);
    }
    ui::EndPanel();
}

void DrawCollectionDialogs() { drawNewDialog(state()); }

std::string CollectionsPageJson(const std::string& character) {
    CollectionsState& s = state();
    refresh(s);
    const void* data = LoadedReference(); // entries' text appears once the Reference has loaded
    if (s.pageVersion != s.version || s.pageData != data) {
        s.pageJson.clear();
        s.pageVersion = s.version;
        s.pageData = data;
    }
    auto it = s.pageJson.find(character);
    if (it == s.pageJson.end())
        it = s.pageJson.emplace(character, dnd::collectionsPageJson(s.list, character, entryText)).first;
    return it->second;
}

} // namespace MyApp

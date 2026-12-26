// Slabs: a library of TaleSpire builds kept in the vault, one note per slab, with search and a
// Copy slab button to paste into TaleSpire.

#include "core/campaign.h" // safeNoteName
#include "core/storage.h"
#include "core/talespire.h"
#include "core/text.h"
#include "core/vault.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct LoadedSlab {
    std::string path; // vault-relative note
    dnd::Slab slab;
};

struct SlabsState {
    int generation = -1;
    std::vector<LoadedSlab> slabs;
    std::string query;
    // Editor
    bool askEdit = false;
    std::string editPath; // "" = a new slab
    dnd::Slab draft;
    std::string tagsText;
    std::vector<std::string> images; // vault image attachments for the picker
    int imageIndex = -1;
};

SlabsState& state() {
    static SlabsState s;
    return s;
}

bool isImage(const std::string& path) {
    const std::string ext = dnd::toLower(std::filesystem::u8path(path).extension().u8string());
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp" || ext == ".gif" || ext == ".bmp";
}

void load(SlabsState& s) {
    if (!vaultStore().ready()) {
        s.slabs.clear();
        return;
    }
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.generation == WorldViewGeneration()) return;
    s.generation = WorldViewGeneration();
    s.slabs.clear();
    for (const dnd::VaultNote* note : index.withTag("dnd-toolbox/slab")) {
        if (!InShownWorld(note->path)) continue;
        const auto text = index.text(note->path);
        if (!text) continue;
        if (auto slab = dnd::parseSlabNote(*text, note->title)) s.slabs.push_back({note->path, std::move(*slab)});
    }
    std::sort(s.slabs.begin(), s.slabs.end(), [](const LoadedSlab& a, const LoadedSlab& b) {
        return dnd::toLower(a.slab.name) < dnd::toLower(b.slab.name);
    });
}

void openEditor(SlabsState& s, const std::string& path, const dnd::Slab& slab) {
    s.editPath = path;
    s.draft = slab;
    s.tagsText.clear();
    for (const auto& t : slab.tags) s.tagsText += (s.tagsText.empty() ? "" : ", ") + t;
    s.images.clear();
    for (const auto& rel : vaultStore().index().attachments())
        if (isImage(rel)) s.images.push_back(rel);
    const auto found = std::find(s.images.begin(), s.images.end(), slab.image);
    s.imageIndex = found == s.images.end() ? -1 : static_cast<int>(found - s.images.begin());
    s.askEdit = true;
}

void save(SlabsState& s) {
    dnd::Slab slab = s.draft;
    slab.name = dnd::trim(slab.name);
    slab.tags.clear();
    std::vector<std::string> parts(1);
    for (const char c : s.tagsText) {
        if (c == ',')
            parts.emplace_back();
        else
            parts.back() += c;
    }
    for (std::string tag : parts) {
        tag = dnd::trim(tag);
        std::replace(tag.begin(), tag.end(), ' ', '-');
        if (!tag.empty() && tag[0] == '#') tag.erase(0, 1);
        if (!tag.empty()) slab.tags.push_back(tag);
    }
    slab.image = s.imageIndex >= 0 && s.imageIndex < static_cast<int>(s.images.size())
                     ? s.images[static_cast<std::size_t>(s.imageIndex)]
                     : "";
    const dnd::VaultIndex& index = vaultStore().index();
    std::string rel = s.editPath;
    if (rel.empty()) {
        const std::string folder = LayoutFolder("slab");
        rel = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(slab.name) + ".md";
        if (dnd::fileStamp(index.absolutePath(rel)).exists) {
            Toast("A note called " + rel + " already exists: pick another name", ToastKind::Warning);
            return;
        }
    }
    if (!SaveOrToast(index.absolutePath(rel), dnd::slabNoteText(slab), "the slab")) {
        return;
    }
    Toast((s.editPath.empty() ? "Created " : "Saved ") + rel, ToastKind::Success);
    vaultStore().refreshSoon();
    ImGui::CloseCurrentPopup();
}

void DrawEditor(SlabsState& s) {
    if (s.askEdit) {
        ImGui::OpenPopup("Slab");
        s.askEdit = false;
    }
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Slab", nullptr, ImGuiWindowFlags_NoSavedSettings)) return;
    const float width = -FLT_MIN;
    ImGui::TextUnformatted("Name");
    ImGui::SetNextItemWidth(width);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##name", "The Rusty Anchor", &s.draft.name);
    ImGui::TextUnformatted("Tags");
    ImGui::SetNextItemWidth(width);
    ImGui::InputTextWithHint("##tags", "tavern, interior, harbour", &s.tagsText);
    ImGui::TextUnformatted("Description");
    ImGui::InputTextMultiline("##description", &s.draft.description,
                              ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 3.5f));
    ImGui::TextUnformatted("Preview image");
    ui::SearchCombo("##image", s.images, &s.imageIndex, "None", -FLT_MIN);
    ImGui::TextUnformatted("Slab code");
    ImGui::SameLine();
    ui::HelpMarker("In TaleSpire, select the build and copy it (Ctrl+C), then paste the text here.");
    ImGui::InputTextMultiline("##code", &s.draft.code, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 5.0f));
    ImGui::Spacing();
    const bool ready = !dnd::trim(s.draft.name).empty() && !dnd::trim(s.draft.code).empty();
    ImGui::BeginDisabled(!ready);
    if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK "  Save")) save(s);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void DrawSlabCard(SlabsState& s, const LoadedSlab& item, int index) {
    const Palette& p = palette();
    ImGui::PushID(index);
    const dnd::Slab& slab = item.slab;
    const float thumb = ImGui::GetFontSize() * 6.0f;
    ui::BeginCard("##slab");
    if (!slab.image.empty()) {
        const Texture tex = LoadTexture(vaultStore().index().absolutePath(slab.image));
        if (tex.valid()) {
            const float k = thumb / static_cast<float>(std::max(tex.width, tex.height));
            ImGui::Image(ImTextureRef(tex.id),
                         ImVec2(static_cast<float>(tex.width) * k, static_cast<float>(tex.height) * k));
            ImGui::SameLine();
        }
    }
    ImGui::BeginGroup();
    {
        ScopedFont font(fonts().heading, 1.15f);
        ImGui::TextUnformatted(slab.name.c_str());
    }
    for (std::size_t i = 0; i < slab.tags.size(); ++i) {
        if (i) ImGui::SameLine();
        ui::Chip(slab.tags[i].c_str(), p.info);
    }
    if (!slab.description.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(p.textMuted, "%s", slab.description.c_str());
        ImGui::PopTextWrapPos();
    }
    if (ui::PrimaryButton(ICON_FA_COPY "  Copy slab")) {
        ImGui::SetClipboardText(slab.code.c_str());
        Toast("Copied " + slab.name + ": paste it in TaleSpire (Ctrl+V)", ToastKind::Success);
    }
    ImGui::SameLine();
    if (ui::Button(ICON_FA_BOOK_OPEN "  Open note")) {
        ShowNotePath(item.path);
        RequestPage("notes");
    }
    ImGui::SameLine();
    if (ui::Button(ICON_FA_PEN "  Edit")) openEditor(s, item.path, slab);
    ImGui::EndGroup();
    ui::EndCard();
    ImGui::PopID();
}

} // namespace

const dnd::Slab* FindSlabForNote(const std::string& notePath) {
    SlabsState& s = state();
    load(s);
    if (!vaultStore().ready()) return nullptr;
    for (const auto& item : s.slabs)
        if (item.path == notePath) return &item.slab;
    // A note that links to a slab note (e.g. a town note linking its tavern build).
    const auto text = vaultStore().index().text(notePath);
    if (!text) return nullptr;
    for (const auto& link : dnd::parseWikiLinks(*text)) {
        const dnd::VaultNote* target = vaultStore().index().resolve(link.target, notePath);
        if (!target) continue;
        for (const auto& item : s.slabs)
            if (item.path == target->path) return &item.slab;
    }
    return nullptr;
}

void DrawSlabsPage(ToolContext& /*ctx*/) {
    SlabsState& s = state();
    if (!vaultStore().ready()) {
        ui::EmptyState(ICON_FA_CUBES, "Connect your vault to keep a library of TaleSpire slabs.");
        return;
    }
    load(s);
    const float button = ImGui::CalcTextSize(ICON_FA_PLUS "  New slab").x + ImGui::GetStyle().FramePadding.x * 2 +
                         ImGui::GetStyle().ItemSpacing.x;
    ui::SearchBox("##slab_search", s.query, "Search slabs: tavern, forest clearing, ship deck...",
                  ImGui::GetContentRegionAvail().x - button);
    ImGui::SameLine();
    if (ui::PrimaryButton(ICON_FA_PLUS "  New slab")) openEditor(s, "", dnd::Slab{});
    DrawAllWorldsSwitch(false);
    ImGui::Spacing();
    if (s.slabs.empty()) {
        if (ui::EmptyState(ICON_FA_CUBES,
                           "No slabs yet. Copy a build in TaleSpire and save it here, with tags and a preview image.",
                           "New slab"))
            openEditor(s, "", dnd::Slab{});
    } else {
        int shown = 0;
        for (std::size_t i = 0; i < s.slabs.size(); ++i) {
            if (!dnd::slabMatches(s.slabs[i].slab, s.query)) continue;
            DrawSlabCard(s, s.slabs[i], static_cast<int>(i));
            ++shown;
        }
        if (shown == 0) ImGui::TextColored(palette().textMuted, "No slab matches \"%s\".", s.query.c_str());
    }
    DrawEditor(s);
}

} // namespace MyApp

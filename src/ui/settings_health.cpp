// Settings > Vault health (#450): runs the vault check on demand, lists what it found by kind, and fixes the safe
// ones (missing properties, empty sections, a missing tag) with a backup of each note first.

#include "core/campaign.h"
#include "core/clock.h"
#include "core/storage.h"
#include "core/tag_index.h"
#include "core/vault_health.h"
#include "ui/fonts.h"
#include "ui/note_ids.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <cstdlib>
#include <filesystem>
#include <map>

namespace MyApp {

namespace {
struct HealthState {
    std::vector<dnd::HealthIssue> issues;
    std::map<std::string, std::string> renamed;                // links to notes that were renamed, put right
    std::map<std::string, std::vector<std::string>> sharedIds; // several notes with one ID
    bool checked = false;
    int checkedGeneration = -1;
    int fixedGeneration = -1; // the vault's when something was fixed: checked again once it's been read
    double fixedAt = 0.0;
};

HealthState& state() {
    static HealthState s;
    return s;
}

void runCheck(HealthState& s) {
    const dnd::VaultIndex& vault = vaultStore().index();
    s.issues = dnd::checkVaultHealth(vault);
    s.renamed = dnd::renamedLinks(vault, KnownVaultNotes());
    s.sharedIds = dnd::sharedNoteIds(vault, KnownVaultNotes());
    s.checked = true;
    s.checkedGeneration = vault.generation();
}

void checkAfterFix(HealthState& s) {
    s.checked = false;
    s.checkedGeneration = -2;
    s.fixedGeneration = vaultStore().index().generation();
    s.fixedAt = ImGui::GetTime();
}

void fixRenamed(HealthState& s) {
    MapMakerClose(); // its file may be one of them
    const dnd::VaultIndex& vault = vaultStore().index();
    const auto fresh = dnd::renamedLinks(vault, KnownVaultNotes());
    int done = 0;
    std::string failed, why;
    for (const auto& [path, text] : fresh) {
        const std::string file = vault.absolutePath(path);
        const auto old = dnd::readFile(file);
        if (!old) continue;
        std::string error;
        if (!dnd::writeFileAtomic(vault.absolutePath(std::string(dnd::kVaultBackupFolder) + "/Renamed (" +
                                                     dnd::todayDate() + ")/" + path),
                                  *old, &error) ||
            !dnd::writeFileAtomic(file, text, &error)) {
            failed = path;
            why = error;
            break;
        }
        ++done;
    }
    vaultStore().refreshSoon();
    if (!failed.empty())
        Toast("Couldn't update " + failed + ": " + why, ToastKind::Error);
    else
        Toast("Updated the links in " + std::to_string(done) + " file" + (done == 1 ? "" : "s") + " (backups in " +
                  dnd::kVaultBackupFolder + ")",
              ToastKind::Success);
    checkAfterFix(s);
}

void drawNoteIds(HealthState& s, bool open) {
    const Palette& p = palette();
    if (!s.renamed.empty()) {
        const std::string header = "Links to renamed notes (" + std::to_string(s.renamed.size()) + ")";
        if (open) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
        if (ImGui::CollapsingHeader(header.c_str())) {
            ui::WrapText(p.textMuted, "These still use the name a note had before you renamed or moved it outside the "
                                      "app. Updating keeps a backup of each file.");
            for (const auto& [path, text] : s.renamed) ui::FitText(path);
            if (ui::Button(ICON_FA_LINK "  Update the links")) {
                fixRenamed(s);
                return;
            }
        }
    }
    if (s.sharedIds.empty()) return;
    const std::string header = "Notes with the same ID (" + std::to_string(s.sharedIds.size()) + ")";
    if (open) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    if (!ImGui::CollapsingHeader(header.c_str())) return;
    ui::WrapText(p.textMuted, "One is a copy of the other. Pick the one your maps mean; the rest get a new ID.");
    std::string id, keep;
    for (const auto& [shared, paths] : s.sharedIds) {
        ImGui::PushID(shared.c_str());
        for (const auto& path : paths) {
            ImGui::PushID(path.c_str());
            if (ui::Button("This one")) id = shared, keep = path;
            ImGui::SameLine();
            ui::FitText(path);
            ImGui::PopID();
        }
        ImGui::PopID();
        ImGui::Spacing();
    }
    if (id.empty()) return;
    KeepNoteId(id, keep);
    s.sharedIds.erase(id);
}

// Backs the note up in the hidden backups folder, then writes the fix. False (with a toast) on failure.
bool fixIssue(const dnd::HealthIssue& issue) {
    const dnd::VaultIndex& vault = vaultStore().index();
    if (issue.kind == dnd::HealthKind::TagIndex) { // Tags.md gets the new tags, a suggested meaning each
        const std::string existing = vault.text(dnd::kTagIndexPath).value_or("");
        const std::string fixed = dnd::tagIndexText(existing, dnd::collectVaultTags(vault), true);
        std::string error;
        if (!existing.empty() && !dnd::writeFileAtomic(vault.absolutePath(std::string(dnd::kVaultBackupFolder) +
                                                                          "/Health/Tags (" + dnd::todayDate() + ").md"),
                                                       existing, &error)) {
            Toast("Couldn't back up Tags.md: " + error, ToastKind::Error);
            return false;
        }
        if (!dnd::writeFileAtomic(vault.absolutePath(dnd::kTagIndexPath), fixed, &error)) {
            Toast("Couldn't write Tags.md: " + error, ToastKind::Error);
            return false;
        }
        return true;
    }
    const auto text = vault.text(issue.path);
    const auto tpl = vault.text(issue.templatePath);
    if (!text || !tpl) return false;
    const std::string fixed =
        dnd::fixNoteHealth(*text, *tpl, issue.kind == dnd::HealthKind::MissingTag ? issue.tag : "");
    if (fixed == *text) return true;
    const std::filesystem::path rel = std::filesystem::u8path(issue.path);
    const std::string backup = std::string(dnd::kVaultBackupFolder) + "/Health/" + rel.parent_path().u8string() + "/" +
                               rel.stem().u8string() + " (" + dnd::todayDate() + ").md";
    std::string error;
    if (!dnd::writeFileAtomic(vault.absolutePath(backup), *text, &error) ||
        !dnd::writeFileAtomic(vault.absolutePath(issue.path), fixed, &error)) {
        Toast("Couldn't fix " + issue.path + ": " + error, ToastKind::Error);
        return false;
    }
    return true;
}

std::string detail(const dnd::HealthIssue& i) {
    std::string out;
    const auto join = [&out](const std::vector<std::string>& items) {
        for (const auto& m : items) out += (out.empty() ? "" : ", ") + m;
    };
    switch (i.kind) {
    case dnd::HealthKind::Template: join(i.missing); break;
    case dnd::HealthKind::MissingTag:
        out = "#" + i.tag;
        if (!i.missing.empty()) {
            out += "; ";
            std::string rest;
            for (const auto& m : i.missing) rest += (rest.empty() ? "" : ", ") + m;
            out += rest;
        }
        break;
    case dnd::HealthKind::BrokenLink:
        for (const auto& m : i.missing) out += (out.empty() ? "" : ", ") + ("[[" + m + "]]");
        break;
    case dnd::HealthKind::SameName:
        out = "also ";
        join(i.others);
        break;
    case dnd::HealthKind::TemplateText: join(i.missing); break;
    case dnd::HealthKind::TagIndex:
        for (const auto& m : i.missing) out += (out.empty() ? "#" : ", #") + m;
        break;
    }
    return out;
}

const char* hint(dnd::HealthKind kind) {
    switch (kind) {
    case dnd::HealthKind::Template:
        return "Typed notes (by their tag) missing properties or sections their template has. Fix adds them, empty.";
    case dnd::HealthKind::MissingTag:
        return "Notes in a folder where three in four notes are one type, without that type's tag. Fix adds the tag "
               "and the template's missing parts.";
    case dnd::HealthKind::BrokenLink:
        return "Links to notes or files that don't exist (yet). Obsidian makes the note when you click the link.";
    case dnd::HealthKind::SameName:
        return "Links to this name go to the closest note, which may not be the one you meant. Rename one in "
               "Obsidian (it updates the links).";
    case dnd::HealthKind::TemplateText:
        return "Template fields that were never filled in, e.g. a note made with the template plugin turned off.";
    case dnd::HealthKind::TagIndex:
        return "Tags that Tags.md, the vault's list of tags and what they mean, doesn't have yet. Fix adds them with "
               "a suggested meaning (or makes Tags.md at the vault's top); your meanings are never changed.";
    }
    return "";
}
} // namespace

void KeepTagIndexCounts() {
    // Tags.md's note counts follow the vault (#526): once per vault change, never adding tags (Vault health does).
    static int seen = -1;
    VaultStore& store = vaultStore();
    if (!store.ready() || store.busy()) return;
    const dnd::VaultIndex& vault = store.index();
    if (vault.generation() == seen) return;
    seen = vault.generation();
    if (!vault.find(dnd::kTagIndexPath)) return;
    const auto existing = vault.text(dnd::kTagIndexPath);
    if (!existing || existing->find("**Notes:**") == std::string::npos) return; // not one the app wrote
    const std::string updated = dnd::tagIndexText(*existing, dnd::collectVaultTags(vault), false);
    if (updated != *existing) {
        dnd::writeFileAtomic(vault.absolutePath(dnd::kTagIndexPath), updated, nullptr);
        store.refreshSoon();
    }
}

void DrawVaultHealth(ToolContext& ctx) {
    HealthState& s = state();
    const Palette& p = palette();
    if (!vaultStore().ready()) {
        ui::WrapText(p.textMuted, "Connect an Obsidian vault above to check it.");
        return;
    }
    static const bool autoRun = std::getenv("DND_HEALTH_CHECK") != nullptr; // screenshots
    if (autoRun && !s.checked && s.checkedGeneration == -1) runCheck(s);

    if (ui::PrimaryButton(s.checked ? ICON_FA_ROTATE "  Check again" : ICON_FA_STETHOSCOPE "  Check vault"))
        runCheck(s);
    ui::Tooltip("Looks through every note (not the Templates folder or the app's own DnD Toolbox folders)");
    int fixable = 0;
    for (const auto& i : s.issues) fixable += i.fixable() ? 1 : 0;
    if (fixable > 0) {
        const std::string label = ICON_FA_WAND_MAGIC_SPARKLES "  Fix all (" + std::to_string(fixable) + ")";
        ui::FlowSameLine(ui::ButtonWidth(label.c_str()));
        if (ui::Button(label.c_str())) {
            int done = 0;
            for (const auto& i : s.issues)
                if (i.fixable() && fixIssue(i)) ++done;
            vaultStore().refreshSoon();
            Toast("Fixed " + std::to_string(done) + " note" + (done == 1 ? "" : "s") + " (backups in " +
                      dnd::kVaultBackupFolder + "/Health)",
                  ToastKind::Success);
            checkAfterFix(s);
        }
        ui::Tooltip("Adds missing properties, empty sections and tags; each note is backed up first. Links and "
                    "same-name notes are only listed.");
    }
    if (!WorldHasNoteIds()) {
        const char* label = ICON_FA_TAG "  Give notes an ID...";
        ui::FlowSameLine(ui::ButtonWidth(label));
        if (ui::Button(label)) OpenNoteIdsWindow();
        ui::Tooltip("So that your maps still find a note after you rename or move it");
    }
    const bool read =
        vaultStore().index().generation() != s.fixedGeneration || ImGui::GetTime() - s.fixedAt > 10.0; // no change
    if (!s.checked && s.checkedGeneration == -2 && !vaultStore().busy() && read) runCheck(s);
    if (!s.checked) {
        ui::WrapText(p.textMuted,
                     "Finds typed notes that don't match their template, notes missing their folder's tag, broken "
                     "links, notes with the same name and template text left in a note. Only the safe fixes are "
                     "offered, and every note is backed up first.");
        return;
    }
    if (s.issues.empty() && s.renamed.empty() && s.sharedIds.empty()) {
        ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK "  Nothing to fix.");
        return;
    }
    if (s.checkedGeneration != vaultStore().index().generation())
        ui::WrapText(p.textMuted, "The vault changed since this check.");

    drawNoteIds(s, autoRun);
    for (int k = 0; k < dnd::kHealthKindCount; ++k) {
        const auto kind = static_cast<dnd::HealthKind>(k);
        int n = 0;
        for (const auto& i : s.issues) n += i.kind == kind ? 1 : 0;
        if (n == 0) continue;
        ImGui::PushID(k);
        const std::string header = std::string(dnd::healthKindName(kind)) + " (" + std::to_string(n) + ")";
        if (autoRun) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
        if (ImGui::CollapsingHeader(header.c_str())) {
            ui::WrapText(p.textMuted, hint(kind));
            if (ImGui::BeginTable("##issues", 3,
                                  ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                      ImGuiTableFlags_SizingFixedFit)) {
                const float noteWidth = ImGui::GetFontSize() * 12;
                ImGui::TableSetupColumn("Note", ImGuiTableColumnFlags_WidthFixed, noteWidth);
                ImGui::TableSetupColumn("What", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("##fix", ImGuiTableColumnFlags_WidthFixed, ui::ButtonWidth("Fix"));
                int row = 0;
                for (std::size_t idx = 0; idx < s.issues.size(); ++idx) {
                    const auto& i = s.issues[idx];
                    if (i.kind != kind) continue;
                    if (++row > 200) break; // keep long lists quick
                    ImGui::PushID(static_cast<int>(idx));
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    const std::string title = std::filesystem::u8path(i.path).stem().u8string();
                    if (ui::FitSelectable(title, false)) OpenNoteInBrowser(ctx, i.path);
                    ui::Tooltip(i.path.c_str());
                    ImGui::TableNextColumn();
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextColored(p.textMuted, "%s", detail(i).c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::TableNextColumn();
                    if (i.fixable() && ui::Button("Fix")) {
                        if (fixIssue(i)) {
                            vaultStore().refreshSoon();
                            Toast("Fixed " + title, ToastKind::Success);
                            s.issues.erase(s.issues.begin() + static_cast<std::ptrdiff_t>(idx));
                            ImGui::PopID();
                            break;
                        }
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (n > 200) ImGui::TextColored(p.textMuted, "...and %d more", n - 200);
        }
        ImGui::PopID();
    }
}

} // namespace MyApp

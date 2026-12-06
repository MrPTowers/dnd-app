// The sheet's DM tab: private DM notes (the "## DM notes" section of the character's PC note in the vault,
// so they can be read and edited in Obsidian too) and this character's handouts.

#include "ui/characters_page_internal.h"

#include "core/handout.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/markdown_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

namespace MyApp::chars {

namespace {
struct DmNotesEdit {
    std::string character; // being edited ("" = none)
    std::string text;
    std::string savedPath, savedText; // what was just written, shown until the vault index has it
};
DmNotesEdit& edit() {
    static DmNotesEdit e;
    return e;
}

// The PC note's path relative to the vault ("" when the character has none or it isn't found).
std::string pcNotePath(const dnd::Character& c) {
    if (c.pcNote.empty()) return "";
    for (const auto& ref : campaigns().pcNotes)
        if (ref.title == c.pcNote) return ref.relativePath;
    return "";
}
} // namespace

void DrawDmTab(SheetState& /*s*/, dnd::Character& c) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    DmNotesEdit& e = edit();
    ui::WrapText(p.textMuted, "Only you see this tab. Players never see the DM notes, even when the PC note itself "
                              "is revealed to them.");
    ImGui::Spacing();
    ui::SectionLabel("DM notes");
    const std::string rel = pcNotePath(c);
    if (rel.empty()) {
        ui::WrapText(p.textMuted,
                     c.pcNote.empty()
                         ? "DM notes are kept in the character's PC note in the vault. " + c.name + " has none yet."
                         : "The PC note [[" + c.pcNote + "]] isn't among the vault's notes tagged #pc.");
        if (ImGui::Button(ICON_FA_FILE_CIRCLE_PLUS "  Give them a PC note")) AskForPcNote(c.name);
    } else {
        const dnd::VaultIndex& vault = vaultStore().index();
        const std::string text = vault.text(rel).value_or("");
        std::string section = dnd::noteSection(text, dnd::kDmNotesHeading);
        if (e.savedPath == rel) { // just saved: the index catches up within a few seconds
            if (section == dnd::trim(e.savedText))
                e.savedPath.clear();
            else
                section = dnd::trim(e.savedText);
        }
        if (e.character == c.name) {
            ImGui::InputTextMultiline("##dm_notes", &e.text, ImVec2(-FLT_MIN, em * 12));
            if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK "  Save")) {
                const std::string path = vault.absolutePath(rel);
                const auto current = dnd::readFile(path);
                std::string error;
                if (!current) {
                    Toast("Couldn't read " + rel, ToastKind::Error);
                } else if (dnd::writeFileAtomic(path, dnd::withNoteSection(*current, dnd::kDmNotesHeading, e.text),
                                                &error)) {
                    e.savedPath = rel;
                    e.savedText = e.text;
                    e.character.clear();
                    vaultStore().refreshSoon();
                } else {
                    Toast("Couldn't save the DM notes: " + error, ToastKind::Error);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) e.character.clear();
        } else {
            if (section.empty()) {
                ImGui::TextColored(p.textMuted, "None yet.");
            } else {
                MarkdownContext md;
                md.vault = &vault;
                md.notePath = rel;
                RenderMarkdown(section, md);
            }
            if (ImGui::Button(ICON_FA_PEN "  Edit")) {
                e.character = c.name;
                e.text = section;
            }
            ImGui::SameLine();
            ui::FitTextColored(p.textMuted, "In " + rel + ", under \"## DM notes\"", ImGui::GetContentRegionAvail().x);
        }
    }
    ImGui::Spacing();
    ImGui::Spacing();
    ui::SectionLabel("Handouts");
    DrawCharacterHandouts(c.name);
}

} // namespace MyApp::chars

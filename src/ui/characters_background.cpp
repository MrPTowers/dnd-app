// Characters page: the Background and Notes tabs.

#include "ui/characters_page_internal.h"

#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <ctime>

namespace MyApp::chars {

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

} // namespace MyApp::chars

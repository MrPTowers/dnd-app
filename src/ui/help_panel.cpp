#include "ui/help_panel.h"

#include "core/help.h"
#include "core/text.h"
#include "ui/fonts.h"
#include "ui/markdown_view.h"
#include "ui/shell.h"
#include "ui/theme.h"
#include "ui/tour.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace MyApp {

namespace {

struct HelpState {
    bool open = false, window = false; // in its own window
    std::vector<std::string> back;     // where the reader was
    std::string at;                    // "vault" (without a heading); "" = the list of pages
    std::string scrollTo;              // a heading's anchor
    int settle = 0;                    // frames until the page's height is known
    std::string query;
    bool focus = false;
    std::string picture; // shown large
    bool enlarge = false;
};
HelpState& state() {
    static HelpState s;
    return s;
}

float panelWidth(float room) { return std::min(ImGui::GetFontSize() * 27, room); }
bool besidePage(float room) { return room - panelWidth(room) >= ImGui::GetFontSize() * 30; }

void show(const std::string& link, bool remember) {
    HelpState& s = state();
    const std::size_t hash = link.find('#');
    const std::string id = link.substr(0, hash);
    if (!id.empty() && !dnd::findHelp(id)) return;
    if (remember && id != s.at) s.back.push_back(s.at);
    s.at = id;
    s.scrollTo = hash == std::string::npos ? "" : link.substr(hash + 1);
    s.settle = 2;
    s.query.clear();
}

void drawContents() {
    if (ui::Button(ICON_FA_COMPASS "  Take the tour")) StartTour();
    ImGui::Spacing();
    std::string section;
    for (const dnd::HelpPage& p : dnd::helpPages()) {
        if (p.section != section) {
            section = p.section;
            ui::SectionLabel(section.c_str());
        }
        if (ui::FitSelectable(p.title + "##" + p.id)) show(p.id, true);
        ImGui::Dummy(ImVec2(0, Px(2)));
    }
}

void drawResults(const std::string& query) {
    const auto hits = dnd::searchHelp(query, 20);
    if (hits.empty()) {
        ui::EmptyState(ICON_FA_MAGNIFYING_GLASS, "Nothing in the help has all of these words.");
        return;
    }
    for (const auto& hit : hits) {
        if (ui::FitSelectable(hit.title + "##" + hit.link)) {
            show(hit.link, true);
            return;
        }
        if (!hit.text.empty()) ui::WrapText(palette().textMuted, hit.text.c_str());
        ImGui::Spacing();
    }
}

// A folder tree: the names, and what each is in a column beside them ("  Quests.md      the quest log").
void drawTree(const std::string& code) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize(), x = ImGui::GetCursorPosX(), width = ImGui::GetContentRegionAvail().x;
    std::istringstream in(code);
    for (std::string line; std::getline(in, line);) {
        const std::size_t indent = std::min(line.find_first_not_of(' '), line.size());
        const std::size_t gap = line.find("   ", indent);
        const std::string what = gap == std::string::npos ? "" : dnd::trim(line.substr(gap));
        const float y = ImGui::GetCursorPosY();
        const auto text = [&](float from, float to, const ImVec4& color, const std::string& words) {
            ImGui::SetCursorPos(ImVec2(x + from, y));
            ImGui::PushTextWrapPos(x + to);
            ImGui::TextColored(color, "%s", words.c_str());
            ImGui::PopTextWrapPos();
            return ImGui::GetCursorPosY();
        };
        const float end = text(static_cast<float>(indent) * em * 0.5f, what.empty() ? width : width * 0.48f, p.text,
                               line.substr(indent, gap == std::string::npos ? gap : gap - indent));
        if (!what.empty())
            if (const float other = text(width * 0.5f, width, p.textMuted, what); other < end) {
                ImGui::SetCursorPosY(end);
                ImGui::Dummy(ImVec2(0, 0));
            }
    }
}

void drawLargePicture() {
    HelpState& s = state();
    if (std::exchange(s.enlarge, false)) ImGui::OpenPopup("##help_picture");
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopup("##help_picture", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) return;
    if (const Texture tex = HelpTexture(s.picture); tex.valid()) {
        const float w = static_cast<float>(tex.width), h = static_cast<float>(tex.height);
        const float k = std::min({1.0f, vp->WorkSize.x * 0.9f / w, vp->WorkSize.y * 0.9f / h});
        ImGui::Image(ImTextureRef(tex.id), ImVec2(w * k, h * k));
        if (ImGui::IsItemClicked()) ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void drawPage(const dnd::HelpPage& page) {
    HelpState& s = state();
    {
        ScopedFont font(fonts().heading, 1.6f);
        ImGui::PushStyleColor(ImGuiCol_Text, palette().accent);
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(page.title.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }
    ImGui::Separator();
    ImGui::Spacing();
    std::vector<float> headings;
    MarkdownContext ctx;
    ctx.headingY = &headings;
    ctx.openLink = [](const std::string& address) {
        const std::size_t md = address.find(".md");
        if (md == std::string::npos || address.rfind("http", 0) == 0) return false;
        show(address.substr(0, md) + address.substr(md + 3), true);
        return true;
    };
    ctx.picture = [](const std::string& address) { return HelpTexture(address.substr(address.rfind('/') + 1)); };
    ctx.openPicture = [&s](const std::string& address) {
        s.picture = address.substr(address.rfind('/') + 1);
        s.enlarge = true;
    };
    ctx.customBlock = [](const std::string& language, const std::string& code) {
        if (language == "shortcuts")
            DrawShortcutTable();
        else if (language == "tree")
            drawTree(code);
        else
            return false;
        return true;
    };
    const std::string at = s.at;
    RenderMarkdown(page.text, ctx);
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize()));
    if (s.at != at || s.settle == 0) return; // a link went to another page
    if (--s.settle > 0) return;
    float y = 0;
    for (std::size_t i = 1; i < page.headings.size() && i <= headings.size(); ++i)
        if (page.headings[i].anchor == s.scrollTo) y = headings[i - 1];
    ImGui::SetScrollY(y);
}

void drawHelp(bool window) {
    HelpState& s = state();
    ImGui::BeginDisabled(s.back.empty());
    if (ui::IconButton(ICON_FA_ARROW_LEFT, "Back")) {
        const std::string last = s.back.back();
        s.back.pop_back();
        show(last, false);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_LIST, "All help pages", s.at.empty())) show("", true);
    ImGui::SameLine();
    const float tools = ImGui::GetFrameHeight() * 2 + ImGui::GetStyle().ItemSpacing.x * 2;
    if (std::exchange(s.focus, false)) ImGui::SetKeyboardFocusHere();
    ui::SearchBox("##help_search", s.query, "Search the help",
                  std::max(ImGui::GetFontSize() * 4, ImGui::GetContentRegionAvail().x - (window ? 0 : tools)));
    if (!window) {
        ImGui::SameLine();
        if (ui::IconButton(ICON_FA_UP_RIGHT_FROM_SQUARE, "Open in its own window")) s.window = true;
        ImGui::SameLine();
        if (ui::IconButton(ICON_FA_XMARK, "Close")) s.open = false;
    }
    ImGui::Spacing();
    // Each page (and the list) keeps to the top when it opens; a search doesn't scroll the page away.
    const std::string child = dnd::trim(s.query).empty() ? "##help_page_" + s.at : "##help_results";
    ImGui::BeginChild(child.c_str(), ImVec2(0, 0));
    ImGui::Indent(Px(3)); // letters that reach a little to the left stay whole
    const dnd::HelpPage* page = dnd::findHelp(s.at);
    if (!dnd::trim(s.query).empty())
        drawResults(s.query);
    else if (page)
        drawPage(*page);
    else
        drawContents();
    ImGui::Unindent(Px(3));
    ImGui::EndChild();
    drawLargePicture();
}

} // namespace

void OpenHelp(const std::string& link) {
    HelpState& s = state();
    if (!s.open) s.back.clear();
    show(link, s.open);
    s.open = true;
    s.focus = link.empty();
    if (!s.window) HistoryDrawerOpen() = false;
}

void ToggleHelpFor(const std::string& appPage) {
    HelpState& s = state();
    const std::string link = dnd::helpFor(appPage);
    if (s.open && s.at == link.substr(0, link.find('#')))
        s.open = false;
    else
        OpenHelp(link);
}

bool HelpOpen() { return state().open; }
void CloseHelp() { state().open = false; }

float HelpPanelWidth(float room) {
    const HelpState& s = state();
    return s.open && !s.window && besidePage(room) ? panelWidth(room) : 0.0f;
}

void DrawHelpPanel(float left, float top, float right, float bottom) {
    HelpState& s = state();
    if (!s.open) return;
    if (s.window) {
        const float em = ImGui::GetFontSize();
        ImGui::SetNextWindowSize(ImVec2(em * 34, em * 40), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(ICON_FA_CIRCLE_QUESTION "  Help###help_window", &s.window)) drawHelp(true);
        ImGui::End();
        if (!s.window) s.open = false; // its X closes the help
        return;
    }
    const Palette& p = palette();
    const float width = panelWidth(right - left);
    ImGui::SetNextWindowPos(ImVec2(right - width, top));
    ImGui::SetNextWindowSize(ImVec2(width, bottom - top));
    ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, p.surface);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 16));
    ImGui::Begin("##help_panel", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    drawHelp(false);
    ImGui::End();
}

} // namespace MyApp

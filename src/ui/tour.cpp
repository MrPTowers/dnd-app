#include "ui/tour.h"

#include "core/tour.h"
#include "ui/fonts.h"
#include "ui/help_panel.h"
#include "ui/shell.h"
#include "ui/shortcuts.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <optional>
#include <string>
#include <utility>

namespace MyApp {

namespace {
struct Stop {
    const char* target;
    const char* title;
    std::string (*text)();
};

const std::array<Stop, 8> kStops{{
    {"sidebar", "The pages",
     [] {
         return std::string("Everything is a page here. Play is for the table, World for your notes and world, and "
                            "Tools for the rest.");
     }},
    {"tonight", "Home",
     [] {
         return std::string("What you need during the session. This card has tonight's scenes and timer, and the "
                            "next ones the party's hit points and the dice. Further down you can pin the pages you "
                            "use most.");
     }},
    {"nav:session", "Plan a session",
     [] {
         return std::string("Write scenes with their encounter, music and loot. At the table you go through them one "
                            "by one.");
     }},
    {"nav:encounter", "Run a fight",
     [] {
         return std::string("Add monsters and the party, roll initiative, and keep track of hit points and "
                            "conditions.");
     }},
    {"nav:world", "Your world",
     [] {
         return std::string("Read and write your notes, and follow the calendar, weather and travel. Maps, under "
                            "Tools, draws worlds, cities and battle maps.");
     }},
    {"sharing", "Pages for your players",
     [] {
         return std::string("Players open their sheet, the initiative order and your handouts on their phones. The "
                            "Player View is for a TV or a second screen.");
     }},
    {"topbar", "Several things at once",
     [] {
         return std::string("Open a page in its own window or put several side by side. The Player View and the roll "
                            "history are here too.");
     }},
    {"help", "Find anything",
     [] {
         return "Press " + ShortcutLabel("palette") +
                " and type to find a page, note, character or rule. This button, or " + ShortcutLabel("help") +
                ", opens the help for the page you're on. The tour is in there too.";
     }},
}};
constexpr int kOffer = -1;

struct TourState {
    bool open = false, home = false;
    int stop = kOffer;
    int scroll = 0;                         // frames left to bring the stop's target into view
    std::optional<dnd::TourRect> now, last; // the target, while it's being drawn and as the last frame had it
    float height = 0;                       // the bubble's, last frame
};
TourState& st() {
    static TourState s;
    return s;
}

void go(int stop) {
    TourState& s = st();
    s.stop = stop;
    s.now.reset();
    s.last.reset();
    s.scroll = 3;
    s.height = 0;
}

void open(int stop) {
    st().open = st().home = true;
    CloseHelp();
    HistoryDrawerOpen() = false;
    go(stop);
}

// Dims everything but the target, and puts a ring around that.
void drawShade(const ImGuiViewport& vp, const std::optional<dnd::TourRect>& target) {
    const Palette& p = palette();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 dim = ImGui::GetColorU32(ImVec4(0, 0, 0, 0.6f));
    const ImVec2 a = vp.WorkPos, b(a.x + vp.WorkSize.x, a.y + vp.WorkSize.y);
    if (!target) {
        draw->AddRectFilled(a, b, dim);
        return;
    }
    const dnd::TourRect& t = *target;
    draw->AddRectFilled(a, ImVec2(b.x, t.y0), dim);
    draw->AddRectFilled(ImVec2(a.x, t.y0), ImVec2(t.x0, t.y1), dim);
    draw->AddRectFilled(ImVec2(t.x1, t.y0), ImVec2(b.x, t.y1), dim);
    draw->AddRectFilled(ImVec2(a.x, t.y1), b, dim);
    draw->AddRect(ImVec2(t.x0, t.y0), ImVec2(t.x1, t.y1), ImGui::GetColorU32(p.accent), Px(4), Px(2));
}

void drawOffer() {
    const Palette& p = palette();
    {
        ScopedFont font(fonts().heading, 1.4f);
        ui::WrapText(p.accent, "Shall we look around?");
    }
    ui::WrapText(p.text, "A short tour shows where things are, in " + std::to_string(kStops.size()) +
                             " stops. You can also start it later, from the help.");
    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_COMPASS "  Show me around") || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
        go(0);
        return;
    }
    ui::FlowSameLine(ui::ButtonWidth("Not now"));
    if (ui::Button("Not now")) st().open = false;
}

void drawStop(int at) {
    const Palette& p = palette();
    const Stop& stop = kStops[static_cast<std::size_t>(at)];
    const int count = static_cast<int>(kStops.size());
    const bool last = at + 1 == count;
    ui::FitTextColored(p.textMuted, std::to_string(at + 1) + " of " + std::to_string(count));
    {
        ScopedFont font(fonts().heading, 1.3f);
        ui::WrapText(p.accent, stop.title);
    }
    ui::WrapText(p.text, stop.text());
    ImGui::Spacing();
    int to = at;
    if (at > 0) {
        if (ui::Button(ICON_FA_ARROW_LEFT "  Back")) --to;
        ImGui::SameLine();
    }
    if (ui::PrimaryButton(last ? "Done" : "Next") || ImGui::IsKeyPressed(ImGuiKey_RightArrow) ||
        ImGui::IsKeyPressed(ImGuiKey_Enter, false))
        ++to;
    else if (at > 0 && ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
        --to;
    if (!last) {
        ui::FlowSameLine(ui::ButtonWidth("End the tour"));
        if (ui::Button("End the tour")) to = count;
    }
    if (to >= count)
        st().open = false;
    else if (to != at)
        go(to);
}
} // namespace

void OfferTour() { open(kOffer); }
void StartTour(int stop) { open(std::clamp(stop, 1, static_cast<int>(kStops.size())) - 1); }
bool TourOpen() { return st().open; }
bool TakeTourHome() { return std::exchange(st().home, false); }

void TourTarget(const char* name, const ImVec2& min, const ImVec2& max, bool scroll) {
    TourState& s = st();
    if (!s.open || s.stop < 0 || std::strcmp(kStops[static_cast<std::size_t>(s.stop)].target, name) != 0) return;
    if (scroll && s.scroll > 0) ImGui::SetScrollHereY(0.5f);
    if (!s.now)
        s.now = dnd::TourRect{min.x, min.y, max.x, max.y};
    else
        s.now = dnd::TourRect{std::min(s.now->x0, min.x), std::min(s.now->y0, min.y), std::max(s.now->x1, max.x),
                              std::max(s.now->y1, max.y)};
}

void DrawTour() {
    TourState& s = st();
    if (!s.open) return;
    if (s.scroll > 0) --s.scroll;
    s.last = std::exchange(s.now, std::nullopt);

    const ImGuiViewport& vp = *ImGui::GetMainViewport();
    const float em = ImGui::GetFontSize();
    const dnd::TourRect screen{vp.WorkPos.x, vp.WorkPos.y, vp.WorkPos.x + vp.WorkSize.x, vp.WorkPos.y + vp.WorkSize.y};
    if (s.last) { // a little room around it, and nothing off the screen
        dnd::TourRect& t = *s.last;
        const float room = Px(4);
        t = {std::max(screen.x0, t.x0 - room), std::max(screen.y0, t.y0 - room), std::min(screen.x1, t.x1 + room),
             std::min(screen.y1, t.y1 + room)};
        if (t.width() <= 0 || t.height() <= 0) s.last.reset();
    }

    ImGui::SetNextWindowPos(vp.WorkPos);
    ImGui::SetNextWindowSize(vp.WorkSize);
    ImGui::SetNextWindowViewport(vp.ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##tour", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar(2);
    if (ImGui::IsWindowAppearing()) ImGui::SetWindowFocus(); // over the page, and clicks stop here
    drawShade(vp, s.last);

    const float width = std::min(em * 24, vp.WorkSize.x - em * 2);
    const float height = s.height > 0 ? s.height : em * 11;
    ImVec2 at(screen.x0 + (vp.WorkSize.x - width) * 0.5f, screen.y0 + (vp.WorkSize.y - height) * 0.5f);
    if (s.last) {
        const dnd::TourRect r = dnd::placeTourBubble(*s.last, width, height, screen, em * 0.8f);
        at = ImVec2(r.x0, r.y0);
    }
    ImGui::SetCursorScreenPos(at);
    // Not seen until its size is known, so it doesn't jump.
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, s.height > 0 ? 1.0f : 0.0f);
    ui::BeginCard("bubble", nullptr, nullptr, 0.0f, width);
    if (s.stop < 0)
        drawOffer();
    else
        drawStop(s.stop);
    ui::EndCard();
    ImGui::PopStyleVar();
    s.height = ImGui::GetItemRectSize().y;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) s.open = false;
    ImGui::End();
}

} // namespace MyApp

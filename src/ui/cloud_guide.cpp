#include "ui/cloud_guide.h"

#include "ui/cloud_sync.h"
#include "ui/theme.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace MyApp {

namespace {

// A drawing of a web page, with the button to press marked. Coordinates are in font sizes from the page's corner.
struct Sketch {
    ImDrawList* draw;
    ImVec2 at;
    float em, width; // width in font sizes

    ImVec2 pt(float x, float y) const { return {at.x + x * em, at.y + y * em}; }
    void text(float x, float y, float right, const ImVec4& color, const char* words) const {
        ui::DrawFittedText(draw, pt(x, y), at.x + right * em, ImGui::GetColorU32(color), words);
    }
    void box(float x, float y, float w, float h, const ImVec4& fill, const ImVec4& line) const {
        draw->AddRectFilled(pt(x, y), pt(x + w, y + h), ImGui::GetColorU32(fill), Px(4));
        draw->AddRect(pt(x, y), pt(x + w, y + h), ImGui::GetColorU32(line), Px(4));
    }
    void field(float x, float y, float w, const char* words) const {
        const Palette& p = palette();
        box(x, y, w, 1.7f, p.surfaceSunken, p.border);
        text(x + 0.6f, y + 0.35f, x + w - 0.4f, p.textMuted, words);
    }
    // The one to press: filled, with a ring around it and the pointer on it.
    void press(float right, float y, const char* words) const {
        const Palette& p = palette();
        const float w = ImGui::CalcTextSize(words).x / em + 1.6f, x = right - w;
        box(x, y, w, 1.8f, p.accent, p.accent);
        draw->AddText(pt(x + 0.8f, y + 0.4f), ImGui::GetColorU32(p.onAccent), words);
        draw->AddRect(pt(x - 0.35f, y - 0.35f), pt(right + 0.35f, y + 2.15f), ImGui::GetColorU32(p.accent), Px(7),
                      Px(2));
        draw->AddText(pt(right - 0.5f, y + 1.2f), ImGui::GetColorU32(p.text), ICON_FA_ARROW_POINTER);
    }
    void plainButton(float right, float y, const char* words) const {
        const Palette& p = palette();
        const float w = ImGui::CalcTextSize(words).x / em + 1.6f;
        box(right - w, y, w, 1.8f, p.surfaceRaised, p.border);
        draw->AddText(pt(right - w + 0.8f, y + 0.4f), ImGui::GetColorU32(p.textMuted), words);
    }
};

void sketch(const char* address, float height, const std::function<void(const Sketch&)>& page) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize(), width = std::min(ImGui::GetContentRegionAvail().x, em * 34);
    const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + width, at.y + (height + 2) * em);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, end, ImGui::GetColorU32(p.background), Px(6));
    draw->AddRectFilled(at, ImVec2(end.x, at.y + 2 * em), ImGui::GetColorU32(p.surfaceSunken), Px(6),
                        ImDrawFlags_RoundCornersTop);
    for (int i = 0; i < 3; ++i)
        draw->AddCircleFilled(ImVec2(at.x + (0.9f + 0.9f * static_cast<float>(i)) * em, at.y + em), em * 0.25f,
                              ImGui::GetColorU32(p.border));
    ui::DrawFittedText(draw, ImVec2(at.x + 4 * em, at.y + 0.5f * em), end.x - 0.6f * em,
                       ImGui::GetColorU32(p.textMuted), address);
    draw->AddRect(at, end, ImGui::GetColorU32(p.border), Px(6));
    draw->PushClipRect(at, end, true);
    page({draw, ImVec2(at.x, at.y + 2 * em), em, width / em});
    draw->PopClipRect();
    ImGui::Dummy(ImVec2(width, end.y - at.y));
}

struct Page {
    const char* title;
    const char* text;
    const char* button; // opens `link` ("" = none)
    const char* link;
    const char* next;
    void (*picture)();
};

const char* kTokensPage = "https://dash.cloudflare.com/profile/api-tokens";

const std::vector<Page>& pages() {
    static const std::vector<Page> list{
        {"Make a free account",
         "Cloudflare keeps the pages online. Sign up with an email address and a password, and confirm the email they "
         "send. The free plan is plenty for a party, and it doesn't ask for a card. If you have an account, sign in.",
         "Open cloudflare.com", "https://dash.cloudflare.com/sign-up", "I have an account",
         [] {
             sketch("dash.cloudflare.com/sign-up", 9.6f, [](const Sketch& s) {
                 const Palette& p = palette();
                 const float x = std::max(1.0f, s.width * 0.5f - 8), right = std::min(s.width - 1, x + 16);
                 s.text(x, 0.9f, right, p.text, "Sign up");
                 s.field(x, 2.6f, right - x, "Email");
                 s.field(x, 4.8f, right - x, "Password");
                 s.press(right, 7.1f, "Sign up");
             });
         }},
        {"Start a token",
         "A token is a password made for one app. This one lets DnD Toolbox put the pages in your account. Open the "
         "page, and press Create Token.",
         "Open the API tokens page", kTokensPage, "Next",
         [] {
             sketch("dash.cloudflare.com/profile/api-tokens", 7.2f, [](const Sketch& s) {
                 const Palette& p = palette();
                 s.text(1.2f, 1.5f, s.width - 11, p.text, "API Tokens");
                 s.press(s.width - 1.5f, 1.2f, "Create Token");
                 s.box(1.2f, 4.4f, s.width - 2.7f, 1.9f, p.surface, p.border);
                 s.text(1.8f, 4.85f, s.width - 2, p.textMuted, "Token name");
             });
         }},
        {"Pick what it's for", "In the list of templates, find Edit Cloudflare Workers and press Use template.", "", "",
         "Next",
         [] {
             sketch("dash.cloudflare.com/profile/api-tokens", 9.4f, [](const Sketch& s) {
                 const Palette& p = palette();
                 s.text(1.2f, 0.6f, s.width - 1, p.text, "API token templates");
                 const char* rows[] = {"Edit zone DNS", "Edit Cloudflare Workers", "Read billing info"};
                 for (int i = 0; i < 3; ++i) {
                     const float y = 2.0f + 2.45f * static_cast<float>(i);
                     s.box(1.2f, y, s.width - 2.7f, 2.45f, p.surface, p.border);
                     s.text(1.8f, y + 0.7f, s.width - 10, i == 1 ? p.text : p.textMuted, rows[i]);
                     if (i != 1) s.plainButton(s.width - 2.1f, y + 0.33f, "Use template");
                 }
                 s.press(s.width - 2.1f, 4.78f, "Use template");
             });
         }},
        {"Say which account",
         "Under Account Resources choose your account, and under Zone Resources choose All zones. Leave the rest as it "
         "is. Then press Continue to summary, and on the next page Create Token.",
         "", "", "Next",
         [] {
             sketch("dash.cloudflare.com/profile/api-tokens", 10.2f, [](const Sketch& s) {
                 const Palette& p = palette();
                 const float half = s.width * 0.4f;
                 s.text(1.2f, 0.6f, s.width - 1, p.text, "Account Resources");
                 s.field(1.2f, 1.8f, half - 1.6f, "Include");
                 s.field(half, 1.8f, s.width - half - 1.5f, "Your account");
                 s.text(1.2f, 4.2f, s.width - 1, p.text, "Zone Resources");
                 s.field(1.2f, 5.4f, half - 1.6f, "Include");
                 s.field(half, 5.4f, s.width - half - 1.5f, "All zones");
                 s.press(s.width - 1.5f, 7.8f, "Continue to summary");
             });
         }},
        {"Copy it here", "Cloudflare shows the token only once. Press Copy there, paste it below and press Set up.", "",
         "", "",
         [] {
             sketch("dash.cloudflare.com/profile/api-tokens", 5.6f, [](const Sketch& s) {
                 const Palette& p = palette();
                 s.text(1.2f, 0.6f, s.width - 1, p.text, "Your token was created");
                 s.field(1.2f, 2.25f, s.width - 7.5f, "**************************************");
                 s.press(s.width - 1.5f, 2.2f, "Copy");
             });
         }},
    };
    return list;
}
} // namespace

void DrawCloudGuide(int& page) {
    const Palette& p = palette();
    const int count = static_cast<int>(pages().size());
    page = std::clamp(page, 0, count - 1);
    const Page& now = pages()[static_cast<std::size_t>(page)];
    ui::FitTextColored(p.accent, std::to_string(page + 1) + " of " + std::to_string(count) + ": " + now.title);
    ui::WrapText(p.text, now.text);
    ImGui::Spacing();
    ui::FitTextColored(p.textMuted, "What you'll see in the browser, more or less:");
    now.picture();
    ImGui::Spacing();
    if (page + 1 == count) {
        DrawCloudTokenField();
        DrawCloudProgress();
        ImGui::Spacing();
    }
    const bool opens = *now.button != '\0';
    const std::string open = std::string(ICON_FA_UP_RIGHT_FROM_SQUARE "  ") + now.button;
    if (opens) {
        if (ui::PrimaryButton(open.c_str())) OpenExternal(now.link);
        ui::Tooltip(now.link);
        ui::FlowSameLine(ui::ButtonWidth(now.next));
    }
    int go = page;
    if (*now.next != '\0') {
        if (opens ? ui::Button(now.next) : ui::PrimaryButton(now.next)) ++go;
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_ARROW_LEFT "  Back"));
    }
    if (ui::Button(page > 0 ? ICON_FA_ARROW_LEFT "  Back" : "Cancel")) --go;
    page = go;
}

} // namespace MyApp

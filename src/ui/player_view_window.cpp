// The Player View: a second window for a TV or monitor showing the initiative order with
// health descriptors, or a handout image. Controlled from the top bar.

#include "core/handout.h"
#include "core/lan_server.h"
#include "core/player_view.h"
#include "core/process.h"
#include "core/themes.h"
#include "ui/application.h"
#include "ui/campaign_store.h"
#include "ui/cloud_sync.h"
#include "ui/fonts.h"
#include "ui/internet_share.h"
#include "ui/markdown_view.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include "ui/file_picker.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <qrcodegen.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <set>

namespace MyApp {

namespace {

struct PlayerViewState {
    bool open = false;
    int monitor = -1; // -1 = window, else fullscreen on that monitor
    std::string handoutPath;
    std::string textTitle, text; // text handout (instead of an image)
    bool journeyShown = false;
    dnd::PlayerJourney journey;
    bool battleMapShown = false; // the Encounter page's open map
    FilePicker picker;
};

PlayerViewState& pv() {
    static PlayerViewState s;
    return s;
}

dnd::LanServer& lan() {
    static dnd::LanServer server;
    return server;
}

// The firewall rule is added on a worker thread: the admin prompt blocks until answered.
std::future<std::string>& firewallTask() {
    static std::future<std::string> task;
    return task;
}

// "Page doesn't load" help under the QR code, with the Windows firewall fix.
void DrawSharingHelp() {
    const Palette& p = palette();
    auto& task = firewallTask();
    if (task.valid() && task.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const std::string error = task.get();
        if (error.empty())
            Toast(ICON_FA_SHIELD_HALVED "  Allowed through Windows Firewall. Reload the page on the phone.",
                  ToastKind::Success);
        else
            Toast("Couldn't add the firewall rule: " + error, ToastKind::Error);
    }
#if defined(_WIN32)
    ImGui::BeginDisabled(task.valid());
    if (ui::Button(ICON_FA_SHIELD_HALVED "  Allow through Windows Firewall"))
        task = std::async(std::launch::async, [] { return dnd::allowThroughFirewall("DnD Toolbox (Player View)"); });
    ImGui::EndDisabled();
    ui::Tooltip("Adds an inbound firewall rule for this app on every network type (asks for admin rights once). "
                "Also removes the block rule Windows adds if its first prompt was cancelled.");
#endif
    if (ImGui::TreeNode(ICON_FA_CIRCLE_QUESTION "  Page doesn't load on the phone?")) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 22);
        const char* tips[] = {
#if defined(_WIN32)
            "Windows Firewall is the usual cause: use the button above, then reload the page.",
            "Set this network to Private in Windows Settings > Network & internet.",
#else
            "Allow the port shown in the address through your firewall (for example: sudo ufw allow 8650/tcp).",
#endif
            "The phone must be on the same network: not mobile data, and not a guest Wi-Fi.",
            "Some routers keep Wi-Fi devices away from wired ones (AP / client isolation). Turn it off in the "
            "router, or connect the computer by Wi-Fi.",
            "A VPN or virtual adapters (Hyper-V, WSL, VirtualBox) can make the address wrong: check ipconfig for "
            "the computer's real address and type it on the phone with the same port and code.",
        };
        for (const char* tip : tips) {
            ImGui::Bullet();
            ImGui::TextColored(p.textMuted, "%s", tip);
        }
        ImGui::PopTextWrapPos();
        ImGui::TreePop();
    }
}

// Draws the QR code for `text` (cached) as a white square with dark modules.
} // namespace

void DrawQrCode(const std::string& text, float size) {
    static std::string cachedText;
    static std::vector<bool> modules;
    static int count = 0;
    if (cachedText != text) {
        const auto qr = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
        count = qr.getSize();
        const auto n = static_cast<std::size_t>(count);
        modules.assign(n * n, false);
        for (int y = 0; y < count; ++y)
            for (int x = 0; x < count; ++x)
                modules[static_cast<std::size_t>(y) * n + static_cast<std::size_t>(x)] = qr.getModule(x, y);
        cachedText = text;
    }
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin, ImVec2(origin.x + size, origin.y + size), IM_COL32(255, 255, 255, 255), 6.0f);
    const float quiet = size * 0.06f;
    const float cell = (size - quiet * 2) / static_cast<float>(std::max(1, count));
    for (int y = 0; y < count; ++y)
        for (int x = 0; x < count; ++x)
            if (modules[static_cast<std::size_t>(y) * static_cast<std::size_t>(count) + static_cast<std::size_t>(x)]) {
                const ImVec2 a(origin.x + quiet + static_cast<float>(x) * cell,
                               origin.y + quiet + static_cast<float>(y) * cell);
                dl->AddRectFilled(a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f), IM_COL32(0, 0, 0, 255));
            }
    ImGui::Dummy(ImVec2(size, size));
}

namespace {

bool ownWindows() { return (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) != 0; }

ImVec4 healthColor(int level) {
    const Palette& p = palette();
    switch (level) {
    case 0: return p.success;
    case 1: return ui::Mix(p.success, p.warning, 0.5f);
    case 2: return p.warning;
    case 3: return p.danger;
    default: return p.textMuted;
    }
}

void centeredText(const std::string& text, const ImVec4& color) {
    const float width = ImGui::CalcTextSize(text.c_str()).x;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), (ImGui::GetWindowWidth() - width) * 0.5f));
    ImGui::TextColored(color, "%s", text.c_str());
}

void drawTextHandout(const dnd::PlayerView& view, float scale) {
    {
        ScopedFont font(fonts().heading, 1.6f * scale);
        centeredText(view.handoutTitle, palette().text);
    }
    ImGui::Spacing();
    ImGui::BeginChild("##handout_text", ImVec2(0, 0), ImGuiChildFlags_None);
    {
        ScopedFont font(nullptr, 1.15f * scale);
        MarkdownContext md; // no vault: links were made plain text
        RenderMarkdown(view.handoutText, md);
    }
    ImGui::EndChild();
}

void drawHandout(const dnd::PlayerView& view, float scale) {
    if (!view.handoutText.empty()) {
        drawTextHandout(view, scale);
        return;
    }
    const Texture tex = LoadTexture(pv().handoutPath);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float captionHeight = ImGui::GetFontSize() * 1.6f * scale + ImGui::GetStyle().ItemSpacing.y;
    if (!tex.valid()) {
        centeredText("The image couldn't be shown", palette().textMuted);
        return;
    }
    const float maxW = avail.x, maxH = std::max(10.0f, avail.y - captionHeight);
    const float k = std::min(maxW / static_cast<float>(tex.width), maxH / static_cast<float>(tex.height));
    const ImVec2 size(static_cast<float>(tex.width) * k, static_cast<float>(tex.height) * k);
    ImGui::SetCursorPos(
        ImVec2(ImGui::GetCursorPosX() + (maxW - size.x) * 0.5f, ImGui::GetCursorPosY() + (maxH - size.y) * 0.5f));
    ImGui::Image(ImTextureRef(tex.id), size);
    ScopedFont font(fonts().heading, 1.4f * scale);
    centeredText(view.handoutTitle, palette().text);
}

// A map image fitted in the area below the cursor: the wheel zooms (around the mouse), dragging moves it and a
// double-click fits it again. Each `key` (image) starts fitted. Returns the image's rectangle on screen and
// pushes a clip rectangle for the area (pop it after drawing).
struct MapPlacement {
    ImVec2 origin, size; // the image on screen
};
MapPlacement placeMap(const char* id, const std::string& key, ImVec2 image, float maxW, float maxH) {
    struct View {
        float zoom = 1.0f;
        ImVec2 pan{0, 0}; // from the centred position, in pixels
    };
    static std::map<std::string, View> views;
    static std::map<std::string, std::string> shown; // id -> key
    View& v = views[id];
    if (shown[id] != key) {
        shown[id] = key;
        v = View{};
    }
    const float k = std::min(maxW / std::max(1.0f, image.x), maxH / std::max(1.0f, image.y));
    const ImVec2 area = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(maxW, maxH));
    const ImVec2 centre(area.x + maxW * 0.5f, area.y + maxH * 0.5f);
    if (ImGui::IsItemHovered()) {
        const float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) {
            const float next = std::clamp(v.zoom * std::pow(1.2f, wheel), 1.0f, 8.0f);
            const ImVec2 m = ImGui::GetMousePos();
            const ImVec2 c(centre.x + v.pan.x, centre.y + v.pan.y); // the image's centre on screen
            v.pan =
                ImVec2(m.x - centre.x - (m.x - c.x) * (next / v.zoom), m.y - centre.y - (m.y - c.y) * (next / v.zoom));
            v.zoom = next;
        }
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) v = View{};
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
        const ImVec2 d = ImGui::GetIO().MouseDelta;
        v.pan = ImVec2(v.pan.x + d.x, v.pan.y + d.y);
    }
    const ImVec2 size(image.x * k * v.zoom, image.y * k * v.zoom);
    // Keep the map covering the area (or centred where it's smaller).
    const float roomX = std::max(0.0f, (size.x - maxW) * 0.5f), roomY = std::max(0.0f, (size.y - maxH) * 0.5f);
    v.pan = ImVec2(std::clamp(v.pan.x, -roomX, roomX), std::clamp(v.pan.y, -roomY, roomY));
    if (ImGui::IsItemHovered() || ImGui::IsItemActive())
        ImGui::SetMouseCursor(ImGui::IsItemActive() ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Hand);
    ImGui::GetWindowDrawList()->PushClipRect(area, ImVec2(area.x + maxW, area.y + maxH), true);
    return {ImVec2(centre.x + v.pan.x - size.x * 0.5f, centre.y + v.pan.y - size.y * 0.5f), size};
}

// The journey map: the image, the path travelled so far and the party marker.
void drawJourney(const dnd::PlayerView& view, float scale) {
    const Texture tex = LoadTexture(view.journey.imagePath);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float captionHeight = ImGui::GetFontSize() * 1.6f * scale + ImGui::GetStyle().ItemSpacing.y;
    if (!tex.valid()) {
        centeredText("The map couldn't be shown", palette().textMuted);
        return;
    }
    const MapPlacement place = placeMap("##journey_map", view.journey.imagePath,
                                        ImVec2(static_cast<float>(tex.width), static_cast<float>(tex.height)), avail.x,
                                        std::max(10.0f, avail.y - captionHeight));
    const ImVec2 origin = place.origin, size = place.size;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddImage(ImTextureRef(tex.id), origin, ImVec2(origin.x + size.x, origin.y + size.y));
    auto at = [&](double x, double y) {
        return ImVec2(origin.x + static_cast<float>(x) * size.x, origin.y + static_cast<float>(y) * size.y);
    };
    const ImU32 green = ImGui::GetColorU32(palette().success);
    const ImU32 black = ImGui::GetColorU32(ImVec4(0, 0, 0, 0.8f));
    for (std::size_t i = 1; i < view.journey.path.size(); ++i) {
        const ImVec2 a = at(view.journey.path[i - 1].first, view.journey.path[i - 1].second);
        const ImVec2 b = at(view.journey.path[i].first, view.journey.path[i].second);
        dl->AddLine(a, b, black, 7.0f * scale);
        dl->AddLine(a, b, green, 4.0f * scale);
    }
    const ImVec2 party = at(view.journey.partyX, view.journey.partyY);
    dl->AddCircleFilled(party, 11.0f * scale, black);
    dl->AddCircleFilled(party, 8.0f * scale, green);
    dl->PopClipRect();
    ScopedFont font(fonts().heading, 1.4f * scale);
    centeredText(view.journey.title, palette().text);
}

// The battle map: the image (or a plain board), the grid, solid fog and the tokens players may see, with a
// ring in their health word's colour. During combat a line above says whose turn it is.
void drawBattleMap(const dnd::PlayerView& view, float scale) {
    const Palette& p = palette();
    const dnd::PlayerBattleMap& m = view.battleMap;
    if (view.combat) {
        ScopedFont font(fonts().heading, 1.6f * scale);
        const std::string line = "Round " + std::to_string(view.round) +
                                 (view.current.empty() ? "" : ": " + view.current + "'s turn") +
                                 (view.upNext.empty() ? "" : "   (up next: " + view.upNext + ")");
        const float width = ImGui::GetContentRegionAvail().x;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float textW = std::min(width, ImGui::CalcTextSize(line.c_str()).x);
        ui::DrawFittedText(ImGui::GetWindowDrawList(), ImVec2(at.x + (width - textW) * 0.5f, at.y), at.x + width,
                           ImGui::GetColorU32(p.accent), line.c_str());
        ImGui::Dummy(ImVec2(width, ImGui::GetFontSize()));
        ImGui::Spacing();
    }
    const Texture tex = LoadTexture(m.imagePath);
    if (!tex.valid() || m.width <= 0 || m.height <= 0) {
        centeredText("The battle map couldn't be shown", p.textMuted);
        return;
    }
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const MapPlacement place =
        placeMap("##battle_map", m.name + "|" + m.imagePath,
                 ImVec2(static_cast<float>(m.width), static_cast<float>(m.height)), avail.x, std::max(10.0f, avail.y));
    const ImVec2 origin = place.origin, size = place.size;
    const float k = size.x / static_cast<float>(m.width);
    const auto at = [&](double x, double y) {
        return ImVec2(origin.x + static_cast<float>(x) * k, origin.y + static_cast<float>(y) * k);
    };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    dl->AddImage(ImTextureRef(tex.id), origin, end);
    const double c = std::max(4.0, m.cell);
    for (double x = m.offsetX; x <= m.width; x += c) dl->AddLine(at(x, 0), at(x, m.height), IM_COL32(0, 0, 0, 90));
    for (double y = m.offsetY; y <= m.height; y += c) dl->AddLine(at(0, y), at(m.width, y), IM_COL32(0, 0, 0, 90));
    if (m.sight) { // line of sight (#504): the explored but out of sight darker, the unknown solid
        const std::set<std::pair<int, int>> known(m.revealed.begin(), m.revealed.end());
        dnd::BattleMap grid;
        grid.cell = c;
        grid.offsetX = m.offsetX;
        grid.offsetY = m.offsetY;
        const auto [c0, r0] = grid.cellAt(0, 0);
        const auto [c1, r1] = grid.cellAt(m.width - 1, m.height - 1);
        const ImU32 fog = ImGui::GetColorU32(p.background);
        for (int col = c0; col <= c1; ++col)
            for (int row = r0; row <= r1; ++row) {
                const std::size_t i = static_cast<std::size_t>(row - m.r0) * static_cast<std::size_t>(m.cols) +
                                      static_cast<std::size_t>(col - m.c0);
                const char seen =
                    col >= m.c0 && col < m.c0 + m.cols && row >= m.r0 && i < m.seen.size() ? m.seen[i] : '0';
                const ImU32 shade = seen == '0'   ? (known.count({col, row}) ? IM_COL32(0, 0, 0, 175) : fog)
                                    : seen == '1' ? IM_COL32(40, 40, 50, 150) // darkvision: grey
                                    : seen == '2' ? IM_COL32(0, 0, 15, 80)    // dim light
                                                  : 0;
                if (!shade) continue;
                const auto [x, y] = grid.cellOrigin(col, row);
                dl->AddRectFilled(at(std::max(0.0, x), std::max(0.0, y)),
                                  ImVec2(at(std::min<double>(m.width, x + c), 0).x + 0.5f,
                                         at(0, std::min<double>(m.height, y + c)).y + 0.5f),
                                  shade);
            }
    } else if (m.fog) { // solid: players see only the revealed cells
        dnd::BattleMap grid;
        grid.cell = c;
        grid.offsetX = m.offsetX;
        grid.offsetY = m.offsetY;
        const auto [c0, r0] = grid.cellAt(0, 0);
        const auto [c1, r1] = grid.cellAt(m.width - 1, m.height - 1);
        const std::set<std::pair<int, int>> open(m.revealed.begin(), m.revealed.end());
        const ImU32 fog = ImGui::GetColorU32(p.background);
        for (int col = c0; col <= c1; ++col)
            for (int row = r0; row <= r1; ++row) {
                if (open.count({col, row})) continue;
                const auto [x, y] = grid.cellOrigin(col, row);
                // A little over the edge so neighbouring cells leave no seams.
                dl->AddRectFilled(at(std::max(0.0, x), std::max(0.0, y)),
                                  ImVec2(at(std::min<double>(m.width, x + c), 0).x + 0.5f,
                                         at(0, std::min<double>(m.height, y + c)).y + 0.5f),
                                  fog);
            }
    }
    for (const auto& d : m.doors) { // drawn doors (the picture may not show them)
        const ImVec2 a = at(m.offsetX + d.x1 * c, m.offsetY + d.y1 * c),
                     b = at(m.offsetX + d.x2 * c, m.offsetY + d.y2 * c);
        if (d.open) {
            dl->AddCircleFilled(a, static_cast<float>(c * 0.08) * k, IM_COL32(230, 200, 140, 255));
            dl->AddCircleFilled(b, static_cast<float>(c * 0.08) * k, IM_COL32(230, 200, 140, 255));
        } else {
            dl->AddLine(a, b, IM_COL32(30, 22, 14, 255), static_cast<float>(c * 0.16) * k);
            dl->AddLine(a, b, IM_COL32(230, 200, 140, 255), static_cast<float>(c * 0.06) * k);
        }
    }
    for (const auto& t : m.tokens) {
        if (t.free) { // a free token (#515): an octagon in its color, or its picture, over its size
            const ImVec2 mid = at(m.offsetX + (t.col + t.size / 2.0) * c, m.offsetY + (t.row + t.size / 2.0) * c);
            const float r = static_cast<float>(c * t.size * 0.45) * k;
            std::uint32_t rgb = 0xc0392b;
            dnd::parseHexColor(t.color, rgb);
            const ImU32 fill = IM_COL32((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, 255);
            const Texture pic = t.picture.empty() ? Texture{} : LoadTexture(t.picture);
            if (pic.valid())
                dl->AddImageRounded(pic.id, ImVec2(mid.x - r, mid.y - r), ImVec2(mid.x + r, mid.y + r), ImVec2(0, 0),
                                    ImVec2(1, 1), IM_COL32_WHITE, r);
            else
                dl->AddNgonFilled(mid, r, fill, 8);
            dl->AddNgon(mid, r, IM_COL32(20, 20, 20, 200), 8, std::max(1.5f, r * 0.08f));
            if (!pic.valid()) {
                const std::string label = t.name.substr(0, 1);
                ScopedFont font(fonts().heading, std::clamp(r / ImGui::GetStyle().FontSizeBase, 0.5f, 3.0f));
                const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
                dl->AddText(ImVec2(mid.x - ts.x / 2, mid.y - ts.y / 2), IM_COL32(255, 255, 255, 235), label.c_str());
            }
            continue;
        }
        const ImVec2 centre = at(m.offsetX + (t.col + 0.5) * c, m.offsetY + (t.row + 0.5) * c);
        const float radius = static_cast<float>(c * 0.42) * k;
        const float fade = t.down ? 0.35f : 1.0f;
        const ImVec4 base = t.player ? ImVec4(0.25f, 0.5f, 0.9f, fade) : ImVec4(0.75f, 0.2f, 0.2f, fade);
        // Players are round, the rest rounded squares, and the downed are crossed out: not by color alone (#409).
        const ImU32 ring = t.current          ? ImGui::GetColorU32(p.accent)
                           : t.health.empty() ? IM_COL32(20, 20, 20, 200)
                                              : ImGui::GetColorU32(healthColor(t.healthLevel));
        const float ringWidth = std::max(1.5f, radius * (t.current ? 0.18f : 0.12f));
        if (t.player) {
            dl->AddCircleFilled(centre, radius, ImGui::GetColorU32(base));
            dl->AddCircle(centre, radius, ring, 0, ringWidth);
        } else {
            const ImVec2 lo(centre.x - radius, centre.y - radius), hi(centre.x + radius, centre.y + radius);
            dl->AddRectFilled(lo, hi, ImGui::GetColorU32(base), radius * 0.3f);
            dl->AddRect(lo, hi, ring, radius * 0.3f, 0, ringWidth);
        }
        if (t.down) {
            const float d = radius * 0.6f;
            const ImU32 cross = IM_COL32(230, 230, 230, 200);
            dl->AddLine(ImVec2(centre.x - d, centre.y - d), ImVec2(centre.x + d, centre.y + d), cross, radius * 0.12f);
            dl->AddLine(ImVec2(centre.x - d, centre.y + d), ImVec2(centre.x + d, centre.y - d), cross, radius * 0.12f);
        }
        std::string label = t.name.substr(0, 1);
        const auto digits = t.name.find_last_not_of("0123456789");
        if (digits != std::string::npos && digits + 1 < t.name.size())
            label += t.name.substr(digits + 1);
        else if (t.name.size() > 1 && static_cast<unsigned char>(t.name[1]) < 0x80)
            label += t.name[1];
        ScopedFont font(fonts().heading, std::clamp(radius / ImGui::GetStyle().FontSizeBase, 0.5f, 3.0f));
        const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
        dl->AddText(ImVec2(centre.x - ts.x / 2, centre.y - ts.y / 2), IM_COL32(255, 255, 255, 235), label.c_str());
    }
    dl->PopClipRect();
}

void drawIdle(float scale) {
    const Palette& p = palette();
    const float h = ImGui::GetContentRegionAvail().y;
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + h * 0.32f);
    {
        ScopedFont font(fonts().heading, 4.0f * scale);
        centeredText(ICON_FA_DICE_D20, p.accent);
    }
    {
        ScopedFont font(fonts().heading, 2.0f * scale);
        centeredText(campaigns().active() ? campaigns().campaign->name() : std::string("DnD Toolbox"), p.text);
    }
    ScopedFont font(fonts().ui, 1.2f * scale);
    centeredText("Waiting for the DM...", p.textMuted);
}

void drawCombat(const dnd::PlayerView& view, float scale) {
    const Palette& p = palette();
    {
        ScopedFont font(fonts().ui, 1.2f * scale);
        ImGui::TextColored(p.textMuted, "Round %d", view.round);
    }
    {
        ScopedFont font(fonts().heading, 2.6f * scale);
        centeredText(view.current + "'s turn", p.accent);
    }
    if (!view.upNext.empty()) {
        ScopedFont font(fonts().ui, 1.3f * scale);
        centeredText("Up next: " + view.upNext, p.textMuted);
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::BeginChild("order", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImGui::PushFont(fonts().ui, ImGui::GetStyle().FontSizeBase * 1.5f * scale);
    const float rowHeight = ImGui::GetFontSize() * 2.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (const auto& e : view.entries) {
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        if (e.current) {
            dl->AddRectFilled(start, ImVec2(start.x + width, start.y + rowHeight),
                              ImGui::GetColorU32(ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.18f)), 8.0f * scale);
            dl->AddRectFilled(start, ImVec2(start.x + 6.0f * scale, start.y + rowHeight), ImGui::GetColorU32(p.accent),
                              3.0f * scale);
        }
        // Everything is centered vertically in the row on its own (the name uses a bigger font).
        auto centerY = [&](float height) {
            ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, start.y + (rowHeight - height) * 0.5f));
        };
        ImGui::SetCursorScreenPos(ImVec2(start.x + ImGui::GetFontSize() * 0.6f, start.y));
        centerY(ImGui::GetFontSize());
        const char* icon = e.lair ? ICON_FA_DUNGEON : e.down ? ICON_FA_SKULL : e.player ? ICON_FA_USER : ICON_FA_DRAGON;
        ImGui::TextColored(e.down ? p.textMuted : e.player ? p.info : p.textMuted, "%s", icon);
        ImGui::SameLine(ImGui::GetFontSize() * 2.2f);
        {
            ScopedFont name(fonts().heading, 1.5f * scale * 1.1f);
            centerY(ImGui::GetFontSize());
            ImGui::TextColored(e.down ? p.textMuted : e.current ? p.accent : p.text, "%s", e.name.c_str());
        }
        if (!e.health.empty()) {
            ImGui::SameLine(0, ImGui::GetFontSize() * 1.2f);
            centerY(ImGui::GetFontSize());
            ImGui::TextColored(healthColor(e.healthLevel), ICON_FA_HEART "  %s", e.health.c_str());
        }
        if (e.player && e.down) {
            ImGui::SameLine(0, ImGui::GetFontSize() * 1.2f);
            centerY(ImGui::GetFontSize());
            const char* state = e.deathSuccesses >= 3 ? "stable" : e.deathFailures >= 3 ? "dead" : "dying";
            ImGui::TextColored(p.danger, "Death saves %d / %d (%s)", e.deathSuccesses, e.deathFailures, state);
            ui::Tooltip("Successes / failures");
        }
        for (const auto& c : e.conditions) {
            ImGui::SameLine(0, ImGui::GetFontSize() * 0.6f);
            centerY(ImGui::GetFrameHeight());
            ui::Chip(c.c_str(), p.warning);
        }
        ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + rowHeight + ImGui::GetStyle().ItemSpacing.y));
        ImGui::Dummy(ImVec2(0, 0));
    }
    ImGui::PopFont();
    ImGui::EndChild();
}

} // namespace

dnd::PlayerView CurrentPlayerView() {
    dnd::PlayerView view = dnd::buildPlayerView(CurrentEncounter());
    if (!pv().text.empty()) {
        view.handoutTitle = pv().textTitle;
        view.handoutText = pv().text;
    } else if (!pv().handoutPath.empty()) {
        view.handoutPath = pv().handoutPath;
        view.handoutTitle = std::filesystem::u8path(pv().handoutPath).stem().u8string();
    } else if (pv().journeyShown) {
        view.journeyShown = true;
        view.journey = pv().journey;
    }
    int width = 0, height = 0;
    if (pv().battleMapShown)
        if (const dnd::BattleMap* map = OpenBattleMap(&width, &height)) {
            view.battleMapShown = true;
            view.battleMap = dnd::buildPlayerBattleMap(*map, CurrentEncounter(), width, height, BattleMapPartySight());
        }
    return view;
}

bool& BattleMapShown() { return pv().battleMapShown; }

bool& PlayerViewOpen() { return pv().open; }

void ShowTextHandout(const std::string& title, const std::string& text) {
    pv().text = text;
    pv().textTitle = title;
    pv().handoutPath.clear();
    pv().journeyShown = false;
    if (!pv().open) pv().open = true;
    Toast("Showing " + title + " to the players", ToastKind::Info);
}

void ShowHandout(const std::string& absolutePath) {
    pv().text.clear();
    pv().handoutPath = absolutePath;
    pv().journeyShown = false;
    if (!pv().open) pv().open = true;
    Toast("Showing " + std::filesystem::u8path(absolutePath).filename().u8string() + " to the players",
          ToastKind::Info);
}

void ClearHandout() {
    pv().text.clear();
    pv().handoutPath.clear();
    pv().journeyShown = false;
}

void ShowJourneyMap(const dnd::PlayerJourney& journey) {
    pv().text.clear();
    pv().handoutPath.clear();
    pv().journey = journey;
    if (!pv().journeyShown) {
        pv().journeyShown = true;
        if (!pv().open) pv().open = true;
        Toast("Showing the journey to the players", ToastKind::Info);
    }
}

void UpdateJourneyMap(const dnd::PlayerJourney& journey) {
    if (pv().journeyShown) pv().journey = journey;
}

bool JourneyMapShown() { return pv().journeyShown; }

void DrawPlayerViewWindow() {
    PlayerViewState& s = pv();
    // Keep the shared web page's data current (a few times a second is plenty).
    if (lan().running() || CloudSyncActive()) {
        static double last = -1.0;
        if (ImGui::GetTime() - last > 0.25) {
            last = ImGui::GetTime();
            const dnd::PlayerView view = CurrentPlayerView();
            const std::string image = view.journeyShown ? view.journey.imagePath : view.handoutPath;
            const std::string handoutUrl =
                image.empty() ? "" : "handout?v=" + std::to_string(std::hash<std::string>{}(image));
            const std::string handouts = HandoutsPageJson(""); // everyone's (each player's own come with their sheet)
            const std::string quests = QuestBoardJson();
            const std::string collections = CollectionsPageJson(""); // shared with everyone
            CampaignStore& store = campaigns();
            const std::string appName = nlohmann::json(store.active() ? store.campaign->name() : "").dump();
            // Today's in-game date, the date alone (#403); "" without a calendar or a campaign.
            const std::string gameDate =
                nlohmann::json(store.active() ? dnd::formatGameDay(CampaignGameTime(), WorldCalendar()) : "").dump();
            const auto table = [&](const std::string& json) {
                return dnd::withJsonField(
                    dnd::withJsonField(
                        dnd::withJsonField(
                            dnd::withJsonField(
                                dnd::withJsonField(dnd::withJsonField(dnd::withJsonField(json, "handouts", handouts),
                                                                      "quests", quests),
                                                   "campaign", PlayerCampaignJson()),
                                "stats", CampaignStatsPageJson()),
                            "collections", collections),
                        "appName", appName), // the installed page's name (#334)
                    "gameDate", gameDate);
            };
            if (lan().running()) {
                auto images = HandoutImages();
                std::string mapUrl;
                if (view.battleMapShown) {
                    images["battlemap"] = view.battleMap.imagePath;
                    mapUrl =
                        "handout-battlemap?v=" + std::to_string(std::hash<std::string>{}(view.battleMap.imagePath));
                }
                lan().setState(table(dnd::playerViewJson(view, handoutUrl, mapUrl)), image);
                lan().setHandoutImages(std::move(images));
            }
            if (CloudSyncActive()) // images stay at the table
                CloudPublishView(table(dnd::playerViewJson(view, "")));
        }
    }
    if (std::string file; s.picker.done(file) && !file.empty()) ShowHandout(file);
    if (!s.open) return;

    const auto& monitors = ImGui::GetPlatformIO().Monitors;
    if (s.monitor >= monitors.Size || !ownWindows()) s.monitor = -1;
    const bool fullscreen = s.monitor >= 0;
    ImGuiWindowClass wc;
    if (ownWindows()) {
        // Always its own OS window, with the system title bar unless fullscreen.
        wc.ViewportFlagsOverrideSet = ImGuiViewportFlags_NoAutoMerge;
        if (fullscreen)
            wc.ViewportFlagsOverrideSet |= ImGuiViewportFlags_NoDecoration;
        else
            wc.ViewportFlagsOverrideClear = ImGuiViewportFlags_NoDecoration;
    }
    ImGui::SetNextWindowClass(&wc);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking;
    if (fullscreen) {
        const ImGuiPlatformMonitor& m = monitors[s.monitor];
        ImGui::SetNextWindowPos(m.MainPos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(m.MainSize, ImGuiCond_Always);
        flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings;
    } else {
        const ImGuiViewport* main = ImGui::GetMainViewport();
        // Open beside the main window so it becomes its own window right away.
        const ImVec2 pos = ownWindows() ? ImVec2(main->Pos.x + main->Size.x * 0.55f, main->Pos.y + 60)
                                        : ImVec2(main->Pos.x + main->Size.x * 0.3f, main->Pos.y + 80);
        ImGui::SetNextWindowPos(pos, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(960, 600), ImGuiCond_FirstUseEver);
        if (ownWindows()) flags |= ImGuiWindowFlags_NoTitleBar; // the system title bar is enough
    }
    ImGui::PushStyleColor(ImGuiCol_WindowBg, palette().background);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28, 22));
    const bool visible = ImGui::Begin(ICON_FA_TV "  Player View###player_view", &s.open, flags);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if (visible) {
        const float scale = std::clamp(ImGui::GetWindowHeight() / 760.0f, 0.75f, 3.0f);
        const dnd::PlayerView view = CurrentPlayerView();
        if (!view.handoutTitle.empty())
            drawHandout(view, scale);
        else if (view.journeyShown)
            drawJourney(view, scale);
        else if (view.battleMapShown)
            drawBattleMap(view, scale);
        else if (view.combat)
            drawCombat(view, scale);
        else
            drawIdle(scale);
    }
    ImGui::End();
}

void DrawPlayerViewControls() {
    PlayerViewState& s = pv();
    const Palette& p = palette();
    ImGui::SeparatorText(ICON_FA_TV "  Player View");
    ImGui::Checkbox("Show the Player View", &s.open);
    ui::Tooltip("A window for a TV or second monitor: the initiative order with health descriptors instead of "
                "numbers, or a handout");

    const auto& monitors = ImGui::GetPlatformIO().Monitors;
    std::string current = s.monitor < 0 ? "Window (drag it to the other screen)" : "";
    std::vector<std::string> labels;
    labels.reserve(static_cast<std::size_t>(monitors.Size));
    for (int i = 0; i < monitors.Size; ++i) {
        labels.push_back("Fullscreen on monitor " + std::to_string(i + 1) + " (" +
                         std::to_string(static_cast<int>(monitors[i].MainSize.x)) + "x" +
                         std::to_string(static_cast<int>(monitors[i].MainSize.y)) + ")");
        if (s.monitor == i) current = labels.back();
    }
    ImGui::BeginDisabled(!ownWindows());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
    if (ImGui::BeginCombo("##screen", current.c_str())) {
        if (ui::Selectable("Window (drag it to the other screen)", s.monitor < 0)) s.monitor = -1;
        for (int i = 0; i < monitors.Size; ++i)
            if (ui::Selectable(labels[static_cast<std::size_t>(i)].c_str(), s.monitor == i)) {
                s.monitor = i;
                s.open = true;
            }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if (!ownWindows())
        ui::Tooltip("Turn on \"Let tool windows be dragged outside the main window\" in Settings to give the "
                    "Player View its own window");

    const dnd::BattleMap* map = OpenBattleMap();
    ImGui::BeginDisabled(!map && !s.battleMapShown);
    if (ImGui::Checkbox("Show the battle map", &s.battleMapShown) && s.battleMapShown) s.open = true;
    ImGui::EndDisabled();
    ui::Tooltip((map ? "The battle map open on the Encounter page (" + map->name +
                           "), with solid fog, instead of the initiative list. Players can drag their own token on "
                           "their page. A handout or the journey shows over it."
                     : std::string("Open a battle map on the Encounter page first"))
                    .c_str());

    ImGui::Spacing();
    ImGui::TextColored(p.textMuted, "Handout");
    if (!s.text.empty()) {
        ImGui::TextColored(p.accent, ICON_FA_FILE_LINES "  %s", s.textTitle.c_str());
        if (ui::PrimaryButton(ICON_FA_LIST_OL "  Back to initiative")) ClearHandout();
        ImGui::SameLine();
    } else if (!s.handoutPath.empty()) {
        ImGui::TextColored(p.accent, ICON_FA_IMAGE "  %s",
                           std::filesystem::u8path(s.handoutPath).filename().u8string().c_str());
        if (ui::PrimaryButton(ICON_FA_LIST_OL "  Back to initiative")) ClearHandout();
        ImGui::SameLine();
        if (ui::Button(ICON_FA_BOOK_OPEN "  Keep in their handouts")) RevealImageHandout(s.handoutPath, false);
        ui::Tooltip("Adds the image to the Handouts tab on every player's page");
        ImGui::SameLine();
    } else if (s.journeyShown) {
        ImGui::TextColored(p.accent, ICON_FA_PERSON_HIKING "  %s", s.journey.title.c_str());
        if (ui::PrimaryButton(ICON_FA_LIST_OL "  Back to initiative")) ClearHandout();
        ImGui::SameLine();
    }
    ImGui::BeginDisabled(s.picker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_IMAGE "  Show an image...")) {
        const std::string start = vaultStore().ready() ? vaultStore().index().root() : std::string();
        s.picker.openFile("Show an image to the players", start,
                          std::vector<std::string>{"Images", "*.png *.jpg *.jpeg *.gif *.bmp"});
    }
    ImGui::EndDisabled();
    ui::WrapText(p.textMuted, "Or right-click an image in a note: Show to players");
    DrawRevealedHandouts();

    ImGui::Spacing();
    ImGui::SeparatorText(ICON_FA_WIFI "  Share on this network");
    bool sharing = lan().running();
    if (ImGui::Checkbox("Share the Player View with phones and laptops", &sharing)) {
        if (sharing) {
            std::string error;
            if (!lan().start(8650, error)) Toast("Couldn't start sharing: " + error, ToastKind::Error);
        } else {
            StopInternetSharing();
            lan().stop();
        }
    }
    ui::Tooltip("A read-only web page on your local network (same Wi-Fi). It has a random code in its address and "
                "stops when you untick this or close the app. Windows may ask to allow network access the first "
                "time.");
    if (lan().running()) {
        const std::string url = lan().url();
        ui::UrlLink(url);
        ImGui::SameLine();
        ui::CopyButton("copy_lan", url, "Copy the address");
        DrawQrCode(url, ImGui::GetFontSize() * 9);
        ui::WrapText(p.textMuted, "Players open the address or scan the code (same network).");
        DrawSharingHelp();
        ImGui::Spacing();
        DrawInternetSharing(lan().port(), lan().code());
    }
}

void StopPlayerViewSharing() {
    StopInternetSharing();
    lan().stop();
}

void StartPlayerViewSharing() {
    std::string error;
    if (!lan().start(8650, error)) Toast("Couldn't start sharing: " + error, ToastKind::Error);
}

std::string PlayerSharingBaseUrl() { return lan().running() ? lan().baseUrl() : ""; }

void SetPlayerParty(std::vector<dnd::PartySheet> party) { lan().setParty(std::move(party)); }

void SetRollFeed(std::string json) { lan().setRollFeed(std::move(json)); }
void SetGroupFeeds(std::map<std::string, std::string> feeds) { lan().setGroupFeeds(std::move(feeds)); }
void SetInviteData(std::string json) { lan().setInvite(std::move(json)); }

void SetLevelUpData(std::shared_ptr<const std::string> json) { lan().setLevelUpData(std::move(json)); }
void SetPortraitData(std::shared_ptr<const std::string> json) { lan().setPortraits(std::move(json)); }

std::vector<std::pair<std::string, std::string>> TakePlayerActions() {
    std::vector<std::pair<std::string, std::string>> out;
    for (auto& a : lan().takePlayerActions()) out.emplace_back(std::move(a.token), std::move(a.body));
    return out;
}

} // namespace MyApp

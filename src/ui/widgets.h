#pragma once

// Reusable, theme-aware building blocks shared by every tool page.

#include <imgui.h>

#include <functional>
#include <string>
#include <vector>

namespace MyApp::ui {

// ---- Text & layout ---------------------------------------------------------------------
void SectionLabel(const char* text); // small muted uppercase label
void Tooltip(const char* text);      // tooltip for the last item (short delay)
// Shows a tooltip now, kept inside the current OS window. A tooltip that pokes past the
// window edge would otherwise become its own platform window (a black flash on some systems).
void ShowTooltip(const char* text);
void BeginContainedTooltip();      // same, for custom tooltip content (EndTooltip after)
void HelpMarker(const char* text); // "(?)" icon with a tooltip

// Framed panel (thin outline, cut corners) with optional header. Always call EndCard() after
// BeginCard(). height 0 = grow to fit content.
void BeginCard(const char* id, const char* title = nullptr, const char* icon = nullptr, float height = 0.0f);
void EndCard();
// A framed panel (a scrolling child window with the card frame, no title): side lists, previews.
// `flags` are extra child flags (AutoResizeY, AlwaysUseWindowPadding...). EndPanel(true) lights the
// frame (a hovered clickable card).
void BeginPanel(const char* id, const ImVec2& size, ImGuiChildFlags flags = 0, ImGuiWindowFlags windowFlags = 0);
void EndPanel(bool highlight = false);
// The app's panel frame: an octagon (corners cut by `cut`) filled and outlined.
void DrawFrame(ImDrawList* draw, ImVec2 min, ImVec2 max, ImU32 fill, ImU32 line, float cut);
// The frame colors for a panel on the current theme.
ImU32 FrameFill();
ImU32 FrameLine();
// A darker framed strip across the width (the character sheet's header). EndHeaderBar() after.
void BeginHeaderBar(const char* id, float height);
// A small framed button (hit/DC and damage boxes); `id` is the ImGui ID ("##hit").
bool FramedButton(const char* label, const char* id, float minWidth = 0.0f);
void EndHeaderBar();

// ---- Buttons ---------------------------------------------------------------------------
bool PrimaryButton(const char* label, const ImVec2& size = ImVec2(0, 0)); // accent-filled
bool DangerButton(const char* label, const ImVec2& size = ImVec2(0, 0));
bool IconButton(const char* icon, const char* tooltip, bool active = false);
// A button showing one icon glyph centered by its ink (icon fonts place glyphs off-center in
// their advance box, so ImGui's own label centering looks shifted). `id` is the ImGui ID
// ("##name"); a zero size dimension uses the frame height.
bool IconOnlyButton(const char* icon, const char* id, ImVec2 size = ImVec2(0, 0));
// IconOnlyButton at SmallButton height (no vertical frame padding), for inline rows.
bool SmallIconButton(const char* icon, const char* id);
// Draws one icon glyph centered (by its ink) in a rectangle.
void DrawCenteredIcon(const char* icon, const ImVec2& min, const ImVec2& max, ImU32 color);
bool CopyButton(const char* id, const std::string& text, const char* tooltip = "Copy to clipboard");
// A web address as an underlined link that opens in the browser.
void UrlLink(const std::string& url, const char* tooltip = "Open in your browser");

// Button group acting like radio buttons. Returns true when the selection changed.
// width 0 = each segment sized to its label; < 0 = fill the available width.
bool SegmentedControl(const char* id, const char* const labels[], int count, int* index, float width = 0.0f);

// ---- Display ---------------------------------------------------------------------------
// Large number that animates (counts up) when it changes. scale multiplies the base font size.
void BigResult(const char* id, int value, const char* prefix = nullptr, float scale = 3.0f,
               const ImVec4* color = nullptr);

// Pill-shaped label. Returns true when clicked. If closable, *closed is set when the x is clicked.
bool Chip(const char* text, const ImVec4& color, bool closable = false, bool* closed = nullptr);
// A source abbreviation; homebrew sources get the flask icon, the accent colour and a tooltip.
void SourceText(const std::string& source, const ImVec4& color);
float SourceTextWidth(const std::string& source);
// On the same line: a "Homebrew" chip if `source` is homebrew (nothing otherwise).
void HomebrewMark(const std::string& source);

// Tile with a small label, a large value and an optional sublabel. The shape: rounded (ability
// scores), framed (cut corners: the sheet's combat numbers) or a shield (armor class).
enum class TileShape { Rounded, Framed, Shield };
void StatTile(const char* id, const char* label, const char* value, const char* sublabel, const ImVec2& size,
              bool highlighted = false, TileShape shape = TileShape::Rounded);

// Hit point bar with optional -5/-1/+1/+5 buttons. Returns the HP change the user requested (0 if none).
// `tempHp` shows as its own segment after the fill (damage takes it first).
int HpBar(const char* id, int hp, int maxHp, float barWidth, bool quickButtons = true, int tempHp = 0);

// Centered icon + message (+ optional button). Returns true when the button is clicked.
bool EmptyState(const char* icon, const char* message, const char* actionLabel = nullptr);

// Search field with a magnifier hint. Returns true when the text changed.
bool SearchBox(const char* id, std::string& query, const char* hint = "Search...", float width = -FLT_MIN);

// Dropdown with a search field at the top (Enter picks the first match). `*index` is -1 for
// `noneLabel` (when given, it's listed first). Returns true when the selection changed.
bool SearchCombo(const char* id, const std::vector<std::string>& items, int* index, const char* noneLabel = nullptr,
                 float width = 0.0f);

// ---- Colors ----------------------------------------------------------------------------
ImVec4 WithAlpha(const ImVec4& c, float alpha);
ImVec4 RarityColor(const std::string& rarity);
ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t);

// ---- Confirm dialog ---------------------------------------------------------------------
// Opens a modal asking the user to confirm a destructive action; onConfirm runs on "confirm".
void RequestConfirm(const std::string& title, const std::string& message, const std::string& confirmLabel,
                    std::function<void()> onConfirm);
void DrawConfirmDialog(); // called once per frame by the shell

} // namespace MyApp::ui

#pragma once

// Reusable, theme-aware building blocks shared by every tool page.

#include <imgui.h>

#include <functional>
#include <string>
#include <vector>

namespace MyApp::ui {

// ---- Text & layout ---------------------------------------------------------------------

// Content fitting: nothing may run past its container (see CLAUDE.md, "Content fitting").
// One-line text in a fixed space: cut with "..." and the full text on hover. Long prose wraps instead.
// width 0 = the rest of the line.
void FitText(const char* text, float width = 0.0f);
void FitText(const std::string& text, float width = 0.0f);
void FitTextColored(const ImVec4& color, const char* text, float width = 0.0f);
void FitTextColored(const ImVec4& color, const std::string& text, float width = 0.0f);
// Prose (hints, explanations): wraps at the right edge, or at about 28 em in popups and tooltips, which
// size themselves to their content.
void WrapText(const ImVec4& color, const char* text);
void WrapText(const ImVec4& color, const std::string& text);
// The same as FitText for text drawn straight to a draw list (custom rows, cards): one line from `at`, cut with "..."
// at maxX. Returns whether it was cut (then give the item a tooltip with the full text).
bool DrawFittedText(ImDrawList* draw, const ImVec2& at, float maxX, ImU32 color, const char* text);
// A Selectable whose label (up to "##", the rest keeps the ID) ends in "..." when it doesn't fit its width.
bool FitSelectable(const std::string& label, bool selected = false, ImGuiSelectableFlags flags = 0,
                   const ImVec2& size = ImVec2(0, 0));
// Tab bars: whether tabs with these labels ("icon  Name") all fit the width. When they don't, show icons only
// with the name as a tooltip (TabItem below) instead of cut names.
bool TabNamesFit(const std::vector<std::string>& labels);
// BeginTabItem with "icon  name" (or just the icon and a tooltip when iconsOnly); id keeps it the same tab.
bool TabItem(const char* icon, const std::string& name, const char* id, bool iconsOnly, ImGuiTabItemFlags flags = 0);
// A button of a fixed width (0 = the rest of the line) whose label is cut with "..." when it doesn't fit.
bool FitButton(const char* label, float width = 0.0f);
// What ui::Button(label) is wide (the label up to "##").
float ButtonWidth(const char* label);
// What ImGui::Checkbox(label) is wide (the box, the gap and the label up to "##"), for FlowSameLine.
float CheckboxWidth(const char* label);
// ImGui::Checkbox whose label wraps under itself when the line is too narrow for it (clicking the label still toggles).
// reserve keeps that much room on the right for an item after it on the same line (e.g. SameLine() + HelpMarker).
bool CheckboxWrapped(const char* label, bool* v, float reserve = 0.0f);
// A row of items pinned to the right edge (call SameLine() first to stay on the current line), e.g. a header's buttons.
// It measures what it drew last frame, so nobody keeps a count of the buttons in step by hand. minX keeps it clear of
// the content on the left (window coordinates; it then runs past the edge rather than over that content).
void BeginRightAligned(const char* id, float minX = 0.0f);
void EndRightAligned();
float RightAlignedWidth(const char* id); // what that row measured last frame (0 before it was drawn)
// Room for a group repeated in every row of a list or table, such as each row's buttons (#312): the widest group drawn
// last frame, so nobody counts the buttons by hand. Take the key once, outside the rows (their IDs change it); size
// the column or the space with MeasuredWidth (fallback before the first frame); wrap each row's group in
// BeginMeasured / EndMeasured(key).
ImGuiID MeasureKey(const char* id);
float MeasuredWidth(ImGuiID key, float fallback);
void BeginMeasured();
void EndMeasured(ImGuiID key);
// Between items laid out in a row (tiles, chips, buttons): stays on the line when the next item (nextWidth
// wide) still fits, else starts a new line. Call it before every item except the first.
void FlowSameLine(float nextWidth, float spacing = -1.0f);
void SectionLabel(const char* text); // small muted uppercase label
void Tooltip(const char* text);      // tooltip for the last item (short delay)
// Shows a tooltip now, kept inside the current OS window. A tooltip that pokes past the
// window edge would otherwise become its own platform window (a black flash on some systems).
void ShowTooltip(const char* text);
void BeginContainedTooltip();      // same, for custom tooltip content (EndTooltip after)
void HelpMarker(const char* text); // "(?)" icon with a tooltip

// Framed panel (thin outline, cut corners) with optional header. Always call EndCard() after
// BeginCard(). height 0 = grow to fit content; width 0 = the rest of the row.
void BeginCard(const char* id, const char* title = nullptr, const char* icon = nullptr, float height = 0.0f,
               float width = 0.0f);
void EndCard();
// A framed panel (a scrolling child window with the card frame, no title): side lists, previews.
// `flags` are extra child flags (AutoResizeY, AlwaysUseWindowPadding...). EndPanel(true) lights the
// frame (a hovered clickable card).
void BeginPanel(const char* id, const ImVec2& size, ImGuiChildFlags flags = 0, ImGuiWindowFlags windowFlags = 0);
void EndPanel(bool highlight = false);
// The app's panel frame: an octagon (corners cut by `cut`) filled and outlined.
void DrawFrame(ImDrawList* draw, ImVec2 min, ImVec2 max, ImU32 fill, ImU32 line, float cut);
// Gradient accents (#471): recolors the vertices drawn since `firstVertex` by their x position, sweeping through
// `stops` from x0 to x1 (each vertex keeps its alpha). Shapes need vertices close together for a smooth sweep: small
// shapes, or fills cut into slices (FillAccent) and subdivided outlines (DrawFrame do it themselves).
void ShadeGradient(ImDrawList* draw, int firstVertex, float x0, float x1, const std::vector<ImU32>& stops);
// An accent fill: the theme's gradient when it has one, else the plain accent. `tint` (0..1) lightens a dark
// theme's fill and darkens a light one's (hover), `press` darkens it.
void FillAccent(ImDrawList* draw, ImVec2 min, ImVec2 max, float rounding, float tint = 0.0f, float press = 0.0f,
                ImDrawFlags flags = 0);
// The theme's gradient stops, mixed `towardSurface` toward the card surface (0 = as they are). Empty without one.
std::vector<ImU32> GradientStops(float towardSurface = 0.0f);
// The frame style DrawFrame uses (#426; core/themes.h frames(), "" = chamfered). Set by PushLook for a sheet.
void SetFrameStyle(const std::string& id);
const std::string& FrameStyle();
// The frame colors for a panel on the current theme.
ImU32 FrameFill();
ImU32 FrameLine();
// A darker framed strip across the width (the character sheet's header). EndHeaderBar() after.
void BeginHeaderBar(const char* id, float height);
// A small framed button (hit/DC and damage boxes); `id` is the ImGui ID ("##hit").
bool FramedButton(const char* label, const char* id, float minWidth = 0.0f);
void EndHeaderBar();

// ---- Buttons ---------------------------------------------------------------------------
// The app's button (#328): the same layout, ID and input handling as ImGui::Button, with the frame's color easing
// between rest, hover and press (Settings > Animations off: instant). It follows the Button colors in effect, so
// callers that push their own (accent, danger) keep them. Use it instead of ImGui::Button.
bool Button(const char* label, const ImVec2& size = ImVec2(0, 0));
// ImGui::InputInt / InputFloat with tighter side padding, so the number keeps its room beside the - and + buttons.
// Use these instead of the ImGui ones.
bool InputInt(const char* label, int* v, int step = 1, int stepFast = 100, ImGuiInputTextFlags flags = 0);
bool InputFloat(const char* label, float* v, float step = 0.0f, float stepFast = 0.0f, const char* format = "%.3f",
                ImGuiInputTextFlags flags = 0);
// A slider (#542): the label and its number above a thin line with a round handle. A click on the number types one.
// Its width is the next item's, and it's about as tall as a button. Tooltip, IsItemActive and IsItemDeactivated after
// it are about the whole. Never ImGui::SliderInt / SliderFloat.
bool Slider(const char* label, float* v, float lo, float hi, const char* format = "%.0f", ImGuiSliderFlags flags = 0);
bool Slider(const char* label, int* v, int lo, int hi, const char* format = "%d", ImGuiSliderFlags flags = 0);
// The app's list row: ImGui::Selectable with the hover and press colors eased like Button. Rows spanning all table
// columns (ImGuiSelectableFlags_SpanAllColumns in a table) are drawn by ImGui as before.
bool Selectable(const char* label, bool selected = false, ImGuiSelectableFlags flags = 0,
                const ImVec2& size = ImVec2(0, 0));
bool Selectable(const char* label, bool* selected, ImGuiSelectableFlags flags = 0, const ImVec2& size = ImVec2(0, 0));
// Eases a value kept per ID toward `target` (about ds::kMotionNormal to get there). For hover and press motion.
float Ease(ImGuiID id, float target);
bool PrimaryButton(const char* label, const ImVec2& size = ImVec2(0, 0)); // accent-filled
bool DangerButton(const char* label, const ImVec2& size = ImVec2(0, 0));
// A dialog's last row: the main button (accent; disabled unless `enabled`) and Cancel, which closes the popup.
// True when the main button is clicked, or when `alsoOk` is set (Enter pressed in one of the dialog's fields).
bool DialogButtons(const char* okLabel, bool enabled = true, bool alsoOk = false);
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
float SegmentedControlWidth(const char* const labels[], int count); // its natural width (width 0)
// The theme library (#424) as tiles, each drawn in its own colors; they wrap to new rows. `noneLabel` adds a first
// tile meaning "no theme" (an empty id). Returns true when `id` changed.
bool ThemeSwatches(const char* strId, std::string& id, const char* noneLabel = nullptr);
// The frame styles (#426) as tiles, each drawn in its frame. Returns true when `id` changed.
bool FrameSwatches(const char* strId, std::string& id);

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

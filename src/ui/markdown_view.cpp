#include "ui/markdown_view.h"
#include "ui/tools.h"

#include "core/bestiary.h"
#include "core/dice.h"
#include "core/dice_roller.h"
#include "core/markdown_table.h"
#include "core/note.h"
#include "core/text.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>
#include <sstream>
#include <vector>

namespace MyApp {

// True for code block languages that belong to Obsidian plugins.
static bool IsPluginBlock(const std::string& language);

using dnd::trim;

namespace {

// ---- Inline spans ------------------------------------------------------------------------------

enum Style : unsigned { kBold = 1, kItalic = 2, kCode = 4, kStrike = 8, kHighlight = 16 };
enum class SpanKind { Text, WikiLink, Url, Tag, Dice, Reference };

struct Span {
    std::string text;
    unsigned style = 0;
    SpanKind kind = SpanKind::Text;
    std::string target; // link target, URL, tag or dice expression
};

bool isWordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

void pushText(std::vector<Span>& spans, const std::string& text, unsigned style) {
    if (text.empty()) return;
    if (!spans.empty() && spans.back().kind == SpanKind::Text && spans.back().style == style)
        spans.back().text += text;
    else
        spans.push_back({text, style, SpanKind::Text, ""});
}

// Splits plain text into text and dice spans.
void pushTextWithDice(std::vector<Span>& spans, const std::string& text, unsigned style, bool dice) {
    if (!dice) {
        pushText(spans, text, style);
        return;
    }
    std::size_t i = 0, start = 0;
    while (i < text.size()) {
        if ((i == 0 || !isWordChar(text[i - 1])) &&
            (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == 'd')) {
            std::size_t j = i;
            auto diceChar = [](char c) {
                return isWordChar(c) || c == '+' || c == '-' || c == '!' || c == '<' || c == '>' || c == '=' ||
                       c == '%';
            };
            while (j < text.size() && diceChar(text[j])) ++j;
            // Trim trailing operators so "2d6+" in "2d6+ 3" isn't swallowed oddly, and a single "!"
            // ending a sentence ("roll a d20!") isn't read as an exploding die.
            while (j > i && std::string("+-<>=").find(text[j - 1]) != std::string::npos) --j;
            if (j > i + 1 && text[j - 1] == '!' && text[j - 2] != '!') --j;
            const std::string word = text.substr(i, j - i);
            if (LooksLikeDice(word)) {
                pushText(spans, text.substr(start, i - start), style);
                spans.push_back({word, style, SpanKind::Dice, word});
                start = i = j;
                continue;
            }
            i = j > i ? j : i + 1;
            continue;
        }
        ++i;
    }
    pushText(spans, text.substr(start), style);
}

std::vector<Span> parseInline(const std::string& line, bool dice) {
    std::vector<Span> spans;
    unsigned style = 0;
    std::string buffer;
    auto flush = [&] {
        pushTextWithDice(spans, buffer, style, dice);
        buffer.clear();
    };
    for (std::size_t i = 0; i < line.size();) {
        const char c = line[i];
        auto at = [&](const char* token) { return line.compare(i, std::strlen(token), token) == 0; };
        if (c == '\\' && i + 1 < line.size() && std::ispunct(static_cast<unsigned char>(line[i + 1]))) {
            buffer += line[i + 1];
            i += 2;
        } else if (c == '`') {
            const std::size_t close = line.find('`', i + 1);
            if (close == std::string::npos) {
                buffer += c;
                ++i;
                continue;
            }
            flush();
            const std::string code = line.substr(i + 1, close - i - 1);
            // Dice Roller plugin syntax: `dice: 2d6+3`, `dice: (1d8+2)*2`, `dice: [[Note#Table]]`
            const std::string formula = code.rfind("dice:", 0) == 0 ? trim(code.substr(5)) : "";
            if (dice && !formula.empty() &&
                (formula.rfind("[[", 0) == 0 || dnd::DiceExpression::parse(formula).has_value()))
                spans.push_back({formula, style, SpanKind::Dice, formula});
            else
                spans.push_back({code, style | kCode, SpanKind::Text, ""});
            i = close + 1;
        } else if (at("{@")) {
            // 5etools tags written in notes: {@spell Fireball} -> a link to the Reference page.
            const std::size_t close = line.find('}', i);
            const auto segs = close == std::string::npos ? std::vector<dnd::TextSegment>{}
                                                         : dnd::monsterTextSegments(line.substr(i, close + 1 - i));
            if (segs.size() == 1 && !segs[0].link.empty()) {
                flush();
                spans.push_back({segs[0].text, style, SpanKind::Reference, segs[0].link});
                i = close + 1;
            } else {
                buffer += c;
                ++i;
            }
        } else if (at("[[") || at("![[")) {
            const std::size_t open = line.find("[[", i);
            const std::size_t close = line.find("]]", open + 2);
            if (close == std::string::npos) {
                buffer += c;
                ++i;
                continue;
            }
            flush();
            const auto links = dnd::parseWikiLinks(line.substr(i, close + 2 - i));
            if (!links.empty()) {
                const auto& l = links.front();
                std::string label = !l.alias.empty() ? l.alias : l.target;
                if (l.alias.empty() && !l.heading.empty()) label += (label.empty() ? "" : " > ") + l.heading;
                spans.push_back({label, style, SpanKind::WikiLink, l.target});
            }
            i = close + 2;
        } else if (c == '[') {
            // [text](url)
            const std::size_t closeText = line.find(']', i + 1);
            if (closeText != std::string::npos && closeText + 1 < line.size() && line[closeText + 1] == '(') {
                const std::size_t closeUrl = line.find(')', closeText + 2);
                if (closeUrl != std::string::npos) {
                    flush();
                    spans.push_back({line.substr(i + 1, closeText - i - 1), style, SpanKind::Url,
                                     line.substr(closeText + 2, closeUrl - closeText - 2)});
                    i = closeUrl + 1;
                    continue;
                }
            }
            buffer += c;
            ++i;
        } else if (at("**") || at("__")) {
            flush();
            style ^= kBold;
            i += 2;
        } else if (at("~~")) {
            flush();
            style ^= kStrike;
            i += 2;
        } else if (at("==")) {
            flush();
            style ^= kHighlight;
            i += 2;
        } else if (c == '*' || (c == '_' && (i == 0 || !isWordChar(line[i - 1]) || i + 1 >= line.size() ||
                                             !isWordChar(line[i + 1])))) {
            flush();
            style ^= kItalic;
            ++i;
        } else if (c == '#' && (i == 0 || std::isspace(static_cast<unsigned char>(line[i - 1]))) &&
                   i + 1 < line.size() && std::isalpha(static_cast<unsigned char>(line[i + 1]))) {
            std::size_t j = i + 1;
            while (j < line.size() && (isWordChar(line[j]) || line[j] == '-' || line[j] == '/')) ++j;
            flush();
            const std::string tag = line.substr(i + 1, j - i - 1);
            spans.push_back({"#" + tag, style, SpanKind::Tag, tag});
            i = j;
        } else if (at("http://") || at("https://")) {
            std::size_t j = i;
            while (j < line.size() && !std::isspace(static_cast<unsigned char>(line[j]))) ++j;
            flush();
            const std::string url = line.substr(i, j - i);
            spans.push_back({url, style, SpanKind::Url, url});
            i = j;
        } else {
            buffer += c;
            ++i;
        }
    }
    flush();
    return spans;
}

ImFont* fontFor(unsigned style) {
    const Fonts& f = fonts();
    if ((style & kBold) && (style & kItalic)) return f.boldItalic ? f.boldItalic : f.ui;
    if (style & kBold) return f.bold ? f.bold : f.ui;
    if (style & kItalic) return f.italic ? f.italic : f.ui;
    return f.ui;
}

void rollDiceSpan(const std::string& expression, MarkdownContext& ctx, RollTarget target = RollTarget::Default) {
    if (expression.rfind("[[", 0) != 0) {
        RollToHistory(expression, "notes", target);
        return;
    }
    // A table roll: `dice: [[Note]]` or `dice: [[Note#Heading]]`.
    const auto links = dnd::parseWikiLinks(expression);
    const dnd::VaultNote* note = ctx.vault && !links.empty() ? ctx.vault->resolve(links[0].target) : nullptr;
    if (!note) {
        Toast("No note called " + expression, ToastKind::Warning);
        return;
    }
    const auto text = ctx.vault->text(note->path).value_or("");
    static dnd::Rng tableRng;
    const auto roll = dnd::rollOnTable(dnd::Note::parse(text).body, links[0].heading, tableRng);
    if (!roll) {
        Toast("No table or list found in " + note->title, ToastKind::Warning);
        return;
    }
    const std::string line = note->title + (links[0].heading.empty() ? "" : " > " + links[0].heading) + ": " +
                             roll->result + " (" + roll->die + " " + std::to_string(roll->roll) + ")";
    Toast(ICON_FA_TABLE_LIST "  " + line, ToastKind::Info);
    PushHistory("notes", ICON_FA_TABLE_LIST, "Table", line);
}

// Draws spans, wrapping between words at the available width.
void renderSpans(const std::vector<Span>& spans, MarkdownContext& ctx, ImU32 color = 0, float sizeScale = 1.0f,
                 ImFont* baseFont = nullptr) {
    const Palette& p = palette();
    const float left = ImGui::GetCursorScreenPos().x;
    const float right = left + ImGui::GetContentRegionAvail().x;
    const float base = ImGui::GetStyle().FontSizeBase * sizeScale;
    bool first = true;
    int id = 0;
    for (const Span& span : spans) {
        ImFont* font = span.style & kCode                                ? fonts().ui
                       : (baseFont && !(span.style & (kBold | kItalic))) ? baseFont
                                                                         : fontFor(span.style);
        ImGui::PushFont(font, base);
        // Words (keeping their trailing space) so lines can wrap between them.
        std::vector<std::string> words;
        std::string word;
        for (char c : span.text) {
            word += c;
            if (c == ' ') {
                words.push_back(word);
                word.clear();
            }
        }
        if (!word.empty()) words.push_back(word);
        for (const std::string& w : words) {
            const ImVec2 size = ImGui::CalcTextSize(w.c_str());
            if (!first) {
                ImGui::SameLine(0, 0);
                if (ImGui::GetCursorScreenPos().x + size.x > right && ImGui::GetCursorScreenPos().x > left + 1.0f) {
                    ImGui::NewLine();
                    if (w == " ") continue;
                }
            }
            first = false;
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            if (span.style & kHighlight)
                dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                                  ImGui::GetColorU32(ui::WithAlpha(p.warning, 0.30f)));
            if (span.style & kCode)
                dl->AddRectFilled(ImVec2(pos.x - 1, pos.y), ImVec2(pos.x + size.x + 1, pos.y + size.y),
                                  ImGui::GetColorU32(ui::WithAlpha(p.border, 0.55f)), 3.0f);

            ImVec4 textColor = color ? ImGui::ColorConvertU32ToFloat4(color) : p.text;
            bool clickable = false;
            switch (span.kind) {
            case SpanKind::WikiLink: {
                const bool exists = !ctx.vault || ctx.vault->resolve(span.target, ctx.notePath) ||
                                    !ctx.vault->resolveAttachment(span.target, ctx.notePath).empty();
                // A link to a missing note that names a spell, condition, ... opens the reference.
                textColor = exists ? p.accent : ReferenceHas(span.target) ? p.info : ui::WithAlpha(p.accent, 0.55f);
                clickable = true;
                break;
            }
            case SpanKind::Url:
                textColor = p.info;
                clickable = true;
                break;
            case SpanKind::Tag:
                textColor = ui::Mix(p.accent, p.text, 0.35f);
                clickable = ctx.openTag != nullptr;
                break;
            case SpanKind::Dice:
                textColor = p.success;
                clickable = ctx.rng != nullptr;
                break;
            case SpanKind::Reference:
                textColor = p.info;
                clickable = true;
                break;
            default: break;
            }
            ImGui::PushID(id++);
            if (clickable) {
                ImGui::InvisibleButton("##span", ImVec2(std::max(size.x, 1.0f), size.y));
                const bool hovered = ImGui::IsItemHovered();
                dl->AddText(pos, ImGui::GetColorU32(textColor), w.c_str());
                if (hovered) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    const float trimmed = ImGui::CalcTextSize(trim(w).c_str()).x;
                    dl->AddLine(ImVec2(pos.x, pos.y + size.y), ImVec2(pos.x + trimmed, pos.y + size.y),
                                ImGui::GetColorU32(textColor));
                    if (span.kind == SpanKind::Dice)
                        ui::ShowTooltip(
                            ("Roll " + span.target +
                             (span.target.rfind("[[", 0) == 0 ? "" : std::string("\n") + OtherRollTargetHint()))
                                .c_str());
                    else if (span.kind == SpanKind::WikiLink) {
                        const bool exists = !ctx.vault || ctx.vault->resolve(span.target, ctx.notePath);
                        ui::ShowTooltip(exists ? span.target.c_str()
                                        : ReferenceHas(span.target)
                                            ? ("Open \"" + span.target + "\" in the reference (no note yet)").c_str()
                                            : ("Create \"" + span.target + "\"").c_str());
                    } else if (span.kind == SpanKind::Reference)
                        ui::ShowTooltip("Open in the reference");
                    else if (span.kind == SpanKind::Url && (!ctx.openLink || span.target.rfind("http", 0) == 0))
                        ui::ShowTooltip(span.target.c_str());
                }
                if (span.kind == SpanKind::Dice && ImGui::IsItemClicked(ImGuiMouseButton_Right))
                    rollDiceSpan(span.target, ctx, OtherRollTarget());
                if (ImGui::IsItemClicked()) {
                    if (span.kind == SpanKind::Dice)
                        rollDiceSpan(span.target, ctx);
                    else if (span.kind == SpanKind::Url)
                        (void)((ctx.openLink && ctx.openLink(span.target)) || (OpenExternal(span.target), true));
                    else if (span.kind == SpanKind::Reference)
                        OpenReferenceLink(span.target);
                    else if (span.kind == SpanKind::Tag && ctx.openTag)
                        ctx.openTag(span.target);
                    else if (span.kind == SpanKind::WikiLink && ctx.vault) {
                        if (const auto* note = ctx.vault->resolve(span.target, ctx.notePath)) {
                            if (ctx.openNote) ctx.openNote(note->path);
                        } else if (ReferenceHas(span.target)) {
                            OpenReferenceByName(span.target);
                        } else if (ctx.createNote) {
                            ctx.createNote(span.target);
                        }
                    }
                }
            } else {
                ImGui::TextColored(textColor, "%s", w.c_str());
            }
            if (span.style & kStrike)
                dl->AddLine(ImVec2(pos.x, pos.y + size.y * 0.55f), ImVec2(pos.x + size.x, pos.y + size.y * 0.55f),
                            ImGui::GetColorU32(textColor));
            ImGui::PopID();
        }
        ImGui::PopFont();
    }
    if (first) ImGui::NewLine(); // empty line still takes a row
}

void renderInline(const std::string& text, MarkdownContext& ctx, ImU32 color = 0, float sizeScale = 1.0f,
                  ImFont* baseFont = nullptr) {
    renderSpans(parseInline(text, ctx.rng != nullptr), ctx, color, sizeScale, baseFont);
}

// ---- Blocks --------------------------------------------------------------------------------

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string line;
    std::istringstream in(text);
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

int indentOf(const std::string& line) {
    int n = 0;
    for (char c : line) {
        if (c == ' ')
            ++n;
        else if (c == '\t')
            n += 4;
        else
            break;
    }
    return n;
}

bool isTableSeparator(const std::string& line) {
    const std::string t = trim(line);
    if (t.empty() || t[0] != '|') return false;
    return t.find_first_not_of("|-: \t") == std::string::npos && t.find('-') != std::string::npos;
}

struct CalloutStyle {
    ImVec4 color;
    const char* icon;
};

CalloutStyle calloutStyle(const std::string& type) {
    const Palette& p = palette();
    const std::string t = dnd::toLower(type);
    auto is = [&](std::initializer_list<const char*> names) {
        return std::any_of(names.begin(), names.end(), [&](const char* n) { return t == n; });
    };
    if (is({"abstract", "summary", "tldr"})) return {ImVec4(0.30f, 0.75f, 0.75f, 1), ICON_FA_CLIPBOARD_LIST};
    if (is({"tip", "hint", "important"})) return {ImVec4(0.30f, 0.80f, 0.85f, 1), ICON_FA_FIRE};
    if (is({"success", "check", "done"})) return {p.success, ICON_FA_CIRCLE_CHECK};
    if (is({"question", "help", "faq"})) return {ImVec4(0.90f, 0.75f, 0.25f, 1), ICON_FA_CIRCLE_QUESTION};
    if (is({"warning", "caution", "attention"})) return {p.warning, ICON_FA_TRIANGLE_EXCLAMATION};
    if (is({"failure", "fail", "missing"})) return {p.danger, ICON_FA_XMARK};
    if (is({"danger", "error"})) return {p.danger, ICON_FA_BOLT};
    if (is({"bug"})) return {p.danger, ICON_FA_BUG};
    if (is({"example"})) return {ImVec4(0.65f, 0.50f, 0.95f, 1), ICON_FA_LIST};
    if (is({"quote", "cite"})) return {p.textMuted, ICON_FA_QUOTE_LEFT};
    if (is({"todo"})) return {p.info, ICON_FA_CIRCLE_CHECK};
    return {p.info, ICON_FA_CIRCLE_INFO}; // note, info and unknown types
}

void renderCallout(const std::string& header, const std::string& inner, MarkdownContext& ctx, int id) {
    // header: "[!type]+ Title" / "[!type]- Title" / "[!type]"
    const std::size_t close = header.find(']');
    const std::string type = header.substr(2, close == std::string::npos ? 0 : close - 2);
    std::string rest = close == std::string::npos ? "" : header.substr(close + 1);
    char fold = 0;
    if (!rest.empty() && (rest[0] == '+' || rest[0] == '-')) {
        fold = rest[0];
        rest.erase(0, 1);
    }
    std::string title = trim(rest);
    if (title.empty() && !type.empty()) {
        title = type;
        title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
    }
    const CalloutStyle style = calloutStyle(type);
    const Palette& p = palette();

    ImGui::PushID(id);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::WithAlpha(style.color, 0.10f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::BeginChild("##callout", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    const ImVec2 min = ImGui::GetWindowPos();
    ImGui::GetWindowDrawList()->AddRectFilled(min, ImVec2(min.x + 3, min.y + ImGui::GetWindowHeight()),
                                              ImGui::GetColorU32(style.color), 2.0f);
    bool open = true;
    if (fold) {
        ImGui::SetNextItemOpen(fold == '+', ImGuiCond_Once);
        ImGui::PushStyleColor(ImGuiCol_Text, style.color);
        open = ImGui::TreeNodeEx("##fold", ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth,
                                 "%s  %s", style.icon, title.c_str());
        ImGui::PopStyleColor();
    } else {
        ImGui::TextColored(style.color, "%s", style.icon);
        ImGui::SameLine();
        renderInline("**" + title + "**", ctx, ImGui::GetColorU32(style.color));
    }
    (void)p;
    if (open && !trim(inner).empty()) RenderMarkdown(inner, ctx);
    ImGui::EndChild();
    ImGui::PopID();
}

void renderImage(const std::string& absolutePath, float maxWidth) {
    const Texture tex = LoadTexture(absolutePath);
    if (!tex.valid()) {
        ImGui::TextColored(palette().textMuted, ICON_FA_IMAGE "  %s", absolutePath.c_str());
        return;
    }
    float w = static_cast<float>(tex.width), h = static_cast<float>(tex.height);
    const float limit = std::min(maxWidth, ImGui::GetContentRegionAvail().x);
    if (w > limit) {
        h *= limit / w;
        w = limit;
    }
    const float maxHeight = ImGui::GetFontSize() * 18; // portraits shouldn't fill the whole view
    if (h > maxHeight) {
        w *= maxHeight / h;
        h = maxHeight;
    }
    ImGui::Image(ImTextureRef(tex.id), ImVec2(w, h));
    ImGui::PushID(absolutePath.c_str());
    if (ImGui::BeginPopupContextItem("image_menu")) {
        if (ImGui::MenuItem(ICON_FA_TV "  Show to players")) ShowHandout(absolutePath);
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

void renderEmbed(const dnd::WikiLink& link, MarkdownContext& ctx) {
    const Palette& p = palette();
    if (!ctx.vault) return;
    // Image or other attachment ("![[map.png|400]]" uses the alias as a width).
    const std::string attachment = ctx.vault->resolveAttachment(link.target, ctx.notePath);
    if (!attachment.empty()) {
        float width = 100000.0f;
        if (!link.alias.empty() && std::all_of(link.alias.begin(), link.alias.end(),
                                               [](char c) { return std::isdigit(static_cast<unsigned char>(c)); }))
            width = static_cast<float>(std::stoi(link.alias));
        if (dnd::toLower(attachment).size() > 4 && dnd::toLower(attachment).substr(attachment.size() - 4) == ".pdf")
            ImGui::TextColored(p.textMuted, ICON_FA_FILE_PDF "  %s", attachment.c_str());
        else
            renderImage(ctx.vault->absolutePath(attachment), width);
        return;
    }
    const dnd::VaultNote* note = ctx.vault->resolve(link.target, ctx.notePath);
    if (!note) {
        ImGui::TextColored(ui::WithAlpha(p.accent, 0.55f), ICON_FA_FILE_CIRCLE_QUESTION "  %s (not found)",
                           link.target.c_str());
        return;
    }
    // Embedded note: a bordered box with its body (one level deep, so embeds can't loop).
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::WithAlpha(p.border, 0.12f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 8));
    ImGui::BeginChild(("##embed" + note->path).c_str(), ImVec2(0, 0),
                      ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::TextColored(p.accent, ICON_FA_FILE_LINES);
    ImGui::SameLine();
    if (ui::Selectable(note->title.c_str(), false, 0, ImVec2(ImGui::CalcTextSize(note->title.c_str()).x, 0)) &&
        ctx.openNote)
        ctx.openNote(note->path);
    if (ctx.depth >= 1) {
        ImGui::TextColored(p.textMuted, "(nested embed not shown)");
    } else if (const auto text = ctx.vault->text(note->path)) {
        MarkdownContext inner = ctx;
        inner.notePath = note->path;
        inner.depth = ctx.depth + 1;
        RenderMarkdown(dnd::Note::parse(*text).body, inner);
    }
    ImGui::EndChild();
}

} // namespace

bool LooksLikeDice(const std::string& word) {
    // [N]d(M|%|F) plus anything the Dice Roller accepts in one word: d20, 2d6+3, 4d6kh3, 1d6!!, 6d6>4.
    if (word.empty() || word.size() > 32) return false;
    std::size_t i = 0;
    while (i < word.size() && std::isdigit(static_cast<unsigned char>(word[i]))) ++i;
    if (i > 3 || i + 1 >= word.size() || word[i] != 'd') return false;
    const char sides = word[i + 1];
    if (!std::isdigit(static_cast<unsigned char>(sides)) && sides != '%' && sides != 'F') return false;
    return dnd::DiceExpression::parse(word).has_value();
}

bool IsPluginBlock(const std::string& language) {
    static const std::set<std::string> plugins = {
        "leaflet",   "calendarium", "dice", "dataview",        "dataviewjs", "tasks", "meta-bind",
        "statblock", "encounter",   "rpg",  "fantasy-content", "button",     "chart", "mermaid"};
    const std::string l = dnd::toLower(language);
    return plugins.count(l) > 0 || l.rfind("ad-", 0) == 0;
}

void RenderMarkdown(const std::string& markdown, MarkdownContext& ctx) {
    const Palette& p = palette();
    const std::vector<std::string> lines = splitLines(markdown);
    const float em = ImGui::GetFontSize();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        const std::string t = trim(line);
        ImGui::PushID(static_cast<int>(i));

        if (t.rfind("```", 0) == 0 || t.rfind("~~~", 0) == 0) { // fenced code
            const std::string fence = t.substr(0, 3);
            const std::string language = trim(t.substr(3));
            std::string code;
            std::size_t j = i + 1;
            for (; j < lines.size() && trim(lines[j]).rfind(fence, 0) != 0; ++j) code += lines[j] + "\n";
            i = j;
            if (!(ctx.customBlock && ctx.customBlock(language, code))) {
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::WithAlpha(p.border, 0.25f));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 8));
                ImGui::BeginChild("##code", ImVec2(0, 0),
                                  ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                if (IsPluginBlock(language)) {
                    ImGui::TextColored(p.textMuted,
                                       ICON_FA_PUZZLE_PIECE "  %s block (Obsidian plugin, shown in Obsidian)",
                                       language.c_str());
                    if (ImGui::TreeNode("##source", "Source")) {
                        ImGui::TextUnformatted(code.c_str());
                        ImGui::TreePop();
                    }
                } else {
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextUnformatted(code.c_str());
                    ImGui::PopTextWrapPos();
                }
                ImGui::EndChild();
            }
        } else if (t.rfind('#', 0) == 0 && t.find_first_not_of('#') != std::string::npos &&
                   t[t.find_first_not_of('#')] == ' ' && t.find_first_not_of('#') <= 6) { // heading
            const std::size_t level = t.find_first_not_of('#');
            static const float sizes[] = {1.7f, 1.4f, 1.22f, 1.1f, 1.0f, 0.95f};
            if (ctx.headingY && ctx.depth == 0) ctx.headingY->push_back(ImGui::GetCursorPosY());
            if (i > 0) ImGui::Dummy(ImVec2(0, em * 0.3f));
            renderInline(trim(t.substr(level)), ctx, ImGui::GetColorU32(level <= 2 ? p.accent : p.text),
                         sizes[level - 1], fonts().heading);
            if (level <= 2) ImGui::Separator();
        } else if (t == "---" || t == "***" || t == "___") {
            ImGui::Separator();
        } else if (t.rfind('|', 0) == 0 && i + 1 < lines.size() && isTableSeparator(lines[i + 1])) { // table
            const auto header = dnd::tableRowCells(t, false);
            std::vector<std::vector<std::string>> rows;
            std::size_t j = i + 2;
            for (; j < lines.size() && trim(lines[j]).rfind('|', 0) == 0; ++j)
                rows.push_back(dnd::tableRowCells(lines[j], false));
            i = j - 1;
            const int columns = static_cast<int>(std::max<std::size_t>(header.size(), 1));
            if (ImGui::BeginTable("##table", columns,
                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                      ImGuiTableFlags_SizingStretchProp)) {
                for (int c = 0; c < columns; ++c) ImGui::TableSetupColumn(("##c" + std::to_string(c)).c_str());
                ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
                for (int c = 0; c < columns; ++c) {
                    ImGui::TableNextColumn();
                    ImGui::PushID(c);
                    renderInline("**" + (c < static_cast<int>(header.size()) ? header[c] : "") + "**", ctx);
                    ImGui::PopID();
                }
                for (std::size_t r = 0; r < rows.size(); ++r) {
                    ImGui::TableNextRow();
                    for (int c = 0; c < columns; ++c) {
                        ImGui::TableNextColumn();
                        ImGui::PushID(static_cast<int>(r * 100 + c));
                        renderInline(c < static_cast<int>(rows[r].size()) ? rows[r][c] : "", ctx);
                        ImGui::PopID();
                    }
                }
                ImGui::EndTable();
            }
        } else if (t.rfind('>', 0) == 0) { // quote or callout
            std::vector<std::string> quoted;
            std::size_t j = i;
            for (; j < lines.size() && trim(lines[j]).rfind('>', 0) == 0; ++j) {
                std::string q = trim(lines[j]).substr(1);
                if (!q.empty() && q[0] == ' ') q.erase(0, 1);
                quoted.push_back(q);
            }
            i = j - 1;
            const std::string first = trim(quoted.front());
            if (first.rfind("[!", 0) == 0) {
                std::string inner;
                for (std::size_t k = 1; k < quoted.size(); ++k) inner += quoted[k] + "\n";
                renderCallout(first, inner, ctx, static_cast<int>(i));
            } else {
                std::string inner;
                for (const auto& q : quoted) inner += q + "\n";
                ImGui::Indent(em * 0.8f);
                const ImVec2 start = ImGui::GetCursorScreenPos();
                RenderMarkdown(inner, ctx);
                ImGui::GetWindowDrawList()->AddRectFilled(
                    ImVec2(start.x - em * 0.6f, start.y),
                    ImVec2(start.x - em * 0.6f + 3, ImGui::GetCursorScreenPos().y), ImGui::GetColorU32(p.border));
                ImGui::Unindent(em * 0.8f);
            }
        } else if (t.rfind("![[", 0) == 0 && t.size() > 5 && t.compare(t.size() - 2, 2, "]]") == 0 &&
                   t.find("]]") == t.size() - 2) { // embed on its own line
            const auto links = dnd::parseWikiLinks(t);
            if (!links.empty()) renderEmbed(links.front(), ctx);
        } else if (t.rfind("![", 0) == 0 && t.find("](") != std::string::npos && t.back() == ')') { // ![alt](image)
            const std::string target = t.substr(t.find("](") + 2, t.size() - t.find("](") - 3);
            if (const Texture tex = ctx.picture ? ctx.picture(target) : Texture{}; tex.valid()) {
                const float w = std::min(static_cast<float>(tex.width), ImGui::GetContentRegionAvail().x);
                const float h = w * static_cast<float>(tex.height) / static_cast<float>(tex.width);
                const float k = std::min(1.0f, em * 30 / h);
                ImGui::Image(ImTextureRef(tex.id), ImVec2(w * k, h * k));
                if (ctx.openPicture) {
                    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    if (ImGui::IsItemClicked()) ctx.openPicture(target);
                    ui::Tooltip("Click to enlarge");
                }
            } else if (target.rfind("http", 0) == 0) {
                std::string link = "[";
                link += target;
                link += "](";
                link += target;
                link += ")";
                renderInline(link, ctx);
            } else if (ctx.vault) {
                const std::string rel = ctx.vault->resolveAttachment(target, ctx.notePath);
                renderImage(ctx.vault->absolutePath(rel.empty() ? target : rel), 100000.0f);
            }
        } else if (t.empty()) {
            ImGui::Dummy(ImVec2(0, em * 0.35f));
        } else {
            // List item?
            const int indent = indentOf(line);
            std::size_t k = 0;
            bool ordered = false;
            if (t.size() > 1 && (t[0] == '-' || t[0] == '*' || t[0] == '+') && t[1] == ' ')
                k = 2;
            else {
                std::size_t d = 0;
                while (d < t.size() && std::isdigit(static_cast<unsigned char>(t[d]))) ++d;
                if (d > 0 && d + 1 < t.size() && (t[d] == '.' || t[d] == ')') && t[d + 1] == ' ') {
                    k = d + 2;
                    ordered = true;
                }
            }
            if (k > 0) {
                const float levelIndent =
                    em * 1.2f *
                    static_cast<float>(1 + indent / 2); // NOLINT(bugprone-integer-division): whole levels intended
                std::string content = t.substr(k);
                std::string bullet = ordered ? t.substr(0, k - 1) : "\xE2\x80\xA2"; // "1." or "•"
                bool task = false, done = false;
                if (content.rfind("[ ] ", 0) == 0 || content.rfind("[x] ", 0) == 0 || content.rfind("[X] ", 0) == 0) {
                    task = true;
                    done = content[1] != ' ';
                    content = content.substr(4);
                }
                ImGui::Indent(levelIndent);
                if (task)
                    ImGui::TextColored(done ? p.success : p.textMuted, "%s",
                                       done ? ICON_FA_SQUARE_CHECK : ICON_FA_SQUARE);
                else
                    ImGui::TextColored(p.textMuted, "%s", bullet.c_str());
                ImGui::SameLine();
                ImGui::BeginGroup();
                renderInline(done ? "~~" + content + "~~" : content, ctx, done ? ImGui::GetColorU32(p.textMuted) : 0);
                ImGui::EndGroup();
                ImGui::Unindent(levelIndent);
            } else {
                renderInline(t, ctx);
            }
        }
        ImGui::PopID();
    }
}

} // namespace MyApp

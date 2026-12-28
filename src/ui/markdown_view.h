#pragma once

// Renders Obsidian-flavoured markdown with ImGui: headings, emphasis, lists and tasks,
// quotes and callouts, tables, code, images, ![[embeds]], [[links]], #tags and clickable
// dice notation. Obsidian plugin blocks (Leaflet, Calendarium, ...) show as placeholders.

#include "core/rng.h"
#include "core/vault.h"
#include "ui/textures.h"

#include <functional>
#include <string>
#include <vector>

namespace MyApp {

struct MarkdownContext {
    const dnd::VaultIndex* vault = nullptr; // for resolving links and embeds (optional)
    std::string notePath;                   // note being shown, relative to the vault
    dnd::Rng* rng = nullptr;                // enables clickable dice notation

    std::function<void(const std::string& path)> openNote;     // clicked a link to an existing note
    std::function<void(const std::string& target)> createNote; // clicked a link to a missing note
    std::function<void(const std::string& tag)> openTag;       // clicked a #tag
    // Called for fenced code blocks; return true if the block was drawn (e.g. statblocks).
    std::function<bool(const std::string& language, const std::string& code)> customBlock;

    // Called for [text](address) links and ![text](address) pictures, before anything else; return true if handled.
    std::function<bool(const std::string& address)> openLink;
    std::function<Texture(const std::string& address)> picture;
    std::function<void(const std::string& address)> openPicture; // clicked one of those

    int depth = 0; // embed nesting
    // When set, each top-level heading's y (window cursor position, before its spacing) is appended, in order:
    // a table of contents scrolls to them (#362).
    std::vector<float>* headingY = nullptr;
};

void RenderMarkdown(const std::string& markdown, MarkdownContext& ctx);

// Finds dice expressions such as "2d6+3", "d20" or "4d8 - 1" in text; used for clickable dice.
bool LooksLikeDice(const std::string& word);

} // namespace MyApp

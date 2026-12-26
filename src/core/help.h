#pragma once

// The help pages (#228): docs/help/*.md, built into the app (cmake/embed_help.cmake) and shown beside the page they're
// about. The docs site is made from the same files.

#include <string>
#include <vector>

namespace dnd {

struct HelpFile {
    const char* name; // "vault.md", "home.png"
    const unsigned char* data;
    unsigned long size;
};
extern const HelpFile kHelpFiles[]; // ends with a null name

struct HelpHeading {
    int level = 0;
    std::string text, anchor; // "Plan ahead", "plan-ahead"
    std::string body;         // what's under it, up to the next heading
};

struct HelpPage {
    std::string id;                  // the file's name without ".md"
    std::string title, section;      // "Characters", "Play"
    int order = 0;                   // in its section
    std::vector<std::string> covers; // app pages, each with an optional heading: "characters", "dice#dice"
    std::string text;                // Markdown, one line for each paragraph and list item
    std::vector<HelpHeading> headings;
};

HelpPage parseHelpPage(const std::string& id, const std::string& file);
// Lines that go on in the next one of the file joined: the app starts a new line for each.
std::string joinHelpLines(const std::string& markdown);
std::string helpAnchor(const std::string& heading); // as GitHub makes them

const std::vector<HelpPage>& helpPages(); // by section, then order
const HelpPage* findHelp(const std::string& id);
// "vault" or "encounter#plan-ahead" for an app page; "" when no help covers it.
std::string helpFor(const std::string& appPage);
// The bundled picture of that file name; nullptr when there's none.
const HelpFile* helpPicture(const std::string& name);

struct HelpHit {
    std::string link;  // "encounter#plan-ahead"
    std::string title; // "Encounters and combat: Plan ahead"
    std::string text;  // some words around the match; "" when the title matches
};
// Pages and headings with every word of the query, titles first.
std::vector<HelpHit> searchHelp(const std::string& query, std::size_t limit);

} // namespace dnd

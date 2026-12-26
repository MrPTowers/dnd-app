#include "test_framework.h"

#include "core/help.h"
#include "core/shortcuts.h"
#include "core/storage.h"

#include <algorithm>
#include <regex>
#include <set>

using namespace dnd;

TEST(help_files_read) {
    const HelpPage p = parseHelpPage("x", "---\ntitle: A page\nsection: Play\norder: 5\npages: dice#dice, dc\n---\n"
                                          "One line\ngoes on.\n\n## The first step\n- an item\n  goes on\n- next\n\n"
                                          "```\nkept\nas is\n```\nAfter.\n");
    CHECK(p.title == "A page" && p.section == "Play" && p.order == 5 && p.covers.size() == 2);
    CHECK(p.text ==
          "One line goes on.\n\n## The first step\n- an item goes on\n- next\n\n```\nkept\nas is\n```\nAfter.");
    CHECK(p.headings.size() == 2 && p.headings[1].anchor == "the-first-step");
    CHECK(helpAnchor("It doesn't open on a phone") == "it-doesnt-open-on-a-phone");
}

// Nothing in the help leads nowhere, and every page of the app has some.
TEST(help_is_whole) {
    CHECK(helpPages().size() > 20 && helpPages().front().id == "getting-started");
    const auto there = [](const std::string& link) {
        const std::size_t hash = link.find('#');
        const HelpPage* page = findHelp(link.substr(0, hash));
        return page && (hash == std::string::npos ||
                        std::any_of(page->headings.begin(), page->headings.end(),
                                    [&](const HelpHeading& h) { return h.anchor == link.substr(hash + 1); }));
    };
    static const std::regex link(R"(\]\(([^)]+)\))");
    for (const HelpPage& p : helpPages()) {
        CHECK(!p.title.empty() && !p.section.empty() && p.order > 0);
        for (std::sregex_iterator it(p.text.begin(), p.text.end(), link), end; it != end; ++it) {
            std::string to = (*it)[1];
            if (to.rfind("https://", 0) == 0) continue;
            bool ok = false;
            if (to.rfind("../screenshots/", 0) == 0)
                ok = helpPicture(to.substr(15)) != nullptr;
            else if (const std::size_t md = to.find(".md"); md != std::string::npos)
                ok = there(to.erase(md, 3));
            if (!ok) std::printf("  %s: %s\n", p.id.c_str(), std::string((*it)[1]).c_str());
            CHECK(ok);
        }
    }
    const std::string app = readFile(std::string(DND_ASSETS_DIR) + "/../src/ui/application.cpp").value_or("");
    static const std::regex page(R"re(\{"(\w+)", ICON_FA)re");
    std::set<std::string> ids;
    for (std::sregex_iterator it(app.begin(), app.end(), page), end; it != end; ++it) ids.insert((*it)[1]);
    CHECK(ids.size() > 20);
    ids.erase("gallery"); // for developers
    for (const std::string& id : ids) {
        if (!there(helpFor(id))) std::printf("  no help for the page %s\n", id.c_str());
        CHECK(there(helpFor(id)));
    }
}

TEST(help_search) {
    const auto hits = searchHelp("plan ahead", 5);
    CHECK(!hits.empty() && hits[0].link == "encounter#plan-ahead" && hits[0].text.empty());
    const auto text = searchHelp("cloudflare token", 5);
    CHECK(!text.empty() && text[0].link == "player-pages#set-up-pages-anywhere" && !text[0].text.empty());
    CHECK(searchHelp("zzzz", 5).empty() && searchHelp(" ", 5).empty());
}

TEST(the_help_lists_the_default_shortcuts) {
    const std::string block = "```shortcuts\n" + defaultShortcutText() + "```";
    const bool same = findHelp("shortcuts")->text.find(block) != std::string::npos;
    if (!same) std::printf("  docs/help/shortcuts.md should have:\n%s\n", block.c_str());
    CHECK(same);
}

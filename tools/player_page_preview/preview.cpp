#include "core/character.h"
#include "core/player_sheet.h"
#include "core/reference.h"
#include <map>
#include <filesystem>
#include <fstream>
#include <sstream>
// Player page preview: writes the page as one static .html with a campaign's characters built in, so headless
// Edge can render it from a file (no app or server). The owner's page shows their own sheet; the rest are the
// party's public sheets. The check script (overflow_check.js) is added too: it writes a hidden
// <pre id="overflow-report"> listing content that doesn't fit (see scripts/check_player_page.sh).
// Usage: player_page_preview <characters folder> <out.html> <owner's name> <overflow_check.js> [5etools data folder]
// With the 5etools folder, the spells get their details (time, range, dice, upcasting) as in the app.
int main(int argc, char** argv) {
    // Query string: ?shown=<character name or #table>&tab=<actions|spells|...> picks what the page opens on.
    if (argc < 5) return 1;
    std::vector<dnd::Character> chars;
    for (auto& e : std::filesystem::directory_iterator(argv[1])) {
        if (e.path().extension() != ".json") continue;
        std::ifstream f(e.path());
        std::stringstream ss;
        ss << f.rdbuf();
        if (auto c = dnd::characterFromJson(ss.str())) chars.push_back(*c);
    }
    // Each character's spell text, as the app sends it (characters_page.cpp buildPartySheets).
    std::map<std::string, std::map<std::string, std::string>> spellText;
    if (argc > 5) {
        const dnd::ReferenceData data = dnd::loadReference(argv[5]);
        for (const auto& c : chars)
            for (const auto& spell : c.spells)
                if (const dnd::RefEntry* e = data.find(dnd::RefKind::Spell, spell.name, "", dnd::spellEdition(c, spell) == 2024))
                    spellText[c.name][spell.name] = dnd::referenceNoteText(*e);
    }
    std::string list = "[";
    for (auto& c : chars)
        if (c.name == argv[3]) list += "{\"own\":true,\"sheet\":" + dnd::playerSheetJson(c, spellText[c.name], {}, true) + "}";
    for (auto& c : chars)
        if (c.name != argv[3])
            list += std::string(list.size() > 1 ? "," : "") + "{\"own\":false,\"sheet\":" + dnd::playerSheetJson(c, spellText[c.name], {}, false) + "}";
    list += "]";
    // A shared Reference collection with a long name, so the Collections tab is checked too (?shown=%23collections).
    const std::string collections =
        R"j([{"id":"c1","name":"Shop stock: The Gilded Anvil, the finest smithy in all of Phandalin","entries":[)j"
        R"j({"n":"Rope, Hempen (50 feet)","k":"Item","s":"PHB","t":"*Adventuring gear*\n\nRope has 2 hit points."},)j"
        R"j({"n":"Goblin Warrior with an unusually long name for testing","k":"Monster","s":"XMM","t":"**Armor Class** 15"}]}])j";
    const std::string live = "{\"v\":\"1\",\"wait\":600000,\"appOnline\":true,\"party\":" + list +
                             ",\"feed\":[],\"view\":{\"collections\":" + collections + "}}";
    std::string page = dnd::playerPageHtml();
    const std::string stub = "<script>const __live=" + live +
        ";window.fetch=async(u)=>{u=String(u);if(u.startsWith('live.json'))return new Response(JSON.stringify(__live));"
        "return new Response('{}');};</script>";
    std::ifstream checkFile(argv[4]);
    std::stringstream check;
    check << checkFile.rdbuf();
    page.insert(page.find("<style>"), stub + "<script>" + check.str() + "</script>");
    std::ofstream(argv[2]) << page;
}

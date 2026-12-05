#include "core/character.h"
#include "core/player_sheet.h"
#include <filesystem>
#include <fstream>
#include <sstream>
// Player page preview: writes the page as one static .html with a campaign's characters built in, so headless
// Edge can render it from a file (no app or server). The owner's page shows their own sheet; the rest are the
// party's public sheets. The check script (overflow_check.js) is added too: it writes a hidden
// <pre id="overflow-report"> listing content that doesn't fit (see scripts/check_player_page.sh).
// Usage: player_page_preview <characters folder> <out.html> <owner's name> <overflow_check.js>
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
    std::string list = "[";
    for (auto& c : chars)
        if (c.name == argv[3]) list += "{\"own\":true,\"sheet\":" + dnd::playerSheetJson(c, {}, {}, true) + "}";
    for (auto& c : chars)
        if (c.name != argv[3])
            list += std::string(list.size() > 1 ? "," : "") + "{\"own\":false,\"sheet\":" + dnd::playerSheetJson(c, {}, {}, false) + "}";
    list += "]";
    const std::string live = "{\"v\":\"1\",\"wait\":600000,\"appOnline\":true,\"party\":" + list + ",\"feed\":[],\"view\":{}}";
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

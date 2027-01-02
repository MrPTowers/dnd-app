#include "test_framework.h"

#include "core/map_route.h"
#include "core/note_links.h"
#include "core/routes_note.h"
#include "core/vault.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
std::string route(const std::string& name) {
    dnd::SavedRoute r;
    r.name = name;
    r.map = "A.png";
    r.points = {{0, 0}, {30, 40}, {60, 80}};
    r.stops = {"Port", "", "W/Places/Elm"};
    return dnd::routeNoteText(r, {0.5, "mi"});
}
} // namespace

TEST(routes_note_links_routes_and_maps) {
    const fs::path root = "test_routes_note";
    fs::remove_all(root);
    fs::create_directories(root / ".obsidian");
    dnd::VaultIndex vault;
    write(root / "W/Places/Port.md", "A port.\n");
    CHECK(vault.open(root.string()));
    CHECK(dnd::findRoutesNote(vault).empty() && dnd::routesNoteText("", vault, "W/Routes/Routes.md").empty());

    write(root / "W/Routes/pass.md", route("pass"));
    write(root / "W/Routes/Coast road.md", route("Coast road"));
    write(root / "X/Coast road.md", route("Coast road"));
    write(root / "Templates/Route.md", route("Route"));
    dnd::MapPlaces places;
    places.map = "A.png";
    places.places = {{"Port", {1, 2}, "Port"}};
    write(root / "W/Maps/Map - A.md", dnd::mapNoteText(places));
    vault.refresh();
    const std::string path = "W/Routes/Routes.md";
    const std::string made = dnd::routesNoteText("", vault, path);
    CHECK(has(made, "  - dnd-toolbox/routes\n") && has(made, "- [[pass]]\n") && !has(made, "[[Route]]"));
    CHECK(has(made, "- [[W/Routes/Coast road|Coast road]]\n- [[X/Coast road|Coast road]]\n- [[pass]]\n"));
    CHECK(has(made, "## Maps\n\n- [[Map - A]]\n"));
    write(root / path, made);
    vault.refresh();
    CHECK(dnd::findRoutesNote(vault) == path && dnd::routesNoteText(made, vault, path) == made);
    // The places aren't linked in the text, and still know which maps and routes they're on.
    CHECK(vault.find("W/Maps/Map - A.md")->links.size() == 1); // its picture
    CHECK(vault.backlinks("W/Places/Port.md").size() == 5);    // the template too

    // What the user wrote stays, a deleted route goes.
    std::string own = made;
    own.replace(own.find("- [[pass]]\n"), 11, "- [[pass]]\n- [[Port]] is where they start\n\nMy words.\n");
    fs::remove(root / "W/Routes/pass.md");
    vault.refresh();
    const std::string after = dnd::routesNoteText(own, vault, path);
    CHECK(!has(after, "[[pass]]") && has(after, "- [[Port]] is where they start\n\nMy words.\n"));
    CHECK(dnd::routesNoteText(after, vault, path) == after);

    // Renaming a place with the app: the route's words follow its block.
    const auto moved = dnd::relinkVault(vault, {{"W/Places/Port.md", "W/Places/Haven.md"}});
    const auto it = moved.contents.find("W/Routes/Coast road.md");
    CHECK(it != moved.contents.end());
    if (it != moved.contents.end())
        CHECK(has(it->second, "| 1 | Haven | Waypoint 2 |") && has(it->second, "| 2 | Waypoint 2 | Elm |") &&
              has(it->second, "**Stops:** Haven, Elm\n") && has(it->second, "stops: Haven; ; W/Places/Elm\n") &&
              !has(it->second, "Port"));
    fs::remove_all(root);
}

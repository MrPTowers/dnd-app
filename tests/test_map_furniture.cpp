#include "test_framework.h"

#include "core/map_furniture.h"

#include <cctype>
#include <set>
#include <string>

namespace {
// How many pixels a drawing changed on a white canvas.
int inked(const dnd::Canvas& c) {
    int n = 0;
    for (std::size_t i = 0; i < c.px.size(); i += 4)
        if (c.px[i] != 255 || c.px[i + 1] != 255 || c.px[i + 2] != 255) ++n;
    return n;
}
} // namespace

TEST(map_furniture_catalog) {
    const auto& kinds = dnd::furnitureKinds();
    CHECK(kinds.size() >= 50);
    std::set<std::string> ids;
    for (const auto& k : kinds) {
        CHECK(ids.insert(k.id).second); // no two the same
        CHECK(k.w >= 1 && k.h >= 1 && k.w <= 3 && k.h <= 3);
        CHECK(dnd::furnitureKind(k.id) == &k);
        // Every kind is drawn, in both looks and every turn, inside its box.
        for (const bool ink : {true, false})
            for (int rot = 0; rot < 4; ++rot) {
                const int px = 40, bw = (rot % 2 ? k.h : k.w) * px, bh = (rot % 2 ? k.w : k.h) * px;
                dnd::Canvas c(bw + 2 * px, bh + 2 * px);
                CHECK(dnd::drawFurniture(c, k.id, px, px, bw, bh, rot, ink, 7));
                CHECK(inked(c) > 20);
                // Nothing drawn far outside the box (a pixel of soft edge allowed).
                int outside = 0;
                for (int y = 0; y < c.h; ++y)
                    for (int x = 0; x < c.w; ++x) {
                        const bool far = x < px - 3 || y < px - 3 || x >= px + bw + 3 || y >= px + bh + 3;
                        const std::uint8_t* p = &c.px[(static_cast<std::size_t>(y) * c.w + x) * 4];
                        if (far && (p[0] != 255 || p[1] != 255 || p[2] != 255)) ++outside;
                    }
                CHECK(outside == 0);
            }
    }
    CHECK(!dnd::furnitureKind("spaceship"));
    dnd::Canvas c(10, 10);
    CHECK(!dnd::drawFurniture(c, "spaceship", 0, 0, 10, 10, 0, true, 1));
    // Sensible defaults: a bookshelf blocks sight and movement, a table only movement, rubble-like things are
    // difficult terrain.
    CHECK(dnd::furnitureKind("bookshelf")->blocksSight && dnd::furnitureKind("bookshelf")->blocksMove);
    CHECK(dnd::furnitureKind("table")->blocksMove && !dnd::furnitureKind("table")->blocksSight);
    CHECK(dnd::furnitureKind("bonepile")->difficult && !dnd::furnitureKind("bonepile")->blocksMove);
}

#include "core/map_generator.h"
#include "core/map_key.h"

#include <nlohmann/json.hpp>

TEST(map_furniture_roles) {
    // Every map type furnishes its rooms by role: each room gets a name, and pieces stand in it without blocking the
    // way through.
    for (const auto type : {dnd::MapType::Dungeon, dnd::MapType::Tavern, dnd::MapType::Temple, dnd::MapType::Cave,
                            dnd::MapType::Sewer, dnd::MapType::Ship, dnd::MapType::Castle})
        for (std::uint32_t seed = 1; seed <= 6; ++seed) {
            dnd::GenOptions o;
            o.type = type;
            o.seed = seed;
            const auto m = dnd::generateMap(o);
            int named = 0;
            for (const auto& r : m.rooms) named += r.name.empty() ? 0 : 1;
            CHECK(named == static_cast<int>(m.rooms.size()) || type == dnd::MapType::Castle);
            int catalog = 0;
            for (const auto& p : m.props) {
                if (!dnd::furnitureKind(p.kind)) continue;
                ++catalog;
                CHECK(p.rot >= 0 && p.rot <= 3);
                // On walkable ground, in one room.
                const int cx = static_cast<int>(p.x + p.w / 2), cy = static_cast<int>(p.y + p.h / 2);
                CHECK(m.tile(cx, cy) != dnd::kRock);
            }
            CHECK(catalog > 0);
        }
    // Density: cluttered places more than sparse.
    std::size_t sparse = 0, cluttered = 0;
    for (std::uint32_t seed = 1; seed <= 5; ++seed) {
        dnd::GenOptions o;
        o.seed = seed;
        o.density = 0;
        sparse += dnd::generateMap(o).props.size();
        o.density = 2;
        cluttered += dnd::generateMap(o).props.size();
    }
    CHECK(cluttered > sparse * 3 / 2);
    // The density is kept with the map.
    dnd::GenOptions o;
    o.density = 2;
    const auto m = dnd::generateMap(o);
    CHECK(dnd::generatedMapFromJson(dnd::generatedMapJson(m))->options.density == 2);
    CHECK(dnd::generatedMapFromJson(dnd::generatedMapJson(m))->props.size() == m.props.size());
}

TEST(map_furniture_key_lines) {
    // A key line names the room's notable pieces.
    dnd::GenOptions o;
    o.seed = 5;
    auto m = dnd::generateMap(o);
    dnd::generateMapKey(m, 3, 4, {}, 9);
    int naming = 0;
    for (const auto& r : m.rooms) {
        for (const auto& k : dnd::furnitureKinds()) {
            std::string name = k.name;
            for (auto& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (r.key.find(name.substr(0, name.size() - 1)) != std::string::npos ||
                r.key.find(k.name) != std::string::npos) {
                ++naming;
                break;
            }
        }
    }
    CHECK(naming >= static_cast<int>(m.rooms.size()) / 2);
}

TEST(map_furniture_effects) {
    // A table blocks movement but not sight: no walls round it. A bookshelf gets walls. Bones are difficult terrain.
    dnd::GenOptions o;
    o.seed = 5;
    auto m = dnd::generateMap(o);
    m.props.clear();
    m.extraWalls.clear();
    dnd::rebuildWalls(m);
    const std::size_t bare = m.walls.size();
    m.props.push_back({"table", 2, 2, 2, 1, true, 0});
    dnd::setDefaultEffects(m.props.back());
    CHECK(!m.props.back().sight && !m.props.back().difficult);
    dnd::rebuildWalls(m);
    CHECK(m.walls.size() == bare);
    CHECK(dnd::generatedCellBlocked(m, 2, 2) && dnd::generatedCellBlocked(m, 3, 2) &&
          !dnd::generatedCellBlocked(m, 4, 2));
    m.props.push_back({"bookshelf", 6, 6, 2, 1, true, 0});
    dnd::setDefaultEffects(m.props.back());
    CHECK(m.props.back().sight);
    dnd::rebuildWalls(m);
    CHECK(m.walls.size() == bare + 4);
    m.props.push_back({"bonepile", 9, 9, 1, 1, false, 0});
    dnd::setDefaultEffects(m.props.back());
    CHECK(m.props.back().difficult && !dnd::generatedCellBlocked(m, 9, 9));
    // Older kinds: sight as they block (a tree), rubble difficult.
    dnd::GenProp tree{"tree", 0, 0, 1, 1, true};
    dnd::setDefaultEffects(tree);
    CHECK(tree.sight);
    dnd::GenProp rubble{"rubble", 0, 0, 1, 1, false};
    dnd::setDefaultEffects(rubble);
    CHECK(rubble.difficult && !rubble.sight);
    // A piece switched by hand keeps its effects through saving.
    m.props.back().blocks = true;
    m.props.back().sight = true;
    m.props.back().difficult = false;
    const auto back = dnd::generatedMapFromJson(dnd::generatedMapJson(m));
    CHECK(back && back->props.back().blocks && back->props.back().sight && !back->props.back().difficult);
    CHECK(!back->props[0].sight && back->props[1].sight);
    // A map saved before #519 (no "sight"): a blocking table doesn't block sight, a tree does.
    auto j = nlohmann::json::parse(dnd::generatedMapJson(m));
    for (auto& p : j["props"]) {
        p.erase("sight");
        p.erase("difficult");
    }
    j["props"].push_back({{"kind", "tree"}, {"box", {1, 1, 1, 1}}, {"blocks", true}});
    const auto old = dnd::generatedMapFromJson(j.dump());
    CHECK(old && !old->props[0].sight && old->props[1].sight && old->props.back().sight);
    CHECK(old->props[2].difficult);
}

TEST(map_furniture_editing) {
    dnd::GenOptions o;
    o.seed = 5;
    auto m = dnd::generateMap(o);
    m.props.clear();
    dnd::rebuildWalls(m);
    const std::size_t bare = m.walls.size();
    // An open 3x3 spot in room 1.
    const auto& r = m.rooms[0];
    const int x = r.x, y = r.y;
    // Placing: a bookshelf (2x1) with its kind's effects and walls; not onto rock.
    const int i = dnd::placeGeneratedProp(m, "bookshelf", x, y, 0);
    CHECK(i == 0 && m.props[0].blocks && m.props[0].sight && m.walls.size() == bare + 4);
    CHECK(dnd::placeGeneratedProp(m, "bookshelf", x - 1, y - 1, 0) == -1); // the wall's rock
    CHECK(dnd::placeGeneratedProp(m, "spaceship", x, y + 2, 0) == -1);
    CHECK(dnd::generatedPropAt(m, x + 1.5, y + 0.5) == 0 && dnd::generatedPropAt(m, x + 0.5, y + 2.5) == -1);
    // Turning: 2x1 becomes 1x2 about its top-left.
    CHECK(dnd::turnGeneratedProp(m, 0));
    CHECK(m.props[0].rot == 1 && m.props[0].h > m.props[0].w);
    CHECK(dnd::generatedPropAt(m, x + 0.5, y + 1.5) == 0);
    // Moving by whole squares; never off open ground.
    CHECK(dnd::moveGeneratedProp(m, 0, 1, 0));
    CHECK(dnd::generatedPropAt(m, x + 1.5, y + 1.5) == 0);
    CHECK(!dnd::moveGeneratedProp(m, 0, -50, 0));
    CHECK(!dnd::moveGeneratedProp(m, 3, 1, 0));
    // Turned four times it's back as it was.
    for (int k = 0; k < 3; ++k) CHECK(dnd::turnGeneratedProp(m, 0));
    CHECK(m.props[0].rot == 0 && m.props[0].w > m.props[0].h);
    // Deleting takes its walls away.
    CHECK(dnd::deleteGeneratedProp(m, 0));
    CHECK(m.props.empty() && m.walls.size() == bare && !dnd::deleteGeneratedProp(m, 0));
}

#include "core/town_rows.h"
#include "test_framework.h"

#include <algorithm>
#include <cmath>
#include <set>

using namespace dnd;

namespace {

const TownView kCorner{3, false}, kAbove{3, true};
HouseMix common() {
    HouseMix m;
    m.kinds = neighborhoods()[1].kinds;
    return m;
}
// How far a building's front is from a line across the ground, in units; and which way it looks.
double ahead(const MapStamp& s, const TownView& v, double x, double y) {
    const auto [gx, gy] = toGround((x - s.x) / v.unit, (y - s.y) / v.unit, v.above);
    return -gx * std::sin(s.turn) + gy * std::cos(s.turn);
}
bool in(const MapPoints& around, double x, double y) {
    bool in = false;
    for (std::size_t i = 0; i < around.size(); ++i) {
        const auto &a = around[i], &b = around[(i + 1) % around.size()];
        if ((a.second <= y) != (b.second <= y) &&
            x < a.first + (y - a.second) / (b.second - a.second) * (b.first - a.first))
            in = !in;
    }
    return in;
}

} // namespace

TEST(the_ground_of_a_city_goes_there_and_back) {
    for (const bool above : {false, true}) {
        const auto [gx, gy] = toGround(12, -7, above);
        const auto [x, y] = toPicture(gx, gy, above);
        CHECK(std::fabs(x - 12) < 1e-6 && std::fabs(y + 7) < 1e-6);
    }
    CHECK(std::fabs(facing(0, 1, true)) < 1e-9); // a building looks down to begin with
}

TEST(every_neighborhood_has_buildings_that_exist) {
    for (const auto& n : neighborhoods()) {
        CHECK(!n.kinds.empty());
        for (const auto& [id, often] : n.kinds) {
            CHECK(findStamp(id) != nullptr && often > 0);
            CHECK(std::any_of(rowKinds().begin(), rowKinds().end(), [&](const auto& k) { return k.first == id; }));
        }
    }
}

TEST(a_row_stands_beside_its_line_and_looks_at_it) {
    for (const TownView& v : {kCorner, kAbove})
        for (const int side : {1, -1}) {
            const auto row = houseRow({{100, 300}, {1300, 300}}, side, common(), v, 5);
            CHECK(row.size() > 10);
            for (const MapStamp& s : row) {
                CHECK(side > 0 ? s.y > 300 : s.y < 300); // right of the way it goes, or left
                CHECK(ahead(s, v, s.x, 300) > 0);
                CHECK(std::fabs(s.size - 3) < 1e-9);
            }
            CHECK(houseRow({{100, 300}, {1300, 300}}, side, common(), v, 5) == row); // the preview is what's placed
            CHECK(houseRow({{100, 300}, {1300, 300}}, side, common(), v, 6) != row);
        }
    CHECK(houseRow({{100, 300}, {105, 300}}, 1, common(), kAbove, 5).empty()); // no room
    CHECK(houseRow({{100, 300}, {1300, 300}}, 1, {}, kAbove, 5).empty());      // nothing ticked
}

TEST(rows_along_a_street_leave_it_free) {
    MapPath street = newPath(PathKind::PavedStreet);
    street.points = {{100, 300}, {500, 380}, {900, 260}, {1300, 320}};
    street.width = street.widthEnd = 44;
    const double whole = static_cast<double>(pathLine(street).back().along);
    for (const TownView& v : {kCorner, kAbove})
        for (const int side : {1, -1}) {
            const auto row = houseRow(rowBeside(street, side, 0, whole, v), side, common(), v, 9);
            CHECK(row.size() > 8);
            for (const MapStamp& s : row)
                for (const auto& [x, y] : groundOf(s, v.above)) CHECK(besidePath(street, x, y) > -1);
            const auto part = houseRow(rowBeside(street, side, 100, 400, v), side, common(), v, 9);
            CHECK(!part.empty() && part.size() < row.size());
        }
    const auto below = streetSide({street}, 500, 440, 200), over = streetSide({street}, 500, 330, 200);
    CHECK(below && below->side == 1 && over && over->side == -1);
    CHECK(!streetSide({street}, 500, 900, 200));
    MapPath square = newPath(PathKind::CobbleSquare);
    square.points = {{0, 0}, {300, 0}, {300, 300}, {0, 300}};
    for (int turned = 0; turned < 2; ++turned) { // whichever way around it was drawn, and in it or beside it
        for (const double y : {-20.0, 20.0}) {
            const auto top = streetSide({square}, 150, y, 100);
            CHECK(top && std::fabs(top->to - top->from - 300) < 0.1);
            for (const auto& p : rowBeside(square, top->side, top->from, top->to, kCorner)) CHECK(p.second < 0);
        }
        std::reverse(square.points.begin(), square.points.end());
    }
}

TEST(blocks_stay_in_their_outline) {
    const MapPoints outline = {{100, 120}, {900, 60}, {960, 640}, {180, 700}};
    for (const TownView& v : {kCorner, kAbove}) {
        std::size_t count[3] = {};
        for (const BlockFill fill : {BlockFill::Edge, BlockFill::Rows, BlockFill::Loose}) {
            const auto block = houseBlock(outline, fill, common(), v, 3);
            count[static_cast<int>(fill)] = block.size();
            std::set<std::string> kinds;
            for (const MapStamp& s : block) {
                CHECK(in(outline, s.x, s.y));
                kinds.insert(s.id);
                for (const auto& [x, y] : groundOf(s, v.above)) { // a little further in
                    CHECK(in(outline, x + (530 - x) * 0.02, y + (380 - y) * 0.02));
                }
            }
            CHECK((kinds.count("citytree") > 0) == (fill == BlockFill::Loose));
            CHECK(houseBlock({outline.rbegin(), outline.rend()}, fill, common(), v, 3).size() > block.size() / 2);
        }
        CHECK(count[0] > 10 && count[1] > count[0]); // rows fill the middle too
        CHECK(count[2] > 5);
    }
}

TEST(canal_pieces_snap_onto_a_canal) {
    MapPath canal = newPath(PathKind::Canal);
    canal.width = canal.widthEnd = 57;
    canal.points = {{100, 200}, {900, 200}};
    for (const bool above : {false, true}) {
        MapStamp lock;
        lock.id = "citycanal";
        lock.variant = 3;
        lock.x = 400, lock.y = 215;
        CHECK(snapToCanal(lock, {canal}, above, 40));
        CHECK(std::fabs(lock.x - 400) < 1 && std::fabs(lock.y - 200) < 0.01);
        CHECK(std::fabs(std::remainder(lock.turn - facing(1, 0, above), 3.14159265)) < 0.01);
        if (above) CHECK(std::fabs(lock.size - 3) < 0.01);
        MapStamp end = lock;
        end.x = 105;
        CHECK(snapToCanal(end, {canal}, above, 40) && end.x > 150); // it doesn't stick out
        MapStamp basin = lock;
        basin.variant = 2;
        basin.x = 80, basin.y = 210;
        CHECK(snapToCanal(basin, {canal}, above, 40));
        CHECK(basin.x < 100 && std::fabs(basin.y - 200) < 0.01); // past its end
        basin.x = 400;
        CHECK(!snapToCanal(basin, {canal}, above, 40));
        lock.variant = 1;
        CHECK(!snapToCanal(lock, {canal}, above, 40));
        lock.id = "cityshop";
        CHECK(!snapToCanal(lock, {canal}, above, 40));
    }
}

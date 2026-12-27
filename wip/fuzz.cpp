#include <array>
#include "core/map_generator.h"
#include "core/map_slab.h"
#include <cstdio>
#include <cstdlib>
int main(int c, char** v) {
    const int t = std::atoi(v[1]); int n = 0;
    for (unsigned s = 1; s <= 25; ++s)
        for (auto [w, h, r] : {std::array<int, 3>{10, 10, 2}, {20, 20, 6}, {35, 35, 12}, {12, 60, 8}, {60, 12, 8}, {50, 50, 20}}) {
            dnd::GenOptions o; o.type = (dnd::MapType)t; o.seed = s; o.width = w; o.height = h; o.rooms = r; o.density = s % 3;
            std::fprintf(stderr, "type %d seed %u %dx%d\n", t, s, w, h);
            auto m = dnd::generateMap(o); auto b = dnd::buildMapSlab(m); n += b.parts.size();
            if (s < 4) dnd::renderGeneratedMap(m, 12);
        }
    std::printf("type %d ok %d\n", t, n);
}

#pragma once

// Parts that stamps share (#261): houses, towers, openings, trees, rocks. Inside the stamps' own files only.

#include "core/stamp_model.h"

#include <functional>

namespace dnd::stamps {

inline constexpr Paint kStone{Stuff::Stone, 0xb5a792}, kPlaster{Stuff::Plaster, 0xd9c49c}, kWood{Stuff::Wood, 0x7a5334},
    kDark{Stuff::Dark, 0x2a1c14}, kSlate{Stuff::Tiles, 0x5f6f8c}, kThatch{Stuff::Thatch, 0xb08a3c},
    kBrown{Stuff::Tiles, 0x8c5a34}, kLeaf{Stuff::Leaf, 0x5a6b2c}, kRock{Stuff::Rock, 0x8f877a};

inline Paint mainOf(Stuff s, std::uint32_t c) { return {s, c, true}; }

// An opening on a wall: `x` along it from the left, standing on `z`. Round at the top when `round`.
// `side` 0 looks along y (towards the left of the picture), 1 along x (towards the right).
void opening(Model& m, int side, float wall, float x, float z, float w, float h, bool round, Paint p = kDark);

struct House {
    float x, y; // the middle of its floor
    float turn; // 0: its long side to the left; a quarter turn: its gable to the left
    float len, deep, tall, roof;
    Paint top, wall;
    bool timber, chimney;
};
void house(Model& m, const House& h, int n);

void bush(Model& m, float x, float y, float r, Paint leaf = kLeaf);
void tree(Model& m, float x, float y, float h, Paint leaf = kLeaf); // a round one on a trunk
void fir(Model& m, float x, float y, float h, Paint leaf = {Stuff::Leaf, 0x3f5a34});
void boulder(Model& m, V at, float r, int n, Paint p = kRock);
void roundTower(Model& m, V foot, float r, float h, float spire, Paint wall, Paint top);
void flag(Model& m, V foot, float h, Paint p);
// A wall from one spot to another; its top follows `tops`, evenly spaced (broken walls), or is straight with one.
void wall(Model& m, V from, V to, const std::vector<float>& tops, float thick, Paint p);
void battlements(Model& m, V from, V to, float height, float thick, Paint p); // a town wall with teeth on it
// Ground that rises to `height(x, y)`, from -span to span; nothing where that is below 0.
void ground(Model& m, float span, const std::function<float(float, float)>& height,
            const std::function<Paint(V)>& paint);
void crates(Model& m, float x, float y, float z, int n); // and barrels, a few

} // namespace dnd::stamps

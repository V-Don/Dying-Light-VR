// plant_logic.h - round 22: a potted plant is taken by its stem and its lower leaves too. No engine, no Windows - tested in src/tests/plant_logic_test.cpp.
//
// Test 20, 16:51:47: the hand was on the ficus (its engine box, leaves and all, 0.04 m from the palm), the grip looked at the pot's boxes only (0.87 m) and
// refused three times. So the leaves are a place to hold, and one rule says where they are: the offer, the climb's question and the grip all ask it.
// The grip point is where the hand is (inside the leaves) or the nearest place on them: the pot is never pulled to the hand from afar.
//
// The table: cylinders about the plant's own y axis, metres, in the mesh's frame (the pot's foot at 0), read from the drawn triangles: inside them most of
// the room lies within 8 cm of a leaf or the stem (the ficus: 80-90 %). Leaves that reach further out are not held: a hand there offers nothing either.
#pragma once
#include <cmath>
#include "heavyprop_logic.h"

namespace plant {

using heavy::V3;

// Round 24: the roof bushes hang over ONE side of their pot like a curtain, to 0.8 m below its foot. So a cylinder may stand beside the axis (x, z) and be drawn
// out sideways (hx, hz: a rectangle with round corners r). Measured the same way: 64-96 % of the room in them is leaf, 81-89 % of the leaves lie in them.
struct Tube { float y0 = 0.0f, y1 = 0.0f, r = 0.0f, x = 0.0f, z = 0.0f, hx = 0.0f, hz = 0.0f; };
struct Leaves { const char* mesh; Tube t[5]; int n; };

inline const Leaves* Find(const char* mesh)
{
    static const Leaves kAll[] = {
        { "pot_ficus_a", { { 0.52f, 2.00f, 0.45f }, {} }, 1 },
        { "pot_flower_a", { { 0.20f, 0.45f, 0.20f }, {} }, 1 },
        { "pot_flower_b", { { 0.15f, 0.42f, 0.30f }, {} }, 1 },
        { "pot_flower_in_a", { { 0.05f, 0.22f, 0.20f }, {} }, 1 },
        { "pot_palm_a", { { 0.75f, 1.25f, 0.12f }, { 1.20f, 2.00f, 0.50f } }, 2 },   // the trunk, the crown
        { "plant_a", { { 0.26f, 0.70f, 0.10f, 0.02f }, { 0.68f, 0.98f, 0.18f, 0.00f, -0.05f } }, 2 },
        { "plant_b", { { 0.22f, 0.38f, 0.20f }, { 0.36f, 0.72f, 0.32f } }, 2 },
        { "roof_bush_a", { { -0.80f, -0.45f, 0.15f, 0.00f, 0.82f, 0.25f }, { -0.45f, -0.05f, 0.20f, 0.00f, 0.68f, 0.40f, 0.10f },          // the curtain, from below
                           { -0.05f, 0.35f, 0.20f, 0.00f, 0.60f, 0.45f, 0.08f }, { 0.35f, 0.62f, 0.20f, -0.03f, 0.38f, 0.22f, 0.10f },
                           { 0.36f, 0.56f, 0.20f, 0.00f, -0.05f } }, 5 },                                                                  // over the pot
        { "roof_bush_b", { { -0.74f, -0.45f, 0.13f, 0.05f, 0.40f, 0.10f }, { -0.45f, -0.13f, 0.17f, 0.10f, 0.38f, 0.20f, 0.05f },
                           { -0.13f, 0.20f, 0.18f, 0.13f, 0.32f, 0.20f, 0.03f }, { 0.20f, 0.46f, 0.18f, 0.00f, 0.24f, 0.15f } }, 4 },
    };
    for (const Leaves& p : kAll) {
        int i = 0;
        while (mesh && p.mesh[i] && mesh[i] == p.mesh[i]) { ++i; }
        if (mesh && !p.mesh[i] && (!mesh[i] || mesh[i] == '.')) { return &p; }   // with or without .msh; '#' = a piece of a broken one: no leaves
    }
    return nullptr;
}

// The place on the plant nearest to p (the mesh's frame): p itself when the hand is in the leaves.
inline V3 Nearest(const Leaves& l, V3 p)
{
    V3 best = p;
    float bd = 1e9f;
    for (int i = 0; i < l.n; ++i) {
        const Tube& t = l.t[i];
        const float cx = t.x + std::fmin(std::fmax(p.x - t.x, -t.hx), t.hx), cz = t.z + std::fmin(std::fmax(p.z - t.z, -t.hz), t.hz);
        const float dx = p.x - cx, dz = p.z - cz, d = std::sqrt(dx * dx + dz * dz), k = d > t.r ? t.r / d : 1.0f;
        const V3 q = { cx + dx * k, std::fmin(std::fmax(p.y, t.y0), t.y1), cz + dz * k };
        const float g = heavy::Len(heavy::Sub(q, p));
        if (g < bd) { bd = g; best = q; }
    }
    return best;
}

// The pot is the better hold: the leaves are taken only when they are clearly nearer to the palm than the pot's own surface.
constexpr float kPotFirstM = 0.03f;
inline bool ByLeaves(float potGap, float leafGap) { return std::isfinite(leafGap) && leafGap + kPotFirstM < potGap; }

// The hand goes on moving between the offer and the grip (up to 0.1 s): the grip reaches this much further than the offer, never less.
constexpr float kGripMoreM = 0.05f;

}  // namespace plant

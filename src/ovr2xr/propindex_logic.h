// propindex_logic.h - the prop index's pure rules (unit-tested: src/tests/propindex_logic_test.cpp).
//
// THE PROP INDEX (Jay 2026-12-13: the per-hand "hand scan" is "bad design, and will not work in the world especially if we add the ability
// to move substantially more props, like the light pole, palette of wood, and concrete blocks"). One shared map of the movable world
// around the player, built in the background and asked by every feature that touches props:
//   - a sweep: ONE radius query per update, around one of nine tiles circling the player (a full ring every ~0.3 s); each object is
//     classified ONCE (physics config, mass, box, class, mesh) and level geometry is remembered so it is never classified again;
//   - a grid: 2 m cells over the stored props' WORLD boxes, so a hand asks "what is within r of this point" and gets the props sorted by
//     the distance to their BOX (a long pole or a pallet is grabbed anywhere along it, not at its centre).
#pragma once
#include <cmath>
#include <cstdint>

namespace propidx {

// what an entry is (a bit each, so a query asks for a mask)
enum Kind : unsigned {
    kRunning = 1u,   // single-body physics, simulating now (a crate knocked over, a thrown tank)
    kFrozen = 2u,    // single-body physics config, asleep / fixed (the street's barrels and tanks until something frees them)
    kAnyPhys = kRunning | kFrozen,
    kWeapon = 4u,    // an inventory item lying in the world (a dropped / thrown weapon): ALSO running or frozen - a prop with a shape
};

constexpr float kCell = 2.0f;           // grid cell (m)
constexpr float kTileRadius = 9.0f;     // one sweep query's radius (m)
constexpr float kTileRing = 12.0f;      // the eight outer tiles' distance from the player (m): the map covers ~21 m around
constexpr float kKeepRadius = 26.0f;    // an entry farther than this from the player is dropped
constexpr float kFrozenDensity = 300.0f;   // kg / m3 for a frozen object's guessed mass (a drum is part air)

// the k-th tile's centre offset (k = 0 the player's own, 1..8 the ring), horizontal
inline void TileOffset(int k, float out[3])
{
    out[0] = out[1] = out[2] = 0.0f;
    if (k <= 0) { return; }
    const float a = 0.7853982f * static_cast<float>(k - 1);   // 45 deg steps
    out[0] = kTileRing * std::cos(a);
    out[2] = kTileRing * std::sin(a);
}

// a cell's key from a coordinate triple (wraps into 21 bits per axis - unique within any 4 km)
inline int CellOf(float v) { return static_cast<int>(std::floor(v / kCell)); }
inline uint64_t CellKey(int x, int y, int z)
{
    return (static_cast<uint64_t>(static_cast<uint32_t>(x) & 0x1FFFFF) << 42) | (static_cast<uint64_t>(static_cast<uint32_t>(y) & 0x1FFFFF) << 21) |
           (static_cast<uint64_t>(static_cast<uint32_t>(z) & 0x1FFFFF));
}
inline uint32_t HashKey(uint64_t k)
{
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdull;
    k ^= k >> 33;
    return static_cast<uint32_t>(k);
}
inline uint32_t HashPtr(const void* p, int id) { return HashKey(reinterpret_cast<uintptr_t>(p) ^ (static_cast<uint64_t>(static_cast<uint32_t>(id)) << 48)); }

// the distance from p to a box (0 inside) and the box's closest point
inline float BoxDist(const float p[3], const float mn[3], const float mx[3], float closest[3])
{
    float d2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float c = p[k] < mn[k] ? mn[k] : (p[k] > mx[k] ? mx[k] : p[k]);
        closest[k] = c;
        d2 += (p[k] - c) * (p[k] - c);
    }
    return std::sqrt(d2);
}

// the classification from the physics probe (BodyGrabPhysProbe: 1 read, pending 4 = a single body). 0 = not a prop (level geometry,
// a ragdoll, unreadable).
inline unsigned Classify(int probe, unsigned pending, bool running)
{
    if (probe != 1 || pending != 4) { return 0u; }
    return running ? kRunning : kFrozen;
}

// a frozen object's mass guess from its local box (kg), clamped to 1..2000
inline float GuessMass(const float lmn[3], const float lmx[3])
{
    const float v = std::fabs((lmx[0] - lmn[0]) * (lmx[1] - lmn[1]) * (lmx[2] - lmn[2]));
    const float m = v * kFrozenDensity;
    return m < 1.0f ? 1.0f : (m > 2000.0f ? 2000.0f : m);
}

// a box worth storing: finite, not larger than a house (level chunks report boxes of tens of metres)
inline bool PropBox(const float mn[3], const float mx[3])
{
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(mn[k]) || !std::isfinite(mx[k]) || mx[k] < mn[k] || mx[k] - mn[k] > 12.0f) { return false; }
    }
    return true;
}

// a sorted result list (ascending distance), capacity n: insert (idx, d); false = not kept (full and farther than all)
inline bool InsertSorted(int* idx, float* dist, int& count, int cap, int i, float d)
{
    if (cap <= 0) { return false; }
    if (count == cap && d >= dist[count - 1]) { return false; }
    int at = count < cap ? count : cap - 1;
    while (at > 0 && dist[at - 1] > d) {
        idx[at] = idx[at - 1];
        dist[at] = dist[at - 1];
        --at;
    }
    idx[at] = i;
    dist[at] = d;
    if (count < cap) { ++count; }
    return true;
}

}  // namespace propidx

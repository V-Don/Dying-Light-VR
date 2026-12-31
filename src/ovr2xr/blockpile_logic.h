// blockpile_logic.h - the loose blocks on top of a pallet of concrete blocks (round 22, item 6; tested: src/tests/blockpile_logic_test.cpp).
//
// pallet_bricks_a (750 placed) is ONE mesh: the six blocks that lie loose on its stack are part of it and cannot come off. Each is exactly a brick_a
// (16.3 l, 0.20 x 0.20 x 0.42 m). Jay: "If it is easier to pull a block by putting a separate block in hand, instead of distrubing the whole pile, let's
// do that for now", and "So we cannot grab an infinite amount of blocks": a squeeze on a loose one makes ONE separate brick_a right above it, a pallet
// gives as many as it shows loose, then none. The drawn six stay where they are. Never the stack below them.
#pragma once
#include <cmath>
#include <cstring>

namespace blockpile {

constexpr const char* kPallet = "pallet_bricks_a";
constexpr const char* kBlock = "brick_a";
// read off the mesh (its pieces #2 to #7), its own frame, metres, y up. yaw = the way its length points, degrees from z towards x: two lie askew
struct Loose { float x, z, y0, y1, yaw; };
constexpr Loose kLoose[] = {
    { -0.323f, 0.105f, 1.008f, 1.209f, 0.0f },
    { -0.324f, -0.368f, 1.007f, 1.208f, 0.0f },
    { -0.110f, -0.372f, 1.007f, 1.208f, 0.0f },
    { 0.030f, 0.032f, 1.007f, 1.208f, 83.0f },
    { 0.028f, 0.412f, 1.003f, 1.200f, -43.0f },
    { 0.239f, -0.394f, 1.007f, 1.201f, -20.0f },
};
constexpr float kHalfW = 0.098f, kHalfL = 0.208f, kDeg = 0.01745329f;   // a brick_a, across and along
constexpr int kLooseN = static_cast<int>(sizeof(kLoose) / sizeof(kLoose[0]));
constexpr float kStackTopM = 1.007f;    // the solid stack ends here
constexpr float kReachM = 0.08f;        // the palm to the drawn block: a touch, as for any static thing (propidx::kSwapReachM)
constexpr float kLiftM = 0.008f;        // the new block starts this far above the drawn one: nothing of it is inside the pallet
constexpr float kUprightMin = 0.94f;    // a pallet that lies tilted more than 20 degrees gives nothing

inline bool IsPallet(const char* mesh) { return mesh && std::strcmp(mesh, kPallet) == 0; }

// m = a row-major 3x4 matrix (m[3], m[7], m[11] = where it stands), its columns may be scaled
inline bool Sane(const float m[12])
{
    for (int i = 0; i < 12; ++i) { if (!std::isfinite(m[i])) { return false; } }
    float len[3];
    for (int c = 0; c < 3; ++c) { len[c] = std::sqrt(m[c] * m[c] + m[4 + c] * m[4 + c] + m[8 + c] * m[8 + c]); if (!(len[c] > 0.8f && len[c] < 1.25f)) { return false; } }
    for (int a = 0; a < 3; ++a) {
        const int b = (a + 1) % 3;
        if (std::fabs(m[a] * m[b] + m[4 + a] * m[4 + b] + m[8 + a] * m[8 + b]) > 0.02f * len[a] * len[b]) { return false; }   // not a rotation
    }
    return m[5] / len[1] >= kUprightMin;
}
inline void ToLocal(const float m[12], const float world[3], float out[3])
{
    const float d[3] = { world[0] - m[3], world[1] - m[7], world[2] - m[11] };
    for (int c = 0; c < 3; ++c) { out[c] = (m[c] * d[0] + m[4 + c] * d[1] + m[8 + c] * d[2]) / (m[c] * m[c] + m[4 + c] * m[4 + c] + m[8 + c] * m[8 + c]); }
}
// the loose block nearest a palm (the pallet's own frame) within kReachM of it, -1 = none. A palm lower than the stack's top is on the stack: none.
inline int At(const float p[3], float* gap = nullptr)
{
    int best = -1;
    float bestD = kReachM;
    if (!(p[1] >= kStackTopM)) { return -1; }
    for (int i = 0; i < kLooseN; ++i) {
        const Loose& b = kLoose[i];
        const float sn = std::sin(b.yaw * kDeg), cs = std::cos(b.yaw * kDeg), dx = p[0] - b.x, dz = p[2] - b.z;
        const float q[3] = { std::fmax(std::fabs(dx * cs - dz * sn) - kHalfW, 0.0f), std::fmax(std::fmax(b.y0 - p[1], p[1] - b.y1), 0.0f), std::fmax(std::fabs(dx * sn + dz * cs) - kHalfL, 0.0f) };
        const float s = q[0] * q[0] + q[1] * q[1] + q[2] * q[2];
        const float d = std::sqrt(s);
        if (d <= bestD && (best < 0 || d < bestD)) { best = i; bestD = d; }
    }
    if (gap) { *gap = best >= 0 ? bestD : 1e9f; }
    return best;
}
// where the separate block goes: right above drawn block i, its length along that one's. brick_a stands on its origin, its length is its z axis.
inline bool Place(const float m[12], int i, float out[12])
{
    if (i < 0 || i >= kLooseN || !Sane(m)) { return false; }
    const Loose& b = kLoose[i];
    const float at[3] = { b.x, b.y1 + kLiftM, b.z }, sn = std::sin(b.yaw * kDeg), cs = std::cos(b.yaw * kDeg);
    float ax[3][3];
    for (int c = 0; c < 3; ++c) {
        const float l = std::sqrt(m[c] * m[c] + m[4 + c] * m[4 + c] + m[8 + c] * m[8 + c]);
        for (int r = 0; r < 3; ++r) { ax[c][r] = m[r * 4 + c] / l; }
    }
    for (int r = 0; r < 3; ++r) {
        out[r * 4 + 0] = ax[0][r] * cs - ax[2][r] * sn;
        out[r * 4 + 1] = ax[1][r];
        out[r * 4 + 2] = ax[0][r] * sn + ax[2][r] * cs;
        out[r * 4 + 3] = m[r * 4 + 0] * at[0] + m[r * 4 + 1] * at[1] + m[r * 4 + 2] * at[2] + m[r * 4 + 3];
    }
    return true;
}

// WHAT EACH PALLET HAS GIVEN, for as long as the level stays loaded. It never forgets one: a full book gives nothing more to a pallet it does not know.
constexpr int kPallets = 64, kMostMade = 96;   // kMostMade: all pallets of a level together (the index holds 1024 props)
struct Book {
    const void* level = nullptr;
    int id[kPallets] = {}, given[kPallets] = {}, n = 0, made = 0;
    void Level(const void* now) { if (now != level) { *this = Book{}; level = now; } }
    int Given(int pallet) const { for (int i = 0; i < n; ++i) { if (id[i] == pallet) { return given[i]; } } return 0; }
    int Left(int pallet) const
    {
        const int g = Given(pallet), all = kMostMade - made;
        if (!g && n >= kPallets) { return 0; }
        const int l = kLooseN - g;
        return l < all ? l : all;
    }
    bool Take(int pallet)
    {
        if (Left(pallet) <= 0) { return false; }
        int i = 0;
        while (i < n && id[i] != pallet) { ++i; }
        if (i == n) { id[n] = pallet; given[n++] = 0; }
        ++given[i];
        ++made;
        return true;
    }
};

}  // namespace blockpile

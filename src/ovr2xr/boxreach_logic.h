// boxreach_logic.h - round 24: the small things of the level that have no collision shape (plates, glasses, cans, photo frames). No ray meets them, so the
// closing hand finds them by their placed box. Pure rules; propindex.cpp (PropIndexBoxAt) reads the engine, heavyprop.cpp's Candidate asks.
#pragma once
#include <cmath>

namespace boxreach {

constexpr float kReachM = 0.10f;       // palm to box: a hand closing here means the thing
constexpr float kLookM = 0.35f;        // how far round the palm the engine is asked: a pile's upper plates are looked at too
constexpr float kMostSideM = 0.60f;    // a longer thing's box is mostly air: not taken by its box
constexpr float kBesideM = 0.02f;      // a plate is this much thinner than the hand's error: it wins over the table it lies on
constexpr int kMost = 64;

// how far a point is from a box (centre c, half sizes h) that stands under the 3x4 row matrix m, in metres; the box may be turned and scaled
inline float Gap(const float m[12], const float c[3], const float h[3], const float p[3])
{
    float sum = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float ax = m[k], ay = m[4 + k], az = m[8 + k], s2 = ax * ax + ay * ay + az * az;
        if (!(s2 > 1e-6f)) { return 99.0f; }
        const float along = ((p[0] - m[3]) * ax + (p[1] - m[7]) * ay + (p[2] - m[11]) * az) / s2;
        if (!std::isfinite(along)) { return 99.0f; }     // fmax below would make a 0 of it: "the palm is in it"
        const float out = std::fmax(std::fabs(along - c[k]) - h[k], 0.0f) * std::sqrt(s2);
        sum += out * out;
    }
    return std::isfinite(sum) ? std::sqrt(sum) : 99.0f;
}
// a point of the world in the thing's own frame, and back (the leaves of a plant are given there)
inline bool Own(const float m[12], const float p[3], float out[3])
{
    for (int k = 0; k < 3; ++k) {
        const float ax = m[k], ay = m[4 + k], az = m[8 + k], s2 = ax * ax + ay * ay + az * az;
        if (!(s2 > 1e-6f)) { return false; }
        out[k] = ((p[0] - m[3]) * ax + (p[1] - m[7]) * ay + (p[2] - m[11]) * az) / s2;
        if (!std::isfinite(out[k])) { return false; }
    }
    return true;
}
inline void World(const float m[12], const float p[3], float out[3])
{
    for (int r = 0; r < 3; ++r) { out[r] = m[4 * r] * p[0] + m[4 * r + 1] * p[1] + m[4 * r + 2] * p[2] + m[4 * r + 3]; }
}
// the box's own middle through the matrix is the middle of its box in the world: the two engine calls were read right
inline bool Agrees(const float m[12], const float c[3], const float world[3])
{
    for (int r = 0; r < 3; ++r) {
        const float w = m[4 * r] * c[0] + m[4 * r + 1] * c[1] + m[4 * r + 2] * c[2] + m[4 * r + 3];
        if (!(std::fabs(w - world[r]) < 0.03f)) { return false; }
    }
    return true;
}
inline bool Small(const float half[3])
{
    for (int k = 0; k < 3; ++k) { if (!(half[k] >= 0.0f && 2.0f * half[k] <= kMostSideM)) { return false; } }
    return half[0] + half[1] + half[2] > 0.01f;
}

// its box in the world; takes = declared, and small without a shape, or a plant; leaves = a plant: gap is to its leaves, it is in no pile
struct Thing { float c[3], h[3], gap; bool takes, leaves; };

// b stands on a: its underside at a's top (nested plates sink into each other), its middle over a
inline bool On(const Thing& b, const Thing& a)
{
    const float up = (b.c[1] - b.h[1]) - (a.c[1] + a.h[1]);
    return b.c[1] > a.c[1] + 0.002f && up < 0.03f && up > -2.0f * a.h[1] - 0.005f && std::fabs(b.c[0] - a.c[0]) <= a.h[0] && std::fabs(b.c[2] - a.c[2]) <= a.h[2];
}
// Which one the hand takes: the nearest in reach - and of a pile the top one, or what is above would hang in the air. -1 = none; *buried = the top is out of reach.
inline int Pick(const Thing* t, int n, bool* buried)
{
    *buried = false;
    int at = -1;
    for (int i = 0; i < n; ++i) { if (t[i].takes && t[i].gap <= kReachM && (at < 0 || t[i].gap < t[at].gap)) { at = i; } }
    if (at >= 0 && t[at].leaves) { return at; }
    for (int step = 0; at >= 0 && step < n; ++step) {
        int up = -1;
        for (int i = 0; i < n; ++i) { if (i != at && t[i].takes && !t[i].leaves && On(t[i], t[at]) && (up < 0 || t[i].c[1] < t[up].c[1])) { up = i; } }
        if (up < 0) { break; }
        at = up;
    }
    if (at >= 0 && t[at].gap > kReachM) { *buried = true; return -1; }
    return at;
}
// against what the hand touches otherwise (a loose thing, the table's top, the ledge it climbs by): the nearer one is meant
// Leaves hang in front of ledges: a hand among them that has anything else within reach means that, or a climber would hold a bush and fall.
inline bool Before(float gap, float other, bool leaves) { return leaves ? other > kReachM : gap <= other + kBesideM; }

// One squeeze, one thing. The new prop is known only 30-130 ms after the swap; a look in between would find the table under the plate, or the next plate,
// and make a prop of that too. So this hand looks for nothing fixed until the prop had its time, or the hand opens. tookMs 0 = it took nothing yet.
constexpr unsigned long long kWaitMs = 600;
inline bool Waits(unsigned long long tookMs, unsigned long long now, bool closes) { return closes && tookMs && now - tookMs < kWaitMs; }

}  // namespace boxreach

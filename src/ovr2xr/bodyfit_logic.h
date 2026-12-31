// BF1 (test 26: "I'm not as thin as the player model, so my hands hit my stomach before the in game hands get to the holsters"): the calibration's body
// part. After the arm poses the player rests both hands where the holsters are and squeezes the grips. Pure rules - src/tests/bodyfit_logic_test.cpp.
// The hands are measured from the head (right / up / behind, the head's turn taken out), so it works at the main menu, where no body is drawn. In a level
// vest.cpp puts them through the arms' own map and gets them in the chest bone's axes (right / up / forward): there the holsters are placed.
#pragma once
#include <algorithm>
#include <cmath>

namespace dlvr {
namespace bodyfit {

struct V { float x = 0, y = 0, z = 0; };
enum Pose { kStomach = 0, kChest = 1, kShoulders = 2, kWaist = 3, kThighs = 4, kPoses = 5 };   // kThighs last: a seated player leaves it out
constexpr int kTarget = 60;       // samples a hand and pose

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// Is this hand about where the pose wants it? Wide on purpose: it only keeps a squeeze in mid-air out. p = from the head: right, up, BEHIND.
inline bool InPlace(int pose, int side, V p)   // side 0 right, 1 left
{
    const float out = side ? -p.x : p.x, fwd = -p.z;
    if (!(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z))) { return false; }
    switch (pose) {
    case kStomach:   return out > -0.15f && out < 0.32f && p.y > -0.80f && p.y < -0.28f && fwd > -0.05f && fwd < 0.50f;
    case kChest:     return out > -0.15f && out < 0.32f && p.y > -0.52f && p.y < -0.12f && fwd > -0.05f && fwd < 0.45f;
    case kShoulders: return out > 0.02f && out < 0.45f && p.y > -0.42f && p.y < 0.12f && fwd > -0.40f && fwd < 0.15f;
    case kWaist:     return out > 0.06f && out < 0.50f && p.y > -1.00f && p.y < -0.38f && fwd > -0.35f && fwd < 0.35f;
    case kThighs:    return out > 0.02f && out < 0.50f && p.y > -1.30f && p.y < -0.50f && fwd > -0.30f && fwd < 0.45f;
    default:         return false;
    }
}

// One hand's samples of one pose: the middle one of each axis.
struct Samples {
    int n = 0;
    float v[3][kTarget] = {};
    void Add(V p) { if (n < kTarget) { v[0][n] = p.x; v[1][n] = p.y; v[2][n] = p.z; ++n; } }
    V Middle() const
    {
        float r[3] = {};
        for (int k = 0; k < 3 && n > 0; ++k) {
            float t[kTarget];
            std::copy(v[k], v[k] + n, t);
            std::nth_element(t, t + n / 2, t + n);
            r[k] = t[n / 2];
        }
        return { r[0], r[1], r[2] };
    }
};

struct Rest { bool ok[kPoses] = {}; V p[kPoses][2]; };   // [pose][0 right, 1 left]

// ---- the torso, in the chest bone's axes (right, up, forward). The hands rest at r = kRestR of its ellipse ----
constexpr float kZ0 = 0.055f, kRestR = 1.1f;            // vest.cpp LimitToBody's centre and inner line
constexpr float kAx = 0.17f, kAz = 0.115f;              // the game's own body
struct Torso { bool on = false; float chestY = 0.0f, chestAz = kAz, bellyY = -0.30f, bellyAz = kAz, waistAx = kAx, loY = -0.55f; };

inline void HalfAxes(const Torso& t, float y, float* ax, float* az)
{
    *ax = kAx;
    *az = kAz;
    if (!t.on) { return; }
    const float span = std::fmax(0.05f, t.chestY - t.bellyY), k = Clamp((t.chestY - y) / span, 0.0f, 1.0f);   // 0 at the chest, 1 at the belly and below
    *az = t.chestAz + (t.bellyAz - t.chestAz) * k;
    const float chestAx = kAx * Clamp(t.chestAz / kAz, 1.0f, 1.25f);
    *ax = chestAx + (t.waistAx - chestAx) * k;
}
// How far forward a hand rests on the body at this height and this far to the side.
inline float Front(const Torso& t, float x, float y)
{
    float ax, az;
    HalfAxes(t, y, &ax, &az);
    const float u = x / ax;
    return kZ0 + az * std::sqrt(std::fmax(0.15f, kRestR * kRestR - u * u));
}
inline float AzOf(float x, float z, float ax)   // the ellipse on which a hand at x, z lies
{
    const float u = Clamp(x / ax, -0.9f, 0.9f);
    return Clamp((z - kZ0) / std::sqrt(kRestR * kRestR - u * u), kAz, 0.27f);   // never thinner than the drawn body, never more than 15 cm thicker
}

// r = the rests in the chest bone's axes (right, up, forward).
inline Torso TorsoOf(const Rest& r)
{
    Torso t;
    const auto mid = [](const V* p) { return V{ 0.5f * (std::fabs(p[0].x) + std::fabs(p[1].x)), 0.5f * (p[0].y + p[1].y), 0.5f * (p[0].z + p[1].z) }; };
    if (r.ok[kWaist]) { const V w = mid(r.p[kWaist]); t.waistAx = Clamp(w.x / kRestR, kAx, 0.29f); t.loY = Clamp(w.y - 0.10f, -0.75f, -0.55f); t.on = true; }
    if (r.ok[kChest]) { const V c = mid(r.p[kChest]); t.chestY = Clamp(c.y, -0.15f, 0.12f); t.chestAz = AzOf(c.x, c.z, kAx); t.on = true; }
    if (r.ok[kStomach]) { const V s = mid(r.p[kStomach]); t.bellyY = Clamp(s.y, -0.50f, t.chestY - 0.10f); t.bellyAz = AzOf(s.x, s.z, t.waistAx); t.on = true; }
    else { t.bellyAz = t.chestAz; }
    if (!r.ok[kChest] && r.ok[kStomach]) { t.chestAz = kAz + 0.5f * (t.bellyAz - kAz); }
    return t;
}

// ---- the holsters. set = this one is placed, else it stays where it is ----
struct Spot { bool set = false; V at; };
struct Spots { Spot vest[7]; Spot shoulder[2]; Spot lamp; float pouchY = -0.40f; };   // vest.cpp's slots; shoulder 0 left, 1 right
constexpr float kRowM = 0.14f;   // the lower chest row under the upper one

inline Spots Place(const Rest& r, const Torso& t)
{
    Spots s;
    const auto on = [&](Spot& p, float x, float y) { p.set = true; p.at = { x, y, Front(t, x, y) }; };
    if (r.ok[kChest]) {
        for (int k = 0; k < 2; ++k) {   // 0 / 2 left, 1 / 3 right
            const V h = r.p[kChest][k ? 0 : 1];
            const float x = (k ? 1.0f : -1.0f) * Clamp(std::fabs(h.x), 0.07f, 0.16f), y = Clamp(h.y, -0.10f, 0.12f);
            on(s.vest[k], x, y);
            on(s.vest[2 + k], x, y - kRowM);
        }
    }
    if (r.ok[kWaist]) {
        for (int k = 0; k < 2; ++k) {
            const V h = r.p[kWaist][k ? 0 : 1];
            s.vest[5 + k] = { true, { (k ? 1.0f : -1.0f) * Clamp(std::fabs(h.x), 0.15f, 0.36f), Clamp(h.y, -0.65f, -0.25f), Clamp(h.z, -0.15f, 0.20f) } };
        }
        const float y = 0.5f * (s.vest[5].at.y + s.vest[6].at.y);
        s.pouchY = Clamp(y - 0.02f, -0.65f, -0.30f);
        on(s.vest[4], -0.15f * Clamp(t.waistAx / kAx, 1.0f, 1.3f), Clamp(y - 0.04f, -0.65f, -0.30f));
    }
    if (r.ok[kShoulders]) {
        for (int k = 0; k < 2; ++k) { s.shoulder[k] = { true, r.p[kShoulders][k ? 0 : 1] }; }
        // the lamp: on the collarbone in FRONT of the left shoulder the hand reached, by as much as that shoulder differs from the game's (-0.13, 0.22)
        const V l = r.p[kShoulders][1];
        const float x = -0.10f - Clamp(std::fabs(l.x) - 0.13f, 0.0f, 0.07f), y = 0.17f + Clamp(l.y - 0.22f, -0.08f, 0.08f);
        s.lamp = { true, { x, y, 0.15f + Clamp(1.1f * (t.chestAz - kAz), 0.0f, 0.08f) } };
    }
    return s;
}

}  // namespace bodyfit
}  // namespace dlvr

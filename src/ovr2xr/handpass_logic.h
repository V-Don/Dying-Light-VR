// handpass_logic.h - a weapon from hand to hand, and the hold of a hand that keeps what it held (M3 + M4, 2026-12-16).
// Pure: no game, no clock. Unit-tested by src/tests/handpass_logic_test.cpp. mtx34 = 3x4 row-major, basis in the columns.
#pragma once
#include <cmath>

namespace handpass {

constexpr float kZoneM = 0.20f, kZoneFastM = 0.30f;      // the empty hand to the weapon's line: still .. the hands moving past each other
constexpr float kZoneFrom = 0.5f, kZoneTo = 2.5f;        // m/s between the hands
constexpr float kOnItM = 0.12f;                          // a hand that close to the line has its hand on the weapon
constexpr float kGripM = 0.10f;                          // this near the trigger grip / main grip = that grip
constexpr float kGripZoneM = 0.16f;                      // the empty hand takes the free grip from here at least
constexpr float kPullOffM = 0.14f;                       // a pulling hand this far off the weapon takes it along
constexpr unsigned long long kLetGoMs = 500;             // a weapon just let go can still be taken
constexpr unsigned long long kKeepMs = 600;              // after a hand-over the other hand's closed grip counts as a new press

inline float Zone(float relMps)
{
    const float t = (relMps - kZoneFrom) / (kZoneTo - kZoneFrom);
    return kZoneM + (kZoneFastM - kZoneM) * (!(t > 0.0f) ? 0.0f : t > 1.0f ? 1.0f : t);
}

constexpr unsigned long long kGuns = 0x2501FC0000ull;
inline bool Gun(int type) { return type >= 0 && type <= 37 && ((kGuns >> type) & 1ull); }
inline bool Melee(int type) { return type >= 11 && type <= 17; }
inline bool Passes(int type) { return Gun(type) || Melee(type); }        // never the bow, a tool or a throwable
inline bool TwoHanded(int type) { return (type >= 15 && type <= 17) || (Gun(type) && type != 18); }

enum class Press { None, Take, OnIt };   // Take = it changes hands now; OnIt = the hand is on it and has it when the other lets go

// The empty hand's press. line / grip = its distance to the weapon's line and to its free main grip; kept = the holding hand has it
// elsewhere than at the main grip; slides = the grab-anywhere slide takes this press (a melee weapon's body under the hand).
inline Press Decide(int type, bool kept, bool slides, float line, float grip, float zone)
{
    if (!Passes(type)) { return Press::None; }
    if (kept && grip <= (zone > kGripZoneM ? zone : kGripZoneM)) { return Press::Take; }   // M6: the magnet's reach (picture 37)
    if (kept || TwoHanded(type)) { return line <= kOnItM ? Press::OnIt : Press::None; }   // two hands hold it: nothing is torn away
    if (slides) { return Press::OnIt; }
    return line <= zone ? Press::Take : Press::None;
}

inline float SegDist(const float p[3], const float a[3], const float b[3])
{
    float ab[3], l2 = 0.0f, t = 0.0f, d = 0.0f;
    for (int k = 0; k < 3; ++k) { ab[k] = b[k] - a[k]; l2 += ab[k] * ab[k]; t += (p[k] - a[k]) * ab[k]; }
    t = l2 > 1e-8f ? t / l2 : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    for (int k = 0; k < 3; ++k) { const float x = a[k] + ab[k] * t - p[k]; d += x * x; }
    return std::sqrt(d);
}

inline bool Ortho(const float m[12], float out[12])
{
    for (int c = 0; c < 3; ++c) {
        const float l = std::sqrt(m[c] * m[c] + m[4 + c] * m[4 + c] + m[8 + c] * m[8 + c]);
        if (!(l > 1e-4f) || !std::isfinite(l)) { return false; }
        for (int r = 0; r < 3; ++r) { out[4 * r + c] = m[4 * r + c] / l; }
    }
    for (int r = 0; r < 3; ++r) { out[4 * r + 3] = m[4 * r + 3]; if (!std::isfinite(m[4 * r + 3])) { return false; } }
    return true;
}
inline void Mul(const float a[12], const float b[12], float out[12])
{
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 4; ++c) {
            out[4 * r + c] = a[4 * r] * b[c] + a[4 * r + 1] * b[4 + c] + a[4 * r + 2] * b[8 + c] + (c == 3 ? a[4 * r + 3] : 0.0f);
        }
    }
}
// The weapon in the hand's frame: rel = hand^-1 x weapon (both without scale). Place: hand x rel.
inline bool Keep(const float hand[12], const float weapon[12], float rel[12])
{
    float h[12], w[12];
    if (!Ortho(hand, h) || !Ortho(weapon, w)) { return false; }
    float inv[12];
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) { inv[4 * r + c] = h[4 * c + r]; }
        inv[4 * r + 3] = -(h[r] * h[3] + h[4 + r] * h[7] + h[8 + r] * h[11]);
    }
    Mul(inv, w, rel);
    return true;
}
inline bool Place(const float hand[12], const float rel[12], float weapon[12])
{
    float h[12];
    if (!Ortho(hand, h)) { return false; }
    Mul(h, rel, weapon);
    return true;
}

}  // namespace handpass

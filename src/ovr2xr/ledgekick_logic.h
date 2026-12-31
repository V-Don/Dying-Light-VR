// ledgekick_logic.h - KK2 (Jay 2026-12-29: "We should also be able to kick props off ledges, if they are close to a ledge, that falls and guides towards
// zombies below in a narrow arc [...] so that the guide only looks down, and doesnt send a prop flying across the rooftops"). Pure; propkick.cpp gives it the
// engine's rays, tests/ledgekick_logic_test.cpp a made-up roof.
//
// The ledge is looked for at the kick, for the one prop it takes: down past the prop, step by step along the kick. No map of ledges is kept.
#pragma once
#include <cmath>
#include "proppush_logic.h"   // heavy::V3

namespace ledge {

using heavy::V3; using heavy::Add; using heavy::Sub; using heavy::Mul; using heavy::Dot; using heavy::Len;

constexpr float kG = 9.81f;
constexpr float kNearM = 1.0f;              // the edge, from the prop's own rim
constexpr float kDropM = 1.8f;              // a real drop (impact::kXrayFallM)
constexpr float kLiftM = 0.25f;             // a kerb it is lifted over; higher is a parapet
constexpr float kLightKg = 15.0f, kMostKg = 45.0f, kHeavyEdgeM = 0.4f;   // heavier than light: only with its middle this near to the edge
constexpr float kMinMps = 1.5f, kMaxMps = 4.0f, kHeavyMaxMps = 2.5f;     // along the ground
constexpr float kSeeM = 3.0f, kDeepM = 25.0f, kNone = -1.0e8f;
constexpr float kRub = 0.5f;                // sliding to the edge costs speed
constexpr float kOverMps = 1.0f;            // how fast it goes over the edge with nobody below
constexpr float kConeDeg = 12.0f, kConeM = 1.25f, kMissM = 0.6f, kHeadM = 1.5f;

struct Way {
    bool on = false;
    const char* why = "no edge ahead";
    float edge = -1.0f;                     // from the prop's middle, along the kick (< 0 = none seen)
    float rim = 0.0f, drop = 0.0f, kerb = 0.0f, kerbFrom = 0.0f, kerbTo = 0.0f;
};
inline float MostMps(float kg) { return kg > kLightKg ? kHeavyMaxMps : kMaxMps; }
inline V3 Side(V3 d) { return { -d.z, 0.0f, d.x }; }
inline float RimOf(V3 half, V3 d) { return std::fabs(half.x * d.x) + std::fabs(half.z * d.z); }

// down(x, z, from, to) = the height of the first surface that is not the prop, or below kNone. How far the ground lies under y0 there.
template <class Down> float DeepAt(V3 p, float y0, Down down)
{
    const float h = down(p.x, p.z, y0 + 0.05f, y0 - kDeepM);
    return h < kNone ? kDeepM : y0 - h;
}
// The ground s metres along the kick; kNone = open. Beside the prop, not through it, as long as it stands there itself.
template <class Down> float GroundAt(V3 mid, V3 half, V3 d, float s, float y0, float rim, Down down)
{
    const V3 p = Add(mid, Mul(d, s));
    const float from = y0 + kLiftM + 0.05f, to = y0 - 0.5f;
    if (s > rim + 0.02f) { return down(p.x, p.z, from, to); }
    const V3 side = Side(d);
    const float w = RimOf(half, side) + 0.05f;
    const float a = down(p.x + side.x * w, p.z + side.z * w, from, to), b = down(p.x - side.x * w, p.z - side.z * w, from, to);
    return a < kNone && b < kNone ? 2.0f * kNone : y0;
}
// clear(a, b) = nothing in between (people do not count). d = the kick, level, unit.
template <class Down, class Clear> Way Look(V3 mid, V3 half, V3 d, float kg, Down down, Clear clear)
{
    Way w;
    const float y0 = mid.y - half.y;
    w.rim = RimOf(half, d);
    if (!(kg <= kMostKg)) { w.why = "too heavy"; return w; }
    float was = 0.0f;
    for (float s = 0.0f; s <= w.rim + kSeeM; s += s < w.rim + kNearM + 0.05f ? 0.1f : 0.25f) {
        const float h = GroundAt(mid, half, d, s, y0, w.rim, down);
        if (h >= kNone) {
            if (h > y0 + 0.02f) { if (w.kerb <= 0.0f) { w.kerbFrom = was; } w.kerbTo = s + 0.1f; w.kerb = std::fmax(w.kerb, h - y0); }
            was = s;
            continue;
        }
        if (GroundAt(mid, half, d, s + 0.2f, y0, w.rim, down) >= kNone) { continue; }   // a gap
        float lo = was, hi = s;
        for (int i = 0; i < 3 && hi > lo; ++i) { const float m = 0.5f * (lo + hi); if (GroundAt(mid, half, d, m, y0, w.rim, down) < kNone) { hi = m; } else { lo = m; } }
        w.edge = hi;
        break;
    }
    if (w.edge < 0.0f) { return w; }
    w.drop = DeepAt(Add(mid, Mul(d, std::fmax(w.edge, w.rim) + 0.35f)), y0, down);
    if (w.drop < kDropM) { w.why = "the drop is too low"; return w; }
    if (w.edge - w.rim > kNearM) { w.why = "the edge is too far"; return w; }
    if (w.kerb > kLiftM) { w.why = "a parapet"; return w; }
    for (const float up : { 0.0f, 0.5f, 1.0f }) {
        const float y = y0 + kLiftM + 0.08f + up * 2.0f * half.y;
        const V3 a = Add(mid, Mul(d, w.rim + 0.03f)), b = Add(mid, Mul(d, std::fmax(w.edge, w.rim) + w.rim + 0.1f));
        if (!clear(V3{ a.x, y, a.z }, V3{ b.x, y, b.z })) { w.why = "a parapet or a thing in the way"; return w; }
    }
    if (kg > kLightKg && w.edge > kHeavyEdgeM) { w.why = "too heavy to be pushed that far"; return w; }
    w.on = true;
    w.why = "";
    return w;
}
// Is there a drop on another side? (the log: why this kick is none)
template <class Down> bool DropThere(V3 mid, V3 half, V3 d, Down down)
{
    const float y0 = mid.y - half.y, rim = RimOf(half, d);
    for (const float s : { 0.3f, 1.3f, 2.3f }) { if (DeepAt(Add(mid, Mul(d, rim + s)), y0, down) >= kDropM) { return true; } }
    return false;
}

// How fast it must go up to be over the kerb from its start to its end (0 = there is none), at this speed along the ground.
inline float LiftMps(const Way& w, float level)
{
    if (!(w.kerb > 0.02f)) { return 0.0f; }
    const float H = w.kerb + 0.05f, a = std::fmax(w.kerbFrom - w.rim, 0.12f) / level, b = std::fmax((w.kerbTo + w.rim) / level, a);
    return std::fmax(H / a + 0.5f * kG * a, H / b + 0.5f * kG * b);
}
constexpr float kLiftMostMps = 3.5f;
// Where it is when it has fallen h: ahead of the edge, and to the side. False = it never gets over the edge.
struct Spot { float ahead = 0.0f, side = 0.0f, timeS = 0.0f; };
inline bool Land(const Way& w, float along, float across, float up, float h, Spot* out)
{
    if (!(along > 0.05f)) { return false; }
    if (up > 0.0f) {
        const float t = (up + std::sqrt(up * up + 2.0f * kG * h)) / kG;
        *out = { along * t - w.edge, across * t, t };
        return out->ahead > 0.0f;
    }
    const float v = std::sqrt(along * along + across * across), path = w.edge * v / along, left = v * v - 2.0f * kRub * kG * path;
    if (!(left > 0.04f)) { return false; }
    const float e = std::sqrt(left), k = e / v, t = std::sqrt(2.0f * h / kG);
    *out = { along * k * t, across / along * w.edge + across * k * t, t + 2.0f * path / (v + e) };
    return true;
}
struct Foe { V3 feet, vel; };
struct Plan {
    bool on = false;
    const char* why = "";
    V3 v;                                   // what it leaves with
    float mps = 0.0f;                       // along the ground
    int foe = -1;                           // whom it comes down on; -1 = nobody: it goes over and falls
    int below = 0, wide = 0, hidden = 0;
};
// A way of this speed at the edge, kept inside the band.
inline V3 Start(const Way& w, float kg, float along, float across, float timeS)
{
    if (w.kerb <= 0.02f) {                  // it slides: what it needs at the edge, and what the ground takes
        const float e = std::sqrt(along * along + across * across), path = w.edge * e / along, v = std::sqrt(e * e + 2.0f * kRub * kG * path);
        const float k = std::fmax(kMinMps, std::fmin(MostMps(kg), v)) / e;
        return { along * k, 0.0f, across * k };
    }
    (void)timeS;
    const float v = std::sqrt(along * along + across * across), k = std::fmax(kMinMps, std::fmin(MostMps(kg), v)) / v;
    return { along * k, LiftMps(w, along * k), across * k };
}
// sees(i) = nothing hides him from the edge.
template <class Sees> Plan Send(const Way& w, V3 mid, float halfY, V3 d, float kg, const Foe* foe, int n, Sees sees)
{
    Plan p;
    const float y0 = mid.y - halfY;
    const V3 side = Side(d), edge = Add(mid, Mul(d, w.edge));
    for (int i = 0; i < n; ++i) {           // one between the prop and the edge: the kick is at him
        const V3 r = Sub(foe[i].feet, mid);
        const float a = Dot(r, d), s = std::fabs(Dot(r, side));
        if (std::fabs(foe[i].feet.y - y0) < 1.0f && a > 0.0f && a < w.edge + 0.6f && s < 0.7f) { p.why = "an enemy stands before the edge"; return p; }
    }
    const V3 plain = Start(w, kg, w.kerb > 0.02f ? 2.2f : kOverMps, 0.0f, 0.0f);
    Spot sp;
    if (plain.y > kLiftMostMps) { p.why = "the kerb is too high for its size"; return p; }
    if (!Land(w, plain.x, 0.0f, plain.y, kDropM, &sp)) { p.why = "it would not slide that far"; return p; }
    p.on = true;
    p.mps = plain.x;
    p.v = Add(Mul(d, plain.x), V3{ 0.0f, plain.y, 0.0f });
    float best = 1e9f;
    for (int i = 0; i < n; ++i) {
        if (!(foe[i].feet.y <= y0 - kDropM)) { continue; }
        ++p.below;
        const float h = std::fmax(0.3f, mid.y - foe[i].feet.y - kHeadM);
        if (!Land(w, plain.x, 0.0f, plain.y, h, &sp)) { continue; }
        const V3 to = Sub(Add(foe[i].feet, Mul(foe[i].vel, sp.timeS)), edge);
        const float a = Dot(to, d), s = Dot(to, side), off = std::sqrt((a - sp.ahead) * (a - sp.ahead) + s * s);
        if (off > std::fmax(kConeM, std::tan(kConeDeg / 57.29578f) * h)) { ++p.wide; continue; }
        if (off >= best) { continue; }
        V3 v = { plain.x, plain.y, 0.0f };
        for (int k = 0; k < 6; ++k) {       // the speeds that end on him
            if (v.y > 0.0f) {
                const float t = (v.y + std::sqrt(v.y * v.y + 2.0f * kG * h)) / kG;
                v = Start(w, kg, std::fmax(0.3f, (w.edge + a) / t), s / t, t);
                v = { v.x, v.y, v.z };
            } else {
                const float t = std::sqrt(2.0f * h / kG), f = std::fmax(0.3f, a / t);
                v = Start(w, kg, f, s / (w.edge / f + t), t);
                break;
            }
        }
        if (v.y > kLiftMostMps || std::fabs(v.z) > 0.6f * v.x || !Land(w, v.x, v.z, v.y, h, &sp)) { ++p.wide; continue; }
        if (std::sqrt((a - sp.ahead) * (a - sp.ahead) + (s - sp.side) * (s - sp.side)) > kMissM) { ++p.wide; continue; }
        if (!sees(i)) { ++p.hidden; continue; }
        best = off;
        p.foe = i;
        p.mps = std::sqrt(v.x * v.x + v.z * v.z);
        p.v = Add(Add(Mul(d, v.x), Mul(side, v.z)), V3{ 0.0f, v.y, 0.0f });
    }
    return p;
}

}  // namespace ledge

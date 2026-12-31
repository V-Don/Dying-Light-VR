// throwaim_logic.h - the throw's aim help (Jay 2026-12-16: "if we throw a weapon in the distance it hones in a narrow cone onto the enemies"). One rule for both
// hands, a kicked prop, weapon or grenade (plan 2026-12-15-one-sword-one-rifle-one-hold.md section 10). Pure; tests/throwaim_logic_test.cpp.
// The throw keeps its speed; only its direction turns, and only onto an enemy that already was within the cone of where the throw would have hit.
#pragma once
#include <cmath>

#include "heavyprop_logic.h"

namespace throwaim {

using heavy::V3; using heavy::Add; using heavy::Sub; using heavy::Mul; using heavy::Dot; using heavy::Len;

constexpr float kConeDeg = 12.0f, kMinM = 1.5f, kMaxM = 25.0f, kMinMps = 4.0f, kG = 9.81f;

struct Target { V3 at, vel; };                        // the point to hit (chest or head) and how fast it moves
struct Aim { int i = -1; V3 v; float offDeg = 0.0f, timeS = 0.0f; };   // i = -1: nobody; v is then the throw as it was

// The launch velocity of this speed that reaches `to`, by the flatter of the two arcs. False = too far for this speed.
inline bool Arc(V3 from, V3 to, float speed, float g, V3* v, float* timeS)
{
    const V3 d = Sub(to, from);
    const float x = std::sqrt(d.x * d.x + d.z * d.z), s2 = speed * speed;
    if (x < 0.05f || !(speed > 0.1f)) { return false; }
    const float disc = s2 * s2 - g * (g * x * x + 2.0f * d.y * s2);
    if (!(disc >= 0.0f)) { return false; }
    const float tanA = g > 1e-3f ? (s2 - std::sqrt(disc)) / (g * x) : d.y / x;
    const float cosA = 1.0f / std::sqrt(1.0f + tanA * tanA), level = speed * cosA;
    *v = { d.x / x * level, speed * cosA * tanA, d.z / x * level };
    *timeS = x / level;
    return true;
}
inline Aim Help(V3 from, V3 v, const Target* t, int n, float coneDeg = kConeDeg, float maxM = kMaxM, float g = kG)
{
    Aim best;
    best.v = v;
    const float speed = Len(v);
    if (!(speed >= kMinMps)) { return best; }         // a toss to the other hand is no throw
    float bestDeg = coneDeg;
    for (int i = 0; i < n; ++i) {
        const float dist = Len(Sub(t[i].at, from));
        if (!(dist >= kMinM && dist <= maxM)) { continue; }
        V3 want;
        float time = dist / speed;
        bool ok = true;
        for (int k = 0; k < 3 && ok; ++k) { ok = Arc(from, Add(t[i].at, Mul(t[i].vel, time)), speed, g, &want, &time); }   // where it will be
        if (!ok) { continue; }
        const float c = Dot(want, v) / (speed * Len(want)), deg = std::acos(std::fmax(-1.0f, std::fmin(1.0f, c))) * 57.29578f;
        if (deg < bestDeg) { bestDeg = deg; best.i = i; best.v = want; best.offDeg = deg; best.timeS = time; }
    }
    return best;
}
constexpr int kMaxTargets = 32;
// Help among those that can be seen: whoever is nearest to the throw is looked at first, and the next one only when that one is hidden. The same answer as
// looking at everybody first (a wall costs rays, the arc's picture asks 20 times a second). of[i] = whose target i is; see(of[i]) = nothing in between.
template <class See>
Aim HelpSeen(V3 from, V3 v, const Target* t, const int* of, int n, See see, int* hidden = nullptr, float coneDeg = kConeDeg)
{
    Target left[kMaxTargets];
    int at[kMaxTargets], m = 0;
    for (int i = 0; i < n && m < kMaxTargets; ++i) { left[m] = t[i]; at[m++] = i; }
    for (;;) {
        Aim a = Help(from, v, left, m, coneDeg);
        if (a.i < 0) { return a; }
        const int who = of[at[a.i]];
        if (see(who)) { a.i = at[a.i]; return a; }
        if (hidden) { ++*hidden; }
        int k = 0;
        for (int i = 0; i < m; ++i) { if (of[at[i]] != who) { left[k] = left[i]; at[k++] = at[i]; } }
        m = k;
    }
}

// The look for a wall, metres along the line to the enemy. ray(a, b, &hitM) says what is first between a and b: nothing, a wall, or a thing that hides nobody
// (the thrown thing itself, what a hand holds) - the look goes on behind that. Piece by piece, because the engine's ray refuses more than 3 m
// (physworld.cpp Cast). WT5 (Jay: "if a zombie is behind a wall thrown objects should not steer towards them"): the whole way for all that is thrown or kicked.
enum class Ray { Clear, Wall, Own };
constexpr float kRayM = 3.0f, kPieceM = 2.5f, kPastOwnM = 0.1f;
template <class R>
bool Walled(float fromM, float toM, R ray)
{
    float a = fromM;
    for (int k = 0; k < 64 && toM - a > 1e-3f; ++k) {
        const float b = std::fmin(toM, a + kPieceM);
        float hit = b;
        const Ray r = ray(a, b, &hit);
        if (r == Ray::Wall) { return true; }
        a = r == Ray::Own ? std::fmin(std::fmax(hit, a), b) + kPastOwnM : b;
    }
    return false;
}
// What the look met, and whether it hides the one aimed at. A prop: everybody but himself does (WT1). A weapon, a grenade, a kicked thing: over a way the one
// ray can do, everything met hides him, as it always has; further off nothing was looked at until WT5, and there only what is no body hides him: whoever
// stood in plain sight behind somebody else was aimed at, and still is.
enum class Met { Own, Target, Body, Thing };
inline Ray Hides(Met m, bool prop, float wayM)
{
    if (m == Met::Own) { return Ray::Own; }
    if (m == Met::Thing) { return Ray::Wall; }
    if (prop) { return m == Met::Target ? Ray::Own : Ray::Wall; }
    return wayM > kRayM ? Ray::Own : Ray::Wall;
}

}  // namespace throwaim

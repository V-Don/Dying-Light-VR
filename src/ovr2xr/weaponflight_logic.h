// weaponflight_logic.h - F2 (plan 2026-12-15-one-sword-one-rifle-one-hold.md section 11): everything that flies, thrown by either hand or kicked, by
// one rule. Pure; tests/weaponflight_logic_test.cpp. Frames are mtx34 row-major with unit axes; p is a point of the thing in that frame.
#pragma once
#include <cmath>
#include <cstring>
#include "physdmg_logic.h"

namespace wflight {

constexpr float kHitMps = 3.0f;                    // slower does nothing: what lies on an enemy, or has fallen, is no flight
constexpr unsigned long long kSlowMs = 700;        // a toss up is slow at its top for 0.6 s and still a flight
constexpr unsigned long long kGraceMs = 300;       // the body has its speed an update or two after the launch
constexpr unsigned long long kMaxMs = 4000;
constexpr float kStepM = 0.04f;
constexpr int kMaxSteps = 24;
constexpr float kJumpMps = 60.0f;                  // further than this in an update: it was put there, it did not fly there
constexpr float kBounce = 0.25f, kSlide = 0.7f;

using physdmg::Dot; using physdmg::Len;

struct Life { unsigned long long at = 0, slowAt = 0; };
enum class End { No, Slow, Old };
inline End LifeStep(Life& l, float mps, unsigned long long now)
{
    if (now - l.at > kMaxMs) { return End::Old; }
    if (mps >= kHitMps || now - l.at < kGraceMs) { l.slowAt = 0; return End::No; }
    if (!l.slowAt) { l.slowAt = now; }
    return now - l.slowAt > kSlowMs ? End::Slow : End::No;
}

// F3: a live charge that touches an enemy stays with it and goes off soon after - unless the player stands too near: then its fuse is its own.
constexpr float kGoOffS = 0.5f, kOwnFuseM = 2.5f;
constexpr unsigned long long kGoOffLateMs = 700;   // not gone off by then (a contact set its fuse anew): now
constexpr unsigned long long kClingMaxMs = 11000;
constexpr float kClingPull = 20.0f, kClingMaxMps = 12.0f;
inline bool Shorten(float playerM) { return playerM >= kOwnFuseM; }
// the speed that keeps it at its place on the moving body
inline void ClingVel(const float at[3], const float was[3], const float now[3], float dt, float v[3])
{
    for (int k = 0; k < 3; ++k) { v[k] = (now[k] - at[k]) * kClingPull + (dt > 1e-4f ? (now[k] - was[k]) / dt : 0.0f); }
    const float l = Len(v);
    for (int k = 0; k < 3 && l > kClingMaxMps; ++k) { v[k] *= kClingMaxMps / l; }
}

inline void At(const float H[12], const float p[3], float o[3])
{
    for (int r = 0; r < 3; ++r) { o[r] = H[4 * r] * p[0] + H[4 * r + 1] * p[1] + H[4 * r + 2] * p[2] + H[4 * r + 3]; }
}
inline void Turn(const float H[12], const float d[3], float o[3]) { for (int r = 0; r < 3; ++r) { o[r] = H[4 * r] * d[0] + H[4 * r + 1] * d[1] + H[4 * r + 2] * d[2]; } }
inline void Back(const float H[12], const float d[3], float o[3]) { for (int c = 0; c < 3; ++c) { o[c] = H[c] * d[0] + H[4 + c] * d[1] + H[8 + c] * d[2]; } }
// between two updates (t 0..1). Over one update it turns a few tens of degrees at most: mixed, then its axes made unit again.
inline void Mix(const float A[12], const float B[12], float t, float o[12])
{
    for (int i = 0; i < 12; ++i) { o[i] = A[i] + (B[i] - A[i]) * t; }
    for (int c = 0; c < 3; ++c) {
        const float l = std::sqrt(o[c] * o[c] + o[4 + c] * o[4 + c] + o[8 + c] * o[8 + c]);
        if (l > 1e-3f) { o[c] /= l; o[4 + c] /= l; o[8 + c] /= l; }
    }
}
// how fast a point of it goes: its middle's speed and its turn. The turn is measured over the update, the speed is the body's own.
inline void PointVel(const float A[12], const float B[12], float dt, const float mid[3], const float vel[3], const float p[3], float o[3])
{
    const float d[3] = { p[0] - mid[0], p[1] - mid[1], p[2] - mid[2] };
    float a[3], b[3];
    Turn(A, d, a);
    Turn(B, d, b);
    for (int k = 0; k < 3; ++k) { o[k] = vel[k] + (dt > 1e-4f ? (b[k] - a[k]) / dt : 0.0f); }
}
inline int Steps(const float A[12], const float B[12], float reach)
{
    float way = 0.0f;
    const float ends[4][3] = { { 0, 0, 0 }, { reach, 0, 0 }, { 0, reach, 0 }, { 0, 0, reach } };
    for (const auto& e : ends) {
        float a[3], b[3];
        At(A, e, a);
        At(B, e, b);
        const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        way = std::fmax(way, Len(d));
    }
    const int n = static_cast<int>(std::ceil(way / kStepM));
    return n < 1 ? 1 : n > kMaxSteps ? kMaxSteps : n;
}
// The mass behind a point of a thing nobody holds: all of it at its middle, less toward its ends (it turns away instead).
inline float FreeKg(float kg, float inertiaCom, float distM)
{
    if (!(kg > 0.0f)) { return 0.0f; }
    return inertiaCom > 1e-5f ? 1.0f / (1.0f / kg + distM * distM / inertiaCom) : kg;
}
inline float ComInertia(const physdmg::Profile& p) { return std::fmax(0.0f, p.iOrigin - p.mass * p.comS * p.comS); }
// It comes off what it hit: n = the skin's way out.
inline void BounceOff(const float v[3], const float n[3], float o[3])
{
    const float in = Dot(v, n);
    for (int k = 0; k < 3; ++k) { o[k] = in < 0.0f ? (v[k] - in * n[k]) * kSlide - in * kBounce * n[k] : v[k]; }
}

// ---- PP3: a clay pot in the way of what flies ----
// It breaks and the weapon goes on: what it flew with, less the energy the clay takes. A pot that stays whole is a wall, the engine's bounce stands.
constexpr float kPotJ = 8.0f, kPotKeep = 0.6f;     // tuning figures, not measured
constexpr unsigned long long kPotMs = 250;         // broken by then, or it held
constexpr float kPotAheadS = 0.03f;
constexpr float kPotNeedJ = 5.0f;                  // less only knocks against it: a knife that drops on it
inline bool BreaksPot(float kg, float mps, float fromMps) { return mps >= fromMps && 0.5f * kg * mps * mps >= kPotNeedJ; }
inline float PotKeep(float kg, float mps)
{
    const float e = 0.5f * kg * mps * mps;
    return e > kPotJ ? std::fmax(kPotKeep, std::sqrt(1.0f - kPotJ / e)) : kPotKeep;
}
// is this box on its way (its middle, its speed, how far it reaches from there)?
inline bool PotAhead(const float mid[3], const float v[3], float dt, float reach, const float mn[3], const float mx[3])
{
    const float s = std::fmax(kPotAheadS, 1.5f * dt);
    for (int i = 0; i <= 8; ++i) {
        float d2 = 0.0f;
        for (int k = 0; k < 3; ++k) {
            const float p = mid[k] + v[k] * s * i / 8.0f, d = p < mn[k] ? mn[k] - p : p > mx[k] ? p - mx[k] : 0.0f;
            d2 += d * d;
        }
        if (d2 <= reach * reach) { return true; }
    }
    return false;
}
// The engine's collision took hold of it: its speed is no longer the last one with an update's fall.
inline bool Knocked(const float was[3], const float v[3], float dt)
{
    const float d[3] = { v[0] - was[0], v[1] - was[1] + 9.81f * dt, v[2] - was[2] };
    return Len(d) > std::fmax(1.0f, 0.12f * Len(was));
}
struct PotMeet { bool on = false, met = false; float in[3] = {}; unsigned long long at = 0; };
enum class Pot { No, GoOn, Held };
// One update with a pot. gone = it broke. GoOn: out is the speed to give it. Held: it met the pot and the pot is whole.
inline Pot PotStep(PotMeet& m, bool ahead, bool gone, const float v[3], float dt, float kg, unsigned long long now, float out[3])
{
    if (!m.on) {
        if (!ahead || gone) { return Pot::No; }
        m = PotMeet{};
        m.on = true;
        for (int k = 0; k < 3; ++k) { m.in[k] = v[k]; }
        return Pot::No;
    }
    if (!m.met && Knocked(m.in, v, dt)) { m.met = true; m.at = now; }
    if (gone) {
        const bool met = m.met;
        const float keep = PotKeep(kg, Len(m.in));
        for (int k = 0; k < 3; ++k) { out[k] = m.in[k] * keep; }
        const float l = Len(out);
        m = PotMeet{};
        return met && Dot(v, out) < l * l ? Pot::GoOn : Pot::No;   // broken by something else, or it goes on by itself: left alone
    }
    if (m.met) {
        if (now - m.at <= kPotMs) { return Pot::No; }
        m = PotMeet{};
        return Pot::Held;
    }
    if (!ahead) { m = PotMeet{}; return Pot::No; }
    for (int k = 0; k < 3; ++k) { m.in[k] = v[k]; }
    return Pot::No;
}

// BT2: a batted throwing knife turns its point to where it flies, a star spins flat, an axe goes end over end (their thrown ones have the wrist's spin).
enum class Turns { No, Point, Disc, Over };
constexpr float kTurnRadS = 25.0f, kTurnInS = 0.04f, kDiscRadS = 30.0f, kOverRadS = 15.0f;   // tuning figures, not measured
inline Turns TurnsOf(const char* mesh)
{
    return !mesh ? Turns::No : std::strstr(mesh, "throwing_knife") ? Turns::Point : std::strstr(mesh, "shuriken") ? Turns::Disc : std::strstr(mesh, "throwing_axe") ? Turns::Over : Turns::No;
}
// With what a throwing blade without tip rows (tip_table.inc has throwing_knife_a only) goes in. The judge of a held weapon's touch (weaponcut_logic.h) knows edges
// and faces, no points: it called a star and a knife that came point first a blunt bump. cosPoint = its point against its way; along = where along the
// shaft it met, tipM = where the shaft ends. No = as its shape says (a knife's flat, an axe's handle).
enum class Bites { No, Point, Edge };
constexpr float kPointCos = 0.5f;
inline Bites BitesOf(Turns t, float cosPoint, float along, float tipM)
{
    switch (t) {
    case Turns::Disc:  return Bites::Point;                                            // every point of it
    case Turns::Point: return cosPoint >= kPointCos ? Bites::Point : Bites::No;
    case Turns::Over:  return along >= 0.5f * tipM ? Bites::Edge : Bites::No;          // the head
    default:           return Bites::No;
    }
}
// The spin (rad/s, world) that brings `point` round to the way it flies.
inline void PointSpin(const float point[3], const float vel[3], float w[3])
{
    w[0] = w[1] = w[2] = 0.0f;
    const float lp = Len(point), lv = Len(vel);
    if (!(lp > 1e-4f) || !(lv > 0.1f)) { return; }
    const float a[3] = { point[0] / lp, point[1] / lp, point[2] / lp }, b[3] = { vel[0] / lv, vel[1] / lv, vel[2] / lv };
    float x[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
    const float c = Dot(a, b);
    float s = Len(x);
    const float ang = std::atan2(s, c);
    if (s < 1e-3f) {
        if (c > 0.0f) { return; }
        const bool up = std::fabs(a[1]) < 0.9f;   // right backwards: any way round
        x[0] = up ? -a[2] : 0.0f; x[1] = up ? 0.0f : a[2]; x[2] = up ? a[0] : -a[1];
        s = Len(x);
    }
    const float rate = std::fmin(kTurnRadS, ang / kTurnInS);
    for (int k = 0; k < 3; ++k) { w[k] = x[k] / s * rate; }
}
// End over end, its top going forward.
inline void OverSpin(const float vel[3], float w[3])
{
    const float l = std::sqrt(vel[0] * vel[0] + vel[2] * vel[2]);
    w[0] = l > 0.1f ? vel[2] / l * kOverRadS : 0.0f;
    w[1] = 0.0f;
    w[2] = l > 0.1f ? -vel[0] / l * kOverRadS : 0.0f;
}
// The axis a flat thing is thinnest along, from its shape as balls: 0 / 1 / 2.
inline int ThinAxis(const float (*p)[3], const float* r, int n)
{
    float ext[3] = {};
    for (int k = 0; k < 3; ++k) {
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < n; ++i) { lo = std::fmin(lo, p[i][k] - r[i]); hi = std::fmax(hi, p[i][k] + r[i]); }
        ext[k] = hi - lo;
    }
    return ext[0] <= ext[1] && ext[0] <= ext[2] ? 0 : ext[1] <= ext[2] ? 1 : 2;
}

}  // namespace wflight

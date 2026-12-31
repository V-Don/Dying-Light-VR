// proparc.cpp - see proparc.h. The path is traced against the level at most every 50 ms; the ends are put into the view's frame every update.
#include "proparc.h"

#include <windows.h>
#include <cmath>
#include <initializer_list>

#include "bodygrab.h"      // BodyGrabAisNear, BodyGrabAiDead, BodyGrabObjectAlive, BodyGrabBodyVel
#include "boneblend.h"     // RigGripWorldRead
#include "controllers.h"   // GetControllerPose - DR1
#include "costp.h"         // PERF-P
#include "fistswap.h"      // FistSwapHandVelocity
#include "camhook.h"       // CamHookGetRenderedViewMatrix
#include "handcoll.h"      // HandCollisionWorldPos
#include "headwear.h"      // HeadWorn - BH1
#include "physworld.h"     // PhysWorldRayOwner
#include "proparc_logic.h"
#include "propindex.h"     // PropThrowSpeedCap, PropIndexRealKg
#include "pushgrab.h"      // PushGrabIsEnemy
#include "stabstick.h"     // ThrowAimHelp - the one aim rule for everything thrown
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {
namespace {
using heavy::V3;
V3 ToV(const float p[3]) { return { p[0], p[1], p[2] }; }

struct Shown { float palm[3] = {}, land[3] = {}; float on = 0.0f, bowM = 0.0f; bool show = false; };
volatile LONG g_seq[2] = {};
Shown g_out[2];
ULONGLONG g_outMs[2] = {};
void Write(int h, const Shown& s, ULONGLONG ms)
{
    if (!s.show && !g_out[h].show) { return; }
    InterlockedIncrement(&g_seq[h]);
    MemoryBarrier();
    g_out[h] = s;
    g_outMs[h] = ms;
    MemoryBarrier();
    InterlockedIncrement(&g_seq[h]);
}

constexpr float kDropM = 2.0f;          // held low and over nobody: shown over a drop only, not at every step with a prop
constexpr float kLookM = 30.0f;
constexpr ULONGLONG kTakenMs = 400;     // just taken: no picture yet

struct Plan { V3 v, land, place; float timeS = 0.0f; void* who = nullptr; bool head = false, ok = false; };   // place = what was aimed at without an enemy
struct Arc {
    void* obj = nullptr;
    Plan plan;
    proparc::Way way = proparc::Way::Under;
    bool over = false, mouth = false, hide = true;
    ULONGLONG at = 0, seen = 0, began = 0, overMs = 0, bothMs = 0;
    int hand = 0;
    float kg = 0.0f;
    V3 eye;
    void* said = nullptr;
    bool saidOnce = false;
    proparc::Steady steady; proparc::Glide glide;
} g_arc;
proparc::HandPace g_pace[2];
double MsNow()
{
    static LARGE_INTEGER s_f = {};
    if (!s_f.QuadPart) { QueryPerformanceFrequency(&s_f); }
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) * 1000.0 / static_cast<double>(s_f.QuadPart);
}
struct Threw { void* obj = nullptr; V3 from; ULONGLONG at = 0; } g_threw[4];   // where the last ones left the hand
int g_threwNext = 0;
struct Fell { void* obj = nullptr; int id = -1, body = -1; V3 land, last; ULONGLONG at = 0; float vy = 0.0f; } g_fell;   // the log's check of the forecast
unsigned g_lines = 0, g_ends = 0, g_throws = 0;

// Where the enemies were a moment ago, for the pull (the shared call remembers its own): a walking one is led.
struct Look { void* ai = nullptr; V3 at; ULONGLONG ms = 0; };
Look g_look[2][16];
int g_looked = 0;
ULONGLONG g_lookAt = 0;
V3 WalkOf(const void* ai, V3 at, ULONGLONG now)
{
    V3 v;
    ULONGLONG best = 0;
    for (const auto& l : g_look) {
        for (const Look& s : l) {
            const ULONGLONG age = s.ai == ai ? now - s.ms : 0;
            if (age < 60 || age > 600 || age < best) { continue; }
            best = age;
            v = heavy::Mul(heavy::Sub(at, s.at), 1000.0f / static_cast<float>(age));
        }
    }
    v.y = 0.0f;
    const float sp = heavy::Len(v);
    return sp > 6.0f ? heavy::Mul(v, 6.0f / sp) : v;
}

int Enemies(uintptr_t player, V3 c, float r, proparc::Enemy* out, void** who, int max)
{
    void* ais[16];
    const float at[3] = { c.x, c.y, c.z };
    int n = 0;
    const int m = BodyGrabAisNear(at, r, ais, 16);
    const ULONGLONG now = GetTickCount64();
    const bool keep = now - g_lookAt >= 120;
    if (keep) { g_lookAt = now; g_looked ^= 1; for (Look& l : g_look[g_looked]) { l = Look{}; } }
    for (int i = 0; i < m && n < max; ++i) {
        float p[3];
        if (BodyGrabAiDead(ais[i]) != 0 || !HandCollisionWorldPos(ais[i], p) || !PushGrabIsEnemy(ais[i], reinterpret_cast<void*>(player))) { continue; }
        who[n] = ais[i];
        out[n++] = { ToV(p), WalkOf(ais[i], ToV(p), now) };
        if (keep) { g_look[g_looked][n - 1] = { ais[i], ToV(p), now }; }
    }
    return n;
}
constexpr int kMostRays = 140;          // of one picture: a look among many enemies must not become a hitch
int g_rays = 0;
// Where it first meets something that is not itself, or where it is after kMaxS.
V3 Land(uintptr_t player, void* own, V3 from, V3 v, float mostS = proparc::kMaxS, bool* met = nullptr, const void* target = nullptr)
{
    V3 a = from;
    if (met) { *met = false; }
    for (float t = proparc::kStepS; t < mostS + proparc::kStepS; t += proparc::kStepS) {
        const V3 b = proparc::At(from, v, std::fmin(t, mostS));
        const V3 d = heavy::Sub(b, a);
        const int n = proparc::Pieces(heavy::Len(d));
        for (int k = 0; k < n; ++k) {
            V3 p = heavy::Add(a, heavy::Mul(d, static_cast<float>(k) / n));
            const V3 q = heavy::Add(a, heavy::Mul(d, static_cast<float>(k + 1) / n));
            for (int again = 0; again < 4; ++again) {   // past itself: on from just behind it
                const float fa[3] = { p.x, p.y, p.z }, fb[3] = { q.x, q.y, q.z };
                float hit[3], nrm[3];
                void* owner = nullptr;
                ++g_rays;
                if (!PhysWorldRayOwner(player, fa, fb, hit, nrm, &owner)) { break; }
                if (owner && owner == target) { return ToV(hit); }   // he is what it is meant for
                if (owner != own) { if (met) { *met = true; } return ToV(hit); }
                const V3 left = heavy::Sub(q, ToV(hit));
                const float l = heavy::Len(left);
                if (l < 0.07f) { break; }
                p = heavy::Add(ToV(hit), heavy::Mul(left, 0.05f / l));
            }
        }
        a = b;
    }
    return a;
}
// Where the eyes rest: the first thing on the look that is not the prop.
V3 Gaze(uintptr_t player, const void* own, V3 eye, V3 look)
{
    for (float m = 0.3f; m < kLookM; m += 2.8f) {
        const V3 a = heavy::Add(eye, heavy::Mul(look, m)), b = heavy::Add(eye, heavy::Mul(look, m + 2.8f));
        V3 p = a;
        for (int again = 0; again < 4; ++again) {
            const float fa[3] = { p.x, p.y, p.z }, fb[3] = { b.x, b.y, b.z };
            float hit[3], nrm[3];
            void* owner = nullptr;
            ++g_rays;
            if (!PhysWorldRayOwner(player, fa, fb, hit, nrm, &owner)) { break; }
            if (owner != own) { return ToV(hit); }
            p = heavy::Add(ToV(hit), heavy::Mul(look, 0.05f));
            if (heavy::Dot(heavy::Sub(b, p), look) < 0.05f) { break; }
        }
    }
    return heavy::Add(eye, heavy::Mul(look, kLookM));
}
// The way is free until just before the end. A big thing is wider than its middle: its underside must clear the ledge it goes over.
bool Free(uintptr_t player, void* obj, V3 from, const proparc::Path& p, float kg, const void* target = nullptr)
{
    bool met = false;
    if (p.timeS > 0.1f) { Land(player, obj, from, p.v, p.timeS - 0.05f, &met, target); }
    if (!met && kg > 5.0f && p.timeS > 0.5f) { V3 low = from; low.y -= 0.25f; Land(player, obj, low, p.v, 0.4f, &met, target); }
    return !met;
}
V3 TopOf(void* ai, V3 feet)
{
    float top[3];
    return HeadWearTopOf(ai, top) ? ToV(top) : V3{ feet.x, feet.y + 1.78f, feet.z };
}
// The path onto this enemy, led: over a ledge if need be. False = out of reach, or something stands between.
bool Onto(uintptr_t player, void* obj, V3 from, V3 look, const proparc::Enemy& e, void* ai, proparc::Way way, bool mouth, float kg, bool both, Plan* out)
{
    const V3 head = TopOf(ai, e.feet), at0 = mouth ? V3{ head.x, head.y + 0.05f, head.z } : V3{ e.feet.x, e.feet.y + proparc::kChestM, e.feet.z };
    for (const float up : { 0.0f, 1.5f, 3.0f }) {
        proparc::Path p;
        V3 at = at0;
        for (int k = 0; k < 3; ++k) {
            p = proparc::Fly(mouth ? proparc::Way::Under : way, from, at, look, kg, both, true, up, mouth ? 0.35f : 0.0f);
            at = heavy::Add(at0, heavy::Mul(e.vel, std::fmin(p.timeS, proparc::kMaxS)));
        }
        if (!p.reach || p.timeS > proparc::kMaxS) { return false; }
        if (!Free(player, obj, from, p, kg, ai)) { if (g_rays > kMostRays) { return false; } continue; }
        out->v = p.v; out->land = p.land; out->timeS = p.timeS; out->who = ai; out->head = false; out->ok = true;
        if (mouth) {   // the seat's own rule has the last word: the opening, not the middle, must come down on the head
            const float f[3] = { from.x, from.y, from.z }, walk[1][3] = { { e.vel.x, 0.0f, e.vel.z } };
            float go[3] = { p.v.x, p.v.y, p.v.z }, seat[3], s = 0.0f;
            void* const one[1] = { ai };
            int k = -1;
            if (HeadWearAim(player, obj, f, go, one, walk, 1, seat, &k, &s)) { out->v = ToV(go); out->land = ToV(seat); out->timeS = s; out->head = true; }
        }
        return true;
    }
    return false;
}
Plan ToPlace(uintptr_t player, void* obj, V3 from, V3 look, V3 place, proparc::Way way, float kg, bool both)   // nobody there: the place itself
{
    Plan out;
    out.place = place;
    out.ok = true;
    for (const float up : { 0.0f, 1.5f, 3.0f }) {
        const proparc::Path p = proparc::Fly(way, from, place, look, kg, both, false, up);
        const bool free = Free(player, obj, from, p, kg);
        if (up == 0.0f || (free && p.reach)) { out.v = p.v; }   // HI1: a higher way only if it gets there
        if (free || g_rays > kMostRays) { break; }
    }
    bool met = false;
    out.land = Land(player, obj, from, out.v, proparc::kMaxS, &met);
    if (!proparc::TimeAt(from.y, out.v.y, out.land.y, &out.timeS)) { out.timeS = 0.3f; }
    return out;
}
// The one answer both the picture and the let-go use. keep = whom the arc showed last.
Plan Make(uintptr_t player, void* obj, V3 from, V3 eye, V3 look, proparc::Way way, bool mouth, float kg, bool both, const void* keep)
{
    COSTP("prop arc");
    g_rays = 0;
    const V3 place = Gaze(player, obj, eye, look);
    const Plan none = ToPlace(player, obj, from, look, place, way, kg, both);
    proparc::Enemy e[16];
    void* ais[16];
    const V3 mid = heavy::Mul(heavy::Add(from, none.land), 0.5f);
    const int n = Enemies(player, mid, std::fmin(20.0f, 0.5f * heavy::Len(heavy::Sub(none.land, from)) + 4.0f), e, ais, 16);
    bool out[16] = {};
    for (int again = 0; again < 4 && g_rays <= kMostRays; ++again) {   // the nearest first; the next one when that one is hidden or too far
        int best = -1;
        float bestOff = 1.0f;
        for (int i = 0; i < n; ++i) {
            if (out[i]) { continue; }
            const V3 chest{ e[i].feet.x, e[i].feet.y + proparc::kChestM, e[i].feet.z };
            const float off = proparc::Off(eye, look, none.land, chest) / (ais[i] == keep ? proparc::kKeepShare : 1.0f);
            if (off < bestOff) { bestOff = off; best = i; }
        }
        if (best < 0) { break; }
        out[best] = true;
        Plan p;
        p.place = place;
        if (Onto(player, obj, from, look, e[best], ais[best], way, mouth, kg, both, &p)) { return p; }
    }
    return none;
}
void FellTick(ULONGLONG now)   // the first hard stop of what was thrown: how far from the forecast
{
    Fell& f = g_fell;
    if (!f.obj) { return; }
    float c[3], v[3];
    const bool ok = BodyGrabObjectAlive(f.obj, f.id) && BodyGrabBodyVel(f.obj, f.body, c, v);
    if (ok) { f.last = ToV(c); }
    if (!ok || now - f.at > 4000 || (now - f.at > 150 && v[1] - f.vy > 1.5f)) {
        const V3 d = heavy::Sub(f.last, f.land);
        if (g_ends < 100) { ++g_ends; LOG("[PROPARC] CAME DOWN %.1f s after the let-go, %.2f m from the place the arc showed%s", (now - f.at) / 1000.0f, std::sqrt(d.x * d.x + d.z * d.z), ok ? "" : " (it broke)"); }
        f = Fell{};
        return;
    }
    f.vy = v[1];
}
}  // namespace

void PropArcTick(uintptr_t player, const ArcHeld held[2])
{
    const ULONGLONG now = GetTickCount64();
    FellTick(now);
    for (int k = 0; k < 2; ++k) {
        XrPosef pose{};
        if (GetControllerPose(k ? kLeftHand : kRightHand, pose)) { g_pace[k].Add(MsNow(), { pose.position.x, pose.position.y, pose.position.z }); }
    }
    const bool two = held[0].obj && held[0].obj == held[1].obj;
    const int h = held[0].obj ? 0 : 1;                       // one thing in two hands is one arc; a thing in each: the right one's
    const ArcHeld& it = held[h];
    Shown s[2];
    float gp[3], gc[9], gp2[3], cam[12], c[3], v[3];
    unsigned age = 0;
    if (PropThrowArc && player && it.obj && RigGripWorldRead(h, gp, gc, nullptr) && CamHookGetRenderedViewMatrix(cam, &age) && age < 200 &&
        BodyGrabObjectAlive(it.obj, it.id) && BodyGrabBodyVel(it.obj, it.body, c, v)) {
        if (g_arc.obj != it.obj) { g_arc = Arc{}; g_arc.obj = it.obj; g_arc.began = now; }
        if (two) { g_arc.bothMs = now; }
        g_arc.hand = h;
        const bool both = two || now - g_arc.bothMs < 300;   // the hands never open at once: the throw stays a two-handed one
        float handY = gp[1];
        if (two && RigGripWorldRead(1, gp2, gc, nullptr)) { handY = 0.5f * (gp[1] + gp2[1]); }
        g_arc.over = proparc::Ready(handY, cam[7], g_arc.over);
        if (g_arc.over) { g_arc.overMs = now; }
        const bool coming = heavy::Len(ToV(v)) > 1.5f && now - g_arc.overMs < 500;   // the hand comes down in the throw itself
        g_arc.way = g_arc.over || coming ? proparc::Way::Throw : proparc::Way::Under;
        g_arc.mouth = HeadWearMouthDown(it.obj);
        const V3 eye{ cam[3], cam[7], cam[11] }, look = heavy::Norm({ -cam[2], -cam[6], -cam[10] });
        if (now - g_arc.at >= 50) {
            const bool first = !g_arc.at;
            g_arc.at = now;
            if (first) { const float real = PropIndexRealKg(it.obj); g_arc.kg = real > 0.0f ? real : it.kg; }
            const Plan p = Make(player, it.obj, ToV(c), eye, look, g_arc.way, g_arc.mouth, g_arc.kg, both, g_arc.plan.who);
            if (g_arc.steady.Take(p.who, now)) { g_arc.plan = p; }   // AR1
            const Plan& is = g_arc.plan;
            g_arc.hide = now - g_arc.began < kTakenMs || (g_arc.way == proparc::Way::Under && !is.who && c[1] - is.land.y < kDropM);
            if (!g_arc.hide && (!g_arc.saidOnce || (is.who && is.who != g_arc.said)) && g_lines < 200) {
                ++g_lines;
                g_arc.saidOnce = true;
                g_arc.said = is.who;
                char whom[64] = "";
                if (is.who) { _snprintf_s(whom, sizeof(whom), _TRUNCATE, is.head ? ", ONTO THE HEAD of %p" : ", on enemy %p", is.who); }
                LOG("[PROPARC] SHOWN %.1f kg %s in %s%s: %.1f m/s, it lands %.1f m away and %.1f m lower in %.2f s%s", g_arc.kg, g_arc.way == proparc::Way::Throw ? "over the head" : "held low, underhand",
                    both ? "both hands" : h ? "the LEFT hand" : "the RIGHT hand", g_arc.mouth ? ", BUCKET mouth down" : "", heavy::Len(is.v),
                    std::sqrt((is.land.x - c[0]) * (is.land.x - c[0]) + (is.land.z - c[2]) * (is.land.z - c[2])), c[1] - is.land.y, is.timeS, whom);
            }
        }
        if (g_arc.hide) { g_arc.seen = 0; g_arc.glide = {}; } else {
            const V3 step = heavy::Sub(eye, g_arc.eye);
            const bool goes = !g_arc.plan.who && g_arc.seen && heavy::Len(step) < 1.0f;   // AR1: an enemy's place is his own; a free one walks along
            const V3 land = g_arc.glide.To(g_arc.plan.land, goes ? V3{ step.x, 0.0f, step.z } : V3{}, g_arc.seen ? (now - g_arc.seen) / 1000.0f : 0.0f);
            g_arc.seen = now;
            s[h].bowM = proparc::BowM(std::fmin(g_arc.plan.timeS, proparc::kMaxS));
            const V3 w[2] = { ToV(c), land };
            float* o[2] = { s[h].palm, s[h].land };
            for (int k = 0; k < 2; ++k) {
                const float d[3] = { w[k].x - cam[3], w[k].y - cam[7], w[k].z - cam[11] };
                for (int a = 0; a < 3; ++a) { o[k][a] = d[0] * cam[a] + d[1] * cam[4 + a] + d[2] * cam[8 + a]; }
            }
            s[h].on = g_arc.plan.who ? 1.0f : 0.0f;
            s[h].show = true;
        }
        g_arc.eye = eye;
    }
    for (int k = 0; k < 2; ++k) { Write(k, s[k], now); }
}

// AT1: what the arc shows is what happens. A hand cannot tell how hard it throws, so its own speed counts only where there is no arc.
ArcOff PropArcLetGo(uintptr_t player, void* obj, int id, int body, const float from[3], float v[3], int contacts, bool* still)
{
    const ULONGLONG now = GetTickCount64();
    *still = false;
    if (!player || !obj || HeadWorn(obj)) { return ArcOff::Own; }                 // BH1: it went onto a head in the hand
    const V3 p = ToV(from), hand = ToV(v);
    const float mps = heavy::Len(hand);
    g_threw[g_threwNext] = { obj, p, now };
    g_threwNext = (g_threwNext + 1) % 4;
    if (!PropThrowArc) { return ArcOff::Own; }                                          // off = exactly the throw without us
    Arc a;
    if (g_arc.obj == obj) { a = g_arc; g_arc = Arc{}; }
    const bool shown = a.obj && a.seen && now - a.seen <= 700;
    // it stands on something: put down, unless the hand throws it
    if (contacts > 0 && mps < 1.0f && !(shown && a.way == proparc::Way::Throw)) { return ArcOff::Own; }
    if (a.obj) {   // DR1: the hand opened and hardly moved
        const double t = MsNow();
        float pace = g_pace[a.hand].Mps(t);
        if (now - a.bothMs < 500) { pace = std::fmax(pace, g_pace[1 - a.hand].Mps(t)); }
        const float ox = a.plan.land.x - p.x, oz = a.plan.land.z - p.z, off = std::sqrt(ox * ox + oz * oz);
        const bool fall = proparc::LetsGo(pace, shown && a.plan.ok && a.plan.who, a.plan.head, off, p.y - a.plan.land.y) == proparc::Lets::Fall;
        if (pace >= 0.0f && pace < proparc::kStillMps && g_throws < 300) {
            ++g_throws;
            LOG("[PROPARC] DROPPED: the hand moved at %.2f m/s at most (under %.1f), the prop %.1f - %s", pace, proparc::kStillMps, mps,
                fall ? "it falls" : "along the arc, onto the enemy below");
        }
        if (fall) {   // it takes the player's own way along, not the last sway in the hand
            float w[3];
            if (FistSwapHandVelocity(a.hand, w) && heavy::Len(ToV(w)) < mps) { v[0] = w[0]; v[1] = w[1]; v[2] = w[2]; }
            *still = a.mouth;
            return ArcOff::Dropped;
        }
    }
    float kg = a.kg > 0.0f ? a.kg : PropIndexRealKg(obj), com[3];
    int bi = -1;
    if (!(kg > 0.0f) && BodyGrabBodyNear(obj, from, &bi, com, &kg) != 1) { kg = 0.0f; }
    // no arc, but thrown the way he looks: the same throw. Thrown another way (behind him, aside): the hand's own.
    const V3 flat{ hand.x, 0.0f, hand.z }, to{ a.plan.v.x, 0.0f, a.plan.v.z };
    const bool along = heavy::Dot(flat, to) > 0.35f * heavy::Len(flat) * heavy::Len(to);
    g_rays = 0;
    if (a.obj && a.plan.ok && (shown || (mps >= 2.0f && along))) {
        const bool both = now - a.bothMs < 500;
        Plan is;
        if (a.plan.who) {   // where he is now
            proparc::Enemy e[16];
            void* who[16];
            const int n = Enemies(player, a.plan.land, 6.0f, e, who, 16);
            for (int i = 0; i < n && !is.ok; ++i) { if (who[i] == a.plan.who) { Onto(player, obj, p, heavy::Norm(a.plan.v), e[i], who[i], a.way, a.mouth, kg, both, &is); } }
        }
        if (!is.ok) { is = ToPlace(player, obj, p, heavy::Norm(a.plan.v), a.plan.who ? a.plan.land : a.plan.place, a.way, kg, both); }
        v[0] = is.v.x; v[1] = is.v.y; v[2] = is.v.z;
        *still = a.mouth;   // it keeps its mouth down on the way
        const float dx = is.land.x - a.plan.land.x, dz = is.land.z - a.plan.land.z;
        if (g_throws < 300) {
            ++g_throws;
            char whom[80] = " | at nobody";
            if (is.who) { _snprintf_s(whom, sizeof(whom), _TRUNCATE, is.head ? " | ONTO THE HEAD of %p" : " | at enemy %p", is.who); }
            LOG("[PROPARC] LET GO %.1f kg%s, %s ALONG THE ARC (%s): %.1f m/s, the hand had %.1f; there in %.2f s, %.1f m away, %.2f m from the place it showed%s", kg, a.mouth ? " mouth down" : "",
                a.way == proparc::Way::Throw ? "THROWN" : "TOSSED underhand", shown ? "shown" : "not shown, thrown the way he looks", heavy::Len(is.v), mps, is.timeS,
                std::sqrt((is.land.x - p.x) * (is.land.x - p.x) + (is.land.z - p.z) * (is.land.z - p.z)), std::sqrt(dx * dx + dz * dz), whom);
        }
        g_fell = Fell{};
        g_fell.obj = obj; g_fell.id = id; g_fell.body = body; g_fell.at = now; g_fell.last = p; g_fell.vy = v[1];
        g_fell.land = shown ? a.plan.land : is.land;                              // what he SAW, not what we worked out after it
        return ArcOff::Threw;
    }
    // no arc at all (the light hold), or thrown another way: the weapons' and grenades' own help, from 4 m/s on
    char said[200] = "";
    const bool turned = mps >= throwaim::kMinMps && ThrowAimHelp(player, from, v, said, sizeof(said), obj, kThrowProp);
    if (mps >= 1.0f && g_throws < 300) {
        ++g_throws;
        LOG("[PROPARC] LET GO %.1f kg at the hand's own %.1f m/s, no arc was shown%s", kg, mps, said);
    }
    return turned ? ArcOff::Threw : ArcOff::Own;
}

bool PropArcClose(const void* obj, const float at[3])
{
    const ULONGLONG now = GetTickCount64();
    const Threw* last = nullptr;
    for (const Threw& t : g_threw) { if (obj && t.obj == obj && now - t.at < 3000 && (!last || t.at > last->at)) { last = &t; } }
    return last && proparc::Close(last->from, ToV(at));
}

bool PropArcRead(int hand, float palm[3], float land[3], float* on, float* bowM)
{
    if (hand != 0 && hand != 1) { return false; }
    for (int attempt = 0; attempt < 8; ++attempt) {
        const LONG s0 = g_seq[hand];
        if (s0 & 1) { continue; }
        MemoryBarrier();
        const Shown s = g_out[hand];
        const ULONGLONG ms = g_outMs[hand];
        MemoryBarrier();
        if (g_seq[hand] != s0) { continue; }
        if (!s.show || GetTickCount64() - ms > 150) { return false; }
        for (int k = 0; k < 3; ++k) { palm[k] = s.palm[k]; land[k] = s.land[k]; }
        *on = s.on;
        *bowM = s.bowM;
        return true;
    }
    return false;
}

}  // namespace dlvr

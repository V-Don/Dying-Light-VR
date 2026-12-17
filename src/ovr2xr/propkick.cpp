// propkick.cpp - K1: the kick is physical (propkick.h).
#include "propkick.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "bodycombat_logic.h"  // TrackingToWorld
#include "bodygrab.h"
#include "camhook.h"           // CamHookGetRenderedViewMatrix: where the player looks
#include "boneblend.h"         // RigLegsRead, RigTrackingFrameRead, RigGripWorldRead
#include "controllers.h"       // GetFootTrackerPose
#include "fistswap.h"          // FistSwapLiveObject
#include "handcoll.h"          // HandCollisionWorldPos
#include "heavyprop.h"
#include "impact.h"            // ImpactNoteTouch
#include "lidhand.h"           // LidObjSetVel
#include "physhold.h"          // HoldSpared
#include "physworld.h"         // PhysWorldRayOwner
#include "playerbody.h"        // SolidsOf, the body's facing
#include "propguard.h"
#include "propindex.h"
#include "propindex_logic.h"
#include "propkick_logic.h"
#include "propstab.h"          // PropStabLodgedIn
#include "pushgrab.h"          // PushGrabIsEnemy
#include "stabstick.h"         // StabStickHolds
#include "throwable.h"         // ThrowableCharge
#include "throwaim_logic.h"
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

namespace {

using kick::V3; using kick::Add; using kick::Sub; using kick::Mul; using kick::Dot; using kick::Len; using kick::Norm;

V3 ToV(const float a[3]) { return { a[0], a[1], a[2] }; }
double Clock()
{
    static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return 1.0 / static_cast<double>(q.QuadPart); }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) * f;
}
const char* StateName(int s)
{
    static const char* const k[] = { "a real foot", "KickAir", "Kick", "KickMedium", "KickLow", "DROPKICK", "dropkick, up", "dropkick, up fast", "SlideBegin", "SlideLoop", "SlideKick", "SlideEnd" };
    return s >= 0 && s <= 11 ? k[s] : "?";
}

struct Foot { kick::Leg leg; double at = 0.0; bool on = false; };
Foot g_foot[2];
kick::Hits g_hits;
int g_state = -99;
ULONGLONG g_blow = 0;         // when this blow began
float g_top = 0.0f, g_reach = 0.0f;
kick::Spot g_spot[12];        // where the foot was furthest out, by the kind of kick
int g_made = 0, g_touched = 0;
bool g_noBones = false;
unsigned g_lines = 0;
bool Line() { return g_lines < 300 ? (++g_lines, true) : false; }

// the people round the player when the blow began: where each was, so that it is hit where it will be; and who was a ragdoll already
struct Seen { void* ai = nullptr; int id = -1; V3 at; double t = 0.0; bool down = false; };
Seen g_seen[32];
int g_nSeen = 0;
ULONGLONG g_lookedAt = 0;
void LookRound(uintptr_t player, const float feet[3])
{
    g_nSeen = 0;
    g_lookedAt = GetTickCount64();
    void* ais[32];
    const int n = BodyGrabAisNear(feet, throwaim::kMaxM, ais, 32);
    const double t = Clock();
    for (int i = 0; i < n; ++i) {
        Seen s;
        float p[3];
        if (!ais[i] || reinterpret_cast<uintptr_t>(ais[i]) == player || !BodyGrabObjectId(ais[i], &s.id) || !HandCollisionWorldPos(ais[i], p)) { continue; }
        s.ai = ais[i];
        s.at = ToV(p);
        s.t = t;
        BodyGrabHitbox hb[2];
        s.down = Len(Sub(s.at, ToV(feet))) < 4.0f && BodyGrabRagdollHitboxes(s.ai, hb, 2) > 0;
        g_seen[g_nSeen++] = s;
    }
}
// Whoever a kicked thing can fly to: alive, an enemy, in sight. Chest and head: the nearer to where it goes wins.
int Targets(uintptr_t player, V3 from, V3 way, throwaim::Target* out, void** who, int cap)
{
    int n = 0;
    const double now = Clock();
    for (int i = 0; i < g_nSeen && n + 2 <= cap; ++i) {
        const Seen& s = g_seen[i];
        float p[3];
        if (!BodyGrabObjectAlive(s.ai, s.id) || BodyGrabAiDead(s.ai) != 0 || !HandCollisionWorldPos(s.ai, p)) { continue; }
        const V3 feet = ToV(p), chest = { feet.x, feet.y + 1.2f, feet.z }, head = { feet.x, feet.y + 1.65f, feet.z }, to = Sub(chest, from);
        const float d = Len(to), level = std::sqrt(to.x * to.x + to.z * to.z) * std::sqrt(way.x * way.x + way.z * way.z);
        if (d < throwaim::kMinM || d > throwaim::kMaxM || to.x * way.x + to.z * way.z < 0.9f * level) { continue; }   // over 26 degrees to a side: Help has the real cone
        if (!PushGrabIsEnemy(s.ai, reinterpret_cast<void*>(player))) { continue; }
        const float a[3] = { from.x, from.y + 0.15f, from.z }, b[3] = { chest.x, chest.y, chest.z };
        float hit[3], nrm[3];
        void* owner = nullptr;
        // behind a wall, or behind someone else
        if (PhysWorldRayOwner(player, a, b, hit, nrm, &owner) && owner != s.ai && Len(Sub(chest, ToV(hit))) > 0.6f && Len(Sub(ToV(hit), from)) > 0.3f) { continue; }
        const double dt = now - s.t;
        V3 v = dt > 0.06 ? Mul(Sub(feet, s.at), static_cast<float>(1.0 / dt)) : V3{};
        if (Len(v) > 8.0f) { v = {}; }
        who[n] = s.ai;
        out[n++] = { chest, v };
        who[n] = s.ai;
        out[n++] = { head, v };
    }
    return n;
}

struct Blow { int state = 0, foot = 0; bool tracker = false; V3 facing, look, feet; kick::Leg a, b; float dt = 0.0f; };

// The level way the player looks; without a camera the way the body faces.
V3 LookWay(V3 facing)
{
    float c[12];
    unsigned age = 0;
    const V3 l = CamHookGetRenderedViewMatrix(c, &age) && age < 500 ? kick::LevelLook({ -c[2], -c[6], -c[10] }, { c[1], c[5], c[9] }) : V3{};
    return Len(l) > 0.5f ? l : facing;
}
// Nothing but the enemy himself on the way there, from the thing or from the player's eyes (a kerb or a body on the ground does not hide him).
bool InSight(uintptr_t player, V3 from, V3 chest, const void* ai)
{
    const float a[3] = { from.x, from.y, from.z }, b[3] = { chest.x, chest.y, chest.z };
    float hit[3], nrm[3];
    void* owner = nullptr;
    return !PhysWorldRayOwner(player, a, b, hit, nrm, &owner) || owner == ai || Len(Sub(chest, ToV(hit))) < 0.6f || Len(Sub(ToV(hit), from)) < 0.3f;
}
// The kick's own aim: at the chest of whoever stands nearest to the middle of the look, where that one will be.
V3 LookAim(uintptr_t player, const Blow& k, V3 middle, float leaves, char* aimed, size_t n)
{
    const double now = Clock();
    float best = 1e9f, flies = 0.0f, away = 0.0f;
    V3 out;
    const void* who = nullptr;
    int wide = 0, hidden = 0, far_ = 0, dead = 0;
    for (int i = 0; i < g_nSeen; ++i) {
        const Seen& s = g_seen[i];
        float p[3];
        if (!BodyGrabObjectAlive(s.ai, s.id) || BodyGrabAiDead(s.ai) != 0 || !HandCollisionWorldPos(s.ai, p) || !PushGrabIsEnemy(s.ai, reinterpret_cast<void*>(player))) { ++dead; continue; }
        const V3 at = ToV(p), chest = { at.x, at.y + 1.15f, at.z };
        const float sc = kick::AimScore(k.feet, k.look, at);
        if (sc < 0.0f) { ++wide; continue; }
        if (sc >= best) { continue; }
        if (!InSight(player, { middle.x, middle.y + 0.15f, middle.z }, chest, s.ai) && !InSight(player, { k.feet.x, k.feet.y + 1.55f, k.feet.z }, chest, s.ai)) { ++hidden; continue; }
        const double dt = now - s.t;
        V3 v = dt > 0.06 ? Mul(Sub(at, s.at), static_cast<float>(1.0 / dt)) : V3{}, want;
        if (Len(v) > 6.0f) { v = {}; }
        float t = Len(Sub(chest, middle)) / leaves;
        bool ok = true;
        for (int j = 0; j < 3 && ok; ++j) { ok = throwaim::Arc(middle, Add(chest, Mul(v, t)), leaves, throwaim::kG, &want, &t); }
        if (!ok || want.y > leaves * std::sin(kick::kAimUpDeg / 57.29578f)) { ++far_; continue; }
        best = sc;
        out = want;
        who = s.ai;
        flies = t;
        away = Len(Sub(chest, middle));
    }
    const float turn = std::acos(std::fmax(-1.0f, std::fmin(1.0f, Dot(k.look, k.facing)))) * 57.29578f;
    if (!who) {
        std::snprintf(aimed, n, " | NOBODY to aim at (%d to the sides, %d hidden, %d out of reach, %d no living enemy): straight where you look (%.0f deg from the body)", wide, hidden, far_, dead, turn);
        return Mul(kick::ChargeWay(k.look), leaves);
    }
    std::snprintf(aimed, n, " | AIMED at enemy %p, %.1f m away (%.2f s), the look %.0f deg from the body", who, away, flies, turn);
    return out;
}

// Where a thing goes that leaves at this speed. light = a ball, aimed.
V3 Away(uintptr_t player, const Blow& k, const kick::Touch& t, V3 middle, float leaves, bool light, bool charge, char* aimed, size_t n)
{
    if (light && KickMagnet && !k.tracker) { return LookAim(player, k, middle, leaves, aimed, n); }   // a real foot (a tracker) says itself where it goes
    if (!light) {   // it slides or tips: pushed where the foot goes, hardly up
        const V3 l = { t.vel.x, 0.0f, t.vel.z };
        return Mul(Norm(Add(Len(l) > 0.5f ? Norm(l) : k.facing, { 0.0f, 0.08f, 0.0f })), leaves);
    }
    const V3 v = Mul(kick::BallWay(t.vel, k.facing), leaves);
    throwaim::Target to[24];
    void* who[24];
    const int nt = leaves >= throwaim::kMinMps ? Targets(player, middle, v, to, who, 24) : 0;
    throwaim::Aim a = throwaim::Help(middle, v, to, nt);
    if (a.i < 0 && KickMagnet) { a = throwaim::Help(middle, v, to, nt, kick::kWideConeDeg); }
    if (a.i < 0) {
        std::snprintf(aimed, n, " | nobody in the cone (%d looked at)%s", nt / 2, charge && KickMagnet ? ", a charge: straight ahead" : "");
        return charge && KickMagnet ? Mul(kick::ChargeWay(k.facing), leaves) : v;
    }
    std::snprintf(aimed, n, " | AIMED %.1f deg onto enemy %p, %.1f m away (%.2f s)", a.offDeg, who[a.i], Len(Sub(to[a.i].at, middle)), a.timeS);
    return a.v;
}

bool InAHand(void* o, V3 at)
{
    if (o == BodyGrabHeldObject(0, nullptr) || o == BodyGrabHeldObject(1, nullptr) || HoldSpared(o) || StabStickHolds(o) || PropStabLodgedIn(0, o) || PropStabLodgedIn(1, o)) { return true; }
    for (int h = 0; h < 2; ++h) {   // a live charge in a hand is no prop of the holds: what lies in a closed hand is held
        float p[3], c[9];
        if (BodyGrabSqueezeOf(h ? 0 : 1) > 0.3f && RigGripWorldRead(h, p, c, nullptr) && Len(Sub(ToV(p), at)) < 0.3f) { return true; }
    }
    return false;
}
// The magnet's question: is it in a hand NOW? What was let go counts from the first moment on.
bool HeldNow(void* o, V3 at, int charge)
{
    if (o == BodyGrabHeldObject(0, nullptr) || o == BodyGrabHeldObject(1, nullptr) || PhysWorldHoldingObject(o) || HoldTaken(o) || StabStickHolds(o) || PropStabLodgedIn(0, o) ||
        PropStabLodgedIn(1, o)) { return true; }
    for (int h = 0; h < 2; ++h) {
        float p[3], c[9];
        // launched and live: only the hand that caught it. Any other item: what lies in a closed hand
        const bool mine = charge > 0 ? FistSwapHoldsCharge(h) : BodyGrabSqueezeOf(h ? 0 : 1) >= 0.35f;
        if (mine && RigGripWorldRead(h, p, c, nullptr) && Len(Sub(ToV(p), at)) < (charge > 0 ? 0.35f : 0.2f)) { return true; }
    }
    return false;
}

// ---- N1: the magnet ----
struct Magnet {
    bool done = false;              // this kick has had its one thing
    void* obj = nullptr;
    int id = -1;
    ULONGLONG at = 0;
    unsigned saw = 0, held = 0, wall = 0, heavy = 0;   // the most it saw in one look, and what it left alone
} g_mag;
bool Coming(const void* o) { return o && g_mag.obj == o; }

// A body that lay on the ground before this blow. Whoever the game's own kick throws down now has got its blow.
void KickBody(const Blow& k, void* o, ULONGLONG now)
{
    bool down = k.tracker && !kick::On(k.state);
    for (int s = 0; s < g_nSeen && !down; ++s) { down = g_seen[s].ai == o && g_seen[s].down; }
    if (!down || o == BodyGrabHeldObject(0, nullptr) || o == BodyGrabHeldObject(1, nullptr) || o == BodyGrabHeldLiveAi(0) || o == BodyGrabHeldLiveAi(1)) { return; }
    BodyGrabHitbox hb[24];
    const int nh = BodyGrabRagdollHitboxes(o, hb, 24);
    if (nh <= 0 || (nh < 8 && BodyGrabAiDead(o) == 0)) { return; }   // one that stands, with a limp arm
    kick::Touch best;
    int part = -1;
    for (int b = 0; b < nh; ++b) {
        const pbody::Solid s = SolidOfHitbox(hb[b]);
        const kick::Touch t = kick::Sweep(k.a, k.b, k.dt, &s, 1);
        if (t.on && (part < 0 || t.t < best.t)) { best = t; part = b; }
    }
    float pc[3], pv[3], com[3], m = 0.0f;
    int bi = -1;
    if (part < 0 || !BodyGrabBodyVel(o, hb[part].body, pc, pv) || BodyGrabBodyNear(o, pc, &bi, com, &m) != 1 || !(m > 0.0f)) { return; }
    ++g_touched;
    const float v = kick::Speed(k.state, k.tracker, kick::Into(best, ToV(pc)));
    if (!(v > 0.0f)) { return; }
    const V3 dir = Norm(Add(Norm(best.vel), { 0.0f, 0.15f, 0.0f }));
    const float room = std::fmax(0.0f, kick::kPartMaxMps - Dot(ToV(pv), dir)), J = std::fmin(heavy::StrikeImpulse(kick::Kg(k.state), m, v), m * room), F = push::ForceOf(J);
    const float f[3] = { dir.x * F, dir.y * F, dir.z * F };
    const bool ok = J > 0.0f && BodyGrabPushBody(o, hb[part].body, pc, f);
    kick::Note(g_hits, o, now);
    ImpactNoteTouch(o);
    ++g_made;
    if (Line()) {
        LOG("[KICK] %s, %s %s at %.1f m/s (counts as %.1f) -> a body on the ground %p, part %d (%.1f kg): %.0f N s, +%.1f m/s%s", StateName(k.state), k.foot ? "LEFT" : "RIGHT",
            best.shin ? "shin" : "foot", Len(best.vel), v, o, hb[part].body, m, J, J / m, ok ? "" : " *** REFUSED ***");
    }
}

// What can be kicked, its middle, weight and speed now.
struct Thing {
    bool item = false, limb = false, known = false, runs = false;
    int charge = -1;                // ThrowableCharge: > 0 = live
    PropHit p;
    V3 middle, vel;
    float m = 0.0f;
    const char* What() const { return charge > 0 ? "LIVE CHARGE" : item ? "item" : limb ? "limb" : "prop"; }
};
bool ReadThing(void* o, Thing* out)
{
    Thing t;
    t.item = FistSwapLiveObject(reinterpret_cast<uintptr_t>(o));   // a world item or a live charge
    t.limb = !t.item && BodyGrabIsRelict(o);                       // a severed limb
    t.known = PropIndexGet(o, &t.p);
    if (!t.item && !t.limb && (!t.known || !t.p.movable || t.p.anchored || (t.p.kind & propidx::kWeapon) || PropAnchored(o))) { return false; }
    t.charge = t.item ? ThrowableCharge(o) : -1;
    float c[3] = {}, v[3] = {};
    t.m = t.known ? t.p.mass : 0.0f;
    t.runs = BodyGrabBodyVel(o, 0, c, v);
    if (t.runs) {
        int bi = -1;
        float com[3], kg = 0.0f;
        if (BodyGrabBodyNear(o, c, &bi, com, &kg) == 1 && kg > 0.0f) { t.m = kg; std::memcpy(c, com, sizeof(c)); }
    } else if (t.known) {
        for (int j = 0; j < 3; ++j) { c[j] = 0.5f * (t.p.wmn[j] + t.p.wmx[j]); }
    } else {
        float W[12], I[12];
        if (!HeavyPropObjXf(o, W, I)) { return false; }
        c[0] = W[3]; c[1] = W[7]; c[2] = W[11];
    }
    if (t.item && !(t.m > 0.05f)) { t.m = 0.6f; }
    t.middle = ToV(c);
    t.vel = ToV(v);
    *out = t;
    return true;
}

// How it really flies, 0.15 s later (the log): did something turn it on its way?
struct Watch { void* obj = nullptr; int id = -1; ULONGLONG at = 0; V3 from, sent; } g_watch;
void WatchTick(ULONGLONG now)
{
    if (!g_watch.obj || now - g_watch.at < 150) { return; }
    void* o = g_watch.obj;
    g_watch.obj = nullptr;
    Thing x;
    if (!BodyGrabObjectAlive(o, g_watch.id) || !ReadThing(o, &x)) { return; }
    const V3 gone = Sub(x.middle, g_watch.from);
    const float l = Len(gone) * Len(g_watch.sent), deg = l > 1e-3f ? std::acos(std::fmax(-1.0f, std::fmin(1.0f, Dot(gone, g_watch.sent) / l))) * 57.29578f : 0.0f;
    if (Line()) { LOG("[KICK] %p, %llu ms on: %.2f m away, %.0f deg off its way, at %.1f m/s%s", o, now - g_watch.at, Len(gone), deg, Len(x.vel), deg > 20.0f ? " *** something turned it ***" : ""); }
}

// It leaves the foot. hits = the leg's speed into it.
void Send(uintptr_t player, const Blow& k, void* o, const Thing& x, const kick::Touch& t, float hits, bool magnet, ULONGLONG now)
{
    float leaves = kick::LeaveMps(kick::Kg(k.state), x.m, hits);
    if (x.item && KickMagnet && !k.tracker) { leaves = std::fmax(leaves, kick::kAimedMps); }   // a weapon or a charge the foot only brushed gets there too
    const bool light = x.m < kick::kLightKg || magnet;
    char aimed[220] = "";
    const V3 out = Away(player, k, t, x.middle, leaves, light, x.charge > 0, aimed, sizeof(aimed));
    bool ok;
    if (x.item) {   // as the hands' own blows on items (fistswap.cpp): the speed itself
        const float to[3] = { out.x, out.y, out.z };
        ok = LidObjSetVel(o, to);
        if (ok) { FistSwapNoteFlight(o, 2); }   // WEAPONS F2: it flies from here on (2 = xray::kKicked)
        ImpactNoteTouch(o);
    } else {
        // a ball leaves with exactly this speed, whatever it did before; a big thing gets the blow on top of what it does
        const V3 dv = light && x.runs ? Sub(out, x.vel) : out, way = Norm(dv);
        const float at[3] = { t.at.x, t.at.y, t.at.z }, dir[3] = { way.x, way.y, way.z };
        ok = HeavyPropKicked(o, light ? nullptr : at, dir, x.m * std::fmin(Len(dv), 2.0f * kick::kMaxMps));
    }
    kick::Note(g_hits, o, now);
    if (ok && light && BodyGrabObjectId(o, &g_watch.id)) { g_watch.obj = o; g_watch.at = now; g_watch.from = x.middle; g_watch.sent = out; }
    ++g_made;
    if (Line()) {
        LOG("[KICK] %s, %s %s at %.1f m/s (counts as %.1f, %.0f kg) -> %s '%s' %p (%.1f kg%s): leaves at %.1f m/s (%.1f %.1f %.1f)%s%s", StateName(k.state), k.foot ? "LEFT" : "RIGHT",
            magnet ? "MAGNET" : t.shin ? "shin" : "foot", Len(t.vel), hits, kick::Kg(k.state), x.What(), x.known ? x.p.mesh : "?", o, x.m, x.runs ? "" : ", frozen", leaves, out.x,
            out.y, out.z, aimed, ok ? "" : " *** REFUSED ***");
    }
}

void KickThing(uintptr_t player, const Blow& k, void* o, ULONGLONG now)
{
    Thing x;
    if (!ReadThing(o, &x)) { return; }
    pbody::Solid s[pbody::kSolidsMax];
    int ns = SolidsOf(o, pbody::Pose{}, s, pbody::kSolidsMax);
    if (ns <= 0) { s[0] = pbody::Solid{}; s[0].c = x.middle; s[0].half = { 0.07f, 0.07f, 0.07f }; ns = 1; }   // a grenade the index does not have
    const kick::Touch t = kick::Sweep(k.a, k.b, k.dt, s, ns);
    if (!t.on || (InAHand(o, x.middle) && !Coming(o))) { return; }
    ++g_touched;
    if (Dot(Sub(x.middle, k.b.knee), k.facing) < -0.35f) { return; }   // behind the player: the leg drawing back
    const float hits = kick::Speed(k.state, k.tracker, kick::Into(t, x.middle));
    if (!(hits > 0.0f) || !(x.m > 0.05f) || x.m > 600.0f) { return; }
    Send(player, k, o, x, t, hits, false, now);
}

void KickAll(uintptr_t player, const Blow& k, ULONGLONG now)
{
    const V3 mid = kick::Mix(k.a.ankle, k.b.ankle, 0.5f);
    const float c[3] = { mid.x, mid.y, mid.z };
    uintptr_t objs[48];
    const int n = BodyGrabObjectsNear(c, 1.2f + 0.5f * kick::Moved(k.a, k.b), objs, 48);
    const bool blow = kick::On(k.state);
    for (int i = 0; i < n; ++i) {
        void* o = reinterpret_cast<void*>(objs[i]);
        if (!o || objs[i] == player || kick::Had(g_hits, o, blow ? g_blow : kick::kNoBlow, now, 400)) { continue; }
        if (BodyGrabIsAi(o)) { KickBody(k, o, now); } else { KickThing(player, k, o, now); }
    }
}

// Nothing of the level, and nothing else, between the player and it: seen from the hips or from the knees.
bool Reaches(uintptr_t player, V3 feet, void* o, V3 p)
{
    for (const float up : { 0.95f, 0.40f }) {
        const float a[3] = { feet.x, feet.y + up, feet.z }, b[3] = { p.x, p.y, p.z };
        float hit[3], nrm[3];
        void* owner = nullptr;
        if (Len(Sub(p, ToV(a))) < 0.05f || !PhysWorldRayOwner(player, a, b, hit, nrm, &owner) || owner == o || Len(Sub(ToV(hit), p)) < 0.12f) { return true; }
    }
    return false;
}

void MagnetTake(uintptr_t player, V3 feet, V3 facing, int state, ULONGLONG now)
{
    const V3 f = Norm(V3{ facing.x, 0.0f, facing.z });
    if (!(Len(f) > 0.5f)) { return; }
    const float c[3] = { feet.x + 0.6f * f.x, feet.y + 0.6f, feet.z + 0.6f * f.z };
    uintptr_t objs[96];
    const int n = BodyGrabObjectsNear(c, 1.7f, objs, 96);
    kick::Pick best;
    void* take = nullptr;
    Thing it;
    kick::InZone where;
    unsigned saw = 0, held = 0, wall = 0, heavy = 0;
    for (int i = 0; i < n; ++i) {
        void* o = reinterpret_cast<void*>(objs[i]);
        Thing x;
        if (!o || objs[i] == player || BodyGrabIsAi(o) || !ReadThing(o, &x)) { continue; }
        const V3 p = x.known && !x.item && !x.limb ? kick::NearPoint(feet, f, x.p.wmn, x.p.wmx) : x.middle;
        const kick::InZone z = kick::Zone(feet, f, p, x.item);
        if (!z.on) { continue; }
        ++saw;
        if (x.m > kick::kMagnetKg || !(x.m > 0.05f)) { ++heavy; continue; }
        if (kick::Had(g_hits, o, g_blow, now, 400)) { continue; }
        if (HeldNow(o, x.middle, x.charge)) { ++held; continue; }
        const V3 d = Sub(p, feet);
        const kick::Pick me = { x.charge > 0 ? kick::kCharge : x.item ? kick::kItem : kick::kProp, std::sqrt(d.x * d.x + d.z * d.z) };
        if (!kick::Better(me, best)) { continue; }
        if (!Reaches(player, feet, o, p)) { ++wall; continue; }
        best = me;
        take = o;
        it = x;
        where = z;
    }
    g_mag.saw = std::max(g_mag.saw, saw);
    g_mag.held = std::max(g_mag.held, held);
    g_mag.wall = std::max(g_mag.wall, wall);
    g_mag.heavy = std::max(g_mag.heavy, heavy);
    int id = -1;
    if (!take || !BodyGrabObjectId(take, &id)) { return; }
    g_mag.done = true;
    g_mag.obj = take;
    g_mag.id = id;
    g_mag.at = now;
    const V3 meet = Add(feet, Add(Mul(f, g_spot[state].ahead), { 0.0f, g_spot[state].up, 0.0f })), v = kick::PullVel(it.middle, meet, kick::kPullS);
    bool ok = true;
    if (!it.item) {                 // a prop: one blow that carries it there (and wakes it, if it was frozen)
        const V3 dv = it.runs ? Sub(v, it.vel) : v, way = Norm(dv);
        const float dir[3] = { way.x, way.y, way.z };
        ok = HeavyPropKicked(take, nullptr, dir, it.m * Len(dv));
    }
    if (Line()) {
        LOG("[KICK] MAGNET, %llu ms into %s: %u in the zone (%u in a hand, %u behind something, %u too heavy) -> takes %s '%s' %p (%.1f kg%s), %.2f m ahead, %.2f m to the %s, %.2f m up, "
            "moving at %.1f m/s%s", now - g_blow, StateName(state), saw, held, wall, heavy, it.What(), it.known ? it.p.mesh : "?", take, it.m, it.runs ? "" : ", frozen", where.ahead,
            std::fabs(where.side), where.side < 0.0f ? "left" : "right", where.up, Len(it.vel), ok ? "" : " *** it did not come ***");
    }
    if (!ok) { g_mag.obj = nullptr; }
}

void MagnetTick(uintptr_t player, const RigLegs& legs, V3 feet, V3 facing, ULONGLONG now)
{
    const int state = legs.state;
    if (!KickMagnet) { g_mag.obj = nullptr; return; }
    const V3 f = Norm(V3{ facing.x, 0.0f, facing.z });
    // the foot that goes out
    const bool leg = legs.bones && Len(Sub(ToV(legs.ankle[0]), feet)) < 3.0f;
    int foot = 0;
    float out = -1e9f;
    for (int h = 0; h < 2 && leg; ++h) { const float a = Dot(Sub(ToV(legs.toe[h]), feet), f); if (a > out) { out = a; foot = h; } }
    if (!g_mag.obj && !g_mag.done && kick::IsKick(state) && now - g_blow <= kick::kTakeMs && (leg ? out > 0.30f || now - g_blow >= kick::kWindUpMs : now - g_blow >= kick::kWindUpMs)) {
        MagnetTake(player, feet, f, state, now);
    }
    if (!g_mag.obj) { return; }
    Thing x;
    if (!BodyGrabObjectAlive(g_mag.obj, g_mag.id) || kick::Had(g_hits, g_mag.obj, g_blow, now, 400) || !ReadThing(g_mag.obj, &x) || HeldNow(g_mag.obj, x.middle, x.charge)) {
        g_mag.obj = nullptr;        // gone, taken, or the foot itself has hit it
        return;
    }
    const int s = kick::On(state) ? state : kick::kStand;
    const V3 meet = Add(feet, Add(Mul(f, g_spot[s].ahead), { 0.0f, g_spot[s].up, 0.0f }));
    const ULONGLONG since = now - g_mag.at;
    const float toFoot = leg ? Len(Sub(x.middle, kick::Mix(ToV(legs.ankle[foot]), ToV(legs.toe[foot]), 0.5f))) : 1e9f;
    if (kick::PullStep(Len(Sub(x.middle, meet)), toFoot, x.item || x.runs, since) == kick::Pull::Wait) {
        if (since > kick::kWakeLateMs) {
            if (Line()) { LOG("[KICK] MAGNET *** '%s' %p did not wake: left where it is ***", x.known ? x.p.mesh : "?", g_mag.obj); }
            g_mag.obj = nullptr;
        } else if (x.item) {
            const V3 v = kick::PullVel(x.middle, meet, kick::kPullS - since * 0.001f);
            const float to[3] = { v.x, v.y, v.z };
            LidObjSetVel(g_mag.obj, to);
        }
        return;
    }
    Blow k;
    k.state = s;
    k.foot = foot;
    k.facing = f;
    k.look = LookWay(f);
    k.feet = feet;
    kick::Touch t;                  // the foot's blow, straight ahead
    t.on = true;
    t.vel = Mul(f, std::fmax(g_top < kick::kMaxMps ? g_top : kick::kMaxMps, kick::kMinMps));
    t.at = x.middle;
    void* o = g_mag.obj;
    g_mag.obj = nullptr;
    Send(player, k, o, x, t, Len(t.vel), true, now);
}

}  // namespace

bool KickAimFrom(uintptr_t player, const float* from, float mps, float* out, char* said, int n)
{
    float feet[3];
    if (!player || !out || !HandCollisionWorldPos(reinterpret_cast<void*>(player), feet)) { return false; }
    const PlayerBodyNow& me = PlayerBodyGet();
    float anchor[3], head[3], cby = 1.0f, sby = 0.0f;
    const V3 facing = me.n ? me.fwd : RigTrackingFrameRead(anchor, &cby, &sby, head, nullptr) ? V3{ -sby, 0.0f, -cby } : V3{};
    Blow k;
    k.facing = facing;
    k.look = LookWay(facing);
    k.feet = ToV(feet);
    if (!(Len(k.look) > 0.5f)) { return false; }
    if (!kick::On(g_state) && GetTickCount64() - g_lookedAt > 600) { LookRound(player, feet); }   // a kick that runs keeps its own look (who lay on the ground before it)
    const V3 v = from ? LookAim(player, k, ToV(from), mps, said, static_cast<size_t>(n)) : k.look;
    out[0] = v.x; out[1] = v.y; out[2] = v.z;
    return true;
}

bool PropKickedJust(const void* obj) { return PropKick && obj && (Coming(obj) || kick::Had(g_hits, obj, kick::kNoBlow, GetTickCount64(), 700)); }

void PropKickTick(uintptr_t player)
{
    RigLegs legs;
    float feet[3];
    if (!PropKick || !player || !RigLegsRead(&legs) || !HandCollisionWorldPos(reinterpret_cast<void*>(player), feet)) { g_foot[0].on = g_foot[1].on = false; g_state = -99; return; }
    const ULONGLONG now = GetTickCount64();
    const double t = Clock();
    WatchTick(now);
    const int was = g_state, state = legs.state;
    g_state = state;
    if (kick::On(was) && (!kick::On(state) || kick::NewBlow(was, state)) && Line()) {
        LOG("[KICK] END after %llu ms: the leg up to %.1f m/s, %.2f m ahead of the player | touched %d things, kicked %d | the zone: %u thing(s) (%u in a hand, %u behind something, %u too heavy)%s%s", now - g_blow, g_top, g_reach,
            g_touched, g_made, g_mag.saw, g_mag.held, g_mag.wall, g_mag.heavy, !KickMagnet ? ", the magnet is OFF" : g_mag.done ? ", took one" : ", took nothing",
            g_noBones ? " | *** the leg's bones could not be read ***" : "");
    }
    if (kick::NewBlow(was, state)) {
        g_blow = now;
        g_top = g_reach = 0.0f;
        g_made = g_touched = 0;
        g_noBones = false;
        g_mag = Magnet{};
        LookRound(player, feet);
        if (Line()) { LOG("[KICK] %s begins (controller group %d) - %d people within %.0f m", StateName(state), legs.group, g_nSeen, throwaim::kMaxM); }
    }
    const bool trackers = HeavyKick && FootTrackers;
    if (!kick::On(state) && !trackers && !g_mag.obj) { g_foot[0].on = g_foot[1].on = false; return; }
    const PlayerBodyNow& me = PlayerBodyGet();
    float anchor[3], head[3], cby = 1.0f, sby = 0.0f;
    const bool frame = RigTrackingFrameRead(anchor, &cby, &sby, head, nullptr);
    const V3 facing = me.n ? me.fwd : frame ? V3{ -sby, 0.0f, -cby } : V3{};
    const V3 look = LookWay(facing);
    for (int f = 0; f < 2; ++f) {   // 0 = right
        Foot& ft = g_foot[f];
        Blow k;
        k.state = kick::On(state) ? state : 0;
        k.foot = f;
        k.facing = facing;
        k.look = look;
        k.feet = ToV(feet);
        XrPosef p{};
        k.tracker = trackers && frame && GetFootTrackerPose(f, p);   // a real foot wins over the drawn one
        bool ok = k.tracker;
        if (k.tracker) {
            const bodycombat::V3 w = bodycombat::TrackingToWorld({ anchor[0], anchor[1], anchor[2] }, cby, sby, { head[0], head[1], head[2] }, { p.position.x, p.position.y, p.position.z });
            const V3 a = { w.x, w.y, w.z };
            k.b = { { a.x, a.y + 0.40f, a.z }, a, Add(a, Add(Mul(facing, 0.13f), { 0.0f, -0.03f, 0.0f })) };
        } else if (kick::On(state)) {
            k.b = { ToV(legs.knee[f]), ToV(legs.ankle[f]), ToV(legs.toe[f]) };
            ok = legs.bones && Len(Sub(k.b.ankle, ToV(feet))) < 3.0f;
            if (!ok) { g_noBones = true; }
        }
        const double dt = t - ft.at;
        if (ok && ft.on && dt <= 0.002) { continue; }   // asked twice in one moment: the last place stays
        if (ok && ft.on && dt < 0.1 && kick::Moved(ft.leg, k.b) < 2.0f) {
            k.a = ft.leg;
            k.dt = static_cast<float>(dt);
            const float sp = kick::Moved(k.a, k.b) / k.dt;
            g_top = std::fmax(g_top, sp);
            const float out = Dot(Sub(k.b.toe, ToV(feet)), facing);
            if (out > g_reach) {
                g_reach = out;
                if (!k.tracker && kick::IsKick(state) && out > 0.5f) { g_spot[state] = kick::SpotOf(out, k.b.ankle.y - feet[1]); }
            }
            if (sp >= kick::kTouchMps) { KickAll(player, k, now); }
        }
        ft.leg = k.b;
        ft.at = t;
        ft.on = ok;
    }
    MagnetTick(player, legs, ToV(feet), facing, now);
}

}  // namespace dlvr

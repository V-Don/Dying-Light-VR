// headwear.cpp - N3 / K4 (headwear.h).
#include "headwear.h"
#include "costp.h"   // PERF-P

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

#include "bodygrab.h"          // AisNear / ObjectAlive / PushBody
#include "fistswap.h"   // FistSwapHandEmpty
#include "boneblend.h"         // RigTrackingFrameRead, RigGripWorldRead
#include "bodymap_logic.h"
#include "blindprobe_logic.h"   // B1: the [BLIND] caller key
#include "cheats.h"            // CheatBlindAi, CheatHiddenCallers
#include "handcoll.h"          // HandCollisionWorldPos
#include "headpose.h"          // GetHeadPose
#include "headwear_logic.h"
#include "heavyprop.h"         // HeavyPropObjXf
#include "lidhand.h"           // LidObjWorld
#include "physbody.h"
#include "physhold.h"          // HoldTaken
#include "physjoint.h"
#include "physrebar.h"         // PhysTouch, PropPlaceAt
#include "playerbody.h"
#include "propguard.h"
#include "propguard_logic.h"
#include "propsound.h"         // BH3: PropNoiseAt
#include "propsound_logic.h"
#include "pushgrab.h"          // PushGrabIsEnemy
#include "skeleton_logic.h"
#include "solids_logic.h"      // BH0: a line against its boxes
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

namespace {

using namespace headwear;

constexpr ULONGLONG kFreeMs = 3000;   // a thing let go of can still fall onto a head this long
constexpr float kFallMps = 4.0f;
constexpr float kAtHandM = 0.12f;

unsigned g_lines = 0;
bool Say() { return g_lines < 300 && ++g_lines; }

double Clock()
{
    static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return 1.0 / static_cast<double>(q.QuadPart); }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) * f;
}
V3 ToV(const float a[3]) { return { a[0], a[1], a[2] }; }

// ---- whose head ----
struct Who { void* ai = nullptr; int id = -1; };   // ai null = the player
struct HeadNow { Head h; Q q; V3 at; };            // q, at = the bone's (the player's: the headset's) frame
// an enemy's head bone, found once: which element, its skin box in metres
struct Bone {
    void* ai = nullptr;
    int id = -1, elem = -1;
    V3 c, half;
    bool boxed = false;                            // its skin box could be read (else a head of common size over the bone)
    int tries = 0;
    ULONGLONG at = 0, usedMs = 0, enemyMs = 0;     // when it was looked for, last asked for, last asked whose friend it is
    bool enemy = false;
    unsigned tick = 0;                             // BH1: where the head was at the last update
    Head now, was;
    bool haveNow = false, haveWas = false;
    V3 vel;                                        // HD1b: how it goes
};
Bone g_bone[48];
unsigned g_tick = 0;          // one a HeadWearTick
float g_tickS = 0.0f;         // since the last one, 0 = not known

bool TurnOf(const bodymap::Mtx34& m, float R[9], float scale[3])   // the bone's axes, unit length
{
    for (int k = 0; k < 3; ++k) {
        const float l = std::sqrt(m.m[k] * m.m[k] + m.m[4 + k] * m.m[4 + k] + m.m[8 + k] * m.m[8 + k]);
        if (!(l > 1e-4f) || !std::isfinite(l)) { return false; }
        scale[k] = l;
        for (int r = 0; r < 3; ++r) { R[3 * r + k] = m.m[4 * r + k] / l; }
    }
    return true;
}
// The bone "head" of the model itself, by name: every zombie, every person, whatever its class. CP1: the whole body was read for it (all bones, all ragdoll
// bodies, the class by some 300 guarded reads), for each new enemy at once.
void FindHead(Bone& b)
{
    COSTP("headwear: a new head");
    b.at = GetTickCount64();
    ++b.tries;
    b.elem = BodyElemId(b.ai, "head");
    if (b.elem < 0) { b.elem = BodyElemId(b.ai, "Head"); }
    bodyattach::SkinBone s;
    float R[9], k[3];
    b.boxed = b.elem >= 0 && BodyElemSkin(b.ai, b.elem, &s) && TurnOf(s.m, R, k);
    if (b.boxed) {
        const bodymap::Box x = bodymap::BoxFrom(s.mn, s.mx);
        b.c = { x.c[0] * k[0], x.c[1] * k[1], x.c[2] * k[2] };
        b.half = { x.half[0] * k[0], x.half[1] * k[1], x.half[2] * k[2] };
        // a face in several pieces: the piece on the bone may be a rag or a hat. No head is that small or that large
        const float most = std::fmax(b.half.x, std::fmax(b.half.y, b.half.z));
        b.boxed = heavy::Finite(b.c) && heavy::Finite(b.half) && most > 0.06f && most < 0.40f && Len(b.c) < 0.40f;
    }
    if (Say()) {
        if (b.elem < 0) { LOG("[HEAD] the enemy %p: it has no bone 'head' - nothing goes over it (try %d)", b.ai, b.tries); }
        else if (!b.boxed) { LOG("[HEAD] the enemy %p: head bone %d, its box cannot be used: a head of common size over the bone", b.ai, b.elem); }
        else { LOG("[HEAD] the enemy %p: head bone %d, its box %.0f x %.0f x %.0f cm, %.0f cm from the bone", b.ai, b.elem, b.half.x * 200.0f, b.half.y * 200.0f, b.half.z * 200.0f, Len(b.c) * 100.0f); }
    }
}
Bone* BoneOf(void* ai, int id)
{
    const ULONGLONG now = GetTickCount64();
    Bone* to = &g_bone[0];
    for (Bone& b : g_bone) {
        if (b.ai == ai && b.id == id) {
            b.usedMs = now;
            if (b.elem < 0 && b.tries < 5 && now - b.at > 1000) { FindHead(b); }   // its model may not have been there yet
            return &b;
        }
        if (b.usedMs < to->usedMs) { to = &b; }
    }
    *to = Bone{};
    to->ai = ai;
    to->id = id;
    to->usedMs = now;
    FindHead(*to);
    return to;
}
bool ReadHead(const Who& w, HeadNow* out)
{
    if (w.ai) {
        Bone* b = BoneOf(w.ai, w.id);
        bodymap::Mtx34 m;
        float R[9], k[3];
        if (b->elem < 0 || !BodyBoneMatrix(w.ai, b->elem, &m) || !TurnOf(m, R, k)) { return false; }
        out->at = { m.m[3], m.m[7], m.m[11] };
        out->q = hold::NormQ(hold::FromR(R));
        if (b->boxed) { out->h = HeadOf(out->at, R, b->c, b->half); }
        else { out->h = Head{}; out->h.up = { 0.0f, 1.0f, 0.0f }; out->h.c = Add(out->at, { 0.0f, 0.09f, 0.0f }); }
        if (!heavy::Finite(out->h.c)) { return false; }
        if (b->tick != g_tick) {
            b->haveWas = b->haveNow && b->tick + 1 == g_tick;
            b->was = b->now;
            b->tick = g_tick;
            const V3 go = b->haveWas && g_tickS > 0.002f ? Mul(Sub(out->h.c, b->was.c), 1.0f / g_tickS) : V3{};
            b->vel = b->haveWas && Len(go) < 20.0f ? hold::Smooth(b->vel, go, g_tickS, 0.05f) : V3{};
        }
        b->now = out->h;
        b->haveNow = true;
        return true;
    }
    float anchor[3], head[3], cby = 1.0f, sby = 0.0f;
    long long qpc = 0;
    XrPosef p{};
    if (!PlayerBodyGet().n || !RigTrackingFrameRead(anchor, &cby, &sby, head, &qpc) || !GetHeadPose(p)) { return false; }
    const float yaw = std::atan2(sby, cby);
    out->q = hold::NormQ(MulQ({ 0.0f, std::sin(0.5f * yaw), 0.0f, std::cos(0.5f * yaw) }, { p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w }));
    const float x = p.position.x - head[0], y = p.position.y - head[1], z = p.position.z - head[2];
    out->at = { anchor[0] + x * cby + z * sby, anchor[1] + y, anchor[2] - x * sby + z * cby };
    out->h.c = Add(out->at, Rot(out->q, { 0.0f, -0.01f, 0.07f }));   // the middle of the head is behind the eyes
    out->h.up = Rot(out->q, { 0.0f, 1.0f, 0.0f });
    out->h.r = 0.10f;
    out->h.top = 0.13f;
    return heavy::Finite(out->h.c);
}

// Where that head was at the last update (after ReadHead); not known = where it is now.
Head HeadWas(const Who& w, const HeadNow& n)
{
    const Bone* b = w.ai ? BoneOf(w.ai, w.id) : nullptr;
    return b && b->haveWas ? b->was : n.h;
}
V3 HeadVel(const Who& w) { const Bone* b = w.ai ? BoneOf(w.ai, w.id) : nullptr; return b && b->tick == g_tick ? b->vel : V3{}; }
// Which way he faces: square to the line from arm to arm. False = no such bones (an animal, a cut one).
bool FaceOf(void* ai, V3* out)
{
    static const char* const kName[2][2] = { { "l_upperarm", "L_Upperarm" }, { "r_upperarm", "R_Upperarm" } };
    V3 at[2];
    for (int s = 0; s < 2; ++s) {
        int e = BodyElemId(ai, kName[s][0]);
        if (e < 0) { e = BodyElemId(ai, kName[s][1]); }
        bodymap::Mtx34 m;
        if (e < 0 || !BodyBoneMatrix(ai, e, &m)) { return false; }
        at[s] = { m.m[3], m.m[7], m.m[11] };
    }
    const V3 right = Sub(at[1], at[0]), f = heavy::Cross({ 0.0f, 1.0f, 0.0f }, right);
    if (!heavy::Finite(f) || Len(f) < 0.05f) { return false; }
    *out = Norm(f);
    return true;
}
// The game's own friend / foe answer, kept half a second. A friendly survivor gets no bucket.
bool IsEnemy(void* ai, int id, uintptr_t player)
{
    Bone* b = BoneOf(ai, id);
    const ULONGLONG now = GetTickCount64();
    if (!b->enemyMs || now - b->enemyMs > 500) {
        b->enemyMs = now;
        b->enemy = PushGrabIsEnemy(ai, reinterpret_cast<void*>(player));
    }
    return b->enemy;
}
struct State { bool dead = false, ragdoll = false; float overFeet = 0.0f; };
bool ReadState(const Who& w, const HeadNow& n, State* out)
{
    float feet[3];
    LiveRagdoll r;
    *out = State{};
    out->dead = BodyGrabAiDead(w.ai) == 1;
    if (!HandCollisionWorldPos(w.ai, feet)) { return false; }
    out->overFeet = n.h.c.y - feet[1];
    out->ragdoll = BodyLiveRagdoll(w.ai, &r) && r.hasRagdoll;
    return true;
}
bool LiesDown(const Who& w, const HeadNow& n)   // may nothing be put on it now? dead, or felled and still limp. A sleeper that lies there has no ragdoll
{
    State s;
    return ReadState(w, n, &s) && (s.dead || (s.ragdoll && s.overFeet < 1.0f && n.h.up.y < 0.6f));
}

// the engine's own setters, on the thing's body
using SetVecFn = void(__fastcall*)(void*, const float*);
bool CallSetVec(SetVecFn fn, void* body, V3 v)
{
    __try { const float a[4] = { v.x, v.y, v.z, 0.0f }; fn(body, a); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SetBody(void* obj, int body, bool spin, V3 v)
{
    static const SetVecFn s_lin = reinterpret_cast<SetVecFn>(GetProcAddress(GetModuleHandleA("engine_x64_rwdi.dll"), "?SetLinearVel@IPhBody@@QEAAXAEBVvec3@@@Z"));
    static const SetVecFn s_ang = reinterpret_cast<SetVecFn>(GetProcAddress(GetModuleHandleA("engine_x64_rwdi.dll"), "?SetAngularVel@IPhBody@@QEAAXAEBVvec3@@@Z"));
    const SetVecFn fn = spin ? s_ang : s_lin;
    void* const b = fn && heavy::Finite(v) ? BodyGrabBodyPtr(obj, body) : nullptr;
    return b && CallSetVec(fn, b, v);
}

// ---- what hands have or just let go of ----
constexpr int kNear = 24;
struct Thing {
    void* obj = nullptr;
    int id = -1, body = 0, no = 0, over = -1;     // over = the opening the head is let into
    float kg = 0.0f;
    Opening o[4];
    char mesh[64] = {};
    ULONGLONG heldMs = 0, touchMs = 0, lookMs = 0;
    bool lets = false;
    Who who;                                      // whose body it passes through now
    void* near_[kNear] = {};
    int nNear = 0;
    // BH1
    bool bucket = false;                          // IsBucket: the magnet and all below. Else the gentle way, enemies too
    Opening was[4];                              // the openings at the last update, world
    unsigned wasTick = 0;
    V3 vel;
    ULONGLONG letGoMs = 0;                        // 0 = in a hand, or never held
    bool landed = false, righting = false;
    Flight flight;
    void* notFor = nullptr;                       // the hand just pulled it off this one: not back on before it was away
    // what is to be said if it does not seat: the nearest it came, and to whom
    int homed = 0;                                // HD1b: the updates it was turned after a head in this flight
    float homeOff = 0.0f, homeMps = 0.0f;
    Seating miss;
    void* missAi = nullptr;
    ULONGLONG missMs = 0;
    float missMps = 0.0f;
    bool missHeld = false;
};
Thing g_thing[12];

// ---- what is worn ----
struct Worn {
    void* obj = nullptr;
    int id = -1, body = 0, joint = 0, over = 0;
    float kg = 0.0f;
    char mesh[64] = {};
    bool ring = false, blind = false, bucket = false;
    Who who;
    V3 local;                  // the opening's middle, in the body's frame
    V3 place;                  // ... where it rests, in the head's frame
    Q turn;                    // the body's turn in the head's frame
    V3 fromAt;
    Q fromTurn;                // how it was when it was put on, head frame
    double began = 0.0, at = 0.0;
    V3 wasAt, vel, spin;
    Q wasTurn;
    float rel[12];             // the object's matrix in its body's frame
    bool placed = false;       // put there at the last update (else the joint alone pulls it along)
    Placing put;
    V3 putPoint;               // ... the opening's middle then
    unsigned steps = 0;        // ... and how many physics steps there had been
    double jointS = 0.0;       // how long the joint alone had it
    float worstPut = 0.0f;
    V3 putAt;                  // ... the object's own point then
    ULONGLONG offMs = 0, touchMs = 0, seenMs = 0;
    float worst = 0.0f;
    bool pinned = false;       // BH0: an arrow through it
    double struckAt = -1.0;    // ... the last blow, about what it rocks and how far
    V3 rock;
    unsigned blows = 0;
    Standing stand;            // BH1: is the wearer down
    bool clanged = false;      // BH3: the noise of it going on is made, or given up
    int alarm = -1;            // ... log only: the wearer's alarm level
};
Worn g_worn[8];
volatile LONG g_atHand[2] = { 0, 0 }, g_atOwn[2] = { 0, 0 };
volatile LONG g_darkMil = 0;   // thousandths
float g_dark = 0.0f;

const char* Name(const Who& w) { return w.ai ? "the enemy's" : "the PLAYER's"; }
bool Alive(const Who& w) { return !w.ai || BodyGrabObjectAlive(w.ai, w.id); }

void Off(Worn& w, const char* why)
{
    if (!w.obj) { return; }
    if (w.joint) { JointDriveSet(w.joint, hold::Drive{}); JointEnd(w.joint); }
    if (w.blind) { CheatBlindAi(w.who.ai, false); }
    if (Say()) { LOG("[HEAD] %s is off %s head after %.1f s: %s | put there at each update: never more than %.0f mm off | by the joint alone (%.1f s, %d times): never more than %.0f", w.mesh, Name(w.who), Clock() - w.began, why, w.worstPut * 1000.0f, w.jointS, w.put.falls, w.worst * 1000.0f); }
    w = Worn{};
}
bool HasOne(const Who& who)
{
    for (const Worn& w : g_worn) { if (w.obj && w.who.ai == who.ai) { return true; } }
    return false;
}

// from = where the opening was caught (BH1: a fast one is past the head by now), null = where it is
bool PutOn(Thing& t, const HeadNow& n, const Opening& o, const Way& way, const V3* from = nullptr)
{
    float pos[3], q4[4], W[12], I[12], R[9];
    Worn* w = nullptr;
    for (Worn& x : g_worn) { if (!x.obj) { w = &x; break; } }
    if (!w || !JointBodyPose(t.obj, t.body, pos, q4) || !HeavyPropObjXf(t.obj, W, I)) { return false; }
    const Q bq = { q4[0], q4[1], q4[2], q4[3] }, iq = Conj(n.q);
    const int joint = JointCreateDrive(t.obj, t.body);
    if (!joint) { t.heldMs = 0; t.landed = true; return false; }   // said by physjoint; this one is not tried again
    const Q iq0 = Conj(bq);
    *w = Worn{};
    w->obj = t.obj; w->id = t.id; w->body = t.body; w->joint = joint; w->over = t.over; w->kg = t.kg; w->ring = o.ring; w->bucket = t.bucket; w->who = t.who;
    std::snprintf(w->mesh, sizeof(w->mesh), "%s", t.mesh);
    w->local = Rot(Conj(bq), Sub(o.c, ToV(pos)));
    const Q straight = Straighten(way, n.h, o.flat ? kFlatTiltRad : kTiltRad);
    const V3 mouth = Rot(straight, way.mouth);
    Q lid;
    V3 face;
    const Kind* const kind = KindOf(t.mesh);
    const bool lidGoes = kind && kind->lid && t.who.ai && FaceOf(t.who.ai, &face);
    if (lidGoes) { lid = LidBehind(Rot(straight, V3{ -W[2], -W[6], -W[10] }), face, mouth); }
    w->place = Rot(iq, Sub(RestAt(o, n.h, mouth), n.at));
    w->fromAt = Rot(iq, Sub(from ? *from : o.c, n.at));
    w->fromTurn = MulQ(iq, bq);
    w->turn = MulQ(iq, MulQ(lid, MulQ(straight, bq)));
    hold::ToR(iq0, R);
    InFrame(R, pos, W, w->rel);
    w->began = Clock();
    w->seenMs = GetTickCount64();
    w->blind = w->who.ai && !o.ring && CheatBlindAi(w->who.ai, true);
    // HD1c: it is part of the head from here on. With the speed and the spin it came with, the solver took it 1 m away and turned it over (test 22)
    w->vel = HeadVel(w->who);
    SetBody(w->obj, w->body, false, w->vel);
    SetBody(w->obj, w->body, true, {});
    if (Say()) {
        LOG("[HEAD] %s (%.1f kg) is ON %s head: %s, %.0f mm past the rim, %.0f mm beside the middle, %.0f degrees off straight%s", w->mesh, w->kg, Name(w->who), o.ring ? "round the neck" : "over it",
            way.in * 1000.0f, way.side * 1000.0f, std::acos(std::fmax(-1.0f, std::fmin(1.0f, way.cos))) * 57.3f, !w->who.ai || o.ring ? "" : w->blind ? " | it does not see the player now" : " | *** it still sees the player ***");
        if (o.flat) { LOG("[HEAD] %s is wider than a head: its bottom goes onto the crown, the rim %.0f mm under the middle of the head%s", w->mesh, -Dot(Sub(RestAt(o, n.h, mouth), n.h.c), n.h.up) * 1000.0f, !kind || !kind->lid ? "" : lidGoes ? ", the lid behind him" : ", *** the lid where it is: his arms are not known ***"); }
    }
    return true;
}

// Rule 9: why it did not seat. Said once it is clear that it does not: it landed, or is away again.
void SayMiss(Thing& t, const char* end)
{
    if (t.missAi && Say()) {
        LOG("[HEAD] %s did NOT SEAT on %p: %s | %s, %.0f mm past the rim, %.0f mm beside the middle, %.0f degrees off straight, %.1f m/s | %s", t.mesh, t.missAi, NoName(t.miss.no), t.missHeld ? "in the hand" : "let go",
            t.miss.way.in * 1000.0f, t.miss.way.side * 1000.0f, std::acos(std::fmax(-1.0f, std::fmin(1.0f, t.miss.way.cos))) * 57.3f, t.missMps, end);
    }
    t.missAi = nullptr;
}
// One enemy near the bucket: does it seat now? And is it let through that body? Buckets only: a tyre keeps the old way.
struct Enemy { Who w; HeadNow n; Seating s; Opening o; int over = -1; bool passes = false; };
void LookAt(uintptr_t player, Thing& t, const Opening now_[4], bool held, float dt, void* ai, int id, Enemy* e, ULONGLONG now)
{
    *e = Enemy{};
    e->w.ai = ai;
    e->w.id = id;
    const auto note = [&](const Seating& s) {
        if (s.nearM > kReportM || t.notFor == ai || (t.missAi && now - t.missMs < 1500 && s.nearM >= t.miss.nearM)) { return; }
        t.miss = s;
        t.missAi = ai;
        t.missMs = now;
        t.missMps = Len(t.vel);
        t.missHeld = held;
    };
    const bool friendly = !IsEnemy(ai, id, player), read = ReadHead(e->w, &e->n);
    if (!read) {
        float feet[3];
        Seating s;
        if (!HandCollisionWorldPos(ai, feet)) { return; }
        s.no = No::Unread;
        s.nearM = Len(Sub({ feet[0], feet[1] + 1.65f, feet[2] }, now_[0].c));
        note(s);
        return;
    }
    const Head was = HeadWas(e->w, e->n);
    for (int i = 0; i < t.no; ++i) {
        if (now_[i].ring) { continue; }
        const bool path = dt > 0.0f && t.wasTick + 1 == g_tick;
        Seating s = SeatOn(path ? t.was[i] : now_[i], path ? was : e->n.h, now_[i], e->n.h, path ? dt : 0.0f, held);
        const bool passes = !friendly && !HasOne(e->w) && Passes(now_[i], e->n.h, t.vel, t.lets && t.who.ai == ai);
        if (s.no == No::None) {
            s.no = friendly ? No::Friendly : HasOne(e->w) ? No::Wears : LiesDown(e->w, e->n) ? No::Down : No::None;
            if (s.no != No::None) { s.nearM = 0.0f; }
        }
        if (s.no == No::None && t.notFor == ai) { s.no = No::Beside; s.nearM = 99.0f; }   // the hand is taking it off
        if (s.no == No::None || e->over < 0 || (e->s.no != No::None && s.nearM < e->s.nearM)) { e->s = s; e->over = i; e->o = now_[i]; }
        e->passes = e->passes || passes;
        if (s.no != No::None) { note(s); } else { break; }
    }
}
// True = it is on a head now.
bool StepBucket(uintptr_t player, Thing& t, const float W[12], bool held, ULONGLONG now)
{
    Opening o[4];
    int first = -1;
    for (int i = 0; i < t.no; ++i) { o[i] = InWorld(t.o[i], W); if (!o[i].ring && first < 0) { first = i; } }
    if (first < 0) { return false; }
    float c[3], v[3];
    t.vel = BodyGrabBodyVel(t.obj, t.body, c, v) ? ToV(v) : V3{};
    if (held) {
        t.letGoMs = 0;
        t.landed = false;
        t.flight = Flight{};
        t.homed = 0;
        t.homeOff = t.homeMps = 0.0f;
    } else if (!t.letGoMs) {
        t.letGoMs = now;
        t.notFor = nullptr;
        t.righting = -o[first].axis.y > kMouthCos;
    }
    if (!held && !t.landed && Landed(t.flight, t.vel, now - t.letGoMs, now)) { t.landed = true; }
    const float dt = t.wasTick + 1 == g_tick ? g_tickS : 0.0f, mps = Len(t.vel);
    Enemy best;
    bool seats = false, passes = false;
    Homing home;
    if (!t.landed) {
        if (now - t.lookMs >= (mps > 5.0f ? 15u : 50u)) {   // the faster, the further ahead
            t.lookMs = now;
            const V3 at = Add(o[first].c, Mul(t.vel, 0.05f));
            const float q[3] = { at.x, at.y - 0.8f, at.z };
            t.nNear = BodyGrabAisNear(q, 2.0f + 0.12f * mps, t.near_, kNear);
        }
        for (int i = 0; i < t.nNear; ++i) {
            void* const ai = t.near_[i];
            int id = -1;
            if (!ai || reinterpret_cast<uintptr_t>(ai) == player || !BodyGrabObjectId(ai, &id) || !BodyGrabObjectAlive(ai, id) || BodyGrabAiDead(ai) != 0) { continue; }
            Enemy e;
            LookAt(player, t, o, held, dt, ai, id, &e, now);
            if (!held && t.letGoMs && e.over >= 0 && t.notFor != ai && IsEnemy(ai, id, player) && !HasOne(e.w)) {
                const Homing x = Home(e.o, t.vel, e.n.h, HeadVel(e.w), dt);
                if (x.on && (!home.on || x.offM < home.offM) && !LiesDown(e.w, e.n)) { home = x; }
            }
            if (t.notFor == ai && e.over >= 0 && Len(Sub(e.o.c, e.n.h.c)) > 0.60f) { t.notFor = nullptr; }
            const bool yes = e.over >= 0 && e.s.no == No::None;
            if (!yes && !e.passes) { continue; }
            const float far_ = Len(Sub(e.o.c, e.n.h.c));
            if ((yes && !seats) || (yes == seats && (!passes || far_ < Len(Sub(best.o.c, best.n.h.c))))) { best = e; seats = yes; passes = true; }
        }
    }
    for (int i = 0; i < t.no; ++i) { t.was[i] = o[i]; }
    t.wasTick = g_tick;
    // let through that body, or solid to it again once it is clear of it (a solid thing inside a capsule is shot out)
    if (t.lets && t.who.ai && (!passes || best.w.ai != t.who.ai)) {
        HeadNow n;
        const bool there = Alive(t.who) && ReadHead(t.who, &n);
        const float dx = there ? W[3] - n.h.c.x : 9.0f, dz = there ? W[11] - n.h.c.z : 9.0f, dy = there ? std::fabs(W[7] - n.h.c.y) : 9.0f;
        if (passes || dx * dx + dz * dz > 0.36f || dy > 2.2f) {
            if (Alive(t.who)) { PhysTouch(t.obj, t.who.ai, true); }
            t.lets = false;
            t.who = Who{};
        }
    }
    if (passes) {
        if (!t.lets || t.who.ai != best.w.ai) {
            t.touchMs = 0;
            if (Say()) { LOG("[HEAD] %s faces the enemy's head, %.0f mm to the rim, %.0f mm beside the middle, %.1f m/s, %s: it goes through", t.mesh, -best.s.way.in * 1000.0f, best.s.way.side * 1000.0f, mps, held ? "in the hand" : "let go"); }
        }
        t.lets = true;
        t.who = best.w;
        t.over = best.over;
        if (now - t.touchMs >= 200) { t.touchMs = now; PhysTouch(t.obj, t.who.ai, false); }   // said again: a physics that was made anew does not know it
    }
    if (seats && PutOn(t, best.n, best.o, best.s.way, &best.s.c)) {
        if (Say()) { LOG("[HEAD] SEATED: %s on %p, %s, %.1f m/s, let go %.2f s ago, caught %.0f %% along this update's way of %.0f mm | it went after the head for %d updates, by %.1f m/s in all, %.0f mm beside at first", t.mesh, best.w.ai, held ? "by the hand" : "in flight", mps, t.letGoMs ? (now - t.letGoMs) / 1000.0f : 0.0f,
            best.s.at * 100.0f, best.s.mps * dt * 1000.0f, t.homed, t.homeMps, t.homeOff * 1000.0f); }
        t.missAi = nullptr;
        return true;
    }
    if (home.on && !held && !t.landed) {
        const float by = Len(Sub(home.v, t.vel));
        if (by > 0.0f && SetBody(t.obj, t.body, false, home.v)) { if (!t.homed++) { t.homeOff = home.offM; } t.homeMps += by; }
    }
    if (t.righting && !held && !t.landed && t.letGoMs) { SetBody(t.obj, t.body, true, RightingSpin(o[first].axis)); }
    if (t.missAi && (t.landed || now - t.missMs > 700)) { SayMiss(t, t.landed ? "it landed" : held ? "still in the hand" : "it went on"); }
    return false;
}

void StepThing(uintptr_t player, Thing& t, ULONGLONG now)
{
    if (!BodyGrabObjectAlive(t.obj, t.id)) { SayMiss(t, "it is gone"); t = Thing{}; return; }
    const bool held = HoldTaken(t.obj);
    if (held) { t.heldMs = now; }
    float W[12], I[12];
    if (!HeavyPropObjXf(t.obj, W, I)) { t = Thing{}; return; }
    if (PropOverHead && t.bucket && StepBucket(player, t, W, held, now)) { return; }
    // the old way: the player's own head, and the tyres. A bucket in the air stays in the list until it lands
    const bool flies = PropOverHead && t.letGoMs && !t.landed && now - t.letGoMs < 20000;
    const bool late = !PropOverHead || now - t.heldMs > kFreeMs;
    if (PropOverHead && t.bucket && t.lets && t.who.ai) { return; }  // an enemy's bucket: all of it is above
    if (late && !t.lets) { if (!flies) { t = Thing{}; } return; }
    Who best;
    HeadNow bestN;
    Way bestWay;
    int over = -1;
    const auto look = [&](const Who& who) {
        HeadNow n;
        if (!ReadHead(who, &n) || HasOne(who)) { return; }
        const bool was = t.lets && t.who.ai == who.ai;
        for (int i = 0; i < t.no; ++i) {
            const Opening o = InWorld(t.o[i], W);
            const Way w = Look(o, n.h);
            if (!Lets(o, n.h, w, was && t.over == i) || (over >= 0 && std::fabs(w.in) + w.side >= std::fabs(bestWay.in) + bestWay.side)) { continue; }
            best = who;
            bestN = n;
            bestWay = w;
            over = i;
        }
    };
    if (!late) {
        look(Who{});
        if (!t.bucket && now - t.lookMs >= 50) {
            t.lookMs = now;
            const Opening o = InWorld(t.o[0], W);
            const float c[3] = { o.c.x, o.c.y - 0.8f, o.c.z };
            t.nNear = BodyGrabAisNear(c, 2.0f, t.near_, 8);
        }
        for (int i = 0; !t.bucket && i < t.nNear; ++i) {   // a bucket's enemies: StepBucket
            Who w;
            w.ai = t.near_[i];
            if (reinterpret_cast<uintptr_t>(w.ai) == player || !BodyGrabObjectId(w.ai, &w.id) || !BodyGrabObjectAlive(w.ai, w.id) || !PushGrabIsEnemy(w.ai, reinterpret_cast<void*>(player))) { continue; }
            look(w);
        }
    }
    // let through, or solid to that body again once it is clear of it (a solid thing inside a capsule is shot out)
    if (t.lets && (over < 0 || best.ai != t.who.ai)) {
        HeadNow n;
        bool clear = true;
        if (Alive(t.who) && ReadHead(t.who, &n)) {
            const float dx = W[3] - n.h.c.x, dz = W[11] - n.h.c.z;
            clear = dx * dx + dz * dz > 0.36f;
        }
        if (clear || over >= 0) {
            if (t.who.ai && Alive(t.who)) { PhysTouch(t.obj, t.who.ai, true); }   // the player's own lists are physhold's
            t.lets = false;
            t.who = Who{};
        }
    }
    if (over < 0) { t.over = -1; }
    else {
        if (!t.lets) {
            t.touchMs = 0;
            if (Say()) { LOG("[HEAD] %s faces %s head, %.0f mm to the rim, %.0f mm beside the middle: it goes through", t.mesh, Name(best), -bestWay.in * 1000.0f, bestWay.side * 1000.0f); }
        }
        t.lets = true;
        t.who = best;
        t.over = over;
    }
    if (t.lets && t.who.ai && now - t.touchMs >= 200) {   // said again: a physics that was made anew does not know it
        t.touchMs = now;
        PhysTouch(t.obj, t.who.ai, false);
    }
    if (held || over < 0) { return; }
    const Opening o = InWorld(t.o[over], W);
    float c[3], v[3];
    if (!On(o, bestN.h, bestWay) || !BodyGrabBodyVel(t.obj, t.body, c, v) || Len(ToV(v)) > kFallMps + (best.ai ? 0.0f : Len(PlayerBodyGet().vel))) { return; }
    PutOn(t, bestN, o, bestWay);
}

// BH3. A blinded enemy: the game's sight stops refreshing where it last saw the player, and its choice of an attack is refused a hidden one (both ask slot 289);
// its hearing never asks. So it goes where it hears something (propsound.cpp), and an attack that has begun plays out, with none after it.
// The noise of the bucket going on (how far it is heard: KindOf), at the head itself: it wakes a sleeper. One that has just seen the player does not take it (propsound.cpp's 5 s).
constexpr double kClangS = 2.0;    // other noises may have the turn (one in 400 ms): tried again so long
uintptr_t g_player = 0;
// Log only. AI +C98 -> +7C: EAlarmLevels, 0 none, 1 low, 2 medium, 3 high (gamedll +273E50 sets it, a noise taken asks for 2). -1 = not readable
int AlarmOf(const void* ai)
{
    __try {
        const auto m = *reinterpret_cast<const uintptr_t*>(reinterpret_cast<uintptr_t>(ai) + 0xC98);
        const int is = m ? *reinterpret_cast<const int*>(m + 0x7C) : -1;
        return is >= 0 && is <= 3 ? is : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
void StepMind(Worn& w, const HeadNow& n)
{
    if (!w.blind || !w.who.ai) { return; }
    const int is = AlarmOf(w.who.ai);
    if (is != w.alarm) {
        if (Say()) { LOG("[HEAD] the wearer %p of %s: alarm level %d -> %d (0 none, 1 low, 2 medium, 3 high) after %.1f s", w.who.ai, w.mesh, w.alarm, is, Clock() - w.began); }
        w.alarm = is;
    }
    if (w.clanged || !g_player) { return; }
    const float at[3] = { n.h.c.x, n.h.c.y, n.h.c.z };
    const char* why = "";
    const Kind* const kind = KindOf(w.mesh);
    const float clangM = kind ? kind->clangM : 4.0f;
    const bool made = PropNoiseAt(reinterpret_cast<void*>(g_player), at, clangM, propsound::kSmall, &why);
    if (!made && Clock() - w.began < kClangS) { return; }
    w.clanged = true;
    if (Say()) { LOG("[NOISE] '%s' going on a head, type %d, radius %.0f m: %s%s", w.mesh, propsound::kSmall, clangM, made ? "" : "*** NOT made: ", why); }
}

void StepWorn(Worn& w, ULONGLONG now)
{
    if (!PropOverHead) { Off(w, "prop_over_head is off"); return; }
    if (!BodyGrabObjectAlive(w.obj, w.id)) { w.joint = 0; Off(w, "the prop is gone"); return; }
    if (!Alive(w.who)) { w.blind = w.blind && (CheatBlindAi(w.who.ai, false), false); Off(w, "its wearer is gone"); return; }
    if (!JointAlive(w.joint)) { w.joint = 0; Off(w, "its joint is gone: the world was changed or loaded anew, or its physics stopped"); return; }
    HeadNow n;
    float pos[3], q4[4];
    if (!ReadHead(w.who, &n) || !JointBodyPose(w.obj, w.body, pos, q4)) {
        if (now - w.seenMs > 2000) { Off(w, "the head cannot be read"); }
        w.at = 0.0;
        w.placed = false;      // where it was put says nothing after a gap
        w.put.offMs = 0;
        return;
    }
    w.seenMs = now;
    StepMind(w, n);
    // BH1, rule 5: an enemy's comes off when it is down, by the hand, or at its death. Never from an attack or a stagger. An arrow keeps it on through all
    State st;
    if (w.bucket && w.who.ai && !w.pinned && ReadState(w.who, n, &st) && WearerDown(w.stand, st.ragdoll, st.dead, st.overFeet, n.h.up.y, now)) {
        void* const obj = w.obj;
        const int body = w.body;
        const V3 v = Add(Mul(w.vel, 0.7f), Add(Mul(n.h.up, 1.2f), { 0.0f, 0.8f, 0.0f }));   // it hops off, over the crown
        Off(w, st.dead ? "the wearer is dead" : "the wearer is down");
        SetBody(obj, body, false, v);
        for (Thing& x : g_thing) { if (x.obj == obj) { x.landed = true; } }   // it only falls now: onto nobody else, and solid to this one once it is clear of it
        return;
    }
    const Q bq = { q4[0], q4[1], q4[2], q4[3] };
    const double t = Clock();
    const float u = Ease(static_cast<float>(t - w.began)), dt = static_cast<float>(t - w.at);
    V3 at = Add(n.at, Rot(n.q, Add(Mul(w.fromAt, 1.0f - u), Mul(w.place, u))));
    Q turn = MulQ(n.q, Between(w.fromTurn, w.turn, u));
    if (w.struckAt >= 0.0) {   // BH0: it rocks about the middle of the head
        const float since = static_cast<float>(t - w.struckAt);
        const Q r = hold::Exp(Mul(w.rock, RockAt(since)));
        at = Add(n.h.c, Rot(r, Sub(at, n.h.c)));
        turn = MulQ(r, turn);
        if (since > 1.0f) { w.struckAt = -1.0; }
    }
    const V3 point = Add(ToV(pos), Rot(bq, w.local));
    // did it stay where it was put? The OBJECT is asked: between two physics steps the body has not taken the place over yet
    float Wo[12], Io[12];
    const bool drawn = HeavyPropObjXf(w.obj, Wo, Io);
    // HD1c: an enemy's goes on with the head's own speed from where it was put, so that is where it should be now
    const bool rides = w.who.ai && w.bucket;
    const V3 want = rides && dt > 0.0f && dt < 0.1f ? Add(w.putAt, Mul(w.vel, dt)) : w.putAt;
    const float gap = !w.placed ? Len(Sub(point, at)) : drawn ? Len(Sub({ Wo[3], Wo[7], Wo[11] }, want)) : 0.0f;
    const float step = w.at > 0.0 ? Len(Sub(at, w.wasAt)) : 0.0f;
    if (w.at > 0.0 && dt > 0.001f && dt < 0.2f && step < 2.0f) {
        w.vel = hold::Smooth(w.vel, Mul(Sub(at, w.wasAt), 1.0f / dt), dt);
        w.spin = hold::Smooth(w.spin, Mul(hold::Log(MulQ(turn, Conj(w.wasTurn))), 1.0f / dt), dt);
    } else if (!(dt <= 0.001f)) { w.vel = {}; w.spin = {}; }
    w.at = t;
    w.wasAt = at;
    w.wasTurn = turn;
    // It is PUT there at every update: a body the solver pulls along is drawn where the last 50 Hz step left it - at a run 10 cm before or behind the eyes.
    float R[9], W[12];
    hold::ToR(turn, R);
    const V3 body = Sub(at, Rot(turn, w.local));
    OutOfFrame(R, body, w.rel, W);
    const bool was = w.placed;
    const float lag = Len(Sub(point, w.putPoint)), mps = Len(w.vel);
    const unsigned steps = JointDriveSteps(w.joint);
    const int change = was || w.put.joint ? Judge(w.put, gap, mps, now) : 0;
    if (change && Say()) {
        if (change == 1) {
            LOG("[HEAD] *** %s does not stay where it is put: drawn %.0f mm off, its body %.0f mm, %u physics steps since the last update %.0f ms ago, the head goes %.1f m/s: the joint alone carries it (time %d) ***", w.mesh,
                gap * 1000.0f, lag * 1000.0f, steps - w.steps, dt * 1000.0f, mps, w.put.falls);
        } else { LOG("[HEAD] %s is put there at each update again", w.mesh); }
    }
    const bool placed = !w.put.joint && PropPlaceAt(w.obj, W);
    if (rides && (placed || change == 1)) { SetBody(w.obj, w.body, false, w.vel); SetBody(w.obj, w.body, true, w.spin); }   // HD1c: a place alone leaves it the speed it had
    w.steps = steps;
    w.putPoint = at;
    hold::Drive d;
    d.on = true;
    d.local = w.local;
    d.at = at;
    d.turn = turn;
    if (!placed || rides) { d.vel = hold::Asked(w.vel, hold::kStillMps); d.spin = hold::Asked(w.spin, hold::kStillRadS); }   // else it waits there for the next one
    d.lead = rides;   // the solver steps on till the next update: so does the place
    d.hz = kHz;
    d.turnHz = kTurnHz;
    d.forceN = HoldN(w.kg);
    d.torqueNm = HoldNm(w.kg);
    if (!JointDriveSet(w.joint, d)) { w.joint = 0; Off(w, "the joint is gone"); return; }
    (was ? w.worstPut : w.worst) = std::fmax(was ? w.worstPut : w.worst, gap);
    if (!placed && dt > 0.0f && dt < 0.2f) { w.jointS += dt; }
    if (was) { w.offMs = 0; }
    const bool stays = w.pinned || w.struckAt >= 0.0 || (w.who.ai && w.bucket);   // BH0, BH1: no blow and no stagger takes an enemy's bucket off
    if (stays) { w.offMs = 0; }
    const bool lost = !was && !stays && Lost(w.offMs, gap, now);
    w.placed = placed;
    w.putAt = { W[3], W[7], W[11] };
    if (lost) { Off(w, "knocked off"); return; }
    if (gap > 0.004f || Len(w.vel) > hold::kStillMps || Len(w.spin) > hold::kStillRadS) {   // a body at rest is not stepped
        const float p[3] = { point.x, point.y, point.z }, f[3] = { 0.0f, 0.01f * w.kg, 0.0f };
        BodyGrabPushBody(w.obj, w.body, p, f);
    }
    PropGuardWrote(w.obj, propguard::kGrip);
    if (w.who.ai && now - w.touchMs >= 200) { w.touchMs = now; PhysTouch(w.obj, w.who.ai, false); }
}

}  // namespace

bool HeadWorn(const void* obj)
{
    if (!obj) { return false; }
    for (const Worn& w : g_worn) { if (w.obj == obj) { return true; } }
    return false;
}

// ==== BH0: for weapons, shots and arrows ====
namespace {
Worn* BucketOn(const void* ai)
{
    if (!ai) { return nullptr; }
    for (Worn& w : g_worn) { if (w.obj && w.bucket && w.who.ai == ai && BodyGrabObjectAlive(w.obj, w.id)) { return &w; } }
    return nullptr;
}
void Tell(const Worn& w, HeadBucket* out)
{
    *out = HeadBucket{};
    out->ai = w.who.ai; out->obj = w.obj; out->id = w.id; out->kg = w.kg; out->pinned = w.pinned;
    const Kind* const kind = KindOf(w.mesh);
    out->wicker = kind && kind->wicker;
    std::snprintf(out->mesh, sizeof(out->mesh), "%s", w.mesh);
}
}  // namespace
bool HeadBucketOn(void* ai, HeadBucket* out)
{
    const Worn* w = BucketOn(ai);
    if (w && out) { Tell(*w, out); }
    return w != nullptr;
}
bool HeadBucketLine(void* ai, const float a[3], const float b[3], float radius, HeadBucketHit* out)
{
    if (!a || !b || !heavy::Finite(ToV(a)) || !heavy::Finite(ToV(b))) { return false; }
    const V3 from = ToV(a), to = ToV(b), d = Sub(to, from);
    const float l = Len(d), r = std::fmax(0.0f, std::fmin(0.10f, radius));
    if (!(l > 1e-4f)) { return false; }
    float best = 2.0f;
    for (const Worn& w : g_worn) {
        if (!w.obj || !w.bucket || !w.who.ai || (ai && w.who.ai != ai) || !BodyGrabObjectAlive(w.obj, w.id)) { continue; }
        pbody::Solid s[pbody::kSolidsMax];
        const int n = SolidsOf(w.obj, pbody::Pose{}, s, pbody::kSolidsMax);
        for (int i = 0; i < n; ++i) { s[i].half = Add(s[i].half, { r, r, r }); }
        V3 at, nrm;
        float through = 0.0f;
        if (!solids::Line(s, n, from, to, &at, &nrm, &through)) { continue; }
        const float t = Dot(Sub(at, from), d) / (l * l);
        if (t >= best) { continue; }
        best = t;
        if (!out) { return true; }
        Tell(w, &out->b);
        out->at[0] = at.x; out->at[1] = at.y; out->at[2] = at.z;
        out->n[0] = nrm.x; out->n[1] = nrm.y; out->n[2] = nrm.z;
        out->t = t;
        out->throughM = through;
    }
    return best < 1.5f;
}
bool HeadBucketPin(void* ai)
{
    Worn* w = BucketOn(ai);
    if (!w) { return false; }
    if (!w->pinned && Say()) { LOG("[HEAD] %s is PINNED to the head of %p", w->mesh, ai); }
    w->pinned = true;
    return true;
}
bool HeadBucketStruck(void* ai, const float at[3], const float dir[3], float impulseNs)
{
    Worn* w = BucketOn(ai);
    if (!w) { return false; }
    const V3 go = dir && heavy::Finite(ToV(dir)) ? ToV(dir) : V3{}, axis = heavy::Cross({ 0.0f, 1.0f, 0.0f }, go);
    const float rad = Len(axis) > 1e-3f ? RockRad(impulseNs, w->kg) : 0.0f;
    if (rad > 0.0f) { w->rock = Mul(Norm(axis), rad); }
    else { w->rock = V3{}; }
    w->struckAt = Clock();
    ++w->blows;
    if (Say()) {
        LOG("[HEAD] %s on %p was STRUCK, blow %u: %.1f N s at (%.2f %.2f %.2f), it rocks %.0f degrees and stays on", w->mesh, ai, w->blows, impulseNs, at ? at[0] : 0.0f, at ? at[1] : 0.0f,
            at ? at[2] : 0.0f, rad * 57.3f);
    }
    return true;
}
bool HeadWearSeating(const void* obj, const void* ai)
{
    for (const Worn& w : g_worn) { if (obj && w.obj == obj) { return true; } }   // worn: it strikes nobody, not its wearer and not the next one
    for (const Thing& t : g_thing) { if (obj && t.obj == obj) { return t.bucket && t.lets && t.who.ai && t.who.ai == ai; } }
    return false;
}
namespace {
bool MouthOf(const void* obj, Opening* out)
{
    for (const Thing& t : g_thing) {
        if (!obj || t.obj != obj || !t.bucket || !PropOverHead) { continue; }
        float W[12], I[12];
        if (!BodyGrabObjectAlive(t.obj, t.id) || !HeavyPropObjXf(t.obj, W, I)) { return false; }
        for (int i = 0; i < t.no; ++i) {
            if (t.o[i].ring) { continue; }
            *out = InWorld(t.o[i], W);
            return -out->axis.y > kMouthCos;
        }
    }
    return false;
}
}  // namespace
bool HeadWearMouthDown(const void* obj) { Opening o; return MouthOf(obj, &o); }
bool HeadWearAim(uintptr_t player, const void* obj, const float from[3], float v[3], void* const* ais, const float (*walk)[3], int n, float land[3], int* which, float* timeS)
{
    Opening o;
    if (!MouthOf(obj, &o)) { return false; }
    Target e[16];
    int of[16], m = 0;
    for (int i = 0; i < n && m < 16; ++i) {
        Who w;
        HeadNow h;
        w.ai = ais[i];
        if (!w.ai || reinterpret_cast<uintptr_t>(w.ai) == player || !BodyGrabObjectId(w.ai, &w.id) || !Alive(w) || !IsEnemy(w.ai, w.id, player) || !ReadHead(w, &h) || HasOne(w) || LiesDown(w, h)) { continue; }
        e[m].h = h.h;
        e[m].walk = ToV(walk[i]);
        of[m++] = i;
    }
    const Aimed a = SeatAim(o, ToV(from), ToV(v), e, m);
    if (a.i < 0) { return false; }
    v[0] = a.v.x; v[1] = a.v.y; v[2] = a.v.z;
    land[0] = a.at.x; land[1] = a.at.y; land[2] = a.at.z;
    *which = of[a.i];
    *timeS = a.timeS;
    return true;
}
bool HeadWearTopOf(void* ai, float top[3])
{
    Who w;
    HeadNow h;
    w.ai = ai;
    if (!ai || !BodyGrabObjectId(ai, &w.id) || !ReadHead(w, &h)) { return false; }
    const V3 t = Add(h.h.c, Mul(h.h.up, h.h.top));
    top[0] = t.x; top[1] = t.y; top[2] = t.z;
    return true;
}
bool HeadWearPinned(const void* obj)
{
    for (const Worn& w : g_worn) { if (obj && w.obj == obj) { return w.pinned; } }
    return false;
}

bool HeadWearPasses(const void* obj)
{
    for (const Thing& t : g_thing) { if (t.obj && t.obj == obj) { return t.lets && !t.who.ai; } }
    return false;
}
bool HeadWearAtHand(int hand) { return hand >= 0 && hand <= 1 && InterlockedCompareExchange(&g_atHand[hand], 0, 0) != 0; }
bool HeadWearAtOwn(int hand) { return hand >= 0 && hand <= 1 && InterlockedCompareExchange(&g_atOwn[hand], 0, 0) != 0; }
float HeadWearDark() { return static_cast<float>(InterlockedCompareExchange(&g_darkMil, 0, 0)) * 0.001f; }

void HeadWearHeld(void* obj, int id, int body, float kg, const char* mesh)
{
    Thing* t = nullptr;
    for (Thing& x : g_thing) { if (x.obj == obj && x.id == id) { x.heldMs = GetTickCount64(); t = &x; break; } }
    if (!t && PropOverHead && obj && mesh && kg <= kMaxKg) {
        Opening o[4];
        const int n = OpeningsOf(mesh, o, 4);
        for (Thing& x : g_thing) { if (n && !x.obj) { t = &x; break; } }
        if (t) {
            *t = Thing{};
            t->obj = obj; t->id = id; t->body = body; t->kg = kg; t->no = n; t->bucket = IsBucket(mesh);
            for (int i = 0; i < n; ++i) { t->o[i] = o[i]; }
            std::snprintf(t->mesh, sizeof(t->mesh), "%s", mesh);
            t->heldMs = GetTickCount64();
        }
    }
    for (Worn& w : g_worn) {
        if (w.obj != obj) { continue; }
        if (t) { t->lets = true; t->who = w.who; t->over = w.over; t->notFor = w.who.ai; t->letGoMs = 0; t->landed = false; }   // still on the head: it comes off through the same opening
        Off(w, "pulled off by a hand");
    }
}

namespace {

// ---- B1 probe (log only): who asks a bucketed zombie whether it sees the player, every 2 s while a bucket is on ----
struct BlindSeen { void* ai = nullptr; V3 at; bool have = false; };
struct BlindProbeState { ULONGLONG at = 0; bool on = false; V3 me; bool haveMe = false; BlindSeen ai[8]; unsigned lines = 0; };
BlindProbeState g_bp;

void BlindProbeTick(uintptr_t player, ULONGLONG now)
{
    bool any = false;
    for (const Worn& w : g_worn) { any = any || (w.obj && w.blind); }
    if (!g_bp.on && !(any && BlindProbe)) { return; }
    if (any && BlindProbe && g_bp.on && now - g_bp.at < 2000) { return; }
    const bool last = !(any && BlindProbe);   // the last bucket came off (or the switch went off): one closing line, then quiet
    constexpr long kMax = 48;
    unsigned long long key[kMax];
    long n[kMax], lost = 0;
    const long got = CheatHiddenCallers(!last, key, n, kMax, &lost);
    const float secs = g_bp.on ? static_cast<float>(now - g_bp.at) * 0.001f : 0.0f;
    float feet[3];
    const bool haveMe = HandCollisionWorldPos(reinterpret_cast<void*>(player), feet);
    char who[600] = "";
    size_t at = 0;
    for (const Worn& w : g_worn) {
        if (!w.obj || !w.blind || at >= sizeof(who) - 120) { continue; }
        BlindSeen* s = nullptr;
        for (BlindSeen& b : g_bp.ai) { if (b.ai == w.who.ai) { s = &b; break; } }
        for (BlindSeen& b : g_bp.ai) { if (!s && !b.ai) { s = &b; *s = BlindSeen{}; s->ai = w.who.ai; } }
        float p[3];
        if (!s || !haveMe || !HandCollisionWorldPos(w.who.ai, p)) { continue; }
        const V3 me = ToV(feet), it = ToV(p);
        const float away = Len(Sub(it, me));
        if (s->have && g_bp.haveMe) {
            at += std::snprintf(who + at, sizeof(who) - at, " | blind %p: %.1f m away, %+.2f m closer, walked %.2f m", w.who.ai, away, Len(Sub(s->at, g_bp.me)) - away, Len(Sub(it, s->at)));
        } else {
            at += std::snprintf(who + at, sizeof(who) - at, " | blind %p: %.1f m away", w.who.ai, away);
        }
        s->at = it;
        s->have = true;
    }
    // the callers, most asked first
    int order[kMax];
    for (int i = 0; i < got; ++i) { order[i] = i; }
    for (int i = 1; i < got; ++i) { for (int j = i; j > 0 && n[order[j]] > n[order[j - 1]]; --j) { std::swap(order[j], order[j - 1]); } }
    char mine[900] = "", others[600] = "";
    size_t a = 0, b = 0;
    long nMine = 0, nOthers = 0;
    for (int k = 0; k < got; ++k) {
        const unsigned long long q = key[order[k]];
        if (blindprobe::Other(q)) {
            nOthers += n[order[k]];
            if (b < sizeof(others) - 40) { b += std::snprintf(others + b, sizeof(others) - b, " +%X x%ld%s", blindprobe::Ret(q), n[order[k]], blindprobe::Flag(q) ? " (flag)" : ""); }
        } else {
            nMine += n[order[k]];
            if (a < sizeof(mine) - 60) { a += std::snprintf(mine + a, sizeof(mine) - a, " +%X<-+%X x%ld%s", blindprobe::Ret(q), blindprobe::Parent(q), n[order[k]], blindprobe::Flag(q) ? " (flag)" : ""); }
        }
    }
    const float moved = haveMe && g_bp.haveMe ? Len(Sub(ToV(feet), g_bp.me)) : 0.0f;
    if (g_bp.lines < 200 && (g_bp.on || last)) {
        ++g_bp.lines;
        LOG("[BLIND] %s%.1f s: the player went %.1f m/s%s | asked for a blind one %ld times:%s | for the others %ld times:%s%s%s", last ? "BUCKET OFF, the last " : "", secs, secs > 0.0f ? moved / secs : 0.0f, who,
            nMine, nMine ? mine : " never", nOthers, nOthers ? others : " never", lost ? " | *** not counted: " : "", lost ? (std::to_string(lost) + " ***").c_str() : "");
    }
    g_bp.at = now;
    g_bp.me = haveMe ? ToV(feet) : g_bp.me;
    g_bp.haveMe = haveMe;
    g_bp.on = !last;
    if (last) { for (BlindSeen& s : g_bp.ai) { s = BlindSeen{}; } }
}

}  // namespace

void HeadWearTick(uintptr_t player)
{
    COSTP("headwear");
    g_player = player;
    const ULONGLONG now = GetTickCount64();
    if (player) { BlindProbeTick(player, now); }
    if (!player) {
        for (Worn& w : g_worn) { Off(w, "no player"); }
        for (Thing& t : g_thing) { t = Thing{}; }
        InterlockedExchange(&g_atHand[0], 0);
        InterlockedExchange(&g_atHand[1], 0);
        InterlockedExchange(&g_atOwn[0], 0);
        InterlockedExchange(&g_atOwn[1], 0);
        InterlockedExchange(&g_darkMil, 0);
        g_dark = 0.0f;
        return;
    }
    static double s_tick = 0.0;
    const double tick = Clock();
    g_tickS = s_tick > 0.0 && tick - s_tick < 0.25 ? static_cast<float>(tick - s_tick) : 0.0f;
    s_tick = tick;
    ++g_tick;
    {
        COSTP("headwear: loose buckets");
        for (Thing& t : g_thing) { if (t.obj && !HeadWorn(t.obj)) { StepThing(player, t, now); } }
    }
    bool mine = false;
    for (Worn& w : g_worn) { if (w.obj) { StepWorn(w, now); mine = mine || (w.obj && !w.who.ai && !w.ring); } }
    for (int h = 0; h < 2; ++h) {
        bool on = false, own = false;
        float p[3], R[9];
        if (RigGripWorldRead(h, p, R, nullptr)) {
            for (const Worn& w : g_worn) {
                if (!w.obj || w.pinned) { continue; }   // BH0: a pinned one is not for a hand: the grip is for the zombie
                pbody::Solid s[pbody::kSolidsMax];
                const int n = SolidsOf(w.obj, pbody::Pose{}, s, pbody::kSolidsMax);
                const pbody::Cap palm = { ToV(p), ToV(p), 0.0f };
                bool at = false;
                for (int i = 0; i < n && !at; ++i) { V3 out; at = pbody::Depth(s[i], pbody::Pose{}, palm, &out) > -kAtHandM; }
                (w.who.ai ? on : own) |= at;
            }
        }
        InterlockedExchange(&g_atHand[h], on ? 1 : 0);
        InterlockedExchange(&g_atOwn[h], own && FistSwapHandEmpty(player, h) ? 1 : 0);   // a hand with a weapon holsters it there as ever
    }
    static double s_at = 0.0;
    const double t = Clock();
    const float dt = static_cast<float>(std::fmin(0.1, t - s_at));
    s_at = t;
    const float to = mine ? 1.0f : 0.0f, most = dt / 0.25f;
    g_dark += std::fmax(-most, std::fmin(most, to - g_dark));
    InterlockedExchange(&g_darkMil, static_cast<LONG>(g_dark * 1000.0f + 0.5f));
}

}  // namespace dlvr

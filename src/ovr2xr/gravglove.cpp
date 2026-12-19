// gravglove.cpp - see gravglove.h.
#include "gravglove.h"

#include <windows.h>
#include <cstdio>
#include <cstring>

#include "bodycombat.h"     // HandFree
#include "bodygrab.h"
#include "boneblend.h"      // RigGripWorldRead
#include "leapassist.h"     // LeapInAir
#include "climbing.h"       // ClimbOwnsArms
#include "camhook.h"        // CamHookGetRenderedViewMatrix: the eyes
#include "controllers.h"
#include "fistswap.h"       // FistSwapDroppedType
#include "gravglove_logic.h"
#include "handcarry.h"      // HandCarryObjWorld
#include "handcoll.h"       // HandCollisionWorldPos
#include "heavyprop_logic.h" // LatePress
#include "lidhand.h"
#include "physworld.h"      // PhysWorldRayOwner
#include "pushgrab.h"       // PushGrabIsEnemy, PushGrabSessionSolo
#include "reload.h"         // ReloadLooseMag* (public test 2 W2: the dropped mag), ReloadHandRight
#include "stabstick.h"      // StabStickHolds, StabStickFree, WeaponDropSpin
#include "vest.h"
#include "weaponcatch.h"    // WeaponHandLeft
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

bool GravityGloves = true;
bool GravityGloveArc = true;
bool GravityGloveHalo = true;

namespace {

using glove::V3;
V3 ToV(const float p[3]) { return { p[0], p[1], p[2] }; }
double Clock()
{
    static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return 1.0 / static_cast<double>(q.QuadPart); }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) * f;
}
const char* Name(int h) { return h ? "LEFT" : "RIGHT"; }
Hand Pad(int h) { return h ? kLeftHand : kRightHand; }
long g_lines = 0;
bool Say() { return g_lines++ < 400; }

// ---- the glow: the game's own for things that can be picked up. +AE99B0: the skin's name + "_hl", if the mesh has that skin, by the model's slot +0x90 ----
struct NStr { const char* p; uint32_t len; uint32_t cap; };
using StrRetFn = void*(__fastcall*)(void*, NStr*);
using HasSkinFn = bool(__fastcall*)(void*, const NStr*);
using SetSkinFn = void(__fastcall*)(void*, const NStr*);
StrRetFn g_skin = nullptr, g_mesh = nullptr;
HasSkinFn g_hasSkin = nullptr;
void(__cdecl* g_free)(void*) = nullptr;
bool SkinReady()
{
    static int s_ready = 0;
    if (!s_ready) {
        const HMODULE en = GetModuleHandleA("engine_x64_rwdi.dll"), crt = GetModuleHandleA("ucrtbase.dll");
        if (en) {
            g_skin = reinterpret_cast<StrRetFn>(GetProcAddress(en, "?GetSkin@IModelObject@@QEBA?AV?$string_base@D@ttl@@XZ"));
            g_mesh = reinterpret_cast<StrRetFn>(GetProcAddress(en, "?GetMeshName@IModelObject@@QEBA?AV?$string_base@D@ttl@@XZ"));
            g_hasSkin = reinterpret_cast<HasSkinFn>(GetProcAddress(en, "?SkinExists@IModelObject@@QEAA_NAEBV?$string_base@D@ttl@@@Z"));
        }
        if (crt) { g_free = reinterpret_cast<void(__cdecl*)(void*)>(GetProcAddress(crt, "free")); }
        s_ready = g_skin && g_mesh && g_hasSkin && g_free ? 1 : -1;
        LOG("[GLOVE] the game's glow: %s", s_ready > 0 ? "ready" : "*** an engine export is missing - nothing glows, the hand only buzzes ***");
    }
    return s_ready > 0;
}
bool ReadStr(StrRetFn fn, void* obj, char* out, size_t cap)
{
    __try {
        NStr s = {};
        fn(obj, &s);
        const bool ok = s.p && s.len < cap;
        if (ok) { std::memcpy(out, s.p, s.len); out[s.len] = 0; }
        if (s.p) { g_free(const_cast<char*>(s.p)); }
        return ok;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool PutSkin(void* obj, const char* name, bool ask)
{
    __try {
        const uint32_t n = static_cast<uint32_t>(std::strlen(name));
        const NStr s = { name, n, n };
        if (ask && !g_hasSkin(obj, &s)) { return false; }
        (*reinterpret_cast<SetSkinFn const*>(*reinterpret_cast<const uintptr_t*>(obj) + 0x90))(obj, &s);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Public test 2 W2 (Jay: "Gravity gloves should extend to dropped magazines from gun"): the dropped mag is not a game object - reload.cpp
// flies it itself (its Tier 2 body). It stands here as one more thing, named by this tag's address; every game call on a thing is
// skipped for it (no glow skin: only the buzz), and its place / velocity / catch go through reload.h. Only the hand that reloads.
char g_magTag = 0;
void* const kMag = &g_magTag;
bool IsMag(const void* o) { return o == kMag; }
int MagHand() { return ReloadHandRight() ? 0 : 1; }

struct Thing { void* obj = nullptr; int id = -1; char mesh[64] = {}; };
bool Alive(const Thing& t)
{
    if (IsMag(t.obj)) { float p[3]; return ReloadLooseMagWorld(p); }
    return t.obj && BodyGrabObjectAlive(t.obj, t.id);
}
bool SetVel(void* o, const float v[3])
{
    if (IsMag(o)) { ReloadLooseMagPull(v); return true; }
    return LidObjSetVel(o, v);
}

struct Glow { Thing t; char skin[96] = {}; bool on = false; };
void GlowOff(Glow& g)
{
    if (g.on && Alive(g.t)) { PutSkin(g.t.obj, g.skin, false); }
    g = Glow{};
}
void GlowOn(Glow& g, const Thing& t)
{
    if (g.t.obj == t.obj && g.t.id == t.id) { return; }
    GlowOff(g);
    g.t = t;
    if (IsMag(t.obj)) { return; }   // the mag has no skin of its own: the buzz says it
    if (GravityGloveHalo) { return; }   // Jay 2026-12-18: a light halo around it (overlay.cpp) instead of the skin's flash
    char hl[100];
    if (!SkinReady() || !ReadStr(g_skin, t.obj, g.skin, sizeof(g.skin))) { return; }
    const size_t n = std::strlen(g.skin);
    if (n >= 3 && std::strcmp(g.skin + n - 3, "_hl") == 0) { return; }   // the game has it glow already (Survivor Sense): its own to end
    std::snprintf(hl, sizeof(hl), "%s_hl", g.skin);
    g.on = PutSkin(t.obj, hl, true);
    if (Say()) { LOG("[GLOVE] '%s' (skin '%s') %s", t.mesh, g.skin, g.on ? "glows" : "has no glowing skin: only the buzz"); }
}

enum class St { Idle, Held, Fly };
struct Side {
    St st = St::Idle;
    Glow glow;
    Thing t;                          // pointed at / held / on its way
    ULONGLONG scan = 0;
    glove::Track tip, hand;
    double at = 0.0, flight = 0.0;
    float startM = 0.0f;
    bool seen = false, near_ = false, stuck = false;
    glove::Catch c;
    ULONGLONG takeAt = 0;             // asked for: does the hand have it?
    void* pend = nullptr;             // found, not shown yet (kDwellMs)
    ULONGLONG pendMs = 0;
    bool down = false;                // the arm hangs: the gloves rest
    ULONGLONG downMs = 0;             // since when
} g_s[2];

volatile LONG g_cand[2] = {}, g_claim[2] = {}, g_fly[2] = {}, g_open[2] = {};   // g_open: a claim that is over, its grip still closed
volatile LONG g_magCand[2] = {};   // public test 2 W2: the candidate is the dropped mag (reload.cpp gives the press up for it)
volatile LONG64 g_candMs[2] = {};

bool Origin(void* o, V3* p)
{
    if (IsMag(o)) { float q[3]; if (!ReloadLooseMagWorld(q)) { return false; } *p = ToV(q); return true; }
    float M[12];
    if (!HandCarryObjWorld(o, M)) { return false; }
    *p = { M[3], M[7], M[11] };
    return true;
}
bool Clear(uintptr_t player, V3 from, V3 to, const void* o)
{
    const float a[3] = { from.x, from.y, from.z }, b[3] = { to.x, to.y + 0.06f, to.z };
    float hit[3], nrm[3];
    void* owner = nullptr;
    return !PhysWorldRayOwner(player, a, b, hit, nrm, &owner) || owner == o || glove::Len(glove::Sub(ToV(hit), ToV(b))) < 0.25f;
}

struct Foe { V3 chest; float m; };
int Foes(uintptr_t player, V3 feet, Foe* out, int cap)
{
    void* ais[32];
    const float c[3] = { feet.x, feet.y, feet.z };
    const int n = BodyGrabAisNear(c, glove::kMaxM, ais, 32);
    int k = 0;
    for (int i = 0; i < n && k < cap; ++i) {
        float p[3];
        if (!ais[i] || reinterpret_cast<uintptr_t>(ais[i]) == player || BodyGrabAiDead(ais[i]) != 0 || !HandCollisionWorldPos(ais[i], p) ||
            !PushGrabIsEnemy(ais[i], reinterpret_cast<void*>(player))) { continue; }
        out[k++] = { { p[0], p[1] + 1.2f, p[2] }, glove::Len(glove::Sub(ToV(p), feet)) };
    }
    return k;
}

// What the palm points at now; what glows already is preferred.
bool Look(uintptr_t player, int h, V3 palm, V3 way, const Foe* foes, int nf, Thing* out)
{
    const V3 mid = glove::Add(palm, glove::Mul(way, 3.4f));
    const float c[3] = { mid.x, mid.y, mid.z };
    uintptr_t objs[256];
    const int n = BodyGrabObjectsNear(c, 3.9f, objs, 256);
    float cam[12];
    unsigned age = 0;
    const bool eyes = CamHookGetRenderedViewMatrix(cam, &age) && age < 500;
    struct Cand { void* o; float s; V3 p; } best[4];
    int nb = 0;
    for (int i = 0; i < n; ++i) {
        void* o = reinterpret_cast<void*>(objs[i]);
        V3 p;
        if (!LidHandIsDroppedItem(o) || o == g_s[1 - h].t.obj || o == LidHandCarriedItem(0) || o == LidHandCarriedItem(1) || !Origin(o, &p)) { continue; }
        const float plain = glove::Score(palm, way, p, false);
        const float stay = o == g_s[h].t.obj ? glove::Score(palm, way, p, true) : -1.0f;
        if (plain < 0.0f && stay < 0.0f) { continue; }
        const float s = plain >= 0.0f ? plain : 1000.0f + stay;   // in by the magnet only: behind everything in the cone
        if (nb == 4 && best[3].s <= s) { continue; }
        int at = nb < 4 ? nb++ : 3;
        for (; at > 0 && best[at - 1].s > s; --at) { best[at] = best[at - 1]; }
        best[at] = { o, s, p };
    }
    {   // the dropped mag: a candidate like any thing, for the hand that reloads
        V3 p;
        float q[3];
        if (h == MagHand() && g_s[1 - h].t.obj != kMag && ReloadLooseMagWorld(q)) {
            p = ToV(q);
            const float plain = glove::Score(palm, way, p, false), stay = g_s[h].t.obj == kMag ? glove::Score(palm, way, p, true) : -1.0f;
            const float s = plain >= 0.0f ? plain : stay >= 0.0f ? 1000.0f + stay : -1.0f;
            if (s >= 0.0f && !(nb == 4 && best[3].s <= s)) {
                int at = nb < 4 ? nb++ : 3;
                for (; at > 0 && best[at - 1].s > s; --at) { best[at] = best[at - 1]; }
                best[at] = { kMag, s, p };
            }
        }
    }
    {   // the magnet and the pile (glove::PileChoice): what glows stays first unless a thing in its pile scores clearly better
        int cur = -1;
        for (int i = 0; i < nb; ++i) { if (best[i].o == g_s[h].t.obj) { cur = i; } }
        V3 pp[4];
        float ss[4];
        for (int i = 0; i < nb; ++i) { pp[i] = best[i].p; ss[i] = best[i].s; }
        const int pick = glove::PileChoice(pp, ss, nb, cur);
        if (pick > 0) { const Cand c = best[pick]; for (int i = pick; i > 0; --i) { best[i] = best[i - 1]; } best[0] = c; }
    }
    // test 8: what glows failed a check below (behind something, an enemy in front) - a thing outside its pile is no switch: it is
    // lost, and a far one is found again with a fresh dwell
    bool curFailed = false;
    V3 curP{};
    for (int i = 0; i < nb; ++i) {
        if (curFailed && glove::Len(glove::Sub(best[i].p, curP)) >= glove::kPileM) { return false; }
        const bool isCur = best[i].o == g_s[h].t.obj && g_s[h].t.obj != nullptr;
        if (isCur) { curFailed = true; curP = best[i].p; }   // cleared below when it passes every check
        const float d = glove::Len(glove::Sub(best[i].p, palm));
        bool foe = false;
        for (int k = 0; k < nf && !foe; ++k) { foe = glove::FoeFirst(palm, way, foes[k].chest, d); }
        if (foe) { continue; }
        Thing t;
        t.obj = best[i].o;
        if (IsMag(t.obj)) {
            t.id = -2;
            std::snprintf(t.mesh, sizeof(t.mesh), "the dropped mag");
        } else {
            if (SkinReady()) { ReadStr(g_mesh, t.obj, t.mesh, sizeof(t.mesh)); }
            if (!BodyGrabObjectId(t.obj, &t.id) || !glove::Wanted(FistSwapDroppedType(t.obj), t.mesh)) { continue; }
        }
        if (!Clear(player, palm, best[i].p, t.obj) && !(eyes && Clear(player, { cam[3], cam[7], cam[11] }, best[i].p, t.obj))) { continue; }
        *out = t;
        return true;
    }
    return false;
}

void End(int h, const char* why)
{
    Side& s = g_s[h];
    if (s.st != St::Idle && why && Say()) { LOG("[GLOVE] %s hand: '%s' - %s", Name(h), s.t.mesh, why); }
    GlowOff(s.glow);
    s.t = Thing{};
    s.st = St::Idle;
    s.takeAt = 0;
    InterlockedExchange(&g_cand[h], 0);
    InterlockedExchange(&g_magCand[h], 0);
    InterlockedExchange(&g_fly[h], 0);
    if (InterlockedExchange(&g_claim[h], 0)) { InterlockedExchange(&g_open[h], 1); }
}

bool AtHolster(int h)
{
    float d[8];
    if (VestZoneOf(h) >= 0) { return true; }
    if (WeaponSlotDistances(h, d)) { for (float x : d) { if (x >= 0.0f && x < 0.18f) { return true; } } }
    return false;
}

void HandTick(uintptr_t player, int h, V3 feet, V3 handVel, double now, ULONGLONG ms)
{
    Side& s = g_s[h];
    float gp[3], gc[9];
    if (!RigGripWorldRead(h, gp, gc, nullptr)) { if (s.st != St::Idle || s.t.obj) { End(h, "the hand is not tracked"); } return; }
    const V3 palm = ToV(gp), way = glove::PalmWay(gc, h == 1);
    s.hand.Add_(glove::Sub(palm, feet), now);
    s.tip.Add_(glove::Sub(glove::Add(palm, glove::Mul(way, glove::kLeverM)), feet), now);
    const int free_ = HandFree(player, h);

    if (s.st == St::Fly) {
        float sq = 0.0f;
        GetControllerSqueeze(Pad(h), sq);
        if (LidHandCarriedItem(0) == s.t.obj || LidHandCarriedItem(1) == s.t.obj) {
            if (Say()) { LOG("[GLOVE] '%s' CAUGHT by the %s hand, %.2f s after the yank", s.t.mesh, Name(LidHandCarriedItem(1) == s.t.obj), now - s.at); }
            End(h, nullptr);
            return;
        }
        if (s.takeAt) {
            if (IsMag(s.t.obj) && !Alive(s.t)) { End(h, "the mag is in the hand (the reload caught it)"); return; }
            if (ms - s.takeAt > 600) { End(h, Alive(s.t) ? "*** the hand did not get it ***" : "in the hand"); }
            return;
        }
        V3 p;
        if (!Alive(s.t) || !Origin(s.t.obj, &p)) {
            End(h, IsMag(s.t.obj) ? "the mag is in the hand (the reload caught it) or gone" : "it is gone (picked up by the game, or destroyed)");
            return;
        }
        const V3 to = glove::Add(palm, glove::Mul(way, 0.06f));
        const float t = static_cast<float>(now - s.at), d = glove::Len(glove::Sub(p, palm));
        if (glove::CatchStep(s.c, sq >= (s.c.down ? 0.35f : 0.6f), d, ms) && (free_ || IsMag(s.t.obj))) {
            GlowOff(s.glow);
            if (IsMag(s.t.obj)) { ReloadLooseMagCatch(); } else { LidHandForceTake(h, s.t.obj); }
            s.takeAt = ms;
            if (Say()) { LOG("[GLOVE] %s hand closes on '%s', %.2f m from it, %.2f s after the yank", Name(h), s.t.mesh, d, t); }
            return;
        }
        const glove::Leg leg = glove::LegAt(t, static_cast<float>(s.flight));
        if (leg == glove::Leg::Over || (t > s.flight && d > 1.5f)) {
            const float v[3] = { handVel.x * 0.5f, 0.0f, handVel.z * 0.5f };
            if (d < 1.5f) { SetVel(s.t.obj, v); }
            char why[96];
            std::snprintf(why, sizeof(why), d < 1.5f ? "not caught, it falls (%.2f m from the hand)" : "*** it did not get here: %.2f m away ***", d);
            End(h, why);
            return;
        }
        if (!s.near_ && d < 0.6f) { s.near_ = true; PulseController(Pad(h), 0.35f, 40); }   // now
        const V3 v = leg == glove::Leg::Arc ? glove::ArcVel(p, to, static_cast<float>(s.flight) - t) : glove::HangVel(p, to, handVel);
        const float o[3] = { v.x, v.y, v.z };
        SetVel(s.t.obj, o);
        if (!s.seen && t > 0.15f) {
            s.seen = true;
            if (s.startM - d < 0.05f && Say()) { LOG("[GLOVE] *** '%s' has not moved 0.15 s after the yank (%.2f m away) ***", s.t.mesh, d); }
        }
        return;
    }

    Foe foes[32];
    if (s.st == St::Held) {
        V3 p;
        if (!InterlockedCompareExchange(&g_claim[h], 0, 0)) { End(h, "let go"); return; }
        if (!Alive(s.t) || !Origin(s.t.obj, &p)) { End(h, "it is gone"); return; }
        if (!free_ && !IsMag(s.t.obj)) { End(h, "the hand has something else to do"); return; }
        V3 back = glove::Sub(feet, p);
        back.y = 0.0f;
        back = glove::Norm(back);
        const glove::Move m = glove::Judge(s.tip.Vel(), s.hand.Vel(), back, glove::kHeldPunchMps, glove::kHeldSwingMps);
        const float d = glove::Len(glove::Sub(p, palm));
        if (m == glove::Move::Punch) {
            char why[96];
            std::snprintf(why, sizeof(why), "the hand strikes (%.1f m/s): a fist again", glove::Len(s.hand.Vel()));
            End(h, why);
            return;
        }
        if (ms - s.scan > 120) {
            s.scan = ms;
            const int nf = Foes(player, feet, foes, 32);
            for (int k = 0; k < nf; ++k) { if (foes[k].m < glove::kFoeNearM) { End(h, "an enemy is too near: a fist again"); return; } }
        }
        if (m != glove::Move::Yank || d > glove::kMaxM + 1.5f) { return; }
        const bool mag = IsMag(s.t.obj);
        s.stuck = !mag && StabStickHolds(s.t.obj);
        if (s.stuck && !StabStickFree(s.t.obj)) { End(h, "*** it is stuck and does not come out ***"); return; }
        const char* woke = "";
        if (!mag) {
            float c[3], cv[3];
            if (!BodyGrabBodyVel(s.t.obj, 0, c, cv)) { const char* w = nullptr; woke = BodyGrabWakePhysics(s.t.obj, &w) == 1 ? ", its physics woken" : ", *** its physics did not wake ***"; }
            LidObjIgnorePlayer(s.t.obj, 2.5f);
            const float still[3] = {};
            WeaponDropSpin(s.t.obj, still);              // it comes without tumbling
        }
        s.st = St::Fly;
        s.at = now;
        s.flight = glove::FlightS(d);
        s.startM = d;
        s.seen = s.near_ = false;
        s.c = glove::Catch{};
        s.takeAt = 0;
        InterlockedExchange(&g_fly[h], 1);
        InterlockedExchange(&g_claim[h], 0);
        InterlockedExchange(&g_open[h], 1);
        PulseController(Pad(h), 0.8f, 60);
        const V3 v = glove::ArcVel(p, palm, static_cast<float>(s.flight));
        const float o[3] = { v.x, v.y, v.z };
        const bool ok = SetVel(s.t.obj, o);
        if (Say()) {
            LOG("[GLOVE] %s hand YANKS '%s' from %.2f m (%.2f m lower), the hand %.1f m/s, the flick %.1f: here in %.2f s%s%s%s", Name(h), s.t.mesh, d, palm.y - p.y, glove::Len(s.hand.Vel()),
                glove::Len(s.tip.Vel()), s.flight, s.stuck ? ", pulled out of what it stuck in" : "", woke, ok ? "" : " *** velocity NOT set ***");
        }
        return;
    }

    // ---- pointing ----
    if (s.t.obj && InterlockedCompareExchange(&g_claim[h], 0, 0)) {
        s.st = St::Held;
        PulseController(Pad(h), 0.45f, 45);
        if (Say()) { V3 p; const float d = Origin(s.t.obj, &p) ? glove::Len(glove::Sub(p, palm)) : -1.0f; LOG("[GLOVE] %s hand takes hold of '%s' from %.2f m", Name(h), s.t.mesh, d); }
        return;
    }
    if (InterlockedCompareExchange(&g_claim[h], 0, 0)) { End(h, nullptr); }   // claimed as the glow went out
    if (free_ != 1) { s.pend = nullptr; if (s.t.obj && (free_ == 0 || ms - s.scan > 400)) { End(h, nullptr); } return; }   // a closing hand keeps it a moment: the pad's press is on its way
    if (ms - s.scan < 120) { return; }
    s.scan = ms;
    Thing t;
    const int nf = Foes(player, feet, foes, 32);
    RigLegs legs;                                        // in the air and on a wall every grip is for the climb
    float cam[12];
    unsigned camAge = 0;
    const bool camOk = CamHookGetRenderedViewMatrix(cam, &camAge) && camAge < 500;
    const bool down = camOk && glove::ArmDown({ cam[3], cam[7], cam[11] }, palm);
    if (down != s.down) {
        s.down = down;
        s.downMs = ms;
        static LONG s_downN = 0;
        if (InterlockedIncrement(&s_downN) <= 40) {
            // [PROBE: GLOVE] gate=gravity_gloves  site=HEADSET  log-only=no
            LOG("[GLOVE] %s arm %s (the hand %.2f m below the eyes)%s", Name(h), down ? "DOWN: the gloves rest" : "up again: the gloves look", cam[7] - palm.y,
                down && s.t.obj ? " - what glowed is let go" : "");
        }
    }
    // a reaching hand keeps what glows (kKeepMps); only a calm one finds something new (kCalmMps)
    // a thing already shown stays through a short dip of the arm (kArmDownMs); nothing new is found with the arm down
    const bool restNow = down && (!s.t.obj || ms - s.downMs >= glove::kArmDownMs);
    const float hv = glove::Len(s.hand.Vel());
    const char* offWhy = hv > (s.t.obj ? glove::kKeepMps : glove::kCalmMps) ? "the hand moves fast" : restNow ? "the arm is down" : AtHolster(h) ? "at a holster"
                       : !RigLegsRead(&legs) || !legs.onFoot ? "not on foot" : LeapInAir() ? "in the air" : ClimbOwnsArms() ? "climbing" : nullptr;
    for (int k = 0; k < nf && !offWhy; ++k) { if (foes[k].m < glove::kFoeNearM) { offWhy = "an enemy is near"; } }
    const V3 aim = camOk ? glove::AimWay(way, { cam[3], cam[7], cam[11] }, palm) : way;   // test 8: where the hand reaches
    const bool seen = !offWhy && Look(player, h, palm, aim, foes, nf, &t);
    if (!seen) {
        s.pend = nullptr;
        if (s.t.obj) {
            static LONG s_lostN = 0;
            if (InterlockedIncrement(&s_lostN) <= 60) {
                // [PROBE: GLOVE] gate=gravity_gloves  site=HEADSET  log-only=yes
                LOG("[GLOVE] %s hand LOST '%s': %s", Name(h), s.t.mesh, offWhy ? offWhy : "out of the magnet (or behind something / an enemy in front)");
            }
            End(h, nullptr);
        }
        return;
    }
    if (t.obj != s.t.obj || t.id != s.t.id) {
        if (!s.t.obj) {                                  // nothing shown yet: the same thing for kDwellMs first (Jay: "more intentional")
            if (t.obj != s.pend) { s.pend = t.obj; s.pendMs = ms; return; }
            if (ms - s.pendMs < glove::kDwellMs) { return; }
        }
        V3 a, b;
        const float apart = s.t.obj && Origin(s.t.obj, &a) && Origin(t.obj, &b) ? glove::Len(glove::Sub(a, b)) : -1.0f;
        if (Say()) {
            // [PROBE: GLOVE] gate=gravity_gloves  site=HEADSET  log-only=no
            if (apart >= 0.0f) { LOG("[GLOVE] %s hand SWITCHES in a pile: '%s' -> '%s' (%.2f m apart)", Name(h), s.t.mesh, t.mesh, apart); }
            else { LOG("[GLOVE] %s hand LOCKS ON '%s' after %llu ms of pointing (%s)", Name(h), t.mesh, ms - s.pendMs, GravityGloveHalo ? "a halo" : "its glow"); }
        }
        s.pend = nullptr;
        s.t = t;
        GlowOn(s.glow, t);
        PulseController(Pad(h), 0.15f, 20);
    }
    InterlockedExchange(&g_cand[h], 1);
    InterlockedExchange(&g_magCand[h], IsMag(t.obj) ? 1 : 0);
    InterlockedExchange64(&g_candMs[h], static_cast<LONG64>(ms));
}

// ---- the arc: per hand, a seqlock (game thread writes, submit thread reads) ----
volatile LONG g_arcSeq[2] = {};
GloveArc g_arc[2];
ULONGLONG g_arcMs[2] = {};
void ArcWrite(int h, const GloveArc& a, ULONGLONG ms)
{
    InterlockedIncrement(&g_arcSeq[h]);
    MemoryBarrier();
    g_arc[h] = a;
    g_arcMs[h] = ms;
    MemoryBarrier();
    InterlockedIncrement(&g_arcSeq[h]);
}
void ArcPublish(int h, ULONGLONG ms)
{
    const Side& s = g_s[h];
    GloveArc a;
    float gp[3], gc[9], m[12];
    unsigned age = 0;
    V3 p;
    if ((GravityGloveArc || GravityGloveHalo) && s.t.obj && !s.takeAt && Alive(s.t) && Origin(s.t.obj, &p) && RigGripWorldRead(h, gp, gc, nullptr) &&
        CamHookGetRenderedViewMatrix(m, &age)) {
        const V3 palm = glove::Add(ToV(gp), glove::Mul(glove::PalmWay(gc, h == 1), 0.04f));   // just out of the palm
        const V3 w[2] = { palm, p };
        float* o[2] = { a.palm, a.thing };
        for (int k = 0; k < 2; ++k) {
            const float d[3] = { w[k].x - m[3], w[k].y - m[7], w[k].z - m[11] };
            o[k][0] = d[0] * m[0] + d[1] * m[4] + d[2] * m[8];
            o[k][1] = d[0] * m[1] + d[1] * m[5] + d[2] * m[9];
            o[k][2] = d[0] * m[2] + d[1] * m[6] + d[2] * m[10];
        }
        a.state = s.st == St::Fly ? 3 : s.st == St::Held ? 2 : 1;
    }
    if (a.state != 0 || g_arc[h].state != 0) { ArcWrite(h, a, ms); }
}

}  // namespace

bool GravGloveArcRead(int hand, GloveArc& out)
{
    if (hand != 0 && hand != 1) { return false; }
    for (int attempt = 0; attempt < 8; ++attempt) {
        const LONG s0 = g_arcSeq[hand];
        if (s0 & 1) { continue; }
        MemoryBarrier();
        const GloveArc a = g_arc[hand];
        const ULONGLONG ms = g_arcMs[hand];
        MemoryBarrier();
        if (g_arcSeq[hand] != s0) { continue; }
        if (a.state == 0 || GetTickCount64() - ms > 150) { return false; }
        out = a;
        return true;
    }
    return false;
}

bool GravGloveHandOn(int hand) { return (hand == 0 || hand == 1) && InterlockedCompareExchange(&g_claim[hand], 0, 0) != 0; }
bool GravGloveMagPointed(int hand)
{
    return (hand == 0 || hand == 1) && InterlockedCompareExchange(&g_magCand[hand], 0, 0) && InterlockedCompareExchange(&g_cand[hand], 0, 0) &&
           GetTickCount64() - static_cast<ULONGLONG>(InterlockedCompareExchange64(&g_candMs[hand], 0, 0)) < 400;
}
bool GravGloveHas(const void* obj) { return obj && ((g_s[0].st == St::Fly && g_s[0].t.obj == obj) || (g_s[1].st == St::Fly && g_s[1].t.obj == obj)); }

void GravGloveTick(uintptr_t player)
{
    static uintptr_t s_player = 0;
    static ULONGLONG s_soloAt = 0;
    static bool s_solo = false;
    static glove::Track s_me;
    const ULONGLONG ms = GetTickCount64();
    float f[3];
    if (ms - s_soloAt > 1000) { s_soloAt = ms; s_solo = PushGrabSessionSolo() == 1; }
    if (!GravityGloves || !player || player != s_player || !s_solo || WeaponHandLeft() || !HandCollisionWorldPos(reinterpret_cast<void*>(player), f)) {
        for (int h = 0; h < 2; ++h) { if (g_s[h].t.obj) { End(h, "off"); } g_s[h] = Side{}; ArcPublish(h, ms); }
        s_player = player;
        return;
    }
    const double now = Clock();
    const V3 feet = ToV(f);
    s_me.Add_(feet, now);
    for (int h = 0; h < 2; ++h) { HandTick(player, h, feet, glove::Add(s_me.Vel(), g_s[h].hand.Vel()), now, ms); ArcPublish(h, ms); }
}

void GravGlovePoll(bool leftOwned, bool rightOwned, bool& withholdL1, bool& withholdR1)
{
    static heavy::LatePress s_press[2];
    static bool s_down[2] = {};
    for (int h = 0; h < 2; ++h) {
        float sq = 0.0f;
        const bool down = GetControllerSqueeze(Pad(h), sq) && sq >= (s_down[h] ? 0.35f : 0.6f);
        s_down[h] = down;
        const bool press = heavy::PressNow(s_press[h], down, h ? leftOwned : rightOwned, GetTickCount64());
        if (!down) {
            InterlockedExchange(&g_claim[h], 0);
            InterlockedExchange(&g_open[h], 0);
        } else if (press && GravityGloves && InterlockedCompareExchange(&g_cand[h], 0, 0) &&
                   GetTickCount64() - static_cast<ULONGLONG>(InterlockedCompareExchange64(&g_candMs[h], 0, 0)) < 400) {
            InterlockedExchange(&g_claim[h], 1);
        }
        // held from afar, over with the grip still closed, or a catch: the game hears of none of it
        if (down && (InterlockedCompareExchange(&g_claim[h], 0, 0) || InterlockedCompareExchange(&g_open[h], 0, 0) || InterlockedCompareExchange(&g_fly[h], 0, 0))) {
            if (h) { withholdL1 = true; } else { withholdR1 = true; }
        }
    }
}

}  // namespace dlvr

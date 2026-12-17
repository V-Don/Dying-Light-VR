// handpass.cpp - a weapon from hand to hand, and the kept hold (handpass.h).
#include "handpass.h"

#include <windows.h>
#include <cmath>

#include "balance_logic.h"
#include "boneblend.h"      // RigGripWorldRead, RigDrawnHolderRead, RigGamePlayerObject
#include "controllers.h"    // GetControllerSqueeze, PulseController
#include "fistswap.h"       // FistSwapHeldItem, FistSwapHandEmpty, FistSwapHandVelocity
#include "handcarry.h"      // HandCarryObjIdOf / ObjLive / ObjWorld
#include "handpass_logic.h"
#include "handstop_logic.h"
#include "heldkeep.h"       // HeldKeepWaits
#include "heavyprop_logic.h" // ToolMassKg
#include "heavyprop.h"      // HeavyPropToolParts
#include "lidhand.h"        // LidHandForceTake, LidHandCarrying
#include "offhand.h"        // OffHandGripping
#include "reload.h"         // ReloadHandRight
#include "gravglove.h"      // GravGloveHandOn
#include "regrip.h"         // RegripNear, RegripHandBusy
#include "stabstick.h"      // StabStickLodged, StabStickHolds
#include "twohand.h"        // HeldItemMoveHand, TwoHandGripping
#include "vest.h"           // VestZoneOf, WeaponSlotDistances
#include "weaponbody.h"     // WeaponBodyKg
#include "weaponcatch.h"    // WeaponHandLeft
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

bool WeaponHandPass = true;
bool HandStopsAtWeapon = true;   // hand_stops_at_weapon

namespace hp = handpass;
namespace {

constexpr int kParts = 12;
constexpr ULONGLONG kLagMs = 700;     // the slot and the drawn item follow a move by some updates
enum : LONG { kNone = 0, kTake = 1, kOnIt = 2, kLoose = 3 };

// game thread
struct Side {
    float     W[12] = {};             // its weapon's Holder as drawn last
    uintptr_t inv = 0;
    ULONGLONG at = 0;
    uintptr_t keptInv = 0;            // the weapon kept in the hold below (0 = at its main grip)
    float     rel[12] = {};
    ULONGLONG keptAt = 0;
    // W3: its balance in that hold, and the second hand on it
    balance::Body body;               // in the weapon's frame
    balance::Sway sway;
    LONGLONG  qpc = 0;
    float     p[3] = {}, v[3] = {}, acc[3] = {};
    bool      steer = false;          // the other hand is on it at `on` (the weapon's frame)
    float     on[3] = {}, share = 0.0f;
    handstop::Solid solid;            // its body in its own frame, read while it hardly moves
    uintptr_t solidInv = 0;
    bool      solidStill = false;
    struct On { ULONGLONG at; float p[3], d; } on_[16] = {};   // where the other hand has been drawn on it
    int       onN = 0;
    bool      done = false;           // this press has taken what it could
};
Side g_h[2];
struct Loose { void* obj = nullptr; int id = -1, type = -1, n = 0, from = 0; ULONGLONG at = 0; float a[kParts][3] = {}, b[kParts][3] = {}; } g_loose;   // ends in its frame
struct Steady { bool on = false, have = false; float local[3] = {}; } g_st;
long g_lines = 0;

// pad <-> game
volatile LONG   g_cand[2] = {}, g_claim[2] = {}, g_spent[2] = {}, g_keptV[2] = {}, g_deadV[2] = {}, g_steadyV = 0, g_typeV[2] = {};
volatile LONG64 g_candMs[2] = {}, g_againMs[2] = {};
volatile LONG   g_missV[2] = {};      // a grip that took nothing: the tick says how far off it was
struct Pin { bool was = false, on = false; float local[3] = {}; } g_pin[2];   // the hand closed on the other hand's weapon
struct Stop { handstop::State s; LONGLONG qpc = 0; bool said = false; } g_stop[2];
DWORD g_thread = 0;

const char* Name(int h) { return h ? "LEFT" : "RIGHT"; }

bool Say() { return g_lines++ < 300; }

bool HeldGun(int h) { return InterlockedCompareExchange(&g_typeV[h], 0, 0) >= 18; }

void SetKept(int h, uintptr_t inv, const float* rel, int type)
{
    Side& s = g_h[h];
    s.keptInv = inv;
    s.keptAt = GetTickCount64();
    if (inv) { for (int k = 0; k < 12; ++k) { s.rel[k] = rel[k]; } }
    s.body = balance::Body{};
    s.sway = balance::Sway{};
    s.qpc = 0;
    s.steer = false;
    s.share = 0.0f;
    InterlockedExchange(&g_keptV[h], inv ? 1 : 0);
    InterlockedExchange(&g_deadV[h], inv && hp::Gun(type) ? 1 : 0);
}

float LineDist(int h, const float p[3])   // to the line of the weapon in hand h; without its body: to its Holder
{
    float a[kParts][3], b[kParts][3], r[kParts], best = 9.0f;
    const int n = HeavyPropToolParts(h, a, b, r, kParts);
    for (int k = 0; k < n; ++k) { best = std::fmin(best, hp::SegDist(p, a[k], b[k])); }
    if (n <= 0 && g_h[h].inv && GetTickCount64() - g_h[h].at < 200) {
        const float o[3] = { g_h[h].W[3], g_h[h].W[7], g_h[h].W[11] };
        best = hp::SegDist(p, o, o);
    }
    return best;
}

void Local(const float O[12], const float w[3], float l[3])   // a world point in the frame O (no scale)
{
    for (int c = 0; c < 3; ++c) { l[c] = 0.0f; for (int r = 0; r < 3; ++r) { l[c] += O[4 * r + c] * (w[r] - O[4 * r + 3]); } }
}

// Where the weight of the weapon in hand h sits, in its own frame, from the body it is solid with.
balance::Body BodyOf(int h, const float W[12], int type)
{
    float a[kParts][3], b[kParts][3], r[kParts], O[12];
    const int n = HeavyPropToolParts(h, a, b, r, kParts);
    if (n <= 0 || !hp::Ortho(W, O)) { return {}; }
    for (int k = 0; k < n; ++k) { float l[3]; Local(O, a[k], l); for (int c = 0; c < 3; ++c) { a[k][c] = l[c]; } Local(O, b[k], l); for (int c = 0; c < 3; ++c) { b[k][c] = l[c]; } }
    return balance::FromCaps(a, b, r, n, WeaponBodyKg(h, heavy::ToolMassKg(type)));
}

void World(const float O[12], const float l[3], float w[3]) { for (int r = 0; r < 3; ++r) { w[r] = O[4 * r] * l[0] + O[4 * r + 1] * l[1] + O[4 * r + 2] * l[2] + O[4 * r + 3]; } }

// Its body and the other hand on it, each time it has been placed. moved = since the last time (m). Read in motion the body lags behind the weapon.
void Learn(int h, float moved)
{
    Side& s = g_h[h];
    float O[12], D[12];
    if (!s.inv || !hp::Ortho(s.W, O)) { return; }
    const bool still = moved < 0.003f;
    if (s.solidInv != s.inv || (!s.solidStill && still)) {
        if (s.solidInv != s.inv) { s.onN = 0; }
        handstop::Solid n;
        n.n = HeavyPropToolParts(h, n.a, n.b, n.r, handstop::kMax);
        bool near_ = n.n > 0;
        for (int k = 0; k < n.n; ++k) {
            float l[3];
            Local(O, n.a[k], l); for (int c = 0; c < 3; ++c) { n.a[k][c] = l[c]; }
            Local(O, n.b[k], l); for (int c = 0; c < 3; ++c) { n.b[k][c] = l[c]; }
            near_ = near_ && balance::Len(n.a[k]) < 2.0f && balance::Len(n.b[k]) < 2.0f;
        }
        s.solid = near_ ? n : handstop::Solid{};
        s.solidInv = near_ ? s.inv : 0;
        s.solidStill = near_ && still;
    }
    const int o = 1 - h;
    const bool on = (h ? OffHandGripping() || g_st.on : TwoHandGripping()) || g_pin[o].on || RegripHandBusy(o);
    // let go, the samples stay: the pass that needs them comes after the grip's own flag has dropped. They age out (Pass: 0.4 s)
    if (!on || !s.solid.n || !RigDrawnHolderRead(o, D)) { return; }
    const float g[3] = { D[3], D[7], D[11] };
    Side::On& e = s.on_[s.onN++ % 16];
    float at[3], r = 0.0f;
    Local(O, g, e.p);
    e.d = handstop::Nearest(s.solid, e.p, at, &r);
    e.at = GetTickCount64();
}

// W3: the kept weapon by its balance, and turned to the second hand on it. W = as the holding hand D has it.
void Balance(Side& s, const float D[12], float W[12], int o)
{
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    const float dt = s.qpc ? static_cast<float>(static_cast<double>(q.QuadPart - s.qpc) / static_cast<double>(f.QuadPart)) : 1.0f;
    const float hand[3] = { D[3], D[7], D[11] };
    float jump[3];
    for (int k = 0; k < 3; ++k) { jump[k] = hand[k] - s.p[k]; }
    if (dt > 0.1f || balance::Len(jump) > 0.4f) {   // begun, a gap, the player moved by the game: no speed from that
        for (int k = 0; k < 3; ++k) { s.p[k] = hand[k]; s.v[k] = s.acc[k] = 0.0f; }
        s.qpc = q.QuadPart;
    } else if (dt > 0.002f) {
        const float blend = dt / (dt + 0.04f);
        for (int k = 0; k < 3; ++k) {
            const float v = s.v[k] + (jump[k] / dt - s.v[k]) * blend;
            s.acc[k] += ((v - s.v[k]) / dt - s.acc[k]) * blend;
            s.v[k] = v;
            s.p[k] = hand[k];
        }
        s.qpc = q.QuadPart;
        float arm[3];
        for (int r = 0; r < 3; ++r) { arm[r] = W[4 * r] * s.body.com[0] + W[4 * r + 1] * s.body.com[1] + W[4 * r + 2] * s.body.com[2] + W[4 * r + 3] - hand[r]; }
        balance::SwayStep(s.sway, s.body, arm, s.acc, s.steer, dt);
        s.share = s.steer ? std::fmin(1.0f, s.share + dt / 0.15f) : std::fmax(0.0f, s.share - dt / 0.15f);
    }
    balance::TurnAbout(W, hand, s.sway.th);
    float g[3], c[9], th[3];
    if (s.share > 0.0f && RigGripWorldRead(o, g, c, nullptr)) {
        float at[3];
        for (int r = 0; r < 3; ++r) { at[r] = W[4 * r] * s.on[0] + W[4 * r + 1] * s.on[1] + W[4 * r + 2] * s.on[2] + W[4 * r + 3]; }
        if (balance::SteerTurn(hand, at, g, s.share, th)) { balance::TurnAbout(W, hand, th); }
    }
}

// The weapon of `from` into `to`. keep: it stays where `to` holds it, unless that is the main grip.
bool Pass(uintptr_t player, int from, int to, bool keep, const char* why)
{
    int type = -1;
    const uintptr_t inv = FistSwapHeldItem(player, from, &type);
    if (!inv || !hp::Passes(type)) { return false; }
    const bool wasKept = g_h[from].keptInv == inv;
    float D[12], rel[12], off = 0.0f;
    balance::Body body;
    bool kept = false, pulled = false;
    float was = 0.0f;
    const bool fresh = g_h[from].inv == inv && GetTickCount64() - g_h[from].at < 200;
    if (keep && fresh && RigDrawnHolderRead(to, D)) {
        const float* W = g_h[from].W;
        // M6 (picture 24): in a swing the hand and the weapon are drawn an update apart, 15 cm then - and the axe was kept that far beside the
        // hand. Where the hand held it = where it was drawn nearest to the weapon's line in the last 0.4 s, and on the weapon in any case.
        Side& s = g_h[from];
        float O[12], p[3] = {}, best = 9.0f;
        const float now3[3] = { D[3], D[7], D[11] };
        if (hp::Ortho(W, O)) { Local(O, now3, p); }
        was = balance::Len(p);
        for (const Side::On& e : s.on_) { if (s.onN && e.at && GetTickCount64() - e.at < 400 && e.d < best) { best = e.d; for (int k = 0; k < 3; ++k) { p[k] = e.p[k]; } } }
        pulled = handstop::OnIt(s.solid, p, hp::Gun(type) ? 0.04f : 0.015f);
        off = balance::Len(p);
        kept = off > hp::kGripM && off < 1.5f && hp::Keep(D, W, rel);
        if (kept) { for (int r = 0; r < 3; ++r) { rel[4 * r + 3] = -(rel[4 * r] * p[0] + rel[4 * r + 1] * p[1] + rel[4 * r + 2] * p[2]); } }
        if (kept) { body = BodyOf(from, W, type); }
    }
    const bool moved = HeldItemMoveHand(from, to);
    if (moved) {
        SetKept(from, 0, nullptr, -1);
        SetKept(to, kept ? inv : 0, rel, type);
        g_h[to].body = body;
        g_h[to].inv = 0;
        PulseController(to ? kLeftHand : kRightHand, 0.45f, 35);   // the hand that has it now feels it
        InterlockedExchange(&g_spent[from], 1);   // its grip is still closed: nothing the game should hear of until it opens
        if (wasKept) { InterlockedExchange64(&g_againMs[from], static_cast<LONG64>(GetTickCount64())); }
    }
    if (Say()) {
        LOG("[PASS] %s -> %s hand, item %p type %d (%s): %s", Name(from), Name(to), reinterpret_cast<void*>(inv), type, why,
            !moved ? "*** the game refused, it stays where it was ***" : kept ? "kept where that hand holds it" : "at its main grip");
        if (moved && kept) {
            LOG("[HOLD] %s hand: a body hold %.2f m from the main grip (%.2f as drawn now%s)%s | %.1f kg, its balance point (%.2f %.2f %.2f) from that grip", Name(to), off, was, pulled ? ", brought onto it" : "",
                hp::Gun(type) ? ", the trigger is dead there" : "", body.kg, body.com[0], body.com[1], body.com[2]);
        }
    }
    return moved;
}

void LooseTick(uintptr_t player, ULONGLONG now, float dist[2])
{
    dist[0] = dist[1] = 9.0f;
    Loose& l = g_loose;
    if (!l.obj) { return; }
    float M[12];
    if (now - l.at > hp::kLetGoMs || !HandCarryObjLive(reinterpret_cast<void*>(player), l.obj, l.id) || StabStickHolds(l.obj) || !HandCarryObjWorld(l.obj, M)) {
        l.obj = nullptr;
        return;
    }
    for (int h = 0; h < 2; ++h) {
        float g[3], c[9];
        if (!RigGripWorldRead(h, g, c, nullptr)) { continue; }
        for (int k = 0; k < l.n; ++k) {
            float w[2][3];
            for (int r = 0; r < 3; ++r) {
                w[0][r] = M[4 * r] * l.a[k][0] + M[4 * r + 1] * l.a[k][1] + M[4 * r + 2] * l.a[k][2] + M[4 * r + 3];
                w[1][r] = M[4 * r] * l.b[k][0] + M[4 * r + 1] * l.b[k][1] + M[4 * r + 2] * l.b[k][2] + M[4 * r + 3];
            }
            dist[h] = std::fmin(dist[h], hp::SegDist(g, w[0], w[1]));
        }
    }
}

}  // namespace

bool HandPassKept(int hand) { return (hand == 0 || hand == 1) && InterlockedCompareExchange(&g_keptV[hand], 0, 0) != 0; }
bool HandPassTriggerDead(int hand) { return (hand == 0 || hand == 1) && InterlockedCompareExchange(&g_deadV[hand], 0, 0) != 0; }

bool HandPassHandOn(int hand)
{
    return (hand == 0 || hand == 1) && (InterlockedCompareExchange(&g_claim[hand], 0, 0) || (hand == 0 && InterlockedCompareExchange(&g_steadyV, 0, 0)));
}

bool HandPassLeftHandBusy()
{
    if (HandPassHandOn(1) || HandPassKept(1) || RegripHandBusy(1) || LidHandCarrying(1) || GravGloveHandOn(1)) { return true; }
    if (ReloadHandRight()) { return false; }   // a gun in the left hand: that is the weapon's own rule, its parts are the right hand's
    float rel[12], at[12];
    return ReloadLockOn() || ReloadMagInHand(rel, at);   // the slide, the pump, the magazine of the right hand's gun
}

bool HandPassPressAgain(int hand)
{
    const ULONGLONG at = static_cast<ULONGLONG>(InterlockedCompareExchange64(&g_againMs[hand ? 1 : 0], 0, 0));
    return at && GetTickCount64() - at < hp::kKeepMs;
}
void HandPassPressUsed(int hand) { InterlockedExchange64(&g_againMs[hand ? 1 : 0], 0); }

void HandPassPlace(int hand, uintptr_t inv, float w[12])
{
    if (hand < 0 || hand > 1) { return; }
    Side& s = g_h[hand];
    float D[12], W[12];
    if (inv && s.keptInv == inv && RigDrawnHolderRead(hand, D) && hp::Place(D, s.rel, W)) {
        if (s.body.kg > 0.0f) { Balance(s, D, W, 1 - hand); }
        for (int c = 0; c < 3; ++c) {   // the item's own scale stays
            const float l = std::sqrt(w[c] * w[c] + w[4 + c] * w[4 + c] + w[8 + c] * w[8 + c]);
            for (int r = 0; r < 3; ++r) { w[4 * r + c] = W[4 * r + c] * l; }
        }
        for (int r = 0; r < 3; ++r) { w[4 * r + 3] = W[4 * r + 3]; }
    }
    const float step[3] = { w[3] - s.W[3], w[7] - s.W[7], w[11] - s.W[11] };
    for (int k = 0; k < 12; ++k) { s.W[k] = w[k]; }
    s.inv = inv;
    s.at = GetTickCount64();
    g_thread = GetCurrentThreadId();
    Learn(hand, balance::Len(step));
}

bool HandPassOnLetGo(int hand)
{
    if (!WeaponHandPass || hand < 0 || hand > 1 || WeaponHandLeft()) { return false; }
    const int o = 1 - hand;
    const LONG claim = InterlockedCompareExchange(&g_claim[o], 0, 0);
    const char* how = hand == 0 && TwoHandGripping() ? "its support hand keeps it"
                    : hand == 1 && OffHandGripping() ? "the right hand on its shaft keeps it"
                    : hand == 1 && InterlockedCompareExchange(&g_steadyV, 0, 0) ? "the right hand under it keeps it"
                    : claim == kOnIt ? "the other hand is on it" : RegripHandBusy(o) ? "the other hand grips its body" : nullptr;
    if (!how || StabStickLodged(hand)) { return false; }
    int why = -1;
    const uintptr_t player = RigGamePlayerObject(&why);
    return player && why == 0 && Pass(player, hand, o, true, how);
}

void HandPassNoteDrop(int hand, void* dropped, int type)
{
    g_loose.obj = nullptr;
    if (!WeaponHandPass || hand < 0 || hand > 1 || !dropped || !hp::Passes(type)) { return; }
    Loose l;
    float a[kParts][3], b[kParts][3], r[kParts], M[12], O[12];
    if (!HandCarryObjIdOf(dropped, &l.id) || !HandCarryObjWorld(dropped, M) || !hp::Ortho(M, O)) { return; }
    l.n = HeavyPropToolParts(hand, a, b, r, kParts);
    for (int k = 0; k < l.n; ++k) {
        for (int c = 0; c < 3; ++c) {
            l.a[k][c] = l.b[k][c] = 0.0f;
            for (int i = 0; i < 3; ++i) { l.a[k][c] += O[4 * i + c] * (a[k][i] - O[4 * i + 3]); l.b[k][c] += O[4 * i + c] * (b[k][i] - O[4 * i + 3]); }
        }
    }
    if (l.n <= 0) { l.n = 1; }   // no body known: its own point
    l.obj = dropped;
    l.type = type;
    l.from = hand;
    l.at = GetTickCount64();
    g_loose = l;
}

float HandPassSteadyRadius()   // a one-handed gun is steadied on its barrel; further off the hand takes it
{
    int why = -1, type = -1;
    const uintptr_t player = WeaponHandPass ? RigGamePlayerObject(&why) : 0;
    return HandPassKept(1) ? 0.0f : player && why == 0 && FistSwapHeldItem(player, 1, &type) && type == 18 ? 0.10f : 0.22f;
}

void HandPassSteady(bool on, const float leftHand[3], const float bore[3])
{
    if (on && !g_st.on && WeaponHandPass) {   // where on the gun: along the bore as it is, at most 4 cm off it
        float g[3], c[9], O[12];
        g_st.have = g_h[1].inv && RigGripWorldRead(0, g, c, nullptr) && hp::Ortho(g_h[1].W, O);
        if (g_st.have) {
            float along = 0.0f, off[3], l = 0.0f, p[3];
            for (int k = 0; k < 3; ++k) { along += (g[k] - leftHand[k]) * bore[k]; }
            for (int k = 0; k < 3; ++k) { off[k] = g[k] - leftHand[k] - bore[k] * along; l += off[k] * off[k]; }
            l = std::sqrt(l);
            const float f = l > 0.04f ? 0.04f / l : 1.0f;
            for (int k = 0; k < 3; ++k) { p[k] = leftHand[k] + bore[k] * std::fmin(along, 0.55f) + off[k] * f; }
            for (int i = 0; i < 3; ++i) {
                g_st.local[i] = 0.0f;
                for (int r = 0; r < 3; ++r) { g_st.local[i] += O[4 * r + i] * (p[r] - O[4 * r + 3]); }
            }
        }
    }
    g_st.on = on && WeaponHandPass;
    InterlockedExchange(&g_steadyV, g_st.on ? 1 : 0);
}

bool HandPassPin(int side, float pos[3])
{
    float O[12];
    if ((side == 0 || side == 1) && g_pin[side].on) {   // M6: closed on the other hand's weapon
        const Side& s = g_h[1 - side];
        if (!s.inv || GetTickCount64() - s.at > 200 || !hp::Ortho(s.W, O)) { return false; }
        World(O, g_pin[side].local, pos);
        return true;
    }
    if (side != 0 || !g_st.on || !g_st.have || !g_h[1].inv || GetTickCount64() - g_h[1].at > 200 || !hp::Ortho(g_h[1].W, O)) { return false; }
    for (int r = 0; r < 3; ++r) { pos[r] = O[4 * r] * g_st.local[0] + O[4 * r + 1] * g_st.local[1] + O[4 * r + 2] * g_st.local[2] + O[4 * r + 3]; }
    return true;
}

void HandPassStop(int arm, bool empty, const float palm[3], const float tip[3], float T[3])
{
    if (arm < 0 || arm > 1 || !HandStopsAtWeapon || GetCurrentThreadId() != g_thread) { return; }
    const int h = 1 - arm;
    const Side& s = g_h[h];
    Stop& st = g_stop[arm];
    float O[12], sq = 0.0f;
    if (!s.inv || s.solidInv != s.inv || !s.solid.n || GetTickCount64() - s.at > 200 || !hp::Ortho(s.W, O)) { st = Stop{}; return; }
    GetControllerSqueeze(arm ? kLeftHand : kRightHand, sq);
    // a gun at its grip: the left hand has gunshape.cpp, and the hand that reloads goes where the reload wants it
    const bool gun = HeldGun(h), free_ = !gun || HandPassKept(h) || (arm == 0 && !ReloadHandRight());
    const bool on = empty && free_ && sq < 0.35f && !HandPassHandOn(arm) && !g_pin[arm].on && !RegripHandBusy(arm) && !LidHandCarrying(arm) &&
                    !(arm ? TwoHandGripping() : OffHandGripping()) && !StabStickLodged(h);
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    const float dt = st.qpc ? std::fmin(0.05f, static_cast<float>(static_cast<double>(q.QuadPart - st.qpc) / static_cast<double>(f.QuadPart))) : 0.0f;
    st.qpc = q.QuadPart;
    float a[3], b[3], la[3], lb[3], sh[3];
    for (int k = 0; k < 3; ++k) { a[k] = T[k] + palm[k]; b[k] = T[k] + tip[k]; }
    Local(O, a, la);
    Local(O, b, lb);
    const bool hit = handstop::Step(st.s, s.solid, la, lb, on, dt, sh);
    if (hit) { for (int r = 0; r < 3; ++r) { T[r] += O[4 * r] * sh[0] + O[4 * r + 1] * sh[1] + O[4 * r + 2] * sh[2]; } }
    if (hit && on && !st.said && Say()) { LOG("[HOLD] the open %s hand stops at the weapon in the %s hand, %.2f m from its main grip", Name(arm), Name(h), balance::Len(la)); }
    st.said = hit;
}

void HandPassTick(uintptr_t player)
{
    const ULONGLONG now = GetTickCount64();
    const bool live = WeaponHandPass && player && !WeaponHandLeft();
    float loose[2];
    LooseTick(player, now, loose);
    for (int h = 0; h < 2; ++h) {   // h holds, o is empty
        const int o = 1 - h;
        Side& s = g_h[h];
        Side& e = g_h[o];
        int type = -1;
        const uintptr_t inv = player ? FistSwapHeldItem(player, h, &type) : 0;
        InterlockedExchange(&g_typeV[h], inv ? type : -1);
        if (s.keptInv && s.keptInv != inv && now - s.keptAt > kLagMs && !HeldKeepWaits(h, s.keptInv)) { SetKept(h, 0, nullptr, -1); }
        if (h == 1 && g_st.on && !(inv && hp::Gun(type))) { HandPassSteady(false, nullptr, nullptr); }   // the left gun is gone
        const LONG claim = InterlockedCompareExchange(&g_claim[o], 0, 0);
        if (!claim) { e.done = false; }
        LONG c = kNone;
        float gA[3], gB[3], cw[9];
        if (live && FistSwapHandEmpty(player, o) && !LidHandCarrying(o) && RigGripWorldRead(o, gB, cw, nullptr)) {
            float v[2][3] = {}, rv = 0.0f;
            FistSwapHandVelocity(h, v[0]);
            FistSwapHandVelocity(o, v[1]);
            for (int k = 0; k < 3; ++k) { rv += (v[1][k] - v[0][k]) * (v[1][k] - v[0][k]); }
            const float zone = hp::Zone(std::sqrt(rv));
            if (inv && hp::Passes(type) && !StabStickLodged(h) && RigGripWorldRead(h, gA, cw, nullptr)) {
                const float line = LineDist(h, gB);
                const bool fresh = s.inv == inv && now - s.at < 200;
                const float o3[3] = { s.W[3], s.W[7], s.W[11] };
                const float grip = fresh ? hp::SegDist(gB, o3, o3) : 9.0f;
                const bool slides = RegripNear(o) || RegripHandBusy(o) || (h == 1 && g_st.on);
                const hp::Press p = hp::Decide(type, s.keptInv == inv, slides, line, grip, zone);
                c = p == hp::Press::Take ? kTake : p == hp::Press::OnIt ? kOnIt : kNone;
                const bool pulledOff = RegripHandBusy(o) && !hp::TwoHanded(type) && line > hp::kPullOffM && line < 0.6f;
                if (!e.done && ((claim == kTake && c == kTake) || pulledOff)) {
                    e.done = true;
                    Pass(player, h, o, false, pulledOff ? "pulled out of the hand" : s.keptInv ? "the free hand takes the main grip" : "taken by the other hand");
                    c = kNone;
                }
            }
            if (c == kNone && loose[o] <= zone) {
                c = kLoose;
                if (claim == kLoose && !e.done) {
                    e.done = true;
                    LidHandForceTake(o, g_loose.obj);
                    if (Say()) { LOG("[PASS] %s hand takes item type %d the %s hand let go %llu ms ago, %.2f m from its line", Name(o), g_loose.type, Name(g_loose.from), now - g_loose.at, loose[o]); }
                    g_loose.obj = nullptr;
                }
            }
        }
        // M6 (pictures 32, 33): a hand closed on the other hand's weapon holds it there, not in the air beside it or through it
        Pin& pin = g_pin[o];
        const bool closed = live && inv && claim == kOnIt && s.inv == inv && now - s.at < 200 && !RegripHandBusy(o) && !(h == 1 && g_st.on) &&
                            !(h ? OffHandGripping() : TwoHandGripping()) && RigGripWorldRead(o, gB, cw, nullptr);
        float O1[12];
        if (closed && hp::Ortho(s.W, O1)) {
            if (!pin.was) {
                Local(O1, gB, pin.local);
                handstop::OnIt(s.solid, pin.local, hp::Gun(type) ? 0.04f : 0.0f);
                pin.on = s.solid.n > 0;
                if (pin.on && Say()) { LOG("[HOLD] %s hand closes on the weapon in the %s hand, %.2f m from its main grip", Name(o), Name(h), balance::Len(pin.local)); }
            }
            float at[3];
            World(O1, pin.local, at);
            for (int k = 0; k < 3; ++k) { at[k] -= gB[k]; }
            if (balance::Len(at) > 0.25f) { pin.on = false; }   // pulled away: it has slipped off
            pin.was = true;
        } else { pin.was = pin.on = false; }
        if (InterlockedExchange(&g_missV[o], 0) && live && inv && hp::Passes(type) && RigGripWorldRead(o, gB, cw, nullptr)) {
            const float line = LineDist(h, gB), o3[3] = { s.W[3], s.W[7], s.W[11] }, grip = hp::SegDist(gB, o3, o3);
            if (line < 0.5f && Say()) {
                LOG("[PASS] %s hand closed and took nothing: the %s hand's weapon (type %d%s) is %.2f m away, its grip %.2f m", Name(o), Name(h), type, s.keptInv == inv ? ", kept off its grip" : "", line, grip);
            }
        }
        // W3: a second hand closed on a weapon kept off its grip steers it from there
        const bool steer = live && s.keptInv && s.keptInv == inv && claim == kOnIt;
        if (steer != s.steer) {
            float O[12];
            s.steer = steer && s.inv == inv && hp::Ortho(s.W, O) && RigGripWorldRead(o, gB, cw, nullptr);
            if (s.steer) { Local(O, gB, s.on); }
            if (s.steer == steer && Say()) { LOG("[HOLD] %s hand %s", Name(o), steer ? "on it too: two body holds steer it" : "off it: one body hold"); }
        }
        InterlockedExchange(&g_cand[o], c);
        InterlockedExchange64(&g_candMs[o], static_cast<LONG64>(now));
    }
}

int WeaponHandHold(int hand)
{
    if (hand < 0 || hand > 1) { return 1; }
    float d[8];
    bool holster = !WeaponSlotDistances(hand, d) || VestZoneOf(hand) >= 0;
    if (!holster) { for (float x : d) { holster = holster || (x >= 0.0f && x < 0.35f); } }
    const bool two = TwoHandGripping() || OffHandGripping() || HandPassHandOn(1 - hand);
    return (holster ? 1 : 0) | (two ? 2 : 0) | (HandPassKept(hand) ? 4 : 0);
}

void HandPassPoll(bool leftOwned, bool rightOwned, bool& withholdL1, bool& withholdR1)
{
    static bool s_down[2] = {};
    for (int h = 0; h < 2; ++h) {
        float sq = 0.0f;
        const bool held = s_down[h];
        const bool down = GetControllerSqueeze(h ? kLeftHand : kRightHand, sq) && sq >= (held ? 0.35f : 0.6f);
        const bool owned = (h ? leftOwned : rightOwned) || RegripHandBusy(h);
        if (!down) {
            InterlockedExchange(&g_claim[h], kNone);
            InterlockedExchange(&g_spent[h], 0);
            HandPassPressUsed(h);
        } else if (!held && !owned && WeaponHandPass) {
            const ULONGLONG age = GetTickCount64() - static_cast<ULONGLONG>(InterlockedCompareExchange64(&g_candMs[h], 0, 0));
            if (age < 250) { InterlockedExchange(&g_claim[h], InterlockedCompareExchange(&g_cand[h], 0, 0)); }
            if (!InterlockedCompareExchange(&g_claim[h], 0, 0)) { InterlockedExchange(&g_missV[h], 1); }
        }
        s_down[h] = down;
        if (InterlockedCompareExchange(&g_claim[h], 0, 0) || InterlockedCompareExchange(&g_spent[h], 0, 0)) { if (h) { withholdL1 = true; } else { withholdR1 = true; } }
    }
}

}  // namespace dlvr

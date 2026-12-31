// propbat.cpp - BT1 (propbat.h). What a swing meets, what it weighs, whether it breaks, and where it goes. The rules: batmagnet_logic.h.
#include "propbat.h"
#include "batmagnet_logic.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "bodygrab.h"         // BodyGrabBodyVel, BodyGrabBodyNear, BodyGrabIsAi
#include "controllers.h"      // PulseController
#include "fistswap.h"         // FistSwapLiveObject
#include "heavyprop.h"        // HeavyPropKicked
#include "impact.h"           // ImpactNoteTouch
#include "physdmg.h"          // WeaponBats, PropBreak
#include "physhold.h"         // HoldSpared, HoldTaken
#include "physworld.h"        // PhysWorldRayOwner, PhysWorldHoldingObject
#include "propindex.h"
#include "propindex_logic.h"  // GoesToPieces
#include "propkick.h"         // KickAimFrom: the look
#include "propstab.h"         // PropStabLodgedIn
#include "stabstick.h"        // ThrowAimHelp, StabStickHolds
#include "weaponbody.h"       // WeaponTool
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

namespace {
using batmag::V3;
V3 ToV(const float p[3]) { return { p[0], p[1], p[2] }; }

constexpr ULONGLONG kOwnMs = 250;            // the swing goes on through where it was
struct Try {                                 // one swing past one prop: the test that said no where it was nearest
    void* o = nullptr;
    char  mesh[48] = {}, det[160] = {};
    const char* why = "?";
    float kg = 0.0f, bestD = 1e9f, tip = 0.0f;
    ULONGLONG last = 0;
    bool  batted = false;
};
struct SwingOf {
    batmag::Line was;
    ULONGLONG at = 0;
    void* own = nullptr;                     // on its way to it, or just hit
    ULONGLONG ownMs = 0;
    bool  hit = false;
    Try   t;
} g_h[2];
int g_noLines = 0, g_lines = 0;

void Flush(int h)
{
    Try& t = g_h[h].t;
    if (t.o && !t.batted && g_noLines < 120) {
        ++g_noLines;
        LOG("[BAT] NO BAT - the %s hand's swing (%.1f m/s at the tip) passed a prop '%s' %p (%.1f kg), nearest %.2f m from the weapon's line -> said no: %s (%s)", h ? "LEFT" : "RIGHT", t.tip,
            t.mesh, t.o, t.kg, t.bestD, t.why, t.det);
    }
    t = Try{};
}
// Ground or a thing under it, up to so far under its middle. Its own shape is looked through.
bool GroundUnder(uintptr_t player, const void* own, const float p[3], float downM)
{
    float a[3] = { p[0], p[1], p[2] };
    const float b[3] = { p[0], p[1] - downM, p[2] };
    for (int i = 0; i < 4 && a[1] > b[1] + 0.01f; ++i) {
        float at[3], n[3];
        void* owner = nullptr;
        if (!PhysWorldRayOwner(player, a, b, at, n, &owner)) { return false; }
        if (owner != own) { return true; }
        a[1] = at[1] - 0.02f;
    }
    return false;
}
struct Met { float d = 0.0f, t = 0.0f, mps = 0.0f, kg = 0.0f, m = 0.0f; V3 v, look; int body = 0; };

// 1 = the blow falls now, -1 = in reach and still coming, 0 = no.
int Meets(uintptr_t player, const PropHit& p, const batmag::Line& was, const batmag::Line& now, const WeaponTool& w, float dt, Met* m, const char** why, char* det, size_t n)
{
    float c[3], v[3], near_[3], kg = 0.0f;
    int bi = -1;
    if (!BodyGrabBodyVel(p.obj, 0, c, v) || BodyGrabBodyNear(p.obj, c, &bi, near_, &kg) != 1 || !(kg > 0.0f)) { *why = "body"; std::snprintf(det, n, "its body cannot be read"); return 0; }
    m->v = ToV(v);
    m->m = kg;
    const float real = PropIndexRealKg(p.obj);
    m->kg = real > 0.0f ? real : kg;
    const float half[3] = { 0.5f * (p.wmx[0] - p.wmn[0]), 0.5f * (p.wmx[1] - p.wmn[1]), 0.5f * (p.wmx[2] - p.wmn[2]) };
    const float size = std::fmin(batmag::kPropSizeM, std::fmax(0.0f, std::fmin(half[0], std::fmin(half[1], half[2]))));
    const V3 p1 = ToV(c), p0 = batmag::Sub(p1, batmag::Mul(m->v, dt));
    batmag::Near nr;
    const bool hit = batmag::Meets(was, now, p0, p1, batmag::kPropTouchM + size, &nr, batmag::kReachM + size);
    m->d = nr.d;
    m->t = nr.t;
    if (m->kg > batmag::kPropMaxKg) { *why = "weight"; std::snprintf(det, n, "%.1f kg, at most %.0f", m->kg, batmag::kPropMaxKg); return 0; }
    if (!batmag::Tossed(m->v)) {
        *why = "Tossed";
        std::snprintf(det, n, "it moves %.1f m/s level and %+.1f up (a toss: under %.1f, under %+.1f)", std::sqrt(v[0] * v[0] + v[2] * v[2]), v[1], batmag::kSideMps, batmag::kRiseMps);
        return 0;
    }
    if (nr.d > batmag::kReachM + size) { *why = "Meets"; std::snprintf(det, n, "it passed %.2f m from the weapon (reach %.2f)", nr.d, batmag::kReachM + size); return 0; }
    if (HoldSpared(p.obj)) { *why = "Quiet"; std::snprintf(det, n, "it has only just left a hand"); return 0; }
    const V3 va = ToV(w.va), con = batmag::Add(va, batmag::Mul(batmag::Sub(ToV(w.vb), va), nr.t));
    m->mps = batmag::Len(con);
    if (m->mps < batmag::kSwingMps) { *why = "Meets"; std::snprintf(det, n, "the weapon moves %.1f m/s there (a swing: %.1f)", m->mps, batmag::kSwingMps); return 0; }
    if (GroundUnder(player, p.obj, c, half[1] + 0.20f)) { *why = "ground"; std::snprintf(det, n, "it lies or rolls on something"); return 0; }
    float look[3];
    if (!KickAimFrom(player, nullptr, 0.0f, look, nullptr, 0)) { *why = "look"; std::snprintf(det, n, "no look way"); return 0; }
    m->look = ToV(look);
    if (!batmag::Forward(con, m->look)) { *why = "look"; std::snprintf(det, n, "the weapon goes back, not forward or across"); return 0; }
    if (!hit) { *why = "Meets"; std::snprintf(det, n, "in reach (%.2f m), the swing still coming", nr.d); return -1; }
    return 1;
}
bool Brittle(const PropHit& p, const float at[3])
{
    PropContactInfo ci;
    return propidx::GoesToPieces(p.mesh) || (PropIndexContact(p.obj, at, nullptr, &ci) && ci.brittle);
}
// The blow. False = it could not be sent.
bool Bat(uintptr_t player, int h, const PropHit& p, const Met& m, const WeaponTool& w)
{
    float c[3], v0[3];
    if (!BodyGrabBodyVel(p.obj, 0, c, v0)) { return false; }
    const char* whole = "";
    if (m.mps >= propidx::kPotBreakMps && Brittle(p, c)) {   // it breaks on the bat, as on any weapon: nobody is aimed at
        ImpactNoteTouch(p.obj);
        const V3 b = batmag::Mul(m.look, m.mps);
        const float hv[3] = { b.x, b.y, b.z };
        char mesh[48];
        strncpy_s(mesh, p.mesh ? p.mesh : "?", _TRUNCATE);
        if (PropBreak(p.obj, p.id, c, hv, &whole)) {
            if (g_lines < 200) { ++g_lines; LOG("[BAT] BATTED by the %s hand's swing at %.1f m/s: a prop '%s' %p (%.1f kg): it BROKE on the weapon, no aim", h ? "LEFT" : "RIGHT", m.mps, mesh, p.obj, m.kg); }
            return true;
        }
    }
    const float mps = batmag::PropLeaves(m.mps, m.kg, w.kg);
    char said[220] = "";
    V3 out = batmag::Way(m.look, 0.0f, batmag::kLoftDeg, mps);
    float yaw, loft;
    int asked = 0;
    for (int i = 0; batmag::Fan(i, &yaw, &loft); ++i) {
        const V3 way = batmag::Way(m.look, yaw, loft, mps);
        float v[3] = { way.x, way.y, way.z };
        ThrowAimInfo info;
        ++asked;
        if (ThrowAimHelp(player, c, v, said, sizeof(said), p.obj, kThrowProp, &info)) { out = ToV(v); break; }
        if (info.ahead == 0) { break; }      // nobody ahead: no use in asking to the sides
    }
    const V3 dv = batmag::Sub(out, ToV(v0));
    const float l = batmag::Len(dv);
    if (!(l > 0.1f)) { return false; }
    const float dir[3] = { dv.x / l, dv.y / l, dv.z / l };
    const bool ok = HeavyPropKicked(p.obj, nullptr, dir, m.m * l);   // through its middle, exactly this much; the player's throw from here on
    if (g_lines < 200) {
        ++g_lines;
        LOG("[BAT] BATTED by the %s hand's swing at %.1f m/s (%.2f kg): a prop '%s' %p (%.1f kg), %.2f m from the weapon at %.0f%% of it -> leaves at %.1f m/s (%.1f %.1f %.1f), asked %d ways%s%s%s%s",
            h ? "LEFT" : "RIGHT", m.mps, w.kg, p.mesh, p.obj, m.kg, m.d, m.t * 100.0f, mps, out.x, out.y, out.z, asked, said, whole[0] ? " | it did not break: " : "", whole,
            ok ? "" : " *** REFUSED ***");
    }
    return ok;
}
}  // namespace

void PropBatNone(int hand)
{
    if (hand < 0 || hand > 1) { return; }
    g_h[hand].at = 0;
    g_h[hand].own = nullptr;
    if (g_h[hand].t.o) { Flush(hand); }
}
bool PropBatOwns(const void* obj)
{
    const ULONGLONG now = GetTickCount64();
    for (const SwingOf& g : g_h) { if (obj && g.own == obj && now - g.ownMs < kOwnMs) { return true; } }
    return false;
}

bool PropBatStep(unsigned long long player, int hand, const WeaponTool& w)
{
    if (hand < 0 || hand > 1) { return false; }
    SwingOf& g = g_h[hand];
    const ULONGLONG now = GetTickCount64();
    if (g.t.o && now - g.t.last > 300) { Flush(hand); }
    const batmag::Line was = g.was, line = { ToV(w.a), ToV(w.b) };
    const bool ran = g.at && now - g.at < 100 && w.dt > 0.0f && w.dt < 0.1f;
    g.was = line;
    g.at = now;
    const bool justHit = g.hit && g.own && now - g.ownMs < kOwnMs;
    if (!justHit) { g.own = nullptr; g.hit = false; }
    const float tip = batmag::Len(ToV(w.vb));
    if (!PropBatting || !player || !ran || tip < batmag::kSwingMps || WeaponBats(hand) != 1) { return justHit; }
    const V3 mid = batmag::Mul(batmag::Add(line.hand, line.tip), 0.5f);
    const float m3[3] = { mid.x, mid.y, mid.z };
    PropHit hits[16];
    const int n = PropIndexNear(m3, 0.5f * batmag::Len(batmag::Sub(line.tip, line.hand)) + 1.0f, propidx::kRunning, hits, 16);
    bool coming = false;
    for (int i = 0; i < n; ++i) {
        const PropHit& p = hits[i];
        if (!p.obj || (p.kind & propidx::kWeapon) || p.anchored || !p.movable || (justHit && p.obj == g.own) || BodyGrabIsAi(p.obj) ||
            FistSwapLiveObject(reinterpret_cast<uintptr_t>(p.obj)) || PhysWorldHoldingObject(p.obj) || HoldTaken(p.obj) || StabStickHolds(p.obj) || PropStabLodgedIn(hand, p.obj)) { continue; }
        Met m;
        const char* why = "?";
        char det[160] = "";
        const int b = Meets(player, p, was, line, w, w.dt, &m, &why, det, sizeof(det));
        if (b > 0) {
            char mesh[48];
            strncpy_s(mesh, p.mesh ? p.mesh : "?", _TRUNCATE);
            const bool ok = Bat(player, hand, p, m, w);
            if (g.t.o == p.obj) { g.t = Try{}; }
            if (!ok) { continue; }
            g.own = p.obj;
            g.ownMs = now;
            g.hit = true;
            PulseController(hand ? kLeftHand : kRightHand, 1.0f, 70);
            return true;                     // one swing, one prop
        }
        if (b < 0 && !g.hit) { g.own = p.obj; g.ownMs = now; coming = true; }
        // why not: only of what moves; what lies about is no toss
        if (batmag::At(ToV(p.closest), line).d <= 1.0f && batmag::Len(m.v) > 0.5f) {
            if (g.t.o && g.t.o != p.obj && now - g.t.last > 300) { Flush(hand); }
            if (!g.t.o) { g.t.o = p.obj; strncpy_s(g.t.mesh, p.mesh ? p.mesh : "?", _TRUNCATE); }
            if (g.t.o == p.obj) {
                g.t.last = now;
                g.t.kg = m.kg;
                g.t.tip = std::fmax(g.t.tip, tip);
                if (m.d <= g.t.bestD) { g.t.bestD = m.d; g.t.why = why; strncpy_s(g.t.det, det, _TRUNCATE); }
            }
        }
    }
    return justHit || coming;
}

}  // namespace dlvr

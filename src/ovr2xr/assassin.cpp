// assassin.cpp - see assassin.h.
#include "assassin.h"
#include "assassin_logic.h"
#include "weaponbody_logic.h"   // wbody::SegSeg; before windows.h (its near / far)

#include <windows.h>
#include <cmath>
#include <cstring>

#include "boneblend.h"     // HeldItemElementWorld, ItemMeshName
#include "controllers.h"   // PulseController
#include "handcoll.h"      // HandCollisionEnemyBodies, HandCollisionWorldPos
#include "headwear.h"      // HeadBucketOn, HeadBucketLine - round 25
#include "physdmg.h"       // PhysDmgMeshSharp, PhysDmgForget
#include "pushgrab.h"      // TakedownByHand, PushGrabHeldCan
#include "stabstick.h"     // StabStickLodged
#include "takedown.h"
#include "twohand_logic.h" // twohand::NormMesh
#include "weaponbody.h"    // WeaponBodyTool
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {
namespace {

using assassin::May;
using assassin::Place;
using assassin::Say;

constexpr float kAskM = 1.6f;                    // a weapon this near to a place that kills: he is asked about. A swing of 8 m/s needs 0.2 s for it
constexpr ULONGLONG kLookMs = 30, kAskMs = 60;   // TakedownCheck itself looks again after 50 ms

assassin::Watch g_watch;
assassin::Cue g_cue[2], g_noCue[2];   // the second: AS1, one log line for an approach that gets no cue
bool g_two[2] = {};                   // EX1: what this hand holds needs both hands
struct Blade { ULONGLONG at = 0; int sharp = -1; } g_blade[2];

const char* Side(int h) { return h ? "LEFT" : "RIGHT"; }

// the weapon as a line, as it is drawn
bool Line(int h, float a[3], float b[3])
{
    WeaponTool t{};
    if (WeaponBodyTool(h, &t)) {
        for (int k = 0; k < 3; ++k) { a[k] = t.a[k]; b[k] = t.b[k]; }
    } else {   // no shape of its own: the hand and the game's own tip
        float H[12], T[12];
        uintptr_t md = 0;
        int el = -1;
        const char* why = "?";
        if (!RigDrawnHolderRead(h, H) || !HeldItemElementWorld(h, "DTrailStart1", T, &md, &el, &why)) { return false; }
        for (int k = 0; k < 3; ++k) { a[k] = H[4 * k + 3]; b[k] = T[4 * k + 3]; }
    }
    return std::isfinite(a[0] + a[1] + a[2] + b[0] + b[1] + b[2]);
}
// 1 = it has an edge or a point, 0 = blunt only, -1 = not known
int Sharp(int h, ULONGLONG now)
{
    Blade& s = g_blade[h];
    if (s.at && now - s.at < 500) { return s.sharp; }
    s.at = now;
    s.sharp = -1;
    float M[12];
    uintptr_t md = 0;
    int el = -1;
    const char* why = "?";
    char raw[96] = {}, nm[96] = {};
    if ((HeldItemElementWorld(h, "Holder", M, &md, &el, &why) || HeldItemElementWorld(h, "holder_0", M, &md, &el, &why)) && md && ItemMeshName(md, raw, sizeof(raw)) &&
        twohand::NormMesh(raw, nm, sizeof(nm))) { s.sharp = PhysDmgMeshSharp(nm); }
    return s.sharp;
}
int Bodies(const EnemyBody** out)
{
    static EnemyBody s_e[20];
    *out = s_e;
    return HandCollisionEnemyBodies(s_e, 20);
}

// May he be taken by THIS hand now? *held = the other hand has him by the head or the shoulders: that stands as long as it holds
May MayOf(int hand, void* ai, int id, ULONGLONG now, bool* held)
{
    const int h = PushGrabHeldCan(1 - hand, ai);
    *held = h != 0;
    return h ? static_cast<May>(h) : assassin::Open(g_watch.Of(ai, id, now), false, g_two[hand] || TakedownParryOpen(ai, id));   // PE1: a parry is earned: any melee weapon, nobody has to hold him
}

bool Kill(May may, int hand, uintptr_t player, void* ai, int id, const char* mesh, const char* bone, const float at[3], const float blow[3])
{
    const char* why = "?";
    const int r = TakedownKill(static_cast<int>(may), hand, ai, reinterpret_cast<void*>(player), mesh, bone, at, blow, &why);
    g_watch.Spoil(ai, id, GetTickCount64());
    if (r > 0) { PhysDmgForget(ai, id); }   // the same blow's ordinary damage still waits
    static unsigned s_n = 0;
    if (s_n++ < 200) {
        LOG("[ASSASSIN] %s hand: %s into %s of enemy %p id %d -> %s (%s)", Side(hand), mesh, bone, ai, id, r == 2 ? "DEAD" : r == 1 ? "*** SENT, NOT DEAD YET ***" : "*** NO KILL ***", why);
    }
    return r > 0;
}
// One line for each attempt that did not become one, with the reason (AS1). In a fight he knows of the player: of those only a few, and only blows that would have killed
void SayNo(int hand, uintptr_t player, void* ai, int id, const char* mesh, const char* bone, const char* what, Say s, bool wouldKill, float mps, float joule)
{
    static unsigned s_no = 0, s_fight = 0;
    char why[400] = "";
    if (s == Say::CannotBeTaken) {
        const bool fight = TakedownWhy(ai, reinterpret_cast<void*>(player), why, static_cast<int>(sizeof(why)));
        if (fight && (!wouldKill || s_fight++ >= 60)) { return; }
    }
    if (s_no++ >= 300) { return; }
    LOG("[ASSASSIN] %s hand: %s, a %s on %s of enemy %p id %d (%.1f m/s, %.0f J): the ordinary hit - %s%s%s", Side(hand), mesh, what, bone, ai, id, static_cast<double>(mps),
        static_cast<double>(joule), assassin::Name(s), why[0] ? ": " : "", why);
}

}  // namespace

void AssassinTick(uintptr_t player, const bool handEmpty[2], const int heldType[2])
{
    static ULONGLONG s_look = 0, s_ask = 0;
    const ULONGLONG now = GetTickCount64();
    if (!TakedownByHand || !player || now - s_look < kLookMs) { return; }
    s_look = now;
    const bool ask = now - s_ask >= kAskMs;
    float a[2][3], b[2][3];
    bool on[2], any = false;
    for (int h = 0; h < 2; ++h) {
        g_two[h] = !handEmpty[h] && assassin::TwoHanded(heldType[h]);
        if (handEmpty[h]) {   // EX1: an open hand near a head he can be taken by gets the cue as well (a grip there holds it)
            on[h] = !PushGrabHandActive(1 - h) && HandCollisionArmTip(h, a[h]);
            for (int k = 0; k < 3; ++k) { b[h][k] = a[h][k]; }
        } else {
            on[h] = heldType[h] >= 11 && heldType[h] <= 17 && !StabStickLodged(h) && Line(h, a[h], b[h]);
        }
        any = any || on[h];
    }
    const EnemyBody* e = nullptr;
    const int n = any ? Bodies(&e) : 0;
    for (int h = 0; h < 2; ++h) {
        int near_ = -1;
        float gap = 99.0f;
        const int sharp = !on[h] || n <= 0 ? -1 : handEmpty[h] ? 0 : Sharp(h, now);   // an open hand: the head only, as a blunt one
        for (int i = 0; on[h] && i < n; ++i) {
            float g = 99.0f;
            const bool bucket = HeadBucketOn(e[i].ai, nullptr);   // no cue for a head in a bucket: only his neck and back are open
            for (int k = 0; k < e[i].n; ++k) {
                const Place p = assassin::PlaceOf(HandCollisionBoneName(e[i].bone[k]));
                if (p == Place::Other || (sharp == 0 && p != Place::Head) || (bucket && p == Place::Head)) { continue; }
                float c1[3], c2[3];
                g = std::fmin(g, wbody::SegSeg(a[h], b[h], e[i].a[k], e[i].b[k], c1, c2) - e[i].r[k]);
            }
            if (g > kAskM) { continue; }
            if (ask) { g_watch.Note(e[i].ai, e[i].id, static_cast<May>(TakedownCheck(e[i].ai, reinterpret_cast<void*>(player))), now); s_ask = now; }
            if (g < gap) { gap = g; near_ = i; }
        }
        if (near_ >= 0 && !handEmpty[h] && g_noCue[h].Update(e[near_].id, May::Assassinate, gap, now) && g_noCue[h].second && g_watch.Of(e[near_].ai, e[near_].id, now) == May::None) {
            char why[400];
            static unsigned s_n = 0;
            if (!TakedownWhy(e[near_].ai, reinterpret_cast<void*>(player), why, static_cast<int>(sizeof(why))) && s_n++ < 150) {
                LOG("[ASSASSIN] NO CUE %s hand: enemy %p id %d, the weapon is %.2f m from the place - %s", Side(h), e[near_].ai, e[near_].id, static_cast<double>(gap), why);
            }
        }
        const May may = near_ >= 0 ? g_watch.Of(e[near_].ai, e[near_].id, now) : May::None;
        const bool second = g_cue[h].second != 0;
        if (g_cue[h].Update(near_ >= 0 ? e[near_].id : -1, may, gap, now)) {
            PulseController(h ? kLeftHand : kRightHand, assassin::kCueAmp, assassin::kCuePulseMs);
            static unsigned s_cues = 0;
            if ((!second || g_cue[h].second) && s_cues++ < 200) {
                LOG("[ASSASSIN] CUE %s hand: enemy %p id %d can be taken (%s), the weapon is %.2f m from the place%s", Side(h), e[near_].ai, e[near_].id, takedown::CanName(may),
                    static_cast<double>(gap), handEmpty[h] ? " (an open hand: take the head)" : sharp == 0 ? " (blunt: the head only)" : "");
            }
        }
    }
}

bool AssassinStab(int hand, uintptr_t player, void* ai, int id, const char* mesh, const char* bone, const float at[3], const float outW[3])
{
    if (!TakedownByHand || hand < 0 || hand > 1 || !player || !ai) { return false; }
    const ULONGLONG now = GetTickCount64();
    float me[3], him[3];
    const bool from = HandCollisionWorldPos(reinterpret_cast<void*>(player), me) && HandCollisionWorldPos(ai, him) && assassin::FromNear(outW, him, me);
    bool held = false;
    const May may = MayOf(hand, ai, id, now, &held);
    const Place p = assassin::PlaceOf(bone);
    const Say s = assassin::Stab(may, p, from || held);
    if (s != Say::Kill) {
        SayNo(hand, player, ai, id, mesh, bone, "stab", s, p != Place::Other && from, 0.0f, 0.0f);
        g_watch.Spoil(ai, id, now);
        return false;
    }
    const float blow[3] = { -outW[0], -outW[1], -outW[2] };
    return Kill(may, hand, player, ai, id, mesh, bone, at, blow);
}

bool AssassinBlow(int hand, uintptr_t player, void* ai, int id, const char* mesh, int bone, bool blunt, bool hurts, const float at[3], const float way[3], float mps, float joule)
{
    if (!TakedownByHand || hand < 0 || hand > 1 || !player || !ai) { return false; }
    const ULONGLONG now = GetTickCount64();
    const char* const name = HandCollisionBoneName(bone);
    if (blunt || hurts) {   // hurts without blunt: an edge
        bool held = false;
        const May may = MayOf(hand, ai, id, now, &held);
        const Place p = assassin::PlaceOf(name);
        bool near_ = held;
        const EnemyBody* e = nullptr;
        const int n = p == Place::Head || (!blunt && p == Place::Neck) ? Bodies(&e) : 0;
        float me[3];
        for (int i = 0; i < n; ++i) {
            if (e[i].ai != ai || e[i].id != id) { continue; }
            for (int k = 0; k < e[i].n; ++k) {
                if (e[i].bone[k] != bone) { continue; }
                float mid[3];
                for (int c = 0; c < 3; ++c) { mid[c] = 0.5f * (e[i].a[k][c] + e[i].b[k][c]); }
                near_ = held || (HandCollisionWorldPos(reinterpret_cast<void*>(player), me) && assassin::NearHalf(at, mid, me));
            }
        }
        float a[3], b[3];
        const float l = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
        for (int c = 0; c < 3 && l > 1e-4f; ++c) { a[c] = at[c] - 0.35f * way[c] / l; b[c] = at[c] + 0.15f * way[c] / l; }   // as headshield.cpp asks
        const bool bucket = p == Place::Head && l > 1e-4f && HeadBucketLine(ai, a, b, 0.05f, nullptr);
        const auto judge = [&](May m) { return blunt ? assassin::Blunt(m, p, near_, mps, joule, bucket) : assassin::Edge(m, p, near_, mps, joule, bucket); };
        const Say s = judge(may);
        if (s == Say::Kill && Kill(may, hand, player, ai, id, mesh, name, at, way)) { return true; }
        // an edge that did not kill may still go in (AssassinStab): that one has its own line, so only what a stab cannot be is said here
        if (s != Say::Kill && (blunt || s == Say::Bucket || (s == Say::CannotBeTaken && judge(May::Assassinate) == Say::Kill))) {
            SayNo(hand, player, ai, id, mesh, name, blunt ? "blunt blow" : "cut", s, judge(May::Assassinate) == Say::Kill, mps, joule);
        }
    }
    if (hurts) { g_watch.Hurt(ai, id, now); }
    return false;
}

}  // namespace dlvr

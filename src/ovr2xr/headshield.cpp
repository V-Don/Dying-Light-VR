// headshield.cpp - see headshield.h.
//
// THE GAME'S SIDE, read from OUR gamedll (97046bba), nothing played yet:
//   OnTakeDamage(control, record) = +183C70, slot 17 of the control vtables (object + 0x18) of AI (+1400A10) and HumanAI (+151E360): it only hands the record on to
//   the enemy's modules, returns nothing, and every damage of an enemy goes through it. The record: +08 attacker (the player's is PlayerDI + 0x28), +18 amount,
//   +1C force, +20 point, +2C direction, +38 mesh element, +3C type. The game itself moves an element to the torso so: +2FCE20, GetMeshElemFromBoneID(8).
//   PlayerDI::OnBulletHit(iface, bullet) = +BC4BB0, slot 3 of the vtables at object + 0x920 (PlayerDI +1701CC0, TutorialPlayerDI +1714968). The bullet: +120 the
//   control it hit, +14C where, +158 its way, +188 the item it came from (vfunc +1C0 = the item type). It deals its damage before it returns.
// Both are vtable slots, swapped only when they hold exactly these functions. Bullets may be stepped off the game thread: the hooks read a copy of the buckets (a
// lock), and what they saw is told on the game thread.
#include "headshield.h"
#include "headshield_logic.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "assassin_logic.h" // SideCanBeTaken
#include "bodygrab.h"      // BodyGrabAisNear, BodyGrabObjectAlive / Id
#include "controllers.h"   // GetControllerTrigger
#include "fistswap.h"      // FistSwapHeldItem, FistSwapItemName
#include "headwear.h"      // HeadBucket*
#include "lidhand.h"       // LidObjWorld
#include "physdmg.h"       // PhysDmgStrikeSurface
#include "playerbody.h"    // SolidsOf
#include "propsound.h"     // PropSoundAt
#include "propsound_pick.h"
#include "pushgrab.h"      // PushGrabStagger
#include "solids_logic.h"
#include "../common/buildrva.h"
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {
namespace {

using headshield::Do;
using headshield::Gun;

constexpr int kMax = 8;                       // as headwear.cpp's list
constexpr float kLookM = 40.0f;
constexpr ULONGLONG kLookMs = 250, kStaleMs = 500;
constexpr size_t kControl = 0x18, kAttacker = 0x28;
constexpr int kRaySolid = 8;                  // COFlags: a shot's ray meets it

// ---- what the hooks read ----
struct Copy { void* ai = nullptr; uintptr_t bucket = 0; bool wicker = false; int n = 0; pbody::Solid s[pbody::kSolidsMax]; };
struct Shared {
    Copy c[kMax];
    int n = 0;
    uintptr_t player = 0;
    float me[3] = {};
    Gun shot = Gun::None;
    ULONGLONG at = 0;
} g_sh;
SRWLOCK g_lock = SRWLOCK_INIT;
volatile LONG g_any = 0;

enum class Saw { Shot, Blow, Arrow, Blast };
struct Event { Saw saw = Saw::Shot; void* ai = nullptr; float at[3] = {}, dir[3] = {}, amount = 0.0f; int type = 0, by = 0; bool native = false, known = false; };
Event g_ev[24];                               // under g_lock
int g_nEv = 0;

struct { void* ai = nullptr; bool bucket = false; int surface = -1; ULONGLONG at = 0; } g_swing;   // game thread: the melee hit call runs inside it
void* volatile g_softAi = nullptr;
volatile ULONGLONG g_softAt = 0;

// ---- the game's side ----
using DamageFn = void(__fastcall*)(uintptr_t control, uintptr_t record);
using BulletFn = uintptr_t(__fastcall*)(uintptr_t iface, uintptr_t bullet);
using BoneOfFn = unsigned char(__fastcall*)(const void* model, int elem);
using ElemOfFn = int(__fastcall*)(const void* model, int bone);
using GetFlagsFn = int(__fastcall*)(const void* control);
using FlagFn = void(__fastcall*)(void* control, int flag);
DamageFn g_damage = nullptr;                  // +183C70, for both classes
BulletFn g_bullet = nullptr;                  // +BC4BB0, for both classes
BoneOfFn g_boneOf = nullptr;
ElemOfFn g_elemOf = nullptr;
GetFlagsFn g_getFlags = nullptr;
FlagFn g_setFlag = nullptr, g_clearFlag = nullptr;
thread_local Gun t_bullet = Gun::None;        // the bullet whose hit is being told on this thread

template <class T> T& Ref(uintptr_t at, size_t off) { return *reinterpret_cast<T*>(at + off); }

const Copy* Find(const void* ai) { for (int i = 0; i < g_sh.n; ++i) { if (g_sh.c[i].ai == ai) { return &g_sh.c[i]; } } return nullptr; }   // under g_lock
void Put(const Event& e) { if (g_nEv < 24) { g_ev[g_nEv++] = e; } }                                                                         // under g_lock
bool Meets(const Copy& c, const float a[3], const float b[3])
{
    pbody::V3 at, n;
    float through = 0.0f;
    return solids::Line(c.s, c.n, { a[0], a[1], a[2] }, { b[0], b[1], b[2] }, &at, &n, &through);
}
bool HeadElem(uintptr_t ai, int elem)
{
    if (elem < 0 || !g_boneOf) { return false; }
    return reinterpret_cast<bool(__fastcall*)(uintptr_t, int)>(Ref<uintptr_t>(Ref<uintptr_t>(ai, 0), 0x948))(ai, g_boneOf(reinterpret_cast<const void*>(ai), elem));
}

struct Plan { Do what = Do::Pass; int elem = -1; float share = 1.0f; };
// What this record is to be. Holds g_lock shared while it reads the copy, alone while it tells.
Plan Decide(uintptr_t control, uintptr_t r)
{
    Plan p;
    Event e;
    const uintptr_t ai = control - kControl;
    e.ai = reinterpret_cast<void*>(ai);
    AcquireSRWLockShared(&g_lock);
    __try {
        const Copy* c = Find(e.ai);
        const uintptr_t player = g_sh.player;
        if (c && player && GetTickCount64() - g_sh.at < kStaleMs && Ref<uintptr_t>(r, 0x08) == player + kAttacker) {
            const int type = Ref<int>(r, 0x3C), elem = Ref<int>(r, 0x38);
            const bool melee = headshield::IsBlow(type);
            const bool mine = melee && g_swing.ai == e.ai && GetTickCount64() - g_swing.at < 50;
            const bool head = (melee || type == headshield::kBullet || type == headshield::kArrow) && HeadElem(ai, elem);
            for (int k = 0; k < 3; ++k) { e.at[k] = Ref<float>(r, 0x20 + 4 * k); e.dir[k] = Ref<float>(r, 0x2C + 4 * k); }
            float a[3], b[3];
            const bool line = head && !melee && headshield::ShotLine(e.at, e.dir, g_sh.me, a, b) && Meets(*c, a, b);
            const Gun shot = c->wicker || t_bullet == Gun::Through ? Gun::Through : g_sh.shot;   // HD1: a basket stops no bullet
            const Do what = headshield::Judge(type, head, mine && g_swing.bucket, line, shot);
            const int torso = what == Do::Soft && g_elemOf ? g_elemOf(reinterpret_cast<const void*>(ai), 8) : -1;
            e.type = type;
            e.amount = Ref<float>(r, 0x18);
            if (what == Do::Stop) { e.saw = Saw::Shot; p.what = what; }
            else if (what == Do::Pin) { e.saw = Saw::Arrow; p.what = what; }
            else if (what == Do::Soft && torso >= 0) {
                const bool body = mine && !g_swing.bucket;   // our own contact was on the body, only the game's line says head: the whole blow, on the body
                p.what = what;
                p.elem = torso;
                p.share = body ? 1.0f : headshield::kShare;
                e.saw = Saw::Blow;
                e.known = !body;
                e.by = headshield::StrikerOf(mine ? g_swing.surface : -1, type == headshield::kCut, type >= headshield::kPunch1 && type != headshield::kBlunt);
            } else if (type == headshield::kBlast) { e.saw = Saw::Blast; e.known = true; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { p = Plan{}; e.known = false; }
    ReleaseSRWLockShared(&g_lock);
    if (p.what == Do::Stop || p.what == Do::Pin || e.known) {
        AcquireSRWLockExclusive(&g_lock);
        Put(e);
        ReleaseSRWLockExclusive(&g_lock);
    }
    return p;
}
void __fastcall OnTakeDamage(uintptr_t control, uintptr_t r)
{
    if (!g_any || !r) { g_damage(control, r); return; }
    const Plan p = Decide(control, r);
    if (p.what == Do::Stop) { return; }
    if (p.what != Do::Soft) { g_damage(control, r); return; }
    const int elem = Ref<int>(r, 0x38);
    const float amount = Ref<float>(r, 0x18);
    Ref<int>(r, 0x38) = p.elem;
    Ref<float>(r, 0x18) = amount * p.share;    // the force stays: the push is the game's own
    if (p.share < 1.0f) { g_softAi = reinterpret_cast<void*>(control - kControl); g_softAt = GetTickCount64(); }
    g_damage(control, r);
    Ref<int>(r, 0x38) = elem;
    Ref<float>(r, 0x18) = amount;
}

// What the bullet came from; and did it stop at the bucket itself?
Gun BulletSeen(uintptr_t bullet)
{
    Gun gun = Gun::None;
    AcquireSRWLockExclusive(&g_lock);
    __try {
        const uintptr_t desc = Ref<uintptr_t>(bullet, 0x188);
        if (desc) { gun = headshield::GunOf(reinterpret_cast<int(__fastcall*)(uintptr_t)>(Ref<uintptr_t>(Ref<uintptr_t>(desc, 0), 0x1C0))(desc), nullptr); }
        const uintptr_t hit = Ref<uintptr_t>(bullet, 0x120);
        for (int i = 0; i < g_sh.n && hit; ++i) {
            if (g_sh.c[i].bucket != hit) { continue; }
            Event e;
            e.saw = Saw::Shot;
            e.ai = g_sh.c[i].ai;
            e.native = true;
            for (int k = 0; k < 3; ++k) { e.at[k] = Ref<float>(bullet, 0x14C + 4 * k); e.dir[k] = Ref<float>(bullet, 0x158 + 4 * k); }
            Put(e);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { gun = Gun::None; }
    ReleaseSRWLockExclusive(&g_lock);
    return gun;
}
uintptr_t __fastcall OnBulletHit(uintptr_t iface, uintptr_t bullet)
{
    if (!g_any || !bullet) { return g_bullet(iface, bullet); }
    const Gun was = t_bullet;
    t_bullet = BulletSeen(bullet);
    const uintptr_t r = g_bullet(iface, bullet);
    t_bullet = was;
    return r;
}

const char* Swap(uintptr_t gd, uintptr_t vt, int slot, uintptr_t want, void* hook)
{
    void** const at = reinterpret_cast<void**>(gd + vt + 8 * slot);
    if (reinterpret_cast<uintptr_t>(*at) != gd + want) { return "the slot does not hold the function that was read"; }
    DWORD old = 0;
    if (!VirtualProtect(at, sizeof(void*), PAGE_READWRITE, &old)) { return "the slot could not be written"; }
    InterlockedExchangePointer(at, hook);
    VirtualProtect(at, sizeof(void*), old, &old);
    return nullptr;
}
void Install()
{
    static bool s_done = false;
    if (s_done) { return; }
    s_done = true;
    HMODULE en = GetModuleHandleA("engine_x64_rwdi.dll");
    const uintptr_t gd = reinterpret_cast<uintptr_t>(GetModuleHandleA("gamedll_x64_rwdi.dll"));
    auto get = [&](const char* n) { return en ? GetProcAddress(en, n) : nullptr; };
    g_boneOf = reinterpret_cast<BoneOfFn>(get("?GetBoneIDFromMeshElem@IModelObject@@QEBAEH@Z"));
    g_elemOf = reinterpret_cast<ElemOfFn>(get("?GetMeshElemFromBoneID@IModelObject@@QEBAHE@Z"));
    g_getFlags = reinterpret_cast<GetFlagsFn>(get("?GetFlags@IControlObject@@QEBA?AW4TYPE@COFlags@@XZ"));
    g_setFlag = reinterpret_cast<FlagFn>(get("?SetFlag@IControlObject@@QEAAXW4TYPE@COFlags@@@Z"));
    g_clearFlag = reinterpret_cast<FlagFn>(get("?ClearFlag@IControlObject@@QEAAXW4TYPE@COFlags@@@Z"));
    const char *d1 = "-", *d2 = "-", *b1 = "-", *b2 = "-";
    if (!gd || buildrva::ModuleBuild(buildrva::kGamedll) != buildrva::kSteam) { d1 = d2 = b1 = b2 = "another build of the game"; }
    else if (!g_boneOf || !g_elemOf) { d1 = d2 = b1 = b2 = "the engine's bone calls are missing"; }
    else {
        g_damage = reinterpret_cast<DamageFn>(gd + 0x183C70);   // valid before a slot goes live
        g_bullet = reinterpret_cast<BulletFn>(gd + 0xBC4BB0);
        d1 = Swap(gd, 0x1400A10, 17, 0x183C70, reinterpret_cast<void*>(&OnTakeDamage));
        d2 = Swap(gd, 0x151E360, 17, 0x183C70, reinterpret_cast<void*>(&OnTakeDamage));
        b1 = Swap(gd, 0x1701CC0, 3, 0xBC4BB0, reinterpret_cast<void*>(&OnBulletHit));
        b2 = Swap(gd, 0x1714968, 3, 0xBC4BB0, reinterpret_cast<void*>(&OnBulletHit));
    }
    LOG("[BUCKET] the first bucket is on a head | damage of a zombie: %s, of a human: %s | the player's bullet: %s, in the tutorial: %s | ray flag calls: %s", d1 ? d1 : "HOOKED", d2 ? d2 : "HOOKED",
        b1 ? b1 : "HOOKED", b2 ? b2 : "HOOKED", g_getFlags && g_setFlag && g_clearFlag ? "ok" : "MISSING");
}

// ---- the game thread ----
struct Known {
    void* ai = nullptr;
    HeadBucket b;
    bool flagged = false, had = false, cleared = false;   // the bucket's ray flag: looked at, was on, we took it off
    int side = -2;
    headshield::Once once;
    headshield::PinWait pin;
} g_k[kMax];
headshield::Ray g_ray;
propsound::PickState g_last;
unsigned g_lines = 0;
bool Say() { return g_lines < 300 ? (++g_lines, true) : false; }
unsigned Roll()
{
    static unsigned s = 2463534242u;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s >> 3;
}

Known* KnownOf(const void* ai) { for (Known& k : g_k) { if (k.ai == ai && ai) { return &k; } } return nullptr; }
Known* Learn(void* ai, const HeadBucket& b)
{
    Known* k = KnownOf(ai);
    if (!k) { for (Known& x : g_k) { if (!x.ai) { k = &x; break; } } if (!k) { return nullptr; } *k = Known{}; k->ai = ai; }
    k->b = b;
    return k;
}
int Flags(void* obj) { __try { return g_getFlags(static_cast<char*>(obj) + kControl); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
bool Flag(FlagFn fn, void* obj) { __try { fn(static_cast<char*>(obj) + kControl, kRaySolid); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
void RayTick(Known& k, bool solid)
{
    if (!g_getFlags || !g_setFlag || !g_clearFlag) { return; }
    if (!k.flagged) {
        const int f = Flags(k.b.obj);
        k.flagged = true;
        k.had = f != -1 && (f & kRaySolid) != 0;
        if (Say()) { LOG("[BUCKET] %s on the head of %p: flags %X, a shot's ray %s", k.b.mesh, k.ai, f, k.had ? "meets it" : "does NOT meet it (the shot is stopped at the head's own hit)"); }
    }
    if (k.had && k.cleared == solid) { if (Flag(solid ? g_setFlag : g_clearFlag, k.b.obj)) { k.cleared = !solid; } }
}
// BS4: is he on a side the game's takedown accepts? Log only: once a bucket, it changes only if the game changes his side
void SideTick(Known& k)
{
    int m = -1;
    __try { m = *reinterpret_cast<const int*>(static_cast<const char*>(k.ai) + 0x140); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (m == k.side) { return; }
    static unsigned s_n = 0;
    if (s_n++ < 200) { LOG("[BUCKET] the side of %p under its bucket: %d, the game's takedown %s", k.ai, m, assassin::SideCanBeTaken(m) ? "ACCEPTS that side" : "REFUSES that side (it asks for 3, 4, 7 or 8)"); }
    k.side = m;
}
void Drop(Known& k)
{
    if (k.cleared && g_setFlag && BodyGrabObjectAlive(k.b.obj, k.b.id)) { Flag(g_setFlag, k.b.obj); }
    k = Known{};
}

const char* ByName(int by) { return by == headshield::kByWood ? "wood" : by == headshield::kByBlade ? "a blade" : by == headshield::kByFist ? "a fist" : by == propsound::kByBullet ? "a bullet" : "metal"; }
// The bucket's sound, and with it what struck it. Returns the bucket's sample for the log.
const char* Ring(uintptr_t player, const HeadBucket& b, int by, const char* mesh, float mps, float kg, const float at[3], const char** why)
{
    void* const pl = reinterpret_cast<void*>(player);
    propsound::Pick a{}, w{};
    *why = "too soft to hear";
    const bool has = propsound::PropStrikePick(b.mesh, by, mps, Roll(), &a, &g_last);
    if (has) { PropSoundAt(pl, a.name, at, a.vol, a.pitch, a.minM, why); }
    if (mesh && mesh[0] && propsound::PropSoundPick(mesh, propsound::kWorld, mps, kg, Roll(), &w, &g_last)) { PropSoundAt(pl, w.name, at, 0.6f * w.vol, w.pitch, w.minM, nullptr); }
    return has ? a.name : "-";
}

void Told(uintptr_t player, const Event& e, ULONGLONG now)
{
    Known* k = KnownOf(e.ai);
    if (!k) { return; }
    const char* why = "?";
    float a[3], b[3], way[3] = {};
    if (headshield::ShotLine(e.at, e.dir, g_sh.me, a, b)) { for (int i = 0; i < 3; ++i) { way[i] = (b[i] - a[i]) / 1.75f; } }
    if (e.saw == Saw::Arrow) { k->pin.Arrow(now); return; }
    if (e.saw == Saw::Blast) { k->pin.Blast(); return; }
    if (e.saw == Saw::Shot) {
        HeadBucketStruck(e.ai, e.at, way, 2.0f);
        const char* s = Ring(player, k->b, propsound::kByBullet, nullptr, propsound::kFullMps, 0.0f, e.at, &why);
        if (Say()) { LOG("[BUCKET] a SHOT was STOPPED by %s on %p (%s; it would have dealt %.0f) | \"%s\" (%s)", k->b.mesh, e.ai, e.native ? "it met the bucket" : "it met the head behind it", e.amount, s, why); }
        return;
    }
    // the game's own blow. When it was our contact's too, that one has rung already
    if (!k->once.Take(now)) { return; }
    HeadBucketStruck(e.ai, e.at, way, 6.0f);
    const char* s = Ring(player, k->b, e.by, nullptr, 7.0f, 1.0f, e.at, &why);
    if (Say()) { LOG("[BUCKET] the game's own blow (damage type %d) on the head of %p struck %s: %.0f -> %.0f, its push is whole | by %s: \"%s\" (%s)", e.type, e.ai, k->b.mesh, e.amount, e.amount * headshield::kShare, ByName(e.by), s, why); }
}
}  // namespace

float HeadShieldShare() { return headshield::kShare; }
void HeadShieldSwing(void* ai, bool bucket, const char* mesh)
{
    if (!g_any) { return; }
    g_swing.surface = mesh ? PhysDmgStrikeSurface(mesh) : -1;
    g_swing.bucket = bucket;
    g_swing.at = GetTickCount64();
    g_swing.ai = ai;
}
void HeadShieldSwingEnd() { g_swing.ai = nullptr; }
bool HeadShieldSoftened(const void* ai) { return g_softAi == ai && ai && GetTickCount64() - g_softAt < 30; }

bool HeadShieldBlow(uintptr_t player, void* ai, const char* bone, const float at[3], const float way[3], const HeadBlow& w)
{
    HeadBucket b;
    if (!ai || !headshield::IsHead(bone) || !HeadBucketOn(ai, &b)) { return false; }
    const float l = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    if (!(l > 1e-4f)) { return false; }
    float from[3], to[3], dir[3];
    for (int k = 0; k < 3; ++k) { dir[k] = way[k] / l; from[k] = at[k] - 0.35f * dir[k]; to[k] = at[k] + 0.15f * dir[k]; }   // the head's hit ball is fatter than a bucket, or thinner
    HeadBucketHit h;
    if (!HeadBucketLine(ai, from, to, 0.05f, &h)) { return false; }   // from below, through the open rim
    const ULONGLONG now = GetTickCount64();
    Known* const k = Learn(ai, b);
    if (!(w.mps >= propsound::kMinHitMps) || (k && !k->once.Take(now))) { return true; }
    HeadBucketStruck(ai, h.at, dir, w.mps * w.kg);
    const int by = headshield::StrikerOf(w.mesh ? PhysDmgStrikeSurface(w.mesh) : -1, w.sharp, w.fist);
    const char *why = "?", *sw = "no";
    const char* const s = Ring(player, b, by, w.fist ? nullptr : w.mesh, w.mps, w.kg, h.at, &why);
    if (w.push && headshield::Pushes(w.mps, w.kg) && BodyGrabAiDead(ai) == 0) {
        float origin[3];
        for (int c = 0; c < 3; ++c) { origin[c] = h.at[c] - 10.0f * dir[c]; }
        PushGrabStagger(ai, reinterpret_cast<void*>(player), origin, &sw);
    }
    if (Say()) {
        LOG("[BUCKET] %s STRUCK %s on %p at %.1f m/s, %.2f kg: the head is spared, %.0f%% of the damage | by %s: \"%s\" (%s) | push: %s", w.fist ? "a fist" : w.mesh ? w.mesh : "a weapon", b.mesh, ai, w.mps, w.kg,
            headshield::kShare * 100.0f, ByName(by), s, why, sw);
    }
    return true;
}

void HeadShieldTick(uintptr_t player)
{
    static ULONGLONG s_look = 0;
    static uintptr_t s_item[2] = {};
    static char s_name[2][96] = {};
    const ULONGLONG now = GetTickCount64();
    float P[12];
    if (!player || !PropOverHead || !LidObjWorld(reinterpret_cast<void*>(player), P)) {
        if (g_any) {
            InterlockedExchange(&g_any, 0);
            for (Known& k : g_k) { if (k.ai) { Drop(k); } }
            AcquireSRWLockExclusive(&g_lock);
            g_sh.n = g_nEv = 0;
            g_sh.player = 0;
            ReleaseSRWLockExclusive(&g_lock);
        }
        return;
    }
    const float me[3] = { P[3], P[7] + 1.5f, P[11] };
    if (now - s_look >= kLookMs) {
        s_look = now;
        void* ais[48];
        const int n = BodyGrabAisNear(me, kLookM, ais, 48);
        HeadBucket b;
        for (int i = 0; i < n; ++i) { if (ais[i] && HeadBucketOn(ais[i], &b)) { Learn(ais[i], b); } }
    }
    bool any = false;
    for (Known& k : g_k) {
        HeadBucket b;
        if (!k.ai) { continue; }
        if (!HeadBucketOn(k.ai, &b) || b.obj != k.b.obj) { Drop(k); continue; }
        k.b = b;
        any = true;
        SideTick(k);
        if (k.pin.Due(now) && HeadBucketPin(k.ai) && Say()) { LOG("[BUCKET] an ARROW went through %s and the head of %p: the bucket is pinned", b.mesh, k.ai); }
    }
    if (!any && !g_any) { return; }
    if (any) { Install(); }

    // what is in the hands
    Gun in[2];
    float pull[2] = {};
    for (int h = 0; h < 2; ++h) {
        int type = -1;
        const uintptr_t item = FistSwapHeldItem(player, h, &type);
        if (item != s_item[h] || !s_name[h][0]) { s_name[h][0] = 0; s_item[h] = item; if (!item || !FistSwapItemName(item, s_name[h], sizeof(s_name[h]))) { s_name[h][0] = 0; } }
        in[h] = item ? headshield::GunOf(type, s_name[h]) : Gun::None;
        GetControllerTrigger(h ? kLeftHand : kRightHand, pull[h]);
    }
    const bool solid = g_ray.Update(in, pull, now);
    for (Known& k : g_k) { if (k.ai) { RayTick(k, solid && !k.b.wicker); } }

    // the copy for the hooks, and what they saw. Built outside the lock: a shot on another thread waits for a copy, not for the engine
    static Shared s_new;
    s_new.n = 0;
    for (const Known& k : g_k) {
        if (!k.ai) { continue; }
        Copy& c = s_new.c[s_new.n];
        c.ai = k.ai;
        c.wicker = k.b.wicker;
        c.bucket = reinterpret_cast<uintptr_t>(k.b.obj) + kControl;
        c.n = SolidsOf(k.b.obj, pbody::Pose{}, c.s, pbody::kSolidsMax);
        if (c.n > 0) { ++s_new.n; }
    }
    s_new.player = player;
    for (int c = 0; c < 3; ++c) { s_new.me[c] = me[c]; }
    s_new.shot = g_ray.shot;
    s_new.at = now;
    Event ev[24];
    AcquireSRWLockExclusive(&g_lock);
    g_sh = s_new;
    const int n = g_nEv;
    for (int i = 0; i < n; ++i) { ev[i] = g_ev[i]; }
    g_nEv = 0;
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedExchange(&g_any, any ? 1 : 0);
    for (int i = 0; i < n; ++i) { Told(player, ev[i], now); }
}

}  // namespace dlvr

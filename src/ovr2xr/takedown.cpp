// takedown.cpp - round 23, B (takedown.h). Who: the game's own test before its takedown (gamedll +BE37E0 through PushGrabUnaware: the skill, the kind, its side, no
// cooldown running, within 50 degrees of the player's own direction). Log only beside it: what the neighbours do after a kill.
// EX1: an execution needs a stunned one (its ConfusionModule), a kind the game finishes from the front (AI +14B9, read in its action chooser +2B9820, where it
// gives action 0x37) and the skill FinisherFrontEnabled.
#include "takedown.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "takedown_logic.h"
#include "bodygrab.h"      // BodyGrabObjectId / ObjectAlive / AiDead / AisNear
#include "cheats.h"        // CheatBlindS
#include "cheats_game.h"   // the guarded reads, the player's skill values
#include "handcoll.h"      // HandCollisionWorldPos
#include "physdmg.h"       // PhysDmgHealth
#include "pushgrab.h"
#include "xray.h"
#include "xray_logic.h"
#include "../common/buildrva.h"
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {
namespace {

namespace cg = ::dlvr::cheatgame;
using takedown::Can;

constexpr size_t kFrontKind = 0x14B9, kConfusionOff = 0xC78, kAlarmOff = 0xC98, kLevelOff = 0x7C;   // TK1: AI -> its alarm -> the level (until then AI +140 was read: that is its SIDE)
constexpr int kFrontSkill = 0x1D80 / 8;   // FinisherFrontEnabled: the value after FinisherBackEnabled (1D70) and FinisherBackHumanEnabled (1D78)
constexpr int kBackSkill = 0x1D70 / 8, kHumanSkill = 0x1D78 / 8;
constexpr ULONGLONG kAskMs = 50, kWatchMs = 5000;

bool Same(uintptr_t at, const void* want, size_t n)
{
    __try { return std::memcmp(reinterpret_cast<const void*>(at), want, n) == 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// The game's own instructions that use these offsets: other bytes there = another build, nothing is read
bool BytesKnown()
{
    static int s_state = 0;
    const uintptr_t gd = cg::GameBase();
    if (s_state || !gd) { return s_state > 0; }
    constexpr unsigned char kind[] = { 0x38, 0x87, 0xB9, 0x14, 0x00, 0x00 },
                            skill[] = { 0x48, 0x8B, 0x81, 0x80, 0x1D, 0x00, 0x00 }, alarm[] = { 0x48, 0x8B, 0x81, 0x98, 0x0C, 0x00, 0x00 }, level[] = { 0x83, 0x78, 0x7C, 0x03 };
    const auto at = [&](uintptr_t rva) { return gd + ::dlvr::buildrva::Gd(rva); };
    s_state = Same(at(0x2B9DCC), kind, sizeof(kind)) && Same(at(0x2B9E06), skill, sizeof(skill)) &&
                      Same(at(0x2D52E6), alarm, sizeof(alarm)) && Same(at(0x2D5300), level, sizeof(level)) ? 1 : -1;
    LOG("[TAKEDOWN] the kind byte and the alarm level: %s", s_state > 0 ? "the game's code reads it where we do" : "REFUSED, other code there: not read");
    return s_state > 0;
}
int Byte(void* ai, size_t off)
{
    unsigned char v = 0;
    return BytesKnown() && cg::ReadU8(reinterpret_cast<uintptr_t>(ai) + off, v) ? v : -1;
}
// The bytes at the crit bonus: mov rax, [rbp+C78] ... ucomiss xmm8, [rax+78]. +4C over 0 = the module sleeps: the game then takes an empty one instead
bool StunKnown()
{
    static int s_state = 0;
    const uintptr_t gd = cg::GameBase();
    if (s_state || !gd) { return s_state > 0; }
    constexpr unsigned char mod[] = { 0x48, 0x8B, 0x85, 0x78, 0x0C, 0x00, 0x00 }, val[] = { 0x44, 0x0F, 0x2E, 0x40, 0x78 };
    s_state = Same(gd + ::dlvr::buildrva::Gd(0xBBC1A2), mod, sizeof(mod)) && Same(gd + ::dlvr::buildrva::Gd(0xBBC1BD), val, sizeof(val)) ? 1 : -1;
    LOG("[TAKEDOWN] stunned (the ConfusionModule): %s", s_state > 0 ? "READY, the game's stun bonus reads it where we do" : "REFUSED, other code there: no executions this launch");
    return s_state > 0;
}
int AlarmLevel(void* ai)
{
    if (!BytesKnown()) { return -1; }
    __try {
        const auto a = *reinterpret_cast<const uintptr_t*>(reinterpret_cast<uintptr_t>(ai) + kAlarmOff);
        const int is = a ? *reinterpret_cast<const int*>(a + kLevelOff) : -1;
        return is >= 0 && is <= takedown::kAlarmHigh ? is : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
bool FrontSkill(void* player)
{
    const float* const v = BytesKnown() ? cg::VarSlot(reinterpret_cast<uintptr_t>(player), kFrontSkill) : nullptr;
    unsigned char b = 0;
    return v && cg::ReadU8(reinterpret_cast<uintptr_t>(v), b) && (b & 1);
}

// ---- AS1: what the game's test looks at, each read as the test reads it (+BE37E0). For the log only: the test itself decides. ----
int Bit(void* player, int idx)
{
    const float* const v = cg::VarSlot(reinterpret_cast<uintptr_t>(player), idx);
    unsigned char b = 0;
    return v && cg::ReadU8(reinterpret_cast<uintptr_t>(v), b) ? b & 1 : -1;
}
void ReadFacts(void* ai, void* player, takedown::Facts* f)
{
    f->skill = Bit(player, kBackSkill);
    f->humanSkill = Bit(player, kHumanSkill);
    f->alarm = AlarmLevel(ai);
    f->blindS = CheatBlindS(ai);
    if (!BytesKnown()) { return; }   // another build: these offsets are not read
    __try {
        const char* const a = static_cast<const char*>(ai);
        const char* const p = static_cast<const char*>(player);
        f->state = *reinterpret_cast<const int*>(a + 0xC24);
        f->side = *reinterpret_cast<const int*>(a + 0x140);
        f->busy = p[0x1224] ? 1 : 0;
        const char* const t = *reinterpret_cast<const char* const*>(p + 0x1380);
        if (t) { f->wait = *reinterpret_cast<const float*>(t + 0x80); }
        const uintptr_t va = *reinterpret_cast<const uintptr_t*>(ai), vp = *reinterpret_cast<const uintptr_t*>(player);
        f->human = (*reinterpret_cast<bool(__fastcall* const*)(void*)>(va + 0x690))(ai) ? 1 : 0;
        using DirFn = const float*(__fastcall*)(void*, float*);
        float ba[4] = {}, bp[4] = {};
        const float* const da = (*reinterpret_cast<const DirFn*>(va + 0xB8))(ai, ba);
        const float* const dp = (*reinterpret_cast<const DirFn*>(vp + 0x748))(player, bp);
        const float l = da && dp ? std::sqrt((da[0] * da[0] + da[2] * da[2]) * (dp[0] * dp[0] + dp[2] * dp[2])) : 0.0f;   // y is up
        if (l > 1e-4f) {
            const float c = (da[0] * dp[0] + da[2] * dp[2]) / l;
            f->deg = std::acos(c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c) * 57.29578f;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// The skill is read afresh at each question, so one unlocked in a running game counts at once: said when it changes
void SkillTick(ULONGLONG now, void* player)
{
    static ULONGLONG s_at = 0;
    static int s_was[3] = { -2, -2, -2 };
    if (!player || now - s_at < 1000) { return; }
    s_at = now;
    const int is[3] = { Bit(player, kBackSkill), Bit(player, kHumanSkill), Bit(player, kFrontSkill) };
    if (is[0] == s_was[0] && is[1] == s_was[1] && is[2] == s_was[2]) { return; }
    const char* const first = s_was[0] == -2 ? "" : " - CHANGED in the running game";
    for (int i = 0; i < 3; ++i) { s_was[i] = is[i]; }
    static unsigned s_lines = 0;
    if (s_lines++ < 40) {
        LOG("[TAKEDOWN] SKILL: from behind %s, on humans %s, from the front %s%s", is[0] > 0 ? "UNLOCKED" : is[0] ? "not readable" : "not unlocked", is[1] > 0 ? "UNLOCKED" : is[1] ? "not readable" : "not unlocked",
            is[2] > 0 ? "UNLOCKED" : is[2] ? "not readable" : "not unlocked", first);
    }
}

// ---- the answer, kept a moment for each enemy ----
struct Kept { void* ai = nullptr; int id = 0; Can can = Can::None, yesCan = Can::None, real = Can::None; ULONGLONG at = 0, yes = 0, realAt = 0; takedown::Facts f; };   // real: what Look said last that was a yes (MZ1)
Kept g_kept[24];   // MZ2: the haze asks about those farther off too
Kept& KeptOf(void* ai, int id)
{
    Kept* to = &g_kept[0];
    for (Kept& k : g_kept) { if (k.ai == ai && k.id == id) { return k; } if (k.at < to->at) { to = &k; } }
    *to = Kept{};
    to->ai = ai;
    to->id = id;
    return *to;
}

// ---- PE1: who was parried ----
struct Parried { void* ai = nullptr; int id = 0; ULONGLONG at = 0; } g_parried[4];
void ParryDone(const void* ai) { for (Parried& p : g_parried) { if (p.ai == ai) { p = Parried{}; } } }

// ---- log only: the game's stun against our own staggers ----
int StunBit(void* ai) { const float v = TakedownStunned(ai); return v < 0.0f ? -1 : v > 0.0f ? 1 : 0; }
struct Watch { void* ai = nullptr; int id = 0; ULONGLONG from = 0, stagger = 0; int b = -1; };   // b = stunned, 1 / 0 / -1
Watch g_watch[8];
unsigned g_stunLines = 0, g_stagLines = 0;
long long Since(const Watch& w, ULONGLONG now) { return w.stagger ? static_cast<long long>(now - w.stagger) : -1LL; }
Watch& WatchOne(void* ai, int id, void* player, bool staggered)
{
    const ULONGLONG now = GetTickCount64();
    Watch* to = &g_watch[0];
    for (Watch& w : g_watch) { if (w.ai == ai && w.id == id) { to = &w; break; } if (w.from < to->from) { to = &w; } }
    if (to->ai != ai || to->id != id) {
        *to = Watch{};
        to->ai = ai;
        to->id = id;
        to->b = StunBit(ai);
    }
    to->from = now;
    if (staggered) {
        to->stagger = now;
        if (g_stagLines++ < 60) {
            LOG("[STUN] enemy %p id %d: OUR STAGGER sent | stunned %d, its kind can be finished %d, alarm level %d, skill for the front %s", ai, id, to->b, Byte(ai, kFrontKind), AlarmLevel(ai), FrontSkill(player) ? "yes" : "no");
        }
    }
    return *to;
}
void WatchTick(ULONGLONG now)
{
    for (Watch& w : g_watch) {
        if (!w.ai) { continue; }
        if (now - w.from > kWatchMs || !BodyGrabObjectAlive(w.ai, w.id)) { w = Watch{}; continue; }
        const int b = StunBit(w.ai);
        if (b == w.b) { continue; }
        if (g_stunLines++ < 120) {
            LOG("[STUN] enemy %p id %d: stunned %d -> %d (value %.2f), its kind can be finished %d, alarm level %d | our last stagger of it: %lld ms ago (-1 = none)", w.ai, w.id, w.b, b,
                static_cast<double>(TakedownStunned(w.ai)), Byte(w.ai, kFrontKind), AlarmLevel(w.ai), Since(w, now));
        }
        w.b = b;
    }
}

// ---- log only: do the neighbours hear it? ----
struct Neighbour { void* ai = nullptr; int id = 0, was = -1; float m = 0.0f; };
struct After { ULONGLONG at = 0; int step = 0, n = 0; Neighbour who[12]; };
After g_after;
void NeighboursBefore(void* victim, void* player)
{
    float c[3];
    g_after = After{};
    if (!BytesKnown() || !HandCollisionWorldPos(victim, c)) { return; }
    void* ais[24];
    const int n = BodyGrabAisNear(c, 15.0f, ais, 24);
    for (int i = 0; i < n && g_after.n < 12; ++i) {
        Neighbour w;
        float p[3];
        if (!ais[i] || ais[i] == victim || ais[i] == player || BodyGrabAiDead(ais[i]) != 0 || !BodyGrabObjectId(ais[i], &w.id) || !HandCollisionWorldPos(ais[i], p) ||
            !PushGrabIsEnemy(ais[i], player)) { continue; }
        w.ai = ais[i];
        w.was = AlarmLevel(ais[i]);
        w.m = std::sqrt((p[0] - c[0]) * (p[0] - c[0]) + (p[1] - c[1]) * (p[1] - c[1]) + (p[2] - c[2]) * (p[2] - c[2]));
        g_after.who[g_after.n++] = w;
    }
    g_after.at = GetTickCount64();
}
void NeighboursTick(ULONGLONG now)
{
    constexpr ULONGLONG kWhen[2] = { 1000, 4000 };
    if (!g_after.at || now - g_after.at < kWhen[g_after.step]) { return; }
    int changed = 0, gone = 0;
    char line[320] = "";
    size_t used = 0;
    for (int i = 0; i < g_after.n; ++i) {
        const Neighbour& w = g_after.who[i];
        if (!BodyGrabObjectAlive(w.ai, w.id)) { ++gone; continue; }
        const int is = AlarmLevel(w.ai);
        if (is == w.was) { continue; }
        ++changed;
        const int k = used < sizeof(line) ? std::snprintf(line + used, sizeof(line) - used, " | %.1f m: %d -> %d", static_cast<double>(w.m), w.was, is) : 0;
        if (k > 0) { used += static_cast<size_t>(k); }
    }
    static unsigned s_lines = 0;
    if (s_lines++ < 80) {
        LOG("[TAKEDOWN] NEIGHBOURS %llu ms after the kill: %d enemies within 15 m, %d with another alarm level, %d gone%s", now - g_after.at, g_after.n, changed, gone, line);
    }
    if (++g_after.step >= 2) { g_after = After{}; }
}

Can Look(void* ai, int id, void* player, takedown::Ask* out)
{
    takedown::Ask a;
    a.enemy = PushGrabIsEnemy(ai, player);
    a.dead = BodyGrabAiDead(ai) != 0;
    if (a.enemy && !a.dead) {
        a.gameSaysTake = PushGrabUnaware(ai, player, &a.gameTest);
        a.stunned = TakedownStunned(ai) > 0.0f;
        a.parried = TakedownParryOpen(ai, id);
        a.frontKind = (a.stunned || a.parried) && Byte(ai, kFrontKind) == 1;
        a.frontSkill = a.frontKind && FrontSkill(player);
    }
    *out = a;
    return takedown::Decide(a);
}

}  // namespace

bool TakedownAware(void* ai)
{
    const int level = AlarmLevel(ai);
    const float blind = CheatBlindS(ai);
    const bool aware = takedown::Aware(level, blind);
    static void* s_ai = nullptr;
    static int s_was = -2;
    static unsigned s_lines = 0;
    const int is = level * 2 + (aware ? 1 : 0);
    if ((ai != s_ai || is != s_was) && s_lines < 200) {
        ++s_lines;
        LOG("[TAKEDOWN] AWARE? enemy %p: the game's test says yes, alarm level %d (0 none, 1 low, 2 medium, 3 high, -1 not readable), blind for %.1f s (-1 = it is not) -> %s", ai, level, blind,
            aware ? "REFUSED, it knows of the player" : "may be taken");
    }
    s_ai = ai;
    s_was = is;
    return aware;
}

float TakedownStunned(void* ai)
{
    if (!ai || !StunKnown()) { return -1.0f; }
    __try {
        const auto m = *reinterpret_cast<const uintptr_t*>(reinterpret_cast<uintptr_t>(ai) + kConfusionOff);
        if (!m || *reinterpret_cast<const float*>(m + 0x4C) != 0.0f) { return 0.0f; }
        const float v = *reinterpret_cast<const float*>(m + 0x78);
        return v > 0.0f ? v : 0.0f;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1.0f; }
}

bool TakedownParryOpen(void* ai, int id)
{
    for (const Parried& p : g_parried) { if (ai && p.ai == ai && p.id == id) { return takedown::ParryOpen(GetTickCount64(), p.at); } }
    return false;
}
void TakedownParried(void* ai)
{
    int id = 0;
    if (!TakedownByHand || !ai || !BodyGrabObjectId(ai, &id)) { return; }
    Parried* to = &g_parried[0];
    for (Parried& p : g_parried) { if (p.ai == ai) { to = &p; break; } if (p.at < to->at) { to = &p; } }
    *to = { ai, id, GetTickCount64() };
    static unsigned s_lines = 0;
    if (s_lines++ < 100) {
        const int kind = Byte(ai, kFrontKind);
        LOG("[TAKEDOWN] PARRIED enemy %p id %d: %s", ai, id, kind == 1 ? "open to an execution for 4 s (a hard blow on the head, a blade in the chest, neck or head, or a neck snap)"
                                                                        : kind == 0 ? "a kind the game never finishes from the front: not opened" : "its kind is not readable: not opened");
    }
}

void TakedownKeep(void* ai, int can)
{
    int id = 0;
    if (!ai || can <= 0 || !BodyGrabObjectId(ai, &id)) { return; }
    Kept& k = KeptOf(ai, id);
    k.yes = GetTickCount64();
    k.yesCan = static_cast<Can>(can);
}

void TakedownStunWords(void* ai, void* player, char* out, int n)
{
    if (!out || n <= 0) { return; }
    std::snprintf(out, static_cast<size_t>(n), "stunned %.2f (0 = no, -1 = not readable), its kind can be finished from the front %d, the skill %s", static_cast<double>(TakedownStunned(ai)),
                  Byte(ai, kFrontKind), player && FrontSkill(player) ? "yes" : "no");
}

int TakedownCheck(void* ai, void* player)
{
    int id = 0;
    if (!TakedownByHand || !ai || !player || !BodyGrabObjectId(ai, &id) || !BodyGrabObjectAlive(ai, id)) { return 0; }
    const ULONGLONG now = GetTickCount64();
    Kept& k = KeptOf(ai, id);
    if (k.at && now - k.at < kAskMs) { return static_cast<int>(k.can); }
    takedown::Ask a;
    const Can was = k.can;
    k.can = Look(ai, id, player, &a);
    k.at = now;
    if (k.can != Can::None) { k.real = k.can; k.realAt = now; }
    else if (a.enemy && !a.dead) { k.can = takedown::Latched(k.can, k.real, now, k.realAt); }
    if (k.can != Can::None) { k.yes = now; k.yesCan = k.can; }
    if (k.can == Can::None) {   // the reason of this moment: after the blow it would be another
        k.f = takedown::Facts{};
        k.f.enemy = a.enemy ? 1 : 0;
        k.f.dead = a.dead ? 1 : 0;
        k.f.game = a.gameTest ? 1 : 0;
        if (a.enemy && !a.dead) { ReadFacts(ai, player, &k.f); }
    }
    if (k.can != was) {
        static unsigned s_lines = 0;
        if (s_lines++ < 200) {
            LOG("[TAKEDOWN] CAN enemy %p id %d: %s -> %s | alarm level %d, health %.0f", ai, id, takedown::CanName(was), takedown::CanName(k.can), AlarmLevel(ai), static_cast<double>(PhysDmgHealth(ai)));
        }
    }
    if (a.enemy && !a.dead) { WatchOne(ai, id, player, false); }
    return static_cast<int>(k.can);
}

bool TakedownWhy(void* ai, void* player, char* out, int n)
{
    if (!out || n <= 0) { return false; }
    std::snprintf(out, static_cast<size_t>(n), "not asked about");
    int id = 0;
    if (!TakedownByHand || !ai || !player || !BodyGrabObjectId(ai, &id) || !BodyGrabObjectAlive(ai, id)) { return false; }
    const Kept* k = nullptr;
    for (const Kept& x : g_kept) { if (x.ai == ai && x.id == id) { k = &x; } }
    if (!k || GetTickCount64() - k->at > 500) {
        TakedownCheck(ai, player);
        for (const Kept& x : g_kept) { if (x.ai == ai && x.id == id) { k = &x; } }
    }
    if (!k) { return false; }
    const takedown::Facts& f = k->f;
    const takedown::Why w = k->can != Can::None ? takedown::Why::Open : takedown::WhyNot(f);
    if (w == takedown::Why::Open) { std::snprintf(out, static_cast<size_t>(n), "%s", takedown::WhyName(w)); return false; }
    std::snprintf(out, static_cast<size_t>(n), "%s | skill %d, for humans %d, he is human %d, the angle %.0f deg (under 50), alarm level %d (3 = noticed), blind %.0f s, side %d, state %d, player flag %d, timer %.1f, the game's test %d",
                  takedown::WhyName(w), f.skill, f.humanSkill, f.human, static_cast<double>(f.deg), f.alarm, static_cast<double>(f.blindS), f.side, f.state, f.busy, static_cast<double>(f.wait), f.game);
    return takedown::Aware(f.alarm, f.blindS) || w == takedown::Why::NotEnemy || w == takedown::Why::Dead;
}

int TakedownKill(int can, int hand, void* ai, void* player, const char* with, const char* bone, const float at[3], const float blow[3], const char** why)
{
    const char* dummy = nullptr;
    if (!why) { why = &dummy; }
    int id = 0;
    if (!TakedownByHand) { *why = "takedown_by_hand is off"; return 0; }
    if (!ai || !player || !at || !blow || !std::isfinite(at[0] + at[1] + at[2] + blow[0] + blow[1] + blow[2])) { *why = "no enemy / player / place"; return 0; }
    if (!BodyGrabObjectId(ai, &id) || !BodyGrabObjectAlive(ai, id) || BodyGrabAiDead(ai) != 0) { *why = "gone or dead already"; return 0; }
    takedown::Ask a;
    const ULONGLONG now = GetTickCount64();
    Kept& k = KeptOf(ai, id);
    Can is = Look(ai, id, player, &a);
    const bool kept = a.enemy && static_cast<int>(is) != can && static_cast<int>(k.yesCan) == can && takedown::Stands(now, k.yes);   // what was asked for held a moment ago
    if (kept) { is = k.yesCan; }
    if (is == Can::None || static_cast<int>(is) != can) {
        *why = !a.enemy ? "not an enemy of the player" : "it cannot be taken now";
        static unsigned s_no = 0;
        if (s_no++ < 100) { LOG("[TAKEDOWN] REFUSED enemy %p id %d: asked for %s, it is %s: %s", ai, id, takedown::CanName(static_cast<Can>(can)), takedown::CanName(is), *why); }
        return 0;
    }
    NeighboursBefore(ai, player);
    const float l = std::sqrt(blow[0] * blow[0] + blow[1] * blow[1] + blow[2] * blow[2]), back = l > 1e-3f ? 0.5f / l : 0.0f;
    const float origin[3] = { at[0] - blow[0] * back, at[1] - blow[1] * back, at[2] - blow[2] * back };
    const float health = PhysDmgHealth(ai), damage = takedown::KillDamage(health);
    const bool ok = PushGrabImpactHit(ai, player, damage, origin, why);
    const bool there = BodyGrabObjectAlive(ai, id);
    const int dead = there ? BodyGrabAiDead(ai) : 1;
    const char* xr = "not asked";
    if (ok && there) { XrayStrike(ai, player, at, blow, 14.0f, xray::kSilent, &xr); }   // every one shows, always in slow motion
    if (!ok) { g_after = After{}; }
    static unsigned s_kills = 0;
    if (s_kills++ < 200) {
        LOG("[TAKEDOWN] %s: %s, %s hand, '%s' into %s - enemy %p id %d, health %.0f, damage %.0f, %s | x-ray: %s | hit: %s", takedown::CanName(is),
            !ok ? "*** NOT SENT ***" : dead == 1 ? "KILLED" : "*** SENT, NOT DEAD YET ***", hand ? "LEFT" : "RIGHT", with ? with : "?", bone ? bone : "?", ai, id, static_cast<double>(health),
            static_cast<double>(damage), kept ? "by the answer before the blow" : "still open to it", xr, *why);
    }
    if (ok) { ParryDone(ai); }
    k.yes = k.realAt = 0;
    k.can = k.real = Can::None;
    return !ok ? 0 : dead == 1 ? 2 : 1;
}

void TakedownNoteStagger(void* ai, void* player)
{
    int id = 0;
    if (ai && player && BodyGrabObjectId(ai, &id) && BodyGrabObjectAlive(ai, id)) { WatchOne(ai, id, player, true); }
}

void TakedownTick()
{
    const ULONGLONG now = GetTickCount64();
    WatchTick(now);
    NeighboursTick(now);
    if (TakedownByHand) { SkillTick(now, HandCollisionPlayer()); }
}

}  // namespace dlvr

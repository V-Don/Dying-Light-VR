// signkill.cpp - see signkill.h. The kill is TakedownKill, the same as for a neck snap: the camera is never touched. The pictures are two hazes of red light.
// COST per update: no enemy tracked = one call; near one, its shapes and TakedownCheck (kept for 50 ms).
#include "signkill.h"

#include <windows.h>
#include <cmath>

#include "bodycombat.h"    // FistState
#include "boneblend.h"     // RigGripWorldRead
#include "bodygrab.h"      // BodyGrabAisNear
#include "camhook.h"       // CamHookGetRenderedViewMatrix
#include "climbing.h"      // ClimbAnyRay
#include "controllers.h"   // PulseController
#include "fistswap.h"      // FistSwapHeldItem
#include "handcoll.h"      // HandCollisionEnemyBodies / AiState / Player
#include "headhold_logic.h"   // kHeadBone
#include "headwear.h"      // HeadBucketOn
#include "lidhand.h"       // LidHandCarrying
#include "physdmg.h"       // PhysDmgForget
#include "propsound.h"
#include "pushgrab.h"      // PushGrabHandActive, PushGrabHeldCan, TakedownByHand
#include "signkill_logic.h"
#include "stabstick.h"     // StabStickLodged
#include "takedown.h"
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

bool TakedownSigns = true;

namespace {
using sign::V3;

float Dist(const float a[3], const float b[3]) { return sign::Len({ a[0] - b[0], a[1] - b[1], a[2] - b[2] }); }
struct Pic { bool on = false; float land[3] = {}; float size = 0.0f; };
SRWLOCK g_lock = SRWLOCK_INIT;
Pic g_pic[kKillHazes];
ULONGLONG g_picMs = 0;
bool g_shown = false;

sign::Sign g_sign;
sign::Magnet g_mag[2];                   // game thread
KillZone g_zone[2];
bool g_haveZone[2] = {};
double g_lastS = 0.0;
void* g_ai = nullptr;
int g_id = 0, g_can = 0;
double g_restS = 0.0;                    // after a kill: nothing for a moment
unsigned g_lines = 0;
bool Say() { return g_lines++ < 200; }

void View(const float cam[12], const float at[3], float out[3])
{
    const float d[3] = { at[0] - cam[3], at[1] - cam[7], at[2] - cam[11] };
    for (int a = 0; a < 3; ++a) { out[a] = d[0] * cam[a] + d[1] * cam[4 + a] + d[2] * cam[8 + a]; }
}

// ---- MZ2 (Jay 2026-12-30: "if an enemy is stunned from far away, we should see that red halo pop up"): the enemies farther off that can be taken now ----
constexpr int kFar = kKillHazes - 2;
struct Far { void* ai = nullptr; int id = 0; float m = 0.0f; };
Far g_far[kFar];
Pic g_farPic[kFar];
double g_farS = 0.0;
bool Sees(uintptr_t player, const float eye[3], const float head[3], float m)   // in pieces; it stops short of the head: his own body is no wall
{
    const float end = m - 0.45f;
    if (!(end > 0.2f)) { return true; }
    const int n = 1 + static_cast<int>(end / 4.0f);
    for (int i = 0; i < n; ++i) {
        float a[3], b[3];
        const float u = (0.2f + (end - 0.2f) * i / n) / m, v = (0.2f + (end - 0.2f) * (i + 1) / n) / m;
        for (int k = 0; k < 3; ++k) { a[k] = eye[k] + (head[k] - eye[k]) * u; b[k] = eye[k] + (head[k] - eye[k]) * v; }
        if (ClimbAnyRay(player, a, b)) { return false; }
    }
    return true;
}
bool HeadAt(void* ai, float out[3])
{
    float m[12];
    if (!HandCollisionHeadWorld(ai, m)) { return false; }
    out[0] = m[3]; out[1] = m[7] + 0.08f; out[2] = m[11];
    return true;
}
// COST: 4 times a second one level query and, for each enemy near enough, the takedown's own test; each update one bone read for each that is shown.
void FarTick(double now, void* player, const float cam[12])
{
    const float eye[3] = { cam[3], cam[7], cam[11] };
    if (now - g_farS >= 0.25 || now < g_farS) {
        g_farS = now;
        Far f[kFar];
        int nf = 0;
        void* ais[48];
        const int n = BodyGrabAisNear(eye, sign::kFarStunM, ais, 48);
        for (int i = 0; i < n; ++i) {
            Far w;
            float h[3];
            w.ai = ais[i];
            if (!w.ai || w.ai == player || !BodyGrabObjectId(w.ai, &w.id) || BodyGrabAiDead(w.ai) != 0) { continue; }
            const bool open = TakedownStunned(w.ai) > 0.0f || TakedownParryOpen(w.ai, w.id);
            if (HandCollisionAiState(w.ai, w.id, player) != 0 || !HeadAt(w.ai, h)) { continue; }
            w.m = Dist(eye, h);
            if (!(w.m <= (open ? sign::kFarStunM : sign::kFarBehindM)) || (nf == kFar && w.m >= f[kFar - 1].m)) { continue; }
            if (TakedownCheck(w.ai, player) <= 0 || HeadBucketOn(w.ai, nullptr) || !Sees(reinterpret_cast<uintptr_t>(player), eye, h, w.m)) { continue; }
            int at = nf < kFar ? nf++ : kFar - 1;
            for (; at > 0 && f[at - 1].m > w.m; --at) { f[at] = f[at - 1]; }
            f[at] = w;
        }
        for (int i = 0; i < nf; ++i) {
            bool was = false;
            for (const Far& o : g_far) { was = was || (o.ai == f[i].ai && o.id == f[i].id); }
            static unsigned s_lines = 0;
            if (!was && s_lines++ < 80) { LOG("[SIGN] HAZE on enemy %p id %d, %.1f m away: %s", f[i].ai, f[i].id, static_cast<double>(f[i].m), TakedownCheck(f[i].ai, player) == 2 ? "stunned or parried" : "it does not know of the player"); }
        }
        for (int i = 0; i < kFar; ++i) { g_far[i] = i < nf ? f[i] : Far{}; }
    }
    for (int i = 0; i < kFar; ++i) {
        g_farPic[i] = Pic{};
        float h[3];
        if (!g_far[i].ai || HandCollisionAiState(g_far[i].ai, g_far[i].id, player) != 0 || !HeadAt(g_far[i].ai, h)) { continue; }
        View(cam, h, g_farPic[i].land);
        g_farPic[i].size = sign::FarSize(Dist(eye, h));
        g_farPic[i].on = true;
    }
}
void FarOff() { for (int i = 0; i < kFar; ++i) { g_far[i] = Far{}; g_farPic[i] = Pic{}; } g_farS = 0.0; }

void Publish(const Pic p[2])
{
    Pic all[kKillHazes];
    bool any = p[0].on || p[1].on;
    const bool hands = any;
    all[0] = p[0];
    all[1] = p[1];
    for (int i = 0; i < kFar; ++i) {
        if (!g_farPic[i].on || (hands && g_far[i].ai == g_ai)) { continue; }   // near: its two places instead
        all[2 + i] = g_farPic[i];
        any = true;
    }
    if (!any && !g_shown) { return; }
    AcquireSRWLockExclusive(&g_lock);
    for (int i = 0; i < kKillHazes; ++i) { g_pic[i] = all[i]; }
    g_picMs = GetTickCount64();
    ReleaseSRWLockExclusive(&g_lock);
    g_shown = any;
}
void Off()
{
    const Pic none[2];
    Publish(none);
    g_sign.Reset();
    for (int h = 0; h < 2; ++h) { g_mag[h] = sign::Magnet{}; g_haveZone[h] = false; }
    g_ai = nullptr;
    g_can = 0;
}
sign::Hand HandOf(uintptr_t player, int h)
{
    if (PushGrabHandActive(1 - h) || LidHandCarrying(h) || StabStickLodged(h)) { return sign::Hand::Other; }   // body grab's hands: 0 LEFT, 1 RIGHT
    int type = -1;
    const uintptr_t held = FistSwapHeldItem(player, h, &type);
    if (!held || type == 10) { return sign::Hand::Empty; }
    return type >= 11 && type <= 17 ? sign::Hand::Melee : sign::Hand::Other;
}
const char* Name(sign::Kind k) { return k == sign::Kind::Draw ? "a blade across the throat" : "a twist of the head"; }
}  // namespace

bool SignKillOwns(const void* ai) { return ai && ai == g_ai && g_sign.Open(); }
bool SignKillZone(int hand, KillZone* out)
{
    if (hand < 0 || hand > 1 || !out || !g_haveZone[hand]) { return false; }
    *out = g_zone[hand];
    return true;
}

void SignKillTick(double now, bool grabbed)
{
    const double dt = now - g_lastS;
    g_lastS = now;
    void* const player = HandCollisionPlayer();
    float cam[12];
    unsigned age = 0;
    if (!TakedownSigns || !TakedownByHand || !player || grabbed || !CamHookGetRenderedViewMatrix(cam, &age) || age >= 200) { FarOff(); Off(); return; }
    FarTick(now, player, cam);
    if (now < g_restS) { Off(); return; }
    static EnemyBody s_e[20];
    const int n = HandCollisionEnemyBodies(s_e, 20);
    if (n <= 0) { Off(); return; }
    float hand[2][3], rot[9];
    if (!RigGripWorldRead(0, hand[0], rot, nullptr) || !RigGripWorldRead(1, hand[1], rot, nullptr)) { Off(); return; }
    const uintptr_t pl = reinterpret_cast<uintptr_t>(player);
    const sign::Hand is[2] = { HandOf(pl, 0), HandOf(pl, 1) };
    const sign::Kind kind = sign::KindOf(is[0], is[1]);
    const int tool = is[1] == sign::Hand::Melee ? 1 : 0;
    int fist[2];   // 0 = the hand is busy, 1 open, 2 closed
    bool part[2];  // it has a zone
    for (int h = 0; h < 2; ++h) {
        fist[h] = is[h] == sign::Hand::Empty ? FistState(pl, h) : 0;
        part[h] = fist[h] > 0 || (kind == sign::Kind::Draw && h == tool);
    }
    if (!fist[0] && !fist[1]) { Off(); return; }
    // the nearest head that can be taken; one that is held, and an open sign, keep their own
    int best = -1, can = 0;
    float bestM = 99.0f, head[3] = {}, radius = 0.0f;
    for (int i = 0; i < n; ++i) {
        if (g_sign.Open() && s_e[i].ai != g_ai) { continue; }
        const int held0 = PushGrabHeldCan(0, s_e[i].ai), held = held0 > 0 ? held0 : PushGrabHeldCan(1, s_e[i].ai);
        for (int k = 0; k < s_e[i].n; ++k) {
            if (s_e[i].bone[k] != headhold::kHeadBone) { continue; }
            const float c[3] = { 0.5f * (s_e[i].a[k][0] + s_e[i].b[k][0]), 0.5f * (s_e[i].a[k][1] + s_e[i].b[k][1]), 0.5f * (s_e[i].a[k][2] + s_e[i].b[k][2]) };
            float m = 99.0f;
            for (int h = 0; h < 2; ++h) { if (part[h]) { m = std::fmin(m, Dist(hand[h], c)); } }
            if (!(m <= sign::kNearM)) { continue; }
            if (held > 0) { m -= 10.0f; }
            if (m >= bestM || HeadBucketOn(s_e[i].ai, nullptr)) { continue; }
            const int may = g_sign.Open() ? g_can : held > 0 ? held : TakedownCheck(s_e[i].ai, player);
            if (may <= 0) { continue; }
            best = i; can = may; bestM = m; radius = s_e[i].r[k];
            for (int j = 0; j < 3; ++j) { head[j] = c[j]; }
        }
    }
    if (best < 0 || HandCollisionAiState(s_e[best].ai, s_e[best].id, player) != 0) { Off(); return; }
    if (s_e[best].ai != g_ai || s_e[best].id != g_id) {
        g_sign.Reset();
        g_mag[0] = g_mag[1] = sign::Magnet{};
        g_ai = s_e[best].ai;
        g_id = s_e[best].id;
    }
    g_can = can;
    float fx = head[0] - cam[3], fz = head[2] - cam[11];
    const float fl = std::sqrt(fx * fx + fz * fz);
    if (!(fl > 0.05f)) { Off(); return; }
    fx /= fl; fz /= fl;
    const float rx = -fz, rz = fx;   // the player's right (y up)
    V3 p[2];
    for (int h = 0; h < 2; ++h) {
        const float d[3] = { hand[h][0] - head[0], hand[h][1] - head[1], hand[h][2] - head[2] };
        p[h] = { d[0] * rx + d[2] * rz, d[1], d[0] * fx + d[2] * fz };
    }
    const sign::Step st = g_sign.Update(now, kind, tool, p);
    if (st == sign::Step::Opened) {
        PulseController(kRightHand, 0.6f, 50);
        PulseController(kLeftHand, 0.6f, 50);
        if (Say()) { LOG("[SIGN] OPEN: both hands beside the head of enemy %p id %d (%s) - %s kills it", g_ai, g_id, can == 1 ? "it does not know of the player" : "stunned or parried", Name(kind)); }
    }
    if (g_sign.Open()) { TakedownKeep(g_ai, g_can); }   // a brush of the hand may wake it: the answer stands while the sign is open
    if (st == sign::Step::Done) {
        float blow[3] = { kind == sign::Kind::Draw ? -sign::SideOf(tool) * rx : fx, 0.0f, kind == sign::Kind::Draw ? -sign::SideOf(tool) * rz : fz };
        const char *why = "?", *sw = "?";
        void* const ai = g_ai;
        const int r = TakedownKill(g_can, tool, ai, player, kind == sign::Kind::Draw ? "a sign, the blade" : "a sign, bare hands", "neck", head, blow, &why);
        if (Say()) { LOG("[SIGN] DONE: %s, enemy %p id %d -> %s (%s)", Name(kind), ai, g_id, r == 2 ? "DEAD" : r == 1 ? "the hit was sent" : "*** NO KILL ***", why); }
        if (r > 0) {
            PhysDmgForget(ai, g_id);
            if (kind == sign::Kind::Twist) { PropSoundAt(player, "player_grab_finish_neck_under_hit", head, 1.0f, 1.0f, -1.0f, &sw); }
            PulseController(kRightHand, 1.0f, 90);
            PulseController(kLeftHand, 1.0f, 90);
        }
        g_restS = now + 0.6;
        Off();
        return;
    }
    // MZ1: each free hand's place on its side of the head: the red haze is there, and there the hand is drawn to
    Pic pic[2];
    const float eye[3] = { cam[3], cam[7], cam[11] };
    for (int h = 0; h < 2; ++h) {
        g_haveZone[h] = false;
        if (!part[h]) { g_mag[h] = sign::Magnet{}; continue; }
        const auto world = [&](V3 v, float o[3]) { o[0] = head[0] + v.x * rx + v.z * fx; o[1] = head[1] + v.y; o[2] = head[2] + v.x * rz + v.z * fz; };
        float at[3];
        if (fist[h] > 0) {
            KillZone& z = g_zone[h];
            z.ai = g_ai;
            z.id = g_id;
            headhold::Lay(h, g_can == 1, head, radius, fx, fz, z.palm, z.skin, z.rot);
            const bool was = g_mag[h].locked;
            const float gap = Dist(hand[h], z.palm);
            z.gap = gap;
            z.reach = Dist(head, eye) <= sign::kArmM && (was || (hand[h][0] - eye[0]) * fx + (hand[h][2] - eye[2]) * fz >= sign::kOwnBodyM);
            z.w = g_mag[h].Update(dt, gap, z.reach && (was || fist[h] == 1));   // a fist that comes flying is a punch
            g_haveZone[h] = true;
            for (int k = 0; k < 3; ++k) { at[k] = z.palm[k]; }
            if (g_mag[h].locked && !was) {
                PulseController(h ? kLeftHand : kRightHand, 0.35f, 40);
                if (Say()) { LOG("[SIGN] MAGNET %s hand: drawn to the head of enemy %p id %d from %.0f mm, the grip takes it", h ? "LEFT" : "RIGHT", g_ai, g_id, static_cast<double>(gap * 1000.0f)); }
            }
        } else {
            g_mag[h] = sign::Magnet{};
            world(sign::Ring(kind, tool, h), at);
        }
        View(cam, at, pic[h].land);
        pic[h].size = g_mag[h].locked ? 0.24f : 0.30f;
        pic[h].on = true;
    }
    Publish(pic);
    static void* s_ai = nullptr;
    if (s_ai != g_ai) {
        s_ai = g_ai;
        if (Say()) { LOG("[SIGN] ZONES at the head of enemy %p id %d:%s%s", g_ai, g_id, part[0] ? " RIGHT" : "", part[1] ? " LEFT" : ""); }
    }
}

bool SignKillLay(void* ai, int hand, int can, float palm[3], float rot[9])
{
    static EnemyBody s_e[20];
    float cam[12], skin[3];
    unsigned age = 0;
    if (!ai || !CamHookGetRenderedViewMatrix(cam, &age) || age >= 200) { return false; }
    const int n = HandCollisionEnemyBodies(s_e, 20);
    for (int i = 0; i < n; ++i) {
        for (int k = 0; s_e[i].ai == ai && k < s_e[i].n; ++k) {
            if (s_e[i].bone[k] != headhold::kHeadBone) { continue; }
            float c[3];
            for (int j = 0; j < 3; ++j) { c[j] = 0.5f * (s_e[i].a[k][j] + s_e[i].b[k][j]); }
            const float fx = c[0] - cam[3], fz = c[2] - cam[11], l = std::sqrt(fx * fx + fz * fz);
            if (!(l > 0.05f)) { return false; }
            headhold::Lay(hand, can == 1, c, s_e[i].r[k], fx / l, fz / l, palm, skin, rot);
            return true;
        }
    }
    return false;
}

bool SignKillZoneRead(int hand, float land[3], float* sizeM)
{
    if (hand < 0 || hand >= kKillHazes) { return false; }
    AcquireSRWLockShared(&g_lock);
    const Pic p = g_pic[hand];
    const ULONGLONG ms = g_picMs;
    ReleaseSRWLockShared(&g_lock);
    if (!p.on || GetTickCount64() - ms > 150) { return false; }
    for (int k = 0; k < 3; ++k) { land[k] = p.land[k]; }
    *sizeM = p.size;
    return true;
}

}  // namespace dlvr

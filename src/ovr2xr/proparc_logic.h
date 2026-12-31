// proparc_logic.h - a held prop's throw, foreseen (Jay 2026-12-29: "while holding it over the head, ready to throw, an arc ... This will magnetize, slightly,
// towards zombies ... The theoretically heavier the prop, the smaller the arc"). Pure; tests/proparc_logic_test.cpp. World: metres, y up.
#pragma once
#include <cmath>

#include "heavyprop_logic.h"
#include "throwaim_logic.h"

namespace proparc {

using heavy::V3; using heavy::Add; using heavy::Sub; using heavy::Mul; using heavy::Len;

constexpr float kG = 9.81f, kStepS = 0.1f, kMaxS = 3.0f;
constexpr float kUpM = 0.05f, kKeepM = 0.25f;          // the hand this far under the eyes at most: ready to throw; and still, once it was
constexpr float kPlainMps = 6.5f, kLeastMps = 1.2f;    // an easy throw; what cannot be thrown this fast is let fall
constexpr float kMagnetM = 1.25f, kMagnetMps = 2.0f;   // the help: at most this much further along the ground, and this much change of speed
constexpr float kChestM = 1.2f, kMinS = 0.12f;

inline bool Ready(float handY, float eyeY, bool was) { return handY >= eyeY - (was ? kKeepM : kUpM); }
// How fast it is expected to go: an easy throw, never over what a person can give this weight (PropThrowSpeedCap).
inline float Speed(float capMps) { return std::fmax(kLeastMps, std::fmin(kPlainMps, 0.7f * capMps)); }
inline V3 At(V3 from, V3 v, float t) { return { from.x + v.x * t, from.y + v.y * t - 0.5f * kG * t * t, from.z + v.z * t }; }
// When it is at height y on its way down. False = it never comes there.
inline bool TimeAt(float fromY, float vy, float y, float* t)
{
    const float disc = vy * vy + 2.0f * kG * (fromY - y);
    if (!(disc >= 0.0f)) { return false; }
    *t = (vy + std::sqrt(disc)) / kG;
    return *t > 0.0f;
}
struct Enemy { V3 feet, vel; };
struct Pull { int i = -1; V3 v; float offM = 0.0f, timeS = 0.0f; };
// The enemy it would come down on, or nearly: the speed along the ground that brings it onto the chest. The fall itself is never changed. i = -1: nobody.
inline Pull Magnet(V3 from, V3 v, const Enemy* e, int n, float mostM = kMagnetM)
{
    Pull best;
    best.v = v;
    float bestM = mostM;
    for (int k = 0; k < n; ++k) {
        float t = 0.0f;
        if (!TimeAt(from.y, v.y, e[k].feet.y + kChestM, &t) || t < kMinS || t > kMaxS) { continue; }
        const float x = e[k].feet.x + e[k].vel.x * t, z = e[k].feet.z + e[k].vel.z * t;
        const float dx = x - (from.x + v.x * t), dz = z - (from.z + v.z * t), off = std::sqrt(dx * dx + dz * dz);
        if (!(off < bestM) || off / t > kMagnetMps) { continue; }
        bestM = off;
        best.i = k; best.offM = off; best.timeS = t;
        best.v = { v.x + dx / t, v.y, v.z + dz / t };
    }
    return best;
}

// TH1 (Jay 2026-12-29: "lets make sure that arc acts similar to the throw/kick of weapons or grenades"): which ONE rule judges a let-go, and the arc's picture
// with the speed it foresees. From a weapon's least speed on: the weapons' and grenades' own (throwaim_logic.h: only the direction turns), arc shown or not.
// Slower: the small pull above, and only for what was held ready (the arc was there). Never both.
enum class Rule { None, Aim, Pull };
inline Rule RuleOf(bool on, float mps, bool ready)
{
    if (!on || !std::isfinite(mps)) { return Rule::None; }
    return mps >= throwaim::kMinMps ? Rule::Aim : ready ? Rule::Pull : Rule::None;
}
constexpr float kRayMostM = 2.9f;      // the engine ray refuses more than 3 m at once: a fast step is looked along in pieces
inline int Pieces(float lenM) { return lenM > kRayMostM ? static_cast<int>(std::ceil(lenM / kRayMostM)) : 1; }

// AR1 (Jay 2026-12-29, test 20: the arc "was flipping left/right as I moved. Let's see if we can get that stable"). What is SHOWN:
// a new target (or none) counts only once it has stood for kHoldMs, so two enemies side by side do not trade the arc every look;
struct Steady {
    const void* who = nullptr;
    const void* next = nullptr;
    unsigned long long since = 0;
    bool any = false;
    // True = the picture follows this look; false = it stays on what it showed.
    bool Take(const void* w, unsigned long long now)
    {
        if (!any || w == who) { any = true; who = w; next = w; return true; }
        if (w != next) { next = w; since = now; return false; }
        if (now - since < kHoldMs) { return false; }
        who = w;
        return true;
    }
    static constexpr unsigned long long kHoldMs = 150;
};
// and the landing place glides instead of jumping. walk = how far the player went since the last call: a free throw's place goes with him at once.
struct Glide {
    V3 at;
    bool any = false;
    V3 To(V3 want, V3 walk, float dtS)
    {
        if (!any) { any = true; at = want; return at; }
        const float k = 1.0f - std::exp(-std::fmax(0.0f, dtS) / kTauS);
        at = Add(at, walk);
        at = Add(at, Mul(Sub(want, at), k));
        return at;
    }
    static constexpr float kTauS = 0.10f;
};
// AT1 (Jay, test 22: "our arc does not line up with the drop or toss ... The arc trajectory will act as the force curve", "we cannot change the force"). The
// arc was the look at an easy speed, the let-go the hand's own speed: two different throws. Now the look (or the enemy near it) says WHERE, the weight says how
// fast at most, and the speed is worked out from those. The picture and the let-go use the same answer.
// Throw = held over the head: the flat arc. Under = held lower: a little up and forward first, then down.
enum class Way { Throw, Under };
inline float ThrowMps(float kg, bool both) { return 4.9f + 3.6f * std::exp(-std::fmax(0.0f, kg) / (both ? 12.0f : 7.0f)); }   // 1 kg 8.2, 5 kg 7.3, 13 kg 6.1, 18 kg 5.7 in both hands, 40 kg 5.0
// HI1 (Jay, test 28: "tossed extraordinarily high ... it seemed a bit random ... Smaller lighter props, sure, but even the medium size props shouldnt fly that far"): a
// look at the sky, or a blocked way, asked for as much height as it takes: 18 kg left at 16.7 m/s. Never higher over the hand than this.
inline float RiseM(float kg, bool both) { return 0.7f + 1.9f * std::exp(-std::fmax(0.0f, kg) / (both ? 9.0f : 6.0f)); }   // 1 kg 2.4 m, 5 kg 1.8, 13 kg 1.1, 18 kg 1.0, 40 kg 0.7
inline float UnderUp(float kg, bool both) { return 1.5f + 1.3f * std::exp(-std::fmax(0.0f, kg) / (both ? 16.0f : 9.0f)); }
constexpr float kUnderShare = 0.75f;   // an underhand toss goes this much of a throw's speed along the ground
constexpr float kAtEnemy = 1.3f;       // onto an enemy a little more than that
constexpr float kFullTossM = 2.0f;     // a place nearer than this gets less of the upward start: straight down is let fall
struct Path { V3 v, land; float timeS = 0.0f; bool reach = false; };
// enemy: it must arrive, a flat hard toss if the slow one is too slow. up = this much more upward (over a ledge). over = it comes down from this far above `to`
// (a bucket onto a head).
inline Path FlyFree(Way w, V3 from, V3 to, V3 look, float kg, bool both, bool enemy, float up, float over)
{
    Path p;
    V3 d{ to.x - from.x, 0.0f, to.z - from.z };
    const float x = std::sqrt(d.x * d.x + d.z * d.z);
    if (x > 0.05f) { d = Mul(d, 1.0f / x); } else {
        const float l = std::sqrt(look.x * look.x + look.z * look.z);
        d = l > 1e-3f ? V3{ look.x / l, 0.0f, look.z / l } : V3{ 0.0f, 0.0f, 1.0f };
    }
    const float s = ThrowMps(kg, both) * (enemy ? kAtEnemy : 1.0f), h = from.y - to.y;
    if (w == Way::Throw && !(up > 0.0f) && !(over > 0.0f)) {
        if (throwaim::Arc(from, to, s, kG, &p.v, &p.timeS)) { p.land = to; p.reach = true; return p; }
        const float s2 = s * s, far2 = s2 + 2.0f * kG * h;
        if (x < 0.05f || !(far2 > 0.0f)) { p.v = Mul(look, s); p.timeS = kMaxS; p.land = At(from, p.v, kMaxS); return p; }   // straight down, or too high for it
        const float most = s / kG * std::sqrt(far2), tan = s2 / (kG * most), cos = 1.0f / std::sqrt(1.0f + tan * tan);   // as far as it goes
        p.v = { d.x * s * cos, s * cos * tan, d.z * s * cos };
        p.timeS = most / (s * cos);
        p.land = At(from, p.v, p.timeS);
        return p;
    }
    float vy = UnderUp(kg, both) * std::fmin(1.0f, x / kFullTossM) + up;
    const float rise = over - h;                               // how far over the hand it must go
    if (rise > 0.0f) { vy = std::fmax(vy, std::sqrt(2.0f * kG * rise)); }
    if (!TimeAt(from.y, vy, to.y, &p.timeS)) { vy = std::sqrt(2.0f * kG * std::fmax(0.0f, -h)) + 0.05f; if (!TimeAt(from.y, vy, to.y, &p.timeS)) { p.timeS = 0.1f; } }
    const float most = s * (w == Way::Under && !(over > 0.0f) ? kUnderShare : 1.0f);
    float level = x / std::fmax(0.05f, p.timeS);
    p.reach = level <= most && vy <= 1.5f * s;
    if (!p.reach && enemy && !(over > 0.0f) && !(up > 0.0f) && throwaim::Arc(from, to, s, kG, &p.v, &p.timeS)) { p.land = to; p.reach = true; return p; }
    level = std::fmin(level, most);
    p.v = { d.x * level, vy, d.z * level };
    p.land = At(from, p.v, p.timeS);
    return p;
}
// FlyFree within the height and the speed this weight may have. What needs more is out of reach: it goes as high as it may, the same way.
inline Path Fly(Way w, V3 from, V3 to, V3 look, float kg, bool both, bool enemy, float up = 0.0f, float over = 0.0f)
{
    Path p = FlyFree(w, from, to, look, kg, both, enemy, up, over);
    const float most = std::sqrt(2.0f * kG * RiseM(kg, both));
    if (!(p.v.y > most)) { return p; }
    p.v.y = most;
    p.reach = false;
    if (!TimeAt(from.y, most, to.y, &p.timeS)) { p.timeS = 2.0f * most / kG; }   // the place is higher than it gets: back at the hand's height
    p.timeS = std::fmin(p.timeS, kMaxS);
    p.land = At(from, p.v, p.timeS);
    return p;
}
// Which enemy the arc is drawn to: near the look, or near where it would come down. 0 = right on him, 1 = just out of it. Test 22: the old help reached 1.25 m
// or 12 degrees, and nobody was in it 9 times of 10.
constexpr float kDrawM = 3.0f, kDrawDeg = 15.0f, kKeepShare = 1.35f;   // who has it keeps it a little further
inline float Off(V3 eye, V3 look, V3 land, V3 at)
{
    const float dx = at.x - land.x, dz = at.z - land.z, m = std::sqrt(dx * dx + dz * dz) / kDrawM + std::fmax(0.0f, std::fabs(at.y - land.y) - 2.5f);
    const V3 to = Sub(at, eye);
    const float l = Len(to), c = l > 0.1f ? heavy::Dot(to, look) / l : 1.0f;
    return std::fmin(m, std::acos(std::fmax(-1.0f, std::fmin(1.0f, c))) * 57.29578f / kDrawDeg);
}
// Thrown at arm's length it hurts and does not kill: this far along the ground, and no height.
constexpr float kCloseM = 3.0f, kCloseUpM = 2.5f, kCloseShare = 0.4f;
inline bool Close(V3 from, V3 at)
{
    const float dx = at.x - from.x, dz = at.z - from.z;
    return dx * dx + dz * dz < kCloseM * kCloseM && from.y - at.y < kCloseUpM;
}
// What such a hit may take at most: a share of what he has left, so no number of them kills. health < 0 = not readable: a plain small hit.
inline float CloseDamage(float damage, float health) { return std::fmin(damage, health >= 0.0f ? kCloseShare * health : 30.0f); }

// DR1 (Jay 2026-12-30: "Opening your hand without much movement should drop it like anything else, while a throw, toss, etc will follow the arc ... the bucket fell
// directly onto the zombies head, an arc should still be present with the magnetizing effect"). handMps = the real controller's fastest in the last moment, so
// walking is no throw. A still hand lets it fall - along the arc only when that ends at an enemy below the hand.
constexpr float kStillMps = 1.0f, kDropOffM = 2.0f, kDropDownM = 1.0f;
enum class Lets { Arc, Fall };
inline Lets LetsGo(float handMps, bool enemy, bool head, float offM, float downM)
{
    if (!(handMps >= 0.0f) || handMps >= kStillMps) { return Lets::Arc; }   // < 0: not known
    return enemy && offM <= kDropOffM && downM >= (head ? 0.0f : kDropDownM) ? Lets::Arc : Lets::Fall;
}
// The real hand: its fastest stretch of 30 ms or more in the last 150 ms. A hand that has just thrown is slowing down already.
struct HandPace {
    static constexpr int kCap = 32;
    struct S { double ms; V3 p; } s[kCap] = {};
    int n = 0, head = 0;
    void Add(double ms, V3 p)
    {
        s[head] = { ms, p };
        head = (head + 1) % kCap;
        if (n < kCap) { ++n; }
    }
    float Mps(double now) const   // -1 = not known
    {
        float best = -1.0f;
        for (int i = 0; i < n; ++i) {
            if (now - s[i].ms > 150.0) { continue; }
            for (int j = 0; j < n; ++j) {
                const double dt = s[j].ms - s[i].ms;
                if (dt >= 30.0) { best = std::fmax(best, Len(Sub(s[j].p, s[i].p)) / static_cast<float>(dt / 1000.0)); }
            }
        }
        return best;
    }
};

// How far a thrown thing's path stands above the straight line between its ends, at most: g t^2 / 8.
inline float BowM(float timeS) { return kG * timeS * timeS / 8.0f; }
// The bow as the eyes see it, of the line's length: upAcross = how much of "up" lies across the line in the picture's plane (-1 .. 1). Seen from right
// behind the throw it is 0: there the old, always full bow had to choose a side, and chose another one at every step.
constexpr float kMostBow = 0.42f;   // test 22: at 0.15 a long fall was drawn much flatter than it went
inline float SeenBow(float bowM, float lenM, float upAcross)
{
    if (!(lenM > 0.01f) || !std::isfinite(bowM) || !std::isfinite(upAcross)) { return 0.0f; }
    return std::fmin(kMostBow, std::fmax(0.0f, bowM) / lenM) * std::fmin(1.0f, std::fabs(upAcross));
}

}  // namespace proparc

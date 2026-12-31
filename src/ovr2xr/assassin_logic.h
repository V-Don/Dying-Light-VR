// assassin_logic.h - the weapon's side of an assassination (Jay 2026-12-29: "let's go ahead and build that base model in"): which stab, which blunt blow
// kills an enemy that does not know of the player, and the cue in the weapon hand. WHO can be taken is not decided here (PHYSICS: May). There is no gesture
// of its own: a stab or a blow the weapon rules have already judged is looked at once more. Anything else stays the ordinary hit it is.
// Pure; tests/assassin_logic_test.cpp.
#pragma once
#include <cmath>
#include <cstdint>
#include "takedown_logic.h"   // Can, Has, kStandsMs

namespace assassin {

using May = takedown::Can;   // for one enemy, now

// ---- where ----
enum class Place { Other, Head, Neck, Upper };   // Upper = the upper back; from the front it is the chest
inline Place PlaceOf(const char* bone)           // the bone the weapon rules name: pelvis, spine1, spine3, head, a limb; the old rule: the mesh's names
{
    if (takedown::Has(bone, "head")) { return Place::Head; }
    if (takedown::Has(bone, "neck")) { return Place::Neck; }
    return takedown::Has(bone, "spine2") || takedown::Has(bone, "spine3") || takedown::Has(bone, "clav") ? Place::Upper : Place::Other;
}
// The half of him that faces the player. The player is behind him (May says so), so that is his back: a blade that reaches round to the chest is not one in
// the back. at = where it went in, mid = the middle of that part, me = the player; world, y up.
constexpr float kOverM = 0.03f;
inline bool NearHalf(const float at[3], const float mid[3], const float me[3])
{
    const float x = mid[0] - me[0], z = mid[2] - me[2], l = std::sqrt(x * x + z * z);
    if (!(l > 0.05f)) { return false; }
    return ((at[0] - mid[0]) * x + (at[2] - mid[2]) * z) / l <= kOverM;
}

// A blade in him: it came from the side the player is on. out = its way out (unit), him / me = where the two stand.
constexpr float kFromCos = -0.25f;   // to a little past square from the side
inline bool FromNear(const float out[3], const float him[3], const float me[3])
{
    const float x = me[0] - him[0], z = me[2] - him[2], l = std::sqrt(x * x + z * z);
    return l > 0.05f && (out[0] * x + out[2] * z) / l >= kFromCos;
}

// ---- which blow ----
// Measured, 51 blunt contacts on standing enemies in seven played logs: a touch or a tap is at most 4.3 m/s and about 30 J; a swing starts at 6 m/s and
// 36 J (a small hammer), a pipe's is 65 - 400 J. A heavy one passes both.
constexpr float kHardMps = 5.5f, kHardJ = 35.0f;
enum class Say { Kill, CannotBeTaken, WrongPlace, WrongSide, TooSoft, Bucket };
inline const char* Name(Say s)
{
    switch (s) {
    case Say::Kill: return "KILL";
    case Say::CannotBeTaken: return "he cannot be taken";
    case Say::WrongPlace: return "not a place that kills";
    case Say::WrongSide: return "not from behind";
    case Say::Bucket: return "the bucket is in the way";
    default: return "not hard enough";
    }
}
// a blade that sits in him now
inline Say Stab(May may, Place at, bool nearHalf)
{
    if (may == May::None) { return Say::CannotBeTaken; }
    if (at == Place::Other) { return Say::WrongPlace; }
    return may == May::Execute || nearHalf ? Say::Kill : Say::WrongSide;
}
// a blunt blow the weapon rules judged. bucket = it meets the bucket on his head (round 25): the neck and the upper back are open to a blade, the head is not
inline Say Blunt(May may, Place at, bool nearHalf, float mps, float joule, bool bucket = false)
{
    if (may == May::None) { return Say::CannotBeTaken; }
    if (at != Place::Head) { return Say::WrongPlace; }
    if (bucket) { return Say::Bucket; }
    if (!(mps >= kHardMps) || !(joule >= kHardJ)) { return Say::TooSoft; }
    return may == May::Execute || nearHalf ? Say::Kill : Say::WrongSide;
}

// AS1: an edge that is swung - an axe, a machete, a two-handed sword. A chop that sits in him is a stab (above); this is the one that goes on through or
// glances off. Hard, and at the head or neck only: a slash over the back is no kill.
inline Say Edge(May may, Place at, bool nearHalf, float mps, float joule, bool bucket = false)
{
    if (may == May::None) { return Say::CannotBeTaken; }
    if (at != Place::Head && at != Place::Neck) { return Say::WrongPlace; }
    if (bucket) { return Say::Bucket; }
    if (!(mps >= kHardMps) || !(joule >= kHardJ)) { return Say::TooSoft; }
    return may == May::Execute || nearHalf ? Say::Kill : Say::WrongSide;
}

// EX1: a stunned enemy is no free kill for every swing. A weapon for one hand executes the one the OTHER hand holds by the head; one that needs both hands does
// it with a hard blow or a stab of its own.
inline May Open(May may, bool held, bool twoHanded) { return may == May::Execute && !held && !twoHanded ? May::None : may; }
inline bool TwoHanded(int itemType) { return itemType >= 15 && itemType <= 17; }

// The side ([AI + 0x140], EConflictSide, conflict_side.def) the game's own takedown asks for (gamedll +BE3913): 3 against the player, 4 / 7 / 8 against all.
// It says who he fights, not what he knows: that test asks neither whether he is alarmed nor whether he sees.
inline bool SideCanBeTaken(int side) { return side == 3 || side == 4 || side == 7 || side == 8; }

// ---- when: the answer BEFORE the blow ----
// The blow itself tells the enemy: its ordinary damage goes out up to 25 ms after the touch, the stab is known an update or more later. So the answer is
// asked while the weapon comes near and kept for a moment. A hit that hurt him (Hurt) lets no new answer in for a second: the blade's own first touch
// hurts, and that blade may still go in on the answer from before it. A stab that did not kill (Spoil) ends that answer too.
constexpr uint64_t kKeepMs = takedown::kStandsMs, kSpoilMs = 1000;
constexpr int kWatched = 6;
struct Watch {
    struct One { const void* ai = nullptr; int id = -1; May may = May::None; uint64_t yes = 0, asked = 0, until = 0; } e[kWatched];
    One* Find(const void* ai, int id) { for (One& o : e) { if (o.ai == ai && o.id == id && ai) { return &o; } } return nullptr; }
    void Note(const void* ai, int id, May may, uint64_t now)
    {
        if (!ai) { return; }
        One* o = Find(ai, id);
        if (!o) {
            o = &e[0];
            for (One& x : e) { if (x.asked < o->asked) { o = &x; } }
            *o = One{};
            o->ai = ai;
            o->id = id;
        }
        o->asked = now;
        if (may != May::None && now >= o->until) { o->may = may; o->yes = now; }
    }
    May Of(const void* ai, int id, uint64_t now)
    {
        const One* o = Find(ai, id);
        return o && takedown::Stands(now, o->yes) ? o->may : May::None;
    }
    void Hurt(const void* ai, int id, uint64_t now)
    {
        Note(ai, id, May::None, now);
        if (One* o = Find(ai, id)) { o->until = now + kSpoilMs; }
    }
    void Spoil(const void* ai, int id, uint64_t now)
    {
        Hurt(ai, id, now);
        if (One* o = Find(ai, id)) { o->may = May::None; o->yes = 0; }
    }
};

// ---- the cue: once for each approach ----
constexpr float kCueM = 0.35f, kAwayM = 0.70f;   // the weapon to the nearest place that kills
constexpr uint64_t kAwayMs = 1000, kBeatMs = 130;
constexpr float kCueAmp = 0.35f;
constexpr int kCuePulseMs = 40;
struct Cue {
    struct Told { int id = -1; uint64_t near_ = 0; } t[4];   // near_ = last time the weapon was within kAwayM of him
    uint64_t second = 0;
    // each update: the enemy nearest the weapon (id < 0 = none), may, the gap. True = pulse now.
    bool Update(int id, May may, float gapM, uint64_t now)
    {
        Told* mine = nullptr;
        for (Told& x : t) {
            if (x.id >= 0 && x.id == id && gapM <= kAwayM) { x.near_ = now; }
            if (x.id >= 0 && now - x.near_ > kAwayMs) { x = Told{}; }
            if (x.id >= 0 && x.id == id) { mine = &x; }
        }
        if (id >= 0 && may != May::None && gapM <= kCueM && !mine) {
            Told* o = &t[0];
            for (Told& x : t) { if (x.id < 0) { o = &x; break; } if (x.near_ < o->near_) { o = &x; } }
            o->id = id;
            o->near_ = now;
            second = now + kBeatMs;
            return true;
        }
        if (second && now >= second) { second = 0; return true; }
        return false;
    }
};

}  // namespace assassin

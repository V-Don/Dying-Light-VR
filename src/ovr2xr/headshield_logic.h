// headshield_logic.h - round 25: the bucket on an enemy's head is a shield (Jay 2026-12-29: "Small arms do not go through it, larger weapons do. An arrow goes
// through bucket and head, sticks, and pins the bucket to the enemy. Melee hits the bucket, not the head ... The blow still knocks the enemy back and pushes it").
// Pure; tests/headshield_logic_test.cpp. The game side is headshield.cpp.
#pragma once
#include <cmath>
#include <cstdint>

namespace headshield {

// ---- the guns, by the game's item type (gamedll +6F12E0) ----
enum class Gun { None, Small, Through };   // Through = as if there were no bucket: the larger guns, and bows
inline bool HasWord(const char* s, const char* lower)
{
    for (; s && *s; ++s) {
        int i = 0;
        while (lower[i] && s[i] && (s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i]) == lower[i]) { ++i; }
        if (!lower[i]) { return true; }
    }
    return false;
}
// The scripts call submachine guns and revolvers "Pistol" too (type 18). Every revolver has the word in its item name; submachine guns stay small arms.
inline Gun GunOf(int itemType, const char* itemName)
{
    switch (itemType) {
    case 18: return HasWord(itemName, "revolver") ? Gun::Through : Gun::Small;
    case 20: return Gun::Small;
    case 19: case 21: case 22: case 23: case 24: case 32: case 34: case 35: case 37: return Gun::Through;   // revolver .. shotgun, cannon, launcher, bow, crossbow
    default: return Gun::None;
    }
}

// ---- may a shot's ray meet the bucket? One flag on the bucket, for all shots: set before the shot, by what is in the hands ----
constexpr uint64_t kFlightMs = 1500;   // an arrow on its way when the bow is put away
struct Ray {
    int last = -1;                     // the hand that pulled last, 0 right, 1 left
    uint64_t throughAt = 0;
    Gun shot = Gun::None;              // what a shot now comes from
    // pull = the triggers, 0..1. True = the bucket stops the ray.
    bool Update(const Gun in[2], const float pull[2], uint64_t now)
    {
        for (int h = 0; h < 2; ++h) { if (in[h] != Gun::None && pull[h] > 0.1f && !(pull[1 - h] > pull[h] && in[1 - h] != Gun::None)) { last = h; } }
        const Gun is = in[0] == Gun::None ? in[1] : in[1] == Gun::None || in[0] == in[1] ? in[0] : last >= 0 ? in[last] : Gun::Small;
        if (is != Gun::None) { shot = is; }
        if (is == Gun::Through) { throughAt = now; return false; }
        return !(throughAt && now - throughAt < kFlightMs);
    }
};

// ---- what a hit of the player's on a bucketed enemy does. type = the game's EDamageType (damage_type.def) ----
enum : int { kCut = 1, kBullet = 2, kBlast = 3, kPunch1 = 12, kPunchKo = 15, kArrow = 16, kBlunt = 18, kKick = 35 };
inline bool IsBlow(int type) { return type == kCut || (type >= kPunch1 && type <= kPunchKo) || type == kBlunt || type == kKick; }
enum class Do { Pass, Stop, Soft, Pin };   // Stop = no hit at all; Soft = it struck the bucket; Pin = goes through and nails it on
// head = the game says the hit is on the head; ours = our own contact says this blow met the bucket, whatever the game's line met; line = its line meets the bucket
inline Do Judge(int type, bool head, bool ours, bool line, Gun shot)
{
    if (type == kBullet) { return head && line && shot == Gun::Small ? Do::Stop : Do::Pass; }
    if (type == kArrow) { return head && line ? Do::Pin : Do::Pass; }
    return IsBlow(type) && (head || ours) ? Do::Soft : Do::Pass;
}

constexpr float kShare = 0.10f;        // what a blow on the bucket leaves of its damage: a proposal
constexpr float kPushNs = 6.0f;        // from here the enemy is pushed: as a thrown weapon's blow (weaponflight.cpp)
inline bool Pushes(float mps, float kg) { return mps * kg >= kPushNs; }

// An arrow that blows up is not there to hold anything: the pin waits this long for a blast in the same enemy
constexpr uint64_t kPinWaitMs = 150;
struct PinWait {
    uint64_t at = 0;
    void Arrow(uint64_t now) { if (!at) { at = now; } }
    void Blast() { at = 0; }
    bool Due(uint64_t now) { if (!at || now - at < kPinWaitMs) { return false; } at = 0; return true; }
};

// One blow makes one sound and one push, whoever tells of it first (our contact, or the game's hit)
constexpr uint64_t kOneBlowMs = 200;
struct Once {
    uint64_t at = 0;
    bool Take(uint64_t now) { if (at && now - at < kOneBlowMs) { return false; } at = now; return true; }
};

inline bool IsHead(const char* bone) { return HasWord(bone, "head"); }

// The record's direction may be the shot's way or against it: the way is the one that leads off from who shot. a -> b = 1.5 m before the hit to 0.25 m past it
inline bool ShotLine(const float at[3], const float dir[3], const float from[3], float a[3], float b[3])
{
    const float l = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!(l > 1e-4f) || !std::isfinite(l + at[0] + at[1] + at[2] + from[0] + from[1] + from[2])) { return false; }
    const float s = (dir[0] * (at[0] - from[0]) + dir[1] * (at[1] - from[1]) + dir[2] * (at[2] - from[2]) < 0.0f ? -1.0f : 1.0f) / l;
    for (int k = 0; k < 3; ++k) { a[k] = at[k] - 1.5f * s * dir[k]; b[k] = at[k] + 0.25f * s * dir[k]; }
    return true;
}

// ---- what strikes it, as propsound's StrikeBy counts them (metal 0, wood 1, blade 2, fist 3) ----
enum : int { kByMetal = 0, kByWood = 1, kByBlade = 2, kByFist = 3 };
// surface = the game's surface id of the part that strikes (the weapons' catalogue: 12 wood, 17 metal; -1 = not known)
inline int StrikerOf(int surface, bool sharp, bool fist)
{
    if (fist) { return kByFist; }
    if (sharp) { return kByBlade; }
    return surface == -1 || surface == 17 || surface == 18 ? kByMetal : kByWood;   // wood, plastic, rubber: the dull ones
}

}  // namespace headshield

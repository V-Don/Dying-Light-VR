// batmagnet_logic.h - a grenade tossed up is batted at the enemies (Jay 2026-12-17: "when I toss a grenade up into the air like a baseball, as it comes
// back down, I should be able to reliably connect my weapons to it ... just like the honing kick"; not knives, not thin blades). The swing is a line from the
// hand to the tip; it meets what hangs in the air where it passes it nearest. Pure; fistswap.cpp LiveTick runs it, tests/batmagnet_logic_test.cpp tests it.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

#include "heavyprop_logic.h"

namespace batmag {

using heavy::V3; using heavy::Add; using heavy::Sub; using heavy::Mul; using heavy::Dot; using heavy::Len;

constexpr float kReachM = 0.40f;                        // passing this near is a hit
constexpr float kSwingMps = 3.0f;                       // a swing, where it meets the thing: a weapon that is only carried past bats nothing
constexpr float kSideMps = 4.0f, kRiseMps = 1.5f;       // thrown, not tossed; still on its way up
constexpr float kGroundM = 0.35f;                       // this near over the ground it lies or rolls: the plain contact has it
constexpr float kLeaveMps = 14.0f, kMostMps = 20.0f;    // as a kick sends it (propkick_logic.h kAimedMps, kMaxMps)

// The weapon families (weaponphys_table.inc) with something to hit a ball with. Left out: knives, swords, machetes, sickles, saws, hooks, guns.
inline bool Bats(const char* family)
{
    static const char* const k[] = {
        "axe_bearded", "axe_double", "axe_felling", "axe_hatchet", "axe_onehand_war", "bat_alu", "bat_nailed", "bat_wood", "baton", "branch", "cane", "chicken_stick",
        "crowbar", "frying_pan", "gnome", "golf_club", "guitar", "hammer_claw", "hockey_stick", "mace", "mace_2h", "nightstick", "paddle", "pick", "pickaxe", "pipe",
        "pipe_fitting", "plank", "plank_nailed", "rake", "rebar", "rebar_bar", "saw_on_stick", "scepter", "shovel", "shovel_military", "signpost", "skullmace", "sledge",
        "sledge_spiked", "spiked_club", "warhammer_1h", "wrench", "wrench_blade" };
    for (const char* f : k) { if (family && std::strcmp(f, family) == 0) { return true; } }
    return false;
}

// What the log says of a drawn weapon. Test 20: a hidden rifle (type 21) was called a bat without a tip. Only a melee weapon (types 11-17) owes one.
enum class Say { NoBat, Bat, NoTip };
inline Say SayOf(int type, bool tipRead, bool bats) { return tipRead ? (bats ? Say::Bat : Say::NoBat) : type >= 11 && type <= 17 ? Say::NoTip : Say::NoBat; }

// What is moved by a hand or a weapon: the classes by their vtables in gamedll. World = a dropped item; Live = thrown, its own fuse or touch runs.
// BT2: Decoy was missing. A firecracker lights itself when it is thrown and flies as one, so no bat ever saw it. Enemies' spit stays out.
enum class LiveClass { No, World, Live, Firecracker };
inline LiveClass LiveClassOf(uintptr_t vtRva)
{
    switch (vtRva) {
    case 0x153F4E0: return LiveClass::World;        // DroppedItem
    case 0x178D800: return LiveClass::Firecracker;  // Decoy
    case 0x1793AC0:                                 // Grenade: grenades, dynamite, the bottles of water and fuel
    case 0x17971D8:                                 // MolotovCocktail
    case 0x1796438:                                 // Mine
    case 0x1798A18:                                 // ProximityGrenade
    case 0x1797A20:                                 // PoisonBomb
    case 0x1790DB8:                                 // DeveloperGrenade
    case 0x1792720:                                 // Flare
    case 0x179E468: return LiveClass::Live;         // ThrowableObject
    default: return LiveClass::No;
    }
}

// Tossed up and hanging there or coming down.
inline bool Tossed(V3 v) { return v.x * v.x + v.z * v.z < kSideMps * kSideMps && v.y < kRiseMps; }

struct Line { V3 hand, tip; };
struct Near { float d = 1e9f, t = 0.0f, s = 0.0f; };    // how near; where along the weapon (0 hand, 1 tip); when between the two updates (1 = now)
inline Near At(V3 p, const Line& l)
{
    const V3 ab = Sub(l.tip, l.hand);
    const float l2 = Dot(ab, ab), t = l2 > 1e-6f ? std::fmax(0.0f, std::fmin(1.0f, Dot(Sub(p, l.hand), ab) / l2)) : 0.0f;
    return { Len(Sub(p, Add(l.hand, Mul(ab, t)))), t, 1.0f };
}
inline V3 Mix(V3 a, V3 b, float s) { return Add(a, Mul(Sub(b, a), s)); }

// One update: the weapon went from `was` to `now`, the thing from p0 to p1. True = this is the hit. Touching is a hit at once; passing within reach is one
// when the weapon has been at its nearest, so that the blow falls where the eye expects it.
inline bool Meets(const Line& was, const Line& now, V3 p0, V3 p1, float touchM, Near* out, float reachM = kReachM)
{
    constexpr int kSteps = 12;
    Near best;
    for (int i = 0; i <= kSteps; ++i) {
        const float s = static_cast<float>(i) / kSteps;
        Near n = At(Mix(p0, p1, s), { Mix(was.hand, now.hand, s), Mix(was.tip, now.tip, s) });
        n.s = s;
        if (n.d < best.d) { best = n; }
    }
    *out = best;
    return best.d <= touchM || (best.d <= reachM && best.s < 1.0f);
}
// Forward or across, not the weapon being drawn back. look = the level way the player looks.
inline bool Forward(V3 contact, V3 look) { return Dot(contact, look) > -0.3f * Len(contact); }
inline float Leaves(float contactMps) { return std::fmax(kLeaveMps, std::fmin(kMostMps, 1.6f * contactMps)); }

// ---- props (BT1, Jay: "Yes, build batting props"; propbat.cpp) ----
constexpr float kPropMaxKg = 5.0f, kArmKg = 2.5f, kPropTouchM = 0.15f, kPropSizeM = 0.20f;
// How fast a prop leaves. A light one as a grenade does (14-20 m/s); a heavy one by the two weights, about 9 m/s at 5 kg from a bat of 1 kg.
inline float PropLeaves(float contactMps, float propKg, float toolKg)
{
    const float m = std::fmax(0.0f, propKg), M = std::fmax(0.1f, toolKg) + kArmKg;
    const float most = kMostMps - (kMostMps - 11.0f) * std::fmin(1.0f, m / kPropMaxKg);
    return std::fmin(most, Leaves(contactMps) * std::sqrt(M / (M + m)));
}
// Where to ask the aim rule for an enemy: the look first, then to its sides; each a flat, a middle and a high arc, for the rule's own cone is 12 degrees and a
// slow throw reaches far only by a high one. i from 0; false = no more.
constexpr float kLoftDeg = 8.0f;                        // nobody there: the look, this much up
inline bool Fan(int i, float* yawDeg, float* loftDeg)
{
    static const float kYaw[] = { 0.0f, 10.0f, -10.0f, 20.0f, -20.0f }, kLoft[] = { kLoftDeg, 24.0f, 40.0f };
    if (i < 0 || i >= 15) { return false; }
    *yawDeg = kYaw[i / 3];
    *loftDeg = kLoft[i % 3];
    return true;
}
// The level look turned by yaw, raised by loft, at this speed.
inline V3 Way(V3 look, float yawDeg, float loftDeg, float mps)
{
    const float l = std::sqrt(look.x * look.x + look.z * look.z);
    if (!(l > 1e-4f)) { return {}; }
    const float x = look.x / l, z = look.z / l, y = yawDeg * 0.01745329f, p = loftDeg * 0.01745329f, c = std::cos(y), s = std::sin(y), level = std::cos(p) * mps;
    return { (c * x + s * z) * level, std::sin(p) * mps, (c * z - s * x) * level };
}

}  // namespace batmag

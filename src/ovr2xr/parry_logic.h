// parry_logic.h - PE2 (Jay 2026-12-30: "Make the parry window a bit easier ... a slider option in the menu for combat parrying, to adjust the size or time from
// hard to easy"). One number, 1 hard .. 10 easy: how near is a contact, how early may it start, how fast must the weapon move. 3 = as it was until test 28.
// Test 28: of 28 hits taken 9 came past the weapon or the hand at 7 to 35 cm, 2 were met 0.5 s before. Pure; tests/parry_logic_test.cpp.
#pragma once
#include <cmath>

namespace parry {

struct Ease { float reachM, parryS, blockS, tipMps; };
constexpr float kEasyMin = 1.0f, kEasyMax = 10.0f, kEasyDefault = 5.0f;
inline Ease Of(float easy)
{
    struct Row { float at; Ease e; };
    constexpr Row k[] = { { 1.0f, { 0.02f, 0.12f, 0.30f, 1.5f } }, { 3.0f, { 0.05f, 0.20f, 0.40f, 1.0f } }, { 5.0f, { 0.15f, 0.32f, 0.55f, 0.8f } }, { 10.0f, { 0.35f, 0.65f, 0.90f, 0.4f } } };
    if (!(easy > k[0].at)) { return k[0].e; }
    for (int i = 1; i < 4; ++i) {
        if (easy > k[i].at) { continue; }
        const float t = (easy - k[i - 1].at) / (k[i].at - k[i - 1].at);
        const Ease &a = k[i - 1].e, &b = k[i].e;
        return { a.reachM + t * (b.reachM - a.reachM), a.parryS + t * (b.parryS - a.parryS), a.blockS + t * (b.blockS - a.blockS), a.tipMps + t * (b.tipMps - a.tipMps) };
    }
    return k[3].e;
}
// A contact counts from its start, or from the last quick move while it lasts: with a wide reach the weapon is often near his arm before he strikes.
inline bool Fresh(bool touching, float wasMps, float mps, float tipMps) { return !touching || (wasMps < tipMps && mps >= tipMps); }

}  // namespace parry

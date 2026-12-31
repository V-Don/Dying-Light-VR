// headshield.h - round 25: the bucket on an enemy's head is a shield (headshield_logic.h has the rules; headwear.h says who wears one). Plugin side.
// Small arms stop at it, larger guns go through it, an arrow goes through and pins it, a blow strikes the bucket and not the head. Log: [BUCKET].
#pragma once
#include <cstdint>

namespace dlvr {

// Each update, game thread, player 0 = everything is let go. Puts the two hooks in when the first bucket is seen on a head.
void HeadShieldTick(uintptr_t player);

// A blow of ours, game thread. at = where it met him, way = the way it went (any length). False = it did not meet a bucket: an ordinary blow.
// True = it did: the bucket rocks and rings, and he is pushed if it was hard enough; the caller deals HeadShieldShare() of the damage and sticks nothing in.
struct HeadBlow { const char* mesh = nullptr; bool sharp = false, fist = false, push = true; float mps = 0.0f, kg = 0.0f; };
bool HeadShieldBlow(uintptr_t player, void* ai, const char* bone, const float at[3], const float way[3], const HeadBlow& b);
float HeadShieldShare();

// Around the game's own melee hit call (physdmg.cpp): what our contact says this blow met. ai null = no contact of ours.
void HeadShieldSwing(void* ai, bool bucket, const char* mesh);
void HeadShieldSwingEnd();
bool HeadShieldSoftened(const void* ai);   // the hit call that has just come back struck his bucket: its damage says nothing about the weapon

}  // namespace dlvr

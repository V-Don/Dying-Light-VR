// headwear.h - N3 / K4: a bucket goes over a head, a tyre onto the shoulders; a zombie's and the player's (headwear_logic.h has the rules). The prop keeps its
// physics: our joint holds it to the head, and it and that body pass through each other. A zombie that wears a bucket does not see the player. A pull takes it
// off. Plugin side, game thread, except the two at the end. Log: [HEAD].
#pragma once
#include <cstdint>

namespace dlvr {

extern bool PropOverHead;   // prop_over_head - DEFAULT ON (needs prop_open_real and prop_shape_fit to be more than a picture)
extern bool BlindProbe;     // blind_probe - B1 (2026-12-18): log only, [BLIND] who asks a bucketed zombie's "is the player hidden" question. DEFAULT ON

void HeadWearTick(uintptr_t player);                                      // player 0 = everything is let go
void HeadWearHeld(void* obj, int id, int body, float kg, const char* mesh);   // a hand took it (off a head too)
bool HeadWorn(const void* obj);                                           // it sits on a head now: nothing of ours strikes, kicks or pushes it
bool HeadWearPasses(const void* obj);                                     // the player's own head is let into it now

// ---- BH0 (round 25): the bucket on an ENEMY's head, for weapons, shots and arrows. Both DLLs, game thread. ai = the enemy's object as BodyGrabAisNear gives it.
// What goes over a head (headwear_logic.h KindOf): buckets, baskets, tubs, tool boxes. A tyre and what the player wears are not told here. wicker = small arms go
// through it (HD1).
struct HeadBucket { void* ai = nullptr; void* obj = nullptr; int id = -1; char mesh[64] = {}; float kg = 0.0f; bool pinned = false, wicker = false; };
struct HeadBucketHit {
    HeadBucket b;
    float at[3] = {}, n[3] = {};   // where the line goes into its wall, world; n = out of that wall, unit length
    float t = 0.0f;                // how far along the line, 0..1
    float throughM = 0.0f;         // how much of that wall the line goes through
};
bool HeadBucketOn(void* ai, HeadBucket* out);                             // out may be null
// Does the line a -> b meet a bucket on a head? ai null = anybody's, the first on the line. radius = half the thickness of what goes along it (0 = a shot).
// Its fitted boxes, where it is drawn now. A line that starts inside a wall does not meet THAT wall.
bool HeadBucketLine(void* ai, const float a[3], const float b[3], float radius, HeadBucketHit* out);
bool HeadBucketPin(void* ai);                                             // an arrow went through bucket and head: no hand and no fall takes it off now
// A blow met it: where, which way, how hard (N s). It rocks on the head and does not come off. False = there is no bucket on that head.
bool HeadBucketStruck(void* ai, const float at[3], const float dir[3], float impulseNs);
bool HeadWearSeating(const void* obj, const void* ai);                    // BH1: it is going onto this enemy's head, or worn: this contact is no hit and no damage
bool HeadWearMouthDown(const void* obj);                                  // BH2: a bucket in a hand, upside down enough to go over a head
// BH2: let go now with its weight at `from` and the speed v: does it come down on the head of one of these? walk = how each goes (m/s). True = v is turned onto
// that head (along the ground only), land = the top of it then, which = whose. The arc's picture and the let-go both ask this.
bool HeadWearAim(uintptr_t player, const void* obj, const float from[3], float v[3], void* const* ais, const float (*walk)[3], int n, float land[3], int* which, float* timeS);
bool HeadWearTopOf(void* ai, float top[3]);                             // AT1: the top of this one's head now. False = not readable
bool HeadWearPinned(const void* obj);                                   // this object is a pinned bucket: a hand cannot take it

// any thread
bool HeadWearAtHand(int hand);   // 0 right, 1 left: the palm is on something a ZOMBIE wears: the grip is for that, not for the zombie
bool HeadWearAtOwn(int hand);    // the empty palm is on what the PLAYER wears: a grip there is for that, not for a holster
float HeadWearDark();            // 0..1: how much of the player's view a thing over the head takes

}  // namespace dlvr

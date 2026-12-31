// proparc.h - C: a held prop shows where it will land, and goes there; an enemy near it draws it (proparc_logic.h). [PROPARC]
#pragma once
#include <cstdint>

namespace dlvr {

extern bool PropThrowArc;   // prop_throw_arc - DEFAULT ON

struct ArcHeld { void* obj = nullptr; int id = -1, body = -1; float kg = 0.0f; };   // one hand's; obj null = nothing to throw in it
void PropArcTick(uintptr_t player, const ArcHeld held[2]);                 // game thread, each update
// Game thread, as the last hand lets go of obj (AT1): v (m/s) becomes the speed of the arc that was shown, solved to the place or the enemy it ended at. No arc:
// the hand's own speed, from 4 m/s with the weapons' and grenades' aim help. Threw = v changed. Dropped = the hand hardly moved (DR1): v is a fall's. contacts = what it touches: standing and hardly moved it is put
// down. *still = take its spin away (a bucket keeps its mouth down). Logs one line a throw.
enum class ArcOff { Own, Threw, Dropped };
ArcOff PropArcLetGo(uintptr_t player, void* obj, int id, int body, const float from[3], float v[3], int contacts, bool* still);
bool PropArcClose(const void* obj, const float at[3]);   // it left the hand less than 3 s ago, at arm's length of here and from no height: it hurts, it does not kill
// Submit thread: this hand's arc in the rendered view's right / up / back frame (as GloveArc): the hand, the landing place, *on = 1 when an enemy is there,
// *bowM = how far the path stands above the straight line between them.
bool PropArcRead(int hand, float palm[3], float land[3], float* on, float* bowM);

}  // namespace dlvr

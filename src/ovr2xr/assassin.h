// assassin.h - the weapon's side of an assassination: asks who can be taken while a melee weapon comes near (TakedownCheck), gives the cue, and turns a stab or
// a heavy blow the weapon rules have judged into the kill (TakedownKill). Rules: assassin_logic.h. Off with takedown_by_hand. Game thread.
#pragma once
#include <cstdint>

namespace dlvr {

// each player update, before the stabs and the weapon bodies
void AssassinTick(uintptr_t player, const bool handEmpty[2], const int heldType[2]);

// stabstick.cpp: a blade sits in this body now. outW = its way out, unit. True = the kill was sent.
bool AssassinStab(int hand, uintptr_t player, void* ai, int id, const char* mesh, const char* bone, const float at[3], const float outW[3]);

// weaponbody.cpp: a melee weapon's contact was judged. blunt = a blunt blow, else an edge (or a touch); hurts = it has ordinary damage; at = where, way = the way it went, both world;
// mps = into the surface. True = the kill was sent: the ordinary damage must not go out as well.
bool AssassinBlow(int hand, uintptr_t player, void* ai, int id, const char* mesh, int bone, bool blunt, bool hurts, const float at[3], const float way[3], float mps, float joule);

}  // namespace dlvr

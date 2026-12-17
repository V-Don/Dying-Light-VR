// propkick.h - K1 (plan 2026-12-15-one-sword-one-rifle-one-hold.md section 10): the game's kick, dropkick and slide, and a real foot with a tracker on it,
// hit props, items, live charges and what already lies on the ground as a ragdoll. The game's own hit on enemies is untouched: one that stands is never
// pushed here. Plugin side, game thread. Log: [KICK]. Rules: propkick_logic.h.
#pragma once
#include <cstdint>

namespace dlvr {

extern bool PropKick;   // prop_kick - DEFAULT ON (off = no kick of ours at all; heavy_kick off = foot trackers kick nothing)
extern bool KickMagnet; // kick_magnet - N1: a kick takes the best thing in a zone before the feet, also out of the air. DEFAULT ON (needs prop_kick)

void PropKickTick(uintptr_t player);          // before the player's run is looked at
bool PropKickedJust(const void* obj);         // within the last 0.7 s: the body that follows the leg does not hit it a second time

}  // namespace dlvr

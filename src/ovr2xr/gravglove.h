// gravglove.h - gravity gloves (Jay 2026-12-17): an open, empty hand whose palm points at a weapon lying about makes it glow; the grip takes hold of it from
// afar; a yank or a flick of the wrist sends it flying to that hand; the hand opens and closes again to catch it. Either hand. Rules: gravglove_logic.h.
// Never in the way of the fists: a fast hand, an enemy within 1.2 m or one in front of the palm lets nothing glow, and a blow lets go of it at once.
// Setting: gravity_gloves. Log: [GLOVE].
#pragma once
#include <cstdint>

namespace dlvr {

extern bool GravityGloves;   // gravity_gloves - DEFAULT ON

void GravGloveTick(uintptr_t player);                                                        // game thread, RegripTick
void GravGlovePoll(bool leftOwned, bool rightOwned, bool& withholdL1, bool& withholdR1);   // pad thread, RegripPoll
bool GravGloveHandOn(int hand);             // any thread: this closed hand has hold of a thing from afar - no fist
bool GravGloveHas(const void* obj);         // game thread: it is on its way to a hand: nothing else strikes it

}  // namespace dlvr

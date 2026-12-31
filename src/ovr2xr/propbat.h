// propbat.h - BT1 (Jay 2026-12-29: "Yes, build batting props"): a prop tossed up is batted at the enemies, as a grenade is (batmagnet_logic.h has the rules).
#pragma once

namespace dlvr {

struct WeaponTool;
extern bool PropBatting;   // prop_batting (physsettings.inc) - DEFAULT ON

// Game thread, once an update for a hand with a weapon, before anything else strikes with it. True = this swing has a prop, on its way to it or just hit: nothing
// else is pushed with the weapon in this update.
bool PropBatStep(unsigned long long player, int hand, const WeaponTool& t);
void PropBatNone(int hand);              // no weapon there
bool PropBatOwns(const void* obj);       // the bat's in this swing: the weapon's other contacts leave it alone

}  // namespace dlvr

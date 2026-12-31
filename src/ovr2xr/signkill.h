// signkill.h - SG1: a takedown by a move of both hands beside the enemy's head (signkill_logic.h). [SIGN]
#pragma once

namespace dlvr {

extern bool TakedownSigns;   // takedown_signs - DEFAULT ON. Needs takedown_by_hand

// Game thread, each player update, after the grips' own steps (pushgrab.cpp). grabbed = an enemy holds the player.
void SignKillTick(double now, bool grabbed);
// The sign is open at this enemy: a hand that brushes it is no shove.
bool SignKillOwns(const void* ai);
// MZ1: this free hand's place on the head of an enemy that can be taken, as of the last tick. palm = where the grip point goes, skin = the head's own surface
// there, w = how far the hand is drawn to it (0 .. 1). Game thread. False = none.
struct KillZone { void* ai = nullptr; int id = 0; float palm[3] = {}, skin[3] = {}, rot[9] = {}; float w = 0.0f, gap = 99.0f; bool reach = false; };   // rot = the drawn hand's basis there, gap = the real palm to it
bool SignKillZone(int hand, KillZone* out);
// MZ2: where that hand goes on this enemy's head now (one that is held or about to be). Game thread
bool SignKillLay(void* ai, int hand, int can, float palm[3], float rot[9]);
// Any thread: a red haze in the view's frame and its size: 0 / 1 = this hand's place, from 2 on an enemy farther off that can be taken. False = nothing to show.
constexpr int kKillHazes = 6;
bool SignKillZoneRead(int i, float land[3], float* sizeM);

}  // namespace dlvr

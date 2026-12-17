// handpass.h - a weapon goes from hand to hand, and a hand that keeps a weapon keeps it where it holds it (2026-12-16, one-sword plan section
// 13: M3 + M4; decisions in handpass_logic.h).
// M3: the empty hand near a weapon the other hand holds, or near one let go within the last 0.5 s, takes it with its grip. The
// hand that has it now feels a buzz; being near feels like nothing (Jay: too much of it around the holsters already).
// M4: two hands on a weapon, the one at its main grip lets go: the other holds on. The game's item moves to that hand's slot, but it is drawn
// in the hold it had (a gun's trigger is dead there); the free hand takes the main grip again and the other hand is the support again.
// W3: held off its grip it hangs by its own weight and balance (balance_logic.h: the heavy end sinks and swings a little), and a second hand closed
// on it steers it from there. Log: [HOLD].
// The holsters, the reload, the two-handed grips, lids, loot and props own a press first. Log: [PASS]. Setting: weapon_hand_pass.
#pragma once
#include <cstdint>

namespace dlvr {

extern bool WeaponHandPass;   // weapon_hand_pass - DEFAULT ON; off = no magnet, and a let-go hands a two-handed weapon over to the main grip

void HandPassTick(uintptr_t player);                                                        // game thread, RegripTick
void HandPassPoll(bool leftOwned, bool rightOwned, bool& withholdL1, bool& withholdR1);   // pad thread, RegripPoll
// Game thread, a weapon about to be put down by `hand` (TwoHandKeepsOnLetGo): the other hand is on it -> it has it now. True = no drop.
bool HandPassOnLetGo(int hand);
// boneblend's item placement, each hand's item just before it is written: w = its Holder's world. A kept hold replaces it.
void HandPassPlace(int hand, uintptr_t inv, float w[12]);
bool HandPassLeftHandBusy();   // any thread: the left hand has hold of a weapon, a part of one or a small thing - its trigger is not the grapple
bool HandPassHandOn(int hand);        // any thread: this empty hand is on the other hand's weapon, or taking one - no fist
bool HandPassKept(int hand);          // any thread: the hand holds its weapon elsewhere than at the main grip
bool HandPassTriggerDead(int hand);   // any thread: and it is a gun - it does not fire
// Pad thread: this hand's weapon just went to the other hand while it held on: its closed grip counts as a press. Until HandPassPressUsed.
bool HandPassPressAgain(int hand);
void HandPassPressUsed(int hand);
void HandPassNoteDrop(int hand, void* dropped, int type);   // fistswap's toss: the DroppedItem it became
// boneblend's LEFT-TWOHAND block: how far from the bore the right hand steadies a left gun; whether it does (bore = world, from the left hand).
float HandPassSteadyRadius();
void HandPassSteady(bool on, const float leftHand[3], const float bore[3]);
bool HandPassPin(int side, float pos[3]);   // a hand closed on the other hand's weapon is drawn on it (offhand.cpp's pin)
// M6, the arm solve (boneblend.cpp): an open hand stops at the weapon in the other hand (handstop_logic.h). arm 0 = right; palm / tip = from the wrist
// target T, which is moved. Setting: hand_stops_at_weapon.
extern bool HandStopsAtWeapon;
void HandPassStop(int arm, bool empty, const float palm[3], const float tip[3], float T[3]);

}  // namespace dlvr

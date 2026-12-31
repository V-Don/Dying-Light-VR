// takedown.h - round 23, B: who can be killed at once by hand, and the kill (Jay 2026-12-29: "let's go ahead and build that base model in"). Rules:
// takedown_logic.h. The camera is never touched and none of the game's finishers is started: the kill is the game's own hit, only strong enough.
// Game thread. takedown_by_hand switches it with the kill from the grip.
#pragma once

namespace dlvr {

// TK1: has it noticed the player (takedown::Aware)? Asked once the game's own test (+BE37E0), which does not look at that, has said yes.
bool TakedownAware(void* ai);
// May this enemy be taken now? A takedown::Can as an int: 0 no, 1 assassinate, 2 execute. Cheap: the same enemy is looked at again after 50 ms at the earliest.
// Ask BEFORE the blow's own damage goes out: it wakes the enemy. The answer stands takedown::kStandsMs for TakedownKill.
int TakedownCheck(void* ai, void* player);

// EX1. Is it stunned (the game's own ConfusionModule)? > 0 yes, 0 no, -1 not readable.
float TakedownStunned(void* ai);
// PE1. A timed parry met this enemy's blow: for takedown::kParriedMs it can be executed. Open = it still can.
void TakedownParried(void* ai);
bool TakedownParryOpen(void* ai, int id);
// A hand holds it by the head since it could be taken: `can` stands for as long as this is called (each player update).
void TakedownKeep(void* ai, int can);
// For the log: stunned, its kind, the skill.
void TakedownStunWords(void* ai, void* player, char* out, int n);

// AS1, for the log: why it was None when it was last asked about (or now, if that is long ago), in words with the numbers behind them.
// True = the player has been noticed or stands in front: an ordinary fight, not an attempt.
bool TakedownWhy(void* ai, void* player, char* out, int n);

// Kills it: the damage, the x-ray with its slow motion, the log. can = what TakedownCheck said; hand 0 = right; with = the weapon's name (log); bone = where;
// at = the place (world); blow = the way the blow went (any length). 0 = nothing happened, *why says why; 1 = the hit was sent, it is not dead yet; 2 = dead.
int TakedownKill(int can, int hand, void* ai, void* player, const char* with, const char* bone, const float at[3], const float blow[3], const char** why);

// pushgrab.cpp: a stagger of ours reached this enemy (what we know of its state without the game's stun byte); once per player update.
void TakedownNoteStagger(void* ai, void* player);
void TakedownTick();

}  // namespace dlvr

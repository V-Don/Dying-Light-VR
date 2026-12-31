// takedown_logic.h - H, the takedown by hand (Jay 2026-12-29: "sneak behind zombies, wrap our arm around them, and stab them in the chest"). With the game's own
// takedown skill: a hand closed on the neck, shoulders or chest of an enemy that does not know of the player holds it QUIETLY - no shove, no stumble, no struggle.
// While it is held, the other hand's blade in the chest, neck or head kills it. The game decides who can be taken so (its own test, gamedll +BE37E0): the skill,
// the kind of enemy, its side, and that the player is behind it. It does NOT ask whether the enemy knows of the player (TK1): Aware below does.
// Pure; tests/takedown_logic_test.cpp.
#pragma once

namespace takedown {

// TK1. The game's alarm level: 0 none, 1 low, 2 medium (it heard something and looks for it), 3 high (it has seen the player, or fights). -1 = not readable: no
// opinion, the game's test stands alone. One with a bucket over its head for kLostS does not know where the player is, whatever its level (the game's own hearing
// trusts what an enemy saw for 5 s).
constexpr int kAlarmHigh = 3;
constexpr float kLostS = 5.0f;
inline bool Aware(int alarm, float blindS) { return alarm == kAlarmHigh && !(blindS >= kLostS); }

constexpr double kHoldS = 8.0;       // the arm holds it this long, then it fights
constexpr float kDamage = 20000.0f;   // with a blade in the chest: more than any enemy that can be taken so has

// handcoll's bones: 1 spine1, 2 spine3, 3 head, 4 / 5 the upper arms: what an arm laid around it from behind closes on
inline bool ArmAround(int bone) { return bone >= 1 && bone <= 5; }
inline bool Has(const char* s, const char* w)
{
    for (; s && *s; ++s) {
        int i = 0;
        while (w[i] && (s[i] | 32) == w[i]) { ++i; }
        if (!w[i]) { return true; }
    }
    return false;
}
// the bone a blade went into, by the mesh's own name
inline bool Vital(const char* bone) { return Has(bone, "spine") || Has(bone, "neck") || Has(bone, "head") || Has(bone, "clav") || Has(bone, "chest"); }

enum class Stab { NotHeld, SameHand, NotVital, Kill };
inline Stab Judge(bool held, bool sameHand, bool vital) { return !held ? Stab::NotHeld : sameHand ? Stab::SameHand : !vital ? Stab::NotVital : Stab::Kill; }

// ---- Round 23, B: without a grip (takedown.h). Assassinate = from behind on one that does not know; the game's own test says when. Execute = on a stunned one ----
enum class Can { None = 0, Assassinate = 1, Execute = 2 };   // crosses the plugin seam as an int
inline const char* CanName(Can c) { return c == Can::Assassinate ? "ASSASSINATE" : c == Can::Execute ? "EXECUTE" : "none"; }
// EX1: STUNNED = the game's ConfusionModule of that enemy (AI +0xC78) holds a value over 0 (+0x78). Its three stun bonuses (StunnedDamageMul,
// StunnedDamageMulChargeAttack, StunnedCritChanceMul: +BB8AB1, +BBC1BD) ask exactly that. The byte +0x14B9, taken for the stun until test 22, never changed in
// that log: it says whether this KIND can be finished from the front (a goon: no).
struct Ask { bool enemy = false, dead = true, gameSaysTake = false, gameTest = false, stunned = false, frontKind = false, frontSkill = false, parried = false; };   // enemy = the game's own friend / foe test; gameTest = +BE37E0 alone, without Aware
inline Can Decide(const Ask& a)
{
    if (!a.enemy || a.dead) { return Can::None; }
    if (a.gameSaysTake) { return Can::Assassinate; }
    return a.frontKind && ((a.stunned && a.frontSkill) || a.parried) ? Can::Execute : Can::None;
}
// PE1 (Jay 2026-12-30: "yes to the parry execution ... parrying human enemies is still very hard in VR, we should provide a feature to allow faster kills, if one
// can parry properly"): a timed parry opens him for this long, without the skill. A kind the game never finishes from the front (a goon) stays closed.
constexpr unsigned long long kParriedMs = 4000;
inline bool ParryOpen(unsigned long long now, unsigned long long parried) { return parried != 0 && now >= parried && now - parried <= kParriedMs; }
// ---- AS1: why not? The game's own test (+BE37E0) in its order, for the log. -1 = that could not be read: it is not the one named ----
struct Facts {
    int enemy = -1, dead = -1, skill = -1, human = -1, humanSkill = -1;   // 1 yes, 0 no. skill = FinisherBackEnabled, humanSkill = FinisherBackHumanEnabled
    int state = -1;          // [AI + 0xC24]: the test refuses 5 and 7 .. 11
    int busy = -1;           // the player's flag +0x1224
    float wait = -1.0f;      // the player's timer: it must have run out
    int side = -1;           // [AI + 0x140]: 3, 4, 7, 8
    float deg = -1.0f;       // between the way he faces and the way the player faces: under 50 = the player is behind him
    int game = -1;           // what the whole test said
    int alarm = -1;          // ours (Aware)
    float blindS = -1.0f;
};
enum class Why { Open, NotEnemy, Dead, NoSkill, NoHumanSkill, State, PlayerBusy, Wait, Side, NotBehind, Kind, Noticed };
constexpr float kBehindDeg = 50.0f;
inline Why WhyNot(const Facts& f)
{
    if (f.enemy == 0) { return Why::NotEnemy; }
    if (f.dead == 1) { return Why::Dead; }
    if (f.game != 1) {
        if (f.skill == 0) { return Why::NoSkill; }
        if (f.human == 1 && f.humanSkill == 0) { return Why::NoHumanSkill; }
        if (f.state == 5 || (f.state >= 7 && f.state <= 11)) { return Why::State; }
        if (f.busy == 1) { return Why::PlayerBusy; }
        if (f.wait > 0.0f) { return Why::Wait; }
        if (f.side >= 0 && f.side != 3 && f.side != 4 && f.side != 7 && f.side != 8) { return Why::Side; }
        if (f.deg >= kBehindDeg) { return Why::NotBehind; }
        return Why::Kind;   // what is left of the test: the enemy's own value 0x257, or it is in something (a car, a game)
    }
    return Aware(f.alarm, f.blindS) ? Why::Noticed : Why::Open;
}
inline const char* WhyName(Why w)
{
    switch (w) {
    case Why::Open: return "he CAN be taken now, but could not before the blow";
    case Why::NotEnemy: return "no enemy of the player";
    case Why::Dead: return "dead already";
    case Why::NoSkill: return "the takedown skill is NOT unlocked";
    case Why::NoHumanSkill: return "a human: the takedown skill for humans is NOT unlocked";
    case Why::State: return "the game allows it in no such state of his";
    case Why::PlayerBusy: return "the player is busy with something else (the game's flag)";
    case Why::Wait: return "the game's own wait after the last one";
    case Why::Side: return "his side is none the game allows";
    case Why::NotBehind: return "the player is not BEHIND him";
    case Why::Noticed: return "he has NOTICED the player";
    default: return "his KIND, or what he is doing now, does not allow it";
    }
}
// Which place counts and which blow: assassin_logic.h.
// The blow itself wakes it: an answer stands this long for the kill that follows it. The one time, for the weapon's side too.
constexpr unsigned long long kStandsMs = 350;
inline bool Stands(unsigned long long now, unsigned long long yes) { return yes != 0 && now >= yes && now - yes <= kStandsMs; }
// MZ1 (test 29: the alarm level went 1 - 3 - 1 several times a second, 121 changes in 5 minutes, and the grips came between two of them): a yes stays this long.
constexpr unsigned long long kKeepBehindMs = 2000, kKeepStunMs = 1000;
inline Can Latched(Can is, Can real, unsigned long long now, unsigned long long realAt)
{
    if (is != Can::None || real == Can::None || realAt == 0 || now < realAt) { return is; }
    return now - realAt <= (real == Can::Execute ? kKeepStunMs : kKeepBehindMs) ? real : Can::None;
}
inline float KillDamage(float health) { return health > 0.0f && health < 1.0e6f && health * 4.0f > kDamage ? health * 4.0f : kDamage; }   // health < 0 = not readable

}  // namespace takedown

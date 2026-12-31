// alive_logic.h - PF1 (round 26): does an object still live, without a walk through all of them. Pure; bodygrab.cpp reads, tests/alive_logic_test.cpp runs this.
// The engine's own lookup by id (+238E80, read 2026-12-29) looks in the level's tree and, when the id is not there, goes through the list of EVERY object
// (node +30 = the next one) and compares level (+48) and id (+50): milliseconds for one that is dead, and for a live one that is not in the tree. That list only
// grows in a session. The list is linked both ways (+28 = the one before; put in at +238358 and +25124C, taken out at +2385AD and +134B7C, the only two places):
// whoever is taken out is dropped by both neighbours. So the node itself answers: do its neighbours still name it?
#pragma once
#include <cstdint>

namespace alive {

enum class Say { Dead, Alive, Ask };   // Ask = not clear from here: the engine is asked, as before

// What was read. node = object +20. A neighbour that is not there (0) says nothing.
struct Seen {
    uintptr_t gso = 0, node = 0, owner = 0;      // owner = node +20: must lead back
    uintptr_t level = 0, myLevel = 0;            // node +48, and the player's
    int id = -1;
    uint64_t flags = 0;                          // node +40
    uintptr_t prev = 0, next = 0;
    uintptr_t prevNext = 0, nextPrev = 0;        // what the neighbours name
    uintptr_t prevNextNext = 0;                  // ... and the one the neighbour before names instead of it
};
constexpr uint64_t kGoing = 1ull << 33;          // the tree skips it, the list does not: the engine's word counts
inline Say Judge(const Seen& s, int id)
{
    if (!s.node || s.owner != s.gso || s.id != id || !s.myLevel || s.level != s.myLevel) { return Say::Dead; }
    if (s.flags & kGoing) { return Say::Ask; }
    if (!s.prev && !s.next) { return Say::Ask; }
    const bool a = !s.prev || s.prevNext == s.node, b = !s.next || s.nextPrev == s.node;
    if (a && b) { return Say::Alive; }
    const bool noA = !s.prev || s.prevNext != s.node, noB = !s.next || s.nextPrev != s.node;
    if (!(noA && noB)) { return Say::Ask; }      // one says yes, one no: a neighbour is being taken out this moment, on another thread
    // the same moment, seen from the last one in the list: its new neighbour still names the one that goes, and that one still names it
    return s.prev && s.prevNextNext == s.node ? Say::Ask : Say::Dead;
}

// Checked against the engine's word before it is trusted: the first kProveAlive that live and kProveDead that do not. One contradiction ends it.
constexpr int kProveAlive = 200, kProveDead = 12;
struct Trust {
    int alive = 0, dead = 0;
    bool off = false;
    bool Prove(Say s) const { return !off && (s == Say::Alive ? alive < kProveAlive : s == Say::Dead ? dead < kProveDead : false); }
    // engine = what it said. False = a contradiction, now
    bool Take(Say s, bool engine)
    {
        if (s == Say::Ask) { return true; }
        if ((s == Say::Alive) != engine) { off = true; return false; }
        ++(s == Say::Alive ? alive : dead);
        return true;
    }
};

}  // namespace alive

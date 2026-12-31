// heldkeep_logic.h - what a hand holds stays in that hand. The game readies every throwable, medkit and drink in its RIGHT hand slot and puts
// "the last weapon" back there afterwards: a gun kept by the other hand jumps slots or is cleared, a gun in the right hand is not given back.
// Only an own selection (a draw, a holster, a drop, a pass) or the player's choice (D-pad, wheel) changes what a hand should hold. Pure.
#pragma once
#include <cstdint>

namespace dlvr::heldkeep {

constexpr double kAfterMs = 2500.0;   // the game gives its "last weapon" back up to this long after the throw
constexpr double kGapMs = 200.0;      // the slot is empty between the throw and the give-back
constexpr double kStaleMs = 400.0;    // a thing still in the slot though nothing uses it
constexpr double kRetryMs = 100.0;
constexpr int    kTries = 20;

// Test 20: a pistol was thrown and 0.17 s later the game put a rifle from the bag into that hand. An own selection made the next second "chosen", whatever
// the game did in it. Only what we put there is ours: after emptying the hand, a weapon in it is the game's.
enum class Filled { No, AfterLetGo, AtLoad, FromFists };
struct RightHand {
    bool weapon = false;              // a weapon is in the right hand now
    bool userChose = false;           // the D-pad or the wheel, just now
    bool ownFresh = false;            // our last selection, of any hand, is less than a second old
    bool ownEmptied = false;          // .. and the last one of the right hand was the fists
    bool loading = false, wasFists = false;
};
inline Filled GameFilled(const RightHand& r)
{
    if (!r.weapon || r.userChose) { return Filled::No; }
    if (r.ownFresh) { return r.ownEmptied ? Filled::AfterLetGo : Filled::No; }
    return r.loading ? Filled::AtLoad : r.wasFists ? Filled::FromFists : Filled::No;
}

// Test 22: the LEFT weapon was let go and in the same update the game put another weapon into the RIGHT hand (a rifle for a baton; once nothing for a baton). It
// picks its hands anew whenever a selected item leaves the bag. What the OTHER hand holds is noted before our let-go and given back.
struct Other { int hand = -1; uintptr_t item = 0; double until = 0.0; };
constexpr double kOtherMs = 600.0;
inline bool GiveBack(const Other& o, uintptr_t now, bool stillHis, bool userChose, double ms) { return o.hand >= 0 && o.item && ms <= o.until && now != o.item && stillHis && !userChose; }

struct In {
    double ms = 0.0;
    uintptr_t sel[2] = {};            // the slots (0 right, 1 left)
    bool weapon[2] = {}, empty[2] = { true, true };   // empty: nothing, or the fists
    bool busy = false;                // a throw is live, or a hand uses a vest item
    bool user = false;                // the player chose by D-pad / wheel just now
    bool stayEmpty = false;           // hands_stay_empty: an empty right hand stays empty after a throw
    bool usable = true;               // false: a menu, a cutscene, a vehicle - the game's business
};

struct Out { int hand = -1; uintptr_t item = 0; const char* why = ""; };   // item 0 = empty that hand

class Keep {
public:
    uintptr_t Expect(int h) const { return want_[h]; }
    bool Open() const { return open_; }
    bool Waits(int h, uintptr_t item) const { return open_ && item && want_[h] == item; }
    void Own(int h, uintptr_t weapon) { want_[h] = weapon; }   // our own selection
    void Gone(int h) { want_[h] = 0; }                                      // it left the inventory

    Out Step(const In& in)
    {
        if (in.user) { open_ = false; Adopt(in); return {}; }
        if (!in.usable) { if (!open_) { Adopt(in); } return {}; }
        const bool third0 = !in.weapon[0] && !in.empty[0];
        if (in.busy || third0) {
            if (!open_) { open_ = true; tries_ = 0; emptyAt_ = -1.0; }
            until_ = in.ms + kAfterMs;
            if (in.busy) { busyAt_ = in.ms; }
        } else if (!open_ && want_[1] && !in.sel[1] && !in.empty[0] && in.sel[0] != last0_) {
            open_ = true;   // the right hand was given something and the left lost its weapon with it
            tries_ = 0;
            until_ = in.ms + kGapMs * 3.0;
        }
        last0_ = in.sel[0];
        if (open_ && in.ms >= until_) { open_ = false; }
        if (!open_) { Adopt(in); return {}; }
        if (in.empty[0]) { if (emptyAt_ < 0.0) { emptyAt_ = in.ms; } } else { emptyAt_ = -1.0; }
        if (tries_ >= kTries || (tries_ > 0 && in.ms - triedAt_ < kRetryMs)) { return {}; }
        if (want_[1] && in.sel[1] != want_[1]) {
            return Try(in, 1, want_[1], in.sel[0] == want_[1] ? "the game moved it to the right hand" : "the game cleared the left hand");
        }
        if (in.weapon[0] && in.sel[0] != want_[0] && (want_[0] || want_[1] || in.stayEmpty)) {
            return Try(in, 0, want_[0], "the game put its last weapon there");
        }
        if (want_[0] && in.empty[0] && in.ms - emptyAt_ >= kGapMs) { return Try(in, 0, want_[0], "the game left the hand empty"); }
        if (want_[0] && third0 && !in.busy && in.ms - busyAt_ >= kStaleMs) { return Try(in, 0, want_[0], "used up, still in the slot"); }
        return {};
    }

private:
    void Adopt(const In& in) { for (int h = 0; h < 2; ++h) { want_[h] = in.weapon[h] ? in.sel[h] : 0; } last0_ = in.sel[0]; }
    Out Try(const In& in, int h, uintptr_t item, const char* why) { ++tries_; triedAt_ = in.ms; Out o; o.hand = h; o.item = item; o.why = why; return o; }

    uintptr_t want_[2] = {}, last0_ = 0;
    bool open_ = false;
    int tries_ = 0;
    double until_ = 0.0, triedAt_ = 0.0, emptyAt_ = -1.0, busyAt_ = -1.0e9;
};

}  // namespace dlvr::heldkeep

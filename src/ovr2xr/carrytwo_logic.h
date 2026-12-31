// carrytwo_logic.h - a carried object (the propane tank, a crate) in BOTH hands (round 22, Jay's clip "attempt to grab propane tank with both
// hands"). Pure: no engine, no Windows. lidhand.cpp carries it out; tests in src/tests/carrytwo_logic_test.cpp.
//
// One hand carries it (lidhand's carry); the other joins by its own squeeze on the surface. From then on the object's place and turn come from both
// CONTROLLERS (hold::TwoHandsTurn / OnePlace, the props' two-hand rule), taken relative to the moment of joining - so joining moves nothing. Each drawn
// hand stays where it took hold (`hold`, the hand in the object's frame); `follow` is that place in the hand's own controller frame, so the arm solve
// can apply it to this frame's controller. When a hand leaves, the other's `follow` stays as it is: nothing moves then either.
// Matrices: 3x4 row-major, basis in the columns, translation in [3] [7] [11]; rigid.
#pragma once
#include <cmath>
#include "physhold_logic.h"   // hold::Q, TwoHands, OnePlace, OnShape; heavy::V3, Shape

namespace carrytwo {

using heavy::V3;
using hold::Q;

constexpr float kReachM = 0.12f;   // the palm this near to the surface (or inside it) is ON it

inline void Mul(const float a[12], const float b[12], float out[12])
{
    float o[12];
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 4; ++c) {
            o[4 * r + c] = a[4 * r] * b[c] + a[4 * r + 1] * b[4 + c] + a[4 * r + 2] * b[8 + c] + (c == 3 ? a[4 * r + 3] : 0.0f);
        }
    }
    for (int k = 0; k < 12; ++k) { out[k] = o[k]; }
}
inline void Inv(const float m[12], float out[12])
{
    float o[12];
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) { o[4 * r + c] = m[4 * c + r]; }
        o[4 * r + 3] = -(m[r] * m[3] + m[4 + r] * m[7] + m[8 + r] * m[11]);
    }
    for (int k = 0; k < 12; ++k) { out[k] = o[k]; }
}
inline V3 At(const float m[12]) { return { m[3], m[7], m[11] }; }
inline V3 Through(const float m[12], V3 p)
{
    return { m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11] };
}
inline Q TurnOf(const float m[12]) { const float r[9] = { m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10] }; return hold::FromR(r); }
inline void Pose(Q q, V3 at, float out[12])
{
    float r[9];
    hold::ToR(q, r);
    for (int k = 0; k < 3; ++k) { out[4 * k] = r[3 * k]; out[4 * k + 1] = r[3 * k + 1]; out[4 * k + 2] = r[3 * k + 2]; }
    out[3] = at.x; out[7] = at.y; out[11] = at.z;
}
inline bool Good(const float m[12]) { for (int k = 0; k < 12; ++k) { if (!std::isfinite(m[k])) { return false; } } return true; }
// how far apart two poses are: metres and degrees
inline void Apart(const float a[12], const float b[12], float* m, float* deg)
{
    *m = heavy::Len(heavy::Sub(At(a), At(b)));
    *deg = heavy::Len(hold::Log(hold::MulQ(TurnOf(a), hold::Conj(TurnOf(b))))) * 57.29578f;
}

// ---- the surface ----
struct Box { bool ok = false; float mn[3] = {}, mx[3] = {}; heavy::Shape shape; };   // the object's own box, in its frame
inline bool Inside(const Box& b, V3 p)
{
    const float q[3] = { p.x, p.y, p.z };
    float r2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        if (q[k] < b.mn[k] || q[k] > b.mx[k]) { return false; }
        const float d = q[k] - 0.5f * (b.mn[k] + b.mx[k]);
        if (k != b.shape.axis) { r2 += d * d; }
    }
    return b.shape.kind != heavy::Kind::Round || r2 <= b.shape.radius * b.shape.radius;
}
// The palm's distance to the object standing at W (0 = inside it), and the surface point nearest to it in the object's frame.
inline float Gap(const Box& b, const float W[12], V3 palm, V3* on)
{
    float I[12];
    Inv(W, I);
    const V3 p = Through(I, palm);
    *on = hold::OnShape(b.mn, b.mx, b.shape, p);
    return Inside(b, p) ? 0.0f : heavy::Len(heavy::Sub(*on, p));
}

// ---- may the hand join ----
struct Ask {
    bool edge = false;         // its own squeeze began this update: nothing else ever joins
    bool carried = false;      // the other hand carries something carriable that may be held in two
    float gap = 99.0f;         // the palm to its surface
    bool owned = false;        // the press belongs to a holster, the two-hand hold, a reload
    bool empty = true;         // nothing in the hand
    bool other = false;        // it holds a body, an enemy, a prop
    float apart = 1.0f;        // the palms from each other
};
enum class Say { No, Join, Owned, NotEmpty, Other, Close };   // No = no question of joining; the rest = a squeeze ON it, and why not
inline Say MayJoin(const Ask& a)
{
    if (!a.edge || !a.carried || !(a.gap <= kReachM)) { return Say::No; }
    if (a.owned) { return Say::Owned; }
    if (!a.empty) { return Say::NotEmpty; }
    if (a.other) { return Say::Other; }
    return a.apart >= hold::kLineMinM ? Say::Join : Say::Close;
}
inline const char* Why(Say s)
{
    switch (s) {
    case Say::Owned: return "a holster, the two-hand hold or a reload owns this press";
    case Say::NotEmpty: return "the hand is not empty";
    case Say::Other: return "the hand holds something else";
    case Say::Close: return "the two hands are at the same place";
    default: return "";
    }
}
// What a let-go does. The carrying hand opens: the other takes over if it still squeezes, else it is dropped or thrown as ever.
enum class LetGo { Keep, HandOver, Release };
inline LetGo OnCarrier(bool carrierDown, bool two, bool otherDown) { return carrierDown ? LetGo::Keep : two && otherDown ? LetGo::HandOver : LetGo::Release; }

// ---- the hold ----
struct Pair {
    V3 at[2];                 // each controller's palm in the object's frame, at the join
    hold::TwoHands t;
    Q turn;                   // the object's turn as last asked for
    bool near_ = false;       // the palms are too close together to give a line: the turn stays
    float hold_[2][12] = {};  // each DRAWN hand in the object's frame
};
// W = the object as it is shown now; grip = both controllers' poses; hand = both drawn hands' poses (the joining one already on the surface).
inline bool Begin(Pair& p, const float W[12], const float grip[2][12], const float hand[2][12])
{
    if (!Good(W) || !Good(grip[0]) || !Good(grip[1]) || !Good(hand[0]) || !Good(hand[1])) { return false; }
    p = Pair{};
    float I[12];
    Inv(W, I);
    V3 palm[2];
    Q q[2];
    for (int h = 0; h < 2; ++h) {
        palm[h] = At(grip[h]);
        q[h] = TurnOf(grip[h]);
        p.at[h] = Through(I, palm[h]);
        Mul(I, hand[h], p.hold_[h]);
    }
    p.turn = TurnOf(W);
    return hold::TwoHandsBegin(p.t, palm, p.turn, q);
}
// Where both controllers put the object now. False = a broken pose: nothing changes.
inline bool Step(Pair& p, const float grip[2][12], float W[12])
{
    if (!Good(grip[0]) || !Good(grip[1])) { return false; }
    const V3 palm[2] = { At(grip[0]), At(grip[1]) };
    const Q q[2] = { TurnOf(grip[0]), TurnOf(grip[1]) };
    if (heavy::Len(heavy::Sub(palm[1], palm[0])) < hold::kLineMinM) {
        p.near_ = true;
    } else if (p.near_) {
        p.near_ = !hold::TwoHandsBegin(p.t, palm, p.turn, q);   // apart again: on from the turn it has
    } else {
        p.turn = hold::TwoHandsTurn(p.t, palm, q);
        hold::TwoHandsRebase(p.t, palm, p.turn, q);
    }
    Pose(p.turn, hold::OnePlace(palm, p.at, 2, p.turn), W);
    return Good(W);
}
// The drawn hand h in its own controller's frame, with the object at W.
inline void Follow(const Pair& p, int h, const float W[12], const float grip[12], float out[12])
{
    float I[12], D[12];
    Inv(grip, I);
    Mul(W, p.hold_[h], D);
    Mul(I, D, out);
}

}  // namespace carrytwo

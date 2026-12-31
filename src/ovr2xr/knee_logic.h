// knee_logic.h - KN1 (Jay 2026-12-30: "grab the stunned zombie, and bring them down while pressing our kick button ... the knee will naturally be around the
// position of the zombies head"). An ANCHORED ANIMATION: the head and the camera stay the player's, only a limb plays the move. A stunned enemy held by its head
// is pulled down and goes limp; while its head is within a knee's reach the kick button is the knee. WHO: takedown_logic.h. Pure; tests/knee_logic_test.cpp.
// World = the game's, y up, metres.
#pragma once
#include <cmath>

namespace knee {

struct V { float x = 0.0f, y = 0.0f, z = 0.0f; };
inline V Add(V a, V b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V Sub(V a, V b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V Mul(V a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V Cross(V a, V b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline float Len(V a) { return std::sqrt(Dot(a, a)); }
inline V Norm(V a) { const float l = Len(a); return l > 1e-6f ? Mul(a, 1.0f / l) : V{}; }

constexpr float kPullM = 0.12f;      // the hand this far under the place it holds: pulled down. No speed is asked for
constexpr double kDownS = 5.0;       // from then on the knee is ready for so long
constexpr float kReachM = 1.0f;      // the head this near to the hips ...
constexpr float kAboveM = 0.40f, kBelowM = 0.65f;   // ... and no higher or lower than this against them. A standing one's head is some 0.7 m above
constexpr double kRiseS = 0.26, kStayS = 0.14, kBackS = 0.34;   // the move: up, there, down again (the player's time, not the game's)
constexpr double kSlowS = 0.12;      // the slow motion begins while the knee is on its way
constexpr float kMeetM = 0.54f;      // from the hip to the middle of a head the knee is in: the thigh, and the head's own half

inline bool Pulled(V pull) { return pull.y <= -kPullM && -pull.y >= 0.62f * std::sqrt(pull.x * pull.x + pull.z * pull.z); }
inline bool InReach(V hips, V head) { const V d = Sub(head, hips); return Len(d) <= kReachM && d.y <= kAboveM && d.y >= -kBelowM; }
// 0 right, 1 left: the leg on the head's side, the right one when it is in the middle. right = the player's right, level
inline int Leg(V hips, V head, V right) { return Dot(Sub(head, hips), right) < -0.04f ? 1 : 0; }

// How much of the pose is ours, 0 .. 1, so long after the press; < 0 = the move is over
inline float Weight(double t)
{
    const double k = t < 0.0 ? 0.0 : t < kRiseS ? t / kRiseS : t < kRiseS + kStayS ? 1.0 : 1.0 - (t - kRiseS - kStayS) / kBackS;
    if (k <= 0.0 && t > kRiseS) { return -1.0f; }
    const float f = static_cast<float>(k);
    return f * f * (3.0f - 2.0f * f);
}

// The ways the thigh and the shin point at the height of the move. fwd = where the player faces, level.
inline void Pose(V hip, V head, V fwd, V* thigh, V* shin)
{
    V d = Norm(Sub(head, hip));
    const float ahead = Dot(d, fwd);
    if (ahead < 0.35f) { d = Norm(Add(d, Mul(fwd, 0.35f - ahead))); }   // never back or straight down
    const V level = Norm({ d.x, 0.0f, d.z });
    if (d.y < -0.35f) { d = Add(Mul(level, 0.937f), { 0.0f, -0.35f, 0.0f }); }   // the knee comes UP, also to a head that hangs low
    *thigh = Norm(d);
    *shin = Norm({ -0.45f * level.x, -0.9f, -0.45f * level.z });         // the foot under and behind the knee, out of the head's way
}

struct M3 { float m[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; };   // rows
inline M3 Mm(const M3& a, const M3& b)
{
    M3 o;
    for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) { o.m[3 * r + c] = a.m[3 * r] * b.m[c] + a.m[3 * r + 1] * b.m[3 + c] + a.m[3 * r + 2] * b.m[6 + c]; } }
    return o;
}
inline V Mv(const M3& a, V v) { return { a.m[0] * v.x + a.m[1] * v.y + a.m[2] * v.z, a.m[3] * v.x + a.m[4] * v.y + a.m[5] * v.z, a.m[6] * v.x + a.m[7] * v.y + a.m[8] * v.z }; }
inline bool Inv(const M3& a, M3* o)
{
    const float* m = a.m;
    const float d = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
    if (!(std::fabs(d) > 1e-6f)) { return false; }
    const float k = 1.0f / d;
    const float v[9] = { (m[4] * m[8] - m[5] * m[7]) * k, (m[2] * m[7] - m[1] * m[8]) * k, (m[1] * m[5] - m[2] * m[4]) * k,
                         (m[5] * m[6] - m[3] * m[8]) * k, (m[0] * m[8] - m[2] * m[6]) * k, (m[2] * m[3] - m[0] * m[5]) * k,
                         (m[3] * m[7] - m[4] * m[6]) * k, (m[1] * m[6] - m[0] * m[7]) * k, (m[0] * m[4] - m[1] * m[3]) * k };
    for (int i = 0; i < 9; ++i) { o->m[i] = v[i]; }
    return true;
}
// w (0 .. 1) of the shortest turn that takes the way a to the way b (both unit)
inline M3 Turn(V a, V b, float w)
{
    M3 o;
    V ax = Cross(a, b);
    const float s = Len(ax), c = Dot(a, b);
    if (s < 1e-5f) {
        if (c > 0.0f) { return o; }
        ax = Norm(Cross(a, std::fabs(a.x) < 0.8f ? V{ 1, 0, 0 } : V{ 0, 0, 1 }));
    } else { ax = Mul(ax, 1.0f / s); }
    const float t = std::atan2(s, c) * w, sn = std::sin(t), cs = std::cos(t), k = 1.0f - cs;
    const float v[9] = { cs + ax.x * ax.x * k, ax.x * ax.y * k - ax.z * sn, ax.x * ax.z * k + ax.y * sn,
                         ax.y * ax.x * k + ax.z * sn, cs + ax.y * ax.y * k, ax.y * ax.z * k - ax.x * sn,
                         ax.z * ax.x * k - ax.y * sn, ax.z * ax.y * k + ax.x * sn, cs + ax.z * ax.z * k };
    for (int i = 0; i < 9; ++i) { o.m[i] = v[i]; }
    return o;
}
inline M3 Rot(const float m[12]) { M3 o; for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) { o.m[3 * r + c] = m[4 * r + c]; } } return o; }
inline V Pos(const float m[12]) { return { m[3], m[7], m[11] }; }

// Both bones' new turns against their parents. tw, cw, fw = the thigh, calf and foot in the world, tl, cl = thigh and calf against their parents (3x4 rows).
// Only turns change: every joint keeps its place on its parent. False = the calf does not hang on the thigh as expected, or a number is no good.
inline bool Solve(const float tw[12], const float cw[12], const float fw[12], const float tl[12], const float cl[12], V thigh, V shin, float w, float tOut[12], float cOut[12])
{
    const M3 T = Rot(tw), C = Rot(cw), said = Rot(cl);
    M3 Ti, ai;
    if (!Inv(T, &Ti)) { return false; }
    const M3 have = Mm(Ti, C);
    for (int i = 0; i < 9; ++i) { if (!(std::fabs(have.m[i] - said.m[i]) < 0.12f)) { return false; } }
    const V up = Sub(Pos(cw), Pos(tw)), low = Sub(Pos(fw), Pos(cw));
    if (!(Len(up) > 0.2f && Len(up) < 0.7f && Len(low) > 0.2f && Len(low) < 0.7f)) { return false; }
    const M3 a = Turn(Norm(up), thigh, w), b = Turn(Norm(low), shin, w);
    if (!Inv(a, &ai)) { return false; }
    const M3 tn = Mm(Rot(tl), Mm(Ti, Mm(a, T)));       // parent^-1 a T
    const M3 cn = Mm(Ti, Mm(ai, Mm(b, C)));            // (a T)^-1 b C
    for (int i = 0; i < 12; ++i) { tOut[i] = tl[i]; cOut[i] = cl[i]; }
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            tOut[4 * r + c] = tn.m[3 * r + c];
            cOut[4 * r + c] = cn.m[3 * r + c];
            if (!std::isfinite(tn.m[3 * r + c] + cn.m[3 * r + c])) { return false; }
        }
    }
    return true;
}

// The kick button while the knee is ready is ours, from that press until it is let go. One pressed before goes to the game as ever.
struct Button {
    bool ours = false, was = false;
    bool Feed(bool down, bool ready, bool* press)
    {
        *press = down && !was && ready;
        if (*press) { ours = true; }
        if (!down) { ours = false; }
        was = down;
        return ours;
    }
};

}  // namespace knee

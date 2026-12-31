// headhold_logic.h - EX1 (Jay 2026-12-30: "make our grab magnetic to their heads, when stunned, or ready to assassinate. This way, we can do a neck snap
// move"): when an open hand is near enough to a head to take it, and which twist of a head that is held breaks the neck. WHO can be taken: takedown_logic.h.
// Pure; pushgrab.cpp runs it, tests/headhold_logic_test.cpp. World = the game's, y up.
#pragma once
#include <cmath>

namespace headhold {

constexpr int kHeadBone = 3;         // handcoll's bones
constexpr float kReachM = 0.30f;     // the fingertip this near to the skin of a head that can be taken: a squeeze takes it
constexpr double kExecuteS = 5.0;    // a stunned one is held this long, then it fights
constexpr double kFlinchS = 0.9;     // ... and when the game's own stun ends before that, a small flinch this often keeps it from biting

// The head as handcoll poses it: a capsule a-b of radius r. gap = the fingertip to its skin (negative inside), at = the grip spot: the skin nearest the hand.
inline bool Spot(const float tip[3], const float a[3], const float b[3], float r, float* gap, float at[3])
{
    float d[3], w[3], dd = 0.0f, dw = 0.0f;
    for (int i = 0; i < 3; ++i) { d[i] = b[i] - a[i]; w[i] = tip[i] - a[i]; dd += d[i] * d[i]; dw += d[i] * w[i]; }
    float t = dd > 1e-8f ? dw / dd : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    float n[3], l = 0.0f;
    for (int i = 0; i < 3; ++i) { n[i] = w[i] - t * d[i]; l += n[i] * n[i]; }
    l = std::sqrt(l);
    if (!std::isfinite(l) || !(r > 0.0f) || l < 1e-4f) { return false; }
    *gap = l - r;
    for (int i = 0; i < 3; ++i) { at[i] = a[i] + t * d[i] + n[i] * (r / l); }
    return *gap <= kReachM;
}

// MZ2 (Jay 2026-12-30: "It should look identical, or near identical to the actual takedown grab"; the clip of the game's own, 19:03): from behind the LEFT hand lies
// open on the back of the skull, the fingers up and over it, and the RIGHT one goes round the jaw. From the front (stunned) a hand lies on each cheek.
// c, r = the head's middle and radius, (fx, fz) = level, from the player to it. palm = where the palm's middle goes, skin = the skull there, D = the drawn hand's
// basis (columns: x along the fingers, z out of the BACK of the hand, y = z x x; the same for both hands).
constexpr float kPalmOffM = 0.008f;
inline void Lay(int hand, bool behind, const float c[3], float r, float fx, float fz, float palm[3], float skin[3], float D[9])
{
    const float s = hand == 0 ? 1.0f : -1.0f;
    float n[3], t[3], drop = 0.0f;   // to the player's right, up, away from him
    if (behind && hand == 1) { n[0] = -0.55f; n[1] = 0.35f; n[2] = -0.76f; t[0] = 0.45f; t[1] = 0.80f; t[2] = 0.35f; }
    else if (behind) { n[0] = 0.85f; n[1] = -0.15f; n[2] = 0.45f; t[0] = -0.45f; t[1] = 0.10f; t[2] = 0.85f; drop = 0.05f; }
    else { n[0] = 0.92f * s; n[1] = 0.0f; n[2] = -0.39f; t[0] = 0.10f * s; t[1] = 0.55f; t[2] = 0.80f; }
    const auto world = [&](const float v[3], float o[3]) { o[0] = -fz * v[0] + fx * v[2]; o[1] = v[1]; o[2] = fx * v[0] + fz * v[2]; };
    float N[3], X[3];
    world(n, N);
    world(t, X);
    const float nl = std::sqrt(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
    for (float& v : N) { v /= nl; }
    const float nx = N[0] * X[0] + N[1] * X[1] + N[2] * X[2];
    for (int i = 0; i < 3; ++i) { X[i] -= nx * N[i]; }
    const float xl = std::sqrt(X[0] * X[0] + X[1] * X[1] + X[2] * X[2]);
    for (float& v : X) { v /= xl; }
    const float Y[3] = { N[1] * X[2] - N[2] * X[1], N[2] * X[0] - N[0] * X[2], N[0] * X[1] - N[1] * X[0] };
    for (int i = 0; i < 3; ++i) {
        D[3 * i] = X[i]; D[3 * i + 1] = Y[i]; D[3 * i + 2] = N[i];
        skin[i] = c[i] + N[i] * r - (i == 1 ? drop : 0.0f);
        palm[i] = skin[i] + N[i] * kPalmOffM;
    }
}
// The hand slides a little round the head the way the real one goes: a turn about the upright axis through c
constexpr float kSlideRad = 0.35f;
inline float Slide(const float pull[3], const float c[3], const float palm[3])
{
    const float x = palm[0] - c[0], z = palm[2] - c[2], r2 = x * x + z * z;
    if (!(r2 > 1e-4f)) { return 0.0f; }
    const float a = (pull[0] * z - pull[2] * x) / r2;
    return a != a ? 0.0f : a > kSlideRad ? kSlideRad : a < -kSlideRad ? -kSlideRad : a;
}
inline void Spin(float a, const float c[3], float palm[3], float D[9])
{
    const float k = std::cos(a), s = std::sin(a), x = palm[0] - c[0], z = palm[2] - c[2];
    palm[0] = c[0] + k * x + s * z;
    palm[2] = c[2] - s * x + k * z;
    for (int j = 0; j < 3; ++j) { const float u = D[j], v = D[6 + j]; D[j] = k * u + s * v; D[6 + j] = -s * u + k * v; }
}

// ---- the twist, about the upright axis ----
constexpr double kWindowS = 0.40;    // it is one quick move
constexpr double kSettleS = 0.30;    // a head just taken: the closing of the hand is no twist
constexpr float kOneDeg = 55.0f;     // one hand
constexpr float kEachDeg = 25.0f, kBothDeg = 60.0f;   // two hands: each, the same way round, and together
constexpr float kArmMps = 0.8f;      // the hand going round the head counts only while the ARM moves so fast: turning with the stick or walking is no twist
constexpr float kMinArcM = 0.12f;    // a hand nearer to the axis than this turns the head no faster

struct Twist {
    static constexpr int kCap = 64;
    struct S { double t; float arc, wrist; } s[kCap];
    int n = 0, head = 0;
    double from = -1.0;
    float arc = 0.0f, wrist = 0.0f, px = 0.0f, pz = 0.0f, pq[4] = {};
    void Start(double now) { *this = Twist{}; from = now; }
    // tip, centre = the fingertip and the head's own joint (world); q = the controller in its tracking space (x y z w); armMps = the hand against the player's head
    void Feed(double now, const float tip[3], const float centre[3], const float q[4], float armMps)
    {
        const float x = tip[0] - centre[0], z = tip[2] - centre[2];
        if (!std::isfinite(x + z + q[0] + q[1] + q[2] + q[3] + armMps)) { return; }
        if (n) {
            const float r = std::sqrt(px * px + pz * pz), m = r > kMinArcM ? r : kMinArcM;
            if (armMps >= kArmMps && r > 1e-3f) { arc += (pz * (x - px) - px * (z - pz)) / (r * m) * 57.29578f; }
            // the turn since the last pose: q * conj(pq), its part about y
            const float ty = q[1] * pq[3] - q[3] * pq[1] + q[0] * pq[2] - q[2] * pq[0];
            const float tw = q[0] * pq[0] + q[1] * pq[1] + q[2] * pq[2] + q[3] * pq[3];
            float a = 2.0f * std::atan2(ty, tw) * 57.29578f;
            if (a > 180.0f) { a -= 360.0f; }
            if (a < -180.0f) { a += 360.0f; }
            wrist += a;
        }
        px = x; pz = z;
        for (int i = 0; i < 4; ++i) { pq[i] = q[i]; }
        if (n == kCap) { head = (head + 1) % kCap; --n; }
        s[(head + n++) % kCap] = { now, arc, wrist };
    }
    // how far it turned within the window, degrees; the sign is the way round
    float Deg(double now) const
    {
        if (!n || from < 0.0 || now - from < kSettleS) { return 0.0f; }
        float best = 0.0f;
        for (int i = 0; i < n; ++i) {
            const S& o = s[(head + i) % kCap];
            if (now - o.t > kWindowS || o.t - from < 0.5 * kSettleS) { continue; }
            const float da = arc - o.arc, dw = wrist - o.wrist, d = std::fabs(da) > std::fabs(dw) ? da : dw;
            if (std::fabs(d) > std::fabs(best)) { best = d; }
        }
        return best;
    }
};
// MZ1 (Jay 2026-12-30: "we still make the physical move to do it. Whether snapping to the right or left"): the hand that holds the head goes quickly to one side.
// The place = the hand against where it closed: to the player's right, away from him, up. Only what the ARM does counts, not the stick or a step.
constexpr float kSideM = 0.15f;
constexpr double kSideS = 0.35;
struct Sweep {
    static constexpr int kCap = 64;
    struct S { double t; float side, away, up; } s[kCap];
    int n = 0, head = 0;
    double from = -1.0;
    float side = 0.0f, away = 0.0f, up = 0.0f, was[3] = {};
    void Start(double now) { *this = Sweep{}; from = now; }
    void Feed(double now, float x, float z, float y, float armMps)
    {
        if (!std::isfinite(x + y + z + armMps)) { return; }
        if (n && armMps >= kArmMps) { side += x - was[0]; away += z - was[1]; up += y - was[2]; }
        was[0] = x; was[1] = z; was[2] = y;
        if (n == kCap) { head = (head + 1) % kCap; --n; }
        s[(head + n++) % kCap] = { now, side, away, up };
    }
    // the farthest it went to one side within the window, metres; over 0 = to the right. 0 = it went more up, down, forward or back
    float Side(double now) const
    {
        if (!n || from < 0.0 || now - from < kSettleS) { return 0.0f; }
        float best = 0.0f;
        for (int i = 0; i < n; ++i) {
            const S& o = s[(head + i) % kCap];
            if (now - o.t > kSideS || o.t - from < 0.5 * kSettleS) { continue; }
            const float d = side - o.side, m = std::fabs(d);
            if (m >= std::fabs(away - o.away) && m >= std::fabs(up - o.up) && m > std::fabs(best)) { best = d; }
        }
        return best;
    }
};
inline bool SideSnaps(float side) { return std::fabs(side) >= kSideM; }
// KN2 (test 25: two pulls DOWN, 83 and 69 degrees round the head on the way, were taken for neck snaps): the hand has left the place it holds, downward.
// pull = the hand against that place. While it goes down nothing is a twist
inline bool GoesDown(float x, float y, float z) { return y <= -0.05f && -y >= 0.6f * std::sqrt(x * x + z * z); }
inline bool Snaps(float deg, bool otherToo, float other)
{
    if (std::fabs(deg) >= kOneDeg) { return true; }
    return otherToo && deg * other > 0.0f && std::fabs(deg) >= kEachDeg && std::fabs(other) >= kEachDeg && std::fabs(deg + other) >= kBothDeg;
}

}  // namespace headhold

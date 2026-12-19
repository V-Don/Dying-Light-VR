// gravglove_logic.h - the gravity gloves' rules (Jay 2026-12-17): what the open palm points at, what is a yank and what is a punch, the flight to the hand,
// and the catch. Pure: no game, no clock. Unit-tested by src/tests/gravglove_logic_test.cpp. World: Y up, metres, seconds.
#pragma once
#include <cmath>
#include <cstdint>

namespace glove {

struct V3 { float x = 0.0f, y = 0.0f, z = 0.0f; };
inline V3 Add(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 Sub(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 Mul(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Len(V3 a) { return std::sqrt(Dot(a, a)); }
inline V3 Norm(V3 a) { const float l = Len(a); return l > 1e-6f ? Mul(a, 1.0f / l) : V3{}; }

constexpr float kG = 9.81f;
constexpr float kMinM = 0.40f, kMaxM = 7.0f;          // nearer: the hand simply picks it up
// Jay 2026-12-18 (2): "they just spam the arc everywhere to nearly every dropped weapon when the hand slightly turns that way. Let's make it
// a little more intentional, and focused, at the same time creating a large area to pick up the weapon ... that magnetizing effect."
// So: a NARROWER cone to find a thing, held kDwellMs before it is shown; once shown, a WIDE magnet (kStayDeg) keeps it, and only a thing in
// the same pile (kPileM) takes over - by a small margin, so a slight turn of the open palm walks through a pile.
constexpr float kConeNearDeg = 34.0f, kConeFarDeg = 16.0f;   // half the cone to FIND a thing: at a metre / from 4 m on (was 45 / 24)
constexpr float kStayDeg = 24.0f;                     // what glows already stays on this much further out: the magnet (was 8)
constexpr float kStayFarM = 1.0f;                     // ... and this much further away
constexpr unsigned long long kDwellMs = 220;          // pointed at this long (the same thing) before it is shown: no flicker past things
constexpr float kPileM = 0.8f;                        // things this near what glows are its pile: the palm walks between them
constexpr float kPileHystDeg = 3.0f;                  // ... when the other scores this much better
constexpr float kKeepMps = 3.0f;                      // a reaching hand keeps what glows up to this speed (kCalmMps finds nothing new)
constexpr float kArmDownM = 0.72f, kArmInM = 0.26f;   // the hand this far below the eyes and this near the body: the arm hangs (walking)
                                                      // (test 7: 0.55 / 0.32 rested hands that reached for the floor - 0.55-0.6 m below)
constexpr unsigned long long kArmDownMs = 500;        // ... this long before a thing already shown is let go (a dip of the hand keeps it)
constexpr float kCalmMps = 1.5f;                      // a faster hand points at nothing: it is about to hit something
constexpr float kFoeNearM = 1.2f;                     // an enemy this near: the hands are fists
constexpr float kFoeConeDeg = 25.0f;                  // an enemy in front of the palm, nearer than the thing: that hand is for the enemy

// The way the palm faces. c = the grip pose's basis, axes in the columns (row-major 3x3); its X runs out of the left palm and into the right one.
inline V3 PalmWay(const float c[9], bool left) { const float s = left ? 1.0f : -1.0f; return { s * c[0], s * c[3], s * c[6] }; }

inline float ConeDeg(float d)
{
    const float t = (d - 1.0f) / 3.0f;
    return kConeNearDeg + (kConeFarDeg - kConeNearDeg) * (t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t);
}
inline float OffDeg(V3 palm, V3 way, V3 p)
{
    const V3 d = Sub(p, palm);
    const float l = Len(d) * Len(way), c = l > 1e-6f ? Dot(d, way) / l : -1.0f;
    return std::acos(c < -1.0f ? -1.0f : c > 1.0f ? 1.0f : c) * 57.29578f;
}
// Less is better; under 0 = not in the cone. on = it glows already.
inline float Score(V3 palm, V3 way, V3 p, bool on)
{
    const float d = Len(Sub(p, palm)), off = OffDeg(palm, way, p), more = on ? kStayDeg : 0.0f;
    if (!(d >= kMinM) || d > kMaxM + (on ? kStayFarM : 0.0f) || off > ConeDeg(d) + more) { return -1.0f; }
    const float s = off + 2.0f * d - more;
    return s > 0.0f ? s : 0.0f;
}
// Test 8 (Jay: "it almost seem like the gravity feature was not coming out of the hand consistently"): the palm's normal alone points
// straight down when a hand reaches for the floor, so the cone fell at the feet, not where the hand reached. The aim is the palm's
// normal blended with the line from the eyes through the palm (where the hand reaches), kReachWeight of the latter.
constexpr float kReachWeight = 0.5f;
inline V3 AimWay(V3 palmWay, V3 eye, V3 palm)
{
    const V3 reach = Norm(Sub(palm, eye));
    return Norm(Add(Mul(palmWay, 1.0f - kReachWeight), Mul(reach, kReachWeight)));
}
// The arm hangs at the side (walking, Jay: "this effect needs to also stop working when our arms are simply down"): the gloves rest.
inline bool ArmDown(V3 eye, V3 palm)
{
    const float below = eye.y - palm.y, dx = palm.x - eye.x, dz = palm.z - eye.z;
    return below > kArmDownM && std::sqrt(dx * dx + dz * dz) < kArmInM;
}
// Which of n ranked things (best first, s = Score's plain value, or > 999 when it is in only by the magnet) to take; cur = the index of
// what glows now (-1: none). Far things never take over from what glows; one in its pile does when it scores kPileHystDeg better.
inline int PileChoice(const V3* p, const float* s, int n, int cur)
{
    if (n <= 0) { return -1; }
    if (cur <= 0) { return 0; }
    if (Len(Sub(p[0], p[cur])) >= kPileM) { return cur; }
    return s[0] + kPileHystDeg < s[cur] ? 0 : cur;
}
// An enemy between the palm and the thing it points at.
inline bool FoeFirst(V3 palm, V3 way, V3 foe, float thingM)
{
    const float d = Len(Sub(foe, palm));
    return d < thingM + 0.3f && OffDeg(palm, way, foe) < kFoeConeDeg;
}

// ---- the yank ----
constexpr float kYankMps = 1.1f, kPunchMps = 1.0f, kSwingMps = 2.0f;
constexpr float kLeverM = 0.15f;                      // the point that is watched: this far out of the palm, so that a flick of the wrist counts as much as the arm
enum class Move { Still, Yank, Punch };
// tip = the watched point's speed, hand = the hand's, both as the player's body sees them; back = level, from the thing to the player.
// Test 7 (Jay: "eventually I couldnt pick up a sword at all with the gloves"): both sword grabs from afar ended as "the hand strikes" -
// the hand reaches on toward the thing while it closes (~1 m/s). Held from afar, only a real blow lets go (kHeldPunchMps / kHeldSwingMps).
constexpr float kHeldPunchMps = 2.2f, kHeldSwingMps = 3.0f;
inline Move Judge(V3 tip, V3 hand, V3 back, float punchMps = kPunchMps, float swingMps = kSwingMps)
{
    const float away = -Dot(hand, back), s = Len(hand);
    if (away > punchMps) { return Move::Punch; }     // a straight, an uppercut or a shove: it goes away from the player
    const V3 up = { 0.0f, 1.0f, 0.0f };
    const float pull = std::fmax(Dot(tip, back), Dot(tip, Norm(Add(back, up))));
    if (pull > kYankMps && Dot(tip, back) > -0.25f * Len(tip)) { return Move::Yank; }
    return s > swingMps ? Move::Punch : Move::Still;   // a hook goes across
}

// ---- the flight ----
constexpr float kTopMps = 14.0f;
constexpr float kHangS = 0.45f, kHangMps = 4.0f;      // at the hand it waits this long to be caught, following the hand
constexpr float kLastS = 0.08f;                       // the last bit of the way is the hang's
inline float FlightS(float d) { const float t = 0.30f + 0.07f * d; return t < 0.38f ? 0.38f : t > 0.80f ? 0.80f : t; }
inline V3 Cap(V3 v, float most) { const float l = Len(v); return l > most ? Mul(v, most / l) : v; }
// Asked again each update with the time that is left: the same arc while the hand is still, and it follows a hand that moves.
inline V3 ArcVel(V3 from, V3 to, float left)
{
    const V3 d = Sub(to, from);
    return Cap({ d.x / left, d.y / left + 0.5f * kG * left, d.z / left }, kTopMps);
}
enum class Leg { Arc, Hang, Over };
inline Leg LegAt(float t, float flight) { return t < flight - kLastS ? Leg::Arc : t < flight + kHangS ? Leg::Hang : Leg::Over; }
inline V3 HangVel(V3 from, V3 to, V3 handVel) { return Add(Cap(Mul(Sub(to, from), 10.0f), kHangMps), handVel); }

// ---- the catch: the hand has to open after the yank and close again ----
constexpr float kCatchM = 0.38f;
constexpr float kCatchHeldM = 0.25f;
constexpr uint64_t kEarlyMs = 350;                    // closed this long before it arrived still counts
struct Catch { bool opened = false, down = true; uint64_t at = 0; };
inline bool CatchStep(Catch& c, bool down, float dist, uint64_t now)
{
    if (!down) { c.opened = true; }
    if (down && !c.down && c.opened) { c.at = now; }
    c.down = down;
    // test 7 (Jay: "I really struggled with the gravity gloves"): a pipe came to 0.24 m of a closed hand and fell - the close had to
    // fall within kEarlyMs of the arrival. Now a hand closed again since the yank catches whenever it is within kCatchM; one that never
    // opened (the grip held through the yank) catches what flies right into it (kCatchHeldM).
    (void)now;
    return down && dist <= (c.opened ? kCatchM : kCatchHeldM);
}

// The speed of a point over the last ~50 ms. A jump (a turn in steps, a teleport) begins anew.
struct Track {
    V3 p[8]; double t[8] = {}; int n = 0;
    void Add_(V3 q, double now)
    {
        if (n && (now - t[(n - 1) % 8] > 0.1 || Len(Sub(q, p[(n - 1) % 8])) > 0.30f)) { n = 0; }
        p[n % 8] = q; t[n % 8] = now; ++n;
        if (n >= 1 << 20) { n = 8 + n % 8; }
    }
    V3 Vel() const
    {
        if (n < 2) { return {}; }
        const int last = (n - 1) % 8;
        for (int k = 2; k <= (n < 8 ? n : 8); ++k) {
            const int i = (n - k) % 8;
            const double dt = t[last] - t[i];
            if (dt >= 0.045 || k == (n < 8 ? n : 8)) { return dt > 0.01 ? Mul(Sub(p[last], p[i]), static_cast<float>(1.0 / dt)) : V3{}; }
        }
        return {};
    }
};

// Weapons and what is thrown; never ammunition, medicine or a key.
constexpr unsigned long long kGuns = 0x2501FC0000ull;
inline bool Wanted(int type, const char* mesh)
{
    if ((type >= 11 && type <= 17) || (type >= 0 && type <= 37 && ((kGuns >> type) & 1ull))) { return true; }
    if (!mesh || mesh[0] != 'w' || mesh[1] != 'n' || mesh[2] != '_') { return false; }
    for (const char* m = mesh; *m; ++m) { if (m[0] == 'a' && m[1] == 'm' && m[2] == 'm' && m[3] == 'o') { return false; } }
    return true;
}

}  // namespace glove

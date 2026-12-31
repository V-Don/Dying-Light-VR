// signkill_logic.h - SG1 (Jay 2026-12-30: "a mirror animation ... Similar to skyrim vr's or the witcher 3 VR ports signs casting ... requires our hands to be
// within the right zones around the enemies ... to activate the takedown. Keeping the press button to takedown as a backup"). Two rings stand beside the head of an
// enemy that can be taken; a hand in each opens the sign, the arcs show the move, the hands copy it. WHO can be taken: takedown_logic.h.
// All places here are the hand's against the head: x = to the player's right, y = up, z = away from the player, metres. Pure; tests/signkill_logic_test.cpp.
#pragma once
#include <cmath>

namespace sign {

struct V3 { float x = 0.0f, y = 0.0f, z = 0.0f; };
inline V3 Sub(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline float Len(V3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

enum class Kind { None, Twist, Draw };          // Twist: two empty hands turn the head. Draw: a melee weapon goes across the throat, the other hand stays
enum class Hand { Other, Empty, Melee };
constexpr float kZoneM = 0.22f;                 // a hand this near to its ring is in it
constexpr float kNearM = 1.10f;                 // a hand this near to the head: the places are shown
constexpr float kLostM = 0.80f;                 // an open sign ends when a hand is this far from the head
constexpr double kArmS = 0.30, kOpenS = 3.0;    // both hands this long in their rings; it stays open this long
constexpr double kMoveS = 0.80;                 // the move is one move
constexpr float kTwistM = 0.22f, kEachM = 0.06f, kDrawM = 0.28f, kStillM = 0.20f;

inline Kind KindOf(Hand right, Hand left)
{
    if (right == Hand::Empty && left == Hand::Empty) { return Kind::Twist; }
    return (right == Hand::Melee && left == Hand::Empty) || (right == Hand::Empty && left == Hand::Melee) ? Kind::Draw : Kind::None;
}
inline float SideOf(int h) { return h == 0 ? 1.0f : -1.0f; }   // 0 = the right hand
// tool = the hand with the weapon (Draw)
inline V3 Ring(Kind k, int tool, int h)
{
    const float s = SideOf(h);
    if (k == Kind::Draw) { return h == tool ? V3{ s * 0.26f, -0.12f, -0.12f } : V3{ s * 0.24f, -0.10f, 0.0f }; }
    return { s * 0.24f, 0.0f, 0.0f };
}
// where the picture's move ends: the right hand away and the left one back (the other way round does as well), or the weapon across
inline V3 End(Kind k, int tool, int h)
{
    const float s = SideOf(h);
    if (k == Kind::Draw) { return h == tool ? V3{ -s * 0.16f, -0.12f, -0.12f } : Ring(k, tool, h); }
    return { s * 0.15f, 0.0f, s * 0.27f };
}
inline bool Moved(Kind k, int tool, const V3 was[2], const V3 is[2])
{
    const V3 d[2] = { Sub(is[0], was[0]), Sub(is[1], was[1]) };
    if (k == Kind::Draw) { return -SideOf(tool) * d[tool].x >= kDrawM && Len(d[1 - tool]) <= kStillM; }
    // against each other, forward and back or up and down: walking up or both hands pushing is no twist
    const float z = d[0].z - d[1].z, y = d[0].y - d[1].y, apart = std::sqrt(z * z + y * y);
    if (!(apart >= kTwistM)) { return false; }
    const float a = (d[0].z * z + d[0].y * y) / apart, b = -(d[1].z * z + d[1].y * y) / apart;   // each hand's own share of it
    return a >= kEachM && b >= kEachM;
}

// MZ1 (Jay 2026-12-30: "actually magnetize our hands to those grip zones on the head"): an open hand this near to its place on the head is drawn to it, all the
// way from kMagFullM on, and then stays there until the real hand is kMagOutM away. The grip then takes the head; the player still makes the move.
// MZ2 (test 30: "increase the magnetic grip force BIG TIME ... really suck our hands to their heads"; the grips came from 170 to 280 mm, before it had pulled): and a
// squeeze anywhere within kMagOutM takes the head
constexpr float kMagInM = 0.55f, kMagFullM = 0.40f, kMagOutM = 0.65f;
constexpr float kOwnBodyM = 0.20f;              // a hand less far forward than this is at the player's own holsters: it is not drawn away from them
constexpr float kArmM = 1.05f;                  // a head farther from the eyes than this is out of the arm's reach
constexpr double kMagEaseS = 0.10;
struct Magnet {
    bool locked = false;
    float w = 0.0f;                             // 0 = the hand is where it is, 1 = on the head
    float Update(double dt, float d, bool want)
    {
        const bool near_ = want && d <= (locked ? kMagOutM : kMagInM);   // NaN: no
        float t = near_ ? (kMagInM - d) / (kMagInM - kMagFullM) : 0.0f;
        t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        t = locked && near_ ? 1.0f : t * t * (3.0f - 2.0f * t);
        const float step = dt > 0.0 ? static_cast<float>((dt < 0.05 ? dt : 0.05) / kMagEaseS) : 0.0f;
        w = t > w ? (t < w + step ? t : w + step) : (t > w - step ? t : w - step);
        locked = near_ && (locked || w > 0.95f);
        return w;
    }
};

// The haze from afar: how far it shows, and its size (it keeps to be seen, never fills the view)
constexpr float kFarStunM = 15.0f, kFarBehindM = 7.0f;
inline float FarSize(float m) { const float s = 0.06f * m; return s > 0.48f ? s : 0.48f; }

enum class Step { Show, Opened, Open, Done };
struct Sign {
    static constexpr int kCap = 96;
    Kind kind = Kind::None;
    int tool = 0, n = 0, head = 0;
    double inS = -1.0, openS = -1.0;
    struct S { double t; V3 p[2]; } s[kCap];
    void Reset() { *this = Sign{}; }
    bool Open() const { return openS >= 0.0; }
    Step Update(double now, Kind k, int toolHand, const V3 p[2])
    {
        if (k != kind || (k == Kind::Draw && toolHand != tool)) { Reset(); kind = k; tool = toolHand; }
        if (k == Kind::None) { return Step::Show; }
        if (Open() && (now - openS > kOpenS || Len(p[0]) > kLostM || Len(p[1]) > kLostM)) { openS = inS = -1.0; n = head = 0; }
        if (!Open()) {
            const bool in = Len(Sub(p[0], Ring(k, tool, 0))) <= kZoneM && Len(Sub(p[1], Ring(k, tool, 1))) <= kZoneM;
            if (!in) { inS = -1.0; return Step::Show; }
            if (inS < 0.0) { inS = now; }
            if (now - inS < kArmS) { return Step::Show; }
            openS = now;
            n = head = 0;
            Add(now, p);
            return Step::Opened;
        }
        for (int i = 0; i < n; ++i) {
            const S& o = s[(head + i) % kCap];
            if (now - o.t <= kMoveS && Moved(kind, tool, o.p, p)) { return Step::Done; }
        }
        Add(now, p);
        return Step::Open;
    }
private:
    void Add(double now, const V3 p[2])
    {
        if (n == kCap) { head = (head + 1) % kCap; --n; }
        s[(head + n++) % kCap] = { now, { p[0], p[1] } };
    }
};

}  // namespace sign

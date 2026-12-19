// hitcam_logic.h - pure: what a hit does to the view (local test 4 S1, Jay: "dramatically shaking the camera, making me sick").
// The eye anchor of the rig map (world = anchor + Ry(yaw) (p - head)) moves with the player's feet, with the real head, and with whatever
// the game's hit reaction does to the body the camera sits on. Excess = what is left after the feet and the real head: the game's own jolt.
// Tested in tests/hitcam_logic_test.cpp.
#pragma once

#include <cmath>

namespace dlvr {
namespace hitcam {

struct V3 { float x = 0.0f, y = 0.0f, z = 0.0f; };
inline V3 Sub(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline float Len(V3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
// A tracking-space step in the world, as bodycombat::TrackingToWorld turns it (the same (cby, sby)).
inline V3 TurnStep(V3 d, float cby, float sby) { return { d.x * cby + d.z * sby, d.y, -d.x * sby + d.z * cby }; }

// One update: the eye anchor's step against the feet, less the real head's own step (turned into the world).
inline V3 Excess(V3 eye0, V3 feet0, V3 head0, V3 eye1, V3 feet1, V3 head1, float cby, float sby)
{
    const V3 body = Sub(Sub(eye1, feet1), Sub(eye0, feet0)), real = TurnStep(Sub(head1, head0), cby, sby);
    return Sub(body, real);
}
// The body yaw's step in degrees, -180..180.
inline float YawStepDeg(float cby0, float sby0, float cby1, float sby1)
{
    float d = (std::atan2(sby1, cby1) - std::atan2(sby0, cby0)) * 57.29578f;
    while (d > 180.0f) { d -= 360.0f; }
    while (d < -180.0f) { d += 360.0f; }
    return d;
}
// A hit reaction (a stagger), not a death (10..19, cinlook's DEATHLOOK) and not "none" (-1) or "not read" (-99).
inline bool IsHitReaction(long t) { return t >= 0 && !(t >= 10 && t <= 19); }
// After the reaction type goes back to none, the body settles for this long: still counted.
constexpr unsigned long long kSettleMs = 300;
// A step this big in one update is the reader catching up (a teleport, a load), not a jolt: left out.
constexpr float kTeleportM = 0.5f;

}  // namespace hitcam
}  // namespace dlvr

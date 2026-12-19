// hitcam_logic_test.cpp - the [HITCAM] probe's arithmetic (hitcam_logic.h).
#include "../ovr2xr/hitcam_logic.h"

#include <cmath>
#include <cstdio>

using namespace dlvr::hitcam;

static int g_n = 0, g_fail = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    const float cby = 0.0f, sby = 1.0f;   // the body turned 90 deg: tracking +x goes to world -z (as TrackingToWorld has it)
    // the player walks 1 m and the eye goes with the feet: nothing left
    CHECK(Len(Excess({ 0, 1.6f, 0 }, { 0, 0, 0 }, { 0, 1.7f, 0 }, { 1, 1.6f, 0 }, { 1, 0, 0 }, { 0, 1.7f, 0 }, 1.0f, 0.0f)) < 1e-5f);
    // the real head leans 0.1 m (tracking +x) and the eye follows it through the turned map: nothing left
    const V3 lean = TurnStep({ 0.1f, 0, 0 }, cby, sby);
    CHECK(std::fabs(lean.x) < 1e-6f && std::fabs(lean.z + 0.1f) < 1e-6f);
    CHECK(Len(Excess({ 0, 1.6f, 0 }, {}, { 0, 1.7f, 0 }, { lean.x, 1.6f, lean.z }, {}, { 0.1f, 1.7f, 0 }, cby, sby)) < 1e-5f);
    // the game's reaction throws the eye 6 cm back while the feet and the head stay: all of it is the jolt
    CHECK(std::fabs(Len(Excess({ 0, 1.6f, 0 }, {}, { 0, 1.7f, 0 }, { 0, 1.6f, 0.06f }, {}, { 0, 1.7f, 0 }, 1.0f, 0.0f)) - 0.06f) < 1e-5f);
    // yaw steps wrap
    CHECK(std::fabs(YawStepDeg(1.0f, 0.0f, 0.0f, 1.0f) - 90.0f) < 1e-3f);
    CHECK(std::fabs(YawStepDeg(std::cos(3.1f), std::sin(3.1f), std::cos(-3.1f), std::sin(-3.1f)) - (6.2831853f - 6.2f) * 57.29578f) < 1e-2f);
    // a stagger counts, a death, none and not-read do not
    CHECK(IsHitReaction(0) && IsHitReaction(1) && IsHitReaction(9) && IsHitReaction(20));
    CHECK(!IsHitReaction(-1) && !IsHitReaction(-99) && !IsHitReaction(10) && !IsHitReaction(19));
    std::printf("hitcam: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

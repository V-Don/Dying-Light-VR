// Standalone unit test for src/src/ovr2xr/bodyfit_logic.h (BF1: the calibration's body part). Exit code = failures.
#include "../ovr2xr/bodyfit_logic.h"
#include <cstdio>
using namespace dlvr::bodyfit;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d  %s\n", __LINE__, #c); ++g_fail; } } while (0)
static bool Near(float a, float b, float e = 0.002f) { return std::fabs(a - b) < e; }

int main()
{
    // where the hands count as being in the pose (from the head: right, up, behind)
    CHECK(InPlace(kStomach, 0, { 0.08f, -0.55f, -0.22f }) && InPlace(kStomach, 1, { -0.08f, -0.55f, -0.22f }));
    CHECK(!InPlace(kStomach, 0, { 0.10f, -0.30f, -0.65f }) && !InPlace(kStomach, 0, { 0.25f, -1.0f, 0.0f }));   // stretched out; hanging down
    CHECK(InPlace(kShoulders, 0, { 0.18f, -0.12f, 0.15f }) && !InPlace(kShoulders, 0, { 0.18f, -0.12f, -0.40f }));
    CHECK(InPlace(kWaist, 1, { -0.24f, -0.70f, 0.0f }) && !InPlace(kWaist, 1, { 0.24f, -0.70f, 0.0f }));       // each hand on its own side
    CHECK(InPlace(kThighs, 0, { 0.20f, -0.90f, 0.0f }) && !InPlace(kThighs, 0, { NAN, -0.9f, 0.0f }) && !InPlace(9, 0, {}));

    // the middle sample: one wild reading does not move it
    Samples s;
    for (int i = 0; i < 100; ++i) { s.Add({ i == 7 ? 5.0f : 0.1f, -0.5f, -0.2f }); }
    CHECK(s.n == kTarget && Near(s.Middle().x, 0.1f) && Near(s.Middle().z, -0.2f));

    // nothing measured: the game's own body, no holster moves
    Rest none;
    const Torso game = TorsoOf(none);
    const Spots still = Place(none, game);
    float ax, az;
    HalfAxes(game, -0.3f, &ax, &az);
    CHECK(!game.on && Near(ax, kAx) && Near(az, kAz) && !still.vest[0].set && !still.vest[4].set && !still.shoulder[0].set && !still.lamp.set);

    // a broad player: belly 7 cm and chest 4 cm further out than the drawn body, waist 27 cm to each side
    Rest r;
    for (bool& b : r.ok) { b = true; }
    for (int h = 0; h < 2; ++h) {
        const float side = h ? -1.0f : 1.0f;
        r.p[kStomach][h] = { side * 0.06f, -0.28f, 0.25f };
        r.p[kChest][h] = { side * 0.10f, 0.02f, 0.21f };
        r.p[kShoulders][h] = { side * 0.18f, 0.26f, -0.08f };
        r.p[kWaist][h] = { side * 0.27f, -0.42f, 0.03f };
        r.p[kThighs][h] = { side * 0.20f, -0.65f, 0.03f };
    }
    const Torso t = TorsoOf(r);
    CHECK(t.on && t.bellyAz > t.chestAz && t.chestAz > kAz && t.waistAx > 0.24f);
    CHECK(Near(Front(t, 0.06f, -0.28f), 0.25f, 0.004f) && Near(Front(t, 0.10f, 0.02f), 0.21f, 0.02f));   // the surface is where the hands lay
    const Spots p = Place(r, t);
    CHECK(p.vest[0].set && p.vest[0].at.x < 0.0f && p.vest[1].at.x > 0.0f && Near(p.vest[0].at.y, 0.02f) && Near(p.vest[2].at.y, 0.02f - kRowM));
    CHECK(p.vest[2].at.z > 0.19f);                                                             // the lower row is not inside the player
    CHECK(Near(p.vest[5].at.x, -0.27f) && Near(p.vest[6].at.x, 0.27f) && Near(p.vest[6].at.y, -0.42f));
    CHECK(p.vest[4].at.x < -0.14f && p.vest[4].at.y < -0.42f && Near(p.pouchY, -0.44f));
    CHECK(p.shoulder[0].at.x < 0.0f && p.shoulder[1].at.x > 0.0f && Near(p.shoulder[1].at.y, 0.26f));
    CHECK(p.lamp.at.x < -0.14f && p.lamp.at.y > 0.20f && p.lamp.at.z > 0.15f);
    for (const Spot& v : p.vest) {   // none of them is inside the body, none is off it (LimitToBody's lines: 1.1 to 2.0)
        HalfAxes(t, v.at.y, &ax, &az);
        const float u = v.at.x / ax, w = (v.at.z - kZ0) / az, d = std::sqrt(u * u + w * w);
        CHECK(d > 1.0f && d < 2.0f);
    }

    // a thinner player than the drawn body: never inside it. Nonsense: held
    Rest thin = r;
    for (int h = 0; h < 2; ++h) { thin.p[kStomach][h].z = 0.05f; thin.p[kChest][h].z = 0.08f; thin.p[kWaist][h].x *= 0.4f; }
    const Torso tt = TorsoOf(thin);
    CHECK(Near(tt.bellyAz, kAz) && Near(tt.chestAz, kAz) && Near(tt.waistAx, kAx));
    Rest wild = r;
    for (int h = 0; h < 2; ++h) { wild.p[kStomach][h].z = 0.9f; wild.p[kWaist][h].x *= 4.0f; wild.p[kWaist][h].y = -3.0f; }
    const Torso tw = TorsoOf(wild);
    CHECK(tw.bellyAz <= 0.27f && tw.waistAx <= 0.29f && tw.loY >= -0.75f && Place(wild, tw).vest[5].at.y >= -0.65f);

    std::printf("%s, %d failures\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail;
}

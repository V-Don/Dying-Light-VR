// Standalone unit test for src/ovr2xr/plant_logic.h - NOT part of the DLL build. Exit code = failures.
#include "plant_logic.h"

#include <cstdio>
#include <initializer_list>

using namespace plant;

static int g_n = 0, g_fail = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
static float Gap(const char* mesh, V3 p) { const Leaves* l = Find(mesh); return l ? heavy::Len(heavy::Sub(Nearest(*l, p), p)) : 99.0f; }

int main()
{
    // which meshes have leaves to hold
    for (const char* m : { "pot_ficus_a", "pot_ficus_a.msh", "pot_flower_a.msh", "pot_flower_b", "pot_flower_in_a", "pot_palm_a", "pot_palm_a.msh", "plant_a", "plant_b.msh", "roof_bush_a.msh", "roof_bush_b" }) { CHECK(Find(m)); }
    for (const char* m : { "pot_ficus_a#01.msh", "pot_ficus", "pot_ficus_ab", "kitchen_pot_a", "pottery_a", "vase_a", "roof_bush", "roof_bush_a#01.msh", "plant_ab", "" }) { CHECK(!Find(m)); }
    CHECK(!Find(nullptr));

    // test 20: the palm in the ficus' leaves, 0.87 m above the pot. The leaves are there, the grip point is the palm itself
    CHECK(Gap("pot_ficus_a", { 0.20f, 1.38f, 0.10f }) < 1e-5f);
    CHECK(ByLeaves(0.87f, 0.0f));
    // the last leaf tips, half a metre outside: not offered, not gripped (reach 0.15)
    CHECK(Gap("pot_ficus_a", { 0.95f, 1.40f, 0.0f }) > 0.15f + kGripMoreM);
    // just outside: the point is on the leaves, on the hand's side, no further off than the reach
    const V3 p = { 0.55f, 1.40f, 0.0f }, q = Nearest(*Find("pot_ficus_a"), p);
    CHECK(std::fabs(q.x - 0.45f) < 1e-4f && std::fabs(q.y - 1.40f) < 1e-4f && std::fabs(q.z) < 1e-4f);
    // over the top and under the pot's rim: the ends of the stem
    CHECK(std::fabs(Gap("pot_ficus_a", { 0.0f, 2.1f, 0.0f }) - 0.1f) < 1e-4f && std::fabs(Gap("pot_ficus_a", { 0.0f, 0.42f, 0.0f }) - 0.1f) < 1e-4f);

    // the palm tree: a thin trunk, then the crown; two hands may take both
    CHECK(Gap("pot_palm_a", { 0.05f, 0.90f, 0.0f }) < 1e-5f && Gap("pot_palm_a", { 0.40f, 1.60f, 0.1f }) < 1e-5f);
    CHECK(Gap("pot_palm_a", { 0.40f, 0.90f, 0.0f }) > 0.20f);

    // round 24: the roof bushes hang over one side (+z), below their own foot. A hand there holds the leaves where it is
    CHECK(Gap("roof_bush_a", { 0.10f, -0.70f, 0.85f }) < 1e-5f && Gap("roof_bush_a", { -0.50f, -0.30f, 0.70f }) < 1e-5f && Gap("roof_bush_a", { 0.0f, 0.45f, -0.10f }) < 1e-5f);
    CHECK(Gap("roof_bush_b", { 0.05f, -0.65f, 0.40f }) < 1e-5f && Gap("roof_bush_b", { 0.30f, 0.0f, 0.35f }) < 1e-5f);
    // under the pot itself, and on the side where nothing hangs, is only air
    CHECK(Gap("roof_bush_a", { 0.0f, -0.60f, 0.0f }) > 0.15f + kGripMoreM && Gap("roof_bush_a", { 0.0f, -0.30f, -0.60f }) > 0.5f && Gap("roof_bush_b", { 0.0f, -0.60f, -0.20f }) > 0.3f);
    // the place on the curtain is the nearest one: straight in from the front, round the corner from the side
    const V3 c = Nearest(*Find("roof_bush_a"), { 0.10f, -0.30f, 1.10f });
    CHECK(std::fabs(c.x - 0.10f) < 1e-4f && std::fabs(c.y + 0.30f) < 1e-4f && std::fabs(c.z - 0.98f) < 1e-4f);
    CHECK(Gap("plant_b", { 0.25f, 0.55f, 0.10f }) < 1e-5f && Gap("plant_a", { 0.05f, 0.50f, 0.0f }) < 1e-5f && Gap("plant_a", { 0.40f, 0.50f, 0.0f }) > 0.2f);
    // every place given back lies in a hold: asked again it does not move
    for (const char* m : { "roof_bush_a", "roof_bush_b", "plant_a", "plant_b", "pot_ficus_a", "pot_palm_a" }) {
        for (float x = -1.0f; x <= 1.0f; x += 0.25f) { for (float y = -1.0f; y <= 2.0f; y += 0.25f) { for (float z = -1.0f; z <= 1.2f; z += 0.25f) {
            CHECK(Gap(m, Nearest(*Find(m), { x, y, z })) < 1e-4f);
        } } }
    }

    // the pot first: a hand on it holds it, not the leaves above
    CHECK(!ByLeaves(0.00f, 0.0f) && !ByLeaves(0.02f, 0.0f) && ByLeaves(0.10f, 0.0f) && !ByLeaves(0.10f, 0.12f) && !ByLeaves(99.0f, NAN));

    std::printf("%s %d checks, %d failures\n", g_fail ? "FAILED" : "PASSED", g_n, g_fail);
    return g_fail ? 1 : 0;
}

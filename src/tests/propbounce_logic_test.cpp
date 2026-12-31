// propbounce_logic_test.cpp - KL2: which families would only bounce (propbounce_logic.h over the generated propphys_table.inc). Prints them for the report.
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../ovr2xr/propbounce_logic.h"
#include "../ovr2xr/propphys_table.inc"

using namespace dlvr;
#define N(a) static_cast<int>(sizeof(a) / sizeof((a)[0]))
static const propphys::Table KPP = { kPpMaterials, N(kPpMaterials), kPpParts, N(kPpParts), kPpFamilies, N(kPpFamilies), kPpTokens, N(kPpTokens), kPpPresets, N(kPpPresets), kPpMeshes, N(kPpMeshes) };
static int g_n = 0, g_fail = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int Of(const char* key)
{
    for (int i = 0; i < KPP.nFam; ++i) { if (!std::strcmp(KPP.fam[i].key, key)) { return propbounce::Bounces(KPP, i, KPP.fam[i].kg); } }
    std::printf("no family %s\n", key);
    return -9;
}
int main()
{
    int out = 0, hard = 0;
    std::printf("would only bounce (1.5 kg and up; everything lighter is out anyway):");
    for (int i = 0; i < KPP.nFam; ++i) {
        if (propbounce::Bounces(KPP, i, KPP.fam[i].kg) != 1) { ++hard; continue; }
        if (KPP.fam[i].kg >= impact::kXrayMinKg) { std::printf(" %s", KPP.fam[i].key); }
        ++out;
    }
    std::printf("\n%d families out, %d hit hard\n", out, hard);
    for (const char* k : { "bottle_plastic", "box_cardboard", "carton_stack", "books", "pillow", "cushion_large", "garbage_bag", "bed_mattress", "tarp", "rope_coil", "crate_plastic", "bucket_plastic", "traffic_cone", "chair_plastic", "bin_lid", "rug", "backpack" }) { CHECK(Of(k) == 1); }
    for (const char* k : { "sandbag", "sack_cement", "sack_grain", "pottery", "vase_large", "plant_pot", "brick", "block_cmu", "crate_wood", "drum_steel_empty", "drum_hdpe_empty", "propane_20lb_full", "tyre", "tv_crt", "chair_wood", "pan_cast_iron", "microwave", "toolbox", "stool", "gas_can_plastic_full", "battery_car", "fridge" }) { CHECK(Of(k) == 0); }
    CHECK(propbounce::Bounces(KPP, -1, 5.0f) == -1);
    std::printf("%d checks, %d failures\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

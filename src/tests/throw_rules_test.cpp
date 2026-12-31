// throw_rules_test.cpp - PROPS AP1: every line of tools/propphys/throw_rules.tsv, asked again of the headers' own functions. The table is what the
// report shows Jay and what throw_rules.py --check judges; this test is what makes its numbers the game's.
#include "../ovr2xr/propphys_logic.h"
#include "../ovr2xr/propphys_table.inc"
#include "../ovr2xr/propsound_pick.h"
#include "../ovr2xr/propindex_logic.h"
#include "../ovr2xr/impact_logic.h"
#include "../ovr2xr/xray_logic.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>
using namespace dlvr::propphys;
static int g_fail = 0, g_n = 0;
static std::string g_mesh;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d, %s: %s\n", __LINE__, g_mesh.c_str(), #c); } } while (0)
#define N(a) static_cast<int>(sizeof(a) / sizeof((a)[0]))
static const Table T = { kPpMaterials, N(kPpMaterials), kPpParts, N(kPpParts), kPpFamilies, N(kPpFamilies), kPpTokens, N(kPpTokens),
                         kPpPresets, N(kPpPresets), kPpMeshes, N(kPpMeshes), kPpNeverClasses, N(kPpNeverClasses), kPpNeverWords,
                         N(kPpNeverWords), kPpKeepEngineClasses, N(kPpKeepEngineClasses), kPpBlasts, N(kPpBlasts), kPpThrownClasses,
                         N(kPpThrownClasses), kPpDynObjs, N(kPpDynObjs), kPpLootClasses, N(kPpLootClasses), kPpClassPins, N(kPpClassPins) };

static std::vector<std::string> Split(const std::string& l)
{
    std::vector<std::string> v; size_t a = 0;
    for (size_t b; (b = l.find('\t', a)) != std::string::npos; a = b + 1) { v.push_back(l.substr(a, b - a)); }
    v.push_back(l.substr(a));
    return v;
}
static bool Near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

// what the game would show for a prop of the player's: the ask (weight, fall), then the chance
static int Shows(float kg, float mps, float fallM)
{
    dlvr::impact::XrayAsk a; a.players = true; a.kg = kg; a.above = fallM > 0.0f; a.fallM = fallM;
    const char* why = "";
    const dlvr::impact::XrayAs as = dlvr::impact::XrayOf(a, &why);
    if (as == dlvr::impact::XrayAs::No) { return 0; }
    return xray::Percent(as == dlvr::impact::XrayAs::Fell ? xray::kDrop : kg >= xray::kHeavyKg ? xray::kHeavy : xray::kProp, mps)   /* impact.cpp XrayFor */;
}

int main()
{
    std::string path = __FILE__;
    path = path.substr(0, path.find_last_of("/\\") + 1) + "../../tools/propphys/throw_rules.tsv";
    std::ifstream f(path);
    CHECK(f.good());
    std::map<std::string, size_t> col;
    std::string l;
    int rows = 0;
    while (std::getline(f, l)) {
        if (!l.empty() && l.back() == '\r') { l.pop_back(); }
        if (l.empty() || l[0] == '#') { continue; }
        const std::vector<std::string> v = Split(l);
        if (col.empty()) { for (size_t i = 0; i < v.size(); ++i) { col[v[i]] = i; } continue; }
        const auto num = [&](const char* c) { return static_cast<float>(std::atof(v[col.at(c)].c_str())); };
        const std::string mesh = v[col.at("mesh")], held = v[col.at("held")], breaks = v[col.at("breaks")];
        g_mesh = mesh; ++rows;
        const float kg = num("kg"), mps = num("throw_mps"), drop2 = std::sqrt(2.0f * 9.81f * 2.0f), drop10 = std::sqrt(2.0f * 9.81f * 10.0f);
        // the family is the one the game finds, and its hold and cap are the headers'
        const Lookup k = Find(T, mesh.c_str());
        CHECK(k.family >= 0 && !k.piece && !NeverProp(T, "PhysicsObject", mesh.c_str()));
        if (k.family < 0) { continue; }
        const FamilyRow& fam = kPpFamilies[k.family];
        CHECK(v[col.at("kind")] == fam.key);
        const propcat::Hold h = HoldFor(fam, kg);
        CHECK(held == (h == propcat::Hold::OneHand ? "one" : h == propcat::Hold::TwoHands ? "two" : "push"));
        CHECK(Near(mps, h == propcat::Hold::PushOnly ? 0.0f : propcat::ThrowSpeedCap(kg, h == propcat::Hold::TwoHands), 0.011f));
        // the x-ray's chance, at the header's own rules (one percent for the speed's rounding)
        CHECK(Near(num("xray_thrown"), static_cast<float>(Shows(kg, mps, 0.0f)), 1.0f));
        CHECK(Near(num("xray_drop2"), static_cast<float>(Shows(kg, drop2, 2.0f)), 1.0f));
        CHECK(Near(num("xray_drop10"), static_cast<float>(Shows(kg, drop10, 10.0f)), 1.0f));
        // the sound's class and how far it is heard; a clay pot that breaks is heard as far as the game code says
        CHECK(v[col.at("sound")] == propsound::kPsClasses[propsound::ClassOf(mesh.c_str())].name);
        const auto heard = [&](float at) {
            const float m = propsound::PropNoiseM(mesh.c_str(), at, kg);
            return breaks != "no" && at >= (propidx::FrailOf(mesh.c_str()) == propidx::Frail::Screen ? dlvr::impact::kScreenMps : propidx::kPotBreakMps) ? std::fmax(m, propidx::FrailNoiseM(mesh.c_str())) : m;
        };
        CHECK(Near(num("heard_m"), heard(mps), 0.15f) || (num("heard_m") == 0.0f && heard(mps) < propsound::kNoiseMinM + 0.1f));
        CHECK(Near(num("heard_drop10_m"), heard(drop10), 0.15f));
    }
    g_mesh = "the table";
    CHECK(rows > 200);
    std::printf("throw_rules_test: %d props, %d checks, %d failed\n", rows, g_n, g_fail);
    return g_fail ? 1 : 0;
}

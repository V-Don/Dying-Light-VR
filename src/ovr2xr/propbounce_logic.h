// propbounce_logic.h - KL2: how much of a prop is soft or hollow, from its family's parts and their materials (propphys_table.inc). What that means for a fall
// is impact_logic.h's OnlyBounces. Pure; tests/propbounce_logic_test.cpp.
#pragma once
#include <cstring>
#include "impact_logic.h"
#include "propphys_logic.h"

namespace dlvr {
namespace propbounce {

enum class Feel { Hard, Soft, Hollow };
inline Feel FeelOf(const char* material)
{
    static const char* const kSoft[] = { "cloth", "foam", "fabric_upholstery", "paper", "cardboard", "straw", "leather", "cord_wrap", "tape_wrap", "polymer_light" };
    static const char* const kHollow[] = { "polymer", "polymer_hdpe", "rubber", "liquid_water", "ash", "energy" };
    for (const char* m : kSoft) { if (material && !std::strcmp(material, m)) { return Feel::Soft; } }
    for (const char* m : kHollow) { if (material && !std::strcmp(material, m)) { return Feel::Hollow; } }
    return Feel::Hard;
}
// 1 = it would only bounce, 0 = it hits hard, -1 = nobody knows what it is made of
inline int Bounces(const propphys::Table& t, int family, float kg)
{
    if (family < 0 || family >= t.nFam || t.fam[family].partN <= 0) { return -1; }
    float soft = 0.0f, hollow = 0.0f;
    for (int i = 0; i < t.fam[family].partN; ++i) {
        const propphys::PartRow& p = t.part[t.fam[family].part0 + i];
        const Feel f = p.mat >= 0 && p.mat < t.nMat ? FeelOf(t.mat[p.mat].name) : Feel::Hard;
        soft += f == Feel::Soft ? p.share : 0.0f;
        hollow += f == Feel::Hollow ? p.share : 0.0f;
    }
    return impact::OnlyBounces(soft, hollow, kg) ? 1 : 0;
}

}  // namespace propbounce
}  // namespace dlvr

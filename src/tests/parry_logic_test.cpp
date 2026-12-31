// parry_logic_test.cpp - PE2: the slider goes one way only, 3 is the old rule, the default is easier than that.
#include "../ovr2xr/parry_logic.h"
#include <cstdio>
using namespace parry;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    const Ease old = Of(3.0f), is = Of(kEasyDefault);
    CHECK(std::fabs(old.reachM - 0.05f) < 1e-5f && std::fabs(old.parryS - 0.20f) < 1e-5f && std::fabs(old.blockS - 0.40f) < 1e-5f && std::fabs(old.tipMps - 1.0f) < 1e-5f);
    CHECK(is.reachM > old.reachM && is.parryS > old.parryS && is.blockS > old.blockS && is.tipMps < old.tipMps);
    Ease was = Of(kEasyMin);
    for (float e = kEasyMin; e <= kEasyMax + 0.01f; e += 0.25f) {
        const Ease x = Of(e);
        CHECK(x.reachM >= was.reachM && x.parryS >= was.parryS && x.blockS >= was.blockS && x.tipMps <= was.tipMps && x.blockS > x.parryS);
        was = x;
    }
    CHECK(Of(-5.0f).reachM == Of(1.0f).reachM && Of(99.0f).reachM == Of(10.0f).reachM && Of(NAN).reachM == Of(1.0f).reachM);
    CHECK(Fresh(false, 0.0f, 0.0f, 0.8f) && Fresh(true, 0.1f, 1.2f, 0.8f) && !Fresh(true, 1.1f, 1.2f, 0.8f) && !Fresh(true, 0.1f, 0.3f, 0.8f));
    std::printf("parry_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

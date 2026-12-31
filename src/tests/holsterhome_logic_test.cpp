// holsterhome_logic_test.cpp - A: a dropped gun goes back to ITS holster or to none, and a weapon let go at a full one takes the place.
#include "../ovr2xr/weaponholster_logic.h"
#include <cstdio>

static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    using namespace dlvr::weaponholster;
    const int home[4] = { -1, 77, 12, 77 };
    const bool open[4] = { true, false, true, true };
    CHECK(HomeSlot(home, open, 4, 77) == 3);    // its first home is taken now, the second is free
    CHECK(HomeSlot(home, open, 4, 12) == 2 && HomeSlot(home, open, 4, 5) == -1 && HomeSlot(home, open, 4, -1) == -1);
    const bool none[4] = {};
    CHECK(HomeSlot(home, none, 4, 77) == -1);
    CHECK(SwapAtFull(true, true) && !SwapAtFull(false, true) && !SwapAtFull(true, false));
    std::printf("holsterhome_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

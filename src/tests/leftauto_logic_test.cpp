// leftauto_logic_test.cpp - common/leftauto_logic.h: the game's update of the left fire controller, as read at +DA2EFD, with and without the left trigger
#include "../common/leftauto_logic.h"
#include <cstdio>
using namespace dlvr::leftauto;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// 1 s at 90 Hz: the press fires one shot; the poll writes the right trigger's state, then our decision, then the game's repeat every 0.1 s
static int Shots(int type, bool left, bool right, bool fix, bool ours = true, unsigned long long ago = 11)
{
    int shots = left ? 1 : 0, wait = 0;
    float at = kUp;
    for (int i = 0; i < 90; ++i) {
        if (!right) { at = kUp; } else if (at == kUp) { at = 5.0f; }
        if (fix) {
            const Down d = Decide(ours, left, ago, type, at);
            if (d == Down::Start) { at = 5.0f; } else if (d == Down::Clear) { at = kUp; }
        }
        if (++wait >= 9 && (type == 3 || type == 4) && at != kUp) { ++shots; wait = 0; }
    }
    return shots;
}
int main()
{
    CHECK(Shots(3, true, false, false) == 1);                                       // test 20: one shot a pull
    CHECK(Shots(3, true, false, true) == 11);                                       // held: the gun's own pace
    CHECK(Shots(3, true, false, true) == Shots(3, true, true, false));              // .. the same as the right trigger's
    CHECK(Shots(4, true, false, true) == Shots(3, true, false, true));
    CHECK(Shots(1, true, false, true) == 1 && Shots(2, true, false, true) == 1);    // a pistol, a single shot, a burst: as they were
    CHECK(Shots(3, false, true, true) == 0);                                        // the right trigger alone does not run the left gun
    CHECK(Shots(3, false, false, true) == 0);
    CHECK(Shots(3, true, false, true, false) == 1 && Shots(3, true, false, true, true, 500) == 1);   // another's controller, or a trigger not read
    CHECK(Decide(true, true, 0, 3, 7.0f) == Down::Leave && Decide(true, false, 0, 3, kUp) == Down::Leave);
    std::printf("leftauto_logic_test: %d failure(s)\n", g_fail);
    return g_fail;
}

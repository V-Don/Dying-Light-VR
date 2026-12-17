// lodge_logic_test.cpp - checks for lodge_logic.h (L1: a lodged blade stays in through the thrust).
#include "../ovr2xr/lodge_logic.h"
#include "../ovr2xr/arrowpull_logic.h"
#include <cstdio>
#include <initializer_list>

using namespace lodge;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static bool Near(float a, float b, float e = 1.0e-4f) { return std::fabs(a - b) <= e; }

int main()
{
    const float pin[3] = { 1, 1, 1 }, out[3] = { 0, 0, 1 };   // the blade went in along -z
    {   // the split
        const float in[3] = { 1, 1, 0.5f }, side[3] = { 1.4f, 1, 1 }, pull[3] = { 1, 1, 1.3f }, far[3] = { 1, 1, -0.2f };
        Gap g = Split(in, pin, out, 0.2f);
        CHECK(Near(g.along, -0.5f) && Near(g.side, 0) && Near(g.over, 0));          // the follow-through is free
        g = Split(side, pin, out, 0.2f);
        CHECK(Near(g.along, 0) && Near(g.side, 0.4f) && Near(g.over, 0.4f));
        CHECK(Near(Split(pull, pin, out, 0.2f).over, 0.0f, 1e-3f));                  // up to the freeing stretch + the spare
        CHECK(Near(Split(pull, pin, out, 0.0f).over, 0.2f, 1e-3f));
        CHECK(Near(Split(far, pin, out, 0.2f).over, 0.3f, 1e-3f));                   // past an arm's follow-through
    }
    // test 40's three: gap 0.46-0.53 m within 61 ms, whatever its direction - never torn in the grace
    for (float gap : { 0.46f, 0.53f, 0.47f }) {
        Tear t{};
        bool torn = false;
        for (unsigned ms = 0; ms < kGraceMs; ms += 11) { torn |= Torn(t, 1000 + ms, ms, gap, 0.36f, true); }
        CHECK(!torn);
    }
    {   // after the grace: only a gap that lasts
        Tear t{};
        CHECK(!Torn(t, 1300, 300, 0.5f, 0.45f, false) && !Torn(t, 1400, 400, 0.5f, 0.45f, false));
        CHECK(Torn(t, 1450, 450, 0.5f, 0.45f, false));
        t = Tear{};
        CHECK(!Torn(t, 1300, 300, 0.5f, 0.45f, false) && !Torn(t, 1400, 400, 0.1f, 0.45f, false));   // back in reach: the clock starts again
        CHECK(!Torn(t, 1460, 460, 0.5f, 0.45f, false) && !Torn(t, 1600, 600, 0.5f, 0.45f, false) && Torn(t, 1610, 610, 0.5f, 0.45f, false));
        t = Tear{};
        CHECK(!Torn(t, 1300, 300, 0.3f, 0.45f, true) && Torn(t, 1450, 450, 0.3f, 0.45f, true));      // a flung body: the smaller gap
        t = Tear{};
        CHECK(!Torn(t, 1300, 300, 0.2f, 0.45f, true) && !Torn(t, 1900, 900, 0.2f, 0.45f, true));
    }
    {   // the hardest pull-out of test 40 in bone (332 N x2 = 0.55 m of stretch) can be reached before the tear: test 39's order was wrong
        const float need = 332.0f * 2.0f, stretch = need / arrowpull::kHandNPerM, v[3] = { 0, 0, 0.5f };
        const float hand[3] = { 1, 1, 1 + stretch + 0.01f };
        CHECK(stretch > 0.45f * 0.8f);   // the old tear distance in bone
        CHECK(arrowpull::PullCheckN(pin, hand, v, out, 332.0f, true, false).out);
        CHECK(Split(hand, pin, out, stretch).over < 0.01f);
    }
    CHECK(!MayPull(0) && !MayPull(249) && MayPull(250));
    std::printf("lodge_logic_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

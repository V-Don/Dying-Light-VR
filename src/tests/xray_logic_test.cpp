// xray_logic_test.cpp - xray_logic.h
#include "../ovr2xr/xray_logic.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>
using namespace xray;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main()
{
    {   // 20 punches, one a second: each choice shows more of them than the one before; always = all, off = none
        const int want[kOftenN] = { 0, 2, 4, 10, 20 };
        for (int often = 0; often < kOftenN; ++often) {
            State s;
            int shown = 0;
            for (int i = 0; i < 20; ++i) { shown += Decide(s, kFist, 6.0f, 1000 + 1000ull * i, often).show; }
            CHECK(shown == want[often]);
        }
    }
    {   // always, 0.4 s apart: every punch, the slow motion once. A choice out of range is off or always, never a read past the table
        State s;
        int shown = 0, slow = 0;
        for (int i = 0; i < 6; ++i) { const Out o = Decide(s, kFist, 6.0f, 1000 + 400ull * i, kAlways); shown += o.show; slow += o.slow; }
        CHECK(shown == 6 && slow == 1);
        CHECK(Decide(s, kFist, 6.0f, 9000, 99).show && !Decide(s, kFist, 6.0f, 9001, -1).show);
    }
    {   // what is thrown neither waits for the punches' gap nor takes a punch's turn
        State s;
        CHECK(Decide(s, kThrown, 9.0f, 1000, kOff).show && Decide(s, kFist, 6.0f, 1100, kLess).show && Decide(s, kThrown, 9.0f, 2000, kLess).show);
    }
    {   // a tap, a slow throw, not a number, an unknown kind: none, and they use nothing up
        State s;
        CHECK(!Decide(s, kFist, 2.0f, 1000).show && !Decide(s, kThrown, 3.0f, 1000).show && !Decide(s, kFist, NAN, 1000).show && !Decide(s, 9, 9.0f, 1000).show);
        CHECK(Decide(s, kFist, 5.0f, 1001).slow);
    }
    {   // an assassination: always, always slow, right after anything, however slow the blade was, whatever the switch and the dice say
        State s;
        CHECK(Decide(s, kFist, 6.0f, 1000).slow);
        for (int i = 0; i < 5; ++i) { const Out o = Decide(s, kSilent, i ? 0.4f : NAN, 1001 + 10ull * i, kOff, 99); CHECK(o.show && o.slow); }
        CHECK(!Decide(s, kThrown, 9.0f, 1200).show && !Decide(s, kFist, 6.0f, 1500, kAlways).slow);   // and the others wait after it as after any
    }
    {   // a throw right after a punch still shows; a charge shows however slow it is
        State s;
        CHECK(Decide(s, kFist, 5.0f, 1000).show && Decide(s, kKicked, 9.0f, 1300).show && Decide(s, kBlast, 1.0f, 3000).slow);
    }
    {   // props: by chance, more with speed; the drop is the likeliest; a no from the dice uses nothing up
        CHECK(Percent(kProp, 4.9f) == 0 && Percent(kProp, 5.0f) == 25 && Percent(kProp, 30.0f) == 55 && Percent(kThrown, 9.0f) == 100);
        CHECK(Percent(kDrop, 14.0f) == 90 && Percent(kDrop, 10.0f) == 65 && Percent(kSwung, 8.0f) == 35 && Percent(kDrop, NAN) == 0);
        State s;
        CHECK(!Decide(s, kDrop, 14.0f, 1000, kOften, 90).show && Decide(s, kDrop, 14.0f, 1001, kOften, 89).slow);
        CHECK(!Decide(s, kSwung, 3.0f, 5000, kOften, 0).show && Decide(s, kSwung, 4.0f, 5000, kOften, 14).show);
    }
    {   // HX1: heavy ones from 3.5 m/s, and from 5 on as every prop; nothing else moved
        CHECK(Percent(kHeavy, 3.4f) == 0 && Percent(kHeavy, 3.5f) == 25 && Percent(kHeavy, 4.9f) == 25 && Percent(kHeavy, NAN) == 0 && Percent(kProp, 3.5f) == 0);
        int was = 0;
        for (float v = 3.0f; v < 20.0f; v += 0.1f) {
            const int p = Percent(kHeavy, v);
            CHECK(p >= was && (v < 5.0f || p == Percent(kProp, v)));
            was = p;
        }
        State s;
        CHECK(!Decide(s, kHeavy, 3.6f, 1000, kOften, 25).show && Decide(s, kHeavy, 3.6f, 1000, kOften, 24).show);
    }
    {   // KL2: the dice of the hit travel with its kind
        for (int by = 0; by < kByN; ++by) {
            CHECK(ByOf(by) == by && RollOf(by) == -1);
            for (int r : { 0, 1, 50, 99 }) { CHECK(ByOf(WithRoll(by, r)) == by && RollOf(WithRoll(by, r)) == r); }
        }
        CHECK(ByOf(-1) == -1 && RollOf(-1) == -1);
    }
    std::printf("%s: %d failure(s)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail;
}

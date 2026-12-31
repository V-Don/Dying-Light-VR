// signkill_logic_test.cpp - SG1: both hands in their rings open the sign, the shown move (or its mirror) kills, and ordinary moves do not.
#include "../ovr2xr/signkill_logic.h"
#include <cstdio>
#include <functional>
using namespace sign;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

struct Result { bool opened = false, done = false; };
// a second in the rings, then the move (0 .. 1 over s seconds), at 70 updates a second
static Result Run(Kind k, int tool, float s, const std::function<void(float, V3*)>& move, double hold = 1.0)
{
    Sign g;
    Result r;
    for (int i = 0; i < 200; ++i) {
        const double now = 5.0 + i / 70.0;
        const float t = now - 5.0 < hold ? 0.0f : std::fmin(1.0f, static_cast<float>(now - 5.0 - hold) / s);
        V3 p[2] = { Ring(k, tool, 0), Ring(k, tool, 1) };
        move(t, p);
        const Step st = g.Update(now, k, tool, p);
        r.opened = r.opened || st == Step::Opened;
        if (st == Step::Done) { r.done = true; break; }
    }
    return r;
}

int main()
{
    CHECK(KindOf(Hand::Empty, Hand::Empty) == Kind::Twist && KindOf(Hand::Melee, Hand::Empty) == Kind::Draw && KindOf(Hand::Empty, Hand::Melee) == Kind::Draw);
    CHECK(KindOf(Hand::Melee, Hand::Melee) == Kind::None && KindOf(Hand::Other, Hand::Empty) == Kind::None);
    for (const Kind k : { Kind::Twist, Kind::Draw }) {
        for (const int tool : { 0, 1 }) {
            const auto shown = [&](float t, V3* p) {
                for (int h = 0; h < 2; ++h) { const V3 a = Ring(k, tool, h), b = End(k, tool, h); p[h] = { a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), a.z + t * (b.z - a.z) }; }
            };
            const Result r = Run(k, tool, 0.4f, shown);
            CHECK(r.opened && r.done);                                     // the move as it is drawn
            CHECK(!Run(k, tool, 0.4f, shown, 0.05).done);                  // hands only passing through the rings open nothing
            const Result slow = Run(k, tool, 6.0f, shown);
            CHECK(slow.opened && !slow.done);                              // creeping is no move
            const Result still = Run(k, tool, 1.0f, [](float, V3*) {});
            CHECK(still.opened && !still.done);
            const Result both = Run(k, tool, 0.4f, [](float t, V3* p) { for (int h = 0; h < 2; ++h) { p[h].z += 0.4f * t; p[h].y -= 0.2f * t; } });
            CHECK(!both.done);                                             // both hands pushing, or the head walking away
        }
    }
    // the mirror of the picture, and up and down (chin and crown)
    CHECK(Run(Kind::Twist, 0, 0.4f, [](float t, V3* p) { p[0].z -= 0.2f * t; p[1].z += 0.2f * t; }).done);
    CHECK(Run(Kind::Twist, 0, 0.4f, [](float t, V3* p) { p[0].y += 0.2f * t; p[1].y -= 0.2f * t; }).done);
    CHECK(!Run(Kind::Twist, 0, 0.4f, [](float t, V3* p) { p[0].z += 0.4f * t; }).done);          // one hand alone
    CHECK(!Run(Kind::Twist, 0, 0.4f, [](float t, V3* p) { p[0].x += 0.3f * t; p[1].x -= 0.3f * t; }).done);   // the hands taken away to the sides
    CHECK(!Run(Kind::Draw, 0, 0.4f, [](float t, V3* p) { p[0].x += 0.4f * t; }).done);           // the weapon drawn away from him
    {   // each ring can be seen and reached: apart from each other, and the picture long enough to be drawn (0.25 m)
        CHECK(Len(Sub(Ring(Kind::Twist, 0, 0), Ring(Kind::Twist, 0, 1))) > 2.0f * kZoneM && Len(Sub(Ring(Kind::Draw, 0, 0), Ring(Kind::Draw, 0, 1))) > 2.0f * kZoneM);
        CHECK(Len(Sub(Ring(Kind::Twist, 0, 0), End(Kind::Twist, 0, 0))) > 0.25f && Len(Sub(Ring(Kind::Draw, 1, 1), End(Kind::Draw, 1, 1))) > 0.25f);
    }
    {   // MZ1 / MZ2: it eases in, holds on, lets go, and never reaches for a hand that is far, a fist, or a distance that is no number
        const auto run = [](Magnet& m, float d, bool want) { for (int i = 0; i < 30; ++i) { m.Update(0.011, d, want); } return m.w; };
        Magnet m;
        CHECK(m.Update(0.011, 0.10f, true) < 0.2f && !m.locked);
        CHECK(run(m, 0.28f, true) == 1.0f && m.locked);                 // as far as the grips of test 30 came from
        CHECK(run(m, kMagOutM - 0.01f, true) == 1.0f && m.locked);
        CHECK(m.Update(0.011, kMagOutM + 0.01f, true) > 0.8f && !m.locked);
        CHECK(run(m, kMagOutM + 0.01f, true) == 0.0f);
        float was = 2.0f;
        for (float k : { 0.0f, 0.3f, 0.6f, 0.9f, 1.1f }) { Magnet q; const float w = run(q, kMagFullM + k * (kMagInM - kMagFullM), true); CHECK(w < was); was = w; }
        CHECK(was == 0.0f);
        Magnet f, nan;
        CHECK(run(f, 0.05f, false) == 0.0f && run(nan, NAN, true) == 0.0f && !nan.locked);
        CHECK(FarSize(1.0f) == FarSize(5.0f) && FarSize(kFarStunM) > 0.8f && FarSize(kFarStunM) < 1.0f);
    }
    std::printf("signkill_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

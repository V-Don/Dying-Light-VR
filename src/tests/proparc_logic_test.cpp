// proparc_logic_test.cpp - C: the throwing arc of a held prop and its small pull toward an enemy.
#include "../ovr2xr/proparc_logic.h"
#include "../ovr2xr/propcatalog_logic.h"
#include <cstdio>
#include <initializer_list>

using namespace proparc;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    CHECK(Ready(1.75f, 1.70f, false) && Ready(1.66f, 1.70f, false) && !Ready(1.60f, 1.70f, false) && Ready(1.50f, 1.70f, true) && !Ready(1.40f, 1.70f, true));
    // the heavier the prop, the smaller the arc
    float was = 99.0f;
    for (float kg : { 1.0f, 6.0f, 12.0f, 25.0f, 60.0f }) { const float s = Speed(propcat::ThrowSpeedCap(kg, false)); CHECK(s <= was && s >= kLeastMps && s <= kPlainMps); was = s; }
    CHECK(Speed(propcat::ThrowSpeedCap(1.0f, false)) > 2.0f * Speed(propcat::ThrowSpeedCap(25.0f, false)));
    // the time to a height below: a 12 m drop
    float t = 0.0f;
    CHECK(TimeAt(12.0f, 0.0f, 0.0f, &t) && std::fabs(t - 1.564f) < 0.01f && std::fabs(At({ 0, 12, 0 }, {}, t).y) < 0.01f);
    CHECK(!TimeAt(0.0f, 1.0f, 5.0f, &t));
    {   // let fall from four storeys, a zombie 0.9 m off the plumb line: it comes down on it. The fall is not changed
        const Enemy e[2] = { { { 0.9f, 0, 0 }, {} }, { { -1.1f, 0, 0 }, {} } };
        const Pull p = Magnet({ 0, 13, 0 }, {}, e, 2);
        CHECK(p.i == 0 && p.v.y == 0.0f && std::fabs(At({ 0, 13, 0 }, p.v, p.timeS).x - 0.9f) < 0.01f && std::fabs(At({ 0, 13, 0 }, p.v, p.timeS).y - kChestM) < 0.01f);
    }
    {   // only slightly: 1.5 m off is a miss, and so is one close by that would need a hard turn
        const Enemy far1[1] = { { { 1.5f, 0, 0 }, {} } };
        CHECK(Magnet({ 0, 13, 0 }, {}, far1, 1).i == -1);
        const Enemy near1[1] = { { { 1.0f, 0, 0 }, {} } };
        CHECK(Magnet({ 0, 1.6f, 0 }, {}, near1, 1).i == -1);
    }
    {   // a walking one is led; one above the throw's highest point is nobody
        const Enemy e[1] = { { { 0.0f, 0, 5.0f }, { 0, 0, 0.5f } } };
        const Pull p = Magnet({ 0, 10, 0 }, { 0, 0, 4.0f }, e, 1);
        CHECK(p.i == 0 && std::fabs(At({ 0, 10, 0 }, p.v, p.timeS).z - (5.0f + 0.5f * p.timeS)) < 0.01f);
        const Enemy up[1] = { { { 0, 20, 0 }, {} } };
        CHECK(Magnet({ 0, 10, 0 }, {}, up, 1).i == -1 && Magnet({ 0, 10, 0 }, {}, nullptr, 0).i == -1);
    }
    {   // TH1: one rule a throw. From 4 m/s the weapons' aim, arc shown or not; slower the pull, only when it was held ready; off = nothing
        for (const bool ready : { false, true }) {
            CHECK(RuleOf(true, 4.0f, ready) == Rule::Aim && RuleOf(true, 12.0f, ready) == Rule::Aim);
            CHECK(RuleOf(true, 3.99f, ready) == (ready ? Rule::Pull : Rule::None));
            CHECK(RuleOf(false, 3.0f, ready) == Rule::None && RuleOf(false, 12.0f, ready) == Rule::None && RuleOf(true, NAN, ready) == Rule::None);
        }
        CHECK(throwaim::kMinMps == 4.0f);
        // the picture's rule for what one hand holds: light = the aim, a concrete block = the pull
        CHECK(RuleOf(true, Speed(propcat::ThrowSpeedCap(3.0f, false)), true) == Rule::Aim && RuleOf(true, Speed(propcat::ThrowSpeedCap(16.0f, false)), true) == Rule::Pull);
    }
    {   // a prop and a weapon thrown the same way go the same way, as fast as before; the pull changes the speed by 2 m/s at most
        const throwaim::Target t[2] = { { { 0.7f, 1.3f, 8.0f }, { 0.5f, 0, 0 } }, { { -3.0f, 1.3f, 8.0f }, {} } };
        const int of[2] = { 0, 1 };
        for (const float mps : { 4.0f, 7.0f, 10.0f, 16.0f }) {
            const V3 from{ 0, 1.8f, 0 }, v{ 0.0f, 0.25f * mps, 0.968f * mps };
            int hidden = 0;
            const throwaim::Aim weapon = throwaim::Help(from, v, t, 2), prop = throwaim::HelpSeen(from, v, t, of, 2, [](int) { return true; }, &hidden);
            CHECK(weapon.i == prop.i && weapon.v.x == prop.v.x && weapon.v.y == prop.v.y && weapon.v.z == prop.v.z && std::fabs(Len(prop.v) - Len(v)) < 0.01f);
        }
        for (float x = -1.2f; x < 1.25f; x += 0.1f) {
            const Enemy e[1] = { { { x, 0, 2.0f }, {} } };
            const Pull p = Magnet({ 0, 9, 0 }, { 0, 0, 1.5f }, e, 1);
            CHECK(Len(Sub(p.v, { 0, 0, 1.5f })) <= kMagnetMps + 0.001f && p.v.y == 0.0f);
        }
    }
    {   // AR1: seen from right behind the throw, a step to either side changes the bow by almost nothing, and it never has to jump to the other side
        float last = SeenBow(1.2f, 9.0f, -0.10f) * -1.0f;
        for (float up = -0.10f; up <= 0.1001f; up += 0.01f) {
            const float s = SeenBow(1.2f, 9.0f, up) * (up < 0.0f ? -1.0f : 1.0f);
            CHECK(std::fabs(s - last) < 0.002f);
            last = s;
        }
        CHECK(SeenBow(1.2f, 9.0f, 0.0f) == 0.0f && SeenBow(1.0f, 10.0f, 1.0f) > 0.099f && SeenBow(9.0f, 3.0f, -1.0f) == kMostBow);
        CHECK(SeenBow(NAN, 3.0f, 1.0f) == 0.0f && SeenBow(1.0f, 0.0f, 1.0f) == 0.0f && std::fabs(BowM(1.0f) - 1.226f) < 0.01f);
    }
    {   // AR1: two enemies trading places at every look: the arc stays; one that stands 150 ms gets it
        int a = 0, b = 0;
        Steady s;
        CHECK(s.Take(&a, 1000));
        for (unsigned long long t = 1050; t < 1950; t += 50) { const bool odd = (t / 50) % 2 != 0; CHECK(s.Take(odd ? &b : &a, t) == !odd && s.who == &a); }
        CHECK(!s.Take(&b, 2000) && !s.Take(&b, 2100) && s.Take(&b, 2150) && s.who == &b);
        CHECK(!s.Take(nullptr, 2200) && s.Take(nullptr, 2350) && s.who == nullptr);
    }
    {   // AR1: the landing place jumps 10 m (an edge): the arc glides there, most of it in a quarter of a second, and never past it
        Glide g;
        CHECK(g.To({ 0, 0, 4 }, {}, 0.0f).z == 4.0f);
        float z = 4.0f;
        for (int i = 0; i < 18; ++i) { const float n = g.To({ 0, 0, 14 }, {}, 0.0139f).z; CHECK(n > z && n <= 14.0f && n - z < 1.5f); z = n; }
        CHECK(z > 12.5f);
        Glide w;   // walking: the place goes along without falling behind
        w.To({ 0, 0, 4 }, {}, 0.0f);
        for (int i = 1; i <= 50; ++i) { CHECK(std::fabs(w.To({ 0, 0, 4 + 0.07f * i }, { 0, 0, 0.07f }, 0.0139f).z - (4 + 0.07f * i)) < 0.001f); }
    }
    {   // AT1: it comes down where it was aimed, by either way, from a roof and on level ground, or says that it cannot
        for (const Way w : { Way::Throw, Way::Under }) {
            for (const float kg : { 1.2f, 6.0f, 16.0f, 40.0f }) {
                for (const float h : { 0.0f, 4.0f, 10.0f, 16.0f }) {
                    float far1 = 0.0f;
                    for (float x = 0.3f; x < 25.0f; x += 0.7f) {
                        const V3 from{ 0, h + 1.5f, 0 }, to{ 0, 0.0f, x };
                        const Path p = Fly(w, from, to, { 0, 0, 1 }, kg, true, false);
                        const V3 at = At(from, p.v, p.timeS);
                        CHECK(Len(Sub(at, p.land)) < 0.02f && std::fabs(p.v.x) < 1e-3f);
                        if (p.reach) { CHECK(Len(Sub(at, to)) < 0.02f); }
                        CHECK(p.land.z >= far1 - 0.02f);      // further away never lands nearer
                        CHECK(w == Way::Throw || p.v.y >= 0.0f);
                        far1 = p.land.z;
                        CHECK(Len(p.v) < 10.0f);
                    }
                    if (kg == 40.0f && h == 10.0f) { CHECK(far1 > (w == Way::Throw ? 8.0f : 5.5f)); }   // "the large potted plants a medium distance"; test 22: 1.6 m
                }
            }
        }
        CHECK(ThrowMps(40.0f, true) < ThrowMps(16.0f, true) && ThrowMps(16.0f, true) < ThrowMps(1.0f, true) && ThrowMps(16.0f, false) < ThrowMps(16.0f, true));
        const Path down = Fly(Way::Under, { 0, 12, 0 }, { 0, 0, 0.01f }, { 0, -1, 0 }, 2.0f, false, false);
        CHECK(down.reach && std::fabs(down.v.y) < 0.05f && std::fabs(down.v.z) < 0.05f);      // looking straight down: let fall
    }
    {   // HI1: wherever he looks (the sky, a wall, a roof), whatever way is tried: never higher than its weight allows, never faster than it is thrown
        CHECK(RiseM(1.0f, false) > 2.0f && RiseM(13.0f, true) < 1.3f && RiseM(18.0f, true) < 1.1f && RiseM(18.0f, false) <= RiseM(18.0f, true));
        for (const Way w : { Way::Throw, Way::Under }) for (const float kg : { 1.0f, 5.0f, 13.0f, 18.0f, 40.0f }) for (const bool both : { false, true }) for (const bool enemy : { false, true })
            for (const float up : { 0.0f, 1.5f, 3.0f }) for (const float y : { -8.0f, 0.0f, 3.0f, 12.0f, 28.0f }) for (float x = 0.0f; x < 30.0f; x += 1.7f) {
                const V3 from{ 0, 1.5f, 0 };
                const Path p = Fly(w, from, { 0, 1.5f + y, x }, heavy::Norm({ 0, y, x + 0.1f }), kg, both, enemy, up);
                CHECK(p.v.y <= std::sqrt(2.0f * kG * RiseM(kg, both)) + 0.001f && std::sqrt(p.v.x * p.v.x + p.v.z * p.v.z) <= ThrowMps(kg, both) * kAtEnemy + 0.01f);
                CHECK(p.timeS > 0.0f && std::isfinite(Len(p.land)) && (!p.reach || Len(Sub(p.land, { 0, 1.5f + y, x })) < 0.05f));
            }
    }
    {   // underhand: forward and a little up first
        const Path p = Fly(Way::Under, { 0, 11, 0 }, { 0, 0, 5 }, { 0, 0, 1 }, 40.0f, true, false);
        CHECK(p.reach && p.v.y > 1.2f && At({ 0, 11, 0 }, p.v, 0.2f).y > 11.0f);
    }
    {   // a bucket onto a head in a fight: over it, and down onto it
        const V3 from{ 0, 1.2f, 0 }, head{ 0, 1.8f, 1.6f };
        const Path p = Fly(Way::Under, from, head, { 0, 0, 1 }, 1.2f, false, true, 0.0f, 0.35f);
        CHECK(p.reach && p.v.y - kG * p.timeS < -2.0f && Len(Sub(At(from, p.v, p.timeS), head)) < 0.02f);
    }
    {   // an enemy close by on the same floor is reached by the toss too
        const Path p = Fly(Way::Under, { 0, 1.2f, 0 }, { 0, 1.2f, 2.5f }, { 0, 0, 1 }, 40.0f, true, true);
        CHECK(p.reach && Len(Sub(At({ 0, 1.2f, 0 }, p.v, p.timeS), { 0, 1.2f, 2.5f })) < 0.02f);
    }
    {   // whom it is drawn to
        const V3 eye{ 0, 11.7f, 0 }, look = heavy::Norm({ 0, -10.0f, 6.0f }), land{ 0, 0, 7.0f };
        CHECK(Off(eye, look, land, { 2.0f, 1.2f, 7.0f }) < 1.0f && Off(eye, look, land, { 6.5f, 1.2f, 7.0f }) > 1.0f);
        CHECK(Off(eye, look, land, { 0.5f, 1.2f, 7.0f }) < Off(eye, look, land, { 2.0f, 1.2f, 7.0f }));
    }
    {   // arm's length: harm, never the end, however often; from a roof it is no arm's length
        CHECK(Close({ 0, 1.8f, 0 }, { 0, 1.5f, 1.5f }) && !Close({ 0, 1.8f, 0 }, { 0, 1.5f, 4.0f }) && !Close({ 0, 6.0f, 0 }, { 0, 1.5f, 1.0f }));
        float health = 250.0f;
        for (int i = 0; i < 40; ++i) { health -= CloseDamage(9000.0f, health); CHECK(health > 0.0f); }
        CHECK(CloseDamage(12.0f, 250.0f) == 12.0f && CloseDamage(9000.0f, -1.0f) == 30.0f);
    }
    {   // DR1: a still hand drops, a moving one throws; over an enemy below it the arc stays
        CHECK(LetsGo(0.4f, false, false, 0.5f, 8.0f) == Lets::Fall && LetsGo(0.4f, true, false, 8.0f, 8.0f) == Lets::Fall);
        CHECK(LetsGo(0.4f, true, true, 0.7f, 9.0f) == Lets::Arc && LetsGo(0.4f, true, true, 0.3f, 0.2f) == Lets::Arc);
        CHECK(LetsGo(0.4f, true, false, 1.5f, 0.1f) == Lets::Fall);                                   // he stands in front, on the same floor
        CHECK(LetsGo(2.5f, false, false, 8.0f, 1.0f) == Lets::Arc && LetsGo(-1.0f, false, false, 8.0f, 1.0f) == Lets::Arc);
        HandPace still, toss, none;
        for (int i = 0; i <= 40; ++i) {
            const float t = i * 0.0139f;
            still.Add(i * 13.9, { 0.004f * std::sin(20.0f * t), 1.2f, 0.0f });
            toss.Add(i * 13.9, { 0.0f, 1.2f, i < 34 ? 0.0f : i < 38 ? 0.04f * (i - 33) : 0.16f });   // fast, then stopped before the fingers open
        }
        CHECK(still.Mps(556.0) >= 0.0f && still.Mps(556.0) < 0.3f && toss.Mps(556.0) > 2.0f && none.Mps(0.0) < 0.0f && still.Mps(2000.0) < 0.0f);
    }
    CHECK(Pieces(0.5f) == 1 && Pieces(2.9f) == 1 && Pieces(3.0f) == 2 && Pieces(9.0f) == 4);
    std::printf("proparc_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

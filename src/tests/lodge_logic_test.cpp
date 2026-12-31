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
    // X1a: a tip row under the skin (or in the hitbox's 2 cm) sticks; one 3 cm off does not
    CHECK(RowIn(-0.05f) && RowIn(0.02f) && !RowIn(0.03f));
    // a CAME ALONG lodge stays in only with tip rows, in a body (not a prop, not a grab on the stuck), still in
    CHECK(StaysIn(true, true, false, false, 0.05f) && !StaysIn(false, true, false, false, 0.05f) && !StaysIn(true, false, false, false, 0.05f));
    CHECK(!StaysIn(true, true, true, false, 0.05f) && !StaysIn(true, true, false, true, 0.05f) && !StaysIn(true, true, false, false, 0.004f));
    {   // X1b: one hand torn off when the BODY pulls away hard enough for 60 ms; never two hands, never the player's own yank
        Recoil r;
        CHECK(BodyPullN(0.346f, true) <= 130.0f && BodyPullN(0.05f, true) > BodyPullN(0.05f, false) && BodyPullN(0.1f, false) == PullN(0.1f, false));
        CHECK(HeadMore(0.061f, 0.202f, true) < 0.08f && HeadMore(0.283f, 0.153f, true) == 0.0f && HeadMore(0.061f, 0.202f, false) == 0.202f);
        {   // test 10's second chop (26 cm deep, 317 N): the same hand, 0.17 m out, now has it moving
            const SlideIn was{ 0.17f, 0.263f, PullN(0.202f, true), false }, is{ 0.17f, 0.14f, BodyPullN(0.202f, true), false };
            CHECK(SlideStep(0.0f, was).slide == 0.0f && SlideStep(0.0f, is).slide > 0.0f);
        }
        CHECK(!TornOff(r, 1000, false, 0.45f, 1.2f) && !TornOff(r, 1110, false, 0.45f, 1.2f) && TornOff(r, 1120, false, 0.45f, 1.2f));
        r = Recoil{};
        CHECK(!TornOff(r, 1000, true, 0.45f, 1.2f) && !TornOff(r, 1200, true, 0.45f, 1.2f));      // two hands: dragged instead
        r = Recoil{};
        CHECK(!TornOff(r, 1000, false, 0.45f, 0.1f) && !TornOff(r, 1200, false, 0.45f, 0.1f));    // the bone still: the player's yank
        r = Recoil{};
        CHECK(!TornOff(r, 1000, false, 0.35f, 1.2f) && !TornOff(r, 1200, false, 0.35f, 1.2f));    // 420 N: the grip holds
        CHECK(!TornOff(r, 1300, false, 0.45f, 1.2f) && !TornOff(r, 1330, false, 0.10f, 1.2f) && !TornOff(r, 1430, false, 0.45f, 1.2f));   // the clock restarts
    }
    {   // X1b: the drag - both hands, alive, the body pulling away; capped 1.5 m/s, flat, eased over 0.2 s
        CHECK(DragWanted(true, true, 0.5f) && !DragWanted(false, true, 0.5f) && !DragWanted(true, false, 0.5f) && !DragWanted(true, true, 0.1f));
        CHECK(std::fabs(DragSpeed(0.5f, 0.10f) - 0.5f) < 1e-4f && std::fabs(DragSpeed(0.5f, 0.25f) - 1.1f) < 1e-4f && DragSpeed(4.0f, 1.0f) == kDragMaxMps);
        float v[2];
        const float up[3] = { 0.0f, 3.0f, 0.0f }, side[3] = { 3.0f, 2.0f, 4.0f };
        CHECK(!DragWay(up, 1.0f, v) && v[0] == 0.0f && v[1] == 0.0f);   // straight up: no drag
        CHECK(DragWay(side, 1.5f, v) && std::fabs(v[0] - 0.9f) < 1e-4f && std::fabs(v[1] - 1.2f) < 1e-4f);
        float k = 0.0f;
        k = DragEase(k, true, 0.1f); CHECK(std::fabs(k - 0.5f) < 1e-4f);
        k = DragEase(k, true, 0.2f); CHECK(k == 1.0f);
        k = DragEase(k, false, 0.1f); CHECK(std::fabs(k - 0.5f) < 1e-4f);
        k = DragEase(k, false, 0.5f); CHECK(k == 0.0f);
    }
    {   // SK1: test 22, 22:43:22, the axe in the goon: ms, the hand's gap out along the line and as a whole, its speed (-1 = no time between two reads)
        struct Row { unsigned ms; float along, gap, mps; };
        const Row path[] = { { 15, -0.003f, 0.154f, -1.0f }, { 31, -0.143f, 0.210f, 9.51f }, { 47, 0.013f, 0.398f, 18.88f }, { 62, 0.019f, 0.486f, 5.84f }, { 93, -0.039f, 0.552f, 2.80f },
                             { 93, 0.058f, 0.645f, -1.0f }, { 109, 0.042f, 0.718f, 4.67f }, { 125, 0.077f, 0.747f, 2.90f }, { 140, 0.078f, 0.782f, 2.27f }, { 172, 0.114f, 0.782f, 1.42f },
                             { 250, 0.251f, 0.820f, 1.29f } };
        const float d = 0.14f;
        for (const bool heavy : { false, true }) {
            Follow f{ true, true, 0.0f, 0.0f };
            Recoil r;
            Lost l;
            const float hold = HoldN(130.0f, true) * (heavy ? kHeavyMul : 1.0f);
            float s = 0.0f;
            int ends = 0;
            const auto step = [&](unsigned ms, float along, float gap, float mps) {
                const bool end = FollowStep(f, ms, mps, along, gap);
                ends += end;
                const Slide o = SlideStep(s, SlideIn{ PullAlong(f, along, gap), d, hold, f.on || ms < kGraceMs });
                s = o.slide;
                return o.out || TornOff(r, 1000 + ms, false, TearGap(f, gap), 0.9f) || HandLost(l, 1000 + ms, ms, LoseGap(f, gap));
            };
            for (const Row& p : path) { CHECK(!step(p.ms, p.along, p.gap, p.mps) && s == 0.0f); CHECK(f.on == (p.ms < 172)); }
            CHECK(ends == 1 && f.restAlong > 0.11f && f.restAlong < 0.12f);
            for (unsigned ms = 270; ms < 2000; ms += 16) { CHECK(!step(ms, 0.25f, 0.82f, 0.1f) && s == 0.0f); }   // it stays there: so does the axe
            for (unsigned ms = 2000; ms < 2300; ms += 16) { CHECK(!step(ms, 0.02f, 0.05f, 1.0f)); }                // the hand comes back to it ...
            CHECK(f.restAlong < 0.03f && f.restGap < 0.06f);
            float at = 0.02f;                                                                                       // ... and pulls it out the way it went in
            unsigned ms = 2300;
            while (at < 0.6f && !step(ms, at, at + 0.02f, 1.0f)) { at += 0.01f; ms += 11; }
            CHECK(heavy ? at > 0.17f && at < 0.26f : at > 0.12f && at < 0.22f);
        }
        // the old rule on the same path: out at the end of the grace
        CHECK(SlideStep(0.0f, SlideIn{ 0.251f, d, 130.0f, false }).out);
        // a swing that never slows: over at 0.35 s
        Follow f{ true, true, 0.0f, 0.0f };
        CHECK(!FollowStep(f, 349, 9.0f, 0.3f, 0.5f) && f.on && FollowStep(f, 350, 9.0f, 0.3f, 0.5f) && !f.on);
        // carried off for good: the hand still loses it
        Lost l;
        CHECK(!HandLost(l, 2000, 1000, LoseGap(f, 1.25f)) && HandLost(l, 2250, 1250, LoseGap(f, 1.25f)));
        // a thrust: nothing of this
        Follow t;
        CHECK(!FollowStep(t, 100, 0.0f, 0.3f, 0.5f) && PullAlong(t, 0.3f, 0.9f) == 0.3f && LoseGap(t, 0.9f) == 0.9f && TearGap(t, 0.9f) == 0.9f);
    }
    std::printf("lodge_logic_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

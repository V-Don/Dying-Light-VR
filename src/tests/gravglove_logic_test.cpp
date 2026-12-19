// gravglove_logic_test.cpp - gravglove_logic.h
#include "../ovr2xr/gravglove_logic.h"
#include <cstdio>
#include <initializer_list>
using namespace glove;
static int g_n = 0, g_fail = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main()
{
    // the palm: identity pose = controller pointing to -Z. The left palm faces +X (to the right), the right palm -X
    const float I[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    CHECK(PalmWay(I, true).x > 0.99f && PalmWay(I, false).x < -0.99f);
    const float R[9] = { 0, 0, 1, 1, 0, 0, 0, 1, 0 };   // X axis = world up (the first column)
    CHECK(PalmWay(R, true).y > 0.99f && PalmWay(R, false).y < -0.99f);

    // the cone: a weapon at the feet a metre ahead, from a hand at 1 m, palm half down
    const V3 hand = { 0, 1.0f, 0 }, down = Norm({ 0, -1, -1 });
    CHECK(Score(hand, down, { 0, 0, -1 }, false) >= 0.0f && Score(hand, down, { 0.5f, 0, -1.2f }, false) >= 0.0f);
    CHECK(Score(hand, { 0, 0, 1 }, { 0, 0, -1 }, false) < 0.0f);            // the palm away from it
    CHECK(Score(hand, down, { 0, 0.8f, -0.2f }, false) < 0.0f);             // in reach: the hand takes it itself
    CHECK(Score(hand, { 0, 0, -1 }, { 0, 1, -8 }, false) < 0.0f && Score(hand, { 0, 0, -1 }, { 0, 1, -6 }, false) >= 0.0f);
    const V3 edge = { std::tan(28.0f / 57.29578f) * 5.0f, 1.0f, -5.0f };    // 28 degrees out at 5 m (the cone is 16 there): only while it glows
    CHECK(Score(hand, { 0, 0, -1 }, edge, false) < 0.0f && Score(hand, { 0, 0, -1 }, edge, true) >= 0.0f);
    CHECK(Score(hand, { 0, 0, -1 }, { 0.2f, 1, -3 }, false) < Score(hand, { 0, 0, -1 }, { 0.8f, 1, -3 }, false));
    // the aim: a palm facing straight down, the hand reaching forward and down from the eyes - the aim leans forward of the feet
    {
        const V3 a = AimWay({ 0, -1, 0 }, { 0, 1.7f, 0 }, { 0, 1.1f, -0.5f });
        CHECK(a.z < -0.25f && a.y < -0.7f && Len(a) > 0.99f && Len(a) < 1.01f);
    }
    // the arm hangs: 0.7 m below the eyes, 0.2 m out - rests; reaching out and down at the floor (0.5 m out) - works
    CHECK(ArmDown({ 0, 1.7f, 0 }, { 0.2f, 0.9f, 0 }) && !ArmDown({ 0, 1.7f, 0 }, { 0.1f, 1.0f, -0.5f }) && !ArmDown({ 0, 1.7f, 0 }, { 0.2f, 1.12f, 0 }));
    // held from afar: reaching on toward the thing at 1.4 m/s while the hand closes is no blow; a real straight at 2.5 m/s is
    CHECK(Judge({ 0, 0, -1.4f }, { 0, 0, -1.4f }, { 0, 0, 1 }, kHeldPunchMps, kHeldSwingMps) != Move::Punch &&
          Judge({ 0, 0, -2.5f }, { 0, 0, -2.5f }, { 0, 0, 1 }, kHeldPunchMps, kHeldSwingMps) == Move::Punch);
    // the magnet and the pile: a far thing never takes over; one in the pile does when it scores 3 better
    {
        const V3 pp[3] = { { 0, 0, -3 }, { 0.3f, 0, -3 }, { 3, 0, -3 } };
        const float s1[2] = { 5.0f, 9.0f }, s2[2] = { 5.0f, 7.0f }, s3[2] = { 5.0f, 1005.0f };
        CHECK(PileChoice(pp, s1, 2, 1) == 0 && PileChoice(pp, s2, 2, 1) == 1 && PileChoice(pp, s3, 2, 1) == 0 && PileChoice(pp, s1, 2, -1) == 0);
        const V3 pf[2] = { { 3, 0, -3 }, { 0, 0, -3 } };
        CHECK(PileChoice(pf, s3, 2, 1) == 1);   // the far thing scores better, what glows is held by the magnet only: it stays
    }
    CHECK(FoeFirst(hand, { 0, 0, -1 }, { 0, 1, -2 }, 4.0f) && !FoeFirst(hand, { 0, 0, -1 }, { 0, 1, -5 }, 4.0f) && !FoeFirst(hand, { 0, 0, -1 }, { 2, 1, -1 }, 4.0f));

    // yank or punch. The thing lies ahead (-Z), the player is at +Z from it
    const V3 back = { 0, 0, 1 };
    CHECK(Judge({ 0, 0, 1.5f }, { 0, 0, 1.2f }, back) == Move::Yank);        // the arm pulls
    CHECK(Judge({ 0, 1.2f, 0.6f }, { 0, 0.2f, 0.1f }, back) == Move::Yank);  // the wrist flicks up and back
    CHECK(Judge({ 0, 1.8f, 0.0f }, { 0, 1.5f, 0.0f }, back) == Move::Yank);  // straight up, from the floor
    CHECK(Judge({ 0, 0, -3 }, { 0, 0, -3 }, back) == Move::Punch);           // a straight
    CHECK(Judge({ 0, 3, -2 }, { 0, 3, -2 }, back) == Move::Punch);           // an uppercut
    CHECK(Judge({ 3, 0, 0.2f }, { 3, 0, 0.2f }, back) == Move::Punch);       // a hook
    CHECK(Judge({ 0.4f, 0.3f, 0.2f }, { 0.3f, 0.3f, 0.1f }, back) == Move::Still);

    // the flight reaches a hand that stands still, one that walks away and one that rises; asked 66 times a second
    for (float d : { 0.9f, 2.0f, 4.0f, 7.0f }) {
        for (V3 hv : { V3{}, V3{ 0, 0, 2.0f }, V3{ 1.0f, 0.8f, 0 } }) {
            V3 p = { 0, 0.05f, -d }, v, to = { 0, 1.1f, 0 };
            const float T = FlightS(Len(Sub(to, p))), dt = 1.0f / 66.0f;
            float t = 0.0f, near_ = 9.0f, fast = 0.0f, top = 0.0f;
            for (; LegAt(t, T) != Leg::Over; t += dt) {
                v = LegAt(t, T) == Leg::Arc ? ArcVel(p, to, T - t) : HangVel(p, to, hv);
                if (LegAt(t, T) == Leg::Arc) { fast = std::fmax(fast, Len(v)); v.y -= kG * dt; }
                p = Add(p, Mul(v, dt));
                to = Add(to, Mul(hv, dt));
                top = std::fmax(top, p.y);
                if (t > T) { near_ = std::fmin(near_, Len(Sub(p, to))); }
            }
            CHECK(near_ < 0.12f && Len(Sub(p, to)) < 0.12f && fast <= kTopMps + 0.01f && T <= 0.80f && top < 2.4f);
        }
    }

    // the catch (test 7): closed all the time = only right at the palm; opened and closed = within kCatchM, however early; far off = no
    Catch c;
    CHECK(!CatchStep(c, true, 0.3f, 1000) && CatchStep(c, true, 0.2f, 1015));
    c = Catch{};
    CHECK(!CatchStep(c, false, 2.0f, 1000) && !CatchStep(c, true, 0.6f, 1100) && CatchStep(c, true, 0.3f, 1300));
    c = Catch{};
    CHECK(!CatchStep(c, false, 2.0f, 1000) && !CatchStep(c, true, 2.0f, 1100) && CatchStep(c, true, 0.3f, 1600));   // closed early: still caught
    CHECK(!CatchStep(c, false, 0.2f, 1700) && CatchStep(c, true, 0.2f, 1750));   // tried again

    // the speed of the hand; a step turn is no yank
    Track k;
    for (int i = 0; i < 12; ++i) { k.Add_({ 0, 0, 1.5f * i * 0.015f }, i * 0.015); }
    CHECK(std::fabs(k.Vel().z - 1.5f) < 0.05f);
    k.Add_({ 1, 0, 0 }, 12 * 0.015);
    CHECK(Len(k.Vel()) < 0.01f);

    CHECK(Wanted(12, "wn_axe_a.msh") && Wanted(18, "wn_pistol_a.msh") && Wanted(25, "wn_grenade_c.msh") && !Wanted(40, "medkit.msh") && !Wanted(5, "wn_ammo_box.msh"));
    std::printf("gravglove_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

// headhold_logic_test.cpp - EX1: which head an open hand takes, which twist breaks a neck and which moves do not.
#include "../ovr2xr/headhold_logic.h"
#include <cstdio>
#include <initializer_list>
using namespace headhold;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

struct Move { float arcDeg = 0, wristDeg = 0, awayM = 0, s = 0.3f, arm = 1.5f, radius = 0.15f; double hold = 1.0; };
// holds still, then makes the move at 60 poses a second; the largest twist seen
static float Run(const Move& m)
{
    Twist t;
    t.Start(0.0);
    const float c[3] = { 10, 2, -5 };
    float most = 0;
    for (int i = 0; i < 180; ++i) {
        const double now = i / 60.0;
        const float k = now < m.hold ? 0.0f : now > m.hold + m.s ? 1.0f : static_cast<float>((now - m.hold) / m.s);
        const float a = k * m.arcDeg / 57.29578f, w = 0.5f * k * m.wristDeg / 57.29578f, r = m.radius + k * m.awayM;
        const float tip[3] = { c[0] + r * std::sin(a), c[1], c[2] + r * std::cos(a) }, q[4] = { 0, std::sin(w), 0, std::cos(w) };
        t.Feed(now, tip, c, q, k > 0 && k < 1 ? m.arm : 0.0f);
        const float d = t.Deg(now);
        if (std::fabs(d) > std::fabs(most)) { most = d; }
    }
    return most;
}

// KN2: test 25's two pulls down were neck snaps. A pull down, also toward the player, is none; a turn round the head is no pull down
static void a_pull_down_is_no_twist()
{
    CHECK(headhold::GoesDown(0.0f, -0.06f, 0.0f) && headhold::GoesDown(0.08f, -0.06f, 0.0f) && headhold::GoesDown(0.05f, -0.2f, 0.1f));
    CHECK(!headhold::GoesDown(0.12f, -0.05f, 0.05f) && !headhold::GoesDown(0.0f, -0.03f, 0.0f) && !headhold::GoesDown(0.0f, 0.2f, 0.0f));
    headhold::Twist w;
    w.Start(0.0);
    const float c[3] = { 0.0f, 1.6f, 0.0f }, q[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    double t = 0.0;
    float worst = 0.0f;
    for (int i = 0; i < 90; ++i, t += 1.0 / 90.0) {   // held 0.6 s, then down 0.3 m in 0.3 s while the fingertip slides 80 degrees round the head
        const float k = i < 54 ? 0.0f : (i - 54) / 27.0f, u = k > 1.0f ? 1.0f : k, a = 1.4f * u;
        const float tip[3] = { 0.12f * std::cos(a), 1.6f - 0.3f * u, 0.12f * std::sin(a) };
        const float px = tip[0] - 0.12f, py = tip[1] - 1.6f, pz = tip[2];
        if (headhold::GoesDown(px, py, pz)) { w.Start(t); } else { w.Feed(t, tip, c, q, 1.2f); }
        const float d = std::fabs(w.Deg(t));
        if (d > worst) { worst = d; }
    }
    CHECK(worst < headhold::kOneDeg);
}

static float Side(float x, float z, float y, float s, float arm = 1.5f)   // held 0.6 s, then moved so far in s seconds
{
    headhold::Sweep w;
    w.Start(0.0);
    float worst = 0.0f;
    for (int i = 0; i < 180; ++i) {
        const float t = i / 90.0f, k = t < 0.6f ? 0.0f : std::fmin(1.0f, (t - 0.6f) / s);
        w.Feed(t, x * k, z * k, y * k, arm);
        const float d = w.Side(t);
        if (std::fabs(d) > std::fabs(worst)) { worst = d; }
    }
    return worst;
}
static void the_sideways_snap()
{
    using headhold::SideSnaps;
    CHECK(SideSnaps(Side(0.2f, 0, 0, 0.2f)) && Side(0.2f, 0, 0, 0.2f) > 0.0f && SideSnaps(Side(-0.2f, 0, 0, 0.2f)) && Side(-0.2f, 0, 0, 0.2f) < 0.0f);
    CHECK(SideSnaps(Side(0.2f, 0.12f, 0.05f, 0.25f)));                                // a little forward with it
    CHECK(!SideSnaps(Side(0.2f, 0, 0, 1.5f)) && !SideSnaps(Side(0.08f, 0, 0, 0.1f))); // slowly; hardly at all
    CHECK(!SideSnaps(Side(0.16f, 0.3f, 0, 0.2f)) && !SideSnaps(Side(0.16f, 0, -0.3f, 0.2f)));   // pulled in, pulled down
    CHECK(!SideSnaps(Side(0.4f, 0, 0, 0.2f, 0.2f)));                                  // the stick turned the player, not the arm
}

static void the_hands_on_the_head()
{
    const float c[3] = { 10.0f, 1.7f, -4.0f };
    for (const float yaw : { 0.0f, 1.0f, 2.5f, -2.0f }) {
        const float fx = std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
        for (const bool behind : { true, false }) {
            float P[2][3], S[2][3], D[2][9];
            for (int h = 0; h < 2; ++h) {
                headhold::Lay(h, behind, c, 0.11f, fx, fz, P[h], S[h], D[h]);
                const float* d = D[h];
                for (int a = 0; a < 3; ++a) { for (int b = 0; b < 3; ++b) { CHECK(std::fabs(d[a] * d[b] + d[3 + a] * d[3 + b] + d[6 + a] * d[6 + b] - (a == b ? 1.0f : 0.0f)) < 1e-4f); } }
                CHECK(d[0] * (d[4] * d[8] - d[5] * d[7]) - d[1] * (d[3] * d[8] - d[5] * d[6]) + d[2] * (d[3] * d[7] - d[4] * d[6]) > 0.99f);   // a hand, not its mirror
                const float out[3] = { P[h][0] - S[h][0], P[h][1] - S[h][1], P[h][2] - S[h][2] };
                CHECK(out[0] * d[2] + out[1] * d[5] + out[2] * d[8] > 0.0f);                 // the back of the hand is out, the palm on the skin
                CHECK(((S[h][0] - c[0]) * rx + (S[h][2] - c[2]) * rz) * (h == 0 ? 1.0f : -1.0f) > 0.04f);   // each on its own side
                const float w[3] = { P[h][0] - 0.1f * d[0], P[h][1] - 0.1f * d[3], P[h][2] - 0.1f * d[6] };
                CHECK((w[0] - P[h][0]) * fx + (w[2] - P[h][2]) * fz < 0.0f);                 // the wrist is on the player's side of the palm
            }
            if (behind) { CHECK(S[1][1] > S[0][1] + 0.03f && (S[1][0] - c[0]) * fx + (S[1][2] - c[2]) * fz < -0.05f); }   // left up on the back of the skull, right at the jaw
        }
    }
    float P[3] = { c[0] + 0.12f, c[1], c[2] }, D[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    const float pull[3] = { 0.0f, 0.0f, 0.02f }, far_[3] = { 0.0f, 0.0f, 3.0f }, bad[3] = { NAN, 0, 0 };
    const float a = headhold::Slide(pull, c, P);
    headhold::Spin(a, c, P, D);
    CHECK(P[2] > c[2] + 0.015f && std::fabs(std::hypot(P[0] - c[0], P[2] - c[2]) - 0.12f) < 1e-5f);   // it goes the way the hand goes, on the skull
    CHECK(std::fabs(headhold::Slide(far_, c, P)) <= headhold::kSlideRad && headhold::Slide(bad, c, P) == 0.0f && headhold::Slide(pull, c, c) == 0.0f);
}

int main()
{
    the_sideways_snap();
    the_hands_on_the_head();
    a_pull_down_is_no_twist();
    const float a[3] = { 0, 1.7f, 0 }, b[3] = { 0, 1.8f, 0 };
    float gap = 0, at[3];
    const float beside[3] = { 0.35f, 1.75f, 0 }, far_[3] = { 0.5f, 1.75f, 0 }, above[3] = { 0, 2.1f, 0 }, in[3] = { 0.05f, 1.75f, 0 }, axis[3] = { 0, 1.75f, 0 };
    CHECK(Spot(beside, a, b, 0.11f, &gap, at) && std::fabs(gap - 0.24f) < 1e-4f && std::fabs(at[0] - 0.11f) < 1e-4f && std::fabs(at[1] - 1.75f) < 1e-4f);
    CHECK(!Spot(far_, a, b, 0.11f, &gap, at) && Spot(above, a, b, 0.11f, &gap, at) && std::fabs(at[1] - 1.91f) < 1e-4f);
    CHECK(Spot(in, a, b, 0.11f, &gap, at) && gap < 0 && !Spot(axis, a, b, 0.11f, &gap, at));
    CHECK(Spot(beside, a, a, 0.11f, &gap, at));                                     // a sphere
    const float bad[3] = { NAN, 0, 0 };
    CHECK(!Spot(bad, a, b, 0.11f, &gap, at));

    for (float way : { 1.0f, -1.0f }) {
        CHECK(Snaps(Run({ 80 * way }), false, 0));                                  // the hand goes round the head
        CHECK(Snaps(Run({ 0, 80 * way }), false, 0));                               // the wrist turns it
        CHECK(Run({ 80 * way }) * way > 0 && Run({ 0, 80 * way }) * way > 0);       // both count the same way round
        CHECK(!Snaps(Run({ 30 * way }), false, 0) && !Snaps(Run({ 0, 30 * way }), false, 0));
        CHECK(!Snaps(Run({ 80 * way, 0, 0, 1.5f }), false, 0));                     // slowly
        CHECK(!Snaps(Run({ 80 * way, 0, 0, 0.3f, 0.1f }), false, 0));               // the stick turned the player, not the arm
    }
    CHECK(!Snaps(Run({ 0, 0, 0.4f }), false, 0));                                   // pulled straight away
    CHECK(!Snaps(Run({ 80, 0, 0, 0.1f, 1.5f, 0.15f, 0.0 }), false, 0));             // the hand still closing on it
    Move twice{ 0, 200 };                                                           // more than half a turn: no jump at the wrap
    CHECK(Run(twice) > 100);
    CHECK(Snaps(35, true, 35) && Snaps(-35, true, -30) && !Snaps(35, true, -35) && !Snaps(35, false, 35) && !Snaps(50, true, 12) && !Snaps(26, true, 26));
    CHECK(!Snaps(0, true, 0) && Snaps(56, true, -56));
    Twist none;
    CHECK(none.Deg(1.0) == 0.0f);
    std::printf("headhold_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

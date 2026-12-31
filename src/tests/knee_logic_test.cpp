// knee_logic_test.cpp - KN1: when a head is pulled down, when the knee is ready, and that the leg's bones end where they should.
#include "../ovr2xr/knee_logic.h"
#include <cstdio>
#include <initializer_list>
using namespace knee;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void Mul34(const float a[12], const float b[12], float o[12])
{
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 4; ++c) { o[4 * r + c] = a[4 * r] * b[c] + a[4 * r + 1] * b[4 + c] + a[4 * r + 2] * b[8 + c] + (c == 3 ? a[4 * r + 3] : 0.0f); }
    }
}
static void Make(const M3& r, V t, float o[12])
{
    for (int i = 0; i < 3; ++i) { for (int c = 0; c < 3; ++c) { o[4 * i + c] = r.m[3 * i + c]; } }
    o[3] = t.x; o[7] = t.y; o[11] = t.z;
}

int main()
{
    CHECK(Pulled({ 0.0f, -0.2f, 0.05f }));
    CHECK(!Pulled({ 0.0f, -0.1f, 0.0f }));
    CHECK(!Pulled({ 0.3f, -0.18f, 0.0f }));      // dragged to the side
    CHECK(!Pulled({ 0.0f, 0.4f, 0.0f }));

    const V hips = { 0.0f, 0.95f, 0.0f }, fwd = { 0, 0, -1 }, right = { 1, 0, 0 };
    CHECK(InReach(hips, { 0.0f, 1.0f, -0.5f }));
    CHECK(!InReach(hips, { 0.0f, 1.68f, -0.5f }));   // it stands
    CHECK(!InReach(hips, { 0.0f, 0.15f, -0.4f }));   // it lies: the game's own kick
    CHECK(!InReach(hips, { 0.0f, 1.0f, -1.3f }));
    CHECK(Leg(hips, { 0.0f, 1.0f, -0.5f }, right) == 0);
    CHECK(Leg(hips, { -0.2f, 1.0f, -0.5f }, right) == 1);

    CHECK(Weight(0.0) == 0.0f);
    CHECK(Weight(kRiseS) > 0.99f && Weight(kRiseS + 0.5 * kStayS) > 0.99f);
    CHECK(Weight(kRiseS + kStayS + kBackS + 0.01) < 0.0f);
    float was = -1.0f;
    for (double t = 0.0; t <= kRiseS; t += 0.01) { const float w = Weight(t); CHECK(w >= was); was = w; }

    // a leg that hangs, its bones turned anyhow, under a pelvis turned anyhow
    const M3 pr = Turn({ 0, 1, 0 }, Norm({ 0.3f, 0.8f, -0.2f }), 1.0f), tr = Turn({ 1, 0, 0 }, Norm({ 0.1f, -0.9f, 0.3f }), 1.0f), cr = Turn({ 0, 0, 1 }, Norm({ 0.4f, 0.2f, 0.7f }), 1.0f);
    float P[12], tl[12], cl[12], fl[12], tw[12], cw[12], fw[12];
    M3 pi, Ti, Ci;
    Make(pr, { 5.0f, 1.0f, -3.0f }, P);
    CHECK(Inv(pr, &pi));
    Make(tr, Mv(pi, { 0.1f, -0.05f, 0.0f }), tl);
    Mul34(P, tl, tw);
    const M3 T = Mm(pr, tr), C = Mm(T, cr);
    CHECK(Inv(T, &Ti) && Inv(C, &Ci));
    Make(cr, Mv(Ti, { 0.02f, -0.418f, -0.02f }), cl);
    Mul34(tw, cl, cw);
    Make(M3{}, Mv(Ci, { 0.0f, -0.42f, 0.05f }), fl);
    Mul34(cw, fl, fw);
    const V hip = Pos(tw);
    for (const V d : { V{ 0.0f, 0.1f, -0.5f }, V{ 0.2f, 0.3f, -0.4f }, V{ -0.1f, -0.6f, -0.3f }, V{ 0.0f, 0.2f, 0.3f }, V{ 0.0f, -0.6f, 0.0f } }) {
        V th, sh;
        Pose(hip, Add(hip, d), fwd, &th, &sh);
        CHECK(std::fabs(Len(th) - 1.0f) < 1e-3f && std::fabs(Len(sh) - 1.0f) < 1e-3f);
        CHECK(Dot(th, fwd) > 0.25f && th.y > -0.4f);     // forward, and up
        CHECK(sh.y < -0.7f && Dot(sh, th) < 0.35f);      // the shin hangs, folded under
        for (const float w : { 0.0f, 0.5f, 1.0f }) {
            float t2[12], c2[12], T2[12], C2[12], F2[12];
            CHECK(Solve(tw, cw, fw, tl, cl, th, sh, w, t2, c2));
            Mul34(P, t2, T2);
            Mul34(T2, c2, C2);
            Mul34(C2, fl, F2);
            const V k = Pos(C2), a = Pos(F2);
            CHECK(Len(Sub(Pos(T2), hip)) < 1e-3f);                                                                 // the hip stays
            CHECK(std::fabs(Len(Sub(k, hip)) - 0.4190f) < 2e-3f && std::fabs(Len(Sub(a, k)) - 0.4230f) < 2e-3f);   // nothing stretches
            if (w == 1.0f) { CHECK(Len(Sub(Norm(Sub(k, hip)), th)) < 3e-3f && Len(Sub(Norm(Sub(a, k)), sh)) < 3e-3f); }
            if (w == 0.0f) { CHECK(Len(Sub(k, Pos(cw))) < 1e-3f && Len(Sub(a, Pos(fw))) < 1e-3f); }
        }
    }
    float bad[12], o1[12], o2[12];
    for (int i = 0; i < 12; ++i) { bad[i] = cl[i]; }
    bad[0] += 0.5f;
    CHECK(!Solve(tw, cw, fw, tl, bad, { 0, 0, -1 }, { 0, -1, 0 }, 1.0f, o1, o2));   // another skeleton: refused

    Button b;
    bool press = false;
    CHECK(!b.Feed(true, false, &press) && !press);     // pressed before it was ready: the game's kick
    CHECK(!b.Feed(true, true, &press) && !press);
    CHECK(!b.Feed(false, true, &press));
    CHECK(b.Feed(true, true, &press) && press);
    CHECK(b.Feed(true, false, &press) && !press);      // still ours until it is let go
    CHECK(!b.Feed(false, false, &press));
    CHECK(!b.Feed(true, false, &press) && !press);
    std::printf("knee_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

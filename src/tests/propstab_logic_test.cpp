// propstab_logic_test.cpp - checks for propstab_logic.h (P1: held points and edges into props).
#include "../ovr2xr/propstab_logic.h"
#include <cstdio>

using namespace propstab;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static bool Near(float a, float b, float e = 1.0e-3f) { return std::fabs(a - b) <= e; }

static In Stab(Mat m, Form f, float mps, float kg, float width = 0.048f, float depth = 0.25f)
{
    In i;
    i.mat = m; i.form = f; i.kg = kg; i.widthM = width; i.maxDepthM = depth; i.outM = 0.0f;
    i.axis[2] = 1.0f; i.vel[2] = mps; i.normal[2] = -1.0f;
    return i;
}

int main()
{
    // ---- materials ----
    CHECK(MatOf("steel_sheet", false) == Mat::Sheet && MatOf("wood_plywood", false) == Mat::Wood && MatOf("polymer_hdpe", false) == Mat::Plastic);
    CHECK(MatOf("cardboard", false) == Mat::Soft && MatOf("concrete", true) == Mat::Solid && MatOf("glass", true) == Mat::Solid);
    CHECK(MatOf("steel_mild", false) == Mat::Solid && MatOf("steel_mild", true) == Mat::Sheet);
    CHECK(MatOf("", true) == Mat::Solid && MatOf(nullptr, true) == Mat::Solid && MatOf("cast_iron", true) == Mat::Solid);
    CHECK(FormOf(false, 0.1f) == Form::Point && FormOf(true, 0.98f) == Form::Thrust && FormOf(true, 0.2f) == Form::Chop);
    // ---- a sword into a drum: a firm thrust goes in, a nudge does not ----
    Out o = Decide(Stab(Mat::Sheet, Form::Thrust, 3.0f, 3.0f));   // 13.5 J
    CHECK(o.v == V::In && Near(o.needJ, 9.0f) && o.depthM > 0.02f && o.depthM < 0.10f && o.pullN > 150.0f && o.pullN <= kMaxPullN);
    CHECK(Decide(Stab(Mat::Sheet, Form::Thrust, 1.5f, 3.0f)).v == V::Stop);
    CHECK(Decide(Stab(Mat::Sheet, Form::Point, 2.2f, 3.0f)).v == V::In);      // a pick's point needs less
    CHECK(Decide(Stab(Mat::Sheet, Form::Chop, 4.0f, 4.0f)).v == V::Stop && Decide(Stab(Mat::Sheet, Form::Chop, 6.0f, 4.0f)).v == V::In);
    // ---- an axe into a crate: a hard chop sticks, a tap does not; the cap is the edge's own depth ----
    CHECK(Decide(Stab(Mat::Wood, Form::Chop, 2.0f, 4.0f, 0.04f, 0.044f)).v == V::Stop);
    o = Decide(Stab(Mat::Wood, Form::Chop, 6.0f, 4.0f, 0.04f, 0.044f));
    CHECK(o.v == V::In && o.depthM <= 0.044f + 1e-6f && o.pullN > 100.0f);
    // ---- what nothing goes into; the soft ones hold weakly ----
    CHECK(Decide(Stab(Mat::Solid, Form::Point, 12.0f, 5.0f)).v == V::Solid);
    o = Decide(Stab(Mat::Soft, Form::Chop, 3.0f, 2.0f));
    CHECK(o.v == V::In && o.pullN < 80.0f);
    CHECK(PullN(Mat::Soft, 0.06f, 0.03f) < PullN(Mat::Plastic, 0.06f, 0.03f) && PullN(Mat::Plastic, 0.06f, 0.03f) < PullN(Mat::Sheet, 0.06f, 0.03f));
    CHECK(Near(PullN(Mat::Sheet, 0.06f, 0.03f), 242.0f, 0.5f) && PullN(Mat::Wood, 1.0f, 0.06f) <= kMaxPullN);
    CHECK(SnapNm(Mat::Soft, 0.06f) < SnapNm(Mat::Wood, 0.06f));
    // ---- not at it, moving out, from the side, along the surface ----
    In i = Stab(Mat::Wood, Form::Point, 5.0f, 3.0f);
    i.outM = 0.05f;
    CHECK(Decide(i).v == V::Away);
    i = Stab(Mat::Wood, Form::Point, -5.0f, 3.0f);
    CHECK(Decide(i).v == V::Away);
    i = Stab(Mat::Wood, Form::Point, 3.0f, 3.0f);
    i.vel[0] = 4.0f;
    CHECK(Decide(i).v == V::Glance);
    i = Stab(Mat::Wood, Form::Point, 5.0f, 3.0f);
    i.normal[0] = 1.0f; i.normal[2] = -0.1f;
    CHECK(Decide(i).v == V::Glance);
    // ---- the far side ----
    i = Stab(Mat::Soft, Form::Point, 6.0f, 3.0f);
    i.throughM = 0.03f;
    CHECK(Decide(i).depthM <= 0.03f + 1e-6f);
    const float mn[3] = { -1, -1, -1 }, mx[3] = { 1, 1, 1 }, p[3] = { 0, 0, -1 }, d[3] = { 0, 0, 1 }, q[3] = { 0.5f, 0, 0 }, e[3] = { 1, 0, 0 };
    CHECK(Near(Through(mn, mx, p, d), 2.0f) && Near(Through(mn, mx, q, e), 0.5f));
    // ---- transforms ----
    const float M[12] = { 0, -1, 0, 5, 1, 0, 0, 6, 0, 0, 1, 7 };
    float r[3], R[9];
    const float x[3] = { 1, 0, 0 }, I[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    Pt(M, x, r);
    CHECK(Near(r[0], 5) && Near(r[1], 7) && Near(r[2], 7));
    CHECK(Dir(M, x, r) && Near(r[0], 0) && Near(r[1], 1));
    Rot(M, I, R);
    CHECK(Near(R[0], 0) && Near(R[1], -1) && Near(R[3], 1) && Near(R[8], 1));
    std::printf("propstab_logic_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

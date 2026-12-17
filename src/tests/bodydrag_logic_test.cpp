// bodydrag_logic_test.cpp - checks for bodydrag_logic.h (B4: the whole-ragdoll drag).
#include "../ovr2xr/bodydrag_logic.h"
#include <cstdio>

using namespace bodydrag;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static bool Near(float a, float b, float e = 1.0e-3f) { return std::fabs(a - b) <= e; }

int main()
{
    // the biter: 14 bodies, 90 kg (test 35's masses)
    const float mk[14] = { 8.2f, 8.2f, 8.2f, 5.5f, 8.2f, 8.2f, 5.5f, 2.7f, 8.2f, 8.2f, 5.5f, 2.7f, 5.5f, 5.5f };
    Body b[14] = {};
    float M = 0.0f;
    for (int i = 0; i < 14; ++i) { b[i].m = mk[i]; M += mk[i]; }
    const float z[3] = { 0, 0, 0 };
    Cfg c;
    // a small error (2 cm, at rest): under the cap, the whole mass x w^2 x e, half on the grabbed body
    {
        const float hand[3] = { 0.02f, 0, 0 };
        const Out o = Drive(b, 14, 6, z, z, hand, z, c);
        const float w = 6.2831853f * c.hz, want = M * w * w * 0.02f;
        CHECK(Near(o.massKg, M));
        CHECK(!o.capped && Near(o.wantN, want, 0.5f));
        CHECK(Near(o.mag, want, 0.5f));
        CHECK(Near(o.f[6][0], want * c.grabShare, 0.5f));
        CHECK(o.f[0][0] > o.f[7][0]);   // the rest by mass: 8.2 kg pulled harder than 2.7 kg
        CHECK(o.f[6][1] == 0.0f && o.f[6][2] == 0.0f);
    }
    // test 36's trail (0.6 m): the PD asks for far more than an arm has - capped at maxN, total = maxN
    {
        const float hand[3] = { 0.6f, 0, 0 };
        const Out o = Drive(b, 14, 4, z, z, hand, z, c);   // an upper arm (8.2 kg: its 350 N share is under its own 492 N cap)
        CHECK(o.capped && o.wantN > c.maxN);
        CHECK(Near(o.mag, c.maxN, 1.0f));
        CHECK(o.mag > 654.0f);   // more than the old spring's whole cap on one body
        // no body above its own cap
        for (int i = 0; i < 14; ++i) { CHECK(Len(o.f[i]) <= b[i].m * c.bodyMaxAccel + 1e-3f); }
    }
    // the grabbed light body (a hand, 2.7 kg): its own cap holds it (2.7 x 60 = 162 N), the rest still pulls
    {
        const float hand[3] = { 0.6f, 0, 0 };
        const Out o = Drive(b, 14, 7, z, z, hand, z, c);
        CHECK(Near(Len(o.f[7]), 2.7f * c.bodyMaxAccel, 0.01f));
        CHECK(o.mag < c.maxN);
    }
    // damping: no error, the hand moving away at 1 m/s -> a pull along the motion
    {
        const float hv[3] = { 0, 0, 1.0f };
        const Out o = Drive(b, 14, 6, z, z, z, hv, c);
        CHECK(o.total[2] > 0.0f && Near(o.total[0], 0.0f));
    }
    // the hold breaks past breakM: no force
    {
        const float hand[3] = { 1.0f, 0, 0 };
        const Out o = Drive(b, 14, 6, z, z, hand, z, c);
        CHECK(o.broken && o.mag == 0.0f && Near(o.errM, 1.0f));
    }
    // unknown grabbed body: all by mass; nothing / bad input
    {
        const float hand[3] = { 0.01f, 0, 0 };
        const Out o = Drive(b, 14, -1, z, z, hand, z, c);
        CHECK(Near(o.f[0][0] / 8.2f, o.f[7][0] / 2.7f, 1e-3f));
        CHECK(Drive(nullptr, 0, 0, z, z, hand, z, c).mag == 0.0f);
        Body none[2] = {};
        CHECK(Drive(none, 2, 0, z, z, hand, z, c).mag == 0.0f);
        Body one[1] = { { 3.0f, { 0, 0, 0 }, { 0, 0, 0 } } };
        const Out o1 = Drive(one, 1, 0, z, z, hand, z, c);   // a single body (a severed limb) takes it all
        const float w = 6.2831853f * c.hz;
        CHECK(Near(o1.f[0][0], 3.0f * w * w * 0.01f, 0.01f));
    }
    std::printf("bodydrag_logic: %d/%d passed\n", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}

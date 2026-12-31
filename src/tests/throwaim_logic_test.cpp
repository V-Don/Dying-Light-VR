// throwaim_logic_test.cpp - throwaim_logic.h: the aim help of a throw.
#include "../ovr2xr/throwaim_logic.h"
#include <cstdio>
#include <initializer_list>
using namespace throwaim;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static float Miss(V3 from, V3 v, const Target& t)     // fly it, step by step: how near it comes
{
    float best = 1e9f;
    V3 p = from;
    for (float s = 0.0f; s < 4.0f; s += 0.001f) {
        best = std::fmin(best, Len(Sub(p, Add(t.at, Mul(t.vel, s)))));
        p = Add(p, Mul(v, 0.001f));
        v.y -= kG * 0.001f;
    }
    return best;
}
// WT1: the call as it was until round 20 - everybody behind something left out first, then Help
static Aim Before(V3 from, V3 v, const Target* t, const int* of, int n, const bool* wall)
{
    Target s[kMaxTargets];
    int at[kMaxTargets], m = 0;
    for (int i = 0; i < n; ++i) { if (!wall[of[i]]) { s[m] = t[i]; at[m++] = i; } }
    Aim a = Help(from, v, s, m);
    if (a.i >= 0) { a.i = at[a.i]; }
    return a;
}
static unsigned g_rnd = 20261229u;
static float Rnd(float a, float b) { g_rnd = g_rnd * 1664525u + 1013904223u; return a + (b - a) * static_cast<float>(g_rnd >> 8) / 16777216.0f; }
static bool Same(const Aim& a, const Aim& b) { return a.i == b.i && a.v.x == b.v.x && a.v.y == b.v.y && a.v.z == b.v.z && a.offDeg == b.offDeg && a.timeS == b.timeS; }
int main()
{
    const V3 from = { 0, 1.4f, 0 };
    {   // a little wide and short of one at 10 m: it hits, as fast as it was thrown
        const Target t = { { 0.8f, 1.3f, -10.0f }, {} };
        const V3 v = { 0, 1.5f, -14.0f };
        const Aim a = Help(from, v, &t, 1);
        CHECK(a.i == 0 && Miss(from, a.v, t) < 0.05f && Miss(from, v, t) > 0.5f && std::fabs(Len(a.v) - Len(v)) < 0.01f && a.offDeg < kConeDeg);
    }
    {   // one that walks across
        const Target t = { { -0.5f, 1.3f, -12.0f }, { 1.2f, 0, 0 } };
        const Aim a = Help(from, { 0, 2.0f, -14.0f }, &t, 1);
        CHECK(a.i == 0 && Miss(from, a.v, t) < 0.08f);
    }
    {   // the nearer to the throw of two
        const Target t[2] = { { { 1.5f, 1.3f, -10 }, {} }, { { -0.3f, 1.3f, -10 }, {} } };
        CHECK(Help(from, { 0, 2.0f, -14.0f }, t, 2).i == 1);
    }
    {   // never: beside the cone, behind, too near, too far, a toss, out of reach
        const V3 v = { 0, 2.0f, -14.0f };
        const Target side = { { 5, 1.3f, -10 }, {} }, back = { { 0, 1.3f, 10 }, {} }, close1 = { { 0, 1.3f, -1 }, {} }, distant = { { 0, 1.3f, -40 }, {} }, ten = { { 0, 1.3f, -10 }, {} };
        CHECK(Help(from, v, &side, 1).i == -1 && Help(from, v, &back, 1).i == -1 && Help(from, v, &close1, 1).i == -1 && Help(from, v, &distant, 1).i == -1);
        CHECK(Help(from, { 0, 3.0f, -1.0f }, &ten, 1).i == -1 && Help(from, { 0, 1, -6 }, &ten, 1).i == -1);
        const Aim a = Help(from, v, &side, 1);
        CHECK(a.v.x == v.x && a.v.y == v.y && a.v.z == v.z);
    }
    {   // WT1: 20000 throws into a crowd: bit for bit the answer of before, and far fewer looks for a wall
        int turned = 0, looks = 0, all = 0, bad = 0;
        for (int k = 0; k < 20000; ++k) {
            Target t[kMaxTargets];
            int of[kMaxTargets], n = 0;
            bool wall[16];
            const int who = static_cast<int>(Rnd(0, 16.99f));
            for (int i = 0; i < who; ++i) {
                const V3 at = { Rnd(-6, 6), Rnd(0.5f, 2), Rnd(-26, 1) }, vel = { Rnd(-2, 2), 0, Rnd(-2, 2) };
                wall[i] = Rnd(0, 1) < 0.4f;
                of[n] = i; t[n++] = { at, vel };
                if (Rnd(0, 1) < 0.9f) { of[n] = i; t[n++] = { { at.x, at.y + 0.45f, at.z }, vel }; }
            }
            const V3 v = { Rnd(-4, 4), Rnd(-2, 5), Rnd(-16, -2) };
            int hidden = 0, asked = 0;
            const Aim a = HelpSeen(from, v, t, of, n, [&](int i) { ++asked; return !wall[i]; }, &hidden), b = Before(from, v, t, of, n, wall);
            bad += !Same(a, b) || hidden != asked - (a.i >= 0 ? 1 : 0);
            const Aim wide = HelpSeen(from, v, t, of, n, [&](int i) { return !wall[i]; }, nullptr, 20.0f);   // WT5: a kick's second look
            bad += (a.i >= 0 && !Same(a, wide)) || (wide.i >= 0 && (wall[of[wide.i]] || wide.offDeg >= 20.0f));
            turned += a.i >= 0; looks += asked; all += who;
        }
        CHECK(bad == 0 && turned > 2000 && looks * 3 < all);
        std::printf("WT1: 20000 throws, %d turned, %d looks for a wall (before: %d)\n", turned, looks, all);
    }
    {   // WT1: the look for a wall
        float wallM = 99, ownA = 99, ownB = 99, longest = 0;
        int rays = 0;
        const auto ray = [&](float a, float b, float* hit) {
            ++rays;
            longest = std::fmax(longest, b - a);
            const float own = a < ownB && b > ownA ? std::fmax(a, ownA) : 99.0f;
            if (wallM > a && wallM <= b && wallM < own) { *hit = wallM; return Ray::Wall; }
            if (own < 99.0f) { *hit = own; return Ray::Own; }
            return Ray::Clear;
        };
        CHECK(!Walled(0.3f, 2.5f, ray) && rays == 1);                              // an enemy near by: one ray, as before
        wallM = 1.5f;
        CHECK(Walled(0.3f, 2.5f, ray));
        wallM = 9.0f;
        CHECK(Walled(0.3f, 12.0f, ray) && !Walled(0.3f, 8.9f, ray));               // WT5: all the way, for everything
        longest = 0;
        CHECK(!Walled(0.3f, 8.9f, ray) && longest < kRayM);                        // the engine's ray refuses more than 3 m
        ownA = 0.0f; ownB = 0.9f;                                                  // the ray begins inside the thrown thing: it hides nobody
        wallM = 99;
        CHECK(!Walled(0.3f, 12.0f, ray) && !Walled(0.3f, 2.5f, ray));
        wallM = 1.1f;                                                              // and the wall right behind it still does
        CHECK(Walled(0.3f, 12.0f, ray) && Walled(0.3f, 2.5f, ray));
        CHECK(!Walled(0.3f, 0.2f, ray));
        for (float w = 0.5f; w < 24.0f; w += 0.37f) {                              // a wall at any distance is met, an open way never
            wallM = w; ownA = ownB = 99;
            CHECK(Walled(0.3f, 24.3f, ray) && !Walled(0.3f, w - 0.05f, ray));
        }
    }
    {   // WT5: what hides whom. The first two lines are how it was: a prop behind anybody, a weapon behind anything over a way one ray can do
        for (const float way : { 1.0f, 3.0f, 3.1f, 20.0f }) {
            CHECK(Hides(Met::Own, true, way) == Ray::Own && Hides(Met::Target, true, way) == Ray::Own && Hides(Met::Body, true, way) == Ray::Wall && Hides(Met::Thing, true, way) == Ray::Wall);
            CHECK(Hides(Met::Own, false, way) == Ray::Own && Hides(Met::Thing, false, way) == Ray::Wall);
            const Ray body = way <= kRayM ? Ray::Wall : Ray::Own;                  // further off a body hid nobody, and still does not
            CHECK(Hides(Met::Target, false, way) == body && Hides(Met::Body, false, way) == body);
        }
    }
    std::printf("%s: %d failure(s)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail;
}

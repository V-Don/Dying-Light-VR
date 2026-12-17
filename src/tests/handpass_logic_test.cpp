// handpass_logic.h: who takes a weapon from the other hand, and that a kept hold does not move.
#include <cstdio>
#include <initializer_list>
#include "../ovr2xr/handpass_logic.h"
static int g_n = 0, g_fail = 0;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_fail; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)
using namespace handpass;
static void Rot(float a, float b, const float t[3], float m[12])
{
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    const float r[12] = { cb, 0, sb, t[0], sa * sb, ca, -sa * cb, t[1], -ca * sb, sa, ca * cb, t[2] };
    for (int i = 0; i < 12; ++i) { m[i] = r[i]; }
}
int main()
{
    CHECK(std::fabs(Zone(0.0f) - 0.20f) < 1e-5f && std::fabs(Zone(0.5f) - 0.20f) < 1e-5f && std::fabs(Zone(1.5f) - 0.25f) < 1e-5f);
    CHECK(std::fabs(Zone(9.0f) - 0.30f) < 1e-5f && std::fabs(Zone(NAN) - 0.20f) < 1e-5f);
    for (int t = -1; t < 45; ++t) {   // every item type
        const bool gun = t == 18 || t == 19 || t == 20 || t == 21 || t == 22 || t == 23 || t == 24 || t == 32 || t == 34 || t == 37;
        CHECK(Gun(t) == gun);
        CHECK(Passes(t) == (gun || (t >= 11 && t <= 17)));
        if (!Passes(t)) { CHECK(Decide(t, false, false, 0.0f, 0.0f, 0.3f) == Press::None && Decide(t, true, false, 0.0f, 0.0f, 0.3f) == Press::None); }
    }
    // one hand: at 19 cm it changes hands, at 21 not, at 21 with the hands in motion yes
    CHECK(Decide(12, false, false, 0.19f, 1.0f, Zone(0)) == Press::Take && Decide(18, false, false, 0.19f, 1.0f, Zone(0)) == Press::Take);
    CHECK(Decide(12, false, false, 0.21f, 1.0f, Zone(0)) == Press::None && Decide(12, false, false, 0.21f, 1.0f, Zone(2)) == Press::Take);
    CHECK(Decide(13, false, true, 0.03f, 1.0f, 0.2f) == Press::OnIt);                       // the slide keeps its press
    // two hands: never torn out of the hand that holds it at its grip
    for (int t : { 15, 16, 17, 21, 24, 32, 34, 37 }) {
        CHECK(Decide(t, false, false, 0.05f, 0.02f, 0.3f) == Press::OnIt && Decide(t, false, false, 0.19f, 0.02f, 0.3f) == Press::None);
        CHECK(Decide(t, true, false, 0.05f, 0.15f, 0.3f) == Press::Take);                   // the free main grip is taken again
        CHECK(Decide(t, true, false, 0.05f, 0.40f, 0.3f) == Press::OnIt);
    }
    CHECK(Decide(18, true, false, 0.05f, 0.1f, 0.2f) == Press::Take && Decide(18, true, false, 0.05f, 0.3f, 0.2f) == Press::OnIt);
    {
        const float a[3] = { 0, 0, 0 }, b[3] = { 0, 0, 1 }, p[3] = { 0.1f, 0, 0.5f }, q[3] = { 0, 0, 1.2f };
        CHECK(std::fabs(SegDist(p, a, b) - 0.1f) < 1e-5f && std::fabs(SegDist(q, a, b) - 0.2f) < 1e-5f && std::fabs(SegDist(q, a, a) - 1.2f) < 1e-5f);
    }
    for (int i = 0; i < 24; ++i) {   // kept, then placed again: the weapon has not moved; then it goes with the hand
        const float th[3] = { 0.3f * i, 1.5f, -0.2f * i }, tw[3] = { 0.3f * i + 0.2f, 1.4f, -0.2f * i + 0.35f }, tn[3] = { 5, 1, 2 };
        float H[12], W[12], rel[12], out[12], S[12];
        Rot(0.4f * i, 0.7f * i, th, H);
        Rot(1.1f * i, -0.3f * i, tw, W);
        for (int k = 0; k < 12; ++k) { S[k] = W[k] * (k % 4 == 3 ? 1.0f : 1.07f); }   // an item with a scale
        CHECK(Keep(H, S, rel) && Place(H, rel, out));
        float e = 0.0f;
        for (int k = 0; k < 12; ++k) { e = std::fmax(e, std::fabs(out[k] - W[k])); }
        CHECK(e < 2e-5f);
        float N[12], back[12];
        Rot(-0.2f * i, 0.9f, tn, N);
        CHECK(Place(N, rel, out) && Keep(N, out, back));
        e = 0.0f;
        for (int k = 0; k < 12; ++k) { e = std::fmax(e, std::fabs(back[k] - rel[k])); }
        CHECK(e < 2e-5f);
    }
    {
        float z[12] = {}, i12[12] = { 1,0,0,0, 0,1,0,0, 0,0,1,0 }, rel[12];
        CHECK(!Keep(z, i12, rel) && !Keep(i12, z, rel));
        i12[3] = NAN;
        CHECK(!Keep(i12, i12, rel));
    }
    // M6: the free grip of a kept gun is taken from as far as the magnet reaches, and no further
    CHECK(Decide(21, true, false, 0.05f, 0.19f, kZoneM) == Press::Take && Decide(21, true, false, 0.05f, 0.21f, kZoneM) == Press::OnIt);
    CHECK(Decide(21, true, false, 0.05f, 0.28f, kZoneFastM) == Press::Take && Decide(21, true, false, 0.2f, 0.32f, kZoneFastM) == Press::None);
    std::printf("handpass_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

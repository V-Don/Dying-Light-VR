// carrytwo_logic_test.cpp - carrytwo_logic.h: a carried tank in both hands. No jump at the join, at a hand's leaving, or with the hands close together.
#include "../ovr2xr/carrytwo_logic.h"
#include <cstdio>
#include <cstring>

using namespace carrytwo;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

struct M { float m[12]; };
static M P(V3 turn, V3 at) { M r; Pose(hold::Exp(turn), at, r.m); return r; }
static bool Same(const float a[12], const float b[12], float mm = 0.5f, float deg = 0.1f)
{
    float d, g;
    Apart(a, b, &d, &g);
    return d * 1000.0f <= mm && g <= deg;
}
static V3 Up(const float W[12]) { return { W[1], W[5], W[9] }; }

int main()
{
    // the tank: 0.30 across, 0.58 tall, its origin at its foot
    Box tank;
    tank.ok = true;
    const float mn[3] = { -0.15f, 0.0f, -0.15f }, mx[3] = { 0.15f, 0.58f, 0.15f }, size[3] = { 0.30f, 0.58f, 0.30f };
    std::memcpy(tank.mn, mn, sizeof(mn));
    std::memcpy(tank.mx, mx, sizeof(mx));
    tank.shape = heavy::ClassifyShape(size);
    CHECK(tank.shape.kind == heavy::Kind::Round && tank.shape.axis == 1);

    // ---- the surface, with the tank turned and far from the origin ----
    const M W0 = P({ 0.3f, 1.1f, -0.2f }, { 120.0f, 15.0f, -340.0f });
    V3 on;
    CHECK(std::fabs(Gap(tank, W0.m, Through(W0.m, { 0.20f, 0.3f, 0.0f }), &on) - 0.05f) < 1e-3f);
    CHECK(std::fabs(on.x - 0.15f) < 1e-3f && std::fabs(on.y - 0.3f) < 1e-3f);
    CHECK(Gap(tank, W0.m, Through(W0.m, { 0.0f, 0.3f, 0.02f }), &on) == 0.0f);                       // the palm inside it counts as on it ...
    CHECK(std::fabs(std::sqrt(on.x * on.x + on.z * on.z) - 0.15f) < 1e-3f);                          // ... and is drawn on its skin
    CHECK(Gap(tank, W0.m, Through(W0.m, { 0.145f, 0.3f, 0.145f }), &on) > 0.04f);                    // the corner of the box is not the tank
    CHECK(Gap(tank, W0.m, Through(W0.m, { 0.50f, 0.3f, 0.0f }), &on) > kReachM);

    // ---- only its own squeeze, on the surface ----
    Ask a;
    a.edge = true; a.carried = true; a.gap = 0.05f; a.apart = 0.3f;
    CHECK(MayJoin(a) == Say::Join);
    { Ask b = a; b.edge = false; CHECK(MayJoin(b) == Say::No); }
    { Ask b = a; b.gap = 0.2f; CHECK(MayJoin(b) == Say::No); }
    { Ask b = a; b.carried = false; CHECK(MayJoin(b) == Say::No); }
    { Ask b = a; b.owned = true; CHECK(MayJoin(b) == Say::Owned); }
    { Ask b = a; b.empty = false; CHECK(MayJoin(b) == Say::NotEmpty); }
    { Ask b = a; b.other = true; CHECK(MayJoin(b) == Say::Other); }
    { Ask b = a; b.apart = 0.05f; CHECK(MayJoin(b) == Say::Close); }

    // ---- letting go ----
    CHECK(OnCarrier(true, true, false) == LetGo::Keep);
    CHECK(OnCarrier(false, true, true) == LetGo::HandOver);
    CHECK(OnCarrier(false, true, false) == LetGo::Release);
    CHECK(OnCarrier(false, false, true) == LetGo::Release);   // one-hand carrying: the other hand's squeeze means nothing

    // ---- the join moves nothing ----
    M g[2], d[2], G[2];
    float grip[2][12], hand[2][12];
    g[0] = P({ 0.4f, 0.2f, 0.9f }, Through(W0.m, { 0.17f, 0.45f, 0.03f }));
    g[1] = P({ -0.6f, 1.2f, 0.1f }, Through(W0.m, { -0.22f, 0.10f, -0.02f }));
    d[0] = P({ 1.0f, 0.2f, 0.9f }, Through(W0.m, { 0.16f, 0.44f, 0.03f }));     // the drawn hands: another basis, and the second one on the skin
    d[1] = P({ -0.6f, 0.2f, 0.7f }, Through(W0.m, { -0.15f, 0.10f, -0.01f }));
    const auto put = [&](const M* s, float (*o)[12]) { for (int h = 0; h < 2; ++h) { std::memcpy(o[h], s[h].m, sizeof(s[h].m)); } };
    put(g, grip);
    put(d, hand);
    Pair p;
    CHECK(Begin(p, W0.m, grip, hand));
    float W[12];
    CHECK(Step(p, grip, W) && Same(W, W0.m));
    for (int h = 0; h < 2; ++h) {   // each drawn hand is where it was
        float f[12], D[12];
        Follow(p, h, W, grip[h], f);
        Mul(grip[h], f, D);
        CHECK(Same(D, hand[h]));
    }

    // ---- both hands move as one: the tank moves with them ----
    const M mv = P({ 0.2f, -0.7f, 0.4f }, { 0.3f, -0.1f, 0.5f });
    float Wm[12];
    for (int h = 0; h < 2; ++h) { Mul(mv.m, g[h].m, G[h].m); }
    put(G, grip);
    Mul(mv.m, W0.m, Wm);
    // in small steps, as a hand moves (one step of 48 degrees is the same: the start is kept)
    CHECK(Step(p, grip, W) && Same(W, Wm, 1.0f, 0.2f));

    // ---- position and turn come from BOTH: one hand alone up by 10 cm lifts it by half and tips it ----
    {
        Pair q;
        const M U = P({}, {});
        M s[2] = { P({}, { 0.2f, 0.3f, 0.0f }), P({}, { -0.2f, 0.3f, 0.0f }) };
        put(s, grip);
        CHECK(Begin(q, U.m, grip, grip));
        s[0] = P({}, { 0.2f, 0.4f, 0.0f });
        put(s, grip);
        CHECK(Step(q, grip, W));
        const V3 mid = Through(W, { 0.0f, 0.3f, 0.0f });
        CHECK(std::fabs(mid.y - 0.35f) < 1e-3f && std::fabs(mid.x) < 1e-3f);
        CHECK(std::fabs(std::acos(Up(W).y) * 57.29578f - 14.04f) < 0.1f);
        // both wrists rolled 30 degrees about the line between them: the tank rolls 30; one wrist alone: half
        M r[2] = { P({ 0.5236f, 0, 0 }, { 0.2f, 0.3f, 0.0f }), P({ 0.5236f, 0, 0 }, { -0.2f, 0.3f, 0.0f }) };
        put(r, grip);
        CHECK(Step(q, grip, W) && std::fabs(std::acos(Up(W).y) * 57.29578f - 30.0f) < 0.1f);
        r[1] = P({}, { -0.2f, 0.3f, 0.0f });
        put(r, grip);
        CHECK(Step(q, grip, W) && std::fabs(std::acos(Up(W).y) * 57.29578f - 15.0f) < 0.1f);
    }

    // ---- never a jump: a half turn, the hands brought together and apart, tracking noise ----
    {
        Pair q;
        const M U = P({}, {});
        M s[2] = { P({}, { 0.15f, 0.3f, 0.0f }), P({}, { -0.15f, 0.3f, 0.0f }) };
        put(s, grip);
        CHECK(Begin(q, U.m, grip, grip));
        float was[12], most = 0.0f, mostDeg = 0.0f;
        std::memcpy(was, U.m, sizeof(was));
        for (int i = 1; i <= 720; ++i) {
            const float ang = 0.5f * 0.0174533f * static_cast<float>(i);                                         // a whole turn about the up axis
            const float r = 0.15f - (i > 200 && i < 400 ? 0.13f * std::sin((i - 200) * 3.14159265f / 200.0f) : 0.0f);   // ... to 4 cm apart on the way
            const float n = (i % 2 ? 0.001f : -0.001f);
            s[0] = P({ 0, ang, 0 }, { r * std::cos(ang) + n, 0.3f, -r * std::sin(ang) });
            s[1] = P({ 0, ang, 0 }, { -r * std::cos(ang), 0.3f - n, r * std::sin(ang) });
            put(s, grip);
            CHECK(Step(q, grip, W));
            float dm, dd;
            Apart(W, was, &dm, &dd);
            most = std::fmax(most, dm);
            mostDeg = std::fmax(mostDeg, dd);
            std::memcpy(was, W, sizeof(was));
        }
        std::printf("a whole turn, hands together on the way: at most %.1f mm and %.2f deg in one update\n", most * 1000.0f, mostDeg);
        CHECK(most < 0.02f && mostDeg < 4.0f);
    }

    // ---- a hand leaves: the other's `follow` and its hold give the same tank, and it then moves rigidly with that hand ----
    for (int stay = 0; stay < 2; ++stay) {
        Pair q;
        put(g, grip);
        CHECK(Begin(q, W0.m, grip, hand));
        G[0] = P({ 0.5f, 0.3f, 0.8f }, heavy::Add(At(g[0].m), { 0.04f, 0.10f, 0.0f }));   // the hands have moved, not rigidly
        G[1] = P({ -0.4f, 1.0f, 0.2f }, heavy::Add(At(g[1].m), { 0.0f, -0.02f, 0.05f }));
        put(G, grip);
        CHECK(Step(q, grip, W));
        float f[12], D[12], rel[12], T[12];
        Follow(q, stay, W, grip[stay], f);
        Inv(q.hold_[stay], rel);           // the object in the drawn hand's frame: lidhand's H.rel
        Mul(grip[stay], f, D);
        Mul(D, rel, T);
        CHECK(Same(T, W));                 // the update after the let-go
        float g2[12], D2[12], T2[12], want[12];
        Mul(mv.m, grip[stay], g2);
        Mul(g2, f, D2);
        Mul(D2, rel, T2);
        Mul(mv.m, W, want);
        CHECK(Same(T2, want, 1.0f, 0.2f));
    }

    // ---- a broken pose changes nothing ----
    {
        Pair q = p;
        put(g, grip);
        grip[1][3] = NAN;
        CHECK(!Step(q, grip, W));
        CHECK(!Begin(q, W0.m, grip, hand));
    }

    std::printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

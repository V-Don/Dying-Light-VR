// ledgekick_logic_test.cpp - KK2: a made-up roof (its edge at z = -e, the street `drop` below), and what a kick at a prop on it does.
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../ovr2xr/ledgekick_logic.h"
using namespace ledge;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// the roof is y = 0 for z > -edge; a wall of height `wall` stands on its last `thick` metres
struct Roof { float edge = 0.6f, drop = 7.0f, wall = 0.0f, thick = 0.2f, gapAt = -1.0f; };
static Way LookAt(const Roof& r, V3 mid, V3 half, V3 d, float kg)
{
    const auto top = [&](float z) {
        const float a = -z;
        if (a > r.edge) { return -r.drop; }
        if (r.gapAt > 0.0f && a > r.gapAt && a < r.gapAt + 0.12f) { return -r.drop; }
        return r.wall > 0.0f && a > r.edge - r.thick ? r.wall : 0.0f;
    };
    return Look(mid, half, d, kg, [&](float, float z, float from, float to) { const float h = top(z); return h > from || h < to ? 2.0f * kNone : h; },   // from inside a wall a ray sees nothing
                [&](V3 a, V3 b) { return !(r.wall > a.y && -b.z > r.edge - r.thick && -a.z < r.edge); });
}
static const V3 kAhead = { 0.0f, 0.0f, -1.0f }, kPot = { 0.15f, 0.2f, 0.15f }, kAt = { 0.0f, 0.2f, 0.0f };
static Plan Go(const Way& w, float kg, std::initializer_list<Foe> f, bool seen = true)
{
    return Send(w, kAt, 0.2f, kAhead, kg, f.begin(), static_cast<int>(f.size()), [&](int) { return seen; });
}
int main()
{
    Roof r;
    Way w = LookAt(r, kAt, kPot, kAhead, 3.0f);
    CHECK(w.on && std::fabs(w.edge - 0.6f) < 0.05f && std::fabs(w.drop - 7.0f) < 0.01f && w.kerb == 0.0f);
    CHECK(!LookAt(r, kAt, kPot, { 0.0f, 0.0f, 1.0f }, 3.0f).on && !LookAt(r, kAt, kPot, { 1.0f, 0.0f, 0.0f }, 3.0f).on);   // behind, beside
    for (float e = 0.0f; e < 3.0f; e += 0.07f) {   // within a metre of its rim, and never further
        r.edge = e;
        const Way x = LookAt(r, kAt, kPot, kAhead, 3.0f);
        CHECK(x.on == (x.edge - x.rim <= kNearM) && x.edge >= 0.0f && std::fabs(x.edge - e) < 0.2f);
        if (e < 1.05f) { CHECK(x.on); }
        if (e > 1.30f) { CHECK(!x.on); }
    }
    r = Roof{};
    r.drop = 1.2f;
    CHECK(!LookAt(r, kAt, kPot, kAhead, 3.0f).on);
    r = Roof{};
    r.gapAt = 0.3f;
    w = LookAt(r, kAt, kPot, kAhead, 3.0f);
    CHECK(w.on && w.edge > 0.5f);                  // a slit in the roof is no edge
    r = Roof{};
    r.wall = 0.15f;
    w = LookAt(r, kAt, kPot, kAhead, 3.0f);
    CHECK(w.on && w.kerb > 0.14f);                 // a kerb yes
    const Plan kerb = Go(w, 3.0f, {});
    CHECK(kerb.on && kerb.v.y > 1.5f && kerb.v.y <= kLiftMostMps && kerb.mps >= kMinMps && kerb.mps <= kMaxMps);
    for (const float h : { 0.28f, 0.6f, 1.1f }) { r.wall = h; CHECK(!LookAt(r, kAt, kPot, kAhead, 3.0f).on); }   // a parapet no
    // it lies ON the parapet: that is a ledge
    r = Roof{};
    r.edge = 0.1f;
    CHECK(LookAt(r, kAt, kPot, kAhead, 3.0f).on);
    // by weight
    r = Roof{};
    CHECK(LookAt(r, kAt, kPot, kAhead, 15.0f).on && !LookAt(r, kAt, kPot, kAhead, 20.0f).on);
    r.edge = 0.3f;
    CHECK(LookAt(r, kAt, { 0.3f, 0.45f, 0.3f }, kAhead, 40.0f).on && !LookAt(r, kAt, kPot, kAhead, 46.0f).on);

    // whom
    r = Roof{};
    w = LookAt(r, kAt, kPot, kAhead, 3.0f);
    const auto below = [&](float ahead, float side, float y = -7.0f) { return Foe{ { side, y, -(0.6f + ahead) }, {} }; };
    Plan p = Go(w, 3.0f, {});
    CHECK(p.on && p.foe < 0 && p.v.y == 0.0f && p.v.z < 0.0f && p.mps < 3.0f);
    p = Go(w, 3.0f, { below(1.0f, 0.3f) });
    CHECK(p.on && p.foe == 0);
    CHECK(Go(w, 3.0f, { below(1.0f, 0.3f) }, false).foe < 0 && Go(w, 3.0f, { below(1.0f, 0.3f) }, false).on);
    CHECK(Go(w, 3.0f, { below(6.0f, 0.0f) }).foe < 0 && Go(w, 3.0f, { below(1.0f, 3.0f) }).foe < 0);        // across the street, along the wall
    CHECK(Go(w, 3.0f, { below(8.0f, 0.0f, 0.0f) }).foe < 0 && Go(w, 3.0f, { below(1.0f, 0.0f, -1.0f) }).foe < 0);   // the next roof, a step down
    CHECK(Go(w, 3.0f, { below(1.9f, 0.6f), below(1.0f, 0.1f) }).foe == 1);
    CHECK(!Go(w, 3.0f, { Foe{ { 0.1f, 0.0f, -0.5f }, {} }, below(1.0f, 0.0f) }).on);                       // one between: the kick is at him
    // everywhere: the speed inside its band, and whoever is chosen is met
    int met = 0;
    for (const float kg : { 1.0f, 8.0f, 15.0f, 30.0f }) for (float e = 0.0f; e <= 1.1f; e += 0.1f) for (const float wall : { 0.0f, 0.12f, 0.24f }) for (const float drop : { 2.5f, 7.0f, 20.0f }) {
        r = Roof{};
        r.edge = e;
        r.wall = wall;
        r.drop = drop;
        w = LookAt(r, kAt, kPot, kAhead, kg);
        if (!w.on) { continue; }
        for (float a = -0.5f; a < 8.0f; a += 0.5f) for (float s = -3.0f; s <= 3.0f; s += 0.5f) {
            const Foe f = { { s, -drop, -(w.edge + a) }, {} };
            const Plan q = Go(w, kg, { f });
            if (!q.on) { continue; }
            const float level = std::sqrt(q.v.x * q.v.x + q.v.z * q.v.z);
            CHECK(level >= kMinMps - 1e-3f && level <= MostMps(kg) + 1e-3f && q.v.y >= 0.0f && q.v.y <= kLiftMostMps && std::fabs(q.mps - level) < 1e-3f && q.v.z < 0.0f);
            Spot x;
            const float h = std::fmax(0.3f, 0.2f + drop - kHeadM);
            CHECK(Land(w, -q.v.z, q.v.x, q.v.y, h, &x));
            CHECK(x.ahead < 10.0f);
            if (q.foe == 0) { ++met; CHECK(std::hypot(x.ahead - a, x.side - s) <= kMissM + 1e-3f && std::fabs(s) <= std::fmax(kConeM, 0.2126f * h) + 0.01f); }
        }
    }
    CHECK(met > 100);
    std::printf("%d of the places below were met\n%d checks, %d failures\n", met, g_n, g_fail);
    return g_fail ? 1 : 0;
}

// propopen_logic_test.cpp - propopen_logic.h (G4): a container's boxes hold what is put in, leave the opening free and look like the mesh.
#include "../ovr2xr/propopen_logic.h"
#include <cstdio>
using namespace popen;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    int opened = 0;
    for (const Container& c : kContainers) {
        if (!Opens(c)) { continue; }
        Box b[kMaxBoxes];
        const float bottom = c.floor[1] - 0.02f;
        const int n = Boxes(c, bottom, b);
        CHECK(n == (c.round ? 11 : 5));
        ++opened;
        const auto solid = [&](V3 p) { for (int i = 0; i < n; ++i) { if (InBox(b[i], p)) { return true; } } return false; };
        const float tall = c.rim[1] - c.floor[1];
        const auto inside = [&](float a, float r, float t) {
            const float hx = c.floorHalfX + (c.rimHalfX - c.floorHalfX) * t, hz = c.floorHalfZ + (c.rimHalfZ - c.floorHalfZ) * t;
            return V3{ c.floor[0] + (c.rim[0] - c.floor[0]) * t + std::cos(a) * r * hx, c.floor[1] + t * tall, c.floor[2] + (c.rim[2] - c.floor[2]) * t + std::sin(a) * r * hz };
        };
        int blocked = 0, leaks = 0, rays = 0, under = 0;
        float out = 0.0f;
        for (int i = 0; i < 48; ++i) {
            const float a = 2.0f * kPi * i / 48.0f;
            for (float t = 0.05f; t <= 1.0f; t += 0.05f) {
                for (float r = 0.0f; r <= 0.85f; r += 0.17f) { blocked += solid(inside(a, r, t)); }                 // the inside is free, up to the rim
                bool met = false;                                                                                // straight out from the axis: a wall, always
                for (float r = 0.8f; r < 1.6f && !met; r += 0.01f) { met = solid(inside(a, r, t)); }
                ++rays;
                leaks += !met;
            }
            for (float r = 0.0f; r <= 0.95f; r += 0.05f) {                                                       // nothing falls through the floor
                V3 p = inside(a, r, 0.0f);
                bool met = false;
                for (float y = 0.005f; y > -0.02f && !met; y -= 0.002f) { p.y = c.floor[1] + y; met = solid(p); }
                under += !met;
            }
        }
        for (int i = 0; i < n; ++i) {                                                                           // no corner far outside the drawn rim
            for (int k = 0; k < 8; ++k) {
                const V3 p = Add(b[i].c, hold::Rot(b[i].q, { (k & 1 ? 1 : -1) * b[i].half.x, (k & 2 ? 1 : -1) * b[i].half.y, (k & 4 ? 1 : -1) * b[i].half.z }));
                const float t = (p.y - c.floor[1]) / tall, hx = c.floorHalfX + (c.rimHalfX - c.floorHalfX) * t, hz = c.floorHalfZ + (c.rimHalfZ - c.floorHalfZ) * t;
                const float x = p.x - (c.floor[0] + (c.rim[0] - c.floor[0]) * t), z = p.z - (c.floor[2] + (c.rim[2] - c.floor[2]) * t);
                const float l = std::sqrt(x * x + z * z), e = c.round ? l - l / std::fmax(1e-4f, std::sqrt(x * x / (hx * hx) + z * z / (hz * hz))) : std::fmax(std::fabs(x) - hx, std::fabs(z) - hz);
                if (l > 1e-3f) { out = std::fmax(out, e); }
            }
        }
        if (!std::strncmp(c.mesh, "bucket", 6) || !std::strcmp(c.mesh, "box_plastic") || out > 0.07f || leaks || under || blocked) {
            std::printf("%-22s %2d boxes: %d points inside blocked, %d of %d ways out open, %d gaps in the floor, corners %.0f mm outside the inner wall (wall %.0f mm)\n", c.mesh, n, blocked, leaks,
                        rays, under, out * 1e3f, c.wallM * 1e3f);
        }
        CHECK(blocked == 0 && leaks == 0);
        CHECK(out < 0.03f + std::fmax(c.wallM, 0.014f) + 0.05f * std::fmax(c.rimHalfX, c.rimHalfZ) + 0.5f * std::fmax(0.0f, c.rimHalfX - c.floorHalfX));   // a box does not taper: a flared wall is as wide below as above
        CHECK(under <= 48 * 2);   // a round floor of three plates: notches at its very edge, under the walls
        CHECK(Inside(c, inside(1.0f, 0.5f, 0.5f)) && !Inside(c, inside(1.0f, 1.3f, 0.5f)) && !Inside(c, { c.rim[0], c.rim[1] + 0.3f, c.rim[2] }) && Inside(c, { c.rim[0], c.rim[1] + 0.05f, c.rim[2] }));
    }
    // ---- N5: an open container keeps its walls and gets PROPS' boxes of what they lack. Buckets are as they were; nothing fills the hollow ----
    for (const Container& c : kContainers) {
        Box b[kMaxBoxes], own[kMaxBoxes];
        const Container* is = nullptr;
        const int n = Fit(c.mesh, c.floor[1] - 0.02f, b, &is);
        const Row* r = FindRow(c.mesh, true);
        if (!Opens(c)) { CHECK(is == nullptr && n == (r ? r->n : 0)); continue; }
        const int k = Boxes(c, c.floor[1] - 0.02f, own);
        bool same = true;
        for (int i = 0; i < k; ++i) { same = same && Len(Sub(own[i].c, b[i].c)) < 1e-6f; }
        CHECK(is == &c && n >= k && same);
        int blocked = 0, points = 0;
        for (int i = 0; i < 24; ++i) {
            for (float t = 0.10f; t <= 0.95f; t += 0.05f) {
                for (float q = 0.0f; q <= 0.70f; q += 0.14f) {
                    const float a = 2.0f * kPi * i / 24.0f, hx = c.floorHalfX + (c.rimHalfX - c.floorHalfX) * t, hz = c.floorHalfZ + (c.rimHalfZ - c.floorHalfZ) * t;
                    const V3 at = { c.floor[0] + (c.rim[0] - c.floor[0]) * t + std::cos(a) * q * hx, c.floor[1] + (c.rim[1] - c.floor[1]) * t, c.floor[2] + (c.rim[2] - c.floor[2]) * t + std::sin(a) * q * hz };
                    ++points;
                    blocked += OutOf(b, n, at) == 0.0f;
                }
            }
        }
        if (n > k) { std::printf("%-22s %2d boxes of its own + %d of PROPS': %d of %d points of the hollow blocked\n", c.mesh, k, n - k, blocked, points); }
        CHECK(blocked * 50 <= points);
        if (!std::strncmp(c.mesh, "bucket", 6)) { CHECK(n == 11); }
        if (!std::strncmp(c.mesh, "tools_box", 9) || !std::strcmp(c.mesh, "basket_d")) { CHECK(n > k); }   // the open lid, the arched handle
    }
    // ---- test 53: the limit ----
    {
        Pile p[40];
        for (int i = 0; i < 20; ++i) { p[i].n = 12; p[i].d = 3.0f + 0.1f * i; p[i].on = p[i].may = true; }   // 20 tyres: 240 boxes
        CHECK(BoxesOn(p, 20) == 240 && Plain(p, 20, 0, 0.0f) == -1);                    // as many as may be: nothing changes
        CHECK(Plain(p, 20, 12, 1.0f) == 19 && Plain(p, 20, 12, 4.0f) == -1);             // one more at the player's feet: the farthest gives way; one in their midst stays plain itself
        p[19].may = false;
        CHECK(Plain(p, 20, 12, 1.0f) == 18);                                             // held, worn, full, moving: never
        p[18].d = 2.0f;
        CHECK(Plain(p, 20, 12, 0.0f) == 17);                                             // within the hands' reach: never
        p[20].n = 36; p[20].d = 1.0f; p[20].on = true;                                   // a hand took a heap: over the limit, the farthest go until it is met
        int steps = 0;
        for (int k; (k = Plain(p, 21, 0, 0.0f)) >= 0 && steps < 40; ++steps) { p[k].on = false; }
        CHECK(steps == 3 && BoxesOn(p, 21) == 240 && p[20].on);
        Pile f[3];
        f[0].n = 12; f[0].d = 9.5f; f[1].n = 5; f[1].d = 20.0f; f[2].n = 12; f[2].d = 8.0f;
        for (Pile& x : f) { x.on = x.may = true; }
        CHECK(Plain(f, 3, 0, 0.0f) == 0);                                                // far off: back, but not for five boxes
        f[0].on = false;
        CHECK(Plain(f, 3, 0, 0.0f) == -1);
        // a crowd that comes and goes: never over the limit, and it settles
        Pile c[40];
        for (int i = 0; i < 40; ++i) { c[i].n = 12; c[i].d = 2.6f + 0.08f * i; c[i].may = true; }
        int changes = 0, late = 0;
        for (int t = 0; t < 400; ++t) {
            for (int i = 0; i < 40; ++i) {
                if (c[i].on) { continue; }
                if (BoxesOn(c, 40) + c[i].n > kMostBoxes) { const int k = Plain(c, 40, c[i].n, c[i].d); if (k < 0) { continue; } c[k].on = false; }
                c[i].on = true;
                ++changes;
                late += t > 100;
                break;
            }
            CHECK(BoxesOn(c, 40) <= kMostBoxes);
        }
        CHECK(BoxesOn(c, 40) == kMostBoxes && late == 0 && changes < 60);
        // two boxes
        const Box a = { { 0, 0, 0 }, {}, { 0.5f, 0.5f, 0.5f } };
        CHECK(Meet(a, { { 0.9f, 0, 0 }, {}, { 0.5f, 0.1f, 0.1f } }) && !Meet(a, { { 1.0f, 0, 0 }, {}, { 0.5f, 0.1f, 0.1f } }) && Meet(a, a));
        const Q turned = { 0.0f, 0.38268f, 0.0f, 0.92388f };   // 45 degrees: its corner reaches 0.71 m
        CHECK(Meet(a, { { 1.15f, 0, 0 }, turned, { 0.5f, 0.5f, 0.5f } }) && !Meet(a, { { 1.15f, 0, 1.15f }, turned, { 0.5f, 0.5f, 0.5f } }));
        // test 5 H1: how deep
        CHECK(std::fabs(Depth(a, { { 0.9f, 0, 0 }, {}, { 0.5f, 0.1f, 0.1f } }) - 0.1f) < 1e-4f);
        CHECK(Depth(a, { { 1.0f, 0, 0 }, {}, { 0.5f, 0.1f, 0.1f } }) == 0.0f && Depth(a, { { 3.0f, 2.0f, 0 }, {}, { 0.5f, 0.5f, 0.5f } }) == 0.0f);
        CHECK(std::fabs(Depth(a, { { 0, 0.95f, 0 }, {}, { 0.5f, 0.5f, 0.5f } }) - 0.05f) < 1e-4f);   // one stacked on the other, 5 cm in
        CHECK(std::fabs(Depth(a, { { 1.15f, 0, 0 }, turned, { 0.5f, 0.5f, 0.5f } }) - (0.5f + 0.70711f - 1.15f)) < 1e-3f);
        // a chair's plain box stood 2 cm in the table; its legs stand 5 cm in it: no. Its legs 2.5 cm: yes. In a hand: always.
        const Box leg[2] = { { { -0.2f, 0, 0 }, {}, { 0.03f, 0.4f, 0.03f } }, { { 0.2f, 0, 0 }, {}, { 0.03f, 0.4f, 0.03f } } };
        const Box table = { { 0.0f, 0.85f, 0.0f }, {}, { 0.6f, 0.5f, 0.6f } };
        CHECK(std::fabs(Deepest(leg, 2, &table, 1) - 0.05f) < 1e-4f);
        CHECK(!FitMay(0.05f, 0.02f, false) && FitMay(0.025f, 0.02f, false) && FitMay(0.05f, 0.02f, true) && FitMay(0.005f, 0.0f, false));
        // the first second: sideways and up held to 1 m/s, a fall left alone
        const V3 c1 = Calm({ 3.0f, -4.0f, 4.0f }), c2 = Calm({ 0.3f, 2.5f, 0.0f });
        CHECK(std::fabs(std::sqrt(c1.x * c1.x + c1.z * c1.z) - kCalmMps) < 1e-4f && c1.y == -4.0f && std::fabs(c1.x / c1.z - 0.75f) < 1e-4f);
        CHECK(c2.x == 0.3f && c2.y == kCalmMps);
        // test 6 H2: a school chair's plain box 261 mm in a table = a pile; 40 mm = not
        const Box chair = { { 0.0f, 0.45f, 0.0f }, {}, { 0.25f, 0.45f, 0.25f } };
        CHECK(Depth(chair, { { 0.0f, 0.45f + 0.9f - 0.261f, 0.0f }, {}, { 0.6f, 0.45f, 0.4f } }) >= kPileM);
        CHECK(Depth(chair, { { 0.0f, 0.45f + 0.9f - 0.04f, 0.0f }, {}, { 0.6f, 0.45f, 0.4f } }) < kPileM);
        // who woke it: nothing of the player's = kept (switch on); any of the player's = not kept; switch off = never kept
        WokeBy none;
        CHECK(PileKeeps(true, none) && !PileKeeps(false, none));
        WokeBy w1; w1.wrote = 2u; WokeBy w2; w2.held = true; WokeBy w3; w3.kicked = true; WokeBy w4; w4.playersThing = true; WokeBy w5; w5.stuck = true;
        CHECK(!PileKeeps(true, w1) && !PileKeeps(true, w2) && !PileKeeps(true, w3) && !PileKeeps(true, w4) && !PileKeeps(true, w5));
        // the push-out of one the player woke: 1.5 m/s sideways and up, a fall left alone
        const V3 o1 = PileOut({ 2.4f, 2.9f, -1.8f }), o2 = PileOut({ 0.5f, -3.0f, 0.0f });
        CHECK(std::fabs(std::sqrt(o1.x * o1.x + o1.z * o1.z) - kPileOutMps) < 1e-4f && o1.y == kPileOutMps && o2.x == 0.5f && o2.y == -3.0f);
        // buried: the lowest point of an upright box, of one turned 90 degrees about z, and how deep in the floor
        CHECK(std::fabs(Lowest(chair) - 0.0f) < 1e-5f);
        const Q onSide = { 0.0f, 0.0f, 0.70711f, 0.70711f };
        CHECK(std::fabs(Lowest({ { 0.0f, 0.25f, 0.0f }, onSide, { 0.25f, 0.45f, 0.25f } }) - 0.0f) < 1e-4f);
        CHECK(!Buried(chair, true, 0.0f) && !Buried(chair, true, 0.1f) && Buried(chair, true, 0.2f) && !Buried(chair, false, 0.5f));
        CHECK(std::fabs(UnderFloor({ { 0.0f, 0.1f, 0.0f }, {}, { 0.25f, 0.45f, 0.25f } }, 0.0f) - 0.35f) < 1e-5f);   // test 6: half of a chair in the floor
        CHECK(KeptTold(1) && KeptTold(3) && !KeptTold(4) && KeptTold(10) && !KeptTold(11) && KeptTold(20));
    }
    CHECK(opened >= 15 && Find("bucket_b.msh") && Find("BUCKET_A") && !Find("barrel_a.msh") && !Find(nullptr));
    CHECK(!Opens(*Find("park_trash_bin_b")) && !Opens(*Find("dlc_wl_stadium_crate_bottom")) && !Opens(*Find("shoping_cart_b")));
    {   // a zombie's head (a ball of 0.12 m) goes into a bucket down to the floor
        const Container& c = *Find("bucket_b");
        CHECK(c.floorHalfX > 0.12f && c.rim[1] - c.floor[1] > 0.24f);
    }
    std::printf("propopen_logic: %d containers open, %d checks, %d failed\n", opened, g_n, g_fail);
    return g_fail ? 1 : 0;
}

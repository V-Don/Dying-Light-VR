// batmagnet_logic_test.cpp - batmagnet_logic.h: batting a tossed grenade.
#include "../ovr2xr/batmagnet_logic.h"
#include "../ovr2xr/weaponphys_logic.h"
#include "../ovr2xr/weaponphys_table.inc"
#include "../ovr2xr/wield_logic.h"
#include "../ovr2xr/throwaim_logic.h"
#include <cstdio>
#include <string>
using namespace batmag;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// A level swing from the right to the left, a weapon 0.8 m long, past a thing that falls; hz = updates a second. Returns the hits; *at = how far off the first.
static int Swing(float missUp, float mps, float hz, float* at)
{
    const float dt = 1.0f / hz, w = mps / 1.2f;      // the tip is 1.2 m from the shoulder
    V3 p = { 0.0f, 1.3f + missUp, -1.0f }, v = { 0, -1.0f, 0 };
    Line was{};
    bool have = false;
    int hits = 0;
    float a = -1.2f;
    for (int i = 0; i < 400 && a < 1.2f; ++i) {
        a += w * dt;
        const V3 dir = { -std::sin(a), 0.0f, -std::cos(a) };
        const Line now = { Add({ 0, 1.3f, 0 }, Mul(dir, 0.4f)), Add({ 0, 1.3f, 0 }, Mul(dir, 1.2f)) };
        const V3 p1 = { p.x, p.y, p.z };             // hangs still: the swing's own miss is what is tested
        Near n;
        if (have && !hits && Meets(was, now, p, p1, 0.15f, &n)) { ++hits; *at = n.d; }
        was = now;
        have = true;
    }
    (void)v;
    return hits;
}
int main()
{
    float at = 0.0f;
    for (const float hz : { 45.0f, 72.0f, 90.0f, 120.0f }) {
        for (const float mps : { 3.0f, 8.0f, 15.0f }) {
            CHECK(Swing(0.0f, mps, hz, &at) == 1 && at < 0.15f);
            CHECK(Swing(0.30f, mps, hz, &at) == 1 && at < 0.36f);      // a clear miss for the eye's ruler, a hit for the player
            CHECK(Swing(-0.35f, mps, hz, &at) == 1);
            CHECK(Swing(0.60f, mps, hz, &at) == 0);                    // a real miss stays one
        }
    }
    {   // not yet at its nearest: it waits; then it has passed: the hit
        Near n;
        const V3 p = { 0, 1.3f, 0 };
        const Line a = { { 0.6f, 1.6f, 0.4f }, { 0.6f, 1.6f, -0.4f } }, b = { { 0.2f, 1.6f, 0.4f }, { 0.2f, 1.6f, -0.4f } }, c = { { -0.2f, 1.6f, 0.4f }, { -0.2f, 1.6f, -0.4f } };
        CHECK(!Meets(a, b, p, p, 0.15f, &n) && n.d < kReachM);
        CHECK(Meets(b, c, p, p, 0.15f, &n) && std::fabs(n.d - 0.30f) < 0.01f && std::fabs(n.t - 0.5f) < 0.01f);
    }
    CHECK(Tossed({ 0.5f, 0.0f, 0.5f }) && Tossed({ 0, -6.0f, 0 }) && !Tossed({ 0, 3.0f, 0 }) && !Tossed({ 8.0f, 0, 0 }));
    CHECK(Forward({ -5, 0, 0 }, { 0, 0, -1 }) && Forward({ 0, -5, -1 }, { 0, 0, -1 }) && !Forward({ 0, 0, 5 }, { 0, 0, -1 }));   // across, down, drawn back
    CHECK(Leaves(3.0f) == kLeaveMps && Leaves(10.0f) == 16.0f && Leaves(30.0f) == kMostMps);
    // the families by the catalogue itself: every name here is one of its own, and what cuts thin or shoots is out
    int bats = 0, melee = 0;
    for (const auto& b : kWpBodies) {
        const bool is = Bats(b.family);
        bats += is;
        melee += b.cls == ::dlvr::weaponphys::kClsMelee;
        if (is) { CHECK(b.cls == ::dlvr::weaponphys::kClsMelee); }
        const std::string f = b.family;
        if (f.find("knife") != std::string::npos || f.find("sword") != std::string::npos || f.find("machete") != std::string::npos || f == "sickle" || f == "cleaver") { CHECK(!is); }
        if (f.find("bat_") == 0 || f.find("axe") == 0 || f.find("shovel") == 0 || f.find("sledge") == 0) { CHECK(is); }
    }
    CHECK(bats > 60 && bats < melee && !Bats(nullptr) && !Bats("") && !Bats("?"));
    {   // BT1: props. The light ones as a grenade, about 9 m/s at 5 kg; heavier never faster; a heavier weapon never slower
        CHECK(PropLeaves(3.0f, 0.3f, 1.0f) > 13.0f && PropLeaves(3.0f, 0.3f, 1.0f) <= 14.0f && PropLeaves(20.0f, 0.1f, 1.0f) > 19.0f && PropLeaves(20.0f, 0.1f, 1.0f) <= kMostMps);
        CHECK(std::fabs(PropLeaves(6.0f, 5.0f, 1.0f) - 9.0f) < 0.3f && PropLeaves(30.0f, 5.0f, 3.2f) <= 11.0f);
        for (float c = 3.0f; c < 25.0f; c += 1.0f) {
            for (float kg = 0.1f; kg < 5.0f; kg += 0.1f) {
                CHECK(PropLeaves(c, kg + 0.1f, 1.0f) <= PropLeaves(c, kg, 1.0f) && PropLeaves(c, kg, 3.0f) >= PropLeaves(c, kg, 1.0f) && PropLeaves(c + 1.0f, kg, 1.0f) >= PropLeaves(c, kg, 1.0f));
            }
        }
        // the fan: the look first, never further to a side before nearer, and what the aim rule can reach through it at each speed
        float yaw = 1.0f, loft = 0.0f, last = 0.0f;
        int n = 0;
        for (; Fan(n, &yaw, &loft); ++n) { CHECK((n || (yaw == 0.0f && loft == kLoftDeg)) && std::fabs(yaw) >= last); last = std::fabs(yaw); }
        CHECK(n == 15 && !Fan(-1, &yaw, &loft));
        const V3 w = Way({ 0.0f, 0.3f, -2.0f }, 0.0f, kLoftDeg, 10.0f);
        CHECK(std::fabs(Len(w) - 10.0f) < 0.01f && w.z < -9.8f && w.y > 1.3f && std::fabs(w.x) < 1e-4f && Len(Way({ 0, 1, 0 }, 0, 0, 9)) == 0.0f);
        int reached = 0, asked = 0;
        for (const float mps : { 9.0f, 11.0f, 14.0f, 20.0f }) {
            for (float side = -28.0f; side <= 28.0f; side += 4.0f) {
                for (float m = 2.0f; m <= 0.85f * mps * mps / 9.81f && m <= 20.0f; m += 1.0f) {
                    const V3 way = Way({ 0, 0, -1 }, side, 0.0f, m), from = { 0, 1.3f, 0 };
                    const throwaim::Target t = { { way.x, 1.2f, way.z }, {} };
                    bool on = false;
                    for (int i = 0; !on && Fan(i, &yaw, &loft); ++i) { on = throwaim::Help(from, Way({ 0, 0, -1 }, yaw, loft, mps), &t, 1).i == 0; }
                    ++asked;
                    reached += on;
                }
            }
        }
        std::printf("BT1: the fan reaches %d of %d places within 28 degrees of the look\n", reached, asked);
        CHECK(reached >= asked * 95 / 100);
    }
    {   // BT2: the throwables of the armory's list by the ItemType the game's own scripts give them (Data0.pak, inventory*.scr) and the numbers the logs show
        struct Row { const char* item; int type; uintptr_t live; };        // live = the class it flies as when it is lit or thrown; 0 = a dropped item, always
        static const Row k[] = {
            { "throwable_decoy", 25, 0x178D800 }, { "throwable_bleedingdecoy", 25, 0x178D800 }, { "throwable_decoypoison", 25, 0x178D800 }, { "throwable_explosivedecoy", 25, 0x178D800 },
            { "throwable_kurtbomb", 25, 0x178D800 }, { "throwable_dynamite", 26, 0x1793AC0 }, { "throwable_explosivegrenade", 26, 0x1793AC0 }, { "throwable_bleedinggrenade", 26, 0x1793AC0 },
            { "throwable_poisongrenade", 26, 0x1793AC0 }, { "throwable_freezebomb", 26, 0x1793AC0 }, { "throwable_flashbang", 26, 0x1793AC0 }, { "throwable_hrgrenade_electric", 26, 0x1793AC0 },
            { "throwable_control_the_horde", 26, 0x1793AC0 }, { "throwable_water", 26, 0x1793AC0 }, { "throwable_fuel", 26, 0x1793AC0 }, { "throwable_watermelon", 26, 0x1793AC0 },
            { "throwable_molotov", 28, 0x17971D8 }, { "throwable_shurikenagen", 40, 0 }, { "throwable_burningshuriken", 40, 0 }, { "throwable_throwingaxeagen", 40, 0 },
            { "throwable_throwingknifeagen", 40, 0 }, { "throwable_hrthrowingknife", 40, 0 }, { "melee_throwingstar", 40, 0 } };
        for (const Row& r : k) {
            const LiveClass c = r.live ? LiveClassOf(r.live) : LiveClass::World;
            if (!dlvr::wield::LeftThrowable(r.type) || c == LiveClass::No) { ++g_fail; std::printf("FAIL: the bat does not take %s\n", r.item); }
        }
        CHECK(LiveClassOf(0x153F4E0) == LiveClass::World && LiveClassOf(0x178D800) == LiveClass::Firecracker);
        CHECK(LiveClassOf(0x178D218) == LiveClass::No && LiveClassOf(0x179A968) == LiveClass::No && LiveClassOf(0) == LiveClass::No);   // enemies' spit
    }
    CHECK(SayOf(21, false, false) == Say::NoBat && SayOf(18, false, false) == Say::NoBat && SayOf(35, false, false) == Say::NoBat);   // guns, a bow
    CHECK(SayOf(16, false, false) == Say::NoTip && SayOf(11, false, true) == Say::NoTip && SayOf(16, true, true) == Say::Bat && SayOf(12, true, false) == Say::NoBat);
    std::printf(g_fail ? "batmagnet_logic_test: %d FAILED\n" : "batmagnet_logic_test: all passed (%d of %d melee bodies bat)\n", g_fail ? g_fail : bats, melee);
    return g_fail ? 1 : 0;
}

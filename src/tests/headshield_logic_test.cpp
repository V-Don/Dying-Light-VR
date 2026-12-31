// headshield_logic_test.cpp - round 25: what a bucket on a head stops, what goes through it, what pins it.
#include "../ovr2xr/headshield_logic.h"
#include "../ovr2xr/propsound_pick.h"
#include <cstdio>
#include <initializer_list>

using namespace headshield;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    // ---- the guns: names out of the game's own inventory scripts ----
    for (const char* n : { "firearm_pistolbgen", "ZZZZZ_Firearm_SubmachineA", "Rust_SubmachineGun", "Pistol_VanCrane", "Firearm_ToyGun", "Firearm_SubmachineA_SpecialAgent" }) { CHECK(GunOf(18, n) == Gun::Small); }
    for (const char* n : { "ZZZZZ_Firearm_RevolverQuickshooter", "zzzzz_firearm_revolversixshooter", "Firearm_Revolver_Anniversary10", "Firearm_Gaas_Revolver" }) { CHECK(GunOf(18, n) == Gun::Through); }
    CHECK(GunOf(18, nullptr) == Gun::Small && GunOf(18, "") == Gun::Small && GunOf(20, "x") == Gun::Small);
    for (int t : { 19, 21, 22, 23, 24, 32, 34, 35, 37 }) { CHECK(GunOf(t, "x") == Gun::Through); }
    for (int t : { -1, 0, 10, 12, 17, 26, 40, 117 }) { CHECK(GunOf(t, "revolver") == Gun::None); }

    // ---- the ray flag ----
    const float none[2] = { 0, 0 }, right[2] = { 1, 0 }, left[2] = { 0, 1 };
    {
        Ray r;
        const Gun hands[2] = { Gun::None, Gun::None }, pistol[2] = { Gun::Small, Gun::None }, rifle[2] = { Gun::Through, Gun::None };
        CHECK(r.Update(hands, none, 1000) && r.shot == Gun::None);
        CHECK(r.Update(pistol, right, 1010) && r.shot == Gun::Small);
        CHECK(!r.Update(rifle, none, 1020) && r.shot == Gun::Through);         // before the first shot
        CHECK(!r.Update(hands, none, 1100) && r.shot == Gun::Through);         // the bow is away, the arrow still flies
        CHECK(!r.Update(pistol, right, 1200) && r.shot == Gun::Small);         // the ray passes yet, the shot is a small one: Judge stops it
        CHECK(r.Update(pistol, none, 1020 + kFlightMs));
    }
    {
        Ray r;                                                                  // one of each: the trigger pulled last
        const Gun both[2] = { Gun::Small, Gun::Through };
        CHECK(r.Update(both, none, 1000));
        CHECK(!r.Update(both, left, 1010) && !r.Update(both, none, 1020));
        CHECK(!r.Update(both, right, 1030) && r.shot == Gun::Small);
        CHECK(r.Update(both, right, 1020 + kFlightMs + 1));
    }

    // ---- what a hit does ----
    CHECK(Judge(kBullet, true, false, true, Gun::Small) == Do::Stop);
    CHECK(Judge(kBullet, true, false, true, Gun::Through) == Do::Pass && Judge(kBullet, true, false, true, Gun::None) == Do::Pass);
    CHECK(Judge(kBullet, false, false, true, Gun::Small) == Do::Pass);          // the body
    CHECK(Judge(kBullet, true, false, false, Gun::Small) == Do::Pass);          // from below, under the rim
    CHECK(Judge(kArrow, true, false, true, Gun::Through) == Do::Pin && Judge(kArrow, true, false, true, Gun::Small) == Do::Pin);
    CHECK(Judge(kArrow, false, false, true, Gun::Through) == Do::Pass && Judge(kArrow, true, false, false, Gun::Through) == Do::Pass);
    for (int t : { 1, 12, 13, 14, 15, 18, 35 }) {
        CHECK(Judge(t, true, false, false, Gun::None) == Do::Soft && Judge(t, false, true, false, Gun::None) == Do::Soft && Judge(t, false, false, true, Gun::Small) == Do::Pass);
    }
    for (int t : { 0, 3, 5, 6, 7, 8, 11, 20, 27, 28, 29, 34, 43 }) { CHECK(Judge(t, true, true, true, Gun::Small) == Do::Pass); }   // blasts, fire, poison, a car: as ever
    CHECK(kShare > 0.0f && kShare <= 0.25f);
    CHECK(Pushes(7.0f, 1.0f) && Pushes(5.0f, 1.34f) && !Pushes(2.0f, 1.0f) && !Pushes(NAN, 1.0f));

    // ---- the pin ----
    {
        PinWait p;
        CHECK(!p.Due(1000));
        p.Arrow(1000);
        p.Arrow(1100);
        CHECK(!p.Due(1000 + kPinWaitMs - 1) && p.Due(1000 + kPinWaitMs) && !p.Due(5000));
        p.Arrow(2000);
        p.Blast();
        CHECK(!p.Due(3000));
    }
    {
        Once o;
        CHECK(o.Take(1000) && !o.Take(1000 + kOneBlowMs - 1) && o.Take(1000 + kOneBlowMs));
    }
    CHECK(IsHead("head") && IsHead("Head_end") && !IsHead("neck1") && !IsHead("spine3") && !IsHead(nullptr) && !IsHead(""));

    // ---- the line of a shot, whichever way the record says it ----
    const float at[3] = { 0, 1.6f, 5 }, me[3] = { 0, 0, 0 }, way[3] = { 0, 0, 2 }, back[3] = { 0, 0, -1 }, zero[3] = {};
    float a[3], b[3], c[3], d[3];
    CHECK(ShotLine(at, way, me, a, b) && std::fabs(a[2] - 3.5f) < 1e-4f && std::fabs(b[2] - 5.25f) < 1e-4f && std::fabs(a[1] - 1.6f) < 1e-4f);
    CHECK(ShotLine(at, back, me, c, d) && std::fabs(c[2] - a[2]) < 1e-4f && std::fabs(d[2] - b[2]) < 1e-4f);
    const float bad[3] = { NAN, 0, 0 };
    CHECK(!ShotLine(at, zero, me, a, b) && !ShotLine(at, bad, me, a, b) && !ShotLine(bad, way, me, a, b));

    // ---- the sounds: our numbers are propsound's ----
    CHECK(kByMetal == propsound::kByMetal && kByWood == propsound::kByWood && kByBlade == propsound::kByBlade && kByFist == propsound::kByFist);
    CHECK(StrikerOf(17, false, false) == kByMetal && StrikerOf(-1, false, false) == kByMetal && StrikerOf(12, false, false) == kByWood && StrikerOf(13, false, false) == kByWood);
    CHECK(StrikerOf(17, true, false) == kByBlade && StrikerOf(17, true, true) == kByFist);

    std::printf("headshield: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

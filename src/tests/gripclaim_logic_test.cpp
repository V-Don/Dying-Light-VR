// gripclaim_logic.h: one owner per grip press - hold first, then the nearest place (a weapon counts 4 cm nearer), then a fallback.
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../ovr2xr/gripclaim_logic.h"
#include "../ovr2xr/handpass_logic.h"
#include "../ovr2xr/heavyprop_logic.h"
#include "../ovr2xr/weaponholster_logic.h"
static int g_n = 0, g_fail = 0;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_fail; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)
using namespace gripclaim;
static Claim P(int who, float m) { Claim c; c.who = who; c.kind = Kind::Place; c.m = m; return c; }
static Claim H(int who) { Claim c; c.who = who; c.kind = Kind::Hold; return c; }
static Claim F(int who) { Claim c; c.who = who; c.kind = Kind::Fallback; return c; }
int main()
{
    // nobody
    CHECK(Decide(nullptr, 0) == -1);
    { const Claim c[] = { P(kVest, -1.0f) }; CHECK(Decide(c, 1) == -1 && !Contested(c, 1)); }
    // one claimant: it
    { const Claim c[] = { P(kPouch, 0.10f) }; CHECK(Decide(c, 1) == 0 && !Contested(c, 1)); }
    // a hold keeps the hand whatever is nearer; two holds: Who order
    { const Claim c[] = { P(kVest, 0.01f), H(kReload), P(kHandPass, 0.0f) }; CHECK(Decide(c, 3) == 1); }
    { const Claim c[] = { H(kLoot), H(kReload) }; CHECK(Decide(c, 2) == 1); }
    // place vs weapon: the place needs to be 4 cm nearer (HP3) - the same answer as handpass::KeepsPress for every pair
    for (int w = 0; w <= 40; ++w) {
        for (int s = 0; s <= 40; ++s) {
            const float wm = w * 0.01f, sm = s * 0.01f;
            for (int place : { kVest, kWeaponSlot, kSatchel, kPouch, kChest }) {
                const Claim c[] = { P(place, sm), P(kHandPass, wm) };
                const bool weaponWins = Decide(c, 2) == 1;
                CHECK(weaponWins == handpass::KeepsPress(wm, sm));
            }
        }
    }
    { const Claim c[] = { P(kHandPass, 0.08f), P(kPouch, 0.04f) }; CHECK(Decide(c, 2) == 0); }    // exactly 4 cm nearer, either order: the weapon's
    { const Claim c[] = { P(kPouch, 0.04f), P(kHandPass, 0.08f) }; CHECK(Decide(c, 2) == 1); }
    { const Claim c[] = { P(kPouch, 0.05f), P(kHandPass, 0.08f) }; CHECK(Decide(c, 2) == 1); }    // 3 cm nearer: still the weapon's
    { const Claim c[] = { P(kPouch, 0.03f), P(kHandPass, 0.08f) }; CHECK(Decide(c, 2) == 0); }    // 5 cm nearer: the pouch's
    // two places: the nearer; equal: Who order
    { const Claim c[] = { P(kPouch, 0.08f), P(kVest, 0.10f) }; CHECK(Decide(c, 2) == 0); }
    { const Claim c[] = { P(kPouch, 0.08f), P(kVest, 0.08f) }; CHECK(Decide(c, 2) == 1); }
    // two weapons: both biased, the nearer
    { const Claim c[] = { P(kRegrip, 0.06f), P(kHandPass, 0.05f) }; CHECK(Decide(c, 2) == 1); }
    // a fallback only when nothing with a distance claims
    { const Claim c[] = { F(kLoot), P(kPouch, 0.12f) }; CHECK(Decide(c, 2) == 1); }
    { const Claim c[] = { F(kClimb), F(kLoot), P(kVest, -1.0f) }; CHECK(Decide(c, 3) == 1 && Contested(c, 3)); }
    // NaN is not a distance
    { const Claim c[] = { P(kPouch, NAN), P(kVest, 0.2f) }; CHECK(Decide(c, 2) == 1 && !Contested(c, 2)); }
    // the line
    {
        const Claim c[] = { P(kPouch, 0.12f), P(kHandPass, 0.05f), P(kVest, -1.0f), H(kReload) };
        char s[256];
        const int k = Line(c, 4, 1, s, sizeof(s));
        CHECK(k > 0 && std::strcmp(s, "the weapon in the other hand (0.050 m) WINS | the ammo pouch (0.120 m), the reload (hold) lose") == 0);
        char t[16];
        CHECK(Line(c, 4, 1, t, sizeof(t)) == 15 && std::strlen(t) == 15);   // cut, never past the end
        const Claim two[] = { P(kPouch, 0.03f), P(kHandPass, 0.08f) };
        CHECK(Line(two, 2, 0, s, sizeof(s)) > 0 && std::strcmp(s, "the ammo pouch (0.030 m) WINS | the weapon in the other hand (0.080 m) loses") == 0);
        Claim lab = P(kWeaponSlot, 0.05f);
        lab.label = "the chest pistol";
        const Claim named[] = { lab, P(kHandPass, 0.06f) };
        CHECK(Line(named, 2, 1, s, sizeof(s)) > 0 && std::strcmp(s, "the weapon in the other hand (0.060 m) WINS | the chest pistol (0.050 m) loses") == 0);
        const Claim one[] = { P(kVest, 0.02f) };
        CHECK(Line(one, 1, 0, s, sizeof(s)) > 0 && std::strcmp(s, "the vest slot (0.020 m) WINS") == 0);
    }
    // the memo: decided at the edge, kept for the press, cleared at the release
    {
        PressMemo m;
        int asked = 0;
        CHECK(!m.Step(false, false, [&] { ++asked; return true; }));
        CHECK(m.Step(true, true, [&] { ++asked; return true; }) && asked == 1);
        CHECK(m.Step(true, false, [&] { ++asked; return false; }) && asked == 1);   // same press: the edge's answer
        CHECK(!m.Step(false, false, [&] { ++asked; return true; }) && asked == 1);
        CHECK(!m.Step(true, true, [&] { ++asked; return false; }) && asked == 2);
        PressMemo late;   // first seen mid-press (the hand came into the zone with the grip held): decided then
        CHECK(late.Step(true, false, [&] { ++asked; return true; }) && asked == 3);
    }
    // WT3: a prop never has the press of a place on the body, however near it is, in either order; a weapon, a lid, a door and a hold beat it by the old rules
    for (int place : { kEdit, kVest, kWeaponSlot, kSatchel, kPouch, kChest }) {
        CHECK(OnBody(place));
        for (int pm = 0; pm <= 30; ++pm) {
            for (int sm = 0; sm <= 30; ++sm) {
                const Claim a[] = { P(place, sm * 0.01f), P(kProp, pm * 0.01f) }, b[] = { P(kProp, pm * 0.01f), P(place, sm * 0.01f) };
                CHECK(Decide(a, 2) == 0 && Decide(b, 2) == 1);
            }
        }
    }
    CHECK(!OnBody(kProp) && !OnBody(kHandPass) && !OnBody(kDoor));
    { const Claim c[] = { P(kProp, 0.02f), P(kDoor, 0.05f) }; CHECK(Decide(c, 2) == 0); }
    { const Claim c[] = { P(kWeaponSlot, -1.0f), P(kProp, 0.05f) }; CHECK(Decide(c, 2) == 1); }   // no slot under the hand: the prop's
    {   // the whole press as the pad poll runs it: slots first (PickForPress), what they take is "owned", and an owned press never becomes a prop's
        const float r[4] = { 0.20f, 0.20f, 0.15f, 0.15f };
        const bool full[4] = { true, true, true, true }, none[4] = {};
        for (int cm = 0; cm <= 30; ++cm) {
            const float d = cm * 0.01f, d2[4] = { 1e9f, d * d, 1e9f, 1e9f };
            const bool slot = dlvr::weaponholster::PickForPress(d2, r, full, false, 4).slot >= 0;
            CHECK(slot == (d <= 0.20f + dlvr::weaponholster::kPressSlackM));
            heavy::LatePress p;
            bool prop = false;
            for (int i = 0; i < 100; ++i) { prop = heavy::PressNow(p, true, slot, 1000 + 11 * i) || prop; }   // held for a second, a prop under the palm
            CHECK(prop == !slot);
        }
        const float d2[4] = { 1e9f, 0.22f * 0.22f, 1e9f, 1e9f };
        CHECK(dlvr::weaponholster::PickForPress(d2, r, none, false, 4).slot < 0);   // an empty slot a little too far is nobody's: the prop gets it
        // one hand on a prop, the other draws: each hand has its own press
        heavy::LatePress h[2];
        CHECK(heavy::PressNow(h[0], true, false, 1000) && !heavy::PressNow(h[1], true, true, 1011) && !heavy::PressNow(h[0], true, false, 1011));
    }
    {   // WT4: every distance from a full slot of 0.20 m, with and without a glove lock; the press of V1.3 12:27:18 lies at 0.228 m
        using namespace dlvr::weaponholster;
        const float r[1] = { 0.20f };
        const bool full[1] = { true };
        for (int mm = 0; mm <= 300; ++mm) {
            if (mm == 200 || mm == 260) { continue; }   // the edges themselves: rounding
            const float d = mm * 0.001f, d2[1] = { d * d };
            const PressPick p = PickForPress(d2, r, full, false, 1);
            const bool plain = p.slot >= 0 && !p.reach;
            for (int lock = 0; lock < 2; ++lock) {
                const PressOf want = mm < 200 ? PressOf::Slot : lock ? PressOf::Glove : mm < 260 ? PressOf::Slot : PressOf::OldZone;
                CHECK(WhoseGrip(plain, p.reach, lock != 0, false) == want);
            }
            CHECK(WhoseGrip(plain, p.reach, true, true) != PressOf::Glove);
        }
        const float d2[1] = { 0.228f * 0.228f };
        const PressPick p = PickForPress(d2, r, full, false, 1);
        CHECK(p.reach && WhoseGrip(false, p.reach, true, false) == PressOf::Glove && WhoseGrip(false, p.reach, false, false) == PressOf::Slot);
    }
    for (int i = 0; i < kWhoCount; ++i) { CHECK(std::strcmp(Name(i), "?") != 0); }
    CHECK(std::strcmp(Name(kWhoCount), "?") == 0 && std::strcmp(Name(-1), "?") == 0);
    std::printf("gripclaim_logic_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

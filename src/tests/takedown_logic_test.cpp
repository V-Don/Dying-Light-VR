// takedown_logic_test.cpp - H: which grip is an arm round it, which stab kills.
#include "../ovr2xr/takedown_logic.h"
#include <cstdio>

using namespace takedown;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static int Whys()
{
    using namespace takedown;
    int bad = 0;
    const auto is = [&](const Facts& f, Why w, int line) { if (WhyNot(f) != w) { ++bad; std::printf("FAIL line %d: %s\n", line, WhyName(WhyNot(f))); } };
    Facts ok;   // a zombie seen from behind, all of the game's test passed
    ok.enemy = 1; ok.dead = 0; ok.skill = 1; ok.human = 0; ok.humanSkill = 0; ok.state = -1; ok.busy = 0; ok.wait = 0.0f; ok.side = 4; ok.deg = 20.0f; ok.game = 1; ok.alarm = 0;
    is(ok, Why::Open, __LINE__);
    Facts f = ok; f.alarm = 3; is(f, Why::Noticed, __LINE__);
    f.blindS = 6.0f; is(f, Why::Open, __LINE__);            // a bucket on for 6 s
    f = ok; f.game = 0; is(f, Why::Kind, __LINE__);         // nothing we can read refuses it
    f.deg = 120.0f; is(f, Why::NotBehind, __LINE__);
    f.side = 5; is(f, Why::Side, __LINE__);
    f.wait = 2.0f; is(f, Why::Wait, __LINE__);
    f.busy = 1; is(f, Why::PlayerBusy, __LINE__);
    f.state = 9; is(f, Why::State, __LINE__);
    f.human = 1; is(f, Why::NoHumanSkill, __LINE__);
    f.skill = 0; is(f, Why::NoSkill, __LINE__);             // the first thing the game asks
    f.dead = 1; is(f, Why::Dead, __LINE__);
    f.enemy = 0; is(f, Why::NotEnemy, __LINE__);
    f = ok; f.game = 0; f.state = 6; is(f, Why::Kind, __LINE__);
    Facts none; is(none, Why::Kind, __LINE__);              // nothing readable: nothing blamed by name
    return bad;
}

int main()
{
    if (Whys()) { return 1; }
    CHECK(!ArmAround(0) && ArmAround(1) && ArmAround(2) && ArmAround(3) && ArmAround(4) && ArmAround(5) && !ArmAround(6) && !ArmAround(9) && !ArmAround(12) && !ArmAround(-1));
    CHECK(Vital("spine2") && Vital("Spine3") && Vital("neck1") && Vital("HEAD") && Vital("l_clavicle"));
    CHECK(!Vital("l_thigh") && !Vital("r_forearm") && !Vital("pelvis") && !Vital("") && !Vital(nullptr));
    CHECK(Judge(true, false, true) == Stab::Kill);
    CHECK(Judge(false, false, true) == Stab::NotHeld && Judge(true, true, true) == Stab::SameHand && Judge(true, false, false) == Stab::NotVital);
    // round 23, B
    Ask a;
    CHECK(Decide(a) == Can::None);
    a.enemy = true; a.dead = false;
    CHECK(Decide(a) == Can::None);
    a.gameSaysTake = true;
    CHECK(Decide(a) == Can::Assassinate);
    a.enemy = false;
    CHECK(Decide(a) == Can::None);                                                  // a friend never, whatever the rest says
    a.enemy = true; a.dead = true;
    CHECK(Decide(a) == Can::None);
    a.dead = false; a.gameSaysTake = false;
    for (int i = 0; i < 8; ++i) {   // EX1: stunned, of a kind that can be, with the skill
        a.stunned = i & 1; a.frontKind = i & 2; a.frontSkill = i & 4;
        CHECK((Decide(a) == Can::Execute) == (i == 7));
    }
    a.stunned = false; a.frontSkill = false; a.parried = true; a.frontKind = true;   // PE1: a parry needs neither the stun nor the skill
    CHECK(Decide(a) == Can::Execute);
    a.frontKind = false;
    CHECK(Decide(a) == Can::None);
    a.stunned = true; a.frontKind = true; a.frontSkill = true; a.parried = false;
    CHECK(!ParryOpen(5000, 0) && ParryOpen(5000, 5000) && ParryOpen(9000, 5000) && !ParryOpen(9001, 5000));
    a.gameSaysTake = true;
    CHECK(Decide(a) == Can::Assassinate);
    a.gameSaysTake = false; a.enemy = false;
    CHECK(Decide(a) == Can::None);
    // TK1
    CHECK(!Aware(0, -1.0f) && !Aware(1, -1.0f) && !Aware(2, -1.0f) && Aware(3, -1.0f) && !Aware(-1, -1.0f));
    CHECK(Aware(3, 0.0f) && Aware(3, 4.9f) && !Aware(3, 5.0f) && !Aware(2, 0.0f));
    CHECK(Stands(1000, 1000) && Stands(1350, 1000) && !Stands(1351, 1000) && !Stands(5, 0) && !Stands(900, 1000));
    CHECK(Latched(Can::None, Can::Assassinate, 3000, 1000) == Can::Assassinate && Latched(Can::None, Can::Assassinate, 3001, 1000) == Can::None);
    CHECK(Latched(Can::None, Can::Execute, 2000, 1000) == Can::Execute && Latched(Can::None, Can::Execute, 2001, 1000) == Can::None);
    CHECK(Latched(Can::Execute, Can::Assassinate, 1100, 1000) == Can::Execute && Latched(Can::None, Can::None, 1100, 1000) == Can::None && Latched(Can::None, Can::Execute, 5, 0) == Can::None);
    CHECK(KillDamage(-1.0f) == kDamage && KillDamage(200.0f) == kDamage && KillDamage(10000.0f) == 40000.0f);
    std::printf("takedown_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

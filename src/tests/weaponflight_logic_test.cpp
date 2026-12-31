// weaponflight_logic_test.cpp - F2: how long a flight lasts, the sweep between two updates, the mass behind a blow of a free thing, how it comes off.
#include "../ovr2xr/weaponflight_logic.h"
#include "../ovr2xr/physdmg_logic.h"
#include <cstdio>
#include <initializer_list>
using namespace wflight;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void Pose(float z, float turn, float H[12])   // at z, turned about x by `turn`
{
    const float c = std::cos(turn), s = std::sin(turn);
    const float m[12] = { 1, 0, 0, 0, 0, c, -s, 1.5f, 0, s, c, z };
    for (int i = 0; i < 12; ++i) { H[i] = m[i]; }
}

int main()
{
    // a toss up of 6 m/s is slow at its top and still flies; one that lies still ends; 4 s are the most
    {
        Life l; l.at = 1000;
        bool ended = false;
        for (int ms = 0; ms < 1300; ms += 11) { ended = ended || LifeStep(l, std::fabs(6.0f - 9.81f * ms / 1000.0f), 1000 + ms) != End::No; }
        CHECK(!ended);
        Life r; r.at = 1000;
        int at = 0;
        for (int ms = 0; ms < 3000 && !at; ms += 11) { if (LifeStep(r, 0.1f, 1000 + ms) == End::Slow) { at = ms; } }
        CHECK(at > 900 && at < 1100);                                  // the grace, then 0.7 s
        Life o; o.at = 1000;
        CHECK(LifeStep(o, 10.0f, 5000) == End::No && LifeStep(o, 10.0f, 5001) == End::Old);
    }
    // swept: at 20 m/s and at 30 and 120 updates a second nothing thicker than a step is jumped over
    for (float hz : { 30.0f, 72.0f, 120.0f }) {
        float A[12], B[12], H[12];
        Pose(0.0f, 0.0f, A);
        Pose(-20.0f / hz, 18.0f / hz, B);                              // and it spins at 18 rad/s
        const int n = Steps(A, B, 0.6f);
        const float tip[3] = { 0, 0.6f, 0 };
        float was[3], now[3], most = 0.0f;
        At(A, tip, was);
        for (int i = 1; i <= n; ++i) {
            Mix(A, B, static_cast<float>(i) / n, H);
            At(H, tip, now);
            const float d[3] = { now[0] - was[0], now[1] - was[1], now[2] - was[2] };
            most = std::fmax(most, Len(d));
            for (int k = 0; k < 3; ++k) { was[k] = now[k]; }
            for (int c = 0; c < 3; ++c) { CHECK(std::fabs(H[c] * H[c] + H[4 + c] * H[4 + c] + H[8 + c] * H[8 + c] - 1.0f) < 1e-4f); }
        }
        std::printf("%3.0f Hz: %d steps, the tip at most %.3f m a step\n", hz, n, most);
        CHECK(most < 0.065f);
        At(B, tip, now);
        CHECK(std::fabs(now[2] - was[2]) < 1e-5f);                     // it ends where it is
    }
    // the speed of a point: the middle's, and the turn's
    {
        float A[12], B[12], v[3];
        const float dt = 0.011f, mid[3] = { 0, 0.2f, 0 }, vel[3] = { 0, 0, -10.0f }, tip[3] = { 0, 0.7f, 0 };
        Pose(0.0f, 0.0f, A);
        Pose(-10.0f * dt, 10.0f * dt, B);
        PointVel(A, B, dt, mid, vel, mid, v);
        CHECK(std::fabs(v[2] + 10.0f) < 1e-3f && std::fabs(v[1]) < 1e-3f);
        PointVel(A, B, dt, mid, vel, tip, v);
        CHECK(std::fabs(v[2] + 5.0f) < 0.1f);                          // 0.5 m off it at 10 rad/s, against the flight
    }
    // the mass behind it: all at its middle, less at its end; never more than it has
    {
        physdmg::Profile p;
        p.mass = 1.2f; p.comS = 0.35f; p.iOrigin = 1.2f * 0.35f * 0.35f + 0.05f;
        const float I = ComInertia(p);
        CHECK(std::fabs(I - 0.05f) < 1e-5f && FreeKg(1.2f, I, 0.0f) > 1.199f && FreeKg(1.2f, I, 0.4f) < 0.35f && FreeKg(1.2f, 0.0f, 0.4f) == 1.2f && FreeKg(0.0f, I, 0.0f) == 0.0f);
    }
    // it comes off: away from the skin, slower
    {
        const float v[3] = { 2.0f, 0.0f, -10.0f }, n[3] = { 0, 0, 1 };
        float o[3];
        BounceOff(v, n, o);
        CHECK(o[2] > 2.0f && o[2] < 3.0f && o[0] > 1.0f && Len(o) < 0.4f * Len(v));
        const float away[3] = { 0, 0, 3.0f };
        BounceOff(away, n, o);
        CHECK(o[2] == 3.0f);
        float M[12], d[3], b[3];
        Pose(1.0f, 0.7f, M);
        Turn(M, v, d);
        Back(M, d, b);
        CHECK(std::fabs(b[0] - v[0]) + std::fabs(b[1] - v[1]) + std::fabs(b[2] - v[2]) < 1e-4f);
    }
    // F3: a live charge keeps its place on a body that walks at 1.5 m/s, at 30 and at 120 updates a second
    for (float hz : { 30.0f, 120.0f }) {
        const float dt = 1.0f / hz;
        float at[3] = { 0.1f, 1.2f, 0.0f }, was[3] = { 0, 1.2f, 0 }, off = 0.0f;
        for (int i = 1; i * dt < 0.5f; ++i) {
            const float now[3] = { 0, 1.2f, 1.5f * i * dt };
            float v[3];
            ClingVel(at, was, now, dt, v);
            for (int k = 0; k < 3; ++k) { at[k] += v[k] * dt; was[k] = now[k]; }
            const float d[3] = { at[0] - now[0], at[1] - now[1], at[2] - now[2] };
            off = Len(d);
        }
        CHECK(off < 0.09f);
    }
    {
        const float a[3] = { 0, 0, 0 }, b[3] = { 5, 0, 0 };
        float v[3];
        ClingVel(a, b, b, 0.01f, v);
        CHECK(std::fabs(Len(v) - kClingMaxMps) < 1e-3f);
        CHECK(!Shorten(2.4f) && Shorten(2.6f));
    }
    // PP3: a pot in the way. at 0..: the weapon flies along -z, the pot stands 1 m on; at the meeting the engine throws it back
    for (float hz : { 30.0f, 72.0f, 120.0f }) {
        for (float mps : { 5.0f, 12.0f, 20.0f }) {
            for (int kind = 0; kind < 3; ++kind) {         // 0 the pot breaks in the collision, 1 two updates later, 2 never
                const float dt = 1.0f / hz, mn[3] = { -0.15f, 1.3f, -1.3f }, mx[3] = { 0.15f, 1.7f, -1.0f };
                float mid[3] = { 0, 1.5f, 0 }, v[3] = { 0, 0, -mps }, out[3] = {};
                PotMeet m;
                int at = -1, goOn = 0, held = 0;
                for (int i = 0; i < 120; ++i) {
                    const unsigned long long now = 1000 + static_cast<unsigned long long>(1000.0f * i * dt);
                    v[1] -= 9.81f * dt;
                    if (at < 0 && mid[2] + v[2] * dt < -0.9f) { at = i; v[2] = 0.2f * mps; }
                    const bool gone = kind < 2 && at >= 0 && i >= at + 2 * kind;
                    const Pot p = PotStep(m, !gone && PotAhead(mid, v, dt, 0.4f, mn, mx), gone, v, dt, 1.4f, now, out);
                    if (p == Pot::GoOn) { ++goOn; for (int k = 0; k < 3; ++k) { v[k] = out[k]; } }
                    held += p == Pot::Held;
                    if (held) { break; }
                    for (int k = 0; k < 3; ++k) { mid[k] += v[k] * dt; }
                }
                CHECK(at >= 0 && goOn == (kind < 2 ? 1 : 0) && held == (kind == 2 ? 1 : 0));
                CHECK(kind == 2 || (v[2] <= -0.59f * mps && v[2] >= -mps && mid[2] < -1.3f));   // on, past the pot, never faster than it came
            }
        }
    }
    {   // left alone: no pot, a pot another thing broke, one it flies past
        const float v[3] = { 0, 0, -10.0f }, dt = 0.0139f, mn[3] = { 2, 1, -1 }, mx[3] = { 3, 2, 0 }, mid[3] = { 0, 1.5f, 0 };
        float out[3];
        PotMeet m;
        CHECK(!PotAhead(mid, v, dt, 0.4f, mn, mx) && PotStep(m, false, false, v, dt, 1.0f, 0, out) == Pot::No && !m.on);
        PotStep(m, true, false, v, dt, 1.0f, 0, out);
        CHECK(m.on && PotStep(m, true, true, v, dt, 1.0f, 14, out) == Pot::No && !m.on);
        const float fall[3] = { 0, -9.81f * dt, -10.0f };
        CHECK(!Knocked(v, fall, dt));
        CHECK(BreaksPot(1.4f, 5.0f, 3.5f) && BreaksPot(0.16f, 12.0f, 3.5f) && !BreaksPot(0.16f, 5.0f, 3.5f) && !BreaksPot(6.5f, 3.0f, 3.5f));
        m = PotMeet{};                                                  // met, broken by us and given back within one update
        const float off[3] = { 0, 0, 2.0f };
        PotStep(m, true, false, v, dt, 1.4f, 0, out);
        CHECK(PotStep(m, true, false, off, dt, 1.4f, 14, out) == Pot::No && m.met && PotStep(m, false, true, off, dt, 1.4f, 14, out) == Pot::GoOn && out[2] < -9.0f);
        CHECK(PotKeep(0.16f, 5.0f) == kPotKeep && PotKeep(5.0f, 20.0f) > 0.99f);
    }
    {   // BT2: a batted knife comes round to its way, from any way it lay, and stays there
        CHECK(TurnsOf("wn_throwing_knife_b") == Turns::Point && TurnsOf("wn_shuriken_a") == Turns::Disc && TurnsOf("wn_throwing_axe_c") == Turns::Over);
        CHECK(TurnsOf("wn_petard_a") == Turns::No && TurnsOf("wn_long_knife_b") == Turns::No && TurnsOf(nullptr) == Turns::No);
        const float v[3] = { 3.0f, 2.0f, -14.0f };
        const float starts[][3] = { { 0, 0, 1 }, { 0, 1, 0 }, { 0, -1, 0 }, { -3, -2, 14 }, { 1, 0, 0 }, { 3, 2, -14 }, { 0.2f, 0.9f, 0.1f } };
        for (const auto& s0 : starts) {
            for (const float dt : { 1.0f / 45, 1.0f / 72, 1.0f / 120 }) {
                float a[3] = { s0[0], s0[1], s0[2] };
                const float l0 = Len(a);
                for (float& x : a) { x /= l0; }
                for (float t = 0; t < 0.35f; t += dt) {
                    float w[3];
                    PointSpin(a, v, w);
                    const float r = Len(w);
                    CHECK(std::isfinite(r) && r <= kTurnRadS + 0.01f);
                    if (r < 1e-5f) { continue; }
                    const float u[3] = { w[0] / r, w[1] / r, w[2] / r }, c = std::cos(r * dt), s = std::sin(r * dt), ua = Dot(u, a);
                    const float x[3] = { u[1] * a[2] - u[2] * a[1], u[2] * a[0] - u[0] * a[2], u[0] * a[1] - u[1] * a[0] };
                    for (int k = 0; k < 3; ++k) { a[k] = a[k] * c + x[k] * s + u[k] * ua * (1.0f - c); }
                }
                CHECK(Dot(a, v) / (Len(a) * Len(v)) > 0.996f);          // under 5 degrees off after a third of a second
            }
        }
        float w[3];
        OverSpin(v, w);                                                  // the top of it goes the way it flies: w x up
        CHECK(-w[2] * v[0] + w[0] * v[2] > 0.0f && std::fabs(Len(w) - kOverRadS) < 0.01f);
        const float star[4][3] = { { 0.05f, 0, 0 }, { -0.05f, 0, 0 }, { 0, 0, 0.05f }, { 0, 0, -0.05f } }, r[4] = { 0.01f, 0.01f, 0.01f, 0.01f };
        CHECK(ThinAxis(star, r, 4) == 1);
        // with what they go in, and what that is worth against the reference hit (100 % = the middle one of the player's weapons)
        CHECK(BitesOf(Turns::Disc, 0.0f, 0.0f, 0.05f) == Bites::Point && BitesOf(Turns::Point, 0.9f, 0.2f, 0.2f) == Bites::Point && BitesOf(Turns::Point, 0.1f, 0.2f, 0.2f) == Bites::No);
        CHECK(BitesOf(Turns::Over, 0.0f, 0.2f, 0.25f) == Bites::Edge && BitesOf(Turns::Over, 0.0f, -0.05f, 0.25f) == Bites::No && BitesOf(Turns::No, 1.0f, 1.0f, 0.0f) == Bites::No);
        const physdmg::StrikeCfg cfg;
        const auto worth = [&](int type, float kg) {
            physdmg::Strike s;
            s.speed = s.into = 16.0f;
            s.align = 1.0f;
            physdmg::Rescore(s, type, kg, cfg);
            return 100.0f * physdmg::GameDamageOf(s.damage, 1.0f, cfg);
        };
        std::printf("BT2: batted at 16 m/s, of a middle weapon hit: star %.0f %% (blunt %.0f), knife %.0f %% (blunt %.0f), axe head %.0f %%\n", worth(physdmg::kPoint, 0.08f), worth(physdmg::kBlunt, 0.08f),
                    worth(physdmg::kPoint, 0.15f), worth(physdmg::kBlunt, 0.15f), worth(physdmg::kEdge, 0.55f));
        CHECK(worth(physdmg::kPoint, 0.08f) > 1.5f * worth(physdmg::kBlunt, 0.08f) && worth(physdmg::kPoint, 0.15f) > 50.0f);
    }
    std::printf("weaponflight: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

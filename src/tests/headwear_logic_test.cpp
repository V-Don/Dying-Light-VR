// headwear_logic_test.cpp - N3: a bucket over a head, a tyre onto the shoulders: what lets it through, when it stays, how it rides along, what takes it off.
#include "../ovr2xr/headwear_logic.h"
#include "../ovr2xr/playerbody_logic.h"
#include "../ovr2xr/solids_logic.h"
#include "rowsim.h"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace headwear;
using hold::Body; using hold::Row; using hold::InvI; using hold::Exp; using hold::NormQ;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static const float kH = 0.02f;
static void Mtx(Q q, V3 at, float W[12])
{
    float R[9];
    hold::ToR(q, R);
    const float m[12] = { R[0], R[1], R[2], at.x, R[3], R[4], R[5], at.y, R[6], R[7], R[8], at.z };
    for (int k = 0; k < 12; ++k) { W[k] = m[k]; }
}
static Opening Held(const Opening& o, Q q, V3 mouthAt)   // turned by q, the opening's middle there
{
    float W[12];
    Mtx(q, Sub(mouthAt, Rot(q, o.c)), W);
    return InWorld(o, W);
}
static void Move(Body& b) { b.pos = Add(b.pos, Mul(b.v, kH)); b.q = NormQ(MulQ(Exp(Mul(b.w, kH)), b.q)); }
static void Kick(Body& b, V3 j, V3 t) { b.v = Add(b.v, Mul(j, 1.0f / b.mass)); b.w = Add(b.w, InvI(b, t)); }
static void Solve(Body& b, const std::vector<Row>& rows, std::vector<float>* out = nullptr)
{
    std::vector<float> f(rows.size(), 0.0f);
    for (int it = 0; it < 400; ++it) {
        for (size_t i = 0; i < rows.size(); ++i) {
            const Row& r = rows[i];
            const float A = Dot(r.l, r.l) / b.mass + Dot(r.a, InvI(b, r.a)) + r.cfm / kH;
            const float jv = Dot(r.l, b.v) + Dot(r.a, b.w) + r.cfm * f[i];
            const float was = f[i];
            f[i] = std::fmax(r.lo, std::fmin(r.hi, was + (r.c - jv) / kH / A));
            Kick(b, Mul(r.l, (f[i] - was) * kH), Mul(r.a, (f[i] - was) * kH));
        }
    }
    if (out) { *out = f; }
}
// The thing on a head that runs, stops and shakes: the farthest it is from its place after the first 0.5 s, and whether it stays.
static float Ride(float kg, float mps, float hz, bool* stays, float* steady, float jointHz = kHz)
{
    Body b;
    b.mass = kg;
    const float i = 1.0f / (kg * 0.02f);
    b.invI[0] = b.invI[4] = b.invI[8] = i;
    float worst = 0.0f, sim = 0.0f;
    unsigned long long since = 0;
    V3 vel, was;
    *stays = true;
    *steady = 0.0f;
    for (int k = 0; k < static_cast<int>(4.0f * hz); ++k) {
        const float t = k / hz, dt = 1.0f / hz;
        // stands 1 s, runs (there in 0.3 s), stops in 0.3 s; the head bobs all the while
        const float e = t - 3.0f, go = t < 1.0f ? 0.0f : t < 1.3f ? 0.5f * (t - 1.0f) * (t - 1.0f) / 0.3f : t < 3.0f ? 0.15f + (t - 1.3f) : 1.85f + (e < 0.3f ? e - 0.5f * e * e / 0.3f : 0.15f);
        const V3 at = { mps * go, 0.03f * std::sin(18.0f * t), 0.0f };
        if (!k) { b.pos = was = at; }
        vel = hold::Smooth(vel, Mul(Sub(at, was), 1.0f / dt), dt);
        was = at;
        hold::Drive d;
        d.on = true; d.at = at; d.vel = hold::Asked(vel, hold::kStillMps); d.forceN = HoldN(kg); d.torqueNm = HoldNm(kg); d.hz = jointHz;
        for (; sim <= t; sim += kH) {
            b.v.y -= 9.81f * kH;
            Row r[6];
            hold::Rows(d, b, kH, r);
            Solve(b, std::vector<Row>(r, r + 6));
            Move(b);
        }
        const float gap = Len(Sub(b.pos, at));
        if (t > 0.5f) { worst = std::fmax(worst, gap); }
        if (t > 2.0f && t < 3.0f) { *steady = std::fmax(*steady, gap); }
        if (Lost(since, gap, static_cast<unsigned long long>(t * 1000.0f))) { *stays = false; }
    }
    return worst;
}

// Put somewhere and waiting for the next update, 45 ms at the worst: how far it goes meanwhile.
static float Wait(float kg)
{
    Body b;
    b.mass = kg;
    b.invI[0] = b.invI[4] = b.invI[8] = 1.0f / (kg * 0.02f);
    hold::Drive d;
    d.on = true; d.forceN = HoldN(kg); d.torqueNm = HoldNm(kg); d.hz = kHz; d.turnHz = kTurnHz;
    float worst = 0.0f;
    for (int k = 0; k < 3; ++k) {
        b.v.y -= 9.81f * kH;
        Row r[6];
        hold::Rows(d, b, kH, r);
        Solve(b, std::vector<Row>(r, r + 6));
        Move(b);
        worst = std::fmax(worst, Len(b.pos));
    }
    return worst;
}

// N6: the engine's order, read from it (2026-12-17): a place put from outside is taken over at the next 50 Hz step; after the steps what is drawn is
// written over with the body, between its last two poses. fps updates a second. takes = false: it never takes it over (what test 48's 29 cm looks like).
struct Drawn { float gap = 0.0f, mean = 0.0f, worst = 0.0f; int falls = 0; bool lost = false, joint = false; };
static Drawn Worn66(float mps, float fps, bool takes, bool asTest48)
{
    Body b = rowsim::Box({}, 2.0f, { 0.33f, 0.35f, 0.33f });
    V3 prev, obj, put, vel, was;
    Placing p;
    unsigned long long since = 0;
    bool placed = false, flag = false, noPlace = false;
    Drawn r;
    float sim = 0.0f;
    int n = 0;
    for (int k = 0; k < static_cast<int>(6.0f * fps); ++k) {
        const float t = k / fps, u = std::fmin(1.0f, t / 0.5f);   // up to its speed in half a second
        const V3 at = { mps * (t < 0.5f ? 0.25f * u * u : t - 0.25f), 0.02f * std::sin(12.0f * t), 0.0f };
        const unsigned long long ms = static_cast<unsigned long long>(1000.0f * t) + 1;
        if (k) { vel = hold::Smooth(vel, Mul(Sub(at, was), fps), 1.0f / fps); }
        was = at;
        const float gap = placed ? Len(Sub(obj, put)) : Len(Sub(b.pos, at));
        if (placed) { r.gap = std::fmax(r.gap, gap); }
        if (asTest48) { noPlace = noPlace || (placed && Lost(since, gap, ms)); r.falls = noPlace; }
        else { if (placed || p.joint) { Judge(p, gap, Len(vel), ms); } noPlace = p.joint; r.falls = p.falls; }
        placed = !noPlace;
        if (placed) { obj = put = at; flag = true; }
        hold::Drive d;
        d.on = true; d.at = at; d.hz = kHz; d.turnHz = kTurnHz; d.forceN = HoldN(2.0f); d.torqueNm = HoldNm(2.0f);
        if (!placed) { d.vel = hold::Asked(vel, hold::kStillMps); }
        for (; sim <= t; sim += kH) {
            if (flag && takes) { b.pos = obj; }
            flag = false;
            prev = b.pos;
            Row q[6];
            hold::Rows(d, b, kH, q);
            const rowsim::Set s = { q, nullptr, 6 };
            rowsim::Step(b, nullptr, &s, 1);
        }
        obj = Add(prev, Mul(Sub(b.pos, prev), 1.0f - (sim - t) / kH));
        const float e = Len(Sub(obj, at));
        if (t > 1.0f) { r.worst = std::fmax(r.worst, e); r.mean += e; ++n; }
    }
    r.mean /= static_cast<float>(n);
    r.joint = noPlace;
    return r;
}

// ==== BH1: many throws, drops and slams at a head that walks, through the rules as headwear.cpp calls them: once an update, path and all ====
static unsigned g_rnd = 12345;
static float Rnd(float a, float b) { g_rnd = g_rnd * 1664525u + 1013904223u; return a + (b - a) * static_cast<float>((g_rnd >> 8) & 0xFFFF) / 65535.0f; }
enum Way0 { kDrop, kToss, kSlam };
// off = how far beside the head it was aimed, tilt = off straight when it is let go, spin = the hand's turn at the let-go (rad/s)
static No Fly(const Opening& b, Way0 how, float height, float mps, float off, float tilt, float spin, float fps, float headMps, bool* early = nullptr)
{
    const float dt = 1.0f / fps, turn = Rnd(0.0f, 6.28f), lean = Rnd(0.0f, 0.5f);
    Head h0;
    h0.c = { 0.0f, 1.62f, 0.0f };
    h0.up = { std::sin(lean), std::cos(lean), 0.0f };
    const V3 hv = { headMps, 0.0f, 0.0f };
    V3 c, v;
    const V3 aim = { off * std::cos(turn), h0.c.y + h0.top, off * std::sin(turn) };
    float T;
    if (how == kDrop) { T = std::sqrt(2.0f * height / 9.81f); c = Add(aim, { hv.x * T, height, 0.0f }); }
    else if (how == kToss) {   // from 3 m away and as high as a hand: a bow that comes down on the head
        T = 3.0f / mps;
        c = { hv.x * T + aim.x, 1.4f, aim.z + 3.0f };
        v = { 0.0f, (aim.y - c.y) / T + 0.5f * 9.81f * T, -mps };
    } else { c = Add(aim, { 0.0f, 0.30f, 0.0f }); v = { 0.0f, -mps, 0.0f }; T = 0.0f; }
    Q q = MulQ(Exp({ tilt * std::cos(turn), 0.0f, tilt * std::sin(turn) }), Exp({ 3.14159f, 0.0f, 0.0f }));
    V3 w = { Rnd(-spin, spin), Rnd(-spin, spin), Rnd(-spin, spin) };
    Opening was;
    Head hWas = h0;
    No last = No::Beside;
    float nearM = 99.0f;
    bool let = false;
    for (int k = 0; k < static_cast<int>(6.0f * fps); ++k) {
        Head h = h0;
        h.c = Add(h0.c, Mul(hv, k * dt));
        Opening o = b;
        o.c = c;
        o.axis = Rot(q, b.axis);
        if (!k) { was = o; hWas = h; }
        const bool pass = Passes(o, h, Sub(v, hv), let);
        const Seating s = SeatOn(was, hWas, o, h, k ? dt : 0.0f, how == kSlam);
        if (s.no == No::None) { if (early) { *early = let || k == 0 || how == kSlam; } return s.no; }
        let = pass;
        if (s.nearM < nearM) { nearM = s.nearM; last = s.no; }
        if (c.y < 0.3f || (how == kSlam && c.y < 1.2f)) { return last; }
        was = o;
        hWas = h;
        if (how != kSlam) { w = RightingSpin(o.axis); v.y -= 9.81f * dt; }
        q = NormQ(MulQ(Exp(Mul(w, dt)), q));
        c = Add(c, Mul(v, dt));
    }
    return last;
}
static void BucketHead(const Opening& b)
{
    Opening kind[4];
    for (const char* m : { "bucket_a", "bucket_b.msh", "dlc_wl_bucket_a", "dlc_bucket_a", "bucket_medi_a", "chiv_bucket" }) { CHECK(IsBucket(m) && OpeningsOf(m, kind, 4) == 1 && !kind[0].ring && Larger(kind[0], Head{})); }
    for (const char* m : { "bucket_zinc_a", "bucket_rust", "basket_d", "basket_b", "basket_c", "tire_a", "bucket" }) { CHECK(!IsBucket(m)); }
    CHECK(!IsBucket(nullptr));
    struct Row { const char* what; Way0 how; float h0, h1, v0, v1, off, tilt, atLeast; };
    // "held the right way": what a player who aims does. off = the most it is aimed beside the head
    const Row rows[] = {
        { "dropped from just over the head", kDrop, 0.1f, 0.6f, 0.0f, 0.0f, 0.30f, 0.7f, 0.90f }, { "dropped from 3 to 12 m", kDrop, 3.0f, 12.0f, 0.0f, 0.0f, 0.30f, 0.7f, 0.90f },
        { "dropped from 12 to 30 m", kDrop, 12.0f, 30.0f, 0.0f, 0.0f, 0.30f, 0.7f, 0.90f },       { "tossed from 3 m", kToss, 0.0f, 0.0f, 2.5f, 5.0f, 0.30f, 0.7f, 0.90f },
        { "thrown from 3 m", kToss, 0.0f, 0.0f, 5.0f, 12.0f, 0.30f, 0.7f, 0.90f },               { "pushed on by the hand", kSlam, 0.0f, 0.0f, 0.4f, 2.0f, 0.18f, 0.7f, 0.90f },
        { "slammed on by the hand", kSlam, 0.0f, 0.0f, 2.0f, 8.0f, 0.18f, 0.7f, 0.90f },
    };
    for (const Row& r : rows) {
        int on = 0, late = 0, why[10] = {};
        constexpr int kTries = 3000;
        for (int i = 0; i < kTries; ++i) {
            const float fps = Rnd(45.0f, 90.0f);
            bool early = true;
            const float v = Rnd(r.v0, r.v1);   // a hand turns it by a third of a radian on the way, however slowly it goes, and follows the head but for 10 cm
            const No no = Fly(b, r.how, Rnd(r.h0, r.h1), v, r.off * std::sqrt(Rnd(0.0f, 1.0f)), Rnd(0.0f, r.tilt), r.how == kSlam ? 1.0f * v : 3.0f, fps, Rnd(0.0f, r.how == kSlam ? 0.22f * v : 1.5f), &early);
            on += no == No::None;
            late += no == No::None && !early;
            ++why[static_cast<int>(no)];
        }
        std::printf("%-34s %5.1f %% seat | tilt %d, speed %d, sideways %d, beside %d | met the body before it was let through: %d\n", r.what, 100.0f * on / kTries, why[1], why[3], why[4], why[5], late);
        CHECK(on >= r.atLeast * kTries);
        CHECK(late == 0);
    }
    // how far off may it be aimed: the edge of the magnet
    std::printf("dropped from 6 m, aimed beside the middle:");
    for (float off = 0.0f; off < 0.95f; off += 0.10f) {
        int on = 0;
        for (int i = 0; i < 400; ++i) { on += Fly(b, kDrop, 6.0f, 0.0f, off, Rnd(0.0f, 0.5f), 2.0f, 66.0f, 0.0f) == No::None; }
        std::printf(" %.0f cm %d %%", off * 100.0f, on / 4);
        CHECK(off < 0.45f ? on > 360 : off < 0.85f || on == 0);
    }
    std::printf("\n");

    // BH2: what the arc promises is what comes of it. Let go over the head, tossed, and from the chest over a drop; the flight is flown by the rules of BH1
    {
        int said = 0, kept = 0, none = 0, seated = 0;
        for (int i = 0; i < 6000; ++i) {
            const float fps = Rnd(45.0f, 90.0f), dt = 1.0f / fps, turn = Rnd(0.0f, 6.28f);
            const int kind = i % 3;
            Target e;
            e.h.c = { 0.0f, 1.62f, 0.0f };
            e.h.up = Norm({ Rnd(-0.4f, 0.4f), 1.0f, Rnd(-0.4f, 0.4f) });
            e.walk = { Rnd(-1.2f, 1.2f), 0.0f, Rnd(-1.2f, 1.2f) };
            const float far_ = kind == 1 ? Rnd(1.5f, 4.0f) : Rnd(0.0f, 1.5f);
            const V3 com = { far_ * std::cos(turn), kind == 2 ? Rnd(3.5f, 14.0f) : Rnd(1.9f, 2.4f), far_ * std::sin(turn) };
            const float sp = kind == 1 ? Rnd(2.0f, 6.0f) : Rnd(0.0f, 0.8f);
            const V3 v = { -sp * std::cos(turn) + Rnd(-0.3f, 0.3f), kind == 1 ? Rnd(-0.5f, 3.0f) : 0.0f, -sp * std::sin(turn) + Rnd(-0.3f, 0.3f) };
            Q q = MulQ(Exp({ Rnd(-0.6f, 0.6f), 0.0f, Rnd(-0.6f, 0.6f) }), Exp({ 3.14159f, 0.0f, 0.0f }));
            const V3 hang = Mul(b.axis, 0.5f * b.depth);       // the rim, from the middle of its weight
            Opening o = b;
            o.axis = Rot(q, b.axis);
            o.c = Add(com, Rot(q, hang));
            const Aimed a = SeatAim(o, com, v, &e, 1);
            CHECK(a.v.y == v.y && Len(Sub(a.v, v)) <= kAimMostMps + 0.01f);
            Opening was = o;
            Head hw = e.h;
            bool on = false;
            V3 c = com, u = a.v;
            for (int k = 1; k < static_cast<int>(3.5f * fps) && !on && c.y > 0.3f; ++k) {
                u.y -= 9.81f * dt;
                c = Add(c, Mul(u, dt));
                q = NormQ(MulQ(Exp(Mul(RightingSpin(Rot(q, b.axis)), dt)), q));
                Opening is = b;
                is.axis = Rot(q, b.axis);
                is.c = Add(c, Rot(q, hang));
                Head h = e.h;
                h.c = Add(h.c, Mul(e.walk, k * dt));
                on = SeatOn(was, hw, is, h, dt, false).no == No::None;
                was = is;
                hw = h;
            }
            if (a.i >= 0) { ++said; kept += on; } else { ++none; seated += on; }
        }
        std::printf("the arc: it promised a head %d times, %.1f %% of them seated | it promised none %d times, %.1f %% seated all the same\n", said, 100.0f * kept / said, none, none ? 100.0f * seated / none : 0.0f);
        CHECK(said > 1500 && kept >= 0.97f * said);
        CHECK(seated <= 0.05f * none);
        Target e;
        Opening up = b;
        up.c = { 0.0f, 3.0f, 0.0f };
        e.h.c = { 0.0f, 1.62f, 0.0f };
        e.h.up = { 0.0f, 1.0f, 0.0f };
        CHECK(SeatAim(up, { 0.0f, 2.9f, 0.0f }, {}, &e, 1).i < 0);          // right side up: the ordinary arc
        up.axis = { 0.0f, -1.0f, 0.0f };
        CHECK(SeatAim(up, { 0.0f, 3.1f, 0.0f }, {}, &e, 1).i == 0);
        up.c.x = 2.0f;
        CHECK(SeatAim(up, { 2.0f, 3.1f, 0.0f }, {}, &e, 1).i < 0);          // too far beside: no promise
        up.c = { 0.0f, 1.0f, 0.0f };
        CHECK(SeatAim(up, { 0.0f, 1.1f, 0.0f }, {}, &e, 1).i < 0);          // it is under the head already
    }

    // HD1b: a throw that was right when it left, at a head that runs off: with and without going along
    {
        int on[2] = {}, wild = 0, wildOn = 0;
        float most = 0.0f;
        constexpr int kTries = 3000;
        for (int i = 0; i < kTries; ++i) {
            const float fps = Rnd(45.0f, 90.0f), dt = 1.0f / fps, turn = Rnd(0.0f, 6.28f), run = Rnd(2.0f, 6.0f), far_ = Rnd(1.5f, 5.0f), flat = Rnd(4.0f, 9.0f), T = far_ / flat;
            const V3 go = { run * std::cos(turn), 0.0f, run * std::sin(turn) };
            const float knows = Rnd(0.5f, 1.0f), side = i % 6 == 0 ? 2.5f : 0.0f;       // half of his way or more was foreseen; every sixth is thrown 2.5 m past him
            for (int homes = 0; homes < 2; ++homes) {
                V3 c = { -far_ + go.x * T * knows, 2.0f, go.z * T * knows + side }, u = { flat, (1.75f - 2.0f) / T + 0.5f * 9.81f * T, 0.0f };
                Q q = Exp({ 3.14159f + 0.4f, 0.0f, 0.0f });
                Head hw;
                hw.c = { 0.0f, 1.62f, 0.0f };
                hw.up = { 0.0f, 1.0f, 0.0f };
                Opening was = b;
                was.c = c; was.axis = Rot(q, b.axis);
                bool yes = false;
                float turned = 0.0f;
                for (int k = 1; k * dt < T + 0.6f && !yes; ++k) {
                    if (homes) { const Homing m = Home(was, u, hw, go, dt); turned += Len(Sub(m.v, u)); CHECK(m.v.y == u.y && Len(Sub(m.v, u)) <= kHomeMps2 * dt + 1e-4f); u = m.v; }
                    u.y -= 9.81f * dt;
                    c = Add(c, Mul(u, dt));
                    q = NormQ(MulQ(Exp(Mul(RightingSpin(Rot(q, b.axis)), dt)), q));
                    Opening is = b;
                    is.c = c; is.axis = Rot(q, b.axis);
                    Head h = hw;
                    h.c = Add(hw.c, Mul(go, dt));
                    yes = SeatOn(was, hw, is, h, dt, false).no == No::None;
                    was = is;
                    hw = h;
                }
                if (side > 0.0f) { if (homes) { ++wild; wildOn += yes; } } else { on[homes] += yes; }
                most = std::fmax(most, turned);
            }
        }
        const int n = kTries - wild;
        std::printf("thrown at a head that runs: %.1f %% seat as thrown, %.1f %% when it goes along (turned by %.1f m/s at most) | thrown 2.5 m past: %d of %d\n", 100.0f * on[0] / n, 100.0f * on[1] / n, most, wildOn, wild);
        CHECK(on[1] > on[0] && on[1] > 0.90f * n && wildOn < wild / 10);
    }

    Head h;
    h.c = { 0.0f, 1.62f, 0.0f };
    h.up = { 0.0f, 1.0f, 0.0f };
    const Q over = Exp({ 3.14159f, 0.0f, 0.0f });
    const auto at = [&](Q q, V3 c) { Opening o = b; o.c = c; o.axis = Rot(q, b.axis); return o; };
    // right side up, on its side: never, from no speed; and nothing lets it through, so its bottom hits
    for (float tilt : { 0.0f, 0.6f, 1.2f, 1.5708f }) {
        const Q q = Exp({ tilt, 0.0f, 0.0f });
        const Opening a = at(q, { 0.0f, 2.6f, 0.0f }), z = at(q, { 0.0f, 1.4f, 0.0f });
        CHECK(SeatOn(a, h, z, h, 0.02f, false).no == No::Tilt && SeatOn(a, h, z, h, 0.2f, true).no == No::Tilt && !Passes(at(q, { 0.0f, 1.8f, 0.0f }), h, {}, false));
    }
    // one update carries it from 1 m over to 1 m under: still caught, and at the head
    const Seating fast = SeatOn(at(over, { 0.05f, 2.6f, 0.0f }), h, at(over, { 0.05f, 0.6f, 0.0f }), h, 0.022f, false);
    CHECK(fast.no == No::None && fast.way.in > -kMagnetUpM - 0.03f && fast.way.in < 0.05f && fast.at > 0.2f && fast.at < 0.8f && fast.mps > 80.0f);
    CHECK(SeatOn(at(over, { 0.0f, 30.0f, 0.0f }), h, at(over, { 0.0f, 0.2f, 0.0f }), h, 0.02f, false).no == No::Beside);   // put elsewhere, not flown
    // the hand: 8 m/s seats, 10 does not; swung sideways at the head is a blow; laid on slowly from the side is not
    const auto slam = [&](V3 from, V3 to, float mps) { return SeatOn(at(over, from), h, at(over, to), h, Len(Sub(to, from)) / mps, true).no; };
    CHECK(slam({ 0.0f, 1.75f, 0.0f }, { 0.0f, 1.60f, 0.0f }, 8.0f) == No::None && slam({ 0.0f, 1.75f, 0.0f }, { 0.0f, 1.60f, 0.0f }, 10.0f) == No::Speed);
    CHECK(slam({ 0.40f, 1.50f, 0.0f }, { 0.0f, 1.50f, 0.0f }, 5.0f) == No::Sideways && slam({ 0.40f, 1.50f, 0.0f }, { 0.0f, 1.50f, 0.0f }, 1.0f) == No::None);
    CHECK(SeatOn(at(over, { 0.0f, 1.80f, 0.0f }), h, at(over, { 0.0f, 1.75f, 0.0f }), h, 0.05f, true).no == No::Beside);   // over the head in the hand: the hand still has it
    Head big = h;
    big.r = 0.20f;
    CHECK(SeatOn(at(over, { 0.0f, 1.8f, 0.0f }), big, at(over, { 0.0f, 1.5f, 0.0f }), big, 0.05f, false).no == No::Small && !Passes(at(over, { 0.0f, 1.8f, 0.0f }), big, {}, false));
    // righted in the air from any tilt, without shaking
    for (float tilt : { 0.3f, 1.0f, 1.6f }) {
        Q q = MulQ(Exp({ 0.0f, 0.0f, tilt }), over);
        for (int k = 0; k < 40; ++k) { q = NormQ(MulQ(Exp(Mul(RightingSpin(Rot(q, b.axis)), 0.02f)), q)); }
        CHECK(-Rot(q, b.axis).y > 0.99f);
    }
    // it is a candidate until it lands: a fall of 3 s is no landing, the ground is, and so is lying still. A bucket set on a head stays one for 0.4 s
    {
        Flight f;
        bool landed = false;
        for (int k = 0; k < 200; ++k) { landed = landed || Landed(f, { 0.0f, -9.81f * k * 0.016f, 0.0f }, k * 16, 1000 + k * 16); }
        CHECK(!landed && Landed(f, { 0.0f, 2.0f, 0.0f }, 3300, 4300));
        Flight g;
        CHECK(!Landed(g, {}, 10, 1000) && !Landed(g, {}, 390, 1380) && !Landed(g, {}, 450, 1440) && Landed(g, {}, 760, 1750));
    }
    // off when it is down: not for a stagger, a crouch, a lunge or a loose arm's ragdoll
    {
        Standing s;
        CHECK(!WearerDown(s, false, false, 1.6f, 1.0f, 1000) && !WearerDown(s, true, false, 1.55f, 0.9f, 2000) && !WearerDown(s, true, false, 1.5f, 0.7f, 4000));   // a loose arm
        CHECK(!WearerDown(s, false, false, 1.1f, 0.6f, 5000) && !WearerDown(s, false, false, 1.1f, 0.6f, 9000));                                                       // it stoops
        CHECK(!WearerDown(s, true, false, 1.1f, 0.4f, 10000) && !WearerDown(s, true, false, 0.8f, 0.2f, 10100) && WearerDown(s, true, false, 0.5f, 0.1f, 10160));       // knocked down
        Standing a;
        CHECK(!WearerDown(a, false, false, 1.6f, 1.0f, 1000) && !WearerDown(a, false, false, 0.3f, 0.1f, 1100) && WearerDown(a, false, false, 0.3f, 0.1f, 1900));        // by an animation
        Standing z;
        CHECK(!WearerDown(z, false, false, 0.3f, 0.1f, 1000) && !WearerDown(z, false, false, 0.3f, 0.1f, 9000) && !WearerDown(z, false, false, 1.6f, 1.0f, 12000) && WearerDown(z, false, true, 1.6f, 1.0f, 12001));   // a sleeper that lies; dead
    }
}

int main()
{
    Opening o[4], bucket, tyre;
    CHECK(OpeningsOf("bucket_a", o, 4) == 1 && !o[0].ring && o[0].axis.y > 0.99f && o[0].r > 0.14f && o[0].r < 0.16f && std::fabs(o[0].depth - 0.34f) < 0.01f);
    bucket = o[0];
    CHECK(OpeningsOf("bucket_b.msh", o, 4) == 1 && OpeningsOf("bucket_medi_a", o, 4) == 1);
    CHECK(OpeningsOf("tire_a", o, 4) == 1 && o[0].ring);
    tyre = o[0];
    CHECK(OpeningsOf("tire_b", o, 4) == 0 && OpeningsOf("park_trash_bin_b", o, 4) == 1 && OpeningsOf("basket_d", o, 4) == 0 && OpeningsOf("crate_medi_b_opened", o, 4) == 1 && OpeningsOf("nothing", o, 4) == 0);

    std::printf("over a head of 20 cm go:");
    for (const popen::ShapeOpening& s : popen::kShapeOpenings) {
        Opening k[4];
        Head n;
        for (int i = 0, m = s.through ? 0 : OpeningsOf(s.mesh, k, 4); i < m; ++i) { if (Larger(k[i], n)) { std::printf(" %s", s.mesh); } }
    }
    std::printf("\n");

    // the head out of a skin box: the bone's own x points up, the box 12 cm along it
    const float R[9] = { 0, -1, 0, 1, 0, 0, 0, 0, 1 };
    const Head z = HeadOf({ 2.0f, 1.5f, 3.0f }, R, { 0.12f, 0.01f, 0.0f }, { 0.13f, 0.10f, 0.085f });
    CHECK(z.up.y > 0.99f && std::fabs(z.c.y - 1.62f) < 1e-3f && std::fabs(z.r - 0.0925f) < 1e-3f && std::fabs(z.top - 0.13f) < 1e-4f);
    CHECK(HeadOf({}, R, {}, { 0.1f, 0.1f, 0.1f }).up.y > 0.99f);

    Head h;
    h.c = { 0.0f, 1.62f, 0.0f };
    h.up = { 0.0f, 1.0f, 0.0f };
    const Q over = Exp({ 3.14159f, 0.0f, 0.0f });   // upside down
    const auto way = [&](const Opening& k, Q q, V3 at, Opening* w) { *w = Held(k, q, at); return Look(*w, h); };
    Opening w;
    // ---- the bucket comes down over it ----
    Way y = way(bucket, over, { 0.0f, 2.1f, 0.0f }, &w);
    CHECK(Lets(w, h, y, false) && !On(w, h, y) && y.in < -0.4f && y.side < 1e-3f);
    y = way(bucket, over, { 0.03f, 1.45f, 0.02f }, &w);
    CHECK(Lets(w, h, y, false) && On(w, h, y) && std::fabs(y.in - 0.17f) < 0.01f);
    CHECK(Lets(w, h, way(bucket, over, { 0.0f, 2.4f, 0.0f }, &w), false) == false);                                            // still too high
    CHECK(Lets(w, h, way(bucket, over, { 0.20f, 1.7f, 0.0f }, &w), false) == false);                                           // beside it
    CHECK(Lets(w, h, way(bucket, over, { 0.20f, 1.7f, 0.0f }, &w), true));                                                     // ... but was over it: no flicker
    y = way(bucket, {}, { 0.0f, 2.1f, 0.0f }, &w);
    CHECK(!Lets(w, h, y, false) && !On(w, h, y));                                                                              // the right way up: its floor meets the head
    y = way(bucket, Exp({ 1.5708f, 0.0f, 0.0f }), { 0.0f, 1.62f, 0.2f }, &w);
    CHECK(!Lets(w, h, y, false) && !On(w, h, y));                                                                              // on its side
    Head big = h;
    big.r = 0.20f;
    CHECK(!Lets(w, big, way(bucket, over, { 0.0f, 1.6f, 0.0f }, &w), false));                                                  // a Demolisher's head
    CHECK(std::fabs(RestUp(bucket, h) + 0.20f) < 0.01f && RestUp(tyre, h) == -kNeckM);
    Opening deep = bucket;
    deep.depth = 0.80f;
    CHECK(RestUp(deep, h) == -kShoulderM);                                                                                     // a bin stands on the shoulders

    // ---- HD1a: the wide ones: the bottom's inside on the crown, over its middle, however it came; round the shoulders only the widest ----
    for (const char* m : { "tools_box_b", "tools_box_d", "tin_basin_a", "basket_a", "basket_aa", "basket_bb", "basket_cc", "basket_a_medi", "basket_b_medi", "basket_c_medi" }) {
        Opening k[4];
        const Kind* const kind = KindOf(m);
        const int n = OpeningsOf(m, k, 4);
        CHECK(IsBucket(m) && kind && kind->flat && n == 1);
        if (n != 1) { continue; }
        CHECK(!k[0].ring && k[0].flat && Larger(k[0], h) && k[0].axis.y > 0.99f && kind->wicker == (m[0] == 'b') && kind->lid == (m[1] == 'o'));
        const Q q = MulQ(Exp({ 0.0f, 0.7f, 0.5f }), over);
        y = way(k[0], q, { 0.25f, 1.62f, 0.10f }, &w);
        const V3 mouth = Rot(Straighten(y, h, kFlatTiltRad), y.mouth), rim = RestAt(k[0], h, mouth), bottom = Sub(rim, Mul(mouth, k[0].depth)), crown = Add(h.c, Mul(h.up, h.top + kOnCrownM));
        const float lift = bottom.y - crown.y, side = std::sqrt((bottom.x - crown.x) * (bottom.x - crown.x) + (bottom.z - crown.z) * (bottom.z - crown.z));
        std::printf("%-14s opening %.0f cm, deep %.0f cm | bottom %.0f mm over the crown, %.1f mm beside it, rim %.0f mm under the middle of the head\n", m, 200.0f * k[0].r, 100.0f * k[0].depth, lift * 1e3f, side * 1e3f, (h.c.y - rim.y) * 1e3f);
        CHECK(side < 0.002f && lift > -0.002f && (lift < 0.002f || (k[0].r < kPastShouldersR && h.c.y - rim.y > kShoulderM - 0.02f)));
        CHECK(-mouth.y > std::cos(kFlatTiltRad) - 1e-3f);
    }
    CHECK(!KindOf("bucket_a")->flat && !KindOf("bucket_a")->wicker && !KindOf("basket_d") && !KindOf(nullptr));
    {   // the lid ends up behind him, wherever it hung
        const V3 mouth = { 0.0f, -1.0f, 0.0f };
        for (float a = 0.0f; a < 6.2f; a += 0.7f) {
            for (float f = 0.0f; f < 6.2f; f += 0.9f) {
                const V3 lid = { std::cos(a), 0.0f, std::sin(a) }, face = { std::cos(f), 0.0f, std::sin(f) };
                const Q t = LidBehind(lid, face, mouth);
                CHECK(Dot(Rot(t, lid), face) < -0.999f && Dot(Rot(t, mouth), mouth) > 0.999f);
            }
        }
    }

    // ---- the tyre: either side ----
    for (float s : { 1.5708f, -1.5708f }) {
        const Q flat = Exp({ 0.0f, 0.0f, s });
        y = way(tyre, flat, { 0.0f, 2.0f, 0.0f }, &w);
        CHECK(Lets(w, h, y, false) && !On(w, h, y) && y.mouth.y < -0.99f);
        y = way(tyre, flat, { 0.02f, 1.5f, 0.0f }, &w);
        CHECK(On(w, h, y) && y.in > 0.1f);
    }
    y = way(tyre, {}, { 0.0f, 1.6f, 0.0f }, &w);
    CHECK(!Lets(w, h, y, false) && !On(w, h, y));                                                                              // held upright beside it

    // ---- straightened to 11 degrees, less is left alone ----
    for (float tilt : { 0.0f, 0.1f, 0.5f, 0.8f }) {
        const Q q = MulQ(Exp({ 0.0f, 0.0f, tilt }), over);
        y = way(bucket, q, { 0.0f, 1.45f, 0.0f }, &w);
        const V3 m = Rot(Straighten(y, h), y.mouth);
        CHECK(std::fabs(std::acos(std::fmin(1.0f, -m.y)) - std::fmin(tilt, kTiltRad)) < 0.01f);
    }
    CHECK(Ease(0.0f) == 0.0f && Ease(1.0f) == 1.0f && std::fabs(Ease(0.125f) - 0.5f) < 1e-4f);
    const Q half = Between({}, Exp({ 0.0f, 1.0f, 0.0f }), 0.5f);
    CHECK(std::fabs(hold::Log(half).y - 0.5f) < 1e-3f);

    // ---- the object's matrix through its body's frame and back ----
    {
        const Q bq = Exp({ 0.3f, -1.1f, 0.6f }), oq = Exp({ -0.2f, 0.4f, 2.0f });
        const float pos[3] = { 1.0f, 2.0f, 3.0f };
        float W[12], rel[12], back[12], Rb[9];
        Mtx(oq, { 1.2f, 1.9f, 3.3f }, W);
        hold::ToR(Conj(bq), Rb);
        InFrame(Rb, pos, W, rel);
        hold::ToR(bq, Rb);
        OutOfFrame(Rb, { 1.0f, 2.0f, 3.0f }, rel, back);
        float e = 0.0f;
        for (int k = 0; k < 12; ++k) { e = std::fmax(e, std::fabs(back[k] - W[k])); }
        CHECK(e < 1e-5f);
    }
    // ---- it rides along ----
    for (float hz : { 45.0f, 90.0f, 120.0f }) {
        for (float kg : { 1.5f, 8.0f }) {
            bool walk = false, run = false;
            float sa = 0.0f, sb = 0.0f;
            const float a = Ride(kg, 1.5f, hz, &walk, &sa), b = Ride(kg, 6.0f, hz, &run, &sb);
            std::printf("%.0f Hz, %.1f kg, by the joint alone: at most %.0f mm off at a walk, %.0f mm at a run\n", hz, kg, a * 1000.0f, b * 1000.0f);
            CHECK(walk && run);   // it stays on; being PUT there at each update is what makes it look right
            const float still = Wait(kg);
            CHECK(still < 0.006f);
        }
    }
    // knocked off: far from its place for a quarter of a second, not for one bump
    unsigned long long since = 0;
    CHECK(!Lost(since, 0.3f, 1000) && !Lost(since, 0.3f, 1200) && !Lost(since, 0.1f, 1210) && !Lost(since, 0.3f, 1260) && Lost(since, 0.3f, 1520));

    // ---- the player's own head: a bucket pulled down over it, its real walls against the body's shapes ----
    {
        pbody::Cap body[pbody::kParts];
        pbody::Build({ 0.0f, 1.65f, 0.0f }, { 0.0f, 1.50f, 0.08f }, { 0.0f, 1.45f, 0.08f }, { 0.0f, 0.0f, -1.0f }, 0.0f, body);
        const pbody::Cap was = body[pbody::kHead], thin = Thin(was);
        CHECK(std::fabs(std::fmax(thin.a.y, thin.b.y) + thin.r - std::fmax(was.a.y, was.b.y) - was.r) < 1e-4f && thin.r < was.r);
        body[pbody::kHead] = thin;
        popen::Box b[popen::kMaxBoxes];
        const popen::Container* c = nullptr;
        const int n = popen::Fit("bucket_a", 0.0f, b, &c);
        pbody::Solid s[pbody::kSolidsMax];
        for (int i = 0; i < n; ++i) { s[i].c = b[i].c; s[i].q = b[i].q; s[i].half = b[i].half; }
        pbody::Stop stop;
        V3 at;
        const V3 mid = Mul(Add(body[pbody::kHead].a, body[pbody::kHead].b), 0.5f), chest = Mul(Add(body[pbody::kChest].a, body[pbody::kChest].b), 0.5f);
        for (int k = 0; k <= 180; ++k) {   // the hands bring it down in 2 s, 3 cm off the middle, and want it lower than it can go
            const V3 want = { 0.03f, 2.35f - 0.55f * static_cast<float>(k) / 180.0f, mid.z };
            at = pbody::StopAt(stop, want, over, s, n, body, pbody::kParts, chest, 0.0f, static_cast<uint64_t>(k * 11), 1.0f / 90.0f, true);
        }
        const float floorY = at.y - 0.017f, crown = std::fmax(was.a.y, was.b.y) + was.r;
        std::printf("the bucket on the player's head: its floor %.0f mm over the crown, %.0f mm to the side\n", (floorY - crown) * 1000.0f, at.x * 1000.0f);
        CHECK(floorY - crown > -0.05f && floorY - crown < 0.12f && std::fabs(at.x) < 0.08f);
    }

    // ---- N6: put there at each update, on a head that stands, walks, runs, lunges ----
    for (float mps : { 0.0f, 1.2f, 4.0f, 7.0f }) {
        for (float fps : { 57.0f, 66.0f, 75.0f, 90.0f }) {
            const Drawn a = Worn66(mps, fps, true, false), was = Worn66(mps, fps, false, true), now = Worn66(mps, fps, false, false);
            if (fps == 66.0f) {
                std::printf("a head at %.1f m/s | taken over: up to %.0f mm off where it was put, drawn %.0f mm off the head | never taken over: test 48 %.0f mm (worst %.0f), now %.0f (worst %.0f, %d times to the joint)\n", mps,
                    a.gap * 1e3f, a.mean * 1e3f, was.mean * 1e3f, was.worst * 1e3f, now.mean * 1e3f, now.worst * 1e3f, now.falls);
            }
            CHECK(a.falls == 0 && a.gap < 0.15f);                                // put right, it never goes to the joint by mistake, and is never 20 cm off
            CHECK(now.mean < was.mean + 0.015f && now.worst < 0.45f);            // put wrong, it is no worse than before
        }
    }
    {
        Placing p;
        CHECK(Judge(p, 0.30f, 1.0f, 1000) == 0 && Judge(p, 0.30f, 1.0f, 1050) == 0 && Judge(p, 0.02f, 1.0f, 1060) == 0 && Judge(p, 0.30f, 1.0f, 1110) == 0);   // one bad moment is nothing
        CHECK(Judge(p, 0.30f, 1.0f, 1211) == 1 && p.joint && p.falls == 1);
        CHECK(Judge(p, 0.01f, 1.0f, 1500) == 0 && Judge(p, 0.20f, 1.0f, 1700) == 0 && Judge(p, 0.10f, 4.0f, 1701) == 2 && !p.joint);                             // HD1c: soon again, once it is near its place, at a run too
        CHECK(Judge(p, 0.30f, 0.0f, 4000) == 0 && Judge(p, 0.30f, 0.0f, 4101) == 1 && Judge(p, 0.01f, 0.0f, 4800) == 0 && Judge(p, 0.01f, 0.0f, 4902) == 2);     // later the second time
        CHECK(Judge(p, 0.35f, 7.0f, 9000) == 0 && Judge(p, 0.35f, 7.0f, 9200) == 0);                                                                           // a lunge is no loss
    }

    // ---- BH0: a blow rocks it: at most 17 degrees, over in a second, the first swing about the whole of it ----
    {
        float most = 0.0f;
        for (float s = 0.0f; s < 1.0f; s += 0.005f) { most = std::fmax(most, std::fabs(RockAt(s))); }
        CHECK(most > 0.8f && most < 1.2f && std::fabs(RockAt(0.9f)) < 0.01f && RockAt(1.1f) == 0.0f && RockAt(0.0f) == 0.0f);
        CHECK(RockRad(1000.0f, 1.0f) == kRockMaxRad && RockRad(0.0f, 1.0f) == 0.0f && RockRad(-1.0f, 1.0f) == 0.0f && RockRad(4.0f, 1.0f) < RockRad(8.0f, 1.0f));
        // ... and a line meets the bucket's real boxes from the side and through its floor, not beside it
        popen::Box b[popen::kMaxBoxes];
        const popen::Container* c = nullptr;
        const int n = popen::Fit("bucket_b", 0.0f, b, &c);
        pbody::Solid s[pbody::kSolidsMax];
        for (int i = 0; i < n; ++i) { s[i].c = b[i].c; s[i].q = b[i].q; s[i].half = b[i].half; }
        CHECK(n > 4 && OpeningsOf("bucket_b", o, 4) == 1);
        const V3 mid = Sub(o[0].c, Mul(o[0].axis, 0.5f * o[0].depth));
        V3 at, nrm;
        float through = 0.0f;
        CHECK(solids::Line(s, n, Add(mid, { 1.0f, 0.0f, 0.0f }), mid, &at, &nrm, &through) && nrm.x > 0.7f && through < 0.08f);
        CHECK(solids::Line(s, n, Sub(mid, o[0].axis), mid, &at, &nrm, &through));
        CHECK(!solids::Line(s, n, Add(mid, { 1.0f, 0.0f, 0.6f }), Add(mid, { -1.0f, 0.0f, 0.6f }), &at, &nrm, &through));
    }

    BucketHead(bucket);

    std::printf("headwear: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

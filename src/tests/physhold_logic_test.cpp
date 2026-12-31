// physhold_logic_test.cpp - physhold_logic.h (G1 / G2). The second half is a small rigid body simulation at the GAME's timing: physics steps at a
// fixed 50 Hz, our updates at 90 Hz, one prop, one or two hands, gravity. It runs Rows() exactly as the engine's solver does and, next to it, the
// light hold that shook (physworld::HoldStep), so the cause and the cure are both on paper.
#include "../ovr2xr/physhold_logic.h"
#include "../ovr2xr/physworld_logic.h"
#include <cstdio>
#include <initializer_list>
#include <vector>

using namespace hold;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static float Far(V3 a, V3 b) { return Len(Sub(a, b)); }

struct Prop { const char* name; float kg, sx, sy, sz; bool round; V3 grip; };   // grip: from the centre
static const Prop kProps[] = {
    { "bucket_b",     3.0f,  0.39f, 0.40f, 0.37f, true,  { 0.19f, 0.18f, 0.0f } },    // by the rim
    { "barrel_a",    20.0f,  0.60f, 0.90f, 0.60f, true,  { 0.30f, 0.43f, 0.0f } },    // by the top edge
    { "carton_box_a", 2.0f,  0.45f, 0.35f, 0.40f, false, { 0.22f, 0.0f, 0.0f } },     // by a side
    { "tire_a",      10.0f,  0.65f, 0.20f, 0.65f, true,  { 0.32f, 0.0f, 0.0f } },     // by the tread
};
static Body Make(const Prop& p)
{
    Body b;
    b.mass = p.kg;
    const float k = p.kg / 12.0f;
    b.invI[0] = 1.0f / (k * (p.sy * p.sy + p.sz * p.sz));
    b.invI[4] = 1.0f / (k * (p.sx * p.sx + p.sz * p.sz));
    b.invI[8] = 1.0f / (k * (p.sx * p.sx + p.sy * p.sy));
    return b;
}
static const float kH = 0.02f;
static void Move(Body& b) { b.pos = Add(b.pos, Mul(b.v, kH)); b.q = NormQ(MulQ(Exp(Mul(b.w, kH)), b.q)); }
static void Kick(Body& b, V3 j, V3 t) { b.v = Add(b.v, Mul(j, 1.0f / b.mass)); b.w = Add(b.w, InvI(b, t)); }
// the solver: (J M^-1 J^T + cfm/h) f = (c - J v) / h, lo <= f <= hi; projected Gauss-Seidel, run until it stands still (the engine's is exact)
static void Solve(Body& b, const std::vector<Row>& rows, std::vector<float>* out = nullptr, int rounds = 400)
{
    std::vector<float> f(rows.size(), 0.0f);
    for (int it = 0; it < rounds; ++it) {
        float most = 0.0f;
        for (size_t i = 0; i < rows.size(); ++i) {
            const Row& r = rows[i];
            const float A = Dot(r.l, r.l) / b.mass + Dot(r.a, InvI(b, r.a)) + r.cfm / kH;
            const float jv = Dot(r.l, b.v) + Dot(r.a, b.w) + r.cfm * f[i];
            const float was = f[i];
            f[i] = std::fmax(r.lo, std::fmin(r.hi, was + (r.c - jv) / kH / A));
            Kick(b, Mul(r.l, (f[i] - was) * kH), Mul(r.a, (f[i] - was) * kH));
            most = std::fmax(most, std::fabs(f[i] - was));
        }
        if (most < 1e-5f) { break; }   // it stands still
    }
    if (out) { *out = f; }
}
struct Run { float err = 0, over = 0, spin = 0, settle = 0, quiet = 0, rest = 0, shake = 0; };   // m, m, rad/s, s (the point within 3 cm), s (the prop stopped moving), m, m
static float Noise(int i, int k) { return 0.0006f * std::sin(12.9898f * i + 78.233f * k) ; }   // +-0.6 mm of tracking jitter
// The hand takes the prop, stands 1 s, moves 0.5 m in 0.4 s (and turns 40 deg), stands 7 s; the last second is the judge.
static V3 HandAt(float t) { const float u = t < 1.0f ? 0.0f : t > 1.4f ? 1.0f : (t - 1.0f) / 0.4f; const float s = u * u * (3.0f - 2.0f * u); return { 0.5f * s, 1.2f, 0.0f }; }
static Q HandTurn(float t) { const float u = t < 1.0f ? 0.0f : t > 1.4f ? 1.0f : (t - 1.0f) / 0.4f; return Exp({ 0.0f, 0.7f * u * u * (3.0f - 2.0f * u), 0.0f }); }
static Run NewHold(const Prop& p, float hz, bool turning)
{
    Body b = Make(p);
    b.pos = Sub(HandAt(0), p.grip);
    Drive d;
    d.on = true;
    d.local = p.grip;
    Run o;
    std::vector<Body> path;
    V3 was = HandAt(0), vs = {}, restAt = {};
    Q wasQ;
    V3 ws = {};
    float acc = 0.0f, lastOut = 1.4f;
    int n = 0;
    for (float t = 0.0f; t < 8.4f; t += 1.0f / hz, ++n) {
        const float dt = 1.0f / hz;
        const V3 palm = Add(HandAt(t), { Noise(n, 1), Noise(n, 2), Noise(n, 3) });
        const Q hq = turning ? HandTurn(t) : Q{};
        if (n) { vs = Smooth(vs, Mul(Sub(palm, was), 1.0f / dt), dt); ws = Smooth(ws, Mul(Log(MulQ(hq, Conj(wasQ))), 1.0f / dt), dt); }
        was = palm;
        wasQ = hq;
        d.at = palm; d.vel = Asked(vs, kStillMps); d.turn = hq; d.spin = Asked(ws, kStillRadS);
        for (acc += dt; acc >= kH; acc -= kH) {
            Row r[6];
            CHECK(Rows(d, b, kH, r));
            b.v.y -= 9.81f * kH;
            Solve(b, std::vector<Row>(r, r + 6));
            Move(b);
            const float e = Far(Add(b.pos, Rot(b.q, p.grip)), HandAt(t));
            if (t > 1.0f && t < 1.4f) { o.err = std::fmax(o.err, e); }
            if (t > 1.4f) { o.over = std::fmax(o.over, b.pos.x + Rot(b.q, p.grip).x - 0.5f); if (e > 0.03f) { lastOut = t; } }
            if (t > 7.4f) {
                if (Len(restAt) == 0.0f) { restAt = b.pos; }
                o.shake = std::fmax(o.shake, Far(b.pos, restAt)); o.rest = std::fmax(o.rest, e);
            }
            o.spin = std::fmax(o.spin, Len(b.w));
            if (t > 1.4f) { path.push_back(b); }
        }
    }
    o.settle = lastOut - 1.4f;
    for (size_t i = 0; i < path.size(); ++i) {   // the last time it was 5 mm or 1.5 deg away from where it ends
        if (Far(path[i].pos, b.pos) > 0.005f || Len(Log(MulQ(path[i].q, Conj(b.q)))) > 0.026f) { o.quiet = kH * (i + 1); }
    }
    return o;
}
// The light hold as it was: its force every update, added up until the next step. Its real conditions, one at a time:
// clock = its frame time came from GetTickCount64 (15.6 ms ticks, 1/60 s when two updates fell into one tick); late = the pose and speed it read were
// that many steps old; massOff = the weight it used against the body's.
struct Old { bool clock = false; int late = 0; float massOff = 1.0f; };
static Run OldHold(const Prop& p, float hz, Old c)
{
    Body b = Make(p), hist[4];
    b.pos = Sub(HandAt(0), p.grip);
    for (Body& x : hist) { x = b; }
    physworld::HoldState hs;
    Run o;
    V3 was = {}, F = {}, restAt = {};
    float acc = 0.0f, tick = 0.0f;
    int n = 0;
    for (float t = 0.0f; t < 4.4f; t += 1.0f / hz, ++n) {
        float dt = 1.0f / hz, raw = dt;
        if (c.clock) { const float now = std::floor(t / 0.015625f) * 0.015625f; raw = now - tick; tick = now; dt = raw > 0.004f ? raw : 1.0f / 60.0f; }
        const V3 tgt = Sub(Add(HandAt(t), { Noise(n, 1), Noise(n, 2), Noise(n, 3) }), p.grip);
        const Body& seen = hist[c.late];
        const V3 vt = n && raw > 0.004f ? Mul(Sub(tgt, was), 1.0f / raw) : V3{}, x = Sub(tgt, seen.pos);
        was = tgt;
        const float xa[3] = { x.x, x.y, x.z }, va[3] = { vt.x, vt.y, vt.z }, ba[3] = { seen.v.x, seen.v.y, seen.v.z };
        const physworld::HoldOut ho = physworld::HoldStep(hs, physworld::HoldCfg{}, xa, va, ba, p.kg * c.massOff, dt, 1.0f);
        F = Add(F, { ho.f[0], ho.f[1], ho.f[2] });
        for (acc += 1.0f / hz; acc >= kH; acc -= kH) {
            b.v.y -= 9.81f * kH;
            Kick(b, Mul(F, kH), {});
            F = {};
            Move(b);
            for (int k = 3; k > 0; --k) { hist[k] = hist[k - 1]; }
            hist[0] = b;
            if (t > 1.0f) { o.err = std::fmax(o.err, Far(b.pos, tgt)); }
            if (t > 3.4f) { if (Len(restAt) == 0.0f) { restAt = b.pos; } o.shake = std::fmax(o.shake, Far(b.pos, restAt)); o.rest = std::fmax(o.rest, Far(b.pos, tgt)); }
        }
    }
    o.over = static_cast<float>(hs.backoffs);
    return o;
}

// The wrist alone turns 40 deg about y. loop = test 43: the hand was pinned WITH a rotation, boneblend puts that in before it publishes the grip, so the
// hand's turn read back was the drawn one - which followed the prop. The prop was asked to be turned as it was.
struct Turned { float yaw = 0, droop = 0; };
static Turned WristTurn(bool loop)
{
    const Prop& p = kProps[0];
    Body b = Make(p);
    b.pos = Sub({ 0, 1.2f, 0 }, p.grip);
    Drive d;
    d.on = true;
    d.local = p.grip;
    float acc = 0.0f;
    for (float t = 0.0f; t < 4.0f; t += 1.0f / 90.0f) {
        const Q real = HandTurn(t), hq = loop ? b.q : real;
        d.at = { 0, 1.2f, 0 };
        d.turn = hq;   // it took the prop with everything straight: the prop's turn is the hand's
        for (acc += 1.0f / 90.0f; acc >= kH; acc -= kH) {
            Row r[6];
            Rows(d, b, kH, r);
            b.v.y -= 9.81f * kH;
            Solve(b, std::vector<Row>(r, r + 6));
            Move(b);
        }
    }
    const V3 x = Rot(b.q, { 1, 0, 0 }), y = Rot(b.q, { 0, 1, 0 });
    return { std::atan2(-x.z, x.x), std::acos(std::fmax(-1.0f, std::fmin(1.0f, y.y))) };
}
// Two hands, the bucket at 5 kg, the same path as one hand. way 0 = test 43 (its own place each, the wrists read back), 1 = its own place each, 2 = one place.
struct Two { float worstN = 0, restN = 0, offTarget = 0, offPalm = 0, shake = 0, spin = 0; };
static Two TwoHold(int way)
{
    Prop p = kProps[0];
    p.kg = 5.0f;
    Body b = Make(p);
    const V3 loc[2] = { { -0.19f, 0.18f, 0.0f }, { 0.19f, 0.18f, 0.0f } };
    b.pos = Sub(HandAt(0), { 0, 0.18f, 0 });
    Drive d[2];
    TwoHands two;
    V3 was[2], vel[2], restAt;
    Two o;
    float acc = 0.0f;
    int n = 0;
    for (float t = 0.0f; t < 6.4f; t += 1.0f / 90.0f, ++n) {
        const Q real = HandTurn(t);
        V3 palm[2], at[2];
        Q hq[2];
        for (int h = 0; h < 2; ++h) {
            palm[h] = Add(Add(HandAt(t), Rot(real, { h ? 0.16f : -0.16f, 0, 0 })), { Noise(n, 1 + h), Noise(n, 3 + h), Noise(n, 5 + h) });
            hq[h] = way == 0 ? b.q : real;
        }
        if (!n) { TwoHandsBegin(two, palm, Q{}, hq); }
        const Q ask = TwoHandsTurn(two, palm, hq);
        const V3 place = OnePlace(palm, loc, 2, ask);
        for (int h = 0; h < 2; ++h) {
            at[h] = way == 2 ? Add(place, Rot(ask, loc[h])) : palm[h];
            if (n) { vel[h] = Smooth(vel[h], Mul(Sub(at[h], was[h]), 90.0f), 1.0f / 90.0f); }
            was[h] = at[h];
            d[h].on = true; d[h].local = loc[h]; d[h].at = at[h]; d[h].vel = Asked(vel[h], kStillMps); d[h].turn = ask;
        }
        for (acc += 1.0f / 90.0f; acc >= kH; acc -= kH) {
            std::vector<Row> r(12);
            std::vector<float> f;
            Rows(d[0], b, kH, r.data());
            Rows(d[1], b, kH, r.data() + 6);
            b.v.y -= 9.81f * kH;
            Solve(b, r, &f);
            Move(b);
            for (int h = 0; h < 2; ++h) {
                const float N = Len({ f[6 * h], f[6 * h + 1], f[6 * h + 2] });
                const V3 pt = Add(b.pos, Rot(b.q, loc[h]));
                o.worstN = std::fmax(o.worstN, N);
                if (t > 5.4f) { o.restN = std::fmax(o.restN, N); o.offTarget = std::fmax(o.offTarget, Far(pt, at[h])); o.offPalm = std::fmax(o.offPalm, Far(pt, palm[h])); }
            }
            if (t > 5.4f) { if (Len(restAt) == 0.0f) { restAt = b.pos; } o.shake = std::fmax(o.shake, Far(b.pos, restAt)); o.spin = std::fmax(o.spin, Len(b.w)); }
        }
    }
    return o;
}

// K2: two hands STAND STILL with a real hand's tremble (mm each, 1 deg of wrist), on props of several weights, `tipped` = the prop has been turned that far
// round from how it was taken. calm = the new hold. Judge: the spin, as the log's median of one-second peaks, and the pull.
struct Still { float spin = 0, pull = 0, off = 0; };
static float Rnd();
// PX3: ONE hand with real tracking noise (mm rms on each axis, and the wrist that goes with it). w > 0: it moves to and fro, 0 = it stands. follow = the new hold.
struct OneH { float shake = 0, turn = 0, lagMs = 0; };
static OneH OneHand(const Prop& p, float hz, float mm, float amp, float w, bool follow)
{
    Body b = Make(p);
    b.pos = Sub({ 0, 1.2f, 0 }, p.grip);
    Drive d;
    d.on = true;
    d.local = p.grip;
    Follow f;
    V3 was, vs, ws, sum;
    Q wasQ;
    std::vector<V3> pts;
    float acc = 0, ss = 0, sc = 0, cc = 0, xs = 0, xc = 0, turn = 0;
    const float dt = 1.0f / hz;
    const auto gauss = [] { return 0.5f * (Rnd() + Rnd() + Rnd() + Rnd()) * 1.7320508f; };   // rms 1
    for (int n = 0; n * dt < 6.0f; ++n) {
        const float t = n * dt;
        V3 palm = { amp * std::sin(w * t) + 0.001f * mm * gauss(), 1.2f + 0.001f * mm * gauss(), 0.001f * mm * gauss() };
        Q hq = Exp({ 0.004f * mm * gauss(), 0.004f * mm * gauss(), 0.004f * mm * gauss() });
        if (follow) { FollowStep(f, palm, hq, n ? dt : 0.0f); palm = f.at; hq = f.turn; }
        if (n) { vs = Smooth(vs, Mul(Sub(palm, was), hz), dt); ws = Smooth(ws, Mul(Log(MulQ(hq, Conj(wasQ))), hz), dt); }
        was = palm;
        wasQ = hq;
        d.at = palm; d.vel = Asked(vs, kStillMps); d.turn = hq; d.spin = Asked(ws, kStillRadS);
        for (acc += dt; acc >= kH; acc -= kH) {
            Row r[6];
            CHECK(Rows(d, b, kH, r));
            b.v.y -= 9.81f * kH;
            Solve(b, std::vector<Row>(r, r + 6), nullptr, 60);
            const Q q0 = b.q;
            Move(b);
            if (t < 1.0f) { continue; }
            const V3 at = Add(b.pos, Rot(b.q, p.grip));
            pts.push_back(at);
            sum = Add(sum, at);
            const float s = std::sin(w * t), c = std::cos(w * t), g = Len(Log(MulQ(b.q, Conj(q0))));
            ss += s * s; sc += s * c; cc += c * c; xs += at.x * s; xc += at.x * c; turn += g * g;
        }
    }
    OneH o;
    const float N = static_cast<float>(pts.size()), D = ss * cc - sc * sc;
    if (w > 0.0f) { o.lagMs = 1000.0f / w * std::atan2(-(xc * ss - xs * sc) / D, (xs * cc - xc * sc) / D); }
    for (const V3& x : pts) { const V3 y = Sub(x, Mul(sum, 1.0f / N)); o.shake += Dot(y, y); }
    o.shake = 1000.0f * std::sqrt(o.shake / N);
    o.turn = 57.3f * std::sqrt(turn / N);
    return o;
}
static void one_hand_is_calm()
{
    for (const Prop& p : { kProps[0], kProps[1] }) {
        for (const float hz : { 60.0f, 90.0f }) {
            const OneH a = OneHand(p, hz, 2.0f, 0, 0, false), b = OneHand(p, hz, 2.0f, 0, 0, true);
            const OneH s0 = OneHand(p, hz, 1.0f, 0.16f, 1.57f, false), s1 = OneHand(p, hz, 1.0f, 0.16f, 1.57f, true), q0 = OneHand(p, hz, 1.0f, 0.25f, 5.0f, false), q1 = OneHand(p, hz, 1.0f, 0.25f, 5.0f, true);
            std::printf("  %s %.0f Hz, one hand: shakes %.2f -> %.2f mm, turns %.3f -> %.3f deg a step | lag slow %.0f -> %.0f ms, quick %.0f -> %.0f ms\n", p.name, hz, a.shake, b.shake, a.turn, b.turn,
                        s0.lagMs, s1.lagMs, q0.lagMs, q1.lagMs);
            CHECK(b.shake < 0.7f * a.shake && b.turn < 0.6f * a.turn);
            CHECK(s1.lagMs < s0.lagMs + 10.0f && q1.lagMs < q0.lagMs + 5.0f);
        }
    }
    Follow f;
    FollowStep(f, { 0, 1, 0 }, Q{}, 0.011f);
    FollowStep(f, { 1, 1, 0 }, Q{}, 0.011f);   // a jump (a turn of the player): there at once
    CHECK(Far(f.at, { 1, 1, 0 }) < 0.02f);
    FollowStep(f, { NAN, 1, 0 }, Q{}, 0.011f);
    FollowStep(f, { 1, 1, 0 }, Q{}, 0.011f);
    CHECK(Finite(f.at) && Far(f.at, { 1, 1, 0 }) < 1e-4f);
}
static float Rnd() { static unsigned s = 7u; s = s * 1664525u + 1013904223u; return (s >> 8) / 8388608.0f - 1.0f; }
static Still StillHold(const Prop& p, bool calm, float tipped, bool caught)
{
    Body b = Make(p);
    const V3 loc[2] = { { -0.5f * p.sx, 0.1f, 0 }, { 0.5f * p.sx, 0.1f, 0 } };
    b.pos = { 0, 1.2f, 0 };
    Drive d[2];
    TwoHands two;
    Follow still;
    Ease ease[2];
    V3 was[2], vel[2], mid0, midVel, spinV;
    Q asked;
    std::vector<float> peaks;
    float acc = 0, peak = 0, next = 2.0f;
    Still o;
    for (int n = 0; n < 900; ++n) {
        const float t = n / 90.0f, dt = 1.0f / 90.0f, u = std::fmin(1.0f, t / 1.5f);
        const Q real = Exp({ 0, 0, tipped * u });
        V3 palm[2];
        Q hq[2];
        for (int h = 0; h < 2; ++h) {
            palm[h] = Add(Add({ 0, 1.3f - (caught ? 0.3f * u : 0.0f), 0 }, Rot(real, { h ? 0.45f * p.sx : -0.45f * p.sx, 0, 0 })), { 0.0015f * Rnd(), 0.0015f * Rnd(), 0.0015f * Rnd() });
            hq[h] = MulQ(Exp({ 0.012f * Rnd(), 0.012f * Rnd(), 0.012f * Rnd() }), real);
        }
        if (!n) { TwoHandsBegin(two, palm, Q{}, hq); }
        Q ask = TwoHandsTurn(two, palm, hq);
        if (calm) {
            TwoHandsRebase(two, palm, ask, hq);
            const V3 m = Mul(Add(palm[0], palm[1]), 0.5f);
            FollowStep(still, m, ask, n ? dt : 0.0f);
            for (V3& x : palm) { x = Add(x, Sub(still.at, m)); }
            ask = still.turn;
        }
        const V3 place = OnePlace(palm, loc, 2, ask), mid = Add(place, Rot(ask, Mul(Add(loc[0], loc[1]), 0.5f)));
        if (n) { midVel = Smooth(midVel, Mul(Sub(mid, mid0), 90.0f), dt); spinV = Smooth(spinV, Mul(Log(MulQ(ask, Conj(asked))), 90.0f), dt); }
        mid0 = mid;
        asked = ask;
        for (int h = 0; h < 2; ++h) {
            const V3 at = Add(place, Rot(ask, loc[h]));
            if (n) { vel[h] = Smooth(vel[h], Mul(Sub(at, was[h]), 90.0f), dt); }
            was[h] = at;
            d[h].on = true; d[h].local = loc[h]; d[h].at = at; d[h].turn = ask; d[h].spin = Asked(spinV, kStillRadS); d[h].vel = Asked(vel[h], kStillMps);
            if (calm) {
                d[h].vel = Add(Asked(midVel, kStillMps), Cross(d[h].spin, Sub(at, mid)));
                d[h].turns = h ? Turns::None : Turns::About;
                d[h].axis = Norm(Sub(loc[1 - h], loc[h]));
                d[h].torqueNm = 50.0f;
                d[h].forceN = EasedN(ease[h], Far(Add(b.pos, Rot(b.q, loc[h])), at), p.kg, 420.0f, static_cast<uint64_t>(n * 11 + 1000), dt);
            }
        }
        for (acc += dt; acc >= kH; acc -= kH) {
            std::vector<Row> r(12);
            std::vector<float> f;
            CHECK(Rows(d[0], b, kH, r.data()) && Rows(d[1], b, kH, r.data() + 6));
            if (caught) {   // two legs on a hard floor, like the engine's contacts
                for (float x : { -0.4f, 0.4f }) {
                    const V3 arm = Rot(b.q, { x * p.sx, -0.5f * p.sy, 0 });
                    Row g;
                    g.l = { 0, 1, 0 };
                    g.a = Cross(arm, g.l);
                    const float deep = (1.2f - 0.5f * p.sy) - (b.pos.y + arm.y);
                    g.c = deep > 0 ? 0.2f * deep / kH : deep / kH;
                    g.cfm = 1e-5f;
                    g.hi = 1e6f;
                    r.push_back(g);
                }
            }
            b.v.y -= 9.81f * kH;
            Solve(b, r, &f);
            Move(b);
            if (t > 2.0f) {
                peak = std::fmax(peak, Len(b.w));
                for (int h = 0; h < 2; ++h) { o.pull = std::fmax(o.pull, Len({ f[6 * h], f[6 * h + 1], f[6 * h + 2] })); o.off = std::fmax(o.off, Far(Add(b.pos, Rot(b.q, loc[h])), d[h].at)); }
            }
        }
        if (t >= next + 1.0f) { peaks.push_back(peak); peak = 0; next += 1.0f; }
    }
    for (size_t i = 0; i < peaks.size(); ++i) { for (size_t j = i + 1; j < peaks.size(); ++j) { if (peaks[j] < peaks[i]) { std::swap(peaks[i], peaks[j]); } } }
    o.spin = peaks[peaks.size() / 2];
    return o;
}
// K3: the hands ask for a place IN the chest; the player's body, as a second joint on the same prop, keeps it out. Returns the deepest it got (m, after 0.5 s).
static float Leaning(const Prop& p, bool back, float* shake)
{
    Body b = Make(p);
    b.pos = { 0, 1.2f, -0.6f };
    Drive d, s;
    d.on = true;
    d.at = { 0, 1.2f, -0.20f };
    s.on = s.backstop = true;
    s.forceN = 1500.0f;
    float deep = -9.0f, lo = 9.0f, hi = -9.0f;
    for (int n = 0; n < 200; ++n) {   // the chest's skin is the plane z = -0.15, the prop's near face is met at two heights
        s.nTouch = 0;
        for (float y : { -0.1f, 0.1f }) { s.touch[s.nTouch++] = { { 0, y, 0.5f * p.sz }, { 0, 1.2f + y, -0.15f }, { 0, 0, -1 } }; }
        std::vector<Row> r(12);
        CHECK(Rows(d, b, kH, r.data()));
        if (back) { CHECK(Rows(s, b, kH, r.data() + 6)); } else { r.resize(6); }
        b.v.y -= 9.81f * kH;
        Solve(b, r);
        Move(b);
        if (n > 25) { deep = std::fmax(deep, b.pos.z + 0.5f * p.sz + 0.15f); }
        if (n > 150) { lo = std::fmin(lo, b.pos.z); hi = std::fmax(hi, b.pos.z); }
    }
    *shake = hi - lo;
    return deep;
}

// ==== CY1: the game as it really runs (engine +327520): uneven frames, 50 Hz steps until the physics' clock is past the frame's, the picture between the last two
// steps, THEN our update. now = false: the hold as it was in test 22. ====
struct Swing1 { const char* name; float mps, radS; int way; float walk; };   // way 0 = to and fro, 1 = goes 0.7 s, stands 0.5 s
struct Seen { float mean = 0, worst = 0, turn = 0, late = 0, over = 0; };        // m: the mean of each second's worst, the worst; deg; the arm's lateness, s; past the stop, m
static const Prop kCarried[] = {
    { "bucket 1.2 kg", 1.2f, 0.39f, 0.40f, 0.37f, true, { 0.19f, 0.18f, 0.0f } }, { "chair 4 kg", 4.0f, 0.50f, 0.90f, 0.50f, false, { 0.25f, 0.20f, 0.0f } },
    { "block 16 kg", 16.0f, 0.40f, 0.20f, 0.20f, false, { 0.20f, 0.0f, 0.0f } },  { "bush 18 kg", 18.0f, 0.60f, 0.90f, 0.60f, true, { 0.20f, 0.10f, 0.0f } },
    { "palm 40 kg", 40.0f, 0.50f, 1.40f, 0.50f, true, { 0.20f, 0.10f, 0.0f } },
};
static V3 PathAt(float t, const Swing1& s)
{
    if (!s.way) { const float w = 4.0f, a = s.mps / w / 1.14f; return { a * std::sin(w * t), 1.2f + 0.3f * a * std::sin(1.7f * w * t + 0.5f), 0.3f * a * std::sin(0.6f * w * t) }; }
    const int k = static_cast<int>(t / 1.2f);
    const float u = std::fmin(1.0f, (t - 1.2f * k) / 0.7f), d = s.mps * 0.7f / 1.875f, m = u * u * u * (10.0f - 15.0f * u + 6.0f * u * u);
    return { (k & 1) ? d * (1.0f - m) : d * m, 1.2f, 0.0f };
}
static Q PathTurn(float t, float radS) { return Exp({ 0.3f * radS / 4.0f * std::sin(4.0f * t), radS / 4.0f * std::sin(4.0f * t), 0.0f }); }
static Seen Play(const Prop& p, int hands, const Swing1& s, bool now, float noiseMm, int pace)
{
    static const int kPace[3][8] = { { 2, 2, 2, 1, 2, 3, 2, 2 }, { 1, 1, 1, 1, 1, 1, 1, 1 }, { 2, 1, 2, 2, 3, 1, 2, 1 } };   // of 90 Hz: 45 / 90 / 55 pictures a second
    Body b = Make(p), before;
    const V3 loc[2] = { p.grip, { -p.grip.x, p.grip.y, p.grip.z } }, held = hands == 2 ? V3{ 0, p.grip.y, 0 } : p.grip;
    b.pos = Sub(PathAt(0, s), held);
    before = b;
    Drive d[2];
    Follow f;
    Use use;
    ArmLag arm;
    V3 was[2], vel[2], mid0, midVel, spin;
    Q asked;
    float T = 0, P = 0, ahead = 0.5f * kH, sum = 0, sec = 0, next = 3.0f;
    int secs = 0;
    Seen o;
    for (int n = 0; T < 7.1f; ++n) {
        const float dt = kPace[pace][n % 8] / 90.0f;
        T += dt;
        unsigned steps = 0;
        for (; P <= T; P += kH, ++steps) {
            before = b;
            std::vector<Row> r(6 * hands);
            for (int h = 0; h < hands; ++h) { Rows(Led(d[h], steps, kH), b, kH, r.data() + 6 * h); }
            b.v.y -= 9.81f * kH;
            Solve(b, r, nullptr, 80);
            Move(b);
        }
        const float u = 1.0f - (P - T) / kH;
        const V3 pos = Add(before.pos, Mul(Sub(b.pos, before.pos), u));
        const Q turn = NormQ(MulQ(Exp(Mul(Log(MulQ(b.q, Conj(before.q))), u)), before.q));
        const V3 hand = Add(PathAt(T, s), { s.walk * T, 0, 0 });
        const Q hq = PathTurn(T, s.radS);
        ahead = AheadStep(ahead, steps, dt, kH);
        if (T > 2.0f) {
            CHECK(std::fabs(ahead - (P - T)) < 0.004f);   // found from the count of steps alone
            const V3 off = Sub(Add(pos, Rot(turn, held)), hand);
            sec = std::fmax(sec, Len(off));
            o.worst = std::fmax(o.worst, Len(off));
            o.turn = std::fmax(o.turn, 57.3f * Len(Log(MulQ(turn, Conj(hq)))));
            o.over = std::fmax(o.over, std::fmax(off.x + hand.x - s.walk * T - s.mps * 0.7f / 1.875f, -(off.x + hand.x - s.walk * T)));
            if (T > next) { sum += sec; ++secs; sec = 0; next += 1.0f; }
        }
        V3 palm[2];
        Q ask = MulQ(Exp({ 0.004f * noiseMm * Rnd(), 0.004f * noiseMm * Rnd(), 0.004f * noiseMm * Rnd() }), hq);
        for (int h = 0; h < hands; ++h) { palm[h] = Add(Add(hand, hands == 2 ? Rot(hq, { loc[h].x, 0, 0 }) : V3{}), { 0.001f * noiseMm * Rnd(), 0.001f * noiseMm * Rnd(), 0.001f * noiseMm * Rnd() }); }
        V3 mid = hands == 2 ? Mul(Add(palm[0], palm[1]), 0.5f) : palm[0];
        const V3 raw = mid;
        if (now || hands == 1) { FollowStep(f, mid, ask, n ? dt : 0.0f); mid = f.at; ask = f.turn; }
        const V3 room = Sub(mid, { s.walk * T, 0, 0 });
        const float late = now ? ArmLateS(p.kg, hands) * UseStep(use, room, n ? dt : 0.0f) : ArmLateS(p.kg, hands);
        if (T > 2.0f) { o.late = std::fmax(o.late, late); }
        const Q real = ask;
        ArmStep(arm, room, ask, late, n ? dt : 0.0f);
        ask = arm.turn;
        const V3 by = Add(Sub(mid, raw), Sub(arm.at, room));
        for (int h = 0; h < hands; ++h) { palm[h] = Add(palm[h], by); if (hands == 2) { palm[h] = Add(Add(raw, by), Rot(MulQ(ask, Conj(real)), Sub(palm[h], Add(raw, by)))); } }
        const V3 place = OnePlace(palm, loc, hands, ask), middle = Add(place, Rot(ask, held));
        const float tau = now ? kHoldTauS : 0.015f;
        if (n) { midVel = Smooth(midVel, Mul(Sub(middle, mid0), 1.0f / dt), dt, tau); spin = Smooth(spin, Mul(Log(MulQ(ask, Conj(asked))), 1.0f / dt), dt, tau); }
        mid0 = middle;
        asked = ask;
        const Firm firm = FirmHold(p.kg, Len(p.grip), hands, 420.0f, 25.0f);
        for (int h = 0; h < hands; ++h) {
            const V3 at = Add(place, Rot(ask, loc[h]));
            if (n) { vel[h] = Smooth(vel[h], Mul(Sub(at, was[h]), 1.0f / dt), dt, tau); }
            was[h] = at;
            Drive& e = d[h];
            e.on = true; e.local = loc[h]; e.at = at; e.turn = ask;
            e.spin = Asked(spin, now ? kHoldStillRadS : kStillRadS);
            e.vel = Asked(vel[h], now ? kHoldStillMps : kStillMps);
            e.forceN = now ? firm.forceN : std::fmax(420.0f, std::fmin(1400.0f, 25.0f * p.kg * (hands > 1 ? 0.65f : 1.0f)));
            e.torqueNm = now ? firm.torqueNm : std::fmax(25.0f, std::fmin(400.0f, 1.6f * 9.81f * p.kg * Len(p.grip) * (hands > 1 ? 0.65f : 1.0f)));
            if (now) { e.lead = true; e.ahead = ahead; e.hz = kHoldHz; e.turnHz = kHoldTurnHz; }
            if (hands == 2) {
                e.vel = Add(Asked(midVel, now ? kHoldStillMps : kStillMps), Cross(e.spin, Sub(at, middle)));
                e.turns = h ? Turns::None : Turns::About;
                e.axis = Norm(Sub(loc[1 - h], loc[h]));
                e.torqueNm *= 2.0f;
            }
        }
    }
    o.mean = secs ? sum / secs : 0.0f;
    return o;
}
static void it_stays_with_the_hand()
{
    static const Swing1 kCalm[] = { { "carry 1 m/s", 1.0f, 1.0f, 0, 0.0f }, { "stop and go", 1.0f, 0.0f, 1, 0.0f }, { "walk 3 m/s", 0.6f, 1.0f, 0, 3.0f } };
    static const Swing1 kSwing[] = { { "swing 5 m/s", 5.0f, 4.0f, 0, 0.0f } };
    std::printf("CY1, 45 uneven pictures a second: the mean of each second's worst, was -> now (worst, turn)\n");
    for (const Prop& p : kCarried) {
        for (int hands = p.kg > 20.0f ? 2 : 1; hands <= 2; ++hands) {
            std::printf("  %-13s %d hand%s", p.name, hands, hands > 1 ? "s" : " ");
            for (const Swing1& s : kCalm) {
                const Seen a = Play(p, hands, s, false, 1.0f, 0), b = Play(p, hands, s, true, 1.0f, 0), clean = Play(p, hands, s, true, 0.0f, 0), fast = Play(p, hands, s, true, 1.0f, 1), odd = Play(p, hands, s, true, 1.0f, 2);
                std::printf(" | %s %3.0f -> %2.0f (%2.0f, %.1f deg; clean %.1f, %.1f)", s.name, a.mean * 1e3f, b.mean * 1e3f, b.worst * 1e3f, b.turn, clean.worst * 1e3f, clean.turn);
                CHECK(clean.worst < 0.015f && clean.turn < 3.0f);                                           // the brief's: 15 mm and 3 deg
                CHECK(b.mean < 0.015f && fast.mean < 0.015f && odd.mean < 0.015f && b.worst < 0.022f && b.turn < 3.0f);   // ... and with 1 mm of tracking noise
                CHECK(b.late == 0.0f && a.mean > 1.8f * b.mean);
                if (s.way) { CHECK(clean.over < 0.010f && b.over < 0.012f); }                             // nothing swings past the stop
            }
            for (const Swing1& s : kSwing) {
                const Seen b = Play(p, hands, s, true, 1.0f, 0);
                std::printf(" | %s %3.0f mm behind, the arm %.0f of %.0f ms late", s.name, b.mean * 1e3f, b.late * 1e3f, ArmLateS(p.kg, hands) * 1e3f);
                if (ArmLateS(p.kg, hands) > 0.0f) { CHECK(b.late > 0.6f * ArmLateS(p.kg, hands)); } else { CHECK(b.late == 0.0f); }   // the weight is there when it is USED
                CHECK(b.mean < 0.40f);
            }
            std::printf("\n");
        }
    }
    // the lateness: nothing below 1.5 m/s, all of it at 4 and more, and never a jump
    for (const float v : { 1.4f, 4.5f }) {
        Use s;
        float last = 0, step = 0;
        for (int i = 0; i < 180; ++i) { UseStep(s, { i < 90 ? v * i / 90.0f : v * 89.0f / 90.0f, 1, 0 }, i ? 1.0f / 90.0f : 0.0f); step = std::fmax(step, std::fabs(s.u - last)); last = s.u; if (i == 89) { CHECK(v < 1.5f ? s.u == 0.0f : s.u > 0.98f); } }
        CHECK(step < 0.12f && s.u < 0.01f);
    }
    // a snap turn is no speed; the clock's walls; no asking further ahead than kLeadMostS
    Follow f;
    FollowStep(f, { 0, 1, 0 }, Q{}, 0.0f);
    for (int i = 1; i < 30; ++i) { FollowStep(f, { 0.01f * i, 1, 0 }, Q{}, 0.011f); }
    FollowStep(f, { 0.30f, 1, 0.6f }, Exp({ 0, 0.8f, 0 }), 0.011f);
    CHECK(Far(f.at, { 0.30f, 1, 0.6f }) < 1e-5f && std::fabs(f.vel.x - 0.91f) < 0.05f && std::fabs(f.vel.z) < 0.01f && Len(f.spin) < 0.01f);
    CHECK(AheadStep(0.01f, 0, 0.5f, kH) == 0.0f && AheadStep(0.01f, 9, 0.011f, kH) == kH && std::fabs(AheadStep(0.01f, 1, 0.022f, kH) - 0.008f) < 1e-6f);
    Drive d;
    d.vel = { 1, 0, 0 };
    d.ahead = 0.01f;
    CHECK(Led(d, 1, kH).at.x == 0.0f);
    d.lead = true;
    CHECK(std::fabs(Led(d, 1, kH).at.x - 0.03f) < 1e-6f && std::fabs(Led(d, 50, kH).at.x - kLeadMostS) < 1e-6f);
    d.backstop = true;
    CHECK(Led(d, 1, kH).at.x == 0.0f);
}

// ==== WK1: the same, as test 25 played it: the palm that is read is LAST frame's, and our clock runs unevenly against the game's ====
struct Walked { float worst = 0, jerk = 0, speed = 0; };   // m off the drawn hand; m from one picture to the next (rms); the most the asked speed was wrong, m/s
static float WalkAt(float t, float mps)   // stands 1 s, starts in 0.2 s, walks, stops at 5 s
{
    const auto ramp = [](float x) { return x <= 0.0f ? 0.0f : x >= 0.2f ? x - 0.1f : 0.5f * x * x / 0.2f; };
    return mps * (ramp(t - 1.0f) - ramp(t - 5.0f));
}
static Walked Walk(const Prop& p, float mps, bool now, float clockMs)
{
    static const int kPace[8] = { 2, 1, 2, 2, 1, 2, 1, 2 };
    Body b = Make(p), before;
    const V3 stand = { 0, 1.2f, 0 };
    b.pos = Sub(stand, p.grip);
    before = b;
    Drive d;
    Follow f;
    Base base;
    V3 palmWas = stand, tgtWas, vel, lastOff;
    Q asked;
    float T = 0, P = 0, ahead = 0.5f * kH, clockWas = 0, sq = 0;
    int n2 = 0;
    Walked o;
    for (int n = 0; T < 6.0f; ++n) {
        T += kPace[n % 8] / 90.0f;
        const float clock = T + 0.001f * clockMs * Rnd(), dt = n ? std::fmax(0.003f, clock - clockWas) : 0.0f;
        clockWas = clock;
        unsigned steps = 0;
        for (; P <= T; P += kH, ++steps) {
            before = b;
            std::vector<Row> r(6);
            Rows(Led(d, steps, kH), b, kH, r.data());
            b.v.y -= 9.81f * kH;
            Solve(b, r, nullptr, 80);
            Move(b);
        }
        const float u = 1.0f - (P - T) / kH;
        const V3 pos = Add(before.pos, Mul(Sub(b.pos, before.pos), u));
        const Q turn = NormQ(MulQ(Exp(Mul(Log(MulQ(b.q, Conj(before.q))), u)), before.q));
        const V3 me = { WalkAt(T, mps), 0, 0 }, hand = Add(me, Add(stand, { 0.03f * std::sin(5.0f * T), 0.02f * std::sin(9.0f * T), 0 }));   // a walking arm
        const V3 drawn = Add(pos, Rot(turn, p.grip)), point = Add(b.pos, Rot(b.q, p.grip)), off = Sub(drawn, hand);
        if (T > 0.8f) {
            o.worst = std::fmax(o.worst, Len(off));
            sq += Dot(Sub(off, lastOff), Sub(off, lastOff));
            ++n2;
        }
        lastOff = off;
        // ---- our update: the palm of the LAST frame's arms ----
        V3 palm = palmWas;
        palmWas = Add(hand, { 0.001f * Rnd(), 0.001f * Rnd(), 0.001f * Rnd() });
        ahead = AheadStep(ahead, steps, dt, kH);
        BaseStep(base, me, dt);
        if (now) {
            palm = Add(palm, base.moved);
            AheadSeen(&ahead, point, drawn, Add(b.v, Cross(b.w, Rot(b.q, p.grip))), kH);
        }
        const V3 from = now ? base.at : V3{};
        FollowStep(f, Sub(palm, from), Q{}, dt);
        const V3 tgt = f.at;
        if (n) { vel = Smooth(vel, Real(Mul(Sub(tgt, tgtWas), 1.0f / dt), kMostMps), dt, kHoldTauS); }
        tgtWas = tgt;
        const Firm firm = FirmHold(p.kg, Len(p.grip), 1, 420.0f, 25.0f);
        d.on = true; d.local = p.grip; d.at = Add(tgt, from); d.turn = f.turn; d.lead = true; d.ahead = ahead; d.hz = kHoldHz; d.turnHz = kHoldTurnHz;
        d.vel = now ? Add(Asked(vel, kHoldStillMps), base.vel) : Asked(vel, kHoldStillMps);
        d.forceN = firm.forceN; d.torqueNm = firm.torqueNm;
        if (T > 1.4f && T < 4.8f) { o.speed = std::fmax(o.speed, std::fabs(d.vel.x - mps)); }
    }
    o.jerk = std::sqrt(sq / static_cast<float>(n2 ? n2 : 1));
    return o;
}
static void it_walks_with_the_player()
{
    std::printf("WK1, walking, last frame's palm, a clock 3 ms uneven: off the drawn hand / from one picture to the next / the speed wrong by, was -> now\n");
    for (const Prop& p : kCarried) {
        if (p.kg > 20.0f) { continue; }
        for (const float mps : { 0.0f, 3.0f, 5.5f }) {
            const Walked a = Walk(p, mps, false, 3.0f), b = Walk(p, mps, true, 3.0f);
            std::printf("  %-13s %.1f m/s | %3.0f -> %2.0f mm | %4.1f -> %3.1f mm | %.1f -> %.1f m/s\n", p.name, mps, a.worst * 1e3f, b.worst * 1e3f, a.jerk * 1e3f, b.jerk * 1e3f, a.speed, b.speed);
            if (mps > 0.0f) { CHECK(b.worst < 0.5f * a.worst && b.jerk < 0.5f * a.jerk && b.speed < 0.5f * a.speed); } else { CHECK(b.worst < 0.02f && b.jerk < 0.004f); }
        }
    }
    Base s;
    BaseStep(s, { 1, 0, 0 }, 0.0f);
    CHECK(s.on && Len(s.vel) == 0.0f && Len(s.moved) == 0.0f);
    BaseStep(s, { 9, 0, 0 }, 0.016f);   // a teleport: neither a speed nor a way to catch up
    CHECK(Len(s.vel) == 0.0f && Len(s.moved) == 0.0f && s.at.x == 9.0f);
    float t = 0.5f;
    CHECK(!AheadSeen(&t, { 0.01f, 0, 0 }, {}, { 0.5f, 0, 0 }, kH) && t == 0.5f);
    CHECK(AheadSeen(&t, { 0.03f, 0, 0 }, {}, { 3, 0, 0 }, kH) && std::fabs(t - 0.01f) < 1e-6f);
    CHECK(!AheadSeen(&t, { 0.30f, 0, 0 }, {}, { 3, 0, 0 }, kH));
}

int main()
{
    one_hand_is_calm();
    it_stays_with_the_hand();
    it_walks_with_the_player();
    // ---- rotations ----
    CHECK(Far(Rot(Exp({ 0, 1.5707963f, 0 }), { 1, 0, 0 }), { 0, 0, -1 }) < 1e-5f);
    CHECK(Far(Log(Exp({ 0.3f, -0.8f, 0.2f })), { 0.3f, -0.8f, 0.2f }) < 1e-5f);
    const float m90[9] = { 0, 0, 1, 0, 1, 0, -1, 0, 0 };   // +90 about y
    CHECK(Far(Log(FromR(m90)), { 0, 1.5707963f, 0 }) < 1e-4f);
    float back[9];
    ToR(FromR(m90), back);
    for (int k = 0; k < 9; ++k) { CHECK(std::fabs(back[k] - m90[k]) < 1e-5f); }
    const float m180[9] = { -1, 0, 0, 0, 1, 0, 0, 0, -1 };
    CHECK(std::fabs(Len(Log(FromR(m180))) - 3.14159f) < 1e-3f);
    CHECK(Far(Rot(Swing({ 1, 0, 0 }, { 0, 1, 0 }), { 1, 0, 0 }), { 0, 1, 0 }) < 1e-5f && Far(Rot(Swing({ 1, 0, 0 }, { -1, 0, 0 }), { 1, 0, 0 }), { -1, 0, 0 }) < 1e-3f);

    // ---- the rows: bad numbers do nothing; push-only never lifts; the limits hold ----
    {
        Body b = Make(kProps[1]);
        Drive d;
        Row r[6];
        CHECK(!Rows(d, b, kH, r) && r[0].lo == 0.0f && r[0].hi == 0.0f);   // off
        d.on = true;
        d.at = { NAN, 0, 0 };
        CHECK(!Rows(d, b, kH, r) && r[1].hi == 0.0f && std::isfinite(r[1].c));
        d.at = { 0, 5, 0 };
        d.noLift = true;
        CHECK(Rows(d, b, kH, r) && r[1].hi == 0.0f && r[1].lo < 0.0f && r[0].hi > 0.0f);
        d.noLift = false;
        CHECK(Rows(d, b, kH, r) && std::fabs(r[1].hi - kDampRoom * d.forceN) < 0.01f && std::fabs(r[4].hi - kTurnRoom * d.torqueNm) < 0.01f);
        b.mass = 0.0f;
        CHECK(!Rows(d, b, kH, r));
    }

    // ---- the four test objects, against the hold that shook ----
    std::printf("%-13s | hold | behind while moving | overshoot | settles | stops swinging | at rest: off / shake | spin\n", "90 Hz, 50 Hz steps");
    for (const Prop& p : kProps) {
        const Run n = NewHold(p, 90.0f, true);
        std::printf("%-13s | new  | %4.0f mm | %3.0f mm | %.2f s | %.2f s | %4.1f / %.2f mm | %.1f rad/s\n", p.name, n.err * 1e3f, n.over * 1e3f, n.settle, n.quiet, n.rest * 1e3f, n.shake * 1e3f, n.spin);
        CHECK(n.shake < 0.002f);      // still in the hand: under 2 mm
        CHECK(n.rest < 0.03f);        // and where the hand is
        CHECK(n.over < 0.035f);
        CHECK(n.settle < 0.6f && n.quiet < 5.0f);
        for (float hz : { 45.0f, 72.0f, 120.0f }) { const Run f = NewHold(p, hz, true); CHECK(f.shake < 0.003f && f.over < 0.04f); }
    }

    // ---- the light hold that shook: which of its conditions makes it ring (it is the same for every weight) ----
    for (float hz : { 72.0f, 90.0f, 120.0f }) {
        for (int k = 0; k < 8; ++k) {
            static const Old c[8] = { {}, { true }, { false, 1 }, { true, 1 }, { false, 2 }, { true, 2 }, { true, 1, 1.5f }, { true, 1, 2.0f } };
            const Run o = OldHold(kProps[1], hz, c[k]);
            std::printf("old hold %3.0f Hz, clock %s, %d steps late, mass x%.1f: worst %4.0f mm, at rest %5.1f mm, shake %6.2f mm, %.0f back-offs\n", hz, c[k].clock ? "coarse" : "exact ",
                        c[k].late, c[k].massOff, o.err * 1e3f, o.rest * 1e3f, o.shake * 1e3f, o.over);
        }
    }

    // ---- heavier than a hand can lift: it sinks, it does not shake, and it slips ----
    {
        const Prop red = { "barrel 120 kg", 120.0f, 0.6f, 0.9f, 0.6f, true, { 0.30f, 0.43f, 0.0f } };
        const Run n = NewHold(red, 90.0f, false);
        CHECK(n.rest > kTornM);
        uint64_t since = 0;
        CHECK(!Slips(since, 0.3f, 1000) && !Slips(since, 0.5f, 1010) && !Slips(since, 0.5f, 1200) && Slips(since, 0.5f, 1400));
        CHECK(!Slips(since, 0.1f, 1500) && since == 0 && Slips(since, 0.9f, 1510) && Slips(since, NAN, 1510));
    }

    // ---- two hands: the line between them turns the prop, and the wrists about it ----
    {
        TwoHands t;
        const Q still[2];
        const V3 a[2] = { { -0.3f, 1, 0 }, { 0.3f, 1, 0 } }, near2[2] = { { 0, 1, 0 }, { 0.05f, 1, 0 } };
        CHECK(!TwoHandsBegin(t, near2, Q{}, still) && !t.on);
        CHECK(TwoHandsBegin(t, a, Q{}, still) && t.on);
        const V3 tip[2] = { { -0.3f, 1, 0 }, { -0.3f, 1.6f, 0 } };   // one hand over the other: 90 deg about z
        CHECK(Far(Log(TwoHandsTurn(t, tip, still)), { 0, 0, 1.5707963f }) < 1e-3f);
        const Q roll[2] = { Exp({ 0.5f, 0, 0 }), Exp({ 0.3f, 0, 0 }) };   // both wrists roll about the line: the mean
        CHECK(Far(Log(TwoHandsTurn(t, a, roll)), { 0.4f, 0, 0 }) < 1e-3f);
    }
    CHECK(Reel(0.0f) == 1.0f && Reel(0.1f) < 0.4f && Reel(0.5f) < 0.01f);
    // ---- H1: the wrist turns the prop. Test 43's hold read its own drawn hand back, so it asked the prop to be turned as it was ----
    {
        const Turned was = WristTurn(true), now = WristTurn(false);
        std::printf("the wrist turned 40 deg: the bucket turned %.0f deg and sagged %.0f deg in test 43, turns %.0f and sags %.0f now\n", was.yaw * 57.3f, was.droop * 57.3f, now.yaw * 57.3f, now.droop * 57.3f);
        CHECK(std::fabs(was.yaw) < 0.2f || was.droop > 0.5f);
        CHECK(std::fabs(now.yaw - 0.7f) < 0.03f && now.droop < 0.1f);
    }
    // ---- H1: two hands that are closer together than the points they hold ----
    std::printf("two hands on bucket_b, the palms 60 mm closer than their points | worst pull | pull at rest | point off its target | off the palm | shake | spin at rest\n");
    for (int way = 0; way < 3; ++way) {
        static const char* const kWay[3] = { "test 43", "each its own place", "one place (H1)" };
        const Two r = TwoHold(way);
        std::printf("  %-19s | %4.0f N | %4.0f N | %5.1f mm | %5.1f mm | %.2f mm | %.2f rad/s\n", kWay[way], r.worstN, r.restN, r.offTarget * 1e3f, r.offPalm * 1e3f, r.shake * 1e3f, r.spin);
        if (way == 2) { CHECK(r.offTarget < 0.03f && r.offPalm < 0.04f && r.restN < 60.0f && r.shake < 0.002f); }
    }
    {
        const V3 palm[2] = { { -0.16f, 1, 0 }, { 0.16f, 1, 0 } }, loc[2] = { { -0.19f, 0.2f, 0 }, { 0.19f, 0.2f, 0 } };
        CHECK(Far(OnePlace(palm, loc, 2, Q{}), { 0, 0.8f, 0 }) < 1e-5f && Far(OnePlace(palm, loc, 1, Q{}), { 0.03f, 0.8f, 0 }) < 1e-5f);
    }

    // ---- K2 ----
    std::printf("two hands standing still | spin (median of 1 s peaks), old -> calm | most pull, old -> calm | off its place, calm\n");
    for (const Prop& p : kProps) {
        for (int k = 0; k < 3; ++k) {
            static const char* const kHow[3] = { "as taken", "turned 170 deg", "caught on the floor" };
            const Still was = StillHold(p, false, k == 1 ? 2.97f : 0.0f, k == 2), now = StillHold(p, true, k == 1 ? 2.97f : 0.0f, k == 2);
            std::printf("  %-13s %-19s | %5.2f -> %.2f rad/s | %4.0f -> %4.0f N | %.0f mm\n", p.name, kHow[k], was.spin, now.spin, was.pull, now.pull, now.off * 1e3f);
            CHECK(now.spin < 1.5f);
            if (p.kg < 12.0f) { CHECK(now.pull < 420.0f); }
            if (k < 2) { CHECK(now.off < 0.02f); }
        }
    }
    {
        Ease e;
        uint64_t t = 1000;
        float N = 0;
        for (int i = 0; i < 10; ++i, t += 11) { N = EasedN(e, 0.05f, 5.0f, 420.0f, t, 0.011f); }
        CHECK(N == 420.0f);                                          // a blow or a quick move: all the strength
        for (int i = 0; i < 40; ++i, t += 11) { N = EasedN(e, 0.05f, 5.0f, 420.0f, t, 0.011f); }
        CHECK(N > 2.0f * 0.5f * 9.81f * 5.0f && N < 80.0f);          // caught: two hands still carry it
        for (int i = 0; i < 20; ++i, t += 11) { N = EasedN(e, 0.005f, 5.0f, 420.0f, t, 0.011f); }
        CHECK(N == 420.0f && EasedN(e, 0.2f, 20.0f, 420.0f, t, 0.011f) == 420.0f);
        Body b = Make(kProps[0]);
        Drive d;
        Row r[6];
        d.on = true;
        d.turns = Turns::None;
        CHECK(Rows(d, b, kH, r) && r[0].hi > 0 && r[3].hi == 0 && r[4].hi == 0 && r[5].hi == 0);
        d.turns = Turns::About;
        d.axis = { 1, 0, 0 };
        CHECK(Rows(d, b, kH, r) && r[3].hi > 0 && std::fabs(r[3].a.x - 1) < 1e-5f && r[4].hi == 0 && r[5].hi == 0);
        d.axis = {};
        CHECK(Rows(d, b, kH, r) && r[3].hi == 0);
        // ---- K3: the player's body as a joint ----
        d = Drive{};
        d.on = d.backstop = true;
        CHECK(Rows(d, b, kH, r) && r[0].hi == 0);                     // nothing touches: no row
        d.nTouch = 1;
        d.touch[0] = { { 0, 0, 0 }, { 0, 0, 0.5f }, { 0, 0, -1 } };   // half a metre off: it may come as fast as that
        CHECK(Rows(d, b, kH, r) && r[0].lo == 0 && r[0].hi > 0 && std::fabs(r[0].c + 25.0f) < 0.01f);
        d.touch[0].out = { NAN, 0, 0 };
        CHECK(Rows(d, b, kH, r) && r[0].hi == 0);
    }
    for (const Prop& p : kProps) {
        float s0 = 0, s1 = 0;
        const float was = Leaning(p, false, &s0), now = Leaning(p, true, &s1);
        std::printf("leaning a %-13s on the chest, the hand far behind it: %.0f mm in before, %.1f mm now, shake %.2f mm\n", p.name, was * 1e3f, now * 1e3f, s1 * 1e3f);
        CHECK(was > 0.05f && now < 0.02f && s1 < 0.002f);
    }

    // ---- G1: the hold point is on the object ----
    {
        const float mn[3] = { -0.195f, -0.2f, -0.185f }, mx[3] = { 0.195f, 0.2f, 0.185f }, sz[3] = { 0.39f, 0.40f, 0.37f };
        const heavy::Shape bucket = heavy::ClassifyShape(sz);
        CHECK(bucket.kind == heavy::Kind::Round);
        // test 41: the palm 0.42 m from the bucket's centre. The bucket has no point that far out: the hold point is on its wall
        const V3 q = OnShape(mn, mx, bucket, { 0.42f, 0.0f, 0.0f });
        CHECK(std::fabs(q.x - bucket.radius) < 1e-4f && 0.42f - q.x > 0.15f);   // and that is further than the reach: no grip
        CHECK(std::fabs(OnShape(mn, mx, bucket, { 0.15f, 0.0f, 0.0f }).x - bucket.radius) < 1e-4f);   // from inside: the near wall
        CHECK(std::fabs(OnShape(mn, mx, bucket, { 0.0f, 0.19f, 0.0f }).y - 0.2f) < 1e-4f);             // ... or the top
        const heavy::Shape box;
        CHECK(Far(OnShape(mn, mx, box, { 0.5f, 0.5f, 0.0f }), { 0.195f, 0.2f, 0.0f }) < 1e-4f);
        CHECK(Far(OnShape(mn, mx, box, { 0.18f, 0.0f, 0.0f }), { 0.195f, 0.0f, 0.0f }) < 1e-4f);
    }
    // ---- G1: the closing hand. Test 41: shoved at 12.538, gripped at 12.576 ----
    {
        Closing c;
        CHECK(MayStrike(c, 0.0f, 1000));
        CHECK(!MayStrike(c, 0.2f, 1010) && !MayStrike(c, 0.5f, 1040) && !MayStrike(c, 0.9f, 1080) && !MayStrike(c, 0.9f, 1300));
        CHECK(MayStrike(c, 0.9f, 1400));                             // it took nothing: a fist now
        CHECK(MayStrike(c, 0.05f, 1500) && !MayStrike(c, 0.3f, 1510) && MayStrike(c, 0.3f, 2300));   // a hand that rests on the grip button
    }
    // ---- G1: how far from the player's body ----
    {
        const float mn[3] = { 0.5f, 0.9f, -0.2f }, mx[3] = { 0.9f, 1.3f, 0.2f };
        CHECK(std::fabs(GapToPlayer({ 0, 0, 0 }, mn, mx) - 0.15f) < 1e-4f);
        CHECK(GapToPlayer({ 0.6f, 0, 0 }, mn, mx) < 0.0f);
        CHECK(!TouchesAgain(0.06f, 100) && TouchesAgain(0.61f, 100) && TouchesAgain(0.06f, 1600) && !TouchesAgain(0.04f, 9000));
        const float hi[3] = { -0.1f, 2.5f, -0.1f }, hi2[3] = { 0.1f, 2.7f, 0.1f };
        CHECK(std::fabs(GapToPlayer({ 0, 0, 0 }, hi, hi2) - 0.70f) < 1e-4f);
    }
    {   // test 53: the Index reports a held grip as 0.601 at least: that is shut, and it strikes again after the 300 ms, not the 700
        hold::Closing c;
        CHECK(!hold::MayStrike(c, 0.601f, 1000) && !hold::MayStrike(c, 0.601f, 1299) && hold::MayStrike(c, 0.601f, 1300));
        CHECK(hold::kShut <= 0.60f);
    }
    {   // E: a 25 kg table by its edge. With one wrist's 25 Nm it swings down under the hand; with what it takes to hold it, it stays level
        const Prop table = { "ot_table_a", 25.0f, 1.2f, 0.75f, 0.7f, false, { 0.6f, 0.0f, 0.0f } };
        float drop[2] = {}, spin[2] = {};
        for (int k = 0; k < 2; ++k) {
            Body b = Make(table);
            b.pos = Sub({ 0, 1.2f, 0 }, table.grip);
            Drive d;
            d.on = true; d.local = table.grip; d.at = { 0, 1.2f, 0 };
            const Firm f = FirmHold(table.kg, Len(table.grip), 1, 420.0f, 25.0f);
            CHECK(f.on);
            d.forceN = k ? f.forceN : 420.0f;
            d.torqueNm = k ? f.torqueNm : 25.0f;
            for (int i = 0; i < 150; ++i) {
                Row r[6];
                CHECK(Rows(d, b, kH, r));
                b.v.y -= 9.81f * kH;
                Solve(b, std::vector<Row>(r, r + 6));
                Move(b);
                drop[k] = std::fmax(drop[k], Len(Log(b.q)));
                spin[k] = std::fmax(spin[k], Len(b.w));
            }
        }
        std::printf("table 25 kg by its edge: 25 Nm turned %.2f rad, up to %.1f rad/s; firm %.2f rad, %.1f rad/s\n", drop[0], spin[0], drop[1], spin[1]);
        CHECK(drop[0] > 0.5f && drop[1] < 0.10f && spin[1] < 1.0f);
        CHECK(!FirmHold(60.0f, 0.5f, 1, 420.0f, 25.0f).on && FirmHold(60.0f, 0.5f, 1, 420.0f, 25.0f).forceN == 420.0f);   // too heavy for one hand: as before
        CHECK(FirmHold(60.0f, 0.5f, 2, 420.0f, 25.0f).on && FirmHold(3.0f, 0.1f, 1, 420.0f, 25.0f).forceN == 420.0f);
        CHECK(FirmHold(500.0f, 2.0f, 2, 5000.0f, 25.0f).torqueNm <= kFirmMostNm);
    }
    {   // the arm: a light thing is not late at all, a heavy one is, and it arrives; standing still nothing moves
        CHECK(ArmLateS(2.0f, 1) == 0.0f && ArmLateS(3.0f, 1) == 0.0f && ArmLateS(10.0f, 1) > 0.04f && ArmLateS(10.0f, 1) < 0.10f);
        CHECK(ArmLateS(25.0f, 1) > ArmLateS(25.0f, 2) && ArmLateS(200.0f, 1) <= kArmMostS);
        ArmLag a;
        ArmStep(a, { 0, 1, 0 }, Q{}, 0.15f, 0.011f);
        CHECK(Far(a.at, { 0, 1, 0 }) < 1e-6f);
        ArmStep(a, { 0.2f, 1, 0 }, Exp({ 0, 0.4f, 0 }), 0.15f, 0.011f);
        CHECK(a.at.x > 0.0f && a.at.x < 0.05f);
        for (int i = 0; i < 90; ++i) { ArmStep(a, { 0.2f, 1, 0 }, Exp({ 0, 0.4f, 0 }), 0.15f, 0.011f); }
        CHECK(Far(a.at, { 0.2f, 1, 0 }) < 0.002f && Len(Log(MulQ(a.turn, Conj(Exp({ 0, 0.4f, 0 }))))) < 0.01f);
        ArmStep(a, { 3.0f, 1, 0 }, Exp({ 0, 2.5f, 0 }), 0.15f, 0.011f);   // never further behind than kArmBehindM
        CHECK(Far(a.at, { 3.0f, 1, 0 }) < kArmBehindM + 1e-4f && Len(Log(MulQ(a.turn, Conj(Exp({ 0, 2.5f, 0 }))))) < kArmBehindRad + 1e-3f);
        ArmStep(a, { 0, 1, 0 }, Q{}, 0.0f, 0.011f);
        CHECK(Far(a.at, { 0, 1, 0 }) < 1e-6f);
    }
    {   // the walk
        CHECK(WalkScale(0.0f) == 1.0f && WalkScale(15.0f) == 1.0f && WalkScale(25.0f) < 1.0f && std::fabs(WalkScale(40.0f) - 0.92f) < 1e-5f);
        CHECK(WalkScale(30.0f) < WalkScale(25.0f) && WalkScale(500.0f) >= 1.0f - kWalkMost);
    }
    {   // the drawn hand: a tremble of the prop is not in it, a real difference comes in slowly
        Give g;
        float most = 0.0f;
        for (int i = 0; i < 200; ++i) { most = std::fmax(most, Len(Log(hold::HandTurn(g, Exp({ (i & 1) ? 0.12f : -0.12f, 0, 0 }), Q{}, 0.011f)))); }
        CHECK(most < 1e-4f);
        CHECK(Len(Log(hold::HandTurn(g, Exp({ 0.5f, 0, 0 }), Q{}, 0.011f))) < 0.06f);
        Q h;
        for (int i = 0; i < 100; ++i) { h = hold::HandTurn(g, Exp({ 0.5f, 0, 0 }), Q{}, 0.011f); }
        CHECK(std::fabs(Len(Log(h)) - (0.5f - kGiveRad)) < 0.01f);
    }
    {   // the easing on a wall, for any weight once asked for; the old limit stays the default
        Ease e;
        CHECK(EasedN(e, 0.5f, 25.0f, 600.0f, 1000, 0.011f) == 600.0f);
        float n = 600.0f;
        for (int i = 0; i < 200; ++i) { n = EasedN(e, 0.5f, 25.0f, 600.0f, 1000 + i * 11, 0.011f, 1e6f); }
        CHECK(n < 600.0f && n >= 25.0f * 9.81f);
    }
    std::printf("physhold_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

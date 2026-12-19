// weaponworld_logic.h - S1: A HELD WEAPON STOPS ON THE WORLD with its own shape (plan 2026-12-15-one-sword-one-rifle-one-hold.md, 7).
// Engine-free: the caller gives the ray. The engine has no box or sphere cast, so the shape is SAMPLES (points with a radius, each swept
// from where it was drawn last to where the hand puts it) and EDGES (lines along the weapon: what is thinner than the samples' spacing).
// The drawn weapon is the follower of weaponbody_logic.h: it was outside last update, so a sweep from there always meets the surface -
// nothing has to be remembered but the side a sample touches. Only the position is held back. Tests: tests/weaponworld_logic_test.cpp.
#pragma once
#include "weaponbody_logic.h"

namespace wworld {

using wbody::Cap; using wbody::Pose; using wbody::Dot; using wbody::Len; using wbody::Sub; using wbody::Rot; using wbody::Fin;

constexpr int   kMaxSamples = 16, kMaxEdges = 7, kMaxCons = 40, kPasses = 4;
constexpr float kSkinM = 0.004f;       // on top of a sample's radius
constexpr float kMinClearM = 0.004f;   // the least a point is kept off a surface: the next sweep must start outside
constexpr float kEaseMps = 0.40f;      // a first touch is at the point itself; the radius is made room for at this speed (no pop)
constexpr float kJumpM = 0.5f;         // the hand jumped: start again from the hand
constexpr float kLookM = 0.018f;      // a moving edge is looked at this often (the thinnest rail)
constexpr int   kMaxLooks = 14;
constexpr float kFreeS = 0.30f;        // the real weapon stands free (nothing between the body, the hand and it) this long: it goes there
constexpr float kBackMps = 6.0f;       // the way back to the hand once nothing holds it

struct Hit { bool on; float p[3], n[3]; void* owner; };
using CastFn = bool (*)(void* ctx, const float from[3], const float to[3], Hit* h);   // the first SOLID surface; n toward `from`
struct Sample { float p[3]; float r; };
struct Edge { float a[3], b[3]; };
struct Shape { Sample s[kMaxSamples]; int ns; Edge e[kMaxEdges]; int ne; };

inline void To(const Pose& x, const float l[3], float o[3]) { Rot(x.q, l, o); for (int k = 0; k < 3; ++k) { o[k] += x.p[k]; } }
inline float Dist(const float a[3], const float b[3]) { float d[3]; Sub(a, b, d); return Len(d); }

// The capsules -> samples spread over the weapon (the hand first, then always the point farthest from the ones taken) and its long lines.
inline void Reduce(const Cap* cap, int nc, float handR, Shape* o)
{
    *o = Shape{};
    o->s[o->ns++] = Sample{ { 0.0f, 0.0f, 0.0f }, handR };
    Sample all[wbody::kMaxCaps * 6];
    int n = 0;
    for (int i = 0; i < nc; ++i) {
        const int m = 1 + static_cast<int>(std::ceil(Dist(cap[i].a, cap[i].b) / 0.20f));
        for (int j = 0; j <= m && n < wbody::kMaxCaps * 6; ++j) {
            const float t = static_cast<float>(j) / m;
            Sample& x = all[n++];
            x.r = cap[i].r;
            for (int k = 0; k < 3; ++k) { x.p[k] = cap[i].a[k] + (cap[i].b[k] - cap[i].a[k]) * t; }
        }
    }
    while (o->ns < kMaxSamples) {
        int best = -1;
        float bd = 0.035f;
        for (int i = 0; i < n; ++i) {
            float d = 1.0e9f;
            for (int j = 0; j < o->ns; ++j) { d = std::fmin(d, Dist(all[i].p, o->s[j].p)); }
            if (d > bd) { bd = d; best = i; }
        }
        if (best < 0) { break; }
        o->s[o->ns++] = all[best];
    }
    // the edges: the Holder to the farthest point, then the longest capsules that are not beside one taken
    int tipS = 0;
    for (int i = 1; i < o->ns; ++i) { if (Len(o->s[i].p) > Len(o->s[tipS].p)) { tipS = i; } }
    if (tipS) { Edge& e = o->e[o->ne++]; for (int k = 0; k < 3; ++k) { e.a[k] = 0.0f; e.b[k] = o->s[tipS].p[k]; } }
    bool used[wbody::kMaxCaps] = {};
    while (o->ne < kMaxEdges) {
        int best = -1;
        float bl = 0.06f;
        for (int i = 0; i < nc; ++i) {
            const float l = Dist(cap[i].a, cap[i].b);
            if (used[i] || l <= bl) { continue; }
            bool beside = false;
            for (int j = 0; j < o->ne && !beside; ++j) {
                float c1[3], c2[3];
                beside = wbody::SegSeg(cap[i].a, cap[i].a, o->e[j].a, o->e[j].b, c1, c2) < 0.02f &&
                         wbody::SegSeg(cap[i].b, cap[i].b, o->e[j].a, o->e[j].b, c1, c2) < 0.02f;
            }
            if (beside) { used[i] = true; continue; }
            bl = l; best = i;
        }
        if (best < 0) { break; }
        used[best] = true;
        Edge& e = o->e[o->ne++];
        for (int k = 0; k < 3; ++k) { e.a[k] = cap[best].a[k]; e.b[k] = cap[best].b[k]; }
    }
}

struct State {
    bool  on;
    Pose  drawn, real;
    float n[kMaxSamples][3];     // the side a sample touched last update (its ray then reaches a radius past the point)
    bool  touch[kMaxSamples];
    float free;                  // s the real weapon has stood free while the drawn one is held
};
struct Con { float l[3], p[3], n[3], want; void* owner; bool edge; };   // the weapon's point l stays `want` off the plane p n
struct Out {
    float corr[3];               // drawn - real
    bool  on;                    // something holds the weapon
    float p[3], n[3], l[3];      // the contact that holds it furthest: on the surface, out of it; the weapon's point (Holder frame)
    float pen;                   // how far the hand has that point past where it may go
    void* owner;
    bool  edge, reset, freed;
    int   rays;
};

namespace detail {
inline void Solve(Pose& x, const Con* c, int n)
{
    for (int it = 0; it < 24; ++it) {
        float worst = 0.0f;
        for (int i = 0; i < n; ++i) {
            float q[3], d[3];
            To(x, c[i].l, q);
            Sub(q, c[i].p, d);
            const float pen = c[i].want - Dot(d, c[i].n);
            if (pen <= 1.0e-5f) { continue; }
            worst = std::fmax(worst, pen);
            for (int k = 0; k < 3; ++k) { x.p[k] += c[i].n[k] * pen; }
        }
        if (worst < 1.0e-4f) { break; }
    }
}
}  // namespace detail

// body = a point that is surely on the player's side (the drawn elbow / shoulder), nullptr = unknown
inline Out Step(State& s, const Pose& real, const Shape& w, CastFn cast, void* ctx, const float* body, float dt)
{
    Out o{};
    if (!(dt > 0.0f) || dt > 0.25f) { dt = 0.014f; }
    if (!Fin(real.p, 3) || !Fin(real.q, 4)) { s = State{}; return o; }
    auto ray = [&](const float a[3], const float b[3], Hit* h) { *h = Hit{}; if (Dist(a, b) < 1.0e-4f) { return false; } ++o.rays; return cast(ctx, a, b, h); };
    const bool start = !s.on || Dist(real.p, s.real.p) > kJumpM;
    if (start) { s = State{}; s.on = true; s.drawn = real; o.reset = true; }
    // the goal: the hand, less what is left of the hold-back
    float was[3] = {};
    if (!start) { Sub(s.drawn.p, s.real.p, was); }
    const float wl = Len(was), keep = wl > kBackMps * dt ? 1.0f - kBackMps * dt / wl : 0.0f;
    Pose x = real;
    for (int k = 0; k < 3; ++k) { x.p[k] += was[k] * keep; }
    Con c[kMaxCons];
    int nc = 0;
    float from[kMaxSamples][3];   // where each sample was: outside. At the start the hand holds it: the way goes out from there.
    for (int i = 0; i < w.ns; ++i) {
        if (start) { if (body && i == 0) { for (int k = 0; k < 3; ++k) { from[i][k] = body[k]; } } else { To(real, w.s[0].p, from[i]); } }
        else { To(s.drawn, w.s[i].p, from[i]); }
    }
    bool touched[kMaxSamples] = {};
    auto sweep = [&]() {
        for (int pass = 0; pass < kPasses; ++pass) {
            bool more = false;
            for (int i = 0; i < w.ns; ++i) {
                float to[3];
                To(x, w.s[i].p, to);
                const float R = w.s[i].r + kSkinM;
                if (s.touch[i]) { for (int k = 0; k < 3; ++k) { to[k] -= s.n[i][k] * (R + 0.005f); } }
                Hit h;
                if (!ray(from[i], to, &h)) { continue; }
                float d[3];
                Sub(from[i], h.p, d);
                const float had = Dot(d, h.n);
                const float want = std::fmin(R, std::fmax(kMinClearM, had + (start ? R : kEaseMps * dt)));
                To(x, w.s[i].p, to);
                Sub(to, h.p, d);
                for (int k = 0; k < 3; ++k) { s.n[i][k] = h.n[k]; }
                touched[i] = true;
                if (want - Dot(d, h.n) <= 1.0e-4f || nc >= kMaxCons) { continue; }
                Con& q = c[nc++];
                q = Con{};
                for (int k = 0; k < 3; ++k) { q.l[k] = w.s[i].p[k]; q.p[k] = h.p[k]; q.n[k] = h.n[k]; }
                q.want = want; q.owner = h.owner;
                more = true;
            }
            if (!more) { return; }
            detail::Solve(x, c, nc);
        }
    };
    sweep();
    // the edges: a rail, a corner, a pole between two samples. Back along the way to the last pose that is clear of it.
    bool swept = true;
    for (int round = 0; round < 3 && !start; ++round) {
        bool any = false;
        for (int i = 0; i < w.ne && nc < kMaxCons; ++i) {
            auto blocked = [&](const Pose& at, Hit* h) { float a[3], b[3]; To(at, w.e[i].a, a); To(at, w.e[i].b, b); return ray(a, b, h); };
            auto mix = [&](float t) { Pose m; wbody::Nlerp(s.drawn.q, x.q, t, m.q); for (int k = 0; k < 3; ++k) { m.p[k] = s.drawn.p[k] + (x.p[k] - s.drawn.p[k]) * t; } return m; };
            // a fast swing: the line is looked at every kLookM of its way, so a rail between the samples is not jumped over
            float a0[3], b0[3], a1[3], b1[3];
            To(s.drawn, w.e[i].a, a0); To(s.drawn, w.e[i].b, b0); To(x, w.e[i].a, a1); To(x, w.e[i].b, b1);
            const float way = std::fmax(Dist(a0, a1), Dist(b0, b1));
            const int looks = i < 3 ? static_cast<int>(std::fmin(static_cast<float>(kMaxLooks), std::fmax(1.0f, std::ceil(way / kLookM)))) : 1;
            Hit at, h0;
            int j = 1;
            while (j <= looks && !blocked(mix(static_cast<float>(j) / looks), &at)) { ++j; }
            if (j > looks || blocked(s.drawn, &h0)) { continue; }
            float lo = static_cast<float>(j - 1) / looks, hi = static_cast<float>(j) / looks;
            for (int it = 0; it < 5; ++it) { const float t = 0.5f * (lo + hi); Hit m; if (blocked(mix(t), &m)) { hi = t; at = m; } else { lo = t; } }
            const Pose clear = mix(lo), in = mix(hi);
            float a[3], b[3], ab[3], d[3];
            To(in, w.e[i].a, a); To(in, w.e[i].b, b);
            Sub(b, a, ab); Sub(at.p, a, d);
            const float l2 = Dot(ab, ab), u = l2 > 1.0e-8f ? std::fmin(1.0f, std::fmax(0.0f, Dot(d, ab) / l2)) : 0.0f;
            Con q{};
            for (int k = 0; k < 3; ++k) { q.l[k] = w.e[i].a[k] + (w.e[i].b[k] - w.e[i].a[k]) * u; }
            float was_[3], now_[3], n[3];
            To(s.drawn, q.l, was_); To(x, q.l, now_);
            Sub(was_, now_, n);
            const float along = l2 > 1.0e-8f ? Dot(n, ab) / l2 : 0.0f;
            for (int k = 0; k < 3; ++k) { n[k] -= ab[k] * along; }
            float nl = Len(n);
            if (nl < 1.0e-5f) { for (int k = 0; k < 3; ++k) { n[k] = at.n[k]; } nl = 1.0f; }
            for (int k = 0; k < 3; ++k) { q.n[k] = n[k] / nl; }
            To(clear, q.l, q.p);
            q.want = 0.001f; q.owner = at.owner; q.edge = true;
            c[nc++] = q;
            detail::Solve(x, c, nc);
            any = true;
        }
        if (!any) { break; }
        sweep();
        swept = round < 2;
    }
    // still not clear after all that (a wedge): it stays where it was
    if (!start && !swept) {
        for (int k = 0; k < 3; ++k) { x.p[k] = s.drawn.p[k]; }
        nc = nc < kMaxCons ? nc : kMaxCons;
    }
    for (int i = 0; i < w.ns; ++i) { s.touch[i] = touched[i]; }
    if (!Fin(x.p, 3)) { s = State{}; return Out{}; }
    for (int i = 0; i < nc; ++i) {
        float q[3], d[3];
        To(real, c[i].l, q);
        Sub(q, c[i].p, d);
        const float pen = c[i].want - Dot(d, c[i].n);
        if (o.on && pen <= o.pen) { continue; }
        o.on = true; o.pen = pen; o.owner = c[i].owner; o.edge = c[i].edge;
        for (int k = 0; k < 3; ++k) { o.p[k] = c[i].p[k]; o.n[k] = c[i].n[k]; o.l[k] = c[i].l[k]; }
    }
    Sub(x.p, real.p, o.corr);
    // held by something the hand has gone round (a post, a door that moved): the real weapon stands free for a while - it goes there
    if (!start && Len(o.corr) > 0.02f) {
        bool free = body != nullptr;
        Hit h;
        float a[3], b[3];
        To(real, w.s[0].p, a);
        free = free && !ray(body, a, &h);
        for (int i = 1; i < w.ns && free; ++i) { To(real, w.s[i].p, b); free = !ray(a, b, &h); }
        for (int i = 0; i < w.ne && free; ++i) { To(real, w.e[i].a, a); To(real, w.e[i].b, b); free = !ray(a, b, &h); }
        s.free = free ? s.free + dt : 0.0f;
        if (s.free >= kFreeS) { x = real; s.free = 0.0f; o.freed = true; o.on = false; for (int k = 0; k < 3; ++k) { o.corr[k] = 0.0f; } for (bool& t : s.touch) { t = false; } }
    } else { s.free = 0.0f; }
    s.drawn = x;
    s.real = real;
    return o;
}

// L4: does the weapon, as the hand has it, stand free of the world: nothing between the body, the hand and any part of it? A weapon drawn
// where it is not free stays a ghost until it is.
inline bool StandsFree(const Pose& real, const Shape& w, CastFn cast, void* ctx, const float* body)
{
    Hit h;
    float a[3], b[3];
    auto ray = [&](const float p[3], const float q[3]) { h = Hit{}; return Dist(p, q) >= 1.0e-4f && cast(ctx, p, q, &h); };
    if (w.ns < 1) { return true; }
    To(real, w.s[0].p, a);
    if (body && ray(body, a)) { return false; }
    for (int i = 1; i < w.ns; ++i) { To(real, w.s[i].p, b); if (ray(a, b)) { return false; } }
    for (int i = 0; i < w.ne; ++i) { To(real, w.e[i].a, a); To(real, w.e[i].b, b); if (ray(a, b)) { return false; } }
    return true;
}

// The weapon's own motion over a window of tracked poses: the speed of any of its points. Quiet for 150 ms after a draw, a hand-over, a gap or
// a tracking jump (test 43 read 30-90 m/s there), and never faster than an arm swings it.
constexpr double kQuietMs = 150.0, kWinMinMs = 25.0, kWinMaxMs = 70.0;
constexpr float  kTopMps = 25.0f, kJumpPoseM = 0.25f;
struct Motion {
    struct At { double ms; Pose p; } h[16];
    int n;
    double quiet;
};
inline void MotionNote(Motion& m, double ms, const Pose& p)
{
    if (m.n && (ms - m.h[0].ms > 100.0 || ms < m.h[0].ms || Dist(p.p, m.h[0].p.p) > kJumpPoseM)) { m.n = 0; }
    if (!m.n) { m.quiet = ms + kQuietMs; }
    if (m.n && ms - m.h[0].ms < 0.5) { m.h[0].p = p; return; }   // two looks at one tracked pose
    for (int i = m.n < 16 ? m.n : 15; i > 0; --i) { m.h[i] = m.h[i - 1]; }
    m.h[0] = Motion::At{ ms, p };
    if (m.n < 16) { ++m.n; }
}
inline bool PointVel(const Motion& m, const float l[3], float v[3])
{
    v[0] = v[1] = v[2] = 0.0f;
    if (m.n < 2 || m.h[0].ms < m.quiet) { return false; }
    int i = 1;
    while (i + 1 < m.n && m.h[0].ms - m.h[i].ms < kWinMinMs) { ++i; }
    const double dt = (m.h[0].ms - m.h[i].ms) / 1000.0;
    if (dt * 1000.0 < kWinMinMs * 0.5 || dt * 1000.0 > kWinMaxMs) { return false; }
    float a[3], b[3];
    To(m.h[0].p, l, a); To(m.h[i].p, l, b);
    for (int k = 0; k < 3; ++k) { v[k] = static_cast<float>((a[k] - b[k]) / dt); }
    const float sp = Len(v);
    if (sp > kTopMps) { for (int k = 0; k < 3; ++k) { v[k] *= kTopMps / sp; } }
    return true;
}

}  // namespace wworld

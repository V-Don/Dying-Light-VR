// headwear_logic.h - N3 / K4: an open thing goes over a head, a ring onto the shoulders (plan 2026-12-15-one-sword-one-rifle-one-hold.md section 10). Pure;
// headwear.cpp follows the head with our joint, tests/headwear_logic_test.cpp runs this. The openings are PROPS': shape_props.inc kShapeOpenings (N5: the
// widest round thing that goes in between the boxes), kShapeRings; container_props.inc for a container that has no boxes of its own.
#pragma once
#include <cmath>

#include "physhold_logic.h"
#include "playerbody_logic.h"
#include "propopen_logic.h"

namespace headwear {

using heavy::V3; using heavy::Add; using heavy::Sub; using heavy::Mul; using heavy::Dot; using heavy::Len; using heavy::Norm;
using hold::Q; using hold::Rot; using hold::Conj; using hold::MulQ;

constexpr float kMaxOpenM = 0.45f;       // wider than this it hangs on no head
constexpr float kMaxKg = 25.0f;
constexpr float kShoulderM = 0.22f;      // the middle of the head -> the shoulders
constexpr float kNeckM = 0.17f;          // ... -> the middle of a tyre that lies on them
constexpr float kFaceCos = 0.64f, kFaceLoseCos = 0.42f;   // 50 degrees to begin, 65 to stay
constexpr float kAheadM = 0.60f;         // this far before the opening the head is let through already: the body's capsule is wider than the head
constexpr float kTiltRad = 0.20f;        // worn as crooked as it was put on, up to 11 degrees
constexpr float kEaseS = 0.25f;

// One opening. c, axis in the mesh's frame or the world; axis points OUT of the mouth. A ring is open both ways.
// flat = HD1: wider than a head (a basket, a tub, a tool box): its bottom lies on the crown.
struct Opening { V3 c, axis; float r = 0.0f, depth = 0.0f; bool ring = false, flat = false; };
// Nothing hangs across it: a ball as wide as a narrow head goes from well outside to the rim and meets no box (basket_d's handle arches over its middle).
inline bool WayIn(const char* mesh, const Opening& o)
{
    popen::Box b[popen::kMaxBoxes];
    const popen::Container* c = nullptr;
    const int n = popen::Fit(mesh, 0.0f, b, &c);
    for (float t = 0.60f; t > -0.01f; t -= 0.02f) {
        const V3 p = Add(o.c, Mul(o.axis, t));
        if (popen::OutOf(b, n, p) < 0.08f) { return false; }
    }
    return true;
}
// HD1 (Jay 2026-12-29): WHAT GOES OVER A HEAD, an enemy's too, by the bucket's rules (BH1). PROPS' table, tools/propphys/head_fit.md. Not here: bucket_zinc_a (a
// lid), bucket_rust (a hat, placed nowhere), basket_d (its handle is in the way). Tyres keep the gentle way.
struct Kind {
    const char* mesh;
    bool flat;        // wider than a head
    bool wicker;      // small arms go through it
    bool lid;         // an open lid hangs below its rim, on the mesh's -z side: turned behind his head
    float clangM;     // how far it is heard going on
};
inline const Kind* KindOf(const char* mesh)
{
    static const Kind k[] = {
        { "bucket_a", false, false, false, 4.0f }, { "bucket_b", false, false, false, 4.0f }, { "dlc_wl_bucket_a", false, false, false, 4.0f }, { "dlc_bucket_a", false, false, false, 4.0f },
        { "bucket_medi_a", false, false, false, 4.0f }, { "chiv_bucket", false, false, false, 4.0f },
        { "tools_box_b", true, false, true, 2.4f }, { "tools_box_d", true, false, true, 2.4f }, { "tin_basin_a", true, false, false, 4.0f },
        { "basket_a", true, true, false, 2.0f }, { "basket_aa", true, true, false, 2.0f }, { "basket_bb", true, true, false, 2.0f }, { "basket_cc", true, true, false, 2.0f },
        { "basket_a_medi", true, true, false, 2.0f }, { "basket_b_medi", true, true, false, 2.0f }, { "basket_c_medi", true, true, false, 2.0f },
    };
    for (const Kind& x : k) { if (mesh && popen::Cmp(x.mesh, mesh) == 0) { return &x; } }
    return nullptr;
}
inline bool IsBucket(const char* mesh) { return KindOf(mesh) != nullptr; }   // as the rest of the code calls what goes over an enemy's head
inline int OpeningsOf(const char* mesh, Opening* out, int cap)
{
    int n = 0;
    const Kind* const kind = KindOf(mesh);
    const bool flat = kind && kind->flat;
    bool told = false;
    for (const popen::ShapeOpening& s : popen::kShapeOpenings) {
        if (popen::Cmp(s.mesh, mesh) != 0) { continue; }
        told = true;
        Opening o;
        o.c = { s.c[0], s.c[1], s.c[2] };
        o.axis = Norm({ s.axis[0], s.axis[1], s.axis[2] });
        o.r = 0.5f * s.passM;
        o.depth = s.depthM;
        o.flat = flat;
        if (n < cap && !s.through && o.r <= kMaxOpenM && o.depth > 0.10f && WayIn(mesh, o)) { out[n++] = o; }   // a ring: below
    }
    const popen::Container* c = told ? nullptr : popen::Find(mesh);
    if (c && popen::Opens(*c) && n < cap) {
        const V3 rim = { c->rim[0], c->rim[1], c->rim[2] }, fl = { c->floor[0], c->floor[1], c->floor[2] };
        Opening o;
        o.c = rim;
        o.axis = Norm(Sub(rim, fl));
        o.r = std::fmin(c->rimHalfX, c->rimHalfZ) - std::fmin(std::fmax(c->wallM, 0.0f), 0.04f);
        o.depth = Len(Sub(rim, fl));
        o.flat = flat;
        if (o.r > 0.0f && o.r <= kMaxOpenM && o.depth > 0.10f) { out[n++] = o; }
    }
    for (const popen::ShapeRing& s : popen::kShapeRings) {
        if (n >= cap || popen::Cmp(s.mesh, mesh) != 0 || s.freeM[0] < 1.0f || s.freeM[1] < 1.0f) { continue; }   // a ring on a heap goes over nobody
        out[n++] = { { s.c[0], s.c[1], s.c[2] }, Norm({ s.axis[0], s.axis[1], s.axis[2] }), s.radius, s.halfM, true };
    }
    return n;
}
inline Opening InWorld(const Opening& o, const float W[12])
{
    Opening w = o;
    w.c = { W[0] * o.c.x + W[1] * o.c.y + W[2] * o.c.z + W[3], W[4] * o.c.x + W[5] * o.c.y + W[6] * o.c.z + W[7], W[8] * o.c.x + W[9] * o.c.y + W[10] * o.c.z + W[11] };
    w.axis = Norm({ W[0] * o.axis.x + W[1] * o.axis.y + W[2] * o.axis.z, W[4] * o.axis.x + W[5] * o.axis.y + W[6] * o.axis.z, W[8] * o.axis.x + W[9] * o.axis.y + W[10] * o.axis.z });
    return w;
}

struct Head { V3 c, up; float r = 0.10f, top = 0.13f; };   // world: its middle, its way up, half its width, middle -> crown
// The head out of its skin box: c, half in the bone's frame (metres), R the bone's turn (row-major), at its origin.
inline Head HeadOf(V3 at, const float R[9], V3 c, V3 half)
{
    const auto turn = [&](V3 v) { return V3{ R[0] * v.x + R[1] * v.y + R[2] * v.z, R[3] * v.x + R[4] * v.y + R[5] * v.z, R[6] * v.x + R[7] * v.y + R[8] * v.z }; };
    Head h;
    const V3 off = turn(c);
    h.c = Add(at, off);
    h.up = Len(off) > 0.03f ? Norm(off) : V3{ 0.0f, 1.0f, 0.0f };   // the bone starts at the neck's end
    const V3 e[3] = { turn({ 1.0f, 0.0f, 0.0f }), turn({ 0.0f, 1.0f, 0.0f }), turn({ 0.0f, 0.0f, 1.0f }) };
    const float l[3] = { half.x, half.y, half.z };
    int tall = 0;
    for (int k = 1; k < 3; ++k) { if (std::fabs(Dot(e[k], h.up)) > std::fabs(Dot(e[tall], h.up))) { tall = k; } }
    h.r = std::fmax(0.08f, std::fmin(0.20f, 0.5f * (l[(tall + 1) % 3] + l[(tall + 2) % 3])));
    h.top = std::fmax(0.09f, std::fmin(0.20f, l[tall]));
    return h;
}

// How the opening stands to the head. mouth = out of the opening, down over the head. in = how far the head's middle is past the rim (a ring: past its middle).
struct Way { V3 mouth; float cos = 0.0f, in = 0.0f, side = 0.0f; };
inline Way Look(const Opening& o, const Head& h)
{
    Way w;
    w.mouth = o.ring && Dot(o.axis, h.up) > 0.0f ? Mul(o.axis, -1.0f) : o.axis;
    w.cos = -Dot(w.mouth, h.up);
    const V3 d = Sub(h.c, o.c);
    w.in = -Dot(d, w.mouth);
    w.side = Len(Add(d, Mul(w.mouth, w.in)));
    return w;
}
inline bool Larger(const Opening& o, const Head& h) { return o.r > h.r + 0.01f; }
// Is nothing of this body to stop the thing? was = it was let through already.
inline bool Lets(const Opening& o, const Head& h, const Way& w, bool was)
{
    const float more = was ? 0.10f : 0.0f;
    return Larger(o, h) && w.cos > (was ? kFaceLoseCos : kFaceCos) && w.side < o.r + more && w.in > -kAheadM - more && w.in < (o.ring ? 0.60f : o.depth) + more;
}
// Let go of now, does it stay on?
inline bool On(const Opening& o, const Head& h, const Way& w)
{
    return Larger(o, h) && w.cos > kFaceLoseCos && w.side < o.r && (o.ring ? w.in > -0.02f && w.in < 0.50f : w.in > 0.03f && w.in < o.depth + 0.05f);
}
// Where the opening's middle rests, along the head's way up from its middle: the floor on the crown, or the rim on the shoulders; a ring lies on them.
inline float RestUp(const Opening& o, const Head& h) { return o.ring ? -kNeckM : std::fmax(h.top + 0.01f - o.depth, -kShoulderM); }
// The turn (world) that brings the mouth to kTiltRad of straight down over the head.
inline Q Straighten(const Way& w, const Head& h, float most = kTiltRad)
{
    const Q all = hold::Swing(w.mouth, Mul(h.up, -1.0f));
    const V3 l = hold::Log(all);
    const float a = Len(l);
    return a <= most ? Q{} : hold::Exp(Mul(l, (a - most) / a));
}
// HD1: a wide one's bottom lies on the crown, its middle over it: hung at the shoulders it would stand to one side and on one wall. Nearly level: 5 degrees off
// put the rim of a wide basket 3 cm lower on one side. mouth = after Straighten, world. Its opening's middle then:
constexpr float kFlatTiltRad = 0.08f, kPastShouldersR = 0.30f, kOnCrownM = 0.01f;
inline V3 RestAt(const Opening& o, const Head& h, V3 mouth)
{
    if (!o.flat) { return Add(h.c, Mul(h.up, RestUp(o, h))); }
    const float hangs = o.depth - h.top - kOnCrownM, low = o.r >= kPastShouldersR ? hangs : std::fmin(hangs, kShoulderM);   // the widest go down round the shoulders
    return Add(Add(h.c, Mul(h.up, h.top + kOnCrownM + hangs - low)), Mul(mouth, o.depth));
}
// The turn about the mouth that brings the lid behind him: lid = which way it hangs, face = which way he looks; both world, need not be level.
inline Q LidBehind(V3 lid, V3 face, V3 mouth)
{
    const V3 a = Sub(lid, Mul(mouth, Dot(lid, mouth))), b = Sub(Mul(mouth, Dot(face, mouth)), face);
    if (Len(a) < 0.1f || Len(b) < 0.1f) { return Q{}; }
    const V3 u = Norm(a), v = Norm(b);
    return hold::Exp(Mul(mouth, std::atan2(Dot(heavy::Cross(u, v), mouth), Dot(u, v))));
}
inline float Ease(float t) { const float u = std::fmax(0.0f, std::fmin(1.0f, t / kEaseS)); return u * u * (3.0f - 2.0f * u); }
inline Q Between(Q a, Q b, float u) { return hold::NormQ(MulQ(a, hold::Exp(Mul(hold::Log(MulQ(Conj(a), b)), u)))); }

// The player's head ball for a thing that goes over it: the walls have room, the floor still stops at the crown.
inline pbody::Cap Thin(pbody::Cap c)
{
    constexpr float kR = 0.04f;
    if (c.r > kR) { const float d = c.r - kR; (c.a.y > c.b.y ? c.a : c.b).y += d; c.r = kR; }
    return c;
}

// An object's matrix in its body's frame, and back (R = the body's inverse turn going in, its turn coming out).
inline void InFrame(const float Ri[9], const float pos[3], const float W[12], float rel[12])
{
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 4; ++c) {
            float v = 0.0f;
            for (int k = 0; k < 3; ++k) { v += Ri[3 * r + k] * (W[4 * k + c] - (c == 3 ? pos[k] : 0.0f)); }
            rel[4 * r + c] = v;
        }
    }
}
inline void OutOfFrame(const float R[9], V3 at, const float rel[12], float W[12])
{
    const float p[3] = { at.x, at.y, at.z };
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 4; ++c) { W[4 * r + c] = R[3 * r] * rel[c] + R[3 * r + 1] * rel[4 + c] + R[3 * r + 2] * rel[8 + c] + (c == 3 ? p[r] : 0.0f); }
    }
}

// IS IT PUT there at each update, or does the joint alone carry it? Put = no lag. But the engine takes the place over only at a physics step, and what is
// drawn is written over from the body in between; when that goes wrong (test 48: 29 and 32 cm off, the reason not known), the joint does it. N6: not for good
// any more - it is tried again after a while, later each time. Put right, a thing is never further off than the head goes in two steps.
struct Placing {
    bool joint = false;                    // the joint alone, now
    int falls = 0;
    unsigned long long offMs = 0, untilMs = 0;
};
// HD1c: it went to the joint because it came with 13 m/s and a spin, was put in place and kept both: the solver carried it on, 72 N against it. Its speed is the
// head's now whenever it is put there, so there is nothing left to throw it about: back soon, on a moving head too.
constexpr float kPutOffM = 0.15f, kPutBackM = 0.15f, kPutBackMps = 6.0f;
constexpr unsigned long long kPutOffMs = 100, kPutAgainMs = 400;
// off = how far it is from where it was put (or, with the joint, from its place); mps = the head's speed. 1 = the joint takes it from here, 2 = it is put there again, 0 = as before.
inline int Judge(Placing& p, float off, float mps, unsigned long long now)
{
    if (p.joint) {
        if (now < p.untilMs || off > kPutBackM || mps > kPutBackMps) { return 0; }
        p.joint = false;
        p.offMs = 0;
        return 2;
    }
    if (!(off > kPutOffM + 0.04f * mps)) { p.offMs = 0; return 0; }
    if (!p.offMs) { p.offMs = now; }
    if (now - p.offMs < kPutOffMs) { return 0; }
    p.joint = true;
    p.offMs = 0;
    p.untilMs = now + (kPutAgainMs << (p.falls < 2 ? p.falls : 2));
    ++p.falls;
    return 1;
}

// What holds it there: enough for a run and a turn of the head, little against a hand or a wall.
inline float HoldN(float kg) { return std::fmax(40.0f, kg * 60.0f); }
inline float HoldNm(float kg) { return std::fmax(3.0f, std::fmin(25.0f, kg * 4.0f)); }
constexpr float kHz = 20.0f, kTurnHz = 14.0f;   // stiffer than a hand: what lags behind the own head is seen
constexpr float kOffM = 0.20f;
constexpr unsigned long long kOffMs = 250;
// far from its place for kOffMs: knocked off
inline bool Lost(unsigned long long& since, float gap, unsigned long long now)
{
    if (!(gap > kOffM)) { since = 0; return false; }
    if (!since) { since = now; }
    return now - since >= kOffMs;
}

// ==== BH1 (Jay 2026-12-29, "Bucket head"): when a bucket SEATS on an enemy's head. ====
// The PATH of its opening between two updates is looked along, seen from the head: a fast one cannot skip it. Mouth down, it is caught from as far as the
// magnet reaches; what then draws it on and turns it straight is the ease of PutOn (kEaseS). The player's own head and the tyres keep Lets / On above.
// Which things: KindOf, above.
constexpr float kMouthCos = 0.42f;           // 65 degrees off straight down at most: "upside down"
constexpr float kMagnetSideM = 0.60f, kMagnetUpM = 0.20f;   // let go: this far beside the middle of the head, this far over it (the rim over the middle)
constexpr float kHandSideM = 0.45f, kHandInM = -0.04f;      // in the hand: once the head is about in the opening, and nearer. HD1: 0.35 and 0.28 missed in a fight (0.40 to 0.53)
constexpr float kSlamMps = 8.5f;              // a slam in the hand: faster is a blow
constexpr float kSlowMps = 1.5f, kSlamCos = 0.5f;           // slower goes on from any side; a slam comes mouth first (60 degrees)
constexpr float kPathStepM = 0.02f;
constexpr float kPassSideM = 0.80f, kPassAheadM = 0.60f, kPassAheadS = 0.12f;   // let through the enemy's body from here on: more, the faster it comes
constexpr float kReportM = 1.00f;             // came this near and did not seat: the log says why

enum class No { None = 0, Tilt, Small, Speed, Sideways, Beside, Wears, Down, Unread, Friendly };
inline const char* NoName(No n)
{
    static const char* const k[] = { "it seats", "TILT: it was not upside down", "TOO SMALL for this head", "SPEED: the hand moved too fast", "SIDEWAYS: the hand did not bring it mouth first", "BESIDE THE HEAD",
                                     "this head WEARS ONE already", "the enemy is DOWN", "its HEAD CANNOT BE READ", "FRIENDLY: no bucket for this one" };
    return k[static_cast<int>(n)];
}
// Upside down for this head: against straight down, or against the head's own way up when that is nearer (a zombie that leans at you).
inline float MouthCos(V3 mouth, const Head& h) { return std::fmax(-mouth.y, h.up.y > 0.3f ? -Dot(mouth, h.up) : -1.0f); }
struct Seating {
    No no = No::Beside;
    Way way;                    // at the place it was caught, or where it came nearest
    V3 c;                       // the opening's middle there, against the head as it is now
    float at = 1.0f;            // how far along the path, 0..1
    float nearM = 99.0f, mps = 0.0f;
};
// o0, h0 = at the last update, o1, h1 = now. dt = between them (0 = not known: no speed). held = in a hand.
inline Seating SeatOn(const Opening& o0, const Head& h0, const Opening& o1, const Head& h1, float dt, bool held)
{
    Seating s;
    const V3 a = Sub(o0.c, h0.c), b = Sub(o1.c, h1.c), d = Sub(b, a);
    const float l = Len(d);
    s.mps = dt > 1e-4f ? l / dt : 0.0f;
    const int n = l < 6.0f ? 1 + static_cast<int>(l / kPathStepM) : 1;   // 6 m in an update: it was put somewhere else
    const float sideM = held ? kHandSideM : kMagnetSideM, overM = held ? kHandInM : -kMagnetUpM;
    for (int i = l < 6.0f ? 0 : 1; i <= n; ++i) {
        const float f = static_cast<float>(i) / n;
        Opening o = o1;
        o.c = Add(h1.c, Add(a, Mul(d, f)));
        o.axis = Norm(Add(Mul(o0.axis, 1.0f - f), Mul(o1.axis, f)));
        if (Len(o.axis) < 0.5f) { o.axis = o1.axis; }
        Way w;                                 // a bucket has one mouth: never turned over as a ring is
        w.mouth = o.axis;
        w.cos = MouthCos(o.axis, h1);
        const V3 to = Sub(h1.c, o.c);
        w.in = -Dot(to, w.mouth);
        w.side = Len(Add(to, Mul(w.mouth, w.in)));
        const float out = std::fmax(0.0f, std::fmax(overM - w.in, w.in - (o.depth + 0.05f))), gone = std::sqrt(out * out + w.side * w.side);
        No no = No::None;
        if (!(w.cos > kMouthCos)) { no = No::Tilt; }
        else if (!Larger(o, h1)) { no = No::Small; }
        else if (out > 0.0f || w.side > sideM) { no = No::Beside; }
        else if (held && s.mps > kSlamMps) { no = No::Speed; }
        else if (held && s.mps > kSlowMps && Dot(d, w.mouth) < kSlamCos * l) { no = No::Sideways; }
        if (no != No::None && gone >= s.nearM) { continue; }
        s.no = no;
        s.way = w;
        s.c = o.c;
        s.at = f;
        s.nearM = std::fmin(s.nearM, gone);
        if (no == No::None) { break; }
    }
    return s;
}
// Is nothing of this enemy to stop it now? Only what would seat if it goes on: mouth down, wide enough, over or at the head. was = let through already.
inline bool Passes(const Opening& o, const Head& h, V3 vel, bool was)
{
    const float more = was ? 0.10f : 0.0f;
    if (o.ring || !Larger(o, h) || !(MouthCos(o.axis, h) > kMouthCos - (was ? 0.10f : 0.0f))) { return false; }
    const V3 to = Sub(h.c, o.c);
    const float in = -Dot(to, o.axis), side = Len(Add(to, Mul(o.axis, in))), run = kPassAheadS * Len(vel);
    // sideways as well: a flat throw comes to the head from the side
    return side < kPassSideM + more + run && in > -kPassAheadM - more - run && in < o.depth + 0.15f + more;
}

// In the air it keeps its mouth down: the turn (rad/s) that rights it, soft, so that it still sways.
constexpr float kRightHz = 5.0f, kRightMostRadS = 9.0f;
inline V3 RightingSpin(V3 mouth)
{
    const V3 l = Mul(hold::Log(hold::Swing(mouth, { 0.0f, -1.0f, 0.0f })), kRightHz);
    const float a = Len(l);
    return a > kRightMostRadS ? Mul(l, kRightMostRadS / a) : l;
}
// HD1b: on its way down, mouth down, it goes along with the head: a runner steps out from under a bucket that was aimed at where he was. Its speed is turned along
// the ground toward where the head will be when it comes down to it, a little each update; a throw that goes far past stays a miss.
constexpr float kHomeMps2 = 14.0f, kHomeM = 1.25f, kHomeS = 0.8f, kHomeFreeM = 0.04f, kHeadMostMps = 8.0f;
struct Homing { bool on = false; V3 v; float offM = 0.0f, timeS = 0.0f; };
inline Homing Home(const Opening& o, V3 v, const Head& h, V3 headVel, float dt)
{
    Homing r;
    r.v = v;
    if (o.ring || !Larger(o, h) || !(MouthCos(o.axis, h) > kMouthCos) || !(dt > 0.0f) || !(dt < 0.1f)) { return r; }
    const float hv = Len(headVel);
    if (hv > kHeadMostMps) { headVel = Mul(headVel, kHeadMostMps / hv); }
    const V3 top = Add(h.c, Mul(h.up, h.top));
    const float up = v.y - headVel.y, disc = up * up + 2.0f * 9.81f * (o.c.y - top.y);
    if (disc < 0.0f) { return r; }
    r.timeS = (up + std::sqrt(disc)) / 9.81f;
    if (!(r.timeS > 0.02f) || r.timeS > kHomeS) { return r; }
    const float dx = top.x - o.c.x + (headVel.x - v.x) * r.timeS, dz = top.z - o.c.z + (headVel.z - v.z) * r.timeS;
    r.offM = std::sqrt(dx * dx + dz * dz);
    if (!(r.offM < kHomeM)) { return r; }
    r.on = true;
    if (r.offM < kHomeFreeM) { return r; }
    const float by = std::fmin(r.offM / r.timeS, kHomeMps2 * dt) / r.offM;
    r.v.x += dx * by;
    r.v.z += dz * by;
    return r;
}
// ==== BH2: the let-go, foreseen. ONE rule for the arc's picture and for the let-go itself: what the arc promises is what is done. ====
// The opening t seconds after the let-go: it falls, and its mouth is righted meanwhile, about the middle of its weight.
inline Opening InFall(const Opening& o, V3 com, V3 v, float t)
{
    const Q q = hold::Exp(Mul(hold::Log(hold::Swing(o.axis, { 0.0f, -1.0f, 0.0f })), 1.0f - std::exp(-kRightHz * t)));
    Opening r = o;
    r.axis = Rot(q, o.axis);
    r.c = Add(Add(com, Rot(q, Sub(o.c, com))), { v.x * t, v.y * t - 0.5f * 9.81f * t * t, v.z * t });
    return r;
}
struct Target { Head h; V3 walk; };
struct Aimed { int i = -1; V3 v, at; float offM = 0.0f, timeS = 0.0f; };
constexpr float kAimMostM = 1.25f, kAimMostMps = 2.0f, kAimMostS = 3.0f;   // the help, as the prop arc's: this far along the ground, this much change of speed
// The head it comes down on, let go at speed v with its mouth down: v is changed along the ground only. i = -1: on none.
inline Aimed SeatAim(const Opening& o, V3 com, V3 v, const Target* e, int n)
{
    Aimed best;
    best.v = v;
    float bestM = kAimMostM;
    if (o.ring || !(-o.axis.y > kMouthCos)) { return best; }
    for (int k = 0; k < n; ++k) {
        const V3 top = Add(e[k].h.c, Mul(e[k].h.up, e[k].h.top));
        float t = 0.0f;
        bool comes = true;
        for (int again = 0; again < 4 && comes; ++again) {   // the rim hangs under the weight, a little more as it rights itself
            const float y = InFall(o, com, {}, t).c.y + 0.5f * 9.81f * t * t, disc = v.y * v.y + 2.0f * 9.81f * (y - top.y);
            comes = disc >= 0.0f;
            t = comes ? std::fmax(0.0f, (v.y + std::sqrt(disc)) / 9.81f) : 0.0f;
        }
        if (!comes || t > kAimMostS) { continue; }
        const V3 at = Add(top, Mul(e[k].walk, t)), c = InFall(o, com, v, t).c;
        const float dx = at.x - c.x, dz = at.z - c.z, off = std::sqrt(dx * dx + dz * dz);
        if (!(off < bestM)) { continue; }
        V3 go = v;
        if (t >= 0.12f) {
            const float by = std::fmin(1.0f / t, kAimMostMps / std::fmax(off, 1e-4f));   // HD1b: as far as the help goes; with the wider catch the rest may do. The flight below says
            go.x += dx * by;
            go.z += dz * by;
        }
        // flown once, by the seating rule itself
        constexpr float kStep = 1.0f / 60.0f;
        Opening was = o;
        Head hw = e[k].h;
        bool on = false;
        for (float s = kStep; s < t + 0.15f && !on; s += kStep) {
            const Opening is = InFall(o, com, go, s);
            Head h = e[k].h;
            h.c = Add(h.c, Mul(e[k].walk, s));
            on = SeatOn(was, hw, is, h, kStep, false).no == No::None;
            was = is;
            hw = h;
        }
        if (!on) { continue; }
        bestM = off;
        best.i = k; best.v = go; best.at = at; best.offM = off; best.timeS = t;
    }
    return best;
}

// Let go and in the air: does it still come down? It landed when something stopped its fall. A thing that is only being let go of has not fallen yet.
struct Flight { bool any = false; float vy = 0.0f; unsigned long long slowMs = 0; };
inline bool Landed(Flight& f, V3 vel, unsigned long long sinceLetGoMs, unsigned long long now)
{
    const bool stopped = f.any && sinceLetGoMs > 150 && f.vy < -1.0f && vel.y - f.vy > 1.5f;
    if (Len(vel) > 0.5f || sinceLetGoMs < 400) { f.slowMs = 0; } else if (!f.slowMs) { f.slowMs = now; }
    f.any = true;
    f.vy = vel.y;
    return stopped || (f.slowMs && now - f.slowMs >= 250);
}

// Rule 5: is the wearer DOWN? Not for a stagger or a push. overFeet = the head over its feet. A ragdoll alone does not say it: the engine gives a standing
// zombie one for a loose arm. best = the highest it stood since it wears it (a sleeper that gets up stands from then on).
constexpr unsigned long long kDownMs = 150, kLowMs = 700;
struct Standing { float best = 0.0f; unsigned long long downMs = 0, lowMs = 0; };
inline bool WearerDown(Standing& s, bool ragdoll, bool dead, float overFeet, float upY, unsigned long long now)
{
    if (dead) { return true; }
    s.best = std::fmax(s.best, overFeet);
    const bool fell = overFeet < s.best - 0.35f || (upY < 0.5f && overFeet < s.best - 0.15f), low = overFeet < s.best - 0.80f && upY < 0.5f;
    if (!(ragdoll && fell)) { s.downMs = 0; } else if (!s.downMs) { s.downMs = now; }
    if (!low) { s.lowMs = 0; } else if (!s.lowMs) { s.lowMs = now; }     // knocked down by an animation, without a ragdoll
    return (s.downMs && now - s.downMs >= kDownMs) || (s.lowMs && now - s.lowMs >= kLowMs);
}

// BH0: a blow rocks it on the head. How far it is turned (rad), and the swing t seconds after; never so far that it looks as if it came off.
constexpr float kRockMaxRad = 0.30f, kRockS = 0.12f, kRockHz = 4.0f;
inline float RockRad(float impulseNs, float kg)
{
    if (!(impulseNs > 0.0f) || !std::isfinite(impulseNs)) { return 0.0f; }
    return std::fmin(kRockMaxRad, 0.03f * impulseNs / std::fmax(0.5f, std::sqrt(std::fmax(0.0f, kg))));
}
inline float RockAt(float t) { return t < 0.0f || t > 1.0f ? 0.0f : std::exp(-t / kRockS) * std::sin(6.28318f * kRockHz * t) * 1.8f; }   // 1.8: the first swing reaches about 1

}  // namespace headwear

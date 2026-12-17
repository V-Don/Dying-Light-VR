// propopen.cpp - a loose container's collision, open (propopen.h).
//
// HOW (engine_x64_rwdi.dll, ODE; read, not guessed): IPhGeom IS ODE's geom. A box is made as the engine makes one from a mesh's helper (+399E00: physics,
// space, sides), taken out of the space, given its place, and wrapped in a geom transform (+39A240, +39A3E0) that hangs on the body (IPhGeom::SetBody).
// Both are in the physics' own list, so they die with it like the game's. The old shape leaves the space - nothing meets it any more - and stays on the
// body, to die the same way. WHY BOXES and not the fine mesh: the engine tests a moving triangle mesh against another one triangle by triangle, and a
// mesh has no inside: a can that is once through the 3 mm wall stays there. Eleven boxes cost eleven box tests and are 14 mm thick.
//
// BACK TO PLAIN (test 53): the old shape goes into the space again (the space's slot 6, +36B690, what the engine's own makers call) and the boxes leave it;
// they stay on the body, so the way back to fitted is the same two calls. Everything that is moved is first found on the body again: a physics that was
// stopped and started may stand at the same address with none of our shapes.
#include "propopen.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "bodygrab.h"
#include "boneblend.h"         // RigGripWorldRead
#include "headwear.h"          // HeadWorn
#include "heavyprop.h"         // HeavyPropObjXf
#include "impale.h"            // ImpaleHolds
#include "lidhand.h"           // LidObjWorld
#include "physjoint.h"         // JointBodyPose
#include "propguard.h"         // PropGuardWrote
#include "propguard_logic.h"
#include "propindex.h"
#include "propindex_logic.h"
#include "propopen_logic.h"
#include "physworld.h"         // PhysWorldHoldingObject, PhysWorldRayOwner
#include "playerbody.h"        // SolidsOf
#include "weaponbody.h"        // WeaponBodyTool
#if __has_include("../common/buildrva.h")
#include "../common/buildrva.h"
#define DLVR_OPEN_EN_RVA(rva) ::dlvr::buildrva::Eng(rva)
#else
#define DLVR_OPEN_EN_RVA(rva) (rva)
#endif
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

namespace {

using hold::Q;
using heavy::V3;
static_assert(popen::kMaxBoxes == pbody::kSolidsMax, "everybody who asks SolidsOf has room for all of a prop");

constexpr uintptr_t kBodyFirstGeom = 0x40, kGeomClass = 0x08, kGeomOwner = 0x10, kGeomBody = 0x18, kGeomNext = 0x20, kGeomPos = 0x30, kGeomRot = 0x38, kGeomSpace = 0x50,
                    kBoxSides = 0xA0, kXfInner = 0xA0, kXfCleanup = 0xA8, kXfInfo = 0xAC;
constexpr int kClassBox = 1, kClassXf = 6;

using BoxFn = void*(__fastcall*)(void* phys, void* space, const float* sides);
using XfFn = void*(__fastcall*)(void* phys, void* space);
using XfGeomFn = void(__fastcall*)(void* phys, void* xf, void* geom);
using PtrFn = void(__fastcall*)(void*, void*);
using VecFn = void(__fastcall*)(void*, const float*);
using GetFn = int(__fastcall*)(const void*);
using SetFn = void(__fastcall*)(void*, int);
struct Api {
    BoxFn box; XfFn xf; XfGeomFn xfGeom;
    PtrFn setBody; VecFn setPos, setRot;
    GetFn getGroup, getMask, getCall;
    SetFn setGroup, setMask, setCall;
};
Api g_api = {};
int g_ready = 0;
unsigned g_lines = 0;

bool Same(uintptr_t at, const unsigned char* want, int n)
{
    __try {
        for (int i = 0; i < n; ++i) { if (reinterpret_cast<const unsigned char*>(at)[i] != want[i]) { return false; } }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Ready()
{
    if (g_ready) { return g_ready > 0; }
    const HMODULE en = GetModuleHandleA("engine_x64_rwdi.dll");
    if (!en) { return false; }
    const auto get = [&](const char* n) { return reinterpret_cast<void*>(GetProcAddress(en, n)); };
    g_api.setBody = reinterpret_cast<PtrFn>(get("?SetBody@IPhGeom@@QEAAXPEAUIPhBody@@@Z"));
    g_api.setPos = reinterpret_cast<VecFn>(get("?SetPosition@IPhGeom@@QEAAXAEBVvec3@@@Z"));
    g_api.setRot = reinterpret_cast<VecFn>(get("?SetQuaternion@IPhGeom@@QEAAXAEBVquat@@@Z"));
    g_api.getGroup = reinterpret_cast<GetFn>(get("?GetCollisionGroup@IPhGeom@@QEBAHXZ"));
    g_api.getMask = reinterpret_cast<GetFn>(get("?GetCollisionMask@IPhGeom@@QEBAHXZ"));
    g_api.getCall = reinterpret_cast<GetFn>(get("?GetCollisionCallbackMask@IPhGeom@@QEBAHXZ"));
    g_api.setGroup = reinterpret_cast<SetFn>(get("?SetCollisionGroup@IPhGeom@@QEAAXH@Z"));
    g_api.setMask = reinterpret_cast<SetFn>(get("?SetCollisionMask@IPhGeom@@QEAAXH@Z"));
    g_api.setCall = reinterpret_cast<SetFn>(get("?SetCollisionCallbackMask@IPhGeom@@QEAAXH@Z"));
    const bool exp = g_api.setBody && g_api.setPos && g_api.setRot && g_api.getGroup && g_api.getMask && g_api.getCall && g_api.setGroup && g_api.setMask && g_api.setCall;
    const uintptr_t e = reinterpret_cast<uintptr_t>(en), b = e + DLVR_OPEN_EN_RVA(0x399E00), x = e + DLVR_OPEN_EN_RVA(0x39A240), s = e + DLVR_OPEN_EN_RVA(0x39A3E0);
    static const unsigned char kBox[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xC2, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0xC8,
                                          0x49, 0x8B, 0xD0, 0xE8 };
    static const unsigned char kXf[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x05 };
    static const unsigned char kXf2[] = { 0x48, 0x8B, 0xF2, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xC0, 0x74, 0x09, 0xB9, 0xE8, 0x00, 0x00, 0x00 };   // at +16: the transform's size
    static const unsigned char kSet[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56, 0x48, 0x83,
                                          0xEC, 0x20, 0x33, 0xDB, 0x4C, 0x8B, 0xF1, 0x48, 0x8B, 0x8A, 0xA0, 0x00, 0x00, 0x00 };
    const bool code = Same(b, kBox, sizeof(kBox)) && Same(x, kXf, sizeof(kXf)) && Same(x + 22, kXf2, sizeof(kXf2)) && Same(s, kSet, sizeof(kSet));
    g_api.box = reinterpret_cast<BoxFn>(b);
    g_api.xf = reinterpret_cast<XfFn>(x);
    g_api.xfGeom = reinterpret_cast<XfGeomFn>(s);
    g_ready = exp && code ? 1 : -1;
    LOG("[OPEN] %s", g_ready > 0 ? "READY - loose containers get a floor and walls for their solid shape"
                                 : exp ? "*** OFF: this engine build's shape functions are not where they are known to be - buckets stay solid ***" : "*** OFF: an engine export is missing ***");
    return g_ready > 0;
}

template <class T> T& At(void* p, uintptr_t off) { return *reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(p) + off); }

// What the body collides as: how many shapes, and the class name of the first (behind its transform).
bool ShapeOf(void* body, void** first, int* count, char* name, int n)
{
    __try {
        void* g = At<void*>(body, kBodyFirstGeom);
        *first = g;
        *count = 0;
        for (void* k = g; k && *count < 32; k = At<void*>(k, kGeomNext)) { ++*count; }
        if (!g) { return false; }
        if (At<int>(g, kGeomClass) == kClassXf) { g = At<void*>(g, kXfInner); }
        if (!g) { return false; }
        const uintptr_t vt = At<uintptr_t>(g, 0), col = *reinterpret_cast<const uintptr_t*>(vt - 8);
        if (*reinterpret_cast<const uint32_t*>(col) != 1) { return false; }
        const char* t = reinterpret_cast<const char*>(col - *reinterpret_cast<const uint32_t*>(col + 20) + *reinterpret_cast<const uint32_t*>(col + 12) + 16);
        int i = 0;
        for (; i + 1 < n && t[i]; ++i) { name[i] = t[i]; }
        name[i] = 0;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// The swap. l = the boxes in the body's frame. All of them are made and looked at before the old shape is touched: a failure leaves it there, and what was
// made till then lies inside it. Returns how many boxes hang on the body; *off = the old shape is out.
int Swap(void* body, void* old, const popen::Box* l, int n, bool* off, const char** why, void** xfs)
{
    *off = false;
    *why = "";
    int made = 0;
    __try {
        void* owner = At<void*>(old, kGeomOwner);
        void* space = At<void*>(old, kGeomSpace);
        void* phys = owner ? At<void*>(owner, 8) : nullptr;
        if (!space || !phys || At<void*>(old, kGeomBody) != body) { *why = "the old shape has no space or no physics"; return 0; }
        const int group = g_api.getGroup(old), mask = g_api.getMask(old), call = g_api.getCall(old);
        const PtrFn remove = At<PtrFn>(*reinterpret_cast<void**>(space), 0x38);
        for (int i = 0; i < n; ++i) {
            const float sides[3] = { 2.0f * l[i].half.x, 2.0f * l[i].half.y, 2.0f * l[i].half.z }, pos[3] = { l[i].c.x, l[i].c.y, l[i].c.z };
            alignas(16) const float rot[4] = { l[i].q.x, l[i].q.y, l[i].q.z, l[i].q.w };
            void* box = g_api.box(phys, space, sides);
            if (!box || At<int>(box, kGeomClass) != kClassBox || At<void*>(box, kGeomBody) || !At<float*>(box, kGeomPos) || !At<float*>(box, kGeomRot) || At<float>(box, kBoxSides) != sides[0]) {
                *why = "the box is not what it should be";
                return made;
            }
            remove(space, box);
            if (At<void*>(box, kGeomSpace)) { *why = "a box did not leave the space"; return made; }
            g_api.setRot(box, rot);
            g_api.setPos(box, pos);
            g_api.setGroup(box, group); g_api.setMask(box, mask); g_api.setCall(box, call);
            void* xf = g_api.xf(phys, space);
            if (!xf || At<int>(xf, kGeomClass) != kClassXf) { *why = "the transform is not what it should be"; return made; }
            At<int>(xf, kXfCleanup) = 1;     // the box dies with its transform
            g_api.xfGeom(phys, xf, box);
            At<int>(xf, kXfInfo) = 1;        // a contact names the transform, which has the body
            g_api.setGroup(xf, group); g_api.setMask(xf, mask); g_api.setCall(xf, call);
            g_api.setBody(xf, body);
            if (At<void*>(xf, kGeomBody) != body) { *why = "a transform did not go on the body"; return made; }
            xfs[made++] = xf;
        }
        remove(space, old);
        *off = At<void*>(old, kGeomSpace) == nullptr;
        if (!*off) { *why = "the old shape did not leave the space"; }
        return made;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { *why = "a FAULT"; return -made - 1; }
}

// The boxes out and the old shape in (on = false), or the other way. 1 = done, 0 = not the shapes we know: nothing was touched, -1 = a fault.
int Turn(void* body, void* old, void* const* xf, int n, bool on)
{
    static const unsigned char kAdd[] = { 0x4C, 0x8D, 0x81, 0xA8, 0x00, 0x00, 0x00, 0x48, 0x89, 0x4A, 0x50 };
    __try {
        int seen = 0;
        bool base = false;
        int walk = 0;
        for (void* g = At<void*>(body, kBodyFirstGeom); g && walk < 128; g = At<void*>(g, kGeomNext), ++walk) {
            base = base || g == old;
            for (int i = 0; i < n; ++i) { seen += xf[i] == g && At<int>(g, kGeomClass) == kClassXf; }
        }
        if (!base || seen != n || n < 1) { return 0; }
        void* space = on ? At<void*>(old, kGeomSpace) : At<void*>(xf[0], kGeomSpace);
        if (!space) { return 0; }
        for (int i = 0; i < n; ++i) { if (At<void*>(xf[i], kGeomSpace) != (on ? nullptr : space)) { return 0; } }
        if (!on && At<void*>(old, kGeomSpace)) { return 0; }
        const uintptr_t add = At<uintptr_t>(*reinterpret_cast<void**>(space), 0x30);
        if (!Same(add, kAdd, sizeof(kAdd))) { return 0; }
        const PtrFn put = reinterpret_cast<PtrFn>(add), remove = At<PtrFn>(*reinterpret_cast<void**>(space), 0x38);
        if (on) { for (int i = 0; i < n; ++i) { put(space, xf[i]); } remove(space, old); }
        else { put(space, old); for (int i = 0; i < n; ++i) { remove(space, xf[i]); } }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}

// ---- the containers met ----
struct Met {
    void* obj = nullptr; int id = -1; void* body = nullptr;
    const popen::Container* c = nullptr;   // null = a fitting shape: nothing lies in it
    bool ours = false;             // opened here: the boxes hang on its body
    bool plain = false;            // ... but are out of the space: its old shape is back (test 53)
    void* old = nullptr; void* xf[popen::kMaxBoxes] = {};
    ULONGLONG notBefore = 0;       // it could not go plain where it is: not asked again until then
    popen::Box box[popen::kMaxBoxes];  // in the mesh's frame, scaled
    int n = 0;
    V3 scale;
    // what lies in it
    struct In { void* obj; int id; ULONGLONG since; } in[8] = {};
    ULONGLONG lookMs = 0;
};
Met g_met[48];
int g_faults = 0;

Met* Find(const void* obj)
{
    for (Met& m : g_met) { if (obj && m.obj == obj) { return &m; } }
    return nullptr;
}
bool Frame(void* obj, float W[12], float I[12], V3* scale, Q* q, V3* at)
{
    if (!HeavyPropObjXf(obj, W, I)) { return false; }
    float s[3], R[9];
    for (int c = 0; c < 3; ++c) {
        s[c] = std::sqrt(W[c] * W[c] + W[4 + c] * W[4 + c] + W[8 + c] * W[8 + c]);
        if (!(s[c] > 0.2f && s[c] < 5.0f)) { return false; }
        for (int r = 0; r < 3; ++r) { R[3 * r + c] = W[4 * r + c] / s[c]; }
    }
    *scale = { s[0], s[1], s[2] };
    *q = hold::FromR(R);
    *at = { W[3], W[7], W[11] };
    return true;
}
V3 Through(const float W[12], V3 p)
{
    return { W[0] * p.x + W[1] * p.y + W[2] * p.z + W[3], W[4] * p.x + W[5] * p.y + W[6] * p.z + W[7], W[8] * p.x + W[9] * p.y + W[10] * p.z + W[11] };
}

int Look(Met& m, void** out, int cap)
{
    float W[12], I[12];
    if (!m.c || !HeavyPropObjXf(m.obj, W, I)) { return 0; }
    const V3 mid = Through(W, { 0.5f * (m.c->rim[0] + m.c->floor[0]), 0.5f * (m.c->rim[1] + m.c->floor[1]), 0.5f * (m.c->rim[2] + m.c->floor[2]) });
    const float at[3] = { mid.x, mid.y, mid.z };
    PropHit hits[24];
    const int nh = PropIndexNear(at, 0.5f, propidx::kRunning, hits, 24);
    int n = 0;
    for (int i = 0; i < nh && n < cap; ++i) {
        float c[3], v[3];
        if (!hits[i].obj || hits[i].obj == m.obj || !BodyGrabBodyVel(hits[i].obj, 0, c, v)) { continue; }
        if (popen::Inside(*m.c, Through(I, { c[0], c[1], c[2] }))) { out[n++] = hits[i].obj; }
    }
    return n;
}
// IN and OUT, told once each: the proof that things stay in it, or fall out when it is tipped over
void Told(Met& m, ULONGLONG now)
{
    if (!m.c) { return; }
    void* in[8];
    const int n = Look(m, in, 8);
    float W[12], I[12], c[3] = {}, v[3] = {};
    if (!HeavyPropObjXf(m.obj, W, I)) { return; }
    BodyGrabBodyVel(m.obj, 0, c, v);
    const float tilt = std::acos(std::fmax(-1.0f, std::fmin(1.0f, W[5] / std::fmax(1e-3f, std::sqrt(W[1] * W[1] + W[5] * W[5] + W[9] * W[9]))))) * 57.3f;
    const float speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (Met::In& x : m.in) {
        if (!x.obj) { continue; }
        bool still = false;
        for (int i = 0; i < n; ++i) { still = still || in[i] == x.obj; }
        if (still) { continue; }
        PropHit p;
        if (g_lines < 300) {
            ++g_lines;
            LOG("[OPEN] OUT of '%s' after %.1f s: %s (it leans %.0f deg, %.1f m/s)", m.c->mesh, (now - x.since) / 1000.0f,
                !BodyGrabObjectAlive(x.obj, x.id) ? "something that is gone" : PropIndexGet(x.obj, &p) ? p.mesh : "?", tilt, speed);
        }
        x = Met::In{};
    }
    for (int i = 0; i < n; ++i) {
        bool known = false;
        Met::In* room = nullptr;
        for (Met::In& x : m.in) { if (x.obj == in[i]) { known = true; } else if (!x.obj && !room) { room = &x; } }
        if (known || !room) { continue; }
        int id = -1;
        PropHit p;
        BodyGrabObjectId(in[i], &id);
        *room = { in[i], id, now };
        if (g_lines < 300) { ++g_lines; LOG("[OPEN] IN '%s': %s, %d thing%s in it now", m.c->mesh, PropIndexGet(in[i], &p) ? p.mesh : "?", n, n == 1 ? "" : "s"); }
    }
}

// The mesh's boxes, scaled as this copy is, in `frame`.
void Place(const popen::Box* b, int n, V3 scale, Q q, V3 at, const pbody::Pose& frame, pbody::Solid* out)
{
    const Q iq = hold::Conj(frame.q);
    const float s = std::cbrt(scale.x * scale.y * scale.z);   // they stand turned: a copy that is not scaled evenly gets the mean
    for (int i = 0; i < n; ++i) {
        const V3 w = heavy::Add(at, hold::Rot(q, V3{ b[i].c.x * scale.x, b[i].c.y * scale.y, b[i].c.z * scale.z }));
        out[i] = pbody::Solid{};
        out[i].c = hold::Rot(iq, heavy::Sub(w, frame.pos));
        out[i].q = hold::NormQ(hold::MulQ(iq, hold::MulQ(q, b[i].q)));
        out[i].half = heavy::Mul(b[i].half, s);
    }
}
bool Fitted(Met& m, bool on)
{
    if (!m.ours || m.plain == !on) { return m.ours; }
    const int r = Turn(m.body, m.old, m.xf, m.n, on);
    if (r == 1) { m.plain = !on; return true; }
    if (r < 0) { ++g_faults; }
    if (g_lines < 300) { ++g_lines; LOG("[OPEN] *** %p: its shapes %s ***", m.obj, r < 0 ? "gave a FAULT" : "are not the ones we hung there: its physics was made anew"); }
    m = Met{};
    return false;
}

// May this mesh's body get another shape?
bool Wanted(const char* mesh)
{
    const popen::Container* c = popen::Find(mesh);
    return c && popen::Opens(*c) ? PropOpenReal : PropShapeFit && popen::HasFit(mesh);
}

}  // namespace

bool PropHasFit(const void* obj)
{
    PropHit p;
    return PropShapeFit && PropIndexGet(const_cast<void*>(obj), &p) && popen::HasFit(p.mesh);
}

bool PropOpenNow(void* obj)
{
    PropHit p;
    if ((!PropOpenReal && !PropShapeFit) || g_faults >= 2 || !PropIndexGet(obj, &p) || !(p.kind & propidx::kRunning)) { const Met* m = Find(obj); return m && m->ours; }
    if (!Wanted(p.mesh)) { return false; }
    void* body = BodyGrabBodyPtr(obj, 0);
    Met* m = Find(obj);
    if (!body) { return false; }
    if (m && m->id == p.id && m->body == body) { return m->plain ? Fitted(*m, true) : m->ours; }   // a hand takes it: its true shape, whatever the limit says
    if (!Ready()) { return false; }
    float W[12], I[12], bp[3], bq[4], cc[3], v[3];
    V3 scale, at;
    Q q;
    // at rest only: what is drawn runs a little behind the solver, and the walls are placed by what is drawn
    if (!BodyGrabBodyVel(obj, 0, cc, v) || v[0] * v[0] + v[1] * v[1] + v[2] * v[2] > 0.04f) { return false; }
    if (!Frame(obj, W, I, &scale, &q, &at) || !JointBodyPose(obj, 0, bp, bq)) { return false; }
    if (!m) { for (Met& x : g_met) { if (!x.obj) { m = &x; break; } } }
    if (!m) { for (Met& x : g_met) { if (BodyGrabBodyPtr(x.obj, 0) != x.body) { m = &x; break; } } }   // its physics has stopped: there is nothing of ours on it any more
    if (!m) { return false; }
    *m = Met{};
    m->obj = obj;
    m->id = p.id;
    m->body = body;
    m->n = popen::Fit(p.mesh, p.lmn[1], m->box, &m->c);
    const popen::Container* c = m->c;
    void* old = nullptr;
    int count = 0;
    char cls[64] = "?";
    const bool read = ShapeOf(body, &old, &count, cls, sizeof(cls));
    const bool solid = read && count == 1 && (std::strstr(cls, "dxCylinder") || std::strstr(cls, "dxBox"));
    if (!solid) {   // open by itself (bucket_medi_a), or a shape that is not for us
        if (g_lines < 300) { ++g_lines; LOG("[OPEN] '%s' %p keeps its own collision: %d shape(s), %s", p.mesh, obj, count, cls); }
        return false;
    }
    m->scale = scale;
    pbody::Solid on[popen::kMaxBoxes];
    Place(m->box, m->n, scale, q, at, { { bp[0], bp[1], bp[2] }, { bq[0], bq[1], bq[2], bq[3] } }, on);
    popen::Box l[popen::kMaxBoxes];
    for (int i = 0; i < m->n; ++i) { l[i] = { on[i].c, on[i].q, on[i].half }; }
    bool off = false;
    const char* why = "";
    const int made = m->n > 0 ? Swap(body, old, l, m->n, &off, &why, m->xf) : 0;
    m->old = old;
    if (made < 0) { ++g_faults; }
    m->ours = made == m->n && off;
    if (g_lines < 300) {
        ++g_lines;
        if (m->ours && !c) {
            LOG("[OPEN] '%s' %p fits now: its solid %s replaced by %d boxes", p.mesh, obj, cls, made);
        } else if (m->ours) {
            LOG("[OPEN] '%s' %p is open: its solid %s replaced by %d boxes (%.0f L, rim %.2f m wide)", c->mesh, obj, cls, made, c->litres, 2.0f * c->rimHalfX);
        } else {
            LOG("[OPEN] *** '%s' %p stays solid (%s): %s after %d of %d boxes%s ***", p.mesh, obj, cls, why, made < 0 ? -made - 1 : made, m->n, g_faults >= 2 ? " - no more tries this session" : "");
        }
    }
    return m->ours;
}

int PropFitSolids(void* obj, const pbody::Pose& frame, pbody::Solid* out, int cap)
{
    const Met* m = Find(obj);
    float W[12], I[12];
    V3 scale, at;
    Q q;
    if (m && m->ours && cap >= m->n && BodyGrabObjectAlive(obj, m->id)) {   // on its body: these and no others, whatever the switches say now
        if (!Frame(obj, W, I, &scale, &q, &at)) { return 0; }
        Place(m->box, m->n, scale, q, at, frame, out);
        return m->n;
    }
    PropHit p;
    popen::Box b[popen::kMaxBoxes];
    const popen::Container* c = nullptr;
    if (!PropShapeFit || !PropIndexGet(obj, &p) || !popen::HasFit(p.mesh)) { return 0; }
    const int n = popen::Fit(p.mesh, p.lmn[1], b, &c);
    if (n <= 0 || n > cap || !Frame(obj, W, I, &scale, &q, &at)) { return 0; }
    Place(b, n, scale, q, at, frame, out);
    return n;
}

namespace {
volatile LONG64 g_underMs[2] = { 0, 0 };
bool UnderWeapon(int hand)
{
    static struct { void* obj = nullptr; void* woke = nullptr; ULONGLONG ms = 0, wokeMs = 0; } s_o[2];
    float g[3], gc[9];
    if (!PropShapeFit || hand < 0 || hand > 1 || !RigGripWorldRead(hand, g, gc, nullptr)) { return false; }
    V3 pt[4] = { { g[0], g[1], g[2] } };
    int np = 1;
    WeaponTool t;
    if (WeaponBodyTool(hand, &t)) {   // along the weapon: a long one is in with its barrel only
        const V3 a = { t.a[0], t.a[1], t.a[2] }, b = { t.b[0], t.b[1], t.b[2] };
        pt[np++] = a;
        pt[np++] = heavy::Mul(heavy::Add(a, b), 0.5f);
        pt[np++] = b;
    }
    const ULONGLONG now = GetTickCount64();
    PropHit hits[12];
    const int n = PropIndexNear(g, 1.0f, propidx::kAnyPhys, hits, 12);
    for (int i = 0; i < n; ++i) {
        void* o = hits[i].obj;
        const popen::Container* c = o ? popen::Find(hits[i].mesh) : nullptr;
        float W[12], I[12];
        if (!c || !popen::Opens(*c) || !HeavyPropObjXf(o, W, I)) { continue; }
        const float up = W[5] / std::fmax(1e-3f, std::sqrt(W[1] * W[1] + W[5] * W[5] + W[9] * W[9]));
        bool over = false;
        for (int k = 0; k < np; ++k) { over = over || popen::Inside(*c, Through(I, pt[k]), up > 0.5f ? 0.30f : 0.05f); }
        if (!over) { continue; }
        const bool asleep = (hits[i].kind & propidx::kFrozen) != 0;
        // asleep it is whatever the game made of it, mostly solid: woken, weighed and (PropOpenTick, at rest) opened, so that what is let go falls in
        if (asleep && PropOpenReal && HeavyUnfix && hits[i].movable && !hits[i].anchored && (s_o[hand].woke != o || now - s_o[hand].wokeMs > 2000)) {
            const char* why = "?";
            const int r = BodyGrabWakePhysics(o, &why);
            PropGuardWrote(o, propguard::kBlow);
            s_o[hand].woke = o;
            s_o[hand].wokeMs = now;
            PropIndexTouch(o);
            if (r == 1) { PropIndexWeighNow(o); }
            if (g_lines < 300) { ++g_lines; LOG("[OPEN] '%s' %p slept: woken for the weapon over it: %s", c->mesh, o, why); }
        }
        if ((s_o[hand].obj != o || now - s_o[hand].ms > 1000) && g_lines < 300) {
            ++g_lines;
            LOG("[OPEN] the weapon in the %s hand is over '%s' %p (%s): no holster takes it here", hand ? "LEFT" : "RIGHT", c->mesh, o, asleep ? "asleep" : "awake");
        }
        s_o[hand].obj = o;
        s_o[hand].ms = now;
        return true;
    }
    return false;
}
}  // namespace
bool PropOpenUnderWeapon(int hand)
{
    const bool under = UnderWeapon(hand);
    if (hand == 0 || hand == 1) { InterlockedExchange64(&g_underMs[hand], under ? static_cast<LONG64>(GetTickCount64()) : 0); }
    return under;
}
bool PropOpenUnderNow(int hand)
{
    return (hand == 0 || hand == 1) && GetTickCount64() - static_cast<ULONGLONG>(InterlockedCompareExchange64(&g_underMs[hand], 0, 0)) < 200;
}

int PropOpenContents(void* obj, void** out, int cap)
{
    Met* m = Find(obj);
    return m && m->c && BodyGrabObjectAlive(m->obj, m->id) ? Look(*m, out, cap) : 0;
}

// N5: what the boxes cost. Our own code was timed (solids_logic: 25 us for a hand in a prop of 36 boxes); the engine's part is seen in the time from one
// update to the next, told with how many boxes are awake. Compare lines with many and with few.
static unsigned g_needed = 0;   // how often the LIMIT (not the distance) sent one back
static void Cost(ULONGLONG now)
{
    static LARGE_INTEGER s_f = {}, s_was = {};
    static ULONGLONG s_line = 0;
    static double s_sum = 0.0, s_worst = 0.0;
    static int s_n = 0;
    LARGE_INTEGER t;
    if (!s_f.QuadPart) { QueryPerformanceFrequency(&s_f); }
    QueryPerformanceCounter(&t);
    const double ms = s_was.QuadPart ? 1000.0 * static_cast<double>(t.QuadPart - s_was.QuadPart) / static_cast<double>(s_f.QuadPart) : 0.0;
    s_was = t;
    if (ms > 0.0 && ms < 250.0) { s_sum += ms; s_worst = ms > s_worst ? ms : s_worst; ++s_n; }
    if (now - s_line < 10000) { return; }
    s_line = now;
    static unsigned s_lines = 0;
    int props = 0, boxes = 0, moving = 0, most = 0, plain = 0;
    for (const Met& m : g_met) {
        float c[3], v[3];
        PropHit p;
        if (!m.obj || !m.ours || !BodyGrabObjectAlive(m.obj, m.id) || !PropIndexGet(m.obj, &p) || !(p.kind & propidx::kRunning)) { continue; }
        if (m.plain) { ++plain; continue; }
        ++props;
        boxes += m.n;
        most = m.n > most ? m.n : most;
        if (BodyGrabBodyVel(m.obj, 0, c, v) && v[0] * v[0] + v[1] * v[1] + v[2] * v[2] > 0.0025f) { ++moving; }
    }
    if (props + plain && s_n && s_lines < 200) {
        ++s_lines;
        LOG("[OPEN] COST: %d props with %d boxes run (the most on one: %d), %d of them move | an update takes %.1f ms, the longest %.1f | the limit %s: %d plain again now, it was needed %u times", props, boxes, most, moving, s_sum / s_n, s_worst,
            PropBoxLimit ? "240" : "OFF", plain, g_needed);
    }
    s_sum = s_worst = 0.0;
    s_n = 0;
}

namespace {
// Is there room for its plain shape where it lies? Against the other props by their shapes; along its edges against the level and everything else.
bool RoomPlain(const Met& m, uintptr_t player)
{
    PropHit p, hits[24];
    float W[12], I[12];
    V3 scale, at;
    Q q;
    if (!PropIndexGet(m.obj, &p) || !Frame(m.obj, W, I, &scale, &q, &at)) { return false; }
    popen::Box me;
    me.c = Through(W, { 0.5f * (p.lmn[0] + p.lmx[0]), 0.5f * (p.lmn[1] + p.lmx[1]), 0.5f * (p.lmn[2] + p.lmx[2]) });
    me.q = q;
    me.half = { 0.5f * (p.lmx[0] - p.lmn[0]) * scale.x, 0.5f * (p.lmx[1] - p.lmn[1]) * scale.y, 0.5f * (p.lmx[2] - p.lmn[2]) * scale.z };
    const float c[3] = { me.c.x, me.c.y, me.c.z };
    const int n = PropIndexNear(c, heavy::Len(me.half), propidx::kAnyPhys, hits, 24);
    if (n >= 24) { return false; }
    for (int i = 0; i < n; ++i) {
        if (!hits[i].obj || hits[i].obj == m.obj) { continue; }
        pbody::Solid so[pbody::kSolidsMax];
        const int k = SolidsOf(hits[i].obj, pbody::Pose{}, so, pbody::kSolidsMax);
        for (int j = 0; j < k; ++j) { if (popen::Meet(me, { so[j].c, so[j].q, so[j].half })) { return false; } }
    }
    const V3 h = { me.half.x - 0.02f, me.half.y - 0.02f, me.half.z - 0.02f };
    if (h.x < 0.0f || h.y < 0.0f || h.z < 0.0f) { return true; }
    const auto corner = [&](int k) { return heavy::Add(me.c, hold::Rot(me.q, V3{ k & 1 ? h.x : -h.x, k & 2 ? h.y : -h.y, k & 4 ? h.z : -h.z })); };
    const auto blocked = [&](V3 a, V3 b) {   // both ways: a ray that starts in a wall does not see it
        const int parts = heavy::Len(heavy::Sub(b, a)) > 0.95f ? 2 : 1;
        for (int i = 0; i < 2 * parts; ++i) {
            const V3 d = heavy::Mul(heavy::Sub(b, a), 1.0f / parts), s = heavy::Add(a, heavy::Mul(d, static_cast<float>(i / 2))), e = heavy::Add(s, d), f = i & 1 ? e : s, t = i & 1 ? s : e;
            const float from[3] = { f.x, f.y, f.z }, to[3] = { t.x, t.y, t.z };
            float hit[3], nr[3];
            void* own = nullptr;
            if (PhysWorldRayOwner(player, from, to, hit, nr, &own) && own != m.obj) { return true; }
        }
        return false;
    };
    for (int k = 0; k < 8; ++k) { for (int b = 1; b < 8; b <<= 1) { if (!(k & b) && blocked(corner(k), corner(k | b))) { return false; } } }
    for (int k = 0; k < 4; ++k) { if (blocked(corner(k), corner(7 - k))) { return false; } }
    return true;
}
// The boxes on running props now. d = from the player.
int Piles(const float at[3], ULONGLONG now, popen::Pile* p, Met** who)
{
    int n = 0;
    for (Met& m : g_met) {
        float c[3], v[3];
        if (!m.obj || !m.ours || m.plain || !BodyGrabObjectAlive(m.obj, m.id) || BodyGrabBodyPtr(m.obj, 0) != m.body || !BodyGrabBodyVel(m.obj, 0, c, v)) { continue; }
        popen::Pile& x = p[n];
        x = popen::Pile{};
        x.n = m.n;
        x.d = heavy::Len(V3{ c[0] - at[0], c[1] - at[1], c[2] - at[2] });
        x.on = true;
        void* in[1];
        x.may = now >= m.notBefore && v[0] * v[0] + v[1] * v[1] + v[2] * v[2] < 0.01f && !PhysWorldHoldingObject(m.obj) && !HeadWorn(m.obj) && !HeadWearPasses(m.obj) && !ImpaleHolds(m.obj) &&
                !HeavyPropPushed(m.obj) && !Look(m, in, 1);
        who[n++] = &m;
    }
    return n;
}
// Sends one back to its plain shape if the limit or the distance asks for it. True = there is room for `want` more boxes at wantD.
bool MakeRoom(const float at[3], uintptr_t player, ULONGLONG now, int want, float wantD)
{
    if (!PropBoxLimit || g_faults >= 2) { return true; }
    popen::Pile p[48];
    Met* who[48];
    const int n = Piles(at, now, p, who);
    for (int tries = 0; tries < 2; ++tries) {   // a look at the room costs some forty rays
        const int k = popen::Plain(p, n, want, wantD);
        if (k < 0) { break; }
        p[k].may = false;
        Met& m = *who[k];
        if (!RoomPlain(m, player)) { m.notBefore = now + 3000; continue; }
        const bool limit = popen::BoxesOn(p, n) + want > popen::kMostBoxes;
        if (!Fitted(m, false)) { break; }
        p[k].on = false;
        if (limit) { ++g_needed; }
        PropHit h;
        if (g_lines < 300) {
            ++g_lines;
            LOG("[OPEN] PLAIN again: '%s' %p, %d boxes, %.1f m away (%s) | %d boxes left on running props", PropIndexGet(m.obj, &h) ? h.mesh : "?", m.obj, m.n, p[k].d, limit ? "the limit" : "far off",
                popen::BoxesOn(p, n));
        }
        break;
    }
    return popen::BoxesOn(p, n) + want <= popen::kMostBoxes;
}
}  // namespace

void PropOpenTick(uintptr_t player)
{
    static ULONGLONG s_at = 0;
    const ULONGLONG now = GetTickCount64();
    if (player) { Cost(now); }
    if (!player || now - s_at < 200) { return; }
    s_at = now;
    for (Met& m : g_met) { if (m.obj && !BodyGrabObjectAlive(m.obj, m.id)) { m = Met{}; } }
    float P[12];
    if (!PropBoxLimit) { for (Met& m : g_met) { if (m.plain && BodyGrabBodyPtr(m.obj, 0) == m.body) { Fitted(m, true); } } }
    if ((!PropOpenReal && !PropShapeFit) || !LidObjWorld(reinterpret_cast<void*>(player), P)) { return; }
    const float at[3] = { P[3], P[7] + 0.8f, P[11] };
    PropHit hits[48];
    const int n = PropIndexNear(at, popen::kFitM, propidx::kRunning, hits, 48);
    MakeRoom(at, player, now, 0, 0.0f);   // what has got far
    bool asked = false;                   // one prop an update looks for room
    int tries = 2;   // a new one costs some engine calls: two an update at most
    for (int i = 0; i < n; ++i) {
        if (!hits[i].obj || hits[i].anchored || !Wanted(hits[i].mesh)) { continue; }
        Met* m = Find(hits[i].obj);
        const bool known = m && m->body == BodyGrabBodyPtr(hits[i].obj, 0);
        if (known && !m->plain) { Told(*m, now); continue; }
        if (tries <= 0 || asked) { continue; }
        float c[3], v[3];
        if (PropBoxLimit && !PhysWorldHoldingObject(hits[i].obj)) {
            if (!BodyGrabBodyVel(hits[i].obj, 0, c, v) || v[0] * v[0] + v[1] * v[1] + v[2] * v[2] > 0.04f) { continue; }   // only at rest, as PropOpenNow
            popen::Box b[popen::kMaxBoxes];
            const popen::Container* is = nullptr;
            const int want = known ? m->n : popen::Fit(hits[i].mesh, hits[i].lmn[1], b, &is);
            if (!MakeRoom(at, player, now, want, heavy::Len(V3{ c[0] - at[0], c[1] - at[1], c[2] - at[2] }))) { asked = true; continue; }
        }
        --tries;
        PropOpenNow(hits[i].obj);
    }
}

}  // namespace dlvr

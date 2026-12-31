// physdmg.cpp - PHYSICAL DAMAGE, PD-1 melee (see physdmg.h).
//
// COST: per frame with a melee weapon drawn, one 12-float copy per hand (the Holder matrix); per hit call (the swing's active frames only)
// one level radius query (2.5 m) + up to 8 enemies' health read twice + ~20 features transformed; a profile build (element reads) once
// per model. Nothing else.
#include "physdmg.h"
#include "headshield.h"   // round 25: a bucket on the head
#include "dlxhost.h"       // DlxHit - plugin hit modifiers
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "physbody.h"   // PhysObjectsNear
#include "bodygrab.h"      // BodyGrabObjectsNear / IsAi / AiDead
#include "boneblend.h"     // ItemMeshName
#include "fistswap.h"      // P2: FistSwapItemName - the held item's name
#include "twohand_logic.h" // twohand::NormMesh
#include "physbody_logic.h"   // P1: the adapter over WEAPONS' / PROPS' inventories
#include "weaponphys_table.inc"
#include "batmagnet_logic.h"
#include "weaponbody.h"    // W1: WeaponBodyRealHolder; W2: WeaponBodyDecides
#include "pushgrab.h"      // W2: PushGrabImpactHit - a contact without a swing
#include "../common/buildrva.h"
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

// The settings (PhysicalDamage, PhysicalDamageScale, PhysicalArmKg, PropSpikeStick) live in physsettings.inc since the DLX split: the layer owns them, plugin.cpp mirrors them.

namespace {

// ---- engine exports (IModelObject) ----
using ElemCountFn = unsigned(__fastcall*)(void*);
using ElemExtFn = void*(__fastcall*)(void*, float*, int);
using ElemMtxFn = const float*(__fastcall*)(void*, int);
using ElemNameFn = const char*(__fastcall*)(void*, int);
using WorldXfFn = const float*(__fastcall*)(void*);
WorldXfFn g_worldX = nullptr;
using SurfCountFn = unsigned(__fastcall*)(void*);
using SurfPtrFn = const unsigned char*(__fastcall*)(void*);
ElemCountFn g_elemCount = nullptr;
ElemExtFn   g_elemExt = nullptr;
ElemMtxFn   g_elemWorld = nullptr;
ElemNameFn  g_elemName = nullptr;
SurfCountFn g_surfCount = nullptr;
SurfPtrFn   g_surfPtr = nullptr;
int g_ready = 0;

// ---- dlvr_shapes.txt (next to the game's exe): per-mesh corrections, one per line: "<mesh> flip|double|blunt", # comments ----
struct Ovr { char mesh[64]; int rule; };
Ovr g_ovr[128];
int g_nOvr = 0;
void LoadOverrides()
{
    char path[MAX_PATH];
    const DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH) { return; }
    char* slash = std::strrchr(path, '\\');
    if (!slash) { return; }
    std::snprintf(slash + 1, static_cast<size_t>(path + MAX_PATH - slash - 1), "dlvr_shapes.txt");
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") != 0 || !f) { LOG("[PHYSDMG] no dlvr_shapes.txt (optional per-weapon edge corrections)"); return; }
    char line[256];
    while (std::fgets(line, sizeof(line), f) && g_nOvr < 128) {
        char mesh[64] = {}, rule[32] = {};
        if (line[0] == '#' || std::sscanf(line, "%63s %31s", mesh, rule) != 2) { continue; }
        const int r = physdmg::ParseOverride(rule);
        if (r == physdmg::kOvrNone) { LOG("[PHYSDMG] dlvr_shapes.txt: '%s %s' - unknown rule (flip / double / blunt)", mesh, rule); continue; }
        std::snprintf(g_ovr[g_nOvr].mesh, sizeof(g_ovr[0].mesh), "%s", mesh);
        g_ovr[g_nOvr++].rule = r;
    }
    std::fclose(f);
    LOG("[PHYSDMG] dlvr_shapes.txt: %d correction(s)", g_nOvr);
}
int OverrideOf(const char* mesh)
{
    for (int i = 0; i < g_nOvr; ++i) { if (std::strcmp(g_ovr[i].mesh, mesh) == 0) { return g_ovr[i].rule; } }
    return physdmg::kOvrNone;
}

bool Ready()
{
    if (g_ready) { return g_ready > 0; }
    HMODULE en = GetModuleHandleA("engine_x64_rwdi.dll");
    auto get = [&](const char* n) { return en ? GetProcAddress(en, n) : nullptr; };
    g_elemCount = reinterpret_cast<ElemCountFn>(get("?GetMeshElementsMatricesCount@IModelObject@@QEBAIXZ"));
    g_elemExt = reinterpret_cast<ElemExtFn>(get("?GetElementExtentsLocal@IModelObject@@QEBA?AVextents@@H@Z"));
    g_elemWorld = reinterpret_cast<ElemMtxFn>(get("?GetElementWorldMatrix@IModelObject@@QEBAAEBVmtx34@@H@Z"));
    g_elemName = reinterpret_cast<ElemNameFn>(get("?GetElementNameCStr@IModelObject@@QEBAPEBDH@Z"));
    g_surfCount = reinterpret_cast<SurfCountFn>(get("?GetNumSurfaceParams@IModelObject@@QEBAIXZ"));
    g_surfPtr = reinterpret_cast<SurfPtrFn>(get("?GetSurfaceParams@IModelObject@@QEBAPEAUSSurfParams@@XZ"));
    g_worldX = reinterpret_cast<WorldXfFn>(get("?GetWorldXform@IControlObject@@QEBAAEBVmtx34@@XZ"));
    g_ready = 1;
    LoadOverrides();
    LOG("[PHYSDMG] READY - model elements %s, surface params %s; physical damage %s (scale %.2f, arm %.1f kg)",
        g_elemCount && g_elemExt && g_elemWorld && g_elemName ? "resolved" : "MISSING (the blade table's boxes only)",
        g_surfCount && g_surfPtr ? "resolved" : "MISSING", PhysicalDamage ? "ON" : "off", PhysicalDamageScale, PhysicalArmKg);
    return true;
}

unsigned ElemCount(const void* m)
{
    __try { return g_elemCount ? g_elemCount(const_cast<void*>(m)) : 0u; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0u; }
}
bool ElemBox(const void* m, int i, float mn[3], float mx[3])
{
    if (!g_elemExt) { return false; }
    __try {
        alignas(16) float buf[64] = {};
        g_elemExt(const_cast<void*>(m), buf, i);
        for (int layout = 0; layout < 2; ++layout) {
            const int o = layout ? 4 : 3;
            bool ok = true;
            for (int k = 0; k < 3; ++k) {
                mn[k] = buf[k];
                mx[k] = buf[o + k];
                if (!std::isfinite(mn[k]) || !std::isfinite(mx[k]) || mx[k] < mn[k] || mx[k] - mn[k] > 3.0f) { ok = false; }
            }
            if (ok) { return true; }
        }
        return false;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool ElemWorld(const void* m, int i, float W[12])
{
    if (!g_elemWorld) { return false; }
    __try {
        const float* w = g_elemWorld(const_cast<void*>(m), i);
        if (!w) { return false; }
        for (int k = 0; k < 12; ++k) { W[k] = w[k]; if (!std::isfinite(W[k])) { return false; } }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool ElemName(const void* m, int i, char* out, size_t n)
{
    out[0] = 0;
    if (!g_elemName) { return false; }
    __try {
        const char* s = g_elemName(const_cast<void*>(m), i);
        if (!s) { return false; }
        size_t k = 0;
        for (; k + 1 < n && s[k]; ++k) { out[k] = s[k]; }
        out[k] = 0;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; return false; }
}

// row-major 3x4 (translation at 3 / 7 / 11)
void XfP(const float M[12], const float p[3], float o[3])
{
    for (int r = 0; r < 3; ++r) { o[r] = M[4 * r] * p[0] + M[4 * r + 1] * p[1] + M[4 * r + 2] * p[2] + M[4 * r + 3]; }
}
void XfD(const float M[12], const float d[3], float o[3])
{
    for (int r = 0; r < 3; ++r) { o[r] = M[4 * r] * d[0] + M[4 * r + 1] * d[1] + M[4 * r + 2] * d[2]; }
}
// world -> M's frame (rotation part orthonormal)
void InvP(const float M[12], const float w[3], float o[3])
{
    const float d[3] = { w[0] - M[3], w[1] - M[7], w[2] - M[11] };
    for (int c = 0; c < 3; ++c) { o[c] = M[c] * d[0] + M[4 + c] * d[1] + M[8 + c] * d[2]; }
}
void InvD(const float M[12], const float w[3], float o[3])
{
    for (int c = 0; c < 3; ++c) { o[c] = M[c] * w[0] + M[4 + c] * w[1] + M[8 + c] * w[2]; }
}

// P1: the WEAPONS inventory (weaponphys_table.inc) through the adapter
#define WP_N(a) static_cast<unsigned>(sizeof(a) / sizeof((a)[0]))
const physbody::WeaponTables kWt = { kWpBodies, WP_N(kWpBodies), kWpParts, WP_N(kWpParts), kWpMaterials, WP_N(kWpMaterials) };
#define WP_N(a) static_cast<unsigned>(sizeof(a) / sizeof((a)[0]))
const unsigned kWpItemsCount = WP_N(kWpItems);
#undef WP_N

// P2 (test 32): the held ITEM (FistSwapItemName, on the bridge since test 31) - its own catalogue row. Every rarity / skin of an item
// shares its mesh's body, but an item can name a different body than the mesh lookup guessed (a skin on another weapon's mesh): the
// item's row wins. The instance's blueprint and slot upgrades are NOT in the name (Craftplan_* rows are applied to an instance) - they
// need MAIN's instance read (TAB_BRIEF request); until then ApplyBlueprint / ApplyUpgrade have no input.
struct HeldItem {
    uintptr_t item = 0;
    char name[64] = {};
    int row = -1;
    dlvr::weaponphys::Body body;
    bool useBody = false;   // the item's body differs from the mesh's - used for the contact
};
HeldItem g_item[2];
unsigned g_itemLines = 0;
void NoteHeldItem(int hand, uintptr_t item, const char* mesh)
{
    HeldItem& hi = g_item[hand];
    if (!item || hi.item == item) { return; }
    hi = HeldItem{};
    hi.item = item;
    if (!FistSwapItemName(item, hi.name, sizeof(hi.name)) || !hi.name[0]) {
        if (g_itemLines < 40) { ++g_itemLines; LOG("[PHYSBODY] %s hand's item %p: no name from FistSwapItemName", hand ? "LEFT" : "RIGHT", reinterpret_cast<void*>(item)); }
        return;
    }
    namespace wp = dlvr::weaponphys;
    hi.row = wp::FindItem(hi.name, kWpItems, kWpItemsCount);
    const int meshBody = wp::FindBody(mesh, kWt.body, kWt.nBody);
    const int itemBody = hi.row >= 0 ? kWpItems[hi.row].body : -1;
    if (itemBody >= 0 && static_cast<unsigned>(itemBody) < kWt.nBody && itemBody != meshBody) {
        hi.useBody = wp::FromRow(kWt.body[itemBody], kWt.part, kWt.nPart, hi.body);
    }
    if (g_itemLines < 40) {
        ++g_itemLines;
        if (hi.row < 0) {
            LOG("[PHYSBODY] %s hand holds '%s' (mesh '%s'): the item is NOT in the WEAPONS catalogue's item rows - the mesh's body is used",
                hand ? "LEFT" : "RIGHT", hi.name, mesh);
        } else {
            const wp::ItemRow& r = kWpItems[hi.row];
            LOG("[PHYSBODY] %s hand holds '%s' (mesh '%s'): item row -> body '%s' (%s), game damage %.0f, %d upgrade slots, %s-handed | "
                "blueprint / upgrades on this instance: not readable yet (MAIN request)", hand ? "LEFT" : "RIGHT", hi.name, mesh,
                itemBody >= 0 && static_cast<unsigned>(itemBody) < kWt.nBody ? kWt.body[itemBody].mesh : "?",
                itemBody == meshBody ? "the same as the mesh's" : hi.useBody ? "DIFFERS from the mesh's - the item's is used" : "unbuildable",
                r.gameDamage, r.slots, r.twoHanded ? "two" : "one");
        }
    }
}

// ---- profiles, cached by mesh ----
struct Prof {
    char mesh[96] = {};
    physdmg::Profile p;
    dlvr::weaponphys::Body body;   // P1: the catalogue body (hasBody)
    bool hasBody = false;
    int bladeBoxes = 0;            // boxes the catalogue made plates
    bool built = false;
    float measuredKg = 0.0f;
    physdmg::Calib cal = {};  // the calibrated game damage per hit at x1 (a whole weapon's; a worn one uses its whole one's)
    int   whole = -1;        // HIT4: a worn mesh: the place of the same weapon without the suffix
    bool  asWhole = false;   // its own build gave nothing, or lost the edge: the whole one's profile is used
};
constexpr int kProfs = 256;
Prof g_prof[kProfs];
int g_nProf = 0;
float g_pendingKg[64];
char  g_pendingMesh[64][96];
int   g_nPending = 0;

Prof* FindProf(const char* mesh)
{
    for (int i = 0; i < g_nProf; ++i) { if (std::strcmp(g_prof[i].mesh, mesh) == 0) { return &g_prof[i]; } }
    return nullptr;
}
Prof* NewProf(const char* mesh)
{
    if (g_nProf >= kProfs) { return nullptr; }
    char base[96];
    int whole = -1;
    if (physdmg::WornBase(mesh, base, sizeof(base))) {
        Prof* w = FindProf(base);
        if (!w) { w = NewProf(base); }   // not built: it holds the calibration (a whole name makes no further one)
        if (!w || g_nProf >= kProfs) { return nullptr; }
        whole = static_cast<int>(w - g_prof);
    }
    Prof& p = g_prof[g_nProf++];
    p = Prof{};
    p.whole = whole;
    std::snprintf(p.mesh, sizeof(p.mesh), "%s", mesh);
    for (int i = 0; i < g_nPending; ++i) {
        if (std::strcmp(g_pendingMesh[i], mesh) == 0) { p.measuredKg = g_pendingKg[i]; }
    }
    return &p;
}

bool Usable(const Prof* p) { return p && p->built && p->p.n > 0; }
bool Sharp(const physdmg::Profile& p) { for (int i = 0; i < p.n; ++i) { if (p.f[i].type == physdmg::kEdge || p.f[i].type == physdmg::kPoint) { return true; } } return false; }
// HIT4: the profile of this name that can be used: its own, else the same weapon's without the wear suffix. nullptr = neither is built.
Prof* ProfOf(Prof* p)
{
    if (!p) { return nullptr; }
    Prof* w = p->whole >= 0 ? &g_prof[p->whole] : nullptr;
    if (Usable(p) && !(p->asWhole && Usable(w))) { return p; }
    return Usable(w) ? w : p->built ? p : nullptr;
}
Prof* ProfOfMesh(const char* norm)
{
    if (!norm) { return nullptr; }
    if (Prof* p = FindProf(norm)) { return ProfOf(p); }
    char base[96];
    return physdmg::WornBase(norm, base, sizeof(base)) ? ProfOf(FindProf(base)) : nullptr;
}
physdmg::Calib& CalOf(Prof& p) { return p.whole >= 0 ? g_prof[p.whole].cal : p.cal; }

// Build the profile from the model's oh_ elements (in the Holder frame, thickness known), else the table's boxes.
void Build(Prof& pf, const void* model, const bladeline::BladeRow* row, const bladeline::BladeBox* tbl, const float H[12])
{
    physdmg::Box bx[16];
    int nb = 0;
    int nElem = 0, nOh = 0;
    float trail[2][3] = {};
    bool trailOk[2] = {};
    char others[200] = {};
    size_t ol = 0;
    const unsigned cnt = ElemCount(model);
    for (unsigned i = 0; i < cnt && i < 128; ++i) {
        char nm[48];
        if (!ElemName(model, static_cast<int>(i), nm, sizeof(nm))) { continue; }
        ++nElem;
        float mn[3], mx[3], W[12];
        const int ti = std::strcmp(nm, "DTrailStart1") == 0 ? 0 : std::strcmp(nm, "DTrailEnd1") == 0 ? 1 : -1;
        if (ti >= 0 && ElemWorld(model, static_cast<int>(i), W)) {   // the swing trail's ends: its artists put it on the working edge
            const float wp[3] = { W[3], W[7], W[11] };
            InvP(H, wp, trail[ti]);
            trailOk[ti] = true;
            continue;
        }
        if (!ElemBox(model, static_cast<int>(i), mn, mx) || !ElemWorld(model, static_cast<int>(i), W)) { continue; }
        const float sz[3] = { mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2] };
        if (std::strncmp(nm, "oh_", 3) != 0) {
            if (sz[0] + sz[1] + sz[2] > 0.01f && ol + 40 < sizeof(others)) {
                ol += std::snprintf(others + ol, sizeof(others) - ol, "%s%s %.0fx%.0fx%.0f", ol ? ", " : "", nm, sz[0] * 1000, sz[1] * 1000, sz[2] * 1000);
            }
            continue;
        }
        ++nOh;
        if (nb >= 16) { continue; }
        // the element box -> the Holder frame: centre and the three half-axis vectors, sorted by length
        const float cl[3] = { 0.5f * (mn[0] + mx[0]), 0.5f * (mn[1] + mx[1]), 0.5f * (mn[2] + mx[2]) };
        float cw[3];
        XfP(W, cl, cw);
        physdmg::Box& b = bx[nb];
        InvP(H, cw, b.c);
        int ord[3] = { 0, 1, 2 };
        for (int a = 0; a < 3; ++a) { for (int c = a + 1; c < 3; ++c) { if (sz[ord[c]] > sz[ord[a]]) { const int t = ord[a]; ord[a] = ord[c]; ord[c] = t; } } }
        float axL[3] = {}, axW[3] = {};
        axL[ord[0]] = 0.5f * sz[ord[0]];
        axW[ord[1]] = 0.5f * sz[ord[1]];
        float wl[3], ww[3];
        XfD(W, axL, wl);
        XfD(W, axW, ww);
        InvD(H, wl, b.l);
        InvD(H, ww, b.w);
        b.t = 0.5f * sz[ord[2]];
        ++nb;
    }
    const char* src = "the model's oh_ elements (thickness read)";
    if (nb == 0 && row && tbl) {
        for (unsigned k = 0; k < row->boxN && nb < 16; ++k) {
            const bladeline::BladeBox& t = tbl[row->box0 + k];
            physdmg::Box& b = bx[nb++];
            for (int j = 0; j < 3; ++j) { b.c[j] = t.c[j]; b.l[j] = t.l[j]; b.w[j] = t.w[j]; }
            b.t = -1.0f;
        }
        src = "the blade table's boxes (no thickness - the cut hint decides)";
    }
    // the shaft: the table row's, else the longest box's direction
    float shaft[3] = { 0, 1, 0 };
    float tip = 0.6f;
    if (row) {
        for (int j = 0; j < 3; ++j) { shaft[j] = row->dir[j]; }
        tip = row->tipM;
    } else if (nb) {
        int li = 0;
        for (int k = 1; k < nb; ++k) { if (physdmg::Len(bx[k].l) > physdmg::Len(bx[li].l)) { li = k; } }
        physdmg::Unit(bx[li].l, shaft);
        tip = 0.0f;
        for (int k = 0; k < nb; ++k) { const float s = physdmg::Dot(bx[k].c, shaft) + physdmg::Len(bx[k].l); if (s > tip) { tip = s; } }
    }
    // the cut hint, only where a box's thickness is unknown: the mesh name's weapon kind (the game's data calls these DamageType_Cut)
    bool cut = false;
    {
        static const char* const kCut[] = { "machete", "knife", "sword", "katana", "axe", "cleaver", "sickle", "dagger", "blade", "scythe",
                                            "saw", "spear", "khopesh", "kukri", "scalpel", "razor", nullptr };
        for (int i = 0; kCut[i]; ++i) { if (std::strstr(pf.mesh, kCut[i])) { cut = true; break; } }
    }
    // P1: the catalogue body - its edged parts make plates of thick hit boxes (28d: 10 of 22 blades had no edge), its mass wins
    pf.hasBody = physbody::WeaponBody(kWt, pf.mesh, pf.body);
    bool blade[16] = {};
    pf.bladeBoxes = pf.hasBody ? physbody::BladeBoxes(pf.body, shaft, bx, nb, blade) : 0;
    physdmg::BuildProfile(shaft, tip, bx, nb, cut, pf.p, pf.hasBody ? blade : nullptr);
    // P0 mass order: the engine (weighed live) > the engine's weights recorded in test 28d / the hand > the box guess
    const Prof* whole = pf.whole >= 0 ? &g_prof[pf.whole] : nullptr;   // HIT4: what is known of the whole one by name is true for the worn one
    if (whole && !(pf.measuredKg > 0.0f)) { pf.measuredKg = whole->measuredKg; }
    int known = physdmg::kMassBox;
    float knownKg = pf.measuredKg > 0.0f ? 0.0f : physdmg::KnownMass(pf.mesh, &known);
    if (whole && !(pf.measuredKg > 0.0f) && !(knownKg > 0.0f)) { knownKg = physdmg::KnownMass(whole->mesh, &known); }
    physdmg::MassFromBoxes(shaft, bx, nb, cut, pf.p, pf.measuredKg > 0.0f ? pf.measuredKg : knownKg);
    pf.p.massSrc = pf.measuredKg > 0.0f ? physdmg::kMassEngine : knownKg > 0.0f ? known : physdmg::kMassBox;
    if (pf.hasBody && pf.body.mass > 0.0f) { physbody::MassToProfile(pf.body, pf.p); }   // P1: the catalogue wins (physbody_logic.h)
    // single-edged blades: the trail's side cuts, the other rim is the spine (an ambiguous trail leaves both); then dlvr_shapes.txt
    char edgeSay[96] = "no long blade";
    if (trailOk[0] && trailOk[1]) {
        const float mid[3] = { 0.5f * (trail[0][0] + trail[1][0]), 0.5f * (trail[0][1] + trail[1][1]), 0.5f * (trail[0][2] + trail[1][2]) };
        int amb = 0;
        const int done = physdmg::ResolveSingleEdge(pf.p, bx, nb, mid, &amb);
        if (done || amb) {
            std::snprintf(edgeSay, sizeof(edgeSay), "%d single-edged by the swing trail, %d left double (trail centred)", done, amb);
        }
    } else {
        std::snprintf(edgeSay, sizeof(edgeSay), "no swing trail on the model - blades double-edged");
    }
    int ovr = OverrideOf(pf.mesh);
    if (ovr == physdmg::kOvrNone && whole) { ovr = OverrideOf(whole->mesh); }
    physdmg::ApplyOverride(pf.p, ovr);
    pf.built = true;
    pf.asWhole = whole && Usable(whole) && (pf.p.n <= 0 || (Sharp(whole->p) && !Sharp(pf.p)));   // wear takes no edge away: that is a failed read
    static int s_said = 0;
    if (s_said < 120) {
        ++s_said;
        int cnts[4] = {};
        for (int i = 0; i < pf.p.n; ++i) { ++cnts[pf.p.f[i].type & 3]; }
        LOG("[PHYSDMG] PROFILE '%s' from %s: %d boxes (%d oh_ of %d elements) -> %d edges, %d points, %d blunt faces, %d handle | "
            "%.2f kg%s, centre of mass %.2f m up the shaft, tip %.2f m | edges: %s%s | other elements: %s",
            pf.mesh, src, nb, nOh, nElem, cnts[physdmg::kEdge], cnts[physdmg::kPoint], cnts[physdmg::kBlunt], cnts[physdmg::kHandle], pf.p.mass,
            pf.p.massSrc == physdmg::kMassCatalogue ? " (the WEAPONS catalogue)" : pf.p.massSrc == physdmg::kMassEngine ? " (weighed by the engine)"
                : pf.p.massSrc == physdmg::kMassSeed ? " (the engine's, recorded in test 28d)" : pf.p.massSrc == physdmg::kMassHand ? " (the hand)"
                : " (box guess x0.115)", pf.p.comS, pf.p.tip, edgeSay,
            ovr == physdmg::kOvrFlip ? " + dlvr_shapes FLIP" : ovr == physdmg::kOvrDouble ? " + dlvr_shapes DOUBLE" : ovr == physdmg::kOvrBlunt ? " + dlvr_shapes BLUNT" : "",
            ol ? others : "-");
        if (pf.hasBody) {
            char parts[240] = {};
            size_t pl = 0;
            for (int i = 0; i < pf.body.n && pl + 48 < sizeof(parts); ++i) {
                const dlvr::weaponphys::Part& q = pf.body.p[i];
                pl += std::snprintf(parts + pl, sizeof(parts) - pl, "%s%s %.2f-%.2f m%s%s", i ? ", " : "", q.name, q.s0, q.s1,
                                    q.edge ? " edge " : "", q.edge ? dlvr::weaponphys::EdgeName(q.edge) : "");
            }
            LOG("[PHYSBODY] '%s' from the WEAPONS catalogue: family %s, %.2f kg (engine %s), balance %.2f m, %d parts: %s | %d of %d hit "
                "boxes made blades", pf.mesh, pf.body.family, pf.body.mass, pf.measuredKg > 0.0f ? "weighed" : "not weighed yet",
                pf.body.comS, pf.body.n, parts, pf.bladeBoxes, nb);
        } else {
            LOG("[PHYSBODY] '%s' NOT in the WEAPONS catalogue - box profile, mass from %s", pf.mesh, physdmg::MassSrcName(pf.p.massSrc));
        }
        for (int i = 0; i < pf.p.n && i < 8; ++i) {
            const physdmg::Feat& f = pf.p.f[i];
            LOG("[PHYSDMG]   %-6s at (%.3f %.3f %.3f) facing (%.2f %.2f %.2f) size %.3f m", physdmg::FeatName(f.type), f.p[0], f.p[1], f.p[2],
                f.n[0], f.n[1], f.n[2], f.half);
        }
    }
}

// ---- per hand tracking ----
constexpr int kHist = 12;   // past holder poses (~130 ms at 90 Hz) - the P0 speed window looks back 35-100 ms
struct Track {
    const void* model = nullptr;
    const void* row = nullptr;      // HIT4: the blade row it was looked at with, the mesh name now, and one seen but not settled yet
    char mesh[96] = {}, next[96] = {};
    ULONGLONG lookAt = 0;
    Prof* prof = nullptr;
    float H[12] = {};
    float grip[3] = {};
    LONG64 qpc = 0;
    bool ok = false;
    float hH[kHist][12] = {};   // hH[0] = the newest PAST pose
    LONG64 hQpc[kHist] = {};    // 0 = empty
};
Track g_tr[2];
constexpr ULONGLONG kNameMs = 250;
unsigned g_swapLines = 0;
LONG64 g_qpf = 0;

// ---- enemy health (BodyPartsHealthModule: entity = control object + 0x10, modules[] at +0xC10, slot 23; camhook's registrar read) ----
constexpr size_t kModulesOff = 0xC10;
constexpr size_t kSlotBodyParts = 23, kSlotHealth = 22;
constexpr size_t kFieldOffs[6] = { 0xC8, 0xCC, 0xD0, 0xD4, 0xD8, 0x78 };   // head, leg R, leg L, arm R, arm L, body
const char* const kFieldNames[6] = { "head", "right leg", "left leg", "right arm", "left arm", "body" };
int g_entityOff = -1;   // the AI object -> entity offset that verified (by RTTI), -2 none found

bool RttiName(uintptr_t obj, char* out, size_t n)
{
    out[0] = 0;
    __try {
        const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(obj);
        const uintptr_t col = *reinterpret_cast<const uintptr_t*>(vt - 8);
        if (*reinterpret_cast<const uint32_t*>(col) != 1) { return false; }
        const uint32_t td = *reinterpret_cast<const uint32_t*>(col + 12), self = *reinterpret_cast<const uint32_t*>(col + 20);
        const char* name = reinterpret_cast<const char*>(col - self + td + 16);
        if (std::strncmp(name, ".?AV", 4) != 0) { return false; }
        size_t i = 0;
        for (const char* p = name + 4; *p && *p != '@' && i + 1 < n; ++p) { out[i++] = *p; }
        out[i] = 0;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; return false; }
}
uintptr_t ModuleOf(uintptr_t entity, size_t slot)
{
    __try { return *reinterpret_cast<const uintptr_t*>(entity + kModulesOff + slot * 8); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
uintptr_t HealthModuleOf(void* ai)
{
    static const int kOffs[] = { 0x10, 0x28, 0x0, 0x18, 0x20, 0x8 };
    auto tryOff = [&](int off) -> uintptr_t {
        const uintptr_t e = reinterpret_cast<uintptr_t>(ai) + off;
        const size_t slots[2] = { kSlotBodyParts, kSlotHealth };
        for (size_t slot : slots) {
            const uintptr_t m = ModuleOf(e, slot);
            char cls[64];
            if (m && RttiName(m, cls, sizeof(cls)) && std::strstr(cls, "HealthModule")) { return m; }
        }
        return 0;
    };
    if (g_entityOff >= 0) { return tryOff(g_entityOff); }
    if (g_entityOff == -2) { return 0; }
    for (int off : kOffs) {
        const uintptr_t m = tryOff(off);
        if (m) {
            g_entityOff = off;
            char cls[64];
            RttiName(m, cls, sizeof(cls));
            LOG("[PHYSDMG] enemy health found: the AI object + 0x%X = the entity, its module '%s'", off, cls);
            return m;
        }
    }
    static int tries = 0;
    if (++tries >= 20) {
        g_entityOff = -2;
        LOG("[PHYSDMG] *** enemy health NOT found on 20 enemies (no HealthModule at modules[22/23] for any tried offset) - hits keep the "
            "game's damage; the physical number is logged only ***");
    }
    return 0;
}
bool ReadHealth(uintptr_t m, float v[6])
{
    __try {
        for (int i = 0; i < 6; ++i) {
            float f = *reinterpret_cast<const float*>(m + kFieldOffs[i]);
            if (!std::isfinite(f) || f < 0.0f || f > 1.0e5f) { f = 0.0f; }   // not a float health (the body field may be an integer): ignored
            v[i] = f;
        }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

struct Snap { void* ai; uintptr_t mod; float h[6]; };
struct HitCtx {
    bool active = false;
    bool punch = false;                       // F1: a bare fist's
    bool worn = false;                        // HIT4
    int hand = 0;
    Prof* prof = nullptr;
    physdmg::Strike st;
    float physMul = 1.0f, totalMul = 1.0f, baseMul = 1.0f;
    bool calibrating = false;
    float rawSpeed = 0.0f, windowMs = 0.0f;   // P0: the one-frame speed (logged beside the trusted one)
    bool capped = false;
    float levelBase = 0.0f, dGame = 0.0f;     // P0: the curve's level and the game damage it asked for
    int levelN = 0;
    physbody::WeaponHit wh;                   // P1: the catalogue's part / material / mode (wh.part < 0 = none)
    int boxType = -1;                         // the box profile's damage kind before the catalogue rescored it
    Snap snap[8];
    int ns = 0;
};
HitCtx g_hit;
unsigned g_hitLines = 0;

// P0: the session's level - the median measured game damage per hit over every calibrated weapon (rarity-blind: one legendary sickle
// moves the median one place, not the curve).
float LevelBase(int* n)
{
    float v[kProfs];
    int k = 0;
    for (int i = 0; i < g_nProf; ++i) { const float b = physdmg::CalibLevel(g_prof[i].cal); if (b > 0.0f) { v[k++] = b; } }
    if (n) { *n = k; }
    return physdmg::MedianOf(v, k);
}

physdmg::StrikeCfg Cfg()
{
    physdmg::StrikeCfg c;
    c.armKg = PhysicalArmKg;
    c.scale = PhysicalDamageScale;
    return c;
}

// W2: the one damage of a contact, waiting for its delivery
constexpr ULONGLONG kOrderMs = 90;
struct Order {
    bool on = false, bucket = false;   // bucket: it met the bucket, not the head
    void* ai = nullptr;
    int id = -1;
    physdmg::Strike st;
    float origin[3] = {};
    char kind[12] = {}, bone[24] = {};
    ULONGLONG at = 0;
};
Order g_order[2];
ULONGLONG g_askedAt[2] = {};       // the swing's last hit call: a swing is on
float g_baseMul[2] = { 1.0f, 1.0f };
unsigned g_held = 0;               // hit calls not made: the weapon touched nobody
// G: the swing's own hit is back (melee_sure_hit)
ULONGLONG g_contactOut[2] = {};    // a contact's damage went out
struct Hurt { void* ai = nullptr; ULONGLONG at = 0; };
Hurt g_swingHurt[2][4];            // whom this hand's swing line hurt last
bool g_lineHit[2] = {};            // this call is the swing's line, no contact with it
unsigned g_lineHits = 0, g_lineCalls = 0, g_spent = 0;
void NoteSwingHurt(int hand, void* ai)
{
    Hurt* to = &g_swingHurt[hand][0];
    for (Hurt& x : g_swingHurt[hand]) { if (x.ai == ai) { to = &x; break; } if (x.at < to->at) { to = &x; } }
    *to = { ai, GetTickCount64() };
}
ULONGLONG SwingHurtAt(int hand, void* ai) { for (const Hurt& x : g_swingHurt[hand]) { if (x.ai == ai) { return x.at; } } return 0; }

}  // namespace

namespace {
constexpr float kFistKg = 1.34f;         // the hand and the arm's share behind it (the fists' catalogue row)
constexpr float kGuessLevel = 25.0f;     // nothing measured yet this session: a hit of the reference energy deals this, as a starting weapon's
physdmg::Strike PunchOf(float mps)
{
    physdmg::Strike s;
    s.speed = s.into = std::fmin(mps, physdmg::SpeedCap(0.0f, physdmg::SpeedCfg{}));
    s.align = 1.0f;
    physdmg::Rescore(s, physdmg::kBlunt, kFistKg, Cfg());
    return s;
}
bool SnapOf(void* ai, Snap& s)
{
    s.ai = ai;
    s.mod = HealthModuleOf(ai);
    return s.mod && ReadHealth(s.mod, s.h);
}
float TookOf(const Snap& s)              // < 0 = not readable
{
    float now[6], d = 0.0f;
    if (!ReadHealth(s.mod, now)) { return -1.0f; }
    for (int k = 0; k < 6; ++k) { d += std::fmax(0.0f, s.h[k] - now[k]); }
    return d;
}
bool IsPunch(const Order& o) { return o.on && !std::strcmp(o.kind, "fist"); }
}  // namespace

physdmg::StrikeCfg PhysDmgCfg() { return Cfg(); }
void PhysDmgPunch(int hand, void* ai, int id, float mps, const char* bone, const float origin[3], bool bucket) { PhysDmgContact(hand, ai, id, PunchOf(mps), "fist", bone, origin, bucket); }
float PhysDmgPunchDamage(float mps)
{
    int n = 0;
    const float level = LevelBase(&n);
    return physdmg::GameDamageOf(PunchOf(mps).damage, n > 0 ? level : kGuessLevel, Cfg());
}
float PhysDmgFlightHit(uintptr_t player, void* ai, const physdmg::Strike& st, const float origin[3], float* took, const char** why)
{
    int n = 0;
    const float level = LevelBase(&n), d = PhysicalDamage ? physdmg::GameDamageOf(st.damage, n > 0 ? level : kGuessLevel, Cfg()) : 0.0f;
    Snap was;
    const bool known = SnapOf(ai, was);
    *why = PhysicalDamage ? "under 1 point: nothing" : "physical_damage is off";
    const bool ok = d >= 1.0f && PushGrabImpactHit(ai, reinterpret_cast<void*>(player), d, origin, why);
    *took = !ok ? 0.0f : known ? TookOf(was) : -1.0f;
    return d;
}

// ---- PP2: the break. Read from OUR binaries (gamedll 97046bba, engine e9fbfc2c), 2026-12-29:
//   A ChunkObject's IControlObject is at +24, vtable +1656D50. Its slot +A0 is the engine's exported IControlObject::TakeDamage(const SDamageInfo&): it CLONES the
//   record (the record's own slot +8), sets the target, calls the object's slot +88 = OnTakeDamage (+A65FE0), and tells the other players. Ours may lie on the stack.
//   +A65FE0: damage type 7 / 8 (a collision) counts a tenth. Nothing happens if the preset's health ([control +B0] +0) or its own (control +2BC) is not over 0, or
//   if the tenth is under the preset's threshold ([+B0] +4); else its own health goes down by it, and at 0 it breaks: sound, effect, pieces, the enemies hear it.
//   The attacker may be null (tested at +A6608C and +A98C44); only a preset that asks for a skill ([+B0] +8 > 0) refuses then.
//   The record, 0xA8 bytes, field by field as the game's own caller +277A6F fills it before it calls the same slot.
namespace {
constexpr uintptr_t kChunkVtRva = 0x1656D50, kOnDamageRva = 0xA65FE0, kInfoVtRva = 0x1443F38, kInfoCloneRva = 0x278F60;
constexpr unsigned char kOnDamageHead[23] = { 0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xB9, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9 };
constexpr unsigned char kInfoCloneHead[14] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xB9, 0xA8, 0x00, 0x00, 0x00 };
constexpr size_t kChunkControl = 24, kChunkPreset = 0xB0, kChunkHealth = 0x2BC, kSlotOnDamage = 0x88, kSlotTakeDamage = 0xA0;
struct alignas(16) DamageRecord {
    uintptr_t vt = 0; void* attacker = nullptr; void* target = nullptr;
    float amount = 0.0f, force = 0.0f, at[3] = {}, dir[3] = {};
    int part = -1, type = 7;
    unsigned char specific = 1, pad41[7] = {};
    int id48 = -1, z4c[2] = {}, flags = 0x8000000, z58[2] = {};
    float v60[4] = {};
    int v70[4] = { -1, 0, -1, 0 };
    int m80 = -1; float k84 = 1.0f, k88 = 1.0f; int pad8c = 0;
    void* p90 = nullptr; unsigned short w98 = 0, pad9a = 0; float k9c = 1.0f, ka0 = -1.0f; int pada4 = 0;
};
static_assert(offsetof(DamageRecord, amount) == 0x18 && offsetof(DamageRecord, at) == 0x20 && offsetof(DamageRecord, dir) == 0x2C && offsetof(DamageRecord, type) == 0x3C &&
              offsetof(DamageRecord, id48) == 0x48 && offsetof(DamageRecord, flags) == 0x54 && offsetof(DamageRecord, v60) == 0x60 && offsetof(DamageRecord, v70) == 0x70 &&
              offsetof(DamageRecord, m80) == 0x80 && offsetof(DamageRecord, p90) == 0x90 && offsetof(DamageRecord, k9c) == 0x9C && sizeof(DamageRecord) == 0xB0, "the game's damage record");
uintptr_t g_breakGd = 0;
int g_breakState = 0;     // 0 not asked, 1 proven, -1 refused
int g_breakFaults = 0;
bool BreakBytes(uintptr_t gd)
{
    __try {
        return *reinterpret_cast<const uintptr_t*>(gd + kChunkVtRva + kSlotOnDamage) == gd + kOnDamageRva && std::memcmp(reinterpret_cast<const void*>(gd + kOnDamageRva), kOnDamageHead, sizeof(kOnDamageHead)) == 0 &&
               *reinterpret_cast<const uintptr_t*>(gd + kInfoVtRva + 8) == gd + kInfoCloneRva && std::memcmp(reinterpret_cast<const void*>(gd + kInfoCloneRva), kInfoCloneHead, sizeof(kInfoCloneHead)) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool BreakReady()
{
    if (g_breakState) { return g_breakState > 0; }
    const uintptr_t gd = reinterpret_cast<uintptr_t>(GetModuleHandleA("gamedll_x64_rwdi.dll"));
    if (!gd) { return false; }
    g_breakState = ::dlvr::buildrva::ModuleBuild(::dlvr::buildrva::kGamedll) == ::dlvr::buildrva::kSteam && BreakBytes(gd) ? 1 : -1;
    g_breakGd = gd;
    LOG("[POT] the game's damage call on a breakable prop %s", g_breakState > 0 ? "checked: pots can be broken on an enemy" : "NOT the one that was read (another build of the game): pots break by the engine's own collision only");
    return g_breakState > 0;
}
// 1 read, 0 not a ChunkObject, -1 a fault
int ChunkRead(void* obj, float* health, float* most, float* threshold)
{
    __try {
        const uintptr_t c = reinterpret_cast<uintptr_t>(obj) + kChunkControl;
        if (*reinterpret_cast<const uintptr_t*>(c) != g_breakGd + kChunkVtRva) { return 0; }
        const float* preset = *reinterpret_cast<const float* const*>(c + kChunkPreset);
        if (!preset) { return 0; }
        *health = *reinterpret_cast<const float*>(c + kChunkHealth);
        *most = preset[0];
        *threshold = preset[1];
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
bool CallTakeDamage(void* obj, const DamageRecord* r)
{
    __try {
        const uintptr_t c = reinterpret_cast<uintptr_t>(obj) + kChunkControl;
        const auto fn = *reinterpret_cast<void(__fastcall* const*)(uintptr_t, const DamageRecord*)>(*reinterpret_cast<const uintptr_t*>(c) + kSlotTakeDamage);
        fn(c, r);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}  // namespace

bool PropIsBroken(void* obj, int id)
{
    float h = 0.0f, most = 0.0f, thr = 0.0f;
    return obj && BreakReady() && BodyGrabObjectAlive(obj, id) && ChunkRead(obj, &h, &most, &thr) == 1 && most > 0.0f && h <= 0.0f;
}

bool PropBreak(void* obj, int id, const float at[3], const float vel[3], const char** why)
{
    const char* dummy = nullptr;
    if (!why) { why = &dummy; }
    if (!obj || !at || !vel || !std::isfinite(at[0] + at[1] + at[2] + vel[0] + vel[1] + vel[2])) { *why = "no prop / place"; return false; }
    if (g_breakFaults >= 2) { *why = "off after 2 faults"; return false; }
    if (!BreakReady()) { *why = "the damage call is not proven in this build of the game"; return false; }
    if (!BodyGrabObjectAlive(obj, id)) { *why = "it is gone already"; return false; }
    float h = 0.0f, most = 0.0f, thr = 0.0f;
    const int r = ChunkRead(obj, &h, &most, &thr);
    if (r != 1) { *why = r < 0 ? "it could not be read" : "it is no breakable of the game's (a ChunkObject)"; return false; }
    if (!(most > 0.0f)) { *why = "its preset does not break"; return false; }
    if (!(h > 0.0f)) { *why = "it is broken already"; return false; }
    if (!(h < 1.0e6f) || !(thr < 1.0e6f)) { *why = "its health makes no sense"; return false; }
    DamageRecord d;
    d.vt = g_breakGd + kInfoVtRva;
    d.amount = 10.0f * (std::fmax(h, thr) + 1.0f);   // a collision counts a tenth
    const float l = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    for (int k = 0; k < 3; ++k) { d.at[k] = at[k]; d.dir[k] = l > 1e-3f ? -vel[k] / l : k == 1 ? 1.0f : 0.0f; }   // against its way, as a collision's: the game turns it round
    if (!CallTakeDamage(obj, &d)) { ++g_breakFaults; *why = "the game's call FAULTED"; LOG("[POT] *** the game's damage call FAULTED on %p ***", obj); return false; }
    if (!BodyGrabObjectAlive(obj, id)) { *why = "broken"; return true; }
    const float was = h;
    if (ChunkRead(obj, &h, &most, &thr) == 1 && h <= 0.0f) { *why = "broken"; return true; }
    *why = h < was ? "it was hurt but held" : "the game did not take the damage";
    return false;
}

float PhysDmgBlunt(float kg, float mps)
{
    if (!(kg > 0.0f) || !(mps > 0.0f)) { return 0.0f; }
    physdmg::Strike s;
    s.speed = s.into = mps;
    s.align = 1.0f;
    physdmg::Rescore(s, physdmg::kBlunt, kg, Cfg());
    int n = 0;
    const float level = LevelBase(&n);
    return physdmg::GameDamageOf(s.damage, n > 0 ? level : kGuessLevel, Cfg());
}

void PhysDmgMind(void* ai, char* out, size_t n, float* health)
{
    out[0] = 0;
    Snap s;
    *health = -1.0f;
    if (!ai || !SnapOf(ai, s)) { return; }   // finds the entity too
    for (float h : s.h) { *health = std::fmax(*health, h); }
    constexpr char kEnd[] = "LogicModule";
    constexpr size_t kEndN = sizeof(kEnd) - 1;
    for (size_t slot = 0; g_entityOff >= 0 && slot < 48; ++slot) {
        const uintptr_t m = ModuleOf(reinterpret_cast<uintptr_t>(ai) + g_entityOff, slot);
        char cls[96];
        if (!m || !RttiName(m, cls, sizeof(cls))) { continue; }
        const size_t l = std::strlen(cls);
        if ((l > kEndN && !std::strcmp(cls + l - kEndN, kEnd)) || !std::strcmp(cls, "VolatileModule")) {   // a volatile's mind has no "Logic" in its name
            strncpy_s(out, n, cls, _TRUNCATE); return; }
    }
}

float PhysDmgHealth(void* ai)
{
    Snap s;
    if (!ai || !SnapOf(ai, s)) { return -1.0f; }
    float least = -1.0f;
    for (float h : s.h) { if (h > 0.0f && (least < 0.0f || h < least)) { least = h; } }
    return least;
}

void PhysDmgContact(int hand, void* ai, int id, const physdmg::Strike& st, const char* kind, const char* bone, const float origin[3], bool bucket)
{
    if (hand < 0 || hand > 1 || !ai || !PhysicalDamage || !(st.damage > 0.0f)) { return; }
    if (BodyGrabAiDead(ai) != 0) { return; }
    const ULONGLONG hurt = SwingHurtAt(hand, ai), clock = GetTickCount64();
    if (std::strcmp(kind, "fist") != 0 && physdmg::ContactSpent(MeleeSureHit, hurt, clock)) {
        if (++g_spent % 25 == 1) { LOG("[PHYSDMG] SURE-HIT %s hand: the %s contact on %s is the blow the swing's line dealt %llu ms ago: no second damage (%u so far)", hand ? "LEFT" : "RIGHT", kind, bone, clock - hurt, g_spent); }
        return;
    }
    Order& o = g_order[hand];
    const bool more = o.on && o.ai == ai && o.id == id && !std::strcmp(o.kind, kind);   // the next limb of the same blow, the first not out yet
    float had = more ? o.st.damage : 0.0f, now = st.damage;
    if (more && o.bucket != bucket) {        // one limb of flesh, one of bucket: the share is taken here
        (bucket ? now : had) *= HeadShieldShare();
        bucket = false;
    }
    o = Order{};
    o.on = true;
    o.ai = ai;
    o.id = id;
    o.st = st;
    o.st.damage = now + had;
    o.bucket = bucket;
    for (int k = 0; k < 3; ++k) { o.origin[k] = origin[k]; }
    strncpy_s(o.kind, kind, _TRUNCATE);
    strncpy_s(o.bone, bone, _TRUNCATE);
    o.at = GetTickCount64();
}

void PhysDmgForget(void* ai, int id)
{
    for (Order& o : g_order) { if (o.on && o.ai == ai && o.id == id) { o.on = false; } }
}

void PhysDmgContactTick(uintptr_t player, int hand)
{
    if (hand < 0 || hand > 1 || !g_order[hand].on) { return; }
    Order& o = g_order[hand];
    const ULONGLONG now = GetTickCount64();
    const bool swing = now - g_askedAt[hand] < 40;
    const bool punch = IsPunch(o);           // its swing may be told a moment after the touch
    if (now - o.at < (swing || punch ? kOrderMs : 25)) { return; }
    o.on = false;
    if (!BodyGrabObjectAlive(o.ai, o.id) || BodyGrabAiDead(o.ai) != 0) { return; }
    int n = 0;
    const float level = LevelBase(&n);
    const float d = physdmg::GameDamageOf(o.st.damage, n > 0 ? level : kGuessLevel, Cfg()) * (punch ? 1.0f : g_baseMul[hand]) * (o.bucket ? HeadShieldShare() : 1.0f);
    Snap was;
    const bool known = punch && SnapOf(o.ai, was);
    const char* why = "under 1 point: nothing";
    HeadShieldSwingEnd();                    // this hit has its share already
    const bool ok = d >= 1.0f && PushGrabImpactHit(o.ai, reinterpret_cast<void*>(player), d, o.origin, &why);
    if (ok) { g_contactOut[hand] = now; }
    if (g_hitLines < 400) {
        ++g_hitLines;
        LOG("[PHYSDMG] CONTACT %s hand: %s on %s: %.1f m/s into it, %.2f kg behind it, %.0f J -> %.1f damage by the collision hit (%s): %s%s%s", hand ? "LEFT" : "RIGHT",
            o.kind, o.bone, o.st.speed, o.st.mEff, o.st.energy, d, swing ? "the swing's hit found nobody" : "no swing", ok ? "sent" : why, n > 0 ? "" : " (level guessed)", o.bucket ? " | ON THE BUCKET: a share" : "");
    }
    if (punch) { WeaponBodyPunched(hand, o.ai, ok && known ? TookOf(was) : ok ? -1.0f : 0.0f, "the collision hit"); }
}

void PhysDmgTrack(int hand, const void* model, const bladeline::BladeRow* row, const bladeline::BladeBox* boxes, const float holder[12],
                  const float grip[3])
{
    if (hand < 0 || hand > 1 || !model || !holder || !grip) { return; }
    // W1: a weapon a body holds back stands still where it is drawn; the blow's speed is the hand's
    const float* const drawn = holder;       // a profile is built from the model as it is drawn
    float real[12];
    if (WeaponBodyRealHolder(hand, holder, real)) { holder = real; }
    Ready();
    Track& t = g_tr[hand];
    // HIT4: the wear swap keeps the model and changes its mesh. The name is read when the model or its blade row changed, else 4 times a second.
    const ULONGLONG ms = GetTickCount64();
    const bool drew = model != t.model;
    if (drew || row != t.row || ms - t.lookAt >= kNameMs) {
        if (drew) { t = Track{}; t.model = model; }
        t.row = row;
        t.lookAt = ms;
        char raw[96] = {}, nm[96] = {};
        if (ItemMeshName(reinterpret_cast<uintptr_t>(model), raw, sizeof(raw)) && twohand::NormMesh(raw, nm, sizeof(nm)) && std::strcmp(nm, t.mesh) != 0) {
            if (!drew && std::strcmp(nm, t.next) != 0) {   // the name is there before the new mesh stands: built at the next look. Until then the old profile
                strncpy_s(t.next, nm, _TRUNCATE);
                t.lookAt = ms - kNameMs + 25;
            } else {
                char was[96];
                strncpy_s(was, t.mesh, _TRUNCATE);
                strncpy_s(t.mesh, nm, _TRUNCATE);
                t.next[0] = 0;
                Prof* p = FindProf(nm);
                if (!p) { p = NewProf(nm); }
                if (p && !p->built) {
                    Build(*p, model, row, boxes, drawn);
                    PhysDmgSurfaceProbe(const_cast<void*>(model), nm);
                }
                Prof* const use = p ? ProfOf(p) : ProfOfMesh(nm);
                t.prof = use ? use : p;
                if (!drew && t.prof && g_swapLines < 100) {
                    ++g_swapLines;
                    const physdmg::Calib& c = CalOf(*t.prof);
                    LOG("[PHYSDMG] %s hand: the mesh changed in the hand '%s' -> '%s': profile of '%s', %s, %.2f kg | game damage measured: whole %.0f (%d hits), worn %.0f (%d hits)",
                        hand ? "LEFT" : "RIGHT", was, nm, t.prof->mesh, !Usable(t.prof) ? "NOTHING IN IT" : Sharp(t.prof->p) ? "sharp" : "blunt", t.prof->p.mass, c.base, c.samples, c.worn, c.wornSamples);
                }
            }
        }
    }
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    if (!g_qpf) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_qpf = f.QuadPart; }
    if (t.ok && q.QuadPart != t.qpc) {
        std::memmove(t.hH[1], t.hH[0], sizeof(t.hH[0]) * (kHist - 1));
        std::memmove(&t.hQpc[1], &t.hQpc[0], sizeof(t.hQpc[0]) * (kHist - 1));
        std::memcpy(t.hH[0], t.H, sizeof(t.H));
        t.hQpc[0] = t.qpc;
    }
    std::memcpy(t.H, holder, sizeof(t.H));
    std::memcpy(t.grip, grip, sizeof(t.grip));
    t.qpc = q.QuadPart;
    t.ok = true;
}

float PhysDmgBeginHit(int hand, uintptr_t item, float baseMul)
{
    g_hit = HitCtx{};
    if (!PhysicalDamage || hand < 0 || hand > 1) { return baseMul; }
    Track& t = g_tr[hand];
    g_askedAt[hand] = GetTickCount64();
    g_baseMul[hand] = baseMul;
    g_lineHit[hand] = false;
    // W2: the weapon's contacts decide. No contact waiting = no hit call (the game's line reaches 0.3 m past the blade and 0.2 m beside it)
    Order* order = g_order[hand].on ? &g_order[hand] : nullptr;
    HeadShieldSwing(order ? order->ai : nullptr, order && order->bucket, order && IsPunch(*order) ? "weapon_fists" : t.mesh);
    // L3: the track of a weapon that has left this hand. Test 45: a left fist hit three times as the hammer that hand had let go of.
    if (t.ok) {
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        if (g_qpf && (q.QuadPart - t.qpc) * 10 > g_qpf) { t = Track{}; if (order) { return -1.0f; } }   // its last contact goes out on its own
    }
    float at[3] = {}, gc[9];
    const float o3[3] = {};
    if (t.ok) { XfP(t.H, o3, at); }
    if (!order && (t.ok || RigGripWorldRead(hand, at, gc, nullptr))) {
        void* ais[12];
        const int na = BodyGrabAisNear(at, 2.5f, ais, 12);
        int live = 0;
        for (int i = 0; i < na; ++i) { if (BodyGrabAiDead(ais[i]) == 0) { ais[live++] = ais[i]; } }
        const bool bare = !t.ok || !t.prof || !std::strcmp(t.prof->mesh, "weapon_fists");
        bool never = false;
        const bool decides = live && WeaponBodyDecides(hand, ais, live, bare, &never);
        if (decides && !bare && physdmg::SwingMayHit(MeleeSureHit, never, g_contactOut[hand], g_askedAt[hand])) {
            g_lineHit[hand] = true;
            ++g_lineCalls;
        } else if (decides) {
            if (++g_held % 500 == 1) { LOG("[PHYSDMG] the swing's line touched nobody the weapon touches: no hit call (%u so far)", g_held); }
            return -1.0f;
        }
    }
    if (order && IsPunch(*order)) {          // F1: either hand, with a fist model in it or not
        Prof* p = FindProf("weapon_fists");
        g_hit.prof = p ? p : NewProf("weapon_fists");
        g_hit.active = true;
        g_hit.punch = true;
        g_hit.hand = hand;
        g_hit.st = order->st;
        g_hit.rawSpeed = order->st.speed;
        g_hit.levelBase = LevelBase(&g_hit.levelN);
        g_hit.dGame = physdmg::GameDamageOf(g_hit.st.damage, g_hit.levelBase, Cfg());
        const float base = g_hit.prof ? physdmg::CalibBase(g_hit.prof->cal, false) : 0.0f;
        g_hit.calibrating = !(base > 0.0f);
        g_hit.ns = SnapOf(order->ai, g_hit.snap[0]) ? 1 : 0;
        g_hit.totalMul = g_hit.ns ? physdmg::HitMul(g_hit.dGame, base) : 1.0f;
        if (g_hit.ns) { g_hit.totalMul = DlxHit(hand, "weapon_fists", g_hit.st.type, g_hit.st.speed, g_hit.st.energy, g_hit.st.damage, g_hit.totalMul); }
        return g_hit.totalMul;
    }
    if (!t.ok || !t.hQpc[0] || !t.prof || !t.prof->built || !g_qpf) { return baseMul; }
    // P0: the raw speed over the last frame (logged) and the trusted one over a 35-100 ms window, capped at what an arm can do
    const physdmg::SpeedCfg sc;
    double ages[kHist];
    for (int i = 0; i < kHist; ++i) { ages[i] = t.hQpc[i] ? static_cast<double>(t.qpc - t.hQpc[i]) / static_cast<double>(g_qpf) : 0.0; }
    const double dt = ages[0];
    if (!(dt > 0.002 && dt < 0.1)) { return baseMul; }
    const int wi = physdmg::PickWindow(ages, kHist, sc);
    if (wi < 0) { return baseMul; }
    const double dtw = ages[wi];
    const physdmg::Profile& p = t.prof->p;
    // each feature's world velocity over the last frame, its facing, its distance from the grip
    float vel[physdmg::kMaxFeat][3], raw[physdmg::kMaxFeat][3], nw[physdmg::kMaxFeat][3], dist[physdmg::kMaxFeat];
    bool capped[physdmg::kMaxFeat] = {};
    float gH[3];
    InvP(t.H, t.grip, gH);
    const float* shaft = p.shaft;
    const float gripS = physdmg::Dot(gH, shaft);
    for (int i = 0; i < p.n; ++i) {
        float a[3], b[3], w[3];
        XfP(t.H, p.f[i].p, a);
        XfP(t.hH[0], p.f[i].p, b);
        XfP(t.hH[wi], p.f[i].p, w);
        for (int k = 0; k < 3; ++k) {
            raw[i][k] = static_cast<float>((a[k] - b[k]) / dt);
            vel[i][k] = static_cast<float>((a[k] - w[k]) / dtw);
        }
        XfD(t.H, p.f[i].n, nw[i]);
        const float d[3] = { p.f[i].p[0] - gH[0], p.f[i].p[1] - gH[1], p.f[i].p[2] - gH[2] };
        dist[i] = physdmg::Len(d);
        capped[i] = physdmg::CapVel(vel[i], physdmg::SpeedCap(dist[i], sc));
    }
    g_hit.active = true;
    g_hit.hand = hand;
    g_hit.prof = t.prof;
    g_hit.baseMul = baseMul;
    g_hit.st = order ? order->st : physdmg::StrikeOf(p, vel, nw, dist, gripS, Cfg());
    if (order && g_hit.st.feat >= p.n) { g_hit.st.feat = -1; }
    if (g_hit.st.feat >= 0) {
        g_hit.rawSpeed = physdmg::Len(raw[g_hit.st.feat]);
        g_hit.capped = capped[g_hit.st.feat];
    }
    g_hit.windowMs = static_cast<float>(dtw * 1000.0);
    // P1: the catalogue's part decides cut / pierce / blunt (a dull edge strikes blunt) and the mass behind the contact
    g_hit.boxType = g_hit.st.type;
    NoteHeldItem(hand, item, t.prof->mesh);
    const bool itemBody = g_item[hand].item == item && g_item[hand].useBody;
    if (!order && (t.prof->hasBody || itemBody) && g_hit.st.feat >= 0) {
        const physdmg::Feat& lf = p.f[g_hit.st.feat];
        g_hit.wh = physbody::WeaponContact(itemBody ? g_item[hand].body : t.prof->body, kWt, shaft, lf.p, gripS, lf.type, g_hit.st.align,
                                           Cfg().armKg, 1.0f);
        if (g_hit.wh.part >= 0) { physdmg::Rescore(g_hit.st, g_hit.wh.type, g_hit.wh.mEff, Cfg()); }
    }
    // P0: the curve - the physical number in game health, at the session's level (the median of every weapon's measured game damage)
    g_hit.levelBase = LevelBase(&g_hit.levelN);
    g_hit.dGame = physdmg::GameDamageOf(g_hit.st.damage, g_hit.levelBase, Cfg());
    char whole[96];
    g_hit.worn = physdmg::WornBase(t.mesh, whole, sizeof(whole));
    const float gameBase = physdmg::CalibBase(CalOf(*t.prof), g_hit.worn);
    g_hit.calibrating = !(gameBase > 0.0f);
    g_hit.physMul = physdmg::HitMul(g_hit.dGame, gameBase);
    g_hit.totalMul = baseMul * g_hit.physMul;
    // the enemies within reach of the weapon: their health now
    float c[3];
    const float mid[3] = { shaft[0] * 0.5f * p.tip, shaft[1] * 0.5f * p.tip, shaft[2] * 0.5f * p.tip };
    XfP(t.H, mid, c);
    uintptr_t objs[48];
    const int n = PhysObjectsNear(c, 2.5f, objs, 48);
    for (int i = 0; i < n && g_hit.ns < 8; ++i) {
        void* o = reinterpret_cast<void*>(objs[i]);
        if (!o || !BodyGrabIsAi(o) || BodyGrabAiDead(o) != 0) { continue; }
        const uintptr_t m = HealthModuleOf(o);
        Snap& s = g_hit.snap[g_hit.ns];
        if (!m || !ReadHealth(m, s.h)) { continue; }
        s.ai = o;
        s.mod = m;
        ++g_hit.ns;
    }
    if (!g_hit.ns) { g_hit.totalMul = baseMul; g_hit.physMul = 1.0f; }   // nobody to measure: the game's own hit (likely a wall / nothing)
    if (g_entityOff == -2) { g_hit.totalMul = baseMul; }                  // health unreadable: never scale blind
    // DLX plugins (dlxhost.cpp): every hit modifier sees the strike and may change what the game's hit carries
    if (g_hit.ns) {
        g_hit.totalMul = DlxHit(hand, t.prof->mesh, g_hit.st.type, g_hit.st.speed, g_hit.st.energy, g_hit.st.damage, g_hit.totalMul);
    }
    return g_hit.totalMul;
}

void PhysDmgEndHit(int hand)
{
    HeadShieldSwingEnd();
    if (!g_hit.active || g_hit.hand != hand) { return; }
    g_hit.active = false;
    Prof* pf = g_hit.prof;
    if (g_hit.punch && !g_hit.ns && IsPunch(g_order[hand])) {   // the enemy's health is not readable: the game's hit was made, a second one would be one too many
        g_order[hand].on = false;
        WeaponBodyPunched(hand, g_order[hand].ai, -1.0f, "the game's fist hit");
    }
    for (int i = 0; i < g_hit.ns; ++i) {
        Snap& s = g_hit.snap[i];
        float now[6];
        if (!ReadHealth(s.mod, now)) { continue; }
        float drop = 0.0f;
        int part = -1;
        float partDrop = 0.0f;
        for (int k = 0; k < 6; ++k) {
            const float d = s.h[k] - now[k];
            if (d > 0.0f) { drop += d; if (d > partDrop) { partDrop = d; part = k; } }
        }
        if (!(drop > 0.01f)) { continue; }
        if (g_order[hand].on && g_order[hand].ai == s.ai) { g_order[hand].on = false; }   // W2: delivered, once
        WeaponBodyHit(hand, s.ai, pf && !std::strcmp(pf->mesh, "weapon_fists"));
        if (!g_hit.punch) {
            NoteSwingHurt(hand, s.ai);
            if (g_lineHit[hand] && (++g_lineHits <= 60 || g_lineHits % 20 == 0)) {
                LOG("[PHYSDMG] SURE-HIT %s hand: the swing's own line hit an enemy the weapon had not touched, %.0f health (%u so far, of %u calls)", hand ? "LEFT" : "RIGHT", drop, g_lineHits, g_lineCalls);
            }
        }
        if (g_hit.punch) { WeaponBodyPunched(hand, s.ai, drop, "the game's fist hit"); }
        const bool killed = BodyGrabAiDead(s.ai) == 1;
        const float before = pf ? physdmg::CalibBase(CalOf(*pf), g_hit.worn) : 0.0f;
        if (pf && !HeadShieldSoftened(s.ai)) { physdmg::CalibNote(CalOf(*pf), drop, g_hit.totalMul, killed, g_hit.worn); }
        if (g_hitLines < 400) {
            ++g_hitLines;
            const physdmg::Strike& st = g_hit.st;
            char partSay[160] = "-", wornSay[64] = "";
            if (g_hit.worn && pf) { std::snprintf(wornSay, sizeof(wornSay), " | WORN: whole %.0f, worn %.0f", CalOf(*pf).base, CalOf(*pf).worn); }
            if (g_hit.wh.part >= 0) {
                std::snprintf(partSay, sizeof(partSay), "'%s' (%s, keen %.2f) -> %s, box said %s", g_hit.wh.partName, g_hit.wh.mat, g_hit.wh.keen,
                              physdmg::FeatName(g_hit.wh.type), physdmg::FeatName(g_hit.boxType));
            }
            LOG("[PHYSDMG] HIT '%s' %s hand: %s (%s) | part %s | mass %.2f kg (%s) | speed raw %.1f -> %.1f m/s over %.0f ms%s (%.1f into it, square-on "
                "%.2f), %.2f kg behind it -> %.0f J -> physical %.0f -> game %.0f (level %.0f from %d weapons) | game x%.2f%s -> took %.0f from "
                "the %s%s | this weapon's game damage %.0f -> %.0f per hit (%d samples)%s",
                pf ? pf->mesh : "?", hand ? "LEFT" : "RIGHT", physdmg::FeatName(st.type),
                st.feat >= 0 && pf ? physdmg::FeatName(pf->p.f[st.feat].type) : "-", partSay, pf ? pf->p.mass : 0.0f,
                pf ? physdmg::MassSrcName(pf->p.massSrc) : "?", g_hit.rawSpeed, st.speed, g_hit.windowMs, g_hit.capped ? " CAPPED" : "", st.into,
                st.align, st.mEff, st.energy, st.damage, g_hit.dGame, g_hit.levelBase, g_hit.levelN, g_hit.totalMul,
                g_hit.calibrating ? " (CALIBRATING: the game's own number)" : "", drop, part >= 0 ? kFieldNames[part] : "?",
                killed ? ", KILLED" : "", before, pf ? physdmg::CalibBase(CalOf(*pf), g_hit.worn) : 0.0f, pf ? g_hit.worn ? CalOf(*pf).wornSamples : CalOf(*pf).samples : 0, wornSay);
        }
    }
}

int PhysDmgStrikeSurface(const char* mesh)
{
    char nm[96] = {};
    if (!mesh || !twohand::NormMesh(mesh, nm, sizeof(nm))) { return -1; }
    dlvr::weaponphys::Body b;
    if (!physbody::WeaponBody(kWt, nm, b)) { return -1; }
    int best = -1;
    for (int i = 0; i < b.n; ++i) {
        if (b.p[i].role != dlvr::weaponphys::kGrip && b.p[i].role != dlvr::weaponphys::kPommel && (best < 0 || b.p[i].mass > b.p[best].mass)) { best = i; }
    }
    return best >= 0 && b.p[best].mat >= 0 && b.p[best].mat < static_cast<int>(kWt.nMat) ? kWt.mat[b.p[best].mat].surface : -1;
}

int WeaponBats(int hand)
{
    if (hand < 0 || hand > 1 || !g_tr[hand].prof) { return 0; }
    const int b = dlvr::weaponphys::FindBody(g_tr[hand].prof->mesh, kWt.body, kWt.nBody);
    const bool bats = b >= 0 && batmag::Bats(kWt.body[b].family);
    static int s_said[12];                   // BT2: once for each of the first weapons asked about
    static int s_n = 0;
    bool had = s_n >= 12;
    for (int i = 0; i < s_n && !had; ++i) { had = s_said[i] == b; }
    if (!had) {
        s_said[s_n++] = b;
        LOG("[BAT] '%s', family %s: batting %s", g_tr[hand].prof->mesh, b >= 0 ? kWt.body[b].family : "not known", bats ? "ALLOWED" : "not allowed");
    }
    return bats ? 1 : 0;
}
int PhysDmgHeldSharp(int hand)
{
    if (hand < 0 || hand > 1 || !g_tr[hand].prof || !g_tr[hand].prof->built) { return -1; }
    const physdmg::Profile& p = g_tr[hand].prof->p;
    for (int i = 0; i < p.n; ++i) { if (p.f[i].type == physdmg::kEdge || p.f[i].type == physdmg::kPoint) { return 1; } }
    return 0;
}
int PhysDmgMeshSharp(const char* normMesh)
{
    const Prof* pf = ProfOfMesh(normMesh);
    return !pf ? -1 : Sharp(pf->p) ? 1 : 0;
}
const physdmg::Profile* PhysDmgProfileOfMesh(const char* normMesh)
{
    const Prof* pf = ProfOfMesh(normMesh);
    return pf ? &pf->p : nullptr;
}

float PhysDmgMassOfMesh(const char* normMesh)
{
    const physdmg::Profile* p = PhysDmgProfileOfMesh(normMesh);
    if (p && p->mass > 0.05f) { return p->mass; }
    const int i = normMesh ? dlvr::weaponphys::FindBody(normMesh, kWt.body, kWt.nBody) : -1;
    return i >= 0 && static_cast<unsigned>(i) < kWt.nBody ? kWt.body[i].mass : 0.0f;
}

void PhysDmgNoteMass(const char* rawMesh, float kg)
{
    if (!rawMesh || !(kg > 0.0f)) { return; }
    char nm[96];
    if (!twohand::NormMesh(rawMesh, nm, sizeof(nm)) || std::strncmp(nm, "wn_", 3) != 0) { return; }
    if (!physdmg::EngineMassPlausible(kg)) {   // P0: test 28d's bow "weighed" 17 kg - not the item's body
        static int bad = 0;
        if (bad++ < 20) { LOG("[PHYSDMG] '%s' engine weight %.2f kg REFUSED (outside %.2f-%.0f kg) - kept the next source", nm, kg,
                              physdmg::kEngineMassMin, physdmg::kEngineMassMax); }
        return;
    }
    Prof* pf = FindProf(nm);
    if (pf) {
        if (pf->measuredKg > 0.0f) { return; }
        pf->measuredKg = kg;
        if (pf->built && pf->p.massSrc == physdmg::kMassCatalogue) {   // P1: the catalogue's real mass stays; the engine's is the comparison
            static int cmp = 0;
            if (cmp++ < 60) {
                LOG("[PHYSBODY] '%s' engine weight %.2f kg vs the catalogue's %.2f kg (x%.1f) - the catalogue's kept", nm, kg, pf->p.mass,
                    kg / pf->p.mass);
            }
            return;
        }
        if (pf->built) {   // rescale the estimated mass and inertia to the weighed one
            const float k = kg / pf->p.mass;
            pf->p.mass = kg;
            pf->p.iOrigin *= k;
            pf->p.massMeasured = true;
            pf->p.massSrc = physdmg::kMassEngine;
        }
    } else if (g_nPending < 64) {
        for (int i = 0; i < g_nPending; ++i) { if (std::strcmp(g_pendingMesh[i], nm) == 0) { return; } }
        std::snprintf(g_pendingMesh[g_nPending], sizeof(g_pendingMesh[0]), "%s", nm);
        g_pendingKg[g_nPending++] = kg;
    } else {
        return;
    }
    static int said = 0;
    if (said++ < 60) { LOG("[PHYSDMG] '%s' weighed by the engine: %.2f kg (a dropped copy's physics body)", nm, kg); }
}

int PhysDmgSurfaceProbe(void* model, const char* mesh)
{
    Ready();
    if (!model || !g_surfCount || !g_surfPtr) { return -1; }
    unsigned n = 0;
    const unsigned char* p = nullptr;
    __try {
        n = g_surfCount(model);
        p = g_surfPtr(model);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    static int said = 0;
    if (said < 80) {
        ++said;
        char hex[3 * 48 + 1] = {};
        if (p && n) {
            __try {
                for (int i = 0; i < 48; ++i) { std::snprintf(hex + 3 * i, 4, "%02X ", p[i]); }
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { std::snprintf(hex, sizeof(hex), "(unreadable)"); }
        }
        // [PROBE: SURFACE] - the SSurfParams layout: look for the surface id (0..18: 12 wood, 17 metal, 10 flesh, 18 stone) and flags
        LOG("[SURFACE] '%s': %u surface param(s) at %p: %s", mesh ? mesh : "?", n, p, hex[0] ? hex : "-");
    }
    return static_cast<int>(n);
}

namespace {
struct PropProf { char mesh[64]; physdmg::Profile p; bool ok; };
PropProf g_pp[128];
int g_nPp = 0;
}  // namespace

const physdmg::Profile* PhysDmgPropProfile(void* obj, const char* mesh)
{
    if (!obj || !mesh || !mesh[0]) { return nullptr; }
    Ready();
    for (int i = 0; i < g_nPp; ++i) { if (std::strcmp(g_pp[i].mesh, mesh) == 0) { return g_pp[i].ok ? &g_pp[i].p : nullptr; } }
    if (g_nPp >= 128 || !g_worldX) { return nullptr; }
    PropProf& pp = g_pp[g_nPp++];
    std::snprintf(pp.mesh, sizeof(pp.mesh), "%s", mesh);
    pp.ok = false;
    float O[12];
    __try {
        const float* w = g_worldX(static_cast<char*>(obj) + 24);
        if (!w) { return nullptr; }
        for (int k = 0; k < 12; ++k) { O[k] = w[k]; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
    physdmg::Box bx[16];
    int hints[16] = {};
    int nb = 0;
    char names[240] = {};
    size_t nl = 0;
    const unsigned cnt = ElemCount(obj);
    for (unsigned i = 0; i < cnt && i < 96 && nb < 16; ++i) {
        char nm[48];
        float mn[3], mx[3], W[12];
        if (!ElemName(obj, static_cast<int>(i), nm, sizeof(nm)) || !ElemBox(obj, static_cast<int>(i), mn, mx) || !ElemWorld(obj, static_cast<int>(i), W)) {
            continue;
        }
        const float sz[3] = { mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2] };
        if (sz[0] + sz[1] + sz[2] < 0.02f) { continue; }   // helper points
        if (nl + 48 < sizeof(names)) { nl += std::snprintf(names + nl, sizeof(names) - nl, "%s%s %.0fx%.0fx%.0f", nl ? ", " : "", nm, sz[0] * 100, sz[1] * 100, sz[2] * 100); }
        const float cl[3] = { 0.5f * (mn[0] + mx[0]), 0.5f * (mn[1] + mx[1]), 0.5f * (mn[2] + mx[2]) };
        float cw[3];
        XfP(W, cl, cw);
        physdmg::Box& b = bx[nb];
        InvP(O, cw, b.c);
        int ord[3] = { 0, 1, 2 };
        for (int a = 0; a < 3; ++a) { for (int c = a + 1; c < 3; ++c) { if (sz[ord[c]] > sz[ord[a]]) { const int t = ord[a]; ord[a] = ord[c]; ord[c] = t; } } }
        float axL[3] = {}, axW[3] = {}, wl[3], ww[3];
        axL[ord[0]] = 0.5f * sz[ord[0]];
        axW[ord[1]] = 0.5f * sz[ord[1]];
        XfD(W, axL, wl);
        XfD(W, axW, ww);
        InvD(O, wl, b.l);
        InvD(O, ww, b.w);
        b.t = 0.5f * sz[ord[2]];
        hints[nb] = physdmg::NameHint(nm);
        ++nb;
    }
    physdmg::BuildPropProfile(bx, nb, hints, pp.p);
    pp.ok = pp.p.n > 0;
    static int said = 0;
    int pts = 0, eds = 0;
    for (int i = 0; i < pp.p.n; ++i) { pts += pp.p.f[i].type == physdmg::kPoint; eds += pp.p.f[i].type == physdmg::kEdge; }
    if (said < 120 || pts || eds) {
        ++said;
        // [PROBE: PROP SHAPE] are spikes / nails separate elements of the prop models? (names + sizes in cm)
        LOG("[PROPSHAPE] '%s': %d element box(es) -> %d point(s), %d edge(s) | %s", mesh, nb, pts, eds, nl ? names : "-");
    }
    return pp.ok ? &pp.p : nullptr;
}

bool PhysDmgPropStrike(void* obj, const char* mesh, const float vel[3], float mass, int* kind, float* factor, float* fleshDepth,
                       float tipWorld[3])
{
    const physdmg::Profile* pr = PhysDmgPropProfile(obj, mesh);
    if (!pr || !g_worldX || !vel) { return false; }
    bool sharp = false;
    for (int i = 0; i < pr->n; ++i) { sharp = sharp || pr->f[i].type == physdmg::kPoint || pr->f[i].type == physdmg::kEdge; }
    if (!sharp) { return false; }   // a plain prop: the blunt hit as it was
    float O[12];
    __try {
        const float* w = g_worldX(static_cast<char*>(obj) + 24);
        if (!w) { return false; }
        for (int k = 0; k < 12; ++k) { O[k] = w[k]; }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    physdmg::Profile p = *pr;
    p.mass = mass > 0.1f ? mass : 1.0f;   // a free body: the whole mass is behind its leading part
    p.comS = 0.0f;
    p.iOrigin = 1.0e6f;
    float v[physdmg::kMaxFeat][3], nw[physdmg::kMaxFeat][3], dist[physdmg::kMaxFeat];
    for (int i = 0; i < p.n; ++i) {
        v[i][0] = vel[0]; v[i][1] = vel[1]; v[i][2] = vel[2];
        XfD(O, p.f[i].n, nw[i]);
        dist[i] = 1.0f;
    }
    physdmg::StrikeCfg c = Cfg();
    c.armKg = 0.0f;
    c.minSpeed = 0.0f;
    const physdmg::Strike st = physdmg::StrikeOf(p, v, nw, dist, 0.0f, c);
    if (st.feat < 0) { return false; }
    const float blunt = st.energy * c.perJBlunt * c.scale;
    if (kind) { *kind = st.type; }
    if (factor) { *factor = blunt > 1e-4f ? st.damage / blunt : 1.0f; }
    if (fleshDepth) { *fleshDepth = physdmg::Depth(st, p.f[st.feat].type, physdmg::kSrfFlesh, 0); }
    if (tipWorld) { XfP(O, p.f[st.feat].p, tipWorld); }
    return true;
}

}  // namespace dlvr

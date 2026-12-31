// BF1: see bodyfit.h.
#include "bodyfit.h"

#include <windows.h>

#include <cstdio>
#include <cstring>

#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {
namespace {

SRWLOCK g_lock = SRWLOCK_INIT;
bool g_loaded = false;
bodyfit::Rest g_rest;
bodyfit::Torso g_torso;
float g_pouchY = -0.40f;
volatile LONG g_waiting = -1;   // -1 the file was not read yet
volatile LONG g_save = 0;
const char* const kPose[bodyfit::kPoses] = { "stomach", "chest", "shoulders", "waist", "thighs" };

bool FilePath(char* out, size_t cch)
{
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&FilePath), &self);
    const DWORD n = GetModuleFileNameA(self, out, static_cast<DWORD>(cch));
    if (n == 0 || n >= cch) { return false; }
    char* slash = strrchr(out, '\\');
    if (!slash) { return false; }
    slash[1] = '\0';
    strcat_s(out, cch, "dlvr\\");
    CreateDirectoryA(out, nullptr);
    strcat_s(out, cch, "bodyfit.txt");
    return true;
}

void Load()   // the lock is held
{
    if (g_loaded) { return; }
    g_loaded = true;
    char path[MAX_PATH], line[200];
    FILE* f = nullptr;
    int waiting = 0;
    if (FilePath(path, sizeof(path)) && fopen_s(&f, path, "r") == 0 && f) {
        while (std::fgets(line, sizeof(line), f)) {
            bodyfit::V r, l;
            bodyfit::Torso t;
            float py = 0.0f;
            int i = -1;
            if (sscanf_s(line, "pose %d %f %f %f %f %f %f", &i, &r.x, &r.y, &r.z, &l.x, &l.y, &l.z) == 7 && i >= 0 && i < bodyfit::kPoses) {
                g_rest.ok[i] = bodyfit::InPlace(i, 0, r) && bodyfit::InPlace(i, 1, l);
                g_rest.p[i][0] = r;
                g_rest.p[i][1] = l;
            } else if (sscanf_s(line, "torso %f %f %f %f %f %f %f", &t.chestY, &t.chestAz, &t.bellyY, &t.bellyAz, &t.waistAx, &t.loY, &py) == 7) {
                const bool sane = t.chestAz >= 0.10f && t.chestAz < 0.30f && t.bellyAz >= 0.10f && t.bellyAz < 0.30f && t.waistAx >= 0.16f && t.waistAx < 0.32f &&
                                  t.chestY > -0.3f && t.chestY < 0.3f && t.bellyY > -0.7f && t.bellyY < t.chestY && t.loY > -0.9f && t.loY < -0.4f && py > -0.8f && py < -0.2f;
                if (sane) { t.on = true; g_torso = t; g_pouchY = py; }
            } else { sscanf_s(line, "waiting %d", &waiting); }
        }
        std::fclose(f);
        LOG("[BODYFIT] loaded: %s, the holsters %s", g_torso.on ? "the torso is the player's own" : "no torso yet", waiting ? "wait to be placed" : "were placed by it");
    }
    InterlockedExchange(&g_waiting, waiting ? 1 : 0);
}

void Save(bool waiting)   // the lock is held
{
    char path[MAX_PATH];
    FILE* f = nullptr;
    if (!FilePath(path, sizeof(path)) || fopen_s(&f, path, "w") != 0 || !f) { LOG("[BODYFIT] *** dlvr\\bodyfit.txt could not be written ***"); return; }
    std::fprintf(f, "# Where the player's hands rest on the body, from the head: right hand, left hand (right, up, behind; metres)\n");
    for (int i = 0; i < bodyfit::kPoses; ++i) {
        const bodyfit::V &r = g_rest.p[i][0], &l = g_rest.p[i][1];
        if (g_rest.ok[i]) { std::fprintf(f, "pose %d %.4f %.4f %.4f %.4f %.4f %.4f\n", i, r.x, r.y, r.z, l.x, l.y, l.z); }
    }
    if (g_torso.on) { std::fprintf(f, "torso %.4f %.4f %.4f %.4f %.4f %.4f %.4f\n", g_torso.chestY, g_torso.chestAz, g_torso.bellyY, g_torso.bellyAz, g_torso.waistAx, g_torso.loY, g_pouchY); }
    std::fprintf(f, "waiting %d\n", waiting ? 1 : 0);
    std::fclose(f);
}

}  // namespace

void BodyFitStore(const bodyfit::Rest& r)
{
    AcquireSRWLockExclusive(&g_lock);
    Load();
    g_rest = r;
    Save(true);
    InterlockedExchange(&g_waiting, 1);
    ReleaseSRWLockExclusive(&g_lock);
    for (int i = 0; i < bodyfit::kPoses; ++i) {
        const bodyfit::V &a = r.p[i][0], &b = r.p[i][1];
        // [PROBE: BODYFIT] gate=none (the calibration)  site=HEADSET  log-only=yes
        if (r.ok[i]) { LOG("[BODYFIT] %s: right hand %.3f %.3f %.3f, left %.3f %.3f %.3f from the head (right, up, behind)", kPose[i], a.x, a.y, a.z, b.x, b.y, b.z); }
        else { LOG("[BODYFIT] %s: not measured, its holsters stay", kPose[i]); }
    }
}

bool BodyFitWaiting(bodyfit::Rest* out)
{
    if (InterlockedCompareExchange(&g_waiting, 0, 0) == 0) { return false; }
    AcquireSRWLockExclusive(&g_lock);
    Load();
    const bool w = InterlockedCompareExchange(&g_waiting, 0, 0) == 1;
    if (w && out) { *out = g_rest; }
    ReleaseSRWLockExclusive(&g_lock);
    return w;
}

void BodyFitPlaced(const bodyfit::Torso& t, float pouchY)
{
    AcquireSRWLockExclusive(&g_lock);
    Load();
    g_torso = t;
    g_pouchY = pouchY;
    Save(false);
    InterlockedExchange(&g_waiting, 0);
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedExchange(&g_save, 1);
}

bodyfit::Torso BodyFitTorso(float* pouchY)
{
    AcquireSRWLockExclusive(&g_lock);
    Load();
    const bodyfit::Torso t = g_torso;
    if (pouchY) { *pouchY = g_pouchY; }
    ReleaseSRWLockExclusive(&g_lock);
    return t;
}

bool BodyFitSaveWanted() { return g_save && InterlockedExchange(&g_save, 0) != 0; }

}  // namespace dlvr

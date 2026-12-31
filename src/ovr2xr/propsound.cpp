// propsound.cpp - see propsound.h. Read from OUR engine e9fbfc2c and gamedll 97046bba (2026-12-25); by name, but for the mixer check:
//   IGSObject::PlaySound3D(name, const vec3& at, bool loop, float vol, float min, float pitch, unsigned bus) (+2543A0): [[this+32]+72] = the owner,
//     0 -> it returns 0; the mixer's NewSound, then start. The game's own callers give loop 0, vol 1, min -1 or 50, pitch 1, bus 0.
//   NS1 (2026-12-29): the engine's IControlObject::MakeNoise reaches NOBODY: it calls OnHearNoise, and none of the gamedll's 570 control objects nor its
//     levels has one of its own (the engine's is a bare ret). Used here from round 17 to 24. The game's own way, gamedll:
//     +1B3940(level[+9F0], source, type, at, radius, string, 0x21, -1): asks each AI slot 339 (distance < radius x its HEARING_SENSITIVITY), then tells
//     it by slot 340 (+5E8030) -> its senses' slot 4 (a zombie's +10F3160, then +6BF330 for all): slot 3 takes types 0-3, 5, 7, 9, 11, 12, 16, 17, 26 (32 a
//     human's), NOT 8; then "where I last knew the source to be" becomes THE PLACE OF THE NOISE, not the source's own. So it goes for the noise, taking
//     it for the player. One that has known the player for less than 5 s takes only a noise he could have made: within (his speed + 3 m/s) x that time.
//   PlayerDI: +0x18 IControlObject, +0x28 IGSObject (its RTTI base list). It does NOT carry the wrapper's vtable slot, so the export is called.
// SAFETY (calibsound.cpp's rule): PlaySound3D holds the engine's sound lock inside, so it is NOT in __try; all it depends on is read before.
#include "propsound.h"
#include "propsound_logic.h"

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "bodygrab.h"   // BodyGrabAisNear - NS1
#include "cheats.h"     // CheatsAllowedNow - NS1: is this a game alone?
#include "../common/buildrva.h"
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

bool PropSounds = true;
bool PropNoise = true;

namespace {

constexpr size_t kGsoOff = 0x28;
constexpr uintptr_t kMixerRva = 0xA3EE58, kFmodVtRva = 0x82A6F0;   // as calibsound.cpp / gunsound.cpp

struct TtlString { const char* p; uint32_t size, cap; };
using FnPlay3D = int(__fastcall*)(void* gso, const TtlString* name, const float* at, bool loop, float vol, float minM, float pitch, unsigned bus);

propsound::Gate g_gate;
int g_faults = 0;
unsigned g_played = 0, g_dropped = 0, g_noises = 0, g_failed = 0;

using FnLevel = void*(__fastcall*)(const void* gso);
struct Fns { uintptr_t eng = 0; FnPlay3D play = nullptr; FnLevel level = nullptr; };
const Fns& Get()
{
    static Fns s;
    if (!s.eng) {
        if (HMODULE en = GetModuleHandleA("engine_x64_rwdi.dll")) {
            s.eng = reinterpret_cast<uintptr_t>(en);
            s.play = reinterpret_cast<FnPlay3D>(GetProcAddress(en, "?PlaySound3D@IGSObject@@QEAAHAEBV?$string_base@D@ttl@@AEBVvec3@@_NMMMI@Z"));
            s.level = reinterpret_cast<FnLevel>(GetProcAddress(en, "?GetLevel@IGSObject@@QEBAPEAVILevel@@XZ"));
            LOG("[PROPSOUND] the engine's PlaySound3D %s", s.play ? "found" : "*** NOT found: props are silent ***");
        }
    }
    return s;
}

// everything PlaySound3D reads of ours, before its lock
bool Ready(uintptr_t mixerAt, uintptr_t fmod, uintptr_t player)
{
    __try {
        const uintptr_t a = *reinterpret_cast<const uintptr_t*>(player + kGsoOff + 32);
        const uintptr_t b = a ? *reinterpret_cast<const uintptr_t*>(a + 72) : 0;
        const uintptr_t m = *reinterpret_cast<const uintptr_t*>(mixerAt);
        return b && m && *reinterpret_cast<const uintptr_t*>(m) == fmod;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// NS1: the game's own way of a noise (propsound.cpp's head has what was read). The bytes are compared before the first call.
constexpr uintptr_t kNoiseRva = 0x1B3940, kFilterRva = 0x6C21C0, kHeardRva = 0x5E8030;
constexpr size_t kNoiseMgrOff = 0x9F0, kSenseOff = 0x1038, kHeardAtOff = 0x860;   // level -> the noises' owner; AI -> its senses -> the place of the last noise it took
constexpr unsigned char kNoiseIs[32] = { 0x48,0x85,0xD2,0x0F,0x84,0x38,0x07,0x00,0x00,0x48,0x89,0x54,0x24,0x10,0x55,0x41,0x54,0x41,0x55,0x41,0x57,0x48,0x81,0xEC,0xC8,0x00,0x00,0x00,0x48,0x8B,0xE9,0x4D };
constexpr unsigned char kFilterIs[40] = { 0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x30,0x49,0x8B,0xF9,0x41,0x83,0xF8,0x20,0x77,0x17,0x49,0x63,0xC0,0x48,0xBA,0xAF,0x1A,0x03,0x04,0x01,0x00,0x00,0x00,0x48,0x0F,0xA3,0xC2,0x73,0x04,0xB3,0x01 };
constexpr unsigned char kHeardIs[32] = { 0x48,0x89,0x5C,0x24,0x10,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xEC,0xA0,0x00,0x00,0x00,0x4C,0x8B,0xA1,0x58,0x0D,0x00,0x00,0x45,0x33 };
using FnNoise = void(__fastcall*)(void* mgr, void* source, int type, const float* at, float radius, const TtlString* what, int alsoAs, float mul);
// The string is only read (the game's callers hand over a constant or one of their own stack, and free it themselves): ours is static and empty.
const TtlString kNoWhat{ "", 0, 0 };

bool Same(uintptr_t at, const unsigned char* is, size_t n)
{
    __try { return std::memcmp(reinterpret_cast<const void*>(at), is, n) == 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
FnNoise NoiseFn(uintptr_t* base)
{
    static int s_state = 0;   // 0 not looked, 1 it is there, -1 it is not
    static uintptr_t s_base = 0;
    if (!s_state) {
        s_base = reinterpret_cast<uintptr_t>(GetModuleHandleA("gamedll_x64_rwdi.dll"));
        if (!s_base) { return nullptr; }
        const bool a = Same(s_base + ::dlvr::buildrva::Gd(kNoiseRva), kNoiseIs, sizeof(kNoiseIs)), b = Same(s_base + ::dlvr::buildrva::Gd(kFilterRva), kFilterIs, sizeof(kFilterIs)),
                   c = Same(s_base + ::dlvr::buildrva::Gd(kHeardRva), kHeardIs, sizeof(kHeardIs));
        s_state = a && b && c ? 1 : -1;
        LOG("[PROPSOUND] the game's own noise call (+1B3940) %s", s_state > 0 ? "is the one we know: enemies hear props" : "*** is NOT the one we know in this build: enemies do not hear props ***");
    }
    *base = s_base;
    return s_state > 0 ? reinterpret_cast<FnNoise>(s_base + ::dlvr::buildrva::Gd(kNoiseRva)) : nullptr;
}
// 1 = made, 0 = there is no level or no owner of the noises, -1 = it faulted
int CallNoise(FnNoise fn, FnLevel level, uintptr_t player, float r, int type, const float* at)
{
    __try {
        const auto lv = reinterpret_cast<uintptr_t>(level(reinterpret_cast<const void*>(player + kGsoOff)));
        void* const mgr = lv ? *reinterpret_cast<void* const*>(lv + kNoiseMgrOff) : nullptr;
        if (!mgr) { return 0; }
        fn(mgr, reinterpret_cast<void*>(player), type, at, r, &kNoWhat, 0x21, -1.0f);   // 0x21, -1: as nearly all of the game's own callers
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// Did this enemy take the noise? Its senses then remember exactly this place.
bool Took(const void* ai, const float* at)
{
    __try {
        const auto s = *reinterpret_cast<const uintptr_t*>(reinterpret_cast<uintptr_t>(ai) + kSenseOff);
        return s && std::memcmp(reinterpret_cast<const void*>(s + kHeardAtOff), at, 12) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void Minute(uint64_t now)
{
    static uint64_t s_at = 0;
    if (!s_at) { s_at = now; return; }
    if (now - s_at < 60000) { return; }
    s_at = now;
    LOG("[PROPSOUND] 60 s: %u played, %u left out (too many at once), %u the game did not start, %u noises for the enemies", g_played, g_dropped, g_failed, g_noises);
    g_played = g_dropped = g_failed = g_noises = 0;
}

}  // namespace

bool PropSoundAt(void* player, const char* name, const float at[3], float vol, float pitch, float minM, const char** why)
{
    const char* dummy = nullptr;
    if (!why) { why = &dummy; }
    if (!PropSounds) { *why = "switched off"; return false; }
    if (!player || !name || !name[0] || !propsound::Finite3(at)) { *why = "no player / name / place"; return false; }
    const Fns& f = Get();
    if (!f.play) { *why = "not in this engine"; return false; }
    if (!Ready(f.eng + ::dlvr::buildrva::Eng(kMixerRva), f.eng + ::dlvr::buildrva::Eng(kFmodVtRva), reinterpret_cast<uintptr_t>(player))) {
        *why = "no sound system or no sound owner";
        return false;
    }
    const uint64_t now = GetTickCount64();
    Minute(now);
    if (!g_gate.Sound(now)) { ++g_dropped; *why = "too many at once"; return false; }
    const uint32_t len = static_cast<uint32_t>(std::strlen(name));
    const TtlString nm{ name, len, len };
    vol = propsound::Clamp(vol, 0.0f, 1.0f);
    pitch = propsound::Clamp(pitch, 0.5f, 2.0f);
    const int id = f.play(static_cast<char*>(player) + kGsoOff, &nm, at, false, vol, minM > 0.0f ? minM : -1.0f, pitch, 0u);
    if (id) { ++g_played; } else { ++g_failed; }
    static unsigned s_lines = 0, s_bad = 0;
    if (id ? s_lines++ < 80 : s_bad++ < 40) {
        LOG("[PROPSOUND] \"%s\" vol %.2f pitch %.2f at (%.1f %.1f %.1f) -> id %d%s", name, vol, pitch, at[0], at[1], at[2], id,
            id ? "" : " *** NOT created: the game's own limit for this sound, or not in the loaded banks ***");
    }
    *why = id ? "played" : "the game did not start it (its own limit, or not in the loaded banks)";
    return id != 0;
}

bool PropNoiseAt(void* player, const float at[3], float radiusM, int type, const char** why)
{
    const char* dummy = nullptr;
    if (!why) { why = &dummy; }
    if (!PropNoise) { *why = "switched off"; return false; }
    if (!player || !propsound::Finite3(at) || !(radiusM > 0.5f)) { *why = "no player / place / radius"; return false; }
    if (g_faults >= 3) { *why = "off after 3 faults"; return false; }
    const Fns& f = Get();
    uintptr_t base = 0;
    const FnNoise fn = NoiseFn(&base);
    if (!fn || !f.level) { *why = "the game's noise call is not the one we know"; return false; }
    const uint64_t now = GetTickCount64();
    Minute(now);
    if (!g_gate.Noise(now)) { *why = "too soon after the last"; return false; }
    radiusM = propsound::Clamp(radiusM, 0.5f, propsound::kMaxNoiseM);
    // Co-op: the enemies think on the host. A client that told its own copies would set them against him, and we cannot tell yet which of the two we are.
    if (!CheatsAllowedNow()) { *why = "co-op (or no game yet): not made"; return false; }
    void* ais[24];
    int in = 0;
    for (int i = 0, n = BodyGrabAisNear(at, radiusM, ais, 24); i < n; ++i) { if (BodyGrabAiDead(ais[i]) == 0) { ais[in++] = ais[i]; } }   // it gives the dead too
    const int made = CallNoise(fn, f.level, reinterpret_cast<uintptr_t>(player), radiusM, type, at);
    if (!made) { *why = "no level"; return false; }
    const bool ok = made > 0;
    int took = 0;
    for (int i = 0; ok && i < in; ++i) { took += Took(ais[i], at); }
    if (ok) { ++g_noises; } else { ++g_faults; }
    static unsigned s_lines = 0;
    if (s_lines++ < 60 || !ok) {
        LOG("[PROPSOUND] NOISE type %d, radius %.0f m, at (%.1f %.1f %.1f): %d alive within it, %d took it%s", type, radiusM, at[0], at[1], at[2], in, took,
            ok ? "" : " *** the game's call FAULTED ***");
    }
    static char s_said[96];   // game thread only
    std::snprintf(s_said, sizeof(s_said), "%d alive within it, %d took it", in, took);
    *why = ok ? s_said : "the call faulted";
    return ok;
}

}  // namespace dlvr

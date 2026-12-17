// neareyes.cpp - see neareyes.h.
#include "neareyes.h"

#include <windows.h>
#include <cmath>

#include "camhook.h"       // CamHookGetRenderedViewMatrix
#include "weaponbody.h"    // WeaponShapeGap (the physics plugin's; without it nothing is hidden)
#include "../common/log.h"

#define LOG(...) ::dlvr::LogTo("dlvr_ovr2xr.log", __VA_ARGS__)

namespace dlvr {

bool NearEyesHide = true;

bool NearEyesCut(NearEyes& s, void* copy, const char* mesh, const char* where)
{
    float v[12];
    unsigned age = 0;
    if (!NearEyesHide || !copy || !CamHookGetRenderedViewMatrix(v, &age) || age > 200) { return s.off = false; }
    float a[3], b[3];
    for (int k = 0; k < 3; ++k) { const float x = v[4 * k] * 0.034f; a[k] = v[4 * k + 3] - x; b[k] = v[4 * k + 3] + x; }   // eye to eye
    const float gap = WeaponShapeGap(copy, mesh, a, b);
    const bool off = std::isfinite(gap) && gap < (s.off ? 0.13f : 0.10f);
    if (off != s.off) {
        static long s_lines = 0;
        if (s_lines++ < 80) { LOG("[NEAR EYES] %s (%s): %.0f mm from the eyes - %s", mesh, where, gap * 1000.0f, off ? "the view would cut it open: not drawn" : "drawn again"); }
        s.off = off;
    }
    return off;
}

}  // namespace dlvr

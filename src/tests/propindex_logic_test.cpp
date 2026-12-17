// propindex_logic_test.cpp - the prop index's pure rules (propindex_logic.h).
#include <cstdio>
#include <cmath>
#include "../ovr2xr/propindex_logic.h"

using namespace propidx;

static int g_checks = 0, g_fail = 0;
#define CHECK(x) do { ++g_checks; if (!(x)) { ++g_fail; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
static bool Near(float a, float b, float e = 1e-4f) { return std::fabs(a - b) <= e; }

int main()
{
    // tiles: the player's own, then a ring of eight at kTileRing; together they cover kTileRing + kTileRadius
    float o[3];
    TileOffset(0, o);
    CHECK(o[0] == 0.0f && o[1] == 0.0f && o[2] == 0.0f);
    for (int k = 1; k <= 8; ++k) {
        TileOffset(k, o);
        CHECK(Near(std::sqrt(o[0] * o[0] + o[2] * o[2]), kTileRing, 1e-3f) && o[1] == 0.0f);
    }
    // the ring leaves no gap between neighbouring tiles at the ring (chord < 2 r)
    float a[3], b[3];
    TileOffset(1, a);
    TileOffset(2, b);
    CHECK(std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2])) < 2.0f * kTileRadius);
    // the centre tile reaches the ring tiles (no hole between)
    CHECK(kTileRing < 2.0f * kTileRadius);
    // cells
    CHECK(CellOf(0.0f) == 0 && CellOf(1.99f) == 0 && CellOf(2.0f) == 1 && CellOf(-0.01f) == -1);
    CHECK(CellKey(1, 2, 3) != CellKey(3, 2, 1) && CellKey(-1, 0, 0) != CellKey(1, 0, 0));
    CHECK(CellKey(-1, -1, -1) == CellKey(-1, -1, -1));
    // box distance: inside 0, outside the nearest face, closest point clamped
    const float mn[3] = { 0, 0, 0 }, mx[3] = { 1, 4, 1 };
    float c[3];
    const float pin[3] = { 0.5f, 2.0f, 0.5f };
    CHECK(BoxDist(pin, mn, mx, c) == 0.0f && c[1] == 2.0f);
    const float pside[3] = { 1.3f, 3.0f, 0.5f };   // beside a tall pole, 0.3 m off its side - near anywhere along it
    CHECK(Near(BoxDist(pside, mn, mx, c), 0.3f) && Near(c[0], 1.0f) && Near(c[1], 3.0f));
    const float pcorner[3] = { 2.0f, 5.0f, 1.0f };
    CHECK(Near(BoxDist(pcorner, mn, mx, c), std::sqrt(2.0f)));
    // classification
    CHECK(Classify(1, 4, true) == kRunning && Classify(1, 4, false) == kFrozen);
    CHECK(Classify(0, 4, true) == 0u && Classify(1, 2, true) == 0u && Classify(-1, 4, false) == 0u);
    // the frozen mass guess: a 0.6 x 0.9 x 0.6 drum ~ 97 kg; clamps
    const float dmn[3] = { 0, 0, 0 }, dmx[3] = { 0.6f, 0.9f, 0.6f };
    CHECK(Near(GuessMass(dmn, dmx), 0.324f * kFrozenDensity, 0.01f));
    const float tmx[3] = { 0.01f, 0.01f, 0.01f }, hmx[3] = { 10, 10, 10 };
    CHECK(GuessMass(dmn, tmx) == 1.0f && GuessMass(dmn, hmx) == 2000.0f);
    // prop boxes: a building chunk refused, a pole kept
    const float pole[3] = { 0.3f, 6.0f, 0.3f }, chunk[3] = { 30.0f, 8.0f, 30.0f };
    CHECK(PropBox(dmn, pole) && !PropBox(dmn, chunk));
    const float nan3[3] = { NAN, 0, 0 };
    CHECK(!PropBox(nan3, pole));
    // sorted insertion with a cap
    int idx[3];
    float dist[3];
    int n = 0;
    CHECK(InsertSorted(idx, dist, n, 3, 10, 0.5f));
    CHECK(InsertSorted(idx, dist, n, 3, 11, 0.2f));
    CHECK(InsertSorted(idx, dist, n, 3, 12, 0.9f));
    CHECK(n == 3 && idx[0] == 11 && idx[1] == 10 && idx[2] == 12);
    CHECK(!InsertSorted(idx, dist, n, 3, 13, 1.5f));            // full, farther than all
    CHECK(InsertSorted(idx, dist, n, 3, 14, 0.1f));             // pushes the farthest out
    CHECK(n == 3 && idx[0] == 14 && idx[1] == 11 && idx[2] == 10);
    std::printf("%s %d checks, %d failures\n", g_fail ? "FAILED" : "PASSED", g_checks, g_fail);
    return g_fail ? 1 : 0;
}

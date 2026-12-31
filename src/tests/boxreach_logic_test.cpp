// Standalone unit test for src/ovr2xr/boxreach_logic.h - NOT part of the DLL build. Exit code = failures.
#include "boxreach_logic.h"

#include <cstdio>

using namespace boxreach;

static int g_n = 0, g_fail = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
static Thing Plate(float x, float y, float z, float gap) { return { { x, y, z }, { 0.12f, 0.012f, 0.12f }, gap, true, false }; }

int main()
{
    // the gap to a box: beside it, over it, inside it
    const float id[12] = { 1, 0, 0, 5,  0, 1, 0, 1,  0, 0, 1, -3 }, c[3] = { 0, 0.01f, 0 }, h[3] = { 0.12f, 0.01f, 0.12f };
    const float over[3] = { 5, 1.07f, -3 }, side[3] = { 5.22f, 1.01f, -3 }, in[3] = { 5.05f, 1.01f, -3.05f }, corner[3] = { 5.15f, 1.06f, -3 };
    CHECK(Near(Gap(id, c, h, over), 0.05f) && Near(Gap(id, c, h, side), 0.10f) && Near(Gap(id, c, h, in), 0.0f) && Near(Gap(id, c, h, corner), 0.05f));
    // turned a quarter about y and twice as large: long x becomes world -z
    const float turned[12] = { 0, 0, 2, 0,  0, 2, 0, 0,  -2, 0, 0, 0 }, lh[3] = { 0.2f, 0.05f, 0.05f }, zero[3] = {};
    const float alongZ[3] = { 0, 0, 0.5f }, alongX[3] = { 0.5f, 0, 0 };
    CHECK(Near(Gap(turned, zero, lh, alongZ), 0.1f) && Near(Gap(turned, zero, lh, alongX), 0.4f));
    const float flat[12] = {}, nan[3] = { std::nanf(""), 0, 0 };
    CHECK(Gap(flat, zero, lh, alongZ) > 90.0f && !(Gap(id, c, h, nan) <= kReachM));

    // the self-check of the two engine calls
    const float w[3] = { 5, 1.01f, -3 }, bad[3] = { 5, 1.31f, -3 };
    CHECK(Agrees(id, c, w) && !Agrees(id, c, bad) && !Agrees(id, c, nan));

    // small enough to be taken by a box
    const float plate[3] = { 0.12f, 0.012f, 0.12f }, flag[3] = { 0.02f, 0.4f, 0.6f }, none[3] = {};
    CHECK(Small(plate) && !Small(flag) && !Small(none) && !Small(nan));

    bool buried = true;
    // nothing, something not ours, something out of reach
    CHECK(Pick(nullptr, 0, &buried) == -1 && !buried);
    Thing t[4] = { Plate(0, 1, 0, 0.05f), Plate(0.3f, 1, 0, 0.03f), Plate(1, 1, 0, 0.30f), Plate(0, 5, 0, 0.0f) };
    t[3].takes = false;
    CHECK(Pick(t, 4, &buried) == 1 && !buried);
    CHECK(Pick(t + 2, 2, &buried) == -1 && !buried);
    // a pile, nested plates 15 mm apart, the palm at its foot: the top one is taken
    Thing pile[5];
    for (int i = 0; i < 5; ++i) { pile[i] = Plate(0.004f * i, 1.0f + 0.015f * i, 0, 0.02f + 0.01f * i); }
    CHECK(Pick(pile, 5, &buried) == 4 && !buried);
    // ... too high for the hand: none, never one from the middle
    for (int i = 0; i < 5; ++i) { pile[i].gap = 0.04f + 0.02f * i; }
    CHECK(Pick(pile, 5, &buried) == -1 && buried);
    // what lies beside or a shelf above is no pile; what stands on it and has a shape comes loose another way
    Thing two[2] = { Plate(0, 1, 0, 0.02f), Plate(0.2f, 1.02f, 0, 0.09f) };
    CHECK(Pick(two, 2, &buried) == 0);
    two[1] = Plate(0, 1.3f, 0, 0.09f);
    CHECK(Pick(two, 2, &buried) == 0);
    two[1] = Plate(0, 1.024f, 0, 0.04f);
    CHECK(Pick(two, 2, &buried) == 1);
    two[1].takes = false;
    CHECK(Pick(two, 2, &buried) == 0);
    // two in the very same place: no endless walk
    two[1] = two[0];
    CHECK(Pick(two, 2, &buried) == 0);

    // the plate before the table it lies on; the table's edge before a plate further in
    CHECK(Before(0.05f, 0.06f, false) && Before(0.05f, 0.04f, false) && !Before(0.09f, 0.03f, false) && Before(0.05f, 1e9f, false));
    // leaves: only where the hand has nothing else, however deep it is in them
    CHECK(Before(0.0f, 99.0f, true) && Before(0.09f, 0.12f, true) && !Before(0.0f, 0.09f, true) && !Before(0.0f, 0.0f, true));
    // after a swap the closed hand waits for its prop: not the table 100 ms later. An open hand, or a prop that never came, ends it
    CHECK(Waits(5000, 5000, true) && Waits(5000, 5100, true) && Waits(5000, 5599, true) && !Waits(5000, 5600, true) && !Waits(5000, 5100, false) && !Waits(0, 100, true));
    // a plant is in no pile: another bush over it does not bury it, and it buries no plate
    Thing b[2] = { { { 0, 1, 0 }, { 0.7f, 0.8f, 0.7f }, 0.0f, true, true }, { { 0.2f, 1.6f, 0 }, { 0.7f, 0.8f, 0.7f }, 0.5f, true, true } };
    CHECK(Pick(b, 2, &buried) == 0 && !buried);
    b[0] = Plate(0.2f, 0.8f, 0, 0.03f);
    CHECK(Pick(b, 2, &buried) == 0 && !buried);
    // to the thing's own frame and back
    float own[3], back[3];
    const float at[3] = { 0.4f, 0.3f, -0.2f };
    CHECK(Own(turned, at, own) && Near(own[0], 0.1f) && Near(own[1], 0.15f) && Near(own[2], 0.2f) && !Own(flat, at, own) && !Own(id, nan, own));
    Own(turned, at, own);
    World(turned, own, back);
    CHECK(Near(back[0], at[0]) && Near(back[1], at[1]) && Near(back[2], at[2]));

    std::printf("%s %d checks, %d failures\n", g_fail ? "FAILED" : "PASSED", g_n, g_fail);
    return g_fail;
}

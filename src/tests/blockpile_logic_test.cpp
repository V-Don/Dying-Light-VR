// blockpile_logic_test.cpp - round 22, item 6: one separate block for a squeeze on a loose one, a pallet gives six.
#include "../ovr2xr/blockpile_logic.h"

#include <cstdio>

static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool Near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }

using namespace blockpile;

static void Pallet(float yaw, float x, float y, float z, float scale, float m[12])
{
    const float c = std::cos(yaw) * scale, s = std::sin(yaw) * scale;
    const float r[12] = { c, 0, s, x, 0, scale, 0, y, -s, 0, c, z };
    for (int i = 0; i < 12; ++i) { m[i] = r[i]; }
}

int main()
{
    CHECK(IsPallet("pallet_bricks_a") && !IsPallet("dlc_pallet_brick") && !IsPallet("brick_a") && !IsPallet("") && !IsPallet(nullptr));
    CHECK(kLooseN == 6);
    for (int i = 0; i < kLooseN; ++i) {   // each lies on the stack, as high as a brick_a, and none lies in another: a middle belongs to its own block
        const Loose& b = kLoose[i];
        const float mid[3] = { b.x, 0.5f * (b.y0 + b.y1), b.z };
        CHECK(b.y0 >= kStackTopM - 0.005f && Near(b.y1 - b.y0, 0.20f, 0.01f) && At(mid) == i);
    }
    {   // the one that lies askew: its ends are where it points, not on the axes
        const Loose& b = kLoose[4];
        const float s = std::sin(b.yaw * kDeg), c = std::cos(b.yaw * kDeg);
        const float end[3] = { b.x + 0.20f * s, 1.1f, b.z + 0.20f * c }, corner[3] = { b.x - 0.26f * s, 1.1f, b.z + 0.26f * c };
        float gap = 0.0f;
        CHECK(At(end, &gap) == 4 && gap == 0.0f && At(corner) != 4);
    }
    {   // only the loose ones, never the stack
        for (int i = 0; i < kLooseN; ++i) {
            const Loose& b = kLoose[i];
            const float x = b.x, z = b.z;
            const float on[3] = { x, b.y1 + 0.03f, z }, in[3] = { x, b.y1 - 0.05f, z }, high[3] = { x, b.y1 + 0.12f, z };
            float gap = 0.0f;
            CHECK(At(on, &gap) == i && Near(gap, 0.03f));
            CHECK(At(in, &gap) == i && gap == 0.0f);
            CHECK(At(high, &gap) == -1 && gap > 1.0f);
        }
        const float side[3] = { -0.47f, 0.95f, -0.30f }, edge[3] = { -0.45f, 1.0f, -0.35f }, low[3] = { 0.0f, 0.5f, 0.75f };
        CHECK(At(side) == -1 && At(edge) == -1 && At(low) == -1);                     // the solid stack: climbing has it
        const float outside[3] = { -0.47f, 1.10f, -0.30f }; CHECK(At(outside) == 1);  // the outer face of a loose one
        const float bare[3] = { 0.33f, 1.03f, 0.05f }; CHECK(At(bare) == -1);         // the bare corner between them
        const float bad[3] = { 0.0f, NAN, 0.0f }; CHECK(At(bad) == -1);
    }
    for (int turn = 0; turn < 8; ++turn) {   // the new block: right above the drawn one, clear of the pallet, as long as that one the same way
        float m[12];
        Pallet(0.7853982f * static_cast<float>(turn), 100.0f, 5.0f, -40.0f, turn & 1 ? 1.1f : 1.0f, m);
        CHECK(Sane(m));
        for (int i = 0; i < kLooseN; ++i) {
            float o[12];
            CHECK(Place(m, i, o));
            const Loose& b = kLoose[i];
            const float at[3] = { o[3], o[7], o[11] };
            float p[3];
            ToLocal(m, at, p);
            CHECK(Near(p[0], b.x) && Near(p[2], b.z) && p[1] > b.y1 + 0.005f && p[1] < b.y1 + 0.02f);
            float len[3], det;
            for (int c = 0; c < 3; ++c) { len[c] = std::sqrt(o[c] * o[c] + o[4 + c] * o[4 + c] + o[8 + c] * o[8 + c]); }
            CHECK(Near(len[0], 1.0f) && Near(len[1], 1.0f) && Near(len[2], 1.0f));   // never scaled with the pallet
            det = o[0] * (o[5] * o[10] - o[6] * o[9]) - o[1] * (o[4] * o[10] - o[6] * o[8]) + o[2] * (o[4] * o[9] - o[5] * o[8]);
            CHECK(Near(det, 1.0f));                                                 // a turn, not a mirror
            const float end[3] = { at[0] + 0.2f * o[2], at[1] + 0.2f * o[6], at[2] + 0.2f * o[10] };
            float q[3];
            ToLocal(m, end, q);
            const float s = turn & 1 ? 1.1f : 1.0f;
            CHECK(Near(q[0] - p[0], 0.2f / s * std::sin(b.yaw * kDeg)) && Near(q[2] - p[2], 0.2f / s * std::cos(b.yaw * kDeg)));
        }
    }
    {   // a matrix that is none
        float m[12], o[12];
        Pallet(0.0f, 0, 0, 0, 1.0f, m);
        CHECK(!Place(m, -1, o) && !Place(m, kLooseN, o) && Place(m, 0, o));
        m[3] = INFINITY; CHECK(!Sane(m));
        Pallet(0.0f, 0, 0, 0, 0.0f, m); CHECK(!Sane(m));
        Pallet(0.0f, 0, 0, 0, 3.0f, m); CHECK(!Sane(m));
        Pallet(0.0f, 0, 0, 0, 1.0f, m); m[1] = 0.5f; CHECK(!Sane(m));                          // sheared
        const float tipped[12] = { 1, 0, 0, 0, 0, 0.8f, -0.6f, 0, 0, 0.6f, 0.8f, 0 }; CHECK(!Sane(tipped));   // lying on a slope of 37 degrees
    }
    {   // six from a pallet, then none; each pallet its own six; a new level starts anew
        Book b;
        int l1 = 0, l2 = 0;
        b.Level(&l1);
        for (int i = 0; i < kLooseN; ++i) { CHECK(b.Left(7) == kLooseN - i && b.Take(7)); }
        CHECK(b.Left(7) == 0 && !b.Take(7) && !b.Take(7) && b.made == kLooseN);
        CHECK(b.Left(8) == kLooseN && b.Take(8) && b.Left(8) == kLooseN - 1);
        b.Level(&l1); CHECK(b.Left(7) == 0);
        b.Level(&l2); CHECK(b.Left(7) == kLooseN && b.made == 0);
    }
    {   // a level's pallets together: kMostMade, whoever asks
        Book b;
        int l = 0, got = 0;
        b.Level(&l);
        for (int p = 0; p < 200; ++p) { for (int k = 0; k < 10; ++k) { got += b.Take(p); } }
        CHECK(got == kMostMade && b.made == kMostMade && b.Left(199) == 0 && b.Left(0) == 0);
        Book c;                                                                     // the book full of pallets that gave one each: those go on, a new one gets none
        c.Level(&l);
        for (int p = 0; p < kPallets; ++p) { CHECK(c.Take(p)); }
        CHECK(!c.Take(kPallets) && c.Left(kPallets) == 0 && c.Take(0));
    }
    std::printf("blockpile_logic_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

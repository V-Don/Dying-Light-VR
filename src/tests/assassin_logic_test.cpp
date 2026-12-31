// assassin_logic_test.cpp - assassin_logic.h: which stab and which blow kills, never by accident in a fight, one cue for each approach.
#include "../ovr2xr/assassin_logic.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

using namespace assassin;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    // ---- where ----
    CHECK(PlaceOf("head") == Place::Head && PlaceOf("neck1") == Place::Neck && PlaceOf("spine3") == Place::Upper && PlaceOf("Spine2") == Place::Upper && PlaceOf("l_clavicle") == Place::Upper);
    for (const char* b : { "spine1", "pelvis", "l_upperarm", "r_forearm", "r_hand", "l_thigh", "r_calf", "" }) { CHECK(PlaceOf(b) == Place::Other); }
    CHECK(PlaceOf(nullptr) == Place::Other);
    const float me[3] = { 0, 0, 0 }, mid[3] = { 0, 1.5f, 1.0f }, back[3] = { 0.03f, 1.5f, 0.88f }, front[3] = { 0, 1.5f, 1.12f }, top[3] = { 0, 1.62f, 1.0f };
    CHECK(NearHalf(back, mid, me) && NearHalf(top, mid, me) && !NearHalf(front, mid, me) && !NearHalf(back, me, me));

    // the way a blade came: him 1 m ahead, me behind him
    const float him[3] = { 0, 0, 1 }, toMe[3] = { 0, 0.3f, -0.95f }, side[3] = { 1, 0, 0 }, down[3] = { 0, 1, 0 }, away[3] = { 0, 0, 1 }, round_[3] = { 0.8f, 0, 0.6f };
    CHECK(FromNear(toMe, him, me) && FromNear(side, him, me) && FromNear(down, him, me) && !FromNear(away, him, me) && !FromNear(round_, him, me) && !FromNear(toMe, me, me));

    // ---- the stab ----
    for (const Place p : { Place::Head, Place::Neck, Place::Upper }) {
        CHECK(Stab(May::Assassinate, p, true) == Say::Kill);
        CHECK(Stab(May::Assassinate, p, false) == Say::WrongSide);
        CHECK(Stab(May::Execute, p, false) == Say::Kill);
        CHECK(Stab(May::None, p, true) == Say::CannotBeTaken);
    }
    CHECK(Stab(May::Assassinate, Place::Other, true) == Say::WrongPlace && Stab(May::Execute, Place::Other, true) == Say::WrongPlace);

    // ---- the blunt blow, with what the played logs hold (m/s, J) ----
    const float swing[][2] = { { 7.2f, 36 }, { 7.6f, 42 }, { 6.1f, 139 }, { 8.5f, 65 }, { 7.7f, 71 }, { 7.5f, 212 }, { 15.7f, 205 }, { 18.9f, 398 } };
    const float tap[][2] = { { 1.2f, 2 }, { 2.7f, 4 }, { 3.1f, 36 }, { 3.7f, 17 }, { 4.3f, 23 }, { 4.7f, 26 }, { 5.5f, 18 }, { 5.9f, 21 } };
    for (const auto& s : swing) { CHECK(Blunt(May::Assassinate, Place::Head, true, s[0], s[1]) == Say::Kill); }
    for (const auto& s : tap) { CHECK(Blunt(May::Assassinate, Place::Head, true, s[0], s[1]) == Say::TooSoft); }
    CHECK(Blunt(May::Assassinate, Place::Head, true, NAN, 100) == Say::TooSoft && Blunt(May::Assassinate, Place::Head, true, 9, NAN) == Say::TooSoft);
    CHECK(Blunt(May::Assassinate, Place::Head, false, 9, 100) == Say::WrongSide && Blunt(May::Execute, Place::Head, false, 9, 100) == Say::Kill);
    CHECK(Blunt(May::Assassinate, Place::Neck, true, 9, 100) == Say::WrongPlace && Blunt(May::Assassinate, Place::Upper, true, 9, 100) == Say::WrongPlace);
    CHECK(Blunt(May::None, Place::Head, true, 20, 400) == Say::CannotBeTaken);
    // a bucket on the head: no blow on it kills
    CHECK(Blunt(May::Assassinate, Place::Head, true, 20, 400, true) == Say::Bucket && Blunt(May::Execute, Place::Head, true, 20, 400, true) == Say::Bucket);
    CHECK(Blunt(May::None, Place::Head, true, 20, 400, true) == Say::CannotBeTaken && Blunt(May::Assassinate, Place::Upper, true, 20, 400, true) == Say::WrongPlace);
    // an edge swung through: the head and the neck, as hard as a blunt one
    CHECK(Edge(May::Assassinate, Place::Head, true, 9, 100) == Say::Kill && Edge(May::Assassinate, Place::Neck, true, 9, 100) == Say::Kill);
    CHECK(Edge(May::Assassinate, Place::Upper, true, 9, 100) == Say::WrongPlace && Edge(May::Assassinate, Place::Other, true, 9, 100) == Say::WrongPlace);
    CHECK(Edge(May::Assassinate, Place::Head, true, 3, 100) == Say::TooSoft && Edge(May::Assassinate, Place::Head, true, 9, 10) == Say::TooSoft && Edge(May::Assassinate, Place::Head, true, NAN, NAN) == Say::TooSoft);
    CHECK(Edge(May::Assassinate, Place::Neck, false, 9, 100) == Say::WrongSide && Edge(May::None, Place::Head, true, 20, 400) == Say::CannotBeTaken);
    CHECK(Edge(May::Assassinate, Place::Head, true, 20, 400, true) == Say::Bucket);
    CHECK(Open(May::Execute, false, false) == May::None && Open(May::Execute, true, false) == May::Execute && Open(May::Execute, false, true) == May::Execute);
    CHECK(Open(May::Assassinate, false, false) == May::Assassinate && Open(May::None, true, true) == May::None);
    CHECK(!TwoHanded(12) && !TwoHanded(13) && TwoHanded(15) && TwoHanded(16) && TwoHanded(17) && !TwoHanded(18) && !TwoHanded(-1));
    for (int s = -1; s < 20; ++s) { CHECK(SideCanBeTaken(s) == (((s - 3) & ~5) == 0)); }   // as the game computes it

    // ---- the answer before the blow ----
    int a = 0, b = 0;
    {
        Watch w;
        CHECK(w.Of(&a, 1, 1000) == May::None && w.Of(nullptr, -1, 1000) == May::None);
        w.Note(&a, 1, May::Assassinate, 1000);
        w.Note(&a, 1, May::None, 1050);                       // the blow's own damage has told him: the stab is known now
        CHECK(w.Of(&a, 1, 1080) == May::Assassinate);
        CHECK(w.Of(&a, 1, 1000 + kKeepMs + 1) == May::None);  // he has known for a while: an ordinary enemy
        CHECK(w.Of(&a, 2, 1080) == May::None && w.Of(&b, 1, 1080) == May::None);   // another body at that address, another enemy
    }
    {   // a stab in the arm, then one in the neck 0.2 s later: the first ended it, even if he has not turned yet
        Watch w;
        w.Note(&a, 1, May::Assassinate, 1000);
        w.Spoil(&a, 1, 1010);
        CHECK(w.Of(&a, 1, 1020) == May::None);
        w.Note(&a, 1, May::Assassinate, 1200);
        CHECK(w.Of(&a, 1, 1210) == May::None);
        w.Note(&a, 1, May::Assassinate, 2100);                // he has forgotten it: taken as any other
        CHECK(w.Of(&a, 1, 2110) == May::Assassinate);
        w.Spoil(&b, 7, 2110);                                 // one never asked about
        CHECK(w.Of(&b, 7, 2120) == May::None);
    }
    {   // the blade's own first touch hurts him, 0.1 s later it goes in: that is one stab, and it kills. A second blow after it does not
        Watch w;
        w.Note(&a, 1, May::Assassinate, 1000);
        w.Hurt(&a, 1, 1040);
        w.Note(&a, 1, May::Assassinate, 1060);
        CHECK(w.Of(&a, 1, 1140) == May::Assassinate);
        for (uint64_t t = 1200; t < 2040; t += 60) { w.Note(&a, 1, May::Assassinate, t); }
        CHECK(w.Of(&a, 1, 1351) == May::None && w.Of(&a, 1, 2039) == May::None);
        w.Note(&a, 1, May::Assassinate, 2040);
        CHECK(w.Of(&a, 1, 2041) == May::Assassinate);
        w.Hurt(nullptr, 1, 2050); w.Spoil(nullptr, 1, 2050);
    }
    // one time for both sides: what is kept here is still accepted by the kill
    CHECK(kKeepMs == 350 && takedown::Stands(1000 + kKeepMs, 1000) && !takedown::Stands(1001 + kKeepMs, 1000));
    {   // more enemies than places: the one asked about longest ago goes
        Watch w;
        int many[kWatched + 1];
        for (int i = 0; i <= kWatched; ++i) { w.Note(&many[i], i, May::Assassinate, 1000 + i); }
        CHECK(w.Of(&many[0], 0, 1010) == May::None);
        for (int i = 1; i <= kWatched; ++i) { CHECK(w.Of(&many[i], i, 1010) == May::Assassinate); }
    }

    // ---- a normal fight: 4 enemies that know of the player, 20000 random hits of every kind and place: not one kill ----
    {
        Watch w;
        std::srand(7);
        const char* bones[] = { "head", "neck", "spine3", "spine1", "l_upperarm", "pelvis" };
        int kills = 0, who[4];
        uint64_t now = 1000;
        for (int i = 0; i < 20000; ++i) {
            now += 11 + std::rand() % 200;
            const int e = std::rand() % 4;
            for (int k = 0; k < 4; ++k) { w.Note(&who[k], k, May::None, now); }
            const Place p = PlaceOf(bones[std::rand() % 6]);
            const bool nearHalf = std::rand() % 2 != 0;
            const May m = w.Of(&who[e], e, now);
            const Say s = std::rand() % 2 ? Stab(m, p, nearHalf) : Blunt(m, p, nearHalf, 0.1f * (std::rand() % 200), static_cast<float>(std::rand() % 400));
            kills += s == Say::Kill;
            w.Spoil(&who[e], e, now);
        }
        CHECK(kills == 0);
        // sneaked up on, hit in the arm, then fought: his own first blow is the only one that could have been a kill
        for (int i = 0; i < 2000; ++i) {
            now += 5000;
            w.Note(&who[0], 0, May::Assassinate, now);
            CHECK(Stab(w.Of(&who[0], 0, now + 20), Place::Other, true) == Say::WrongPlace);
            w.Spoil(&who[0], 0, now + 20);
            for (int k = 1; k < 12; ++k) { w.Note(&who[0], 0, May::None, now + 20 + 90 * k); kills += Stab(w.Of(&who[0], 0, now + 20 + 90 * k), Place::Neck, true) == Say::Kill; }
        }
        CHECK(kills == 0);
    }

    // ---- the cue: two pulses for an approach, 90 updates a second ----
    {
        Cue c;
        const auto run = [&](uint64_t from, int ms, int id, May m, float g0, float g1) {
            int n = 0;
            for (int i = 0; i * 11 < ms; ++i) { n += c.Update(id, m, g0 + (g1 - g0) * i * 11.0f / ms, from + 11ull * i); }
            return n;
        };
        CHECK(run(1000, 1000, 5, May::Assassinate, 1.5f, 0.0f) == 2);
        CHECK(run(2000, 10000, 5, May::Assassinate, 0.2f, 0.3f) == 0);     // held there for 10 s: nothing more
        CHECK(run(12000, 1000, 5, May::Assassinate, 0.3f, 0.6f) == 0);     // the hand sways out and in
        CHECK(run(13000, 1000, 5, May::Assassinate, 0.6f, 0.2f) == 0);
        CHECK(run(14000, 3000, 5, May::Assassinate, 2.0f, 2.0f) == 0);     // gone away ...
        CHECK(run(17000, 1000, 5, May::Assassinate, 1.5f, 0.0f) == 2);     // ... and back: a new approach
        CHECK(run(18000, 500, 6, May::Assassinate, 0.2f, 0.2f) == 2);      // another one beside him
        CHECK(run(18500, 500, 5, May::Assassinate, 0.2f, 0.2f) == 0);      // and to and fro between the two: nothing
        CHECK(run(19000, 500, 6, May::Assassinate, 0.2f, 0.2f) == 0);
        CHECK(run(30000, 5000, 5, May::None, 0.1f, 0.1f) == 0);            // he knows of the player
        CHECK(run(40000, 200, -1, May::None, 9.0f, 9.0f) == 0);
        int n = 0;                                                         // the answer flickers while the weapon stays: once
        for (int i = 0; i < 400; ++i) { n += c.Update(9, i % 3 ? May::Assassinate : May::None, 0.2f, 50000 + 11ull * i); }
        CHECK(n == 2);
    }
    std::printf("assassin_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

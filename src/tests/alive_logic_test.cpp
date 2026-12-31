// alive_logic_test.cpp - PF1: a list linked as the engine's; the node's own answer against a walk through all of it, over many births and deaths.
#include "../ovr2xr/alive_logic.h"
#include <cstdio>
#include <memory>
#include <vector>
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
struct Node { uintptr_t owner = 0, level = 7; int id = -1; uint64_t flags = 0; Node *prev = nullptr, *next = nullptr; };
struct List {
    Node* head = nullptr;
    void In(Node* n) { n->next = head; n->prev = nullptr; if (head) { head->prev = n; } head = n; }                      // +238358
    void Out(Node* n) { if (n->next) { n->next->prev = n->prev; } if (n->prev) { n->prev->next = n->next; } else { head = n->next; } }   // +2385AD: its own links stay as they were
    bool Walk(const Node* n, int id) const { for (Node* k = head; k; k = k->next) { if (k->level == 7 && k->id == id) { return k == n; } } return false; }
};
static uintptr_t U(const void* p) { return reinterpret_cast<uintptr_t>(p); }
static alive::Seen See(const Node* n, uintptr_t gso)
{
    alive::Seen s;
    s.gso = gso; s.node = U(n); s.owner = n->owner; s.level = n->level; s.myLevel = 7; s.id = n->id; s.flags = n->flags;
    s.prev = U(n->prev); s.next = U(n->next);
    s.prevNext = n->prev ? U(n->prev->next) : 0;
    s.prevNextNext = n->prev && n->prev->next && n->prev->next != n ? U(n->prev->next->next) : 0;
    s.nextPrev = n->next ? U(n->next->prev) : 0;
    return s;
}
int main()
{
    using alive::Say;
    List l;
    std::vector<std::unique_ptr<Node>> all;
    struct Known { Node* n; uintptr_t gso; int id; };
    std::vector<Known> known;                    // what the mod remembers: live, dead, and dead with the memory used again
    std::vector<Node*> spare;
    unsigned r = 99;
    const auto rnd = [&](unsigned m) { r = r * 1664525u + 1013904223u; return (r >> 8) % m; };
    int id = 1, asks = 0, checks = 0, dead = 0;
    for (int step = 0; step < 20000; ++step) {
        if (rnd(100) < 55 || known.size() < 20) {
            Node* n = nullptr;
            if (!spare.empty() && rnd(2)) { n = spare.back(); spare.pop_back(); }   // the same memory again, as an allocator does
            else { all.push_back(std::make_unique<Node>()); n = all.back().get(); }
            *n = Node{};
            n->id = id++;
            n->owner = 0x1000 + 16 * U(n);
            l.In(n);
            known.push_back({ n, n->owner, n->id });
        } else {
            const Known k = known[rnd(static_cast<unsigned>(known.size()))];
            if (k.n->id == k.id && l.Walk(k.n, k.id)) { l.Out(k.n); spare.push_back(k.n); }
        }
        for (int i = 0; i < 8; ++i) {
            const Known k = known[rnd(static_cast<unsigned>(known.size()))];
            const Say s = alive::Judge(See(k.n, k.gso), k.id);
            const bool real = l.Walk(k.n, k.id);
            ++checks;
            dead += !real;
            if (s == Say::Ask) { ++asks; } else { CHECK((s == Say::Alive) == real); }
        }
    }
    std::printf("%d looks, %d of them at dead ones, the engine had to be asked %d times\n", checks, dead, asks);
    CHECK(dead > 20000 && asks < checks / 1000);

    Node a, b, c;
    List m;
    a.id = 1; b.id = 2; c.id = 3; a.owner = b.owner = c.owner = 5;
    m.In(&a);
    CHECK(alive::Judge(See(&a, 5), 1) == Say::Ask);                       // alone: nobody can say it
    m.In(&b); m.In(&c);
    CHECK(alive::Judge(See(&a, 5), 1) == Say::Alive && alive::Judge(See(&b, 5), 2) == Say::Alive && alive::Judge(See(&c, 5), 3) == Say::Alive);
    CHECK(alive::Judge(See(&b, 6), 2) == Say::Dead && alive::Judge(See(&b, 5), 3) == Say::Dead);
    b.level = 8;
    CHECK(alive::Judge(See(&b, 5), 2) == Say::Dead);                      // another level's
    b.level = 7; b.flags = alive::kGoing;
    CHECK(alive::Judge(See(&b, 5), 2) == Say::Ask);
    b.flags = 0;
    // b is being taken out on another thread: its half-done links make a and c unclear, never dead
    b.next->prev = b.prev;
    CHECK(alive::Judge(See(&a, 5), 1) != Say::Dead && alive::Judge(See(&c, 5), 3) != Say::Dead);
    alive::Seen none;
    CHECK(alive::Judge(none, 1) == Say::Dead);

    alive::Trust t;
    CHECK(t.Prove(Say::Alive) && t.Prove(Say::Dead) && !t.Prove(Say::Ask));
    for (int i = 0; i < alive::kProveAlive; ++i) { CHECK(t.Take(Say::Alive, true)); }
    CHECK(!t.Prove(Say::Alive) && t.Prove(Say::Dead) && !t.off);
    CHECK(!t.Take(Say::Dead, true) && t.off && !t.Prove(Say::Dead));
    std::printf("alive_logic: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}

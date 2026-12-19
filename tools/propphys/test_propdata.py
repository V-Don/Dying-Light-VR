#!/usr/bin/env python3
# test_propdata.py - unit tests on the prop generators' parsers and on the authored data. No game folder needed.
import os, struct, sys, unittest
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import gen_propphys as G, mesh_geom as MG, propphys_data as D  # noqa: E402

def block(V, T, nodes=3):
    """a collision block as the game packs it"""
    v0 = (80 + 8 * nodes + 15) & ~15; t0 = v0 + 12 * len(V)
    lo, hi = [min(v[a] for v in V) for a in range(3)], [max(v[a] for v in V) for a in range(3)]
    q = struct.pack("<4I", 0, 0, 0, 0) + struct.pack("<8f", *lo, 1, *hi, 1) + struct.pack("<6I", 112, t0 + 32, 0, nodes, len(T), len(V))
    q = q.ljust(v0, b"\0") + b"".join(struct.pack("<3f", *v) for v in V) + b"".join(struct.pack("<4H", *t, 0) for t in T)
    return (MG.MARK + struct.pack("<8x8I", 0, 0, 0, 48, 0, 0, 1, 0)).ljust(48, b"\0") + q

CUBE_V = [(x, y, z) for x in (0, 1) for y in (0, 1) for z in (0, 1)]
CUBE_T = [(0, 1, 3), (0, 3, 2), (4, 6, 7), (4, 7, 5), (0, 4, 5), (0, 5, 1), (2, 3, 7), (2, 7, 6), (0, 2, 6), (0, 6, 4), (1, 5, 7), (1, 7, 3)]

class Parsers(unittest.TestCase):
    def test_chunk_roots(self):
        t = 'ChunkRoot("Barrel_C.msh", "", "burning_barrel.chs");\n// ChunkRoot("no", "", "no.chs");\nChunkRoot("a.msh", "no_aggro", "a_no.chs")\nChunkRoot("a.msh", "", "a.chs")'
        s = {"data/scripts/chunk_objects_settings.scr": ("x", t), "data/scripts/other.scr": ("x", 'ChunkRoot("b", "", "b.chs")')}
        self.assertEqual(G.parse_chunk_roots(s), {"barrel_c": "burning_barrel", "a": "a"})

    def test_collision_block(self):
        (V, T), = MG.collision(b"junk" * 3 + block(CUBE_V, CUBE_T))
        self.assertEqual((len(V), len(T)), (8, 12))
        self.assertAlmostEqual(abs(MG.volume(V, T)), 1.0, 5)

    def test_bad_block_is_refused(self):
        b = bytearray(block(CUBE_V, CUBE_T)); struct.pack_into("<I", b, 48 + 48 + 20, 9)     # a wrong vertex count
        with self.assertRaises(ValueError): MG.collision(bytes(b))

    def test_pieces(self):
        V = CUBE_V + [(x + 5, y, z) for x, y, z in CUBE_V]; T = CUBE_T + [tuple(i + 8 for i in t) for t in CUBE_T[:6]]
        self.assertEqual([len(t) for _, t in MG.pieces(V, T)], [12, 6])

class Data(unittest.TestCase):
    def test_every_barrel_is_light_but_the_red_one(self):
        """Jay: every barrel is empty and light, only the red explosive one is heavy"""
        for m in ("barrel_a", "barrel_b", "barrel_c", "barrel_a_medi", "barrel_b_medi", "barrel_c_medi", "barrel_aa", "barrel_bb", "barrel_cc", "barrel_toxic_a",
                  "barrel_plastic_a", "dlc_wl_barrel_a", "dlc_wl_barrel_b", "dlc_wl_barrel_c", "dlc_wl_safety_barrel", "dlc_wl_barrel_toxic_a", "barrel_small_ho"):
            f = D.FAMILIES[G.family_of(m, G.token_order())[0]]
            self.assertLessEqual(f["kg"], 25.0, m); self.assertEqual(f["contents"], None, m); self.assertEqual(f["refVol"], 0.0, m)
        for m, f in (("barrel_bb", "drum_wood_empty"), ("barrel_toxic_a", "drum_hdpe_empty"), ("barrel_small_ho", "keg_wood_empty")):
            self.assertEqual(G.family_of(m, G.token_order())[0], f)
        self.assertEqual(D.CLASS_PINS[("barrel_a", "ExplodingObject")][0], "drum_explosive")
        self.assertGreaterEqual(D.FAMILIES["drum_explosive"]["kg"], 100.0)

    def test_pins(self):
        for m, (f, why) in D.MESH_PINS.items():
            self.assertIn(f, D.FAMILIES, m); self.assertTrue(why, m); self.assertEqual(m, G.norm_mesh(m))

    def test_clutter_file_is_the_approved_list(self):
        import re
        rows = G.approved_clutter()
        t = open(os.path.join(HERE, "clutter", "dlvr_clutter.scr"), encoding="utf-8").read()
        self.assertEqual([(m, s) for m, s, _, _ in rows], re.findall(r'DeclarePhysics\(mesh = "([^"]+)", skin = "([^"]+)"', t))
        self.assertFalse({(G.norm_mesh(m), s.lower()) for m, s, _, _ in rows} & (D.CLUTTER_SKIP_PAIRS | set(D.CLUTTER_RULED_OUT)))
        self.assertTrue(set(D.CLUTTER_KEEP) <= {(G.norm_mesh(m), s.lower()) for m, s, _, _ in rows})

    def test_kg_for(self):
        self.assertEqual(G.kg_for(D.FAMILIES["drum_steel_empty"], (9, 9, 9)), 20.0)
        self.assertEqual(G.kg_for(D.FAMILIES["crate_wood"], (9, 9, 9)), 37.5)

class Spikes(unittest.TestCase):
    """gen_spike_props.py: one made-up bar along +x (root x 0, shoulder 0.4, point 0.41, 25 mm square) and its hole at x 0.05"""
    h = 0.0125
    BAR_V = [(0, -h, -h), (0, h, -h), (0, h, h), (0, -h, h), (.4, -h, -h), (.4, h, -h), (.4, h, h), (.4, -h, h), (.41, 0, 0)]
    BAR_T = [t for k in range(4) for t in ((k, (k + 1) % 4, 4 + (k + 1) % 4), (k, 4 + (k + 1) % 4, 4 + k), (4 + k, 4 + (k + 1) % 4, 8))]
    HOLE_V = [(.05, -.05, -.05), (.05, .05, -.05), (.05, .05, .05), (.05, -.05, .05)]
    HOLE_T = [(9, 10, 11), (9, 11, 12)]

    def test_bar(self):
        import gen_spike_props as S
        b, = S.bars_of(self.BAR_V + self.HOLE_V, self.BAR_T + self.HOLE_T)
        for got, want in zip(b["root"] + b["tip"] + b["axis"], (0, 0, 0, .41, 0, 0, 1, 0, 0)): self.assertAlmostEqual(got, want, 5)
        self.assertAlmostEqual(b["len"], .41, 5); self.assertAlmostEqual(b["free"], .36, 5); self.assertAlmostEqual(b["side"], .025, 5)
        self.assertAlmostEqual(b["kg"], 7850 * .025 ** 2 * (.4 + .01 / 3), 4)

    def test_a_bar_without_a_hole_is_refused(self):
        import gen_spike_props as S
        with self.assertRaises(ValueError): S.bars_of(self.BAR_V, self.BAR_T)

    def test_relative_gives_the_world_point_back(self):
        import gen_spike_props as S, math
        c, s = math.cos(.7), math.sin(.7)
        pp, pc = (10, 2, -3), ((1.25 * c, 0, 1.25 * s), (0, 1.25, 0), (-1.25 * s, 0, 1.25 * c))     # scaled 1.25, turned about y
        sp, sc = (10.2, 2.1, -3.1), ((0, 1.1, 0), (-1.1, 0, 0), (0, 0, 1.1))
        n, rel = S.relative(pp, pc, sp, sc)
        m = (.3, -.2, .5)
        want = [sp[a] + sum(sc[k][a] * m[k] for k in range(3)) for a in range(3)]
        loc = [sum(rel[k][j] * m[j] for j in range(3)) + rel[k][3] for k in range(3)]
        got = [pp[a] + sum(pc[k][a] / n[k] * loc[k] for k in range(3)) for a in range(3)]
        for x, y in zip(got, want): self.assertAlmostEqual(x, y, 6)
        self.assertAlmostEqual(n[0], 1.25, 6)

    def test_inside(self):
        import gen_spike_props as S
        I = ((2, 0, 0), (0, 2, 0), (0, 0, 2))      # a box of half size 0.5 placed at scale 2: 1 m each way, and 3 cm
        self.assertTrue(S.inside((1.02, 0, 0), (0, 0, 0), I, (0, 0, 0), (.5, .5, .5)))
        self.assertFalse(S.inside((1.04, 0, 0), (0, 0, 0), I, (0, 0, 0), (.5, .5, .5)))

class Cart(unittest.TestCase):
    """gen_cart.py"""
    def test_wheel(self):
        import gen_cart as C, math
        R, w, n = .05, .012, 12                    # a disc standing on the ground, its axle along z
        V = [(R * math.sin(2 * math.pi * k / n), .05 + R * math.cos(2 * math.pi * k / n), z) for z in (-w, w) for k in range(n)]
        T = [t for k in range(n) for t in ((k, (k + 1) % n, n + k), ((k + 1) % n, n + (k + 1) % n, n + k))]
        T += [(0, k + 1, k) for k in range(1, n - 1)] + [(n, n + k, n + k + 1) for k in range(1, n - 1)]
        c, ax, r, width = C.wheel_of(V, T)
        for got, want in zip(tuple(c) + (abs(ax[2]), r, width), (0, .05, 0, 1, .05, .024)): self.assertAlmostEqual(got, want, 5)
        self.assertIsNone(C.wheel_of([(x, y + 1, z) for x, y, z in V], T))      # not on the ground

    def test_top_hit(self):
        import gen_cart as C
        self.assertAlmostEqual(C.top_hit(CUBE_V, CUBE_T, .3, .6), 1.0)
        self.assertIsNone(C.top_hit(CUBE_V, CUBE_T, 1.3, .6))

    def test_state(self):
        import gen_cart as C
        for around, want in (([], "Free"), ([("in", "wall", True)], "Stuck"), ([("holds", "can_a", True)], "Loaded"), ([("holds", "can_a", False)], "Free"),
                             ([("in", C.CART, True)], "Nested"), ([("on", "box", True), ("holds", "can_a", True)], "Carries"),
                             ([("in", "wall", True), ("spiked", "s", True)], "Spiked")):
            self.assertEqual(C.state_of(around)[0], "kCart" + want)

    def test_carts_are_not_one_family(self):
        fam = lambda m: G.family_of(m, G.token_order())[0]
        self.assertEqual([fam(m) for m in ("shoping_cart_b", "cart_hotel_a", "cleaning_cart_a", "kid_cart_a", "kid_cart_c", "kid_cart_d", "slums_train_cart_a", "toy_train_cart")],
                         ["shopping_cart", "luggage_cart", "cleaning_cart", "pram", "pram_frame", "pram_cot", "rail_wagon", "toy_wood"])
        self.assertEqual(D.FAMILIES["shopping_cart"]["kg"], 26.6)

def tube(n, r, y0, y1):
    """an open bucket: one wall, no thickness"""
    import math
    V = [(r * math.cos(2 * math.pi * k / n), y, r * math.sin(2 * math.pi * k / n)) for y in (y0, y1) for k in range(n)]
    return V, [t for k in range(n) for t in ((k, (k + 1) % n, n + k), ((k + 1) % n, n + (k + 1) % n, n + k))]

class Grab(unittest.TestCase):
    """gen_grab.py and the drawn-mesh reader"""
    def parts(self, stride, fmt, V, counts, I, half):
        body = b"junk" + struct.pack("<4I", len(V), 0, len(counts), 0) + struct.pack("<%dI" % len(counts), *counts) + b"a.mat\0shadow_caster.mat\0"
        vb = b"".join(struct.pack(fmt, *v).ljust(stride, b"\0") for v in V)
        return {0x10: body, 0xF0: vb, 0xF1: struct.pack("<%dH" % len(I), *I)}, dict(centre=(.5, .5, .5), half=half)

    def test_drawn(self):
        I = [i for t in CUBE_T for i in t] + [0, 1, 3]        # the last triangle is the shadow caster's
        old = MG.meshfile.body
        try:
            for stride, fmt in ((20, "<3e"), (32, "<3f")):
                p, box = self.parts(stride, fmt, CUBE_V, [36, 3], I, (.5, .5, .5))
                MG.meshfile.body = lambda b: box
                V, T, mats = MG.drawn(p)
                self.assertEqual((len(V), T, mats), (8, CUBE_T, ["a", "shadow_caster"]))
            p, box = self.parts(20, "<3e", CUBE_V, [36, 3], I, (.9, .5, .5))          # the vertices do not fill the mesh's box
            with self.assertRaises(ValueError): MG.drawn(p)
        finally: MG.meshfile.body = old

    def test_box(self):
        import gen_grab as A
        Z, none = A.zones_of(CUBE_V, CUBE_T, A.BOX)
        self.assertEqual((len(Z), none), (8, []))
        self.assertEqual(Z[1]["palm"], (-1.0, 0.0, 0.0)); self.assertAlmostEqual(Z[1]["a"][0], 1.0); self.assertAlmostEqual(Z[1]["a"][1], .5)
        self.assertEqual((Z[5]["palm"], Z[5]["fingers"]), ((0.0, 1.0, 0.0), (-1.0, 0.0, 0.0))); self.assertLess(Z[5]["a"][1], .01)

    def test_ring_and_off(self):
        import gen_grab as A
        V, T = tube(48, .2, 0, .4)
        r = A.ring(A.Mesh(V, T), "wall", .5)
        self.assertAlmostEqual(r["radius"], .2, 2); self.assertAlmostEqual(r["a"][1], .2)
        self.assertAlmostEqual(A.off(CUBE_V, CUBE_T, (.5, 1.1, .5)), .1); self.assertAlmostEqual(A.off(CUBE_V, CUBE_T, (2, .5, .5)), 1.0)

    def test_a_square_has_no_ring(self):
        import gen_grab as A
        with self.assertRaises(ValueError): A.ring(A.Mesh(CUBE_V, CUBE_T), "wall", .5)

    def test_through(self):
        import gen_grab as A
        V = [(x, y, z * .02) for x, y, z in CUBE_V]
        self.assertAlmostEqual(A.Mesh(V, CUBE_T).through((.4, .5, .02), (0, 0, -1.0)), .02, 5)
        self.assertEqual(A.Mesh(CUBE_V, CUBE_T).through((.4, .5, 1), (0, 0, -1.0)), 0.0)        # too thick to close on

    def test_the_test_objects_come_first(self):
        import gen_grab as A
        self.assertEqual(tuple(A.ZONES)[:4], A.TEST); self.assertEqual(len(A.ZONES), 37)

class Container(unittest.TestCase):
    """gen_container.py and the collision blocks made of simple solids"""
    def solid(self, kind, half, at):
        head = MG.MARK + struct.pack("<6I", 144, 0, 0, 0, 0, 48) + struct.pack("<4I", 48, 0, 0, 1) + struct.pack("<4I", 144, 144, 0, 0)
        return head + struct.pack("<3f2H12f", *half, kind, 1, 1, 0, 0, at[0], 0, 1, 0, at[1], 0, 0, 1, at[2])

    def test_solids(self):
        b = block(CUBE_V, CUBE_T) + self.solid(1, (.5, 1, 2), (1, 0, 0)) + self.solid(2, (1, 1, 1), (0, 5, 0)) + self.solid(0, (1, 1, 1), (0, 0, 0))
        tri, box, cyl, ball = MG.collision(b)
        self.assertEqual(len(tri[0]), 8)
        self.assertAlmostEqual(abs(MG.volume(*box)), 8.0, 4); self.assertEqual(min(v[0] for v in box[0]), .5)
        self.assertAlmostEqual(abs(MG.volume(*cyl)), 6.123, 2); self.assertEqual(min(v[1] for v in cyl[0]), 4)
        self.assertTrue(3.5 < abs(MG.volume(*ball)) < 4.19)
        with self.assertRaises(ValueError): MG.collision(self.solid(7, (1, 1, 1), (0, 0, 0)))

    def test_pool(self):
        import gen_container as C
        V, T = tube(48, .2, 0, .4)
        self.assertIsNone(C.pool(V, T))                          # no floor: nothing stays in
        V, T = V + [(0, .1, 0)] + [(x, .1, z) for x, _, z in V[:48]], T + [(48 * 2, 97 + k, 97 + (k + 1) % 48) for k in range(48)]
        r = C.measure("made up", V, T)
        self.assertTrue(r["round"]); self.assertAlmostEqual(r["rim"], .4); self.assertAlmostEqual(r["floor"], .1)
        self.assertTrue(abs(r["litres"] - 37.6) < 1.5, r["litres"]); self.assertAlmostEqual(r["rimHalf"][0], .2, 2); self.assertEqual(r["wall"], 0.0)
        self.assertIsNone(C.pool(CUBE_V, CUBE_T))                # a closed box holds nothing

    def test_preset(self):
        import gen_container as C
        t = lambda body: ("x.pak", "sub main()\n{\n" + body + "\n}")
        s = {"a/one.chs": t("Physics() { PhysicsVolumeType(CYLINDER); } Chunk(\"#01\", \"ChunkObject\", \"\") { PhysicsVolumeType(BOX); }"),
             "a/two.chs": t("Chunk(\"#01\", \"ChunkObject\", \"\") { PhysicsVolumeType(BOX); }"), "a/three.chs": t("// PhysicsVolumeType(BOX)")}
        self.assertEqual(C.volume_types(s), {"one": "CYLINDER", "two": None, "three": None})

class Weights(unittest.TestCase):
    """i2-props: the size rule's stops and the limbs"""
    def test_no_clutter_mesh_hits_a_stop(self):
        import gen_propphys as P, propphys_data as D
        size = {}
        with open(os.path.join(HERE, "..", "worldlist", "things.tsv"), encoding="utf-8") as fh:
            rows = [l.rstrip("\n").split("\t") for l in fh if not l.startswith("#")]
        m, z = rows[0].index("mesh"), rows[0].index("size")
        for r in rows[1:]: size.setdefault(r[m], r[z])
        tokens, hit = P.token_order(), []
        for mesh in sorted({P.norm_mesh(x) for x, _, _, _ in P.approved_clutter()}):
            key = P.family_of(mesh, tokens)[0]
            ref = D.FAMILIES[key]["refVol"] if key else 0.0
            if ref <= 0 or size[mesh].count("x") != 2: continue
            a, b, c = (float(x) for x in size[mesh].split("x"))
            if not 0.4 < a * b * c / ref < 2.5: hit.append("%s (%s): x%.2f" % (mesh, key, a * b * c / ref))
        self.assertEqual(hit, [])

    def test_limbs(self):
        import gen_limbs as L
        for w in (0, 1):
            k = {p: L.piece_kg(p, w) for p in L.SHARE}
            self.assertTrue(k["hand"] < k["lowerarm"] < k["upperarm"] < k["lowerleg"] < k["upperleg"])
            self.assertTrue(k["foot"] < k["lowerleg"])
        self.assertAlmostEqual(L.piece_kg("lowerarm", 0), 73 * 0.0252, 4)
        self.assertEqual(L.MESH.match("zombie_woman_b_upperlegl").groups(), ("zombie_woman_b", "upperleg", "l"))
        self.assertIsNone(L.MESH.match("men_bones_upperlegl"))

class Shapes(unittest.TestCase):
    """i3 / i4: boxes that fit what is drawn"""
    def box_mesh(self, c, ax, h):
        import mesh_geom as MG
        V, T = MG.solid_mesh(1, h, [[ax[k][r] for k in range(3)] + [c[r]] for r in range(3)])
        return V, T

    def test_turned_box_is_found(self):
        import gen_shapes as H
        a = H.norm((1.0, 2.0, 0.5)); b = H.norm(H.cross(a, (0.0, 0.0, 1.0))); ax = [a, b, H.cross(a, b)]
        V, T = self.box_mesh((0.1, 0.2, 0.3), ax, (0.4, 0.05, 0.1))
        c, got, h = H.tidy(H.tight(H.sample(V, T)))
        for x, y in zip(c, (0.1, 0.2, 0.3)): self.assertAlmostEqual(x, y, 2)
        for x, y in zip(sorted(h), (0.05, 0.1, 0.4)): self.assertLess(abs(x - y), 0.004)
        (out, _), (off, _, _) = H.measure([(c, got, h)], H.sample(V, T))
        self.assertLess(max(out, off), 0.012)

    def test_quaternion_is_holds(self):
        """quat() turns x, y, z as physhold_logic.h's Rot does"""
        import gen_shapes as H
        for a0, e in (((1.0, 2.0, 0.5), (0.0, 0.0, 1.0)), ((-1.0, 0.1, 0.2), (0.0, 1.0, 0.0)), ((0.1, -0.2, -3.0), (1.0, 0.0, 0.0)), ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0))):
            a = H.norm(a0); b = H.norm(H.cross(a, e)); ax = [a, b, H.cross(a, b)]; q = H.quat(ax)
            for k in range(3):
                v = tuple(float(i == k) for i in range(3)); t = tuple(2 * x for x in H.cross(q[:3], v)); u = H.cross(q[:3], t)
                for i in range(3): self.assertAlmostEqual(v[i] + q[3] * t[i] + u[i], ax[k][i], 6)

    def test_the_check_sees_a_gap(self):
        import gen_shapes as H
        ax = [(1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)]; S = []
        for x in (-0.2, 0.2): S += H.sample(*self.box_mesh((x, 0.0, 0.0), ax, (0.02, 0.3, 0.02)))       # two legs
        self.assertGreater(H.measure([((0.0, 0.0, 0.0), ax, [0.22, 0.3, 0.02])], S)[1][0], 0.04)        # one solid box over both
        good = [((x, 0.0, 0.0), ax, [0.02, 0.3, 0.02]) for x in (-0.2, 0.2)]
        self.assertLess(max(H.measure(good, S)[0][0], H.measure(good, S)[1][0]), 0.01)

    def test_middle_outfit(self):
        import gen_limbs as L
        c, h, out = L.merge([([0, 0, 0], [1, 1, 1]), ([0, 0, 0], [1, 1, 1]), ([0, -0.5, 0], [1, 1, 1.2])])
        self.assertEqual((c, h), ([0.5] * 3, [0.5] * 3)); self.assertAlmostEqual(out, 0.5)

class CartHoldsTank(unittest.TestCase):
    """public test 2: Jay put the propane tank back into the shopping cart and it "would only sit on top of it". The cart's 22 boxes stand
    within 2 mm of its drawn wires and leave room. The tank's own game body is a square box 0.44 x 0.72 x 0.44 m: 0.62 m across its corners,
    and the basket is 0.50 - 0.60 m inside, so it goes in only square to the cart. Our round tank goes in turned any way a real one can."""
    AT = [(x, z) for z in (-0.25, -0.15, -0.05, 0.05) for x in (-0.04, -0.02, 0.0)]
    YS = [0.40 + 0.01 * i for i in range(31)]

    def setUp(self):
        import gen_shapes as H
        F = H.fitted()
        self.cart = [b for _, b in F["shoping_cart_b"]]
        self.tank = [b for _, b in F["gas_cylinder_b_ho"]]
        self.game = [((0.0, 0.36, 0.0), [(1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)], [0.22, 0.36, 0.22])]   # [PROPSHAPE] gas_cylinder_b 44x72x44

    def low(self, prop, yaw, lying=False, roll=0.0):
        import boxcheck as K, math
        r = K.lowest(K.turned(prop, math.radians(yaw), lying, math.radians(roll)), self.cart, self.AT, self.YS)
        return r and r[0]

    def test_the_floor_is_where_a_tank_lands(self):
        for yaw, lying, roll in ((0, False, 0), (30, False, 0), (45, False, 0), (0, True, 0), (0, True, 30), (0, True, 45)):
            y = self.low(self.tank, yaw, lying, roll)
            self.assertIsNotNone(y, (yaw, lying, roll)); self.assertLess(y, 0.50, (yaw, lying, roll))   # the floor, not the wires at 0.75 - 0.90

    def test_the_games_square_tank_catches_the_wires(self):
        self.assertLess(self.low(self.game, 0), 0.50)                    # square to the cart it goes in
        for yaw in (30, 45): self.assertIsNone(self.low(self.game, yaw), yaw)                 # turned, its corners stand on the wires
        y = self.low(self.game, 0, True, 45); self.assertTrue(y is None or y >= 0.60, y)   # rolled: on the wires

    def test_the_boxes_are_exact(self):
        import boxcheck as K
        a = ((0.0, 0.0, 0.0), [(1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)], [0.5, 0.5, 0.5])
        wire = ((0.0, 0.0, 0.0), [(1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)], [0.007, 2.0, 0.007])   # a 14 mm wire through its middle
        self.assertTrue(K.overlap(a, wire))
        self.assertFalse(K.overlap(a, ((0.0, 0.0, 0.52), wire[1], wire[2])))
        s = 0.5 ** 0.5
        self.assertTrue(K.overlap(a, ((0.0, 0.0, 0.69), [(s, 0.0, -s), (0.0, 1.0, 0.0), (s, 0.0, s)], [0.5, 0.5, 0.5])))    # corner to face
        self.assertFalse(K.overlap(a, ((0.0, 0.0, 1.22), [(s, 0.0, -s), (0.0, 1.0, 0.0), (s, 0.0, s)], [0.5, 0.5, 0.5])))


class Fitted(unittest.TestCase):
    def test_written_boxes(self):
        """a box and a round written out in the spec come out where they were written, in as many boxes as asked"""
        import math, gen_shapes as H
        V, T = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0)], [(0, 1, 2)]
        out = H.shapes(V, T, [("a", "at", (), {}, (-1, 3, 0, 1, 2, 3)), ("b", "round", (), {}, (0.5, 0.0, 0.2, 0.0, 1.0, 3))])[0]
        self.assertEqual(out[0][1][0], (1.0, 0.5, 2.5)); self.assertEqual(out[0][1][2], [2.0, 0.5, 0.5]); self.assertEqual(len(out), 4)
        for _, (c, ax, h) in out[1:]:
            self.assertEqual(c, (0.5, 0.5, 0.0))
            self.assertTrue(h[0] < 0.2 < math.hypot(h[0], h[2]) < 0.22)

    """shapefit.tsv, shape_spec.py, shapelist.tsv and what shape_props.inc makes of them"""
    def test_boxes_are_boxes(self):
        import gen_shapes as H
        F = H.fitted(); self.assertTrue(F)
        for m, B in F.items():
            for _, (c, ax, h) in B:
                for i in range(3):
                    self.assertGreaterEqual(h[i], 0.0069, m)                     # thinner, and a falling thing goes through
                    for j in range(3): self.assertAlmostEqual(H.dot(ax[i], ax[j]), float(i == j), 3, m)
                self.assertGreater(H.dot(H.cross(ax[0], ax[1]), ax[2]), 0.99, m)  # right-handed, as a quaternion needs

    def test_every_line_has_boxes_and_a_reason(self):
        import gen_shapes as H, shape_spec as SP
        F = H.fitted()
        self.assertEqual(set(SP.SPEC), set(F)); self.assertFalse(set(SP.SPEC) & set(H.SHAPES)); self.assertFalse(set(SP.SAME) & set(SP.SPEC))
        for m, d in SP.SPEC.items(): self.assertEqual(bool(d.get("skip")), "why" in d, m)

    def test_openings_stand_in_order(self):
        import re
        t = open(os.path.join(HERE, "..", "..", "src", "ovr2xr", "shape_props.inc"), encoding="utf-8").read().split("kShapeOpenings[]")[1]
        w = [float(x) for x in re.findall(r'\{ "[^"]+", ([0-9.]+)f', t)]
        self.assertEqual(w, sorted(w)); self.assertGreater(len(w), 20)

    def test_no_mesh_has_more_boxes_than_the_mod_takes(self):
        import gen_shapes as H
        t = open(os.path.join(HERE, "..", "..", "src", "ovr2xr", "propopen_logic.h"), encoding="utf-8").read()
        self.assertIn("kMaxBoxes = %d;" % H.CODE, t)
        for m, B in H.fitted().items(): self.assertLessEqual(len(B), H.CODE, m)

    def test_rest(self):
        import gen_shapes as H
        up = [(1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)]
        legs = [((x, 0.2, z), up, [0.02, 0.2, 0.02]) for x in (-0.3, 0.3) for z in (-0.3, 0.3)]
        y, lean = H.rest(H.corners(legs), (0.0, 0.0)); self.assertAlmostEqual(y, 0.0, 4); self.assertLess(lean, 0.01)
        legs[0] = ((-0.3, 0.21, -0.3), up, [0.02, 0.19, 0.02])                       # one leg 2 cm short: it leans
        self.assertGreater(H.rest(H.corners(legs), (-0.05, -0.05))[1], 1.0)

    def test_bars_are_closed_at_their_ends(self):
        import gen_shapes as H
        V = [(x, y, z) for x in (0.0, 1.0) for y, z in ((0.0, 0.0), (0.1, 0.0), (0.1, 0.1), (0.0, 0.1))]
        T = [t for k in range(4) for a, b in [(k, (k + 1) % 4)] for t in ((a, b, b + 4), (a, b + 4, a + 4))]
        v, t = H.capped(V, T); self.assertEqual((len(v), len(t)), (10, 16)); self.assertEqual(len(H.capped(v, t)[1]), 16)

    def test_hole_finder(self):
        import gen_shapelist as L
        n = 21; ring = [int(6 <= ((x - 10) ** 2 + (y - 10) ** 2) ** 0.5 <= 9) for y in range(n) for x in range(n)]
        self.assertAlmostEqual(L.disc(ring, n, n), 5.6, delta=0.8)
        self.assertEqual(L.disc([int(x < 10) for y in range(n) for x in range(n)], n, n), 0.0)      # open to one side is no hole

if __name__ == "__main__": unittest.main()

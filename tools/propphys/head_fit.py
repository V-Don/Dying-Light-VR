#!/usr/bin/env python3
# head_fit.py - PROPS BD1 (round 25, 2026-12-29): which open props go over a head, and what stops the others. Writes head_fit.md. Reads our own tables only.
#
#   python tools/propphys/head_fit.py [--check]
#
# The rule is headwear_logic.h's own, read from its constants: Larger (the opening's radius is 1 cm more than the head's), the depth OpeningsOf asks for, and On
# (the head's middle must be kIn past the rim). REST: with its floor on the crown a shallow thing leaves the head's middle too near the rim: On says no.
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.dont_write_bytecode = True
OUT = os.path.join(HERE, "head_fit.md")
MAPS = ("slums", "old_town", "wasteland")
# (who, along the bone, width, depth in cm, where from)
HEADS = [("smallest zombie", 23, 16, 19, "[HEAD] lines, V1.3 and test 20"), ("largest zombie", 26, 18, 20, "[HEAD] lines, V1.3"),
         ("human", 23.1, 15.6, 17.5, "bone box in survivor_a, rais, tahir (mesh files)"), ("Demolisher", 23.1, 18.4, 23.2, "bone box in armored (mesh file)")]
FACE_IN = 0.03                       # On(): w.in > 0.03f
BUCKETS = ("bucket", "pail")
BARRED = {"basket_d": "handle in the way"}     # WayIn() refuses it (headwear_logic_test.cpp says so too)

def read(*p): return open(os.path.join(ROOT, *p), encoding="utf-8").read()

def const(text, pat):
    m = re.search(pat, text)
    if not m: raise SystemExit("head_fit: headwear_logic.h does not read as before: " + pat)
    return float(m.group(1))

def rules():
    t = read("src", "ovr2xr", "headwear_logic.h")
    r = dict(slack=const(t, r"return o\.r > h\.r \+ ([\d.]+)f"), deep=const(t, r"o\.depth > ([\d.]+)f && WayIn"), wide=const(t, r"kMaxOpenM = ([\d.]+)f"), kg=const(t, r"kMaxKg = ([\d.]+)f"),
             crown=const(t, r"fmax\(h\.top \+ ([\d.]+)f - o\.depth"), into=const(t, r"w\.in > ([\d.]+)f && w\.in < o\.depth"))
    if r["into"] != FACE_IN: raise SystemExit("head_fit: On() asks for another depth now: read the rule again")
    return r

def openings():
    """{mesh: (widest round thing that goes in between our boxes, depth, half widths drawn)} metres"""
    t = read("src", "ovr2xr", "shape_props.inc").split("kShapeOpenings[] = {")[1].split("\n};")[0]
    out = {}
    for m in re.finditer(r'\{ "([^"]+)", ([\d.]+)f, ([\d.]+)f, (true|false), (?:true|false), \{[^}]*\}, \{[^}]*\}, \{ ([\d.]+)f, ([\d.]+)f \}', t):
        if m.group(4) == "false": out[m.group(1)] = (float(m.group(2)), float(m.group(3)), (float(m.group(5)), float(m.group(6))))
    return out

# BD2 (round 26): what else goes on an enemy's head besides the buckets, and which bank class rings
SEATS = ("tools_box_b", "tools_box_d", "tin_basin_a", "basket_a", "basket_aa", "basket_bb", "basket_cc", "basket_a_medi", "basket_b_medi", "basket_c_medi")
CROWN = 0.08                         # so far from its middle the crown is looked at against the floor
CLANG_M = 4.0                        # headwear.cpp kClangM: how far a metal bucket that goes on is heard

def boxes():
    """{mesh: [(middle, three unit axes, half sizes)]} of the fitted boxes, metres, the mesh's frame"""
    F = r"(-?[\d.]+)f"
    V3, V4 = r"\{ " + ", ".join([F] * 3) + r" \}", r"\{ " + ", ".join([F] * 4) + r" \}"
    out = {}
    for m in re.finditer(r'\{ "([^"]+)", ' + V3 + ", " + V4 + ", " + V3 + ", " + F + r', "', read("src", "ovr2xr", "shape_props.inc")):
        c = [float(v) for v in m.groups()[1:11]]
        x, y, z, w = c[3:7]
        ax = ((1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)), (2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)), (2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)))
        out.setdefault(m.group(1), []).append((c[:3], ax, c[7:10]))
    return out

def hit(B, p, d, far):
    """how far from p along d the first box is; far = none"""
    best = far
    for c, ax, h in B:
        lo, hi = 0.0, best
        for a, k in zip(ax, h):
            o, v = sum((p[i] - c[i]) * a[i] for i in range(3)), sum(d[i] * a[i] for i in range(3))
            if abs(v) < 1e-9:
                if abs(o) > k: lo = far + 1
                continue
            s, t = sorted(((-k - o) / v, (k - o) / v))
            lo, hi = max(lo, s), min(hi, t)
        if lo < hi: best = min(best, lo)
    return best

def centres():
    """{mesh: (the opening's middle, depth)}: every one of SEATS opens straight up (+y)"""
    out = {}
    for m in re.finditer(r'\{ "([^"]+)", [\d.]+f, ([\d.]+)f, false, (?:true|false), \{ (-?[\d.]+)f, (-?[\d.]+)f, (-?[\d.]+)f \}, \{ 0\.0000f, 1\.0000f, 0\.0000f \}', read("src", "ovr2xr", "shape_props.inc")):
        out[m.group(1)] = (tuple(float(v) for v in m.groups()[2:]), float(m.group(2)))
    return out

def seat(m):
    """(rim height, inside bottom's height under the middle, the highest of it a crown can meet, the inside's middle x and z a head's half height over it, room x, room z)"""
    B, (c, deep) = boxes()[m], centres()[m]
    top = lambda x, z: c[1] - hit(B, (x, c[1], z), (0, -1, 0), 9.0)
    mid = list(c)
    for _ in range(3):
        y = top(mid[0], mid[2]) + 0.12
        for a in (0, 2):
            p, d = (mid[0], y, mid[2]), [0, 0, 0]
            d[a] = 1; more = hit(B, p, d, 9.0)
            d[a] = -1; less = hit(B, p, d, 9.0)
            mid[a] += (more - less) / 2
            if a == 0: wx = more + less
            else: wz = more + less
    ring = [top(mid[0] + CROWN * i / 2, mid[2] + CROWN * j / 2) for i in range(-2, 3) for j in range(-2, 3) if i * i + j * j <= 4]
    return c[1], top(mid[0], mid[2]), max(ring), mid[0], mid[2], wx, wz, deep

def seats(kg):
    noise = {}
    for k, v in re.findall(r'\{ "(\w+)", \{[^}]*\}, [\d.]+f, [\d.]+f, ([\d.]+)f,', read("src", "ovr2xr", "propsound_table.inc")): noise[k] = float(v)
    o = ["", "## On an enemy's head besides the buckets (BD2, round 26)", "",
         "Metres, the mesh's own frame; all of them open towards +y. The crown goes to (middle x, bottom y, middle z), the mouth down. Both are measured between our fitted boxes: the bottom under the middle,",
         "and the highest of it within 8 cm of the middle; the middle halfway between the walls 12 cm over the bottom, where the head's middle is. Room = from wall to wall there. Row = the bottom by the opening's row (its middle less its depth).",
         "Going on = how far enemies hear it going onto a head: the metal bucket's %g m by how well the class carries. Thrown, and let fall 10 m = throw_rules.tsv." % CLANG_M, "",
         "| mesh | bottom y | highest | row | middle x | middle z | room x | room z | rim y | rim under the crown | kg | sounds like | going on | thrown | fall 10 m |", "|" + "---|" * 15]
    for m in SEATS:
        rim, bot, high, x, z, wx, wz, deep = seat(m); r = kg[m]
        o.append("| %s | %.3f | %.3f | %.3f | %.3f | %.3f | %.2f | %.2f | %.3f | %.2f | %s | %s | %.1f | %s | %s |" % (m, bot, high, rim - deep, round(x, 3) + 0.0, round(z, 3) + 0.0, wx, wz, rim, rim - high, r["kg"], r["sound"], CLANG_M * noise[r["sound"]] / noise["metal_bucket"], r["heard_m"], r["heard_drop10_m"]))
    return o + ["", "- The tool boxes stand open: the lid leans back from the edge at z = 0 to z = -0.28 and 0.50 m high. Mouth down it hangs 0.28 m below the rim. The box's middle is NOT the mesh's origin (z = +0.16).",
                "  Put -z behind the head: turned the other way the lid hangs in front of the face.",
                "- The baskets' two grips stand over the rim at +z and -z, up to 0.19 m (basket_a has none); the tub's two grips stand out sideways at +x and -x.",
                "- basket_a, basket_aa and basket_a_medi are so deep that with the bottom on the crown the rim is at the chest: they hide the shoulders, and their walls run through the upper arms."]

def table(*p):
    L = [l.split("\t") for l in read(*p).split("\n") if l and not l.startswith("#")]
    return [dict(zip(L[0], l)) for l in L[1:]]

def head(h):
    """(half width, middle to crown) as HeadOf makes them, metres"""
    return max(0.08, min(0.20, (h[2] + h[3]) / 400)), max(0.09, min(0.20, h[1] / 200))

def judge(o, kg, R):
    """[verdict for each head]"""
    wide, deep, _ = o
    out = []
    for h in HEADS:
        r, top = head(h)
        if wide / 2 > R["wide"]: v = "too wide"
        elif kg > R["kg"]: v = "too heavy"
        elif deep <= R["deep"]: v = "too shallow"
        elif not wide / 2 > r + R["slack"]: v = "too narrow"
        elif deep - top - R["crown"] <= R["into"]: v = "too shallow"
        else: v = "yes"
        out.append(v)
    return out

def text():
    R, ops = rules(), openings()
    kg = {r["mesh"]: r for r in table("tools", "propphys", "throw_rules.tsv")}
    placed, ours = {}, {}
    for r in table("tools", "worldlist", "things.tsv"):
        if r["mesh"] not in ops: continue
        n = {a: int(b) for a, b in (x.rsplit(":", 1) for x in r["maps"].split())}
        for k in MAPS: placed.setdefault(r["mesh"], dict.fromkeys(MAPS, 0))[k] += n.get(k, 0)
        s = ours.setdefault(r["mesh"], {})
        s[r["status"]] = s.get(r["status"], 0) + int(r["placed"])
    # a second opening of the same mesh ("#01") has no row of its own
    rows = [(m, ops[m], [BARRED[m]] * len(HEADS) if m in BARRED else judge(ops[m], float(kg[m]["kg"]), R)) for m in ops if m in kg]
    rows.sort(key=lambda r: (not r[0].replace("dlc_wl_", "").replace("dlc_", "").replace("chiv_", "").startswith(BUCKETS), "yes" not in r[2], -sum(placed[r[0]].values()), r[0]))
    o = ["<!-- GENERATED by tools/propphys/head_fit.py - do not edit -->", "# What a head goes into (BD1 round 25, BD2 round 26)", "",
         "The rule is the mod's own (headwear_logic.h). cm. Round = the widest round thing that goes in between our boxes. Movable = copies on all maps we declare (ours) or the game makes loose (game), of all copies.", "",
         "Heads: " + "; ".join("%s %g x %g x %g (needs an opening of more than %.1f round; %s)" % (h[0], h[1], h[2], h[3], 200 * (head(h)[0] + R["slack"]), h[4]) for h in HEADS) + ".", "",
         "| mesh | round | drawn | deep | kg | sounds like | Slums | Old Town | The Following | movable | " + " | ".join(h[0] for h in HEADS) + " |", "|" + "---|" * (10 + len(HEADS))]
    for m, (w, d, half), v in rows:
        s = ours[m]
        o.append("| %s | %.1f | %.1f x %.1f | %.1f | %s | %s | %s | %s of %d | %s |" % (m, 100 * w, 200 * half[0], 200 * half[1], 100 * d, kg[m]["kg"], kg[m]["sound"], " | ".join(str(placed[m][k]) for k in MAPS),
                 " + ".join("%d %s" % (s[a], b) for a, b in (("OURS", "ours"), ("PROP", "game")) if s.get(a)) or "0", sum(s.values()), " | ".join(v)))
    o += ["", "Not in the table, they have no opening: bucket_zinc_a (9 placed: it has a lid), bucket_rust (worn as a hat already, placed nowhere).",
          "bucket_medi_big_a (71 cm, wooden) is not one of our props. kitchen_pot_b and kitchen_pot_c are 8 and 4 cm high: too shallow."]
    return "\n".join(o + seats(kg) + [""])

def main():
    t = text()
    if "--check" in sys.argv:
        same = os.path.isfile(OUT) and open(OUT, encoding="utf-8", newline="").read() == t
        print("head_fit.md is %s" % ("up to date" if same else "*** OUT OF DATE ***"))
        return 0 if same else 1
    open(OUT, "w", encoding="utf-8", newline="\n").write(t)
    print("wrote " + OUT)
    return 0

if __name__ == "__main__": sys.exit(main())

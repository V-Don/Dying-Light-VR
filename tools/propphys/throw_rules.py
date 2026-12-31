#!/usr/bin/env python3
# throw_rules.py - PROPS AP1 (round 20, 2026-12-29): THE PROP THROW RULES as a check. Every prop a hand can pick up, old or new, must pass it.
#
#   python tools/propphys/throw_rules.py            writes tools/propphys/throw_rules.tsv and says what it found
#   python tools/propphys/throw_rules.py --check    exit 1 if a prop fails or the table is out of date (run_checks.py)
#
# One line a prop: mesh, kind, real weight, how it is held, the fastest throw, the chance of an x-ray (thrown that fast; dropped 2 m and 10 m), its
# sound, how far the enemies hear it, whether it breaks, whether it has a grab zone.
# THE NUMBERS are read out of the game code's own headers at every run, never written here. The formulas are repeated here, and
# src/tests/throw_rules_test.cpp asks the headers' own functions for every line of the table: the two cannot drift apart.
# FAILS: no real weight, no known material, no sound class, a new prop without a grab zone, boxes further off the drawn model than its stated limit.
# LISTS only: what is under the x-ray's weight, and what cannot be thrown fast enough for one.
# IN: every whole mesh the world list calls PROP or OURS (shapelist.tsv). OUT, counted: broken-off pieces (they keep the engine's own mass), kinds that
# are part of a building (class fixed, or class breakable: they stand until they break), and NOT_LIFTED.
# A GRAB ZONE only says how the hand lies on a prop: without one it lies flat where it took hold (palmlay_logic.h). So the old props may lack one and are
# listed; a mesh after the marker line in clutter/approved.tsv must have one.
import math, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.normpath(os.path.join(HERE, "..", "..", "src", "ovr2xr"))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, "..", "worldlist"))
sys.dont_write_bytecode = True
import gen_grab as A                 # noqa: E402
import gen_propphys as P             # noqa: E402
import gen_propsound as S            # noqa: E402
import gen_shapes as H               # noqa: E402
import propphys_data as D            # noqa: E402
import propsound_data as SD          # noqa: E402
import rank_shapes as R              # noqa: E402
import shape_spec as SP              # noqa: E402

OUT = os.path.join(HERE, "throw_rules.tsv")
MARK = "# NEEDS A GRAB ZONE"          # in approved.tsv: every mesh below this line
COLS = ("mesh", "whose", "placed", "kind", "kg", "held", "throw_mps", "xray_thrown", "xray_drop2", "xray_drop10", "sound", "heard_m", "heard_drop10_m", "breaks", "zone")

# the game makes these loose, but they are no prop for a hand
NOT_LIFTED = {
    "museum_catwalk_b": "part of a building", "ot_baldachain_fabric_a": "the cloth of a shop's roof", "wooden_toilet_a": "a hut, 2.5 x 3.9 x 2.4 m",
    "ve_sedan_c": "a car", "narco_boat_a": "a boat", "dlc_wl_base_gate": "a gate, 4.8 m", "dead_hand_a": "a limb: bodygrab's, not a prop",
    "item_acid_a_ho": "Hellraid's exploding acid: the game keeps its own mass",
}

def text(name):
    with open(os.path.join(SRC, name), encoding="utf-8") as f: return f.read()
def number(t, name):
    m = re.search(r"\b%s = (-?[0-9.]+)f?[,;]" % name, t)
    if not m: raise SystemExit("throw_rules: %s is not in its header any more" % name)
    return float(m[1])
def grab(t, what, pat):
    m = re.search(pat, t)
    if not m: raise SystemExit("throw_rules: %s is not written as expected any more" % what)
    return [float(x) for x in m.groups()]

class Rules:
    """the headers' numbers"""
    def __init__(self):
        cat, phys, x, imp, snd, idx = map(text, ("propcatalog_logic.h", "propphys_logic.h", "xray_logic.h", "impact_logic.h", "propsound_pick.h", "propindex_logic.h"))
        self.hand, self.arm = number(cat, "kHandMaxMps"), number(cat, "kArmKg")
        self.one, self.two = grab(cat, "HoldOf", r"kg <= ([0-9.]+)f \? Hold::OneHand : \(kg <= ([0-9.]+)f \? Hold::TwoHands")
        self.handle, = grab(phys, "HoldFor", r"kPF_handle\) && kg <= ([0-9.]+)f")
        four = r"%s = \{ ([0-9.]+)f, ([0-9.]+)f, (\d+), (\d+) \}"
        self.thrown, self.fell = grab(x, "kPropChance", four % "kPropChance"), grab(x, "kDropChance", four % "kDropChance")
        self.heavyKg, self.heavy = number(x, "kHeavyKg"), grab(x, "kHeavyChance", four % "kHeavyChance")   # HX1
        self.minKg, self.fallM = number(imp, "kXrayMinKg"), number(imp, "kXrayFallM")
        self.nFrom, self.nFull, self.nMax, self.nMin, self.nKg = (number(snd, k) for k in ("kNoiseFromMps", "kNoiseFullMps", "kNoiseMaxM", "kNoiseMinM", "kNoiseFullKg"))
        self.potM, self.potMps = number(idx, "kPotNoiseM"), number(idx, "kPotBreakMps")
        names = lambda what: re.findall(r'"([^"]+)"', re.search(what + r"\[\] = \{([^}]*)\};", idx)[1])
        self.clay = re.findall(r'"([^"]+)"', re.search(r"bool ClayPot.*?\{([^}]*)\};", idx, re.S)[1].split("{")[1])
        self.frail = {**dict.fromkeys(names("kGlass"), (number(idx, "kGlassNoiseM"), self.potMps)), **dict.fromkeys(names("kCups"), (number(idx, "kCupNoiseM"), self.potMps)),
                      **dict.fromkeys(names("kScreens"), (number(idx, "kScreenNoiseM"), number(imp, "kScreenMps")))}   # BR1, BR2: mesh -> how far it is heard, from which speed on

    def breaking(self, mesh):
        """(how far its break is heard, from which speed on), as propidx::FrailNoiseM"""
        return (self.potM, self.potMps) if mesh.startswith(tuple(self.clay)) else self.frail.get(mesh, (0.0, self.potMps))

    def held(self, f, kg):
        if f["cls"] in ("fixed", "heavy"): return "push"
        if "handle" in f["flags"] and kg <= self.handle: return "one"
        return "one" if kg <= self.one else "two" if kg <= self.two else "push"
    def cap(self, kg, two): arm = self.arm * (2 if two else 1); return self.hand * arm / (arm + kg)
    def chance(self, c, kg, mps):
        if kg < self.minKg or mps < c[0]: return 0
        k = min(1.0, (mps - c[0]) / (c[1] - c[0]))
        return int(c[2]) + int(k * (c[3] - c[2]) + 0.5)
    def chance_thrown(self, kg, mps):
        """HX1: a heavy prop has the least chance from its own lower speed on, then every prop's curve (xray_logic.h Percent)"""
        if kg >= self.heavyKg and self.heavy[0] <= mps < self.thrown[0]: return int(self.heavy[2])
        return self.chance(self.thrown, kg, mps)
    def heard(self, kg, mps, share):
        if mps <= self.nFrom: return 0.0
        unit = lambda v: min(1.0, max(0.0, v))
        m = self.nMax * share * unit((mps - self.nFrom) / (self.nFull - self.nFrom)) ** 0.8 * unit(kg / self.nKg) ** 0.25
        return m if m >= self.nMin else 0.0

fall = lambda m: math.sqrt(2 * 9.81 * m)

def must_have_zone():
    """the meshes of approved.tsv below its marker line"""
    out, on = set(), False
    for l in open(P.APPROVED, encoding="utf-8").read().splitlines():
        on |= l.startswith(MARK)
        if on and l.strip() and not l.startswith("#"): out.add(P.norm_mesh(l.split("\t")[0]))
    return out

def who_breaks():
    """{mesh: "game" or "ours"}: a breakable by the game's own list, or a clay pot of ours"""
    out = {}
    for r in R.W.read("things"):
        if r["status"] == "PROP" and re.search(r"(for|makes it) an? (ChunkObject|Destroyable\w+)", r["reason"]): out[r["mesh"]] = "game"
    for m, s, fam, n, own in P.approved_clutter():
        if fam in D.CHUNK_FAMILIES: out[P.norm_mesh(m)] = "ours"
    return out

def table(rules=None):
    """([row as a dict], {what fails: [mesh]}, {what is left out: how many})"""
    r, tokens, classes, breaks, fits = rules or Rules(), P.token_order(), S.family_classes(), who_breaks(), R.fits()
    mats, need = {m[0] for m in P.materials()}, must_have_zone()
    zones = set(A.ZONES) | {a for a, b in SP.SAME.items() if b in A.ZONES}
    rows, out = [], {"broken-off pieces": 0, "parts of buildings, doors and vehicles": 0}
    bad = {"no real weight": [], "no known material": [], "no sound class": [], "a new prop without a grab zone": [], "boxes past their limit": []}
    listed = R.listed()
    for m, d in listed.items():
        fam = P.family_of(m, tokens)[0]; f = D.FAMILIES.get(fam)
        if "#" in m: out["broken-off pieces"] += 1; continue
        if m in NOT_LIFTED or (f["cls"] in ("fixed", "breakable") if f else P.never_prop(m)): out["parts of buildings, doors and vehicles"] += 1; continue
        if not f: bad["no real weight"].append(m); continue
        z = [float(x) for x in re.findall(r"[0-9.]+", d["size"])]
        kg = P.kg_for(f, z) if len(z) == 3 else f["kg"]
        if not kg > 0: bad["no real weight"].append(m); continue
        if not f["parts"] or any(p["mat"] not in mats for p in f["parts"]): bad["no known material"].append(m)
        snd = classes.get(fam)
        if snd not in SD.CLASSES or snd == "default": bad["no sound class"].append(m); snd = "default"
        if m in fits and fits[m][1] > round(1000 * SP.SPEC.get(SP.SAME.get(m, m), {}).get("tol", H.FIT)): bad["boxes past their limit"].append("%s %d mm" % (m, fits[m][1]))
        held = r.held(f, kg)
        if m in need and m not in zones: bad["a new prop without a grab zone"].append(m)
        v = r.cap(kg, held == "two") if held != "push" else 0.0
        share, b = SD.CLASSES[snd][5], breaks.get(m, "")
        far, broken = r.breaking(m)
        pot = lambda mps, noise: max(noise, far) if b and mps >= broken else noise
        rows.append(dict(mesh=m, whose=d["whose"], placed=d["placed"], kind=fam, kg="%.4g" % kg, held=held, throw_mps="%.2f" % v,
                         xray_thrown=str(r.chance_thrown(kg, v)), xray_drop2=str(r.chance(r.fell, kg, fall(2))), xray_drop10=str(r.chance(r.fell, kg, fall(10))),
                         sound=snd, heard_m="%.1f" % pot(v, r.heard(kg, v, share)), heard_drop10_m="%.1f" % pot(fall(10), r.heard(kg, fall(10), share)),
                         breaks=b or "no", zone="yes" if m in zones else "-"))
    for m in sorted(set(NOT_LIFTED) - set(listed)): bad.setdefault("in NOT_LIFTED, but nowhere loose", []).append(m)
    return rows, {k: v for k, v in bad.items() if v}, out

def as_text(rows):
    head = "# GENERATED by tools/propphys/throw_rules.py - do not edit. What a hand can do with every prop; xray = percent of the hits, heard = metres; held: one hand, two hands, push only\n"
    return head + "\n".join("\t".join(x) for x in [COLS] + [[r[c] for c in COLS] for r in rows]) + "\n"

def main():
    r = Rules(); rows, bad, out = table(r)
    n = {h: sum(x["held"] == h for x in rows) for h in ("one", "two", "push")}
    print("%d props: %d one hand, %d two hands, %d push only; left out: %s" % (len(rows), n["one"], n["two"], n["push"], ", ".join("%d %s" % (v, k) for k, v in out.items())))
    lifted = [x for x in rows if x["held"] != "push"]
    say = lambda what, L: print("  %-62s %3d: %s%s" % (what, len(L), " ".join(x["mesh"] for x in L if "-v" in sys.argv or x in L[:8]), " ..." if len(L) > 8 and "-v" not in sys.argv else ""))
    light = [x for x in lifted if float(x["kg"]) < r.minKg]
    say("never an x-ray: under %.1f kg" % r.minKg, light)
    say("no x-ray by a throw, only by a drop: too slow", [x for x in lifted if x not in light and not int(x["xray_thrown"])])
    say("an x-ray by a throw", [x for x in lifted if int(x["xray_thrown"])])
    say("no grab zone: the hand lies flat where it took hold", [x for x in lifted if x["zone"] == "-"])
    for k, v in bad.items(): print("*** %s: %s" % (k, " ".join(v)))
    txt, stale = as_text(rows), False
    if "--check" in sys.argv:
        stale = not os.path.isfile(OUT) or open(OUT, encoding="utf-8", newline="").read() != txt
        print("throw_rules.tsv is %s" % ("*** OUT OF DATE ***" if stale else "up to date"))
    else:
        open(OUT, "w", encoding="utf-8", newline="\n").write(txt); print("wrote throw_rules.tsv")
    print("throw_rules: %s" % ("*** %d WRONG ***" % sum(map(len, bad.values())) if bad else "every prop passes"))
    return 1 if bad or stale else 0

if __name__ == "__main__": sys.exit(main())

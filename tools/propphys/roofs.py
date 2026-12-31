#!/usr/bin/env python3
# roofs.py - PROPS (round 20, 2026-12-29): which placed copies stand on a roof or at a ledge, where a prop can be let fall on somebody. Reads the game only.
#
#   python tools/propphys/roofs.py mesh ... [--best 5]      a line a mesh: copies, under the open sky, at an edge; then the best places
#
# Counted over the maps Jay plays (slums, old_town), from the boxes of ALL placed things. open sky = nothing over its middle up to 60 m. drop = how much lower
# the highest thing is EDGE metres away on its lowest side; at an edge = 3 m or more. A box is not a shape, and the terrain is no placed thing: where no
# placed thing lies under a spot, the drop is not known and the copy does not count. So the numbers are a good guess, not a promise.
import collections, math, multiprocessing, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, "..", "worldlist"))
sys.dont_write_bytecode = True
import gen_pilelayers as PL          # noqa: E402

GAME = "D:/Steam/steamapps/common/Dying Light"
MAPS, CELL, EDGE, DROP, SKY = ("slums", "old_town"), 4.0, 1.8, 3.0, 60.0
AIR = ("effect", "editor-only", "foliage", "plant", "character", "gore")

def load(w, mp):
    """[(box, mesh, skin)] of every placed static thing with a size"""
    import risk
    from meshfile import norm_mesh
    d, out, kind = w.g.maps[mp], [], {}
    keys = [(norm_mesh(t.mesh), t.skin.lower()) for t in d["types"]]
    for i in d["inst"]:
        k = keys[i.type]
        if k not in kind:
            size, c, _ = w.size(w.things[k]); g = w.group(k[0])[0]
            kind[k] = (size, c or (0, 0, 0)) if size and g not in AIR and max(size) < 150 else None
        if not kind[k]: continue
        size, c = kind[k]; ax = risk.axes_of(i.quat)
        mid = tuple(i.pos[a] + sum(ax[q][a] * i.scale[q] * c[q] for q in range(3)) for a in range(3))
        out.append((tuple(i.pos), mid, ax, tuple(abs(i.scale[q]) * size[q] / 2 for q in range(3)), k))
    return out

def one(a):
    """{mesh: [(drop or 0, open sky, x, y, z, skin)]}"""
    mp, rows, want = a
    grid, mine = collections.defaultdict(list), []
    for pos, c, ax, h, k in rows:
        b = PL.B(k[0], pos, c, ax, h)
        if k[0] in want: mine.append((b, k))
        for x in range(math.floor(b.lo[0] / CELL), math.floor(b.hi[0] / CELL) + 1):
            for z in range(math.floor(b.lo[2] / CELL), math.floor(b.hi[2] / CELL) + 1): grid[x, z].append(b)
    def column(x, z, skip):
        for b in grid.get((math.floor(x / CELL), math.floor(z / CELL)), ()):
            if b is skip or not (b.lo[0] <= x <= b.hi[0] and b.lo[2] <= z <= b.hi[2]): continue
            r = b.column(x, z)
            if r: yield r
    out = collections.defaultdict(list)
    for b, k in mine:
        x, z, foot = b.c[0], b.c[2], b.lo[1]
        sky = not any(foot + 0.5 < lo < foot + SKY for lo, hi in column(x, z, b))
        drop = 0.0
        if sky:
            for j in range(8):
                r = max(b.hi[0] - x, b.hi[2] - z) + EDGE - 0.3
                p = (x + r * math.cos(j * math.pi / 4), z + r * math.sin(j * math.pi / 4))
                tops = [(lo, hi) for lo, hi in column(p[0], p[1], b)]
                if not tops or any(hi > foot + 0.3 and lo < foot + 2.0 for lo, hi in tops): continue      # not known, or a wall
                under = max((hi for lo, hi in tops if hi <= foot + 0.3), default=None)
                if under is not None: drop = max(drop, foot - under)
        out[k[0]].append((round(drop, 1), sky) + tuple(round(v, 1) for v in b.pos) + (k[1],))
    return mp, dict(out)

def places(want, w=None, game=GAME):
    """{map: {mesh: [(drop, open sky, x, y, z, skin)]}}"""
    if w is None:
        import gen_worldlist as GW
        w = GW.World(game)
    jobs = [(mp, load(w, mp), frozenset(want)) for mp in MAPS]
    with multiprocessing.Pool(2) as p: return dict(p.map(one, jobs, 1))

def main():
    best = int(sys.argv[sys.argv.index("--best") + 1]) if "--best" in sys.argv else 5
    want = [a for i, a in enumerate(sys.argv[1:], 1) if not a.startswith("--") and sys.argv[i - 1] != "--best"]
    got, top = places(want), []
    for m in want:
        for mp in MAPS:
            L = got[mp].get(m, [])
            if L: print("%-28s %-9s %4d copies, %4d under the open sky, %4d of them at an edge" % (m, mp, len(L), sum(x[1] for x in L), sum(x[0] >= DROP for x in L)))
            top += [(x[0], mp, m) + x[2:] for x in L if x[0] >= DROP]
    for d, mp, m, x, y, z, s in sorted(top, key=lambda t: -t[0])[:best]: print("  drop %4.1f m  %-9s %-24s %-16s at %.1f %.1f %.1f" % (d, mp, m, s, x, y, z))

if __name__ == "__main__": main()

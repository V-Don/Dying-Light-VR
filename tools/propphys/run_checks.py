#!/usr/bin/env python3
# run_checks.py - the PROPS department's checks in one go (plan P0 item 5): the generated files are up to date (gen_propphys.py --check),
# then the props unit tests are compiled and run (propphys_logic_test, propcatalog_logic_test) with MSVC from the VS Build Tools.
#
#   python tools/propphys/run_checks.py [--game "<Dying Light folder>"]
#   python tools/propphys/run_checks.py --write      brings every generated file up to date first, in the order they read each other (the world list too)
# Exit 0 = all passed. Builds into a temp folder; never into the repo or the game folder.
import glob, os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
GENERATORS = ["gen_propphys.py", "gen_spike_spots.py", "gen_spike_props.py", "gen_cart.py", "gen_grab.py", "gen_container.py", "gen_limbs.py", "gen_shapes.py", "gen_shapelist.py", "table_health.py", "gen_coverage.py", "gen_cost.py", "gen_propsound.py", "gen_pilelayers.py", "throw_rules.py", "head_fit.py"]     # each only reads; three at a time
TESTS = ["propphys_logic_test.cpp", "propcatalog_logic_test.cpp", "propsound_pick_test.cpp", "pilelayer_logic_test.cpp", "throw_rules_test.cpp"]

def write_all(game):
    """each generator reads what the ones before it wrote. gen_shapes.py takes minutes: only when what it reads is newer than what it wrote"""
    inc = os.path.join(ROOT, "src", "ovr2xr", "shape_props.inc")
    late = any(os.path.getmtime(os.path.join(HERE, n)) > os.path.getmtime(inc) for n in ("shape_spec.py", "shapefit.tsv", "gen_shapes.py"))
    order = [["gen_propphys.py"], ["../worldlist/gen_worldlist.py"], ["gen_shapes.py"] * late, ["gen_shapelist.py"],
             [g for g in GENERATORS if g not in ("gen_propphys.py", "gen_shapes.py", "gen_shapelist.py", "table_health.py", "throw_rules.py", "head_fit.py")], ["throw_rules.py"], ["head_fit.py"]]
    run = lambda g: (g, subprocess.run([sys.executable, "-I", os.path.join(HERE, g)] + game, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True))
    for step in order:
        with ThreadPoolExecutor(3) as ex:
            for g, r in ex.map(run, step):
                print("== %s: %s" % (g, (r.stdout.strip().splitlines() or [""])[-1][:200]), flush=True)
                if r.returncode and g != "throw_rules.py": print(r.stdout); return False
    return True

def vcvars():
    pats = [r"C:\Program Files (x86)\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvars64.bat",
            r"C:\Program Files\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvars64.bat"]
    found = sorted(p for pat in pats for p in glob.glob(pat))
    return found[-1] if found else None

def main():
    ok = True
    game = sys.argv[sys.argv.index("--game"):][:2] if "--game" in sys.argv else []
    if "--write" in sys.argv and not write_all(game): return 1
    check = lambda g: subprocess.run([sys.executable, "-I", os.path.join(HERE, g), "--check"] + game, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    with ThreadPoolExecutor(3) as ex:
        for g, r in zip(GENERATORS, ex.map(check, GENERATORS)):
            print("== %s --check\n%s" % (g, r.stdout.rstrip()), flush=True)
            ok &= r.returncode == 0
    print("== test_propdata.py")
    ok &= subprocess.run([sys.executable, "-I", "-B", os.path.join(HERE, "test_propdata.py")]).returncode == 0
    vc = vcvars()
    if not vc:
        print("== NO MSVC (vcvars64.bat not found): unit tests NOT run")
        return 1
    out = tempfile.mkdtemp(prefix="propchecks_")
    for t in TESTS:
        src = os.path.join(ROOT, "src", "tests", t)
        exe = os.path.join(out, t.replace(".cpp", ".exe"))
        bat = os.path.join(out, "run.bat")
        with open(bat, "w") as f:
            f.write('@call "%s" >nul 2>nul\r\ncl /nologo /std:c++17 /EHsc /W4 /Fe:"%s" /Fo:"%s\\\\" "%s" >"%s.build.txt" || (type "%s.build.txt" & exit /b 1)\r\n"%s"\r\n'
                    % (vc, exe, out, src, exe, exe, exe))
        print("== %s" % t)
        r = subprocess.run(["cmd", "/c", bat])
        ok &= r.returncode == 0
    print("== ALL PASSED" if ok else "== FAILED")
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())

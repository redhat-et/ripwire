#!/usr/bin/env bash
# exploratorystopcheck.sh — EXPLORATORY-STOP (src/lookupstop.h impactClause, exploratorystopswitch.h, graph.h impactCoveredDepth): an
# --impact answer says what it provably COVERS — every reaching function (an uncut answer), every reaching file (an uncut rollup), or
# every file within d=K of SYM (the rollup's covered_d=K, rows d= ascending) — and never when a caller may be missing from the reach. COMMON_RULES GATE-CONTRACT items
# 1, 2, 7, 10. Every arm is NEW: red on a binary without the coverage page (it refuses --exploratory-stop= as unknown).
# ARMS
#   (E0)  OFF arm: RIPWIRE_EXPLORATORY_STOP=0 and --exploratory-stop=off are byte-identical; ON minus stop=, covered_d= and their
#         legend readings is OFF byte for byte (rows untouched: 0 items lost); ON != OFF on the positive set (FAIL when the switch
#         changes nothing). FLAG OVER ENV both ways. Refused (rc 1, empty stdout) on a bad value and beside --callers alone.
#   (E1)  whole reach, one fixture per language (C, C++, Go, Python, TS, Rust): a chain caller2 -> caller1 -> SYM, uncut ->
#         stop="covered: every function that reaches SYM …". Premise: stop pages counted, FAIL on zero.
#   (E2)  band: 3 direct-caller files + 30 second-hop files (66 reached symbols): the symbol window and the rollup are cut, the first
#         unlisted file is at d=2 -> covered_d="1" and stop="covered to d=1: … (3 of 33 files) …"; the listed d<=1 rf rows are exactly
#         the 3 caller files.
#   (E2b) every file: the same fixture at --limit=40 cuts the symbol window but not the rollup (files_capped="0") -> no covered_d,
#         stop="covered: every file with a function that reaches SYM … (33 files) …".
#   (E3)  PREMISE ARM — where the clause must NOT print: a function used as a value (value_refs=), an interface method (impls=), a
#         file selector (--impact=FILE), a cut inside the first hop (60 direct-caller files: covered_d absent), nothing reaches SYM.
#         FAIL on any stop=, and FAIL when the arm saw no vetoed answer (vacuous). The value use is the one exception (VALUE-REF-STOP,
#         #1027; test/valuerefstopcheck.sh): its stop= names the cut ("cut at a value use: …"), never a coverage claim.
#   (E4)  --for routed: "What depends on `SYM`, transitively?" routes to --impact -> stop= on the routed root.
#   (E5)  INVARIANTS I6: a spelled --exploratory-stop=off|on rides the band answer's files_next= and all_next=; unspelled, none.
#   (E6)  BOTH POSTURES (IMPACT-FULL-NO-STOP, 0.7.1): --legend=full serves the same coverage page as the default posture — the same
#         root stop= (or none, on a vetoed answer), covered_d= and a spelled switch on next= (I6), and the answer outside its legend
#         comment byte-identical; the full legend adds the stop= reading exactly when stop= rides. Premise: pages compared, stop pages
#         among them, FAIL on zero. --legend=full OFF carries neither. --json: no stop=, no covered_d. Every ON answer is well formed.
#   (E7)  audit 1227 F2 (red on the 972c96830 binary): a caller in a file the graph did not index (.hs, and one over the 4 MB crawl
#         ceiling) vetoes the coverage page: --impact carries unindexed_sites= and no stop=, and the answer is the OFF answer byte for
#         byte (the plain page, no new wording), in both postures; the control (the same chain, no unindexed text) keeps its stop=.
#   (E8)  rev-h1 mutant M5 (survived round 0): the VALUE-CUT page is vetoed too: of= used as a value (C reg( val_tgt )) and named in a .hs
#         file -> cut_at_value_ref= and unindexed_sites=1 ride, no stop=; the control without the .hs keeps the cut stop=
#   (E9)  rev-h1 fxcap (red on the 656323d33 binary): with more code files than the scan's candidate class rows (5001 .hs, past
#         kMaxUnindexedCodeRows) the scan is a floor: --impact carries unindexed_candidates_capped="1" and no stop= (the same tree
#         without the cap keeps no such attribute)
#   (E9b) rev-h1b fxtox (fix round 2, red on the 174d47b4c binary): 1200 .txt files and ten .ini files naming nothing fill the crawl's
#         500-row unsupported cap; the scan's own class still reads every .ini, so a fully-reached chain keeps its stop= and carries no
#         unindexed_candidates_capped= (premise: the control without the .txt files prints the same stop=)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "exploratorystopcheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "exploratorystopcheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "exploratorystopcheck: BIN=$BIN"
unset RIPWIRE_EXPLORATORY_STOP RIPWIRE_LOOKUP_STOP
fail=0
python3 -I - "$BIN" "$WORK" <<'PY' || fail=1
import json, os, re, subprocess, sys
BIN, WORK = sys.argv[1], sys.argv[2]
bad = [0]
def ok(m): print("  PASS  " + m)
def no(m): print("  FAIL  " + m); bad[0] = 1

def fixture(name, files):
    d = os.path.join(WORK, name)
    for p, t in files.items():
        f = os.path.join(d, p); os.makedirs(os.path.dirname(f), exist_ok=True)
        open(f, "w").write(t)
    return d

def run(repo, argv, env_off=False, env_on=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    if env_off: env["RIPWIRE_EXPLORATORY_STOP"] = "0"
    if env_on: env["RIPWIRE_EXPLORATORY_STOP"] = "1"
    p = subprocess.run([BIN, repo, "--no-cache"] + list(argv), cwd=repo, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    return p.returncode, p.stdout.decode("utf8", "replace"), p.stderr.decode("utf8", "replace")

def body(a): return re.sub(r"<!--.*?-->", "", a, flags=re.S)
def root_open(a):
    m = re.search(r"<[a-z][\w-]*\b[^>]*>", body(a))
    return m.group(0) if m else ""
def tag_open(a, name):
    m = re.search(r"<%s\b[^>]*>" % name, body(a))
    return m.group(0) if m else ""
def attr(tag, name):
    m = re.search(r' %s="([^"]*)"' % name, tag)
    return m.group(1) if m else None
def wellformed(label, a):
    x = subprocess.run(["xmllint", "--noout", "-"], input=a.encode(), capture_output=True)
    if x.returncode != 0: no("(E6) %s: not well formed: %s" % (label, x.stderr.decode()[:200]))

STRIP_ATTR = re.compile(r' (?:stop|covered_d)="[^"]*"')
def strip_on(a):
    """ON with the coverage page's own bytes removed: the attributes and the legend comment (whose readings follow the attributes)"""
    return STRIP_ATTR.sub("", body(a))

seen = dict(compared=0, differ=0, stop=0, vetoed=0)
def three(repo, argv, label):
    _, on, _ = run(repo, argv)
    _, off_env, _ = run(repo, argv, env_off=True)
    _, off_arg, _ = run(repo, argv + ["--exploratory-stop=off"])
    seen["compared"] += 1
    norm = lambda a: a.replace(" --exploratory-stop=off", "")
    if norm(off_env) != norm(off_arg): no("(E0) %s: RIPWIRE_EXPLORATORY_STOP=0 and --exploratory-stop=off differ" % label)
    if "stop=" in root_open(off_env) or "covered_d=" in off_env: no("(E0) %s: OFF carries stop= or covered_d=" % label)
    if strip_on(on) != body(off_env): no("(E0) %s: ON minus stop=/covered_d= is not OFF (a row moved)" % label)
    if on != off_env: seen["differ"] += 1
    wellformed(label, on)
    return on, off_env

# ── fixtures ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────
CHAIN = {
 "C": ({"lib.c": "int chain_tgt(int x)\n{\n    return x + 1;\n}\n", "a.c": "int chain_tgt(int x);\nint hop_one(void)\n{\n    return chain_tgt(1);\n}\n",
        "b.c": "int hop_one(void);\nint hop_two(void)\n{\n    return hop_one() + 1;\n}\n"}, "chain_tgt"),
 "C++": ({"lib.cpp": "int chainTgtCc(int x)\n{\n    return x + 1;\n}\n", "a.cpp": "int chainTgtCc(int x);\nint hopOne()\n{\n    return chainTgtCc(1);\n}\n",
          "b.cpp": "int hopOne();\nint hopTwo()\n{\n    return hopOne() + 1;\n}\n"}, "chainTgtCc"),
 "Go": ({"go.mod": "module example.com/fix\n\ngo 1.21\n", "lib/lib.go": "package lib\n\nfunc ChainTgt(x int) int {\n\treturn x + 1\n}\n",
         "lib/a.go": "package lib\n\nfunc HopOne() int {\n\treturn ChainTgt(1)\n}\n", "lib/b.go": "package lib\n\nfunc HopTwo() int {\n\treturn HopOne() + 1\n}\n"}, "ChainTgt"),
 "Python": ({"pkg/__init__.py": "", "pkg/lib.py": "def chain_tgt_py(x):\n    return x + 1\n",
             "pkg/a.py": "from pkg.lib import chain_tgt_py\n\n\ndef hop_one():\n    return chain_tgt_py(1)\n",
             "pkg/b.py": "from pkg.a import hop_one\n\n\ndef hop_two():\n    return hop_one() + 1\n"}, "chain_tgt_py"),
 "TS": ({"src/lib.ts": "export function chainTgtTs(x: number): number {\n  return x + 1;\n}\n",
         "src/a.ts": "import { chainTgtTs } from './lib';\n\nexport function hopOne(): number {\n  return chainTgtTs(1);\n}\n",
         "src/b.ts": "import { hopOne } from './a';\n\nexport function hopTwo(): number {\n  return hopOne() + 1;\n}\n"}, "chainTgtTs"),
 "Rust": ({"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "pub mod a;\n\npub fn chain_tgt_rs(x: i32) -> i32 {\n    x + 1\n}\n",
           "src/a.rs": "use crate::chain_tgt_rs;\n\npub fn hop_one() -> i32 {\n    chain_tgt_rs(1)\n}\n\npub fn hop_two() -> i32 {\n    hop_one() + 1\n}\n"}, "chain_tgt_rs"),
}

def band_fixture(direct, second):
    f = {"t.c": "int band_tgt(int x)\n{\n    return x + 1;\n}\n"}
    for i in range(direct):
        f["d%02d.c" % i] = "int band_tgt(int x);\nint near_%02d(void)\n{\n    return band_tgt(%d);\n}\n" % (i, i)
    for j in range(second):
        k = j % max(direct, 1)
        f["s%02d.c" % j] = ("int near_%02d(void);\nint far_%02d_a(void)\n{\n    return near_%02d();\n}\nint far_%02d_b(void)\n{\n    return near_%02d() + 1;\n}\n"
                            % (k, j, k, j, k))
    return f

# (E0) switch semantics
r = fixture("chain-C", CHAIN["C"][0])
rc, out, _ = run(r, ["--impact=chain_tgt", "--exploratory-stop=maybe"])
if rc == 1 and out == "": ok("(E0) --exploratory-stop=maybe refused (rc 1, empty stdout)")
else: no("(E0) --exploratory-stop=maybe: rc=%d stdout=%d B" % (rc, len(out)))
rc, out, _ = run(r, ["--callers=chain_tgt", "--exploratory-stop=on"])
if rc == 1 and out == "": ok("(E0) --exploratory-stop= beside --callers alone refused (rc 1)")
else: no("(E0) --exploratory-stop= with --callers: rc=%d stdout=%d B" % (rc, len(out)))
_, on_flag_env_off, _ = run(r, ["--impact=chain_tgt", "--exploratory-stop=on"], env_off=True)
_, off_flag_env_on, _ = run(r, ["--impact=chain_tgt", "--exploratory-stop=off"], env_on=True)
if "stop=" in root_open(on_flag_env_off): ok("(E0) flag over env: --exploratory-stop=on beats RIPWIRE_EXPLORATORY_STOP=0")
else: no("(E0) --exploratory-stop=on under RIPWIRE_EXPLORATORY_STOP=0 printed no stop=")
if "stop=" not in root_open(off_flag_env_on): ok("(E0) flag over env: --exploratory-stop=off beats RIPWIRE_EXPLORATORY_STOP=1")
else: no("(E0) --exploratory-stop=off under RIPWIRE_EXPLORATORY_STOP=1 printed stop=")

# (E1) whole reach per language
for lang, (files, sym) in CHAIN.items():
    r = fixture("chain-" + lang, files)
    on, off = three(r, ["--impact=" + sym], "E1 " + lang)
    st = attr(root_open(on), "stop")
    want = "covered: every function that reaches %s in the indexed call graph is listed, with its file." % sym
    if st and st.startswith(want):
        seen["stop"] += 1; ok("(E1) %s: whole reach -> stop=\"%s…\"" % (lang, st[:60]))
    else:
        no("(E1) %s: expected the whole-reach clause, root=%s" % (lang, root_open(on)[:300]))

# (E2) band
r = fixture("band", band_fixture(3, 30))
on, off = three(r, ["--impact=band_tgt"], "E2 band")
fo = tag_open(on, "files")
st = attr(root_open(on), "stop") or ""
if attr(fo, "covered_d") == "1" and st.startswith("covered to d=1: every file within d=1 of band_tgt") and "(3 of 33 files)" in st:
    seen["stop"] += 1; ok("(E2) band: covered_d=1, stop=\"%s\"" % st)
else:
    no("(E2) band: files=%s stop=%s" % (fo[:200], st))
near = sorted(re.findall(r'<rf p="([^"]+)"[^>]*\bd="1"', body(on)))
if near == ["d00.c", "d01.c", "d02.c"]: ok("(E2) the d<=1 rows are exactly the three direct-caller files")
else: no("(E2) d=1 rows: %s" % near)

# (E2b) every file: the same fixture at --limit=40 cuts the symbol window (40 of 66) but not the rollup (33 of 33 files)
on, off = three(r, ["--impact=band_tgt", "--limit=40"], "E2b every file")
fo = tag_open(on, "files")
st = attr(root_open(on), "stop") or ""
if attr(root_open(on), "capped") != "1" or attr(fo, "files_capped") != "0":
    no("(E2b) premise lost: the window is not cut or the rollup is: root capped=%s %s" % (attr(root_open(on), "capped"), fo[:160]))
elif attr(fo, "covered_d") is None and st == ("covered: every file with a function that reaches band_tgt in the indexed call graph is listed (33 files). "
                                             "Read a listed file for a body; nothing further to search."):
    seen["stop"] += 1; ok("(E2b) every file: no covered_d (the rollup is whole), stop=\"%s\"" % st[:80])
else:
    no("(E2b) every file: files=%s stop=%s" % (fo[:200], st))

# (E3) vetoes
VETO = [
 ("value use", {"lib.c": "int val_tgt(int x)\n{\n    return x + 1;\n}\n", "a.c": "int val_tgt(int x);\nint use_a(void)\n{\n    return val_tgt(1);\n}\n",
                "tab.c": "int val_tgt(int x);\nvoid reg(int (*f)(int));\nvoid setup(void)\n{\n    reg(val_tgt);\n}\n"}, ["--impact=val_tgt"]),
 ("interface method", {"src/r.ts": "export interface Router {\n  match(p: string): number;\n}\n",
                       "src/a.ts": "import { Router } from './r';\n\nexport class ARouter implements Router {\n  match(p: string): number {\n    return p.length;\n  }\n}\n",
                       "src/use.ts": "import { Router } from './r';\n\nexport function go(r: Router): number {\n  return r.match('x');\n}\n"}, ["--impact=Router.match"]),
 ("file selector", CHAIN["C"][0], ["--impact=lib.c"]),
 ("cut inside the first hop", band_fixture(60, 0), ["--impact=band_tgt"]),   # 60 direct files: window 40, rollup 20 of 60, all d=1 -> K=0
 ("nothing reaches it", {"lib.c": "int lone_tgt(int x)\n{\n    return x + 1;\n}\n"}, ["--impact=lone_tgt"]),
]
for label, files, argv in VETO:
    r = fixture("veto-" + re.sub(r"\W", "-", label), files)
    on, off = three(r, argv, "E3 " + label)
    if label == "value use" and (attr(root_open(on), "stop") or "").startswith("cut at a value use: val_tgt "):
        seen["vetoed"] += 1; ok("(E3) value use: no coverage claim; stop= names the cut (VALUE-REF-STOP)")
    elif "stop=" in root_open(on): no("(E3) %s: stop= printed: %s" % (label, attr(root_open(on), "stop")))
    else:
        seen["vetoed"] += 1; ok("(E3) %s: no stop= (root %s)" % (label, " ".join("%s=%s" % (k, attr(root_open(on), k)) for k in ("value_refs", "impls", "selector", "capped", "reaches") if attr(root_open(on), k) is not None)))
    if label == "cut inside the first hop" and (attr(tag_open(on, "files"), "files_capped") != "1" or attr(root_open(on), "capped") != "1"):
        no("(E3) cut inside the first hop: premise lost, the window or the rollup is not cut: %s" % tag_open(on, "files")[:160])
    if label == "cut inside the first hop" and attr(tag_open(on, "files"), "covered_d") is not None:
        no("(E3) cut inside the first hop: covered_d=%s printed" % attr(tag_open(on, "files"), "covered_d"))

# (E4) routed
# (the default legend: an explicit --legend= is not a routed call; a Python fixture: one definition, so the subject resolves)
r = fixture("chain-Python", CHAIN["Python"][0])
_, on, _ = run(r, ["--for=What depends on `chain_tgt_py`, transitively?"])
_, off, _ = run(r, ["--for=What depends on `chain_tgt_py`, transitively?", "--exploratory-stop=off"])
if "<route" in on and "stop=" in root_open(on) and "stop=" not in root_open(off): ok("(E4) routed transitive question: stop= on the routed root, none OFF")
else: no("(E4) routed: route=%s root=%s" % ("<route" in on, root_open(on)[:240]))
wellformed("E4 routed", on)
# (E4r) CodeRabbit #984: the same routed question over a tree whose text-only files name the symbol in 18 files (more than kFoldCap) —
# the route says warn="1" why="text-gap-capped:18" and carries a page, so the root never says "nothing further to search" (red on
# 49b3af707: stop= beside warn="1"). Premise: the route's residual is seen, FAIL on a route without it.
r = fixture("chain-Python-textgap", dict(CHAIN["Python"][0], **{"conf/s%02d.tcl" % i: "proc p%02d {} { chain_tgt_py 1 }\n" % i for i in range(18)}))
_, on, _ = run(r, ["--for=What depends on `chain_tgt_py`, transitively?"])
rt = re.search(r"<route [^>]*>", on)
print("  (E4r) route=%s root stop=%s" % (rt.group(0)[:200] if rt else None, attr(root_open(on), "stop") is not None))
if not rt or attr(rt.group(0), "warn") != "1" or not attr(rt.group(0), "why"): no("(E4r) premise: the routed answer has no residual (warn=/why=)")
elif attr(root_open(on), "stop") is not None: no("(E4r) a routed transitive answer with a route residual (why=%s) says stop=" % attr(rt.group(0), "why"))
else: ok("(E4r) a route residual (why=%s) keeps the stop clause off the routed root" % attr(rt.group(0), "why"))
wellformed("E4r routed residual", on)

# (E5) I6
r = fixture("band", band_fixture(3, 30))
for spec in ("off", "on"):
    _, a, _ = run(r, ["--impact=band_tgt", "--exploratory-stop=" + spec])
    nexts = re.findall(r' (?:files_next|all_next)="([^"]*)"', body(a))
    if nexts and all(n.endswith(" --exploratory-stop=" + spec) for n in nexts): ok("(E5) spelled =%s rides files_next=/all_next= (%d)" % (spec, len(nexts)))
    else: no("(E5) spelled =%s: %s" % (spec, nexts))
_, a, _ = run(r, ["--impact=band_tgt"])
if "--exploratory-stop" not in a and re.search(r' files_next="', a): ok("(E5) unspelled: no flag on any next= (premise: files_next= seen)")
else: no("(E5) unspelled answer carries the flag, or no files_next=")

# (E6) both postures: --legend=full serves the default posture's coverage page (red before IMPACT-FULL-NO-STOP: full never said stop=)
READING = "stop=: what this page provably covers"
POSTURE = [("whole reach C", CHAIN["C"][0], ["--impact=chain_tgt"]),
           ("band", band_fixture(3, 30), ["--impact=band_tgt"]),
           ("every file", band_fixture(3, 30), ["--impact=band_tgt", "--limit=40"]),
           ("band spelled on", band_fixture(3, 30), ["--impact=band_tgt", "--exploratory-stop=on"]),
           ("band spelled off", band_fixture(3, 30), ["--impact=band_tgt", "--exploratory-stop=off"]),
           ("vetoed value use", VETO[0][1], VETO[0][2])]
postures = dict(pages=0, stops=0)
for label, files, argv in POSTURE:
    r = fixture("posture-" + re.sub(r"\W", "-", label), files)
    _, dflt, _ = run(r, argv)
    _, full, _ = run(r, argv + ["--legend=full"])
    postures["pages"] += 1
    sd, sf = attr(root_open(dflt), "stop"), attr(root_open(full), "stop")
    if sd != sf: no("(E6) %s: stop= differs: default=%s full=%s" % (label, sd, sf)); continue
    unschema = lambda x: re.sub(r' schema="[^"]*"', "", body(x), count=1)   # the compact dialect's root schema= (compactlegend.h)
    if unschema(dflt) != unschema(full): no("(E6) %s: the answer outside the legend differs between the postures" % label); continue
    if (READING in full) != (sf is not None): no("(E6) %s: the full legend's stop= reading is %s with stop=%s" % (label, READING in full, sf)); continue
    if sf is not None: postures["stops"] += 1
    wellformed("E6 full " + label, full)
    ok("(E6) %s: both postures, stop=%s, covered_d=%s, the same answer" % (label, "-" if sf is None else '"' + sf[:40] + '…"', attr(tag_open(full, "files"), "covered_d")))
print("  (E6) premise: pages compared=%(pages)d stop pages=%(stops)d" % postures)
if postures["pages"] == 0 or postures["stops"] == 0: no("(E6) premise: no posture pair compared, or none carried stop= (vacuous)")
r = fixture("band", band_fixture(3, 30))
_, a, _ = run(r, ["--impact=band_tgt", "--legend=full", "--exploratory-stop=off"])
if attr(root_open(a), "stop") is None and "covered_d" not in a and READING not in a: ok("(E6) --legend=full OFF: no stop=, no covered_d, no reading")
else: no("(E6) --legend=full OFF carries the coverage page: stop=%s covered_d=%s reading=%s" % (attr(root_open(a), "stop"), "covered_d" in a, READING in a))
_, a, _ = run(r, ["--impact=band_tgt", "--json"])
if "covered_d" not in a and '"stop"' not in a: ok("(E6) --json: no covered_d, no stop")
else: no("(E6) --json carries the coverage page")


# (E7) audit 1227 F2: unindexed callers veto the coverage page
e7 = fixture("unind7", {
    "src/core.c": "int tgt7(int v) { return v + 1; }\nint ctl7(int v) { return v + 2; }\n",
    "src/a.c": "int tgt7(int v);\nint ctl7(int v);\nint a7(int v) { return tgt7(v) + ctl7(v); }\nint b7(int v) { return tgt7(v) - ctl7(v); }\n",
    "src/other.hs": "main = print (tgt7 3)\n"})
e7b = fixture("unind7big", {
    "src/core.c": "int tgt7(int v) { return v + 1; }\n",
    "src/a.c": "int tgt7(int v);\nint a7(int v) { return tgt7(v); }\n",
    "src/big.c": "int big7(int v) { return tgt7(v); }\n" + ("/* pad */\n" * 430000)})
e7_judged = 0
for repo, what in ((e7, "a .hs caller"), (e7b, "an oversize .c caller")):
    for posture in ([], ["--legend=full"]):
        _, on, _ = run(repo, ["--impact=tgt7"] + posture)
        _, off, _ = run(repo, ["--impact=tgt7"] + posture, env_off=True)
        ro = root_open(on); e7_judged += 1
        lbl = "%s%s" % (what, " [full]" if posture else "")
        if attr(ro, "reaches") in (None, "0"): no("(E7) %s: premise: reaches=%s (want the indexed callers)" % (lbl, attr(ro, "reaches"))); continue
        if attr(ro, "stop") is None and attr(ro, "unindexed_sites") == "1" and on == off:
            ok("(E7) %s: unindexed_sites=1, no stop=, the answer is the OFF answer byte for byte" % lbl)
        else:
            no("(E7) %s: stop=%s unindexed_sites=%s same-as-OFF=%s" % (lbl, attr(ro, "stop"), attr(ro, "unindexed_sites"), on == off))
_, a, _ = run(e7, ["--impact=ctl7"])
e7_judged += 1
(ok if attr(root_open(a), "stop") is not None and "unindexed_sites" not in a else no)(
    "(E7) control --impact=ctl7 (no unindexed text): stop=%s unindexed_sites absent=%s" % (attr(root_open(a), "stop") is not None, "unindexed_sites" not in a))
print("  (E7) premise: answers judged=%d" % e7_judged)
if e7_judged < 5: no("(E7) premise: fewer than 5 answers judged")

# (E8) the value-cut page's veto list (lookupstop.h kImpactCutVetoAttrs) holds unindexed_sites too
e8f = {"lib.c": "int val_tgt(int x)\n{\n    return x + 1;\n}\n", "a.c": "int val_tgt(int x);\nint use_a(void)\n{\n    return val_tgt(1);\n}\n",
       "tab.c": "int val_tgt(int x);\nvoid reg(int (*f)(int));\nvoid setup(void)\n{\n    reg(val_tgt);\n}\n"}
e8c = fixture("cut8ctl", dict(e8f))
e8f["other.hs"] = "main = print (val_tgt 3)\n"
e8 = fixture("cut8", e8f)
_, a, _ = run(e8c, ["--impact=val_tgt"]); ro = root_open(a)
e8_premise = attr(ro, "cut_at_value_ref") == "val_tgt" and attr(ro, "stop") is not None
(ok if e8_premise else no)("(E8) premise: the control prints the cut page (cut_at_value_ref=%s stop=%s)" % (attr(ro, "cut_at_value_ref"), attr(ro, "stop") is not None))
_, a, _ = run(e8, ["--impact=val_tgt"]); ro = root_open(a)
(ok if attr(ro, "cut_at_value_ref") == "val_tgt" and attr(ro, "unindexed_sites") == "1" and attr(ro, "stop") is None else no)(
    "(E8) a .hs caller beside the value cut: cut_at_value_ref=%s unindexed_sites=%s stop=%s (want val_tgt / 1 / none)" % (attr(ro, "cut_at_value_ref"), attr(ro, "unindexed_sites"), attr(ro, "stop") is not None))

# (E9) a capped scan vetoes the coverage page
e9f = {"many/f%04d.hs" % i: "main = print %d\n" % i for i in range(5001)}
e9f.update({"src/core.c": "int r_cap(int v) { return v + 1; }\n", "src/user.c": "int r_cap(int v);\nint u9(int v) { return r_cap(v); }\n",
            "src/zz_last.hs": "main = print (r_cap 3)\n"})
e9 = fixture("cap9", e9f)
_, a, _ = run(e9, ["--impact=r_cap"]); ro = root_open(a)
(ok if attr(ro, "unindexed_candidates_capped") == "1" and attr(ro, "stop") is None and attr(ro, "reaches") not in (None, "0") else no)(
    "(E9) 5001 .hs files, past the code-row ceiling: reaches=%s unindexed_candidates_capped=%s stop=%s (want capped=1, no stop)" % (attr(ro, "reaches"), attr(ro, "unindexed_candidates_capped"), attr(ro, "stop") is not None))
_, a, _ = run(e7, ["--impact=ctl7"])
(ok if "unindexed_candidates_capped" not in a else no)("(E9) control: a tree under the cap carries no unindexed_candidates_capped=")
e9bc = {"src/core.c": "int r_tox(int v) { return v + 1; }\n", "src/user.c": "int r_tox(int v);\nint u9b(int v) { return r_tox(v); }\n"}
e9bc.update({("zz/t%02d.ini" % i if i else "tox.ini"): "[tox]\nenvlist = py3%d\n" % i for i in range(10)})
e9bt = dict(e9bc); e9bt.update({"notes/n%04d.txt" % i: "note %d\n" % i for i in range(1200)})
_, a, _ = run(fixture("tox9ctl", e9bc), ["--impact=r_tox"]); roc = root_open(a)
(ok if attr(roc, "stop") is not None else no)("(E9b) premise: the control (no .txt) prints stop=%s" % (attr(roc, "stop") is not None))
_, a, _ = run(fixture("tox9", e9bt), ["--impact=r_tox"]); ro = root_open(a)
(ok if attr(ro, "unindexed_candidates_capped") is None and attr(ro, "stop") == attr(roc, "stop") and attr(ro, "stop") is not None else no)(
    "(E9b) 1200 .txt + 10 .ini naming nothing: unindexed_candidates_capped=%s stop=%s (want absent, the control's stop)" % (attr(ro, "unindexed_candidates_capped"), attr(ro, "stop") is not None))

# premise counts
print("  premise: compared=%(compared)d ON!=OFF=%(differ)d stop pages=%(stop)d vetoed=%(vetoed)d" % seen)
if seen["stop"] == 0: no("(E1/E2) premise: no stop page printed (vacuous)")
if seen["vetoed"] == 0: no("(E3) premise: no vetoed answer seen (vacuous)")
if seen["differ"] == 0: no("(E0) premise: the switch changed nothing")
sys.exit(1 if bad[0] else 0)
PY
[ "$fail" = 0 ] && echo "exploratorystopcheck: PASS" || echo "exploratorystopcheck: FAIL"
exit $fail

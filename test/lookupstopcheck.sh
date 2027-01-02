#!/usr/bin/env bash
# lookupstopcheck.sh — S4 STOP-PAGE (src/lookupstop.h, lookupstopswitch.h, fortinyshape.h's lookup form): an exact lookup answer says
# so in stop= on its root and drops what reads as "keep looking"; never on a floor, a window cut or a row by name alone. COMMON_RULES
# GATE-CONTRACT items 1, 2, 7, 10. Every arm is NEW: red on a binary without the stop page (it refuses --lookup-stop= as unknown).
# ARMS
#   (L0)  OFF arm: RIPWIRE_LOOKUP_STOP=0 and --lookup-stop=off are byte-identical on every call; ON != OFF on the exact set (FAIL when
#         the switch changes nothing). FLAG OVER ENV both ways. Refused (rc 1, empty stdout) on a bad value and without the four verbs.
#   (L1)  callers verb, one fixture per language (C, C++, Go, Python, TS, Rust): set="exact" -> stop="exact: every caller of NAME …",
#         and none of graph_ambiguous= graph_unresolved= graph_unindexed= counts_floor= hop_tested= hop_untested= next= on the root;
#         the <s> rows are OFF's, byte for byte (page-1 items: 0 lost). Premise: stop pages counted, FAIL on zero.
#   (L1c) GO-DISPATCH: the closed Go Runner (T.RunIt called through it) is exact and prints stop=; L2's Go interface shape is the
#         OPEN Runner (it embeds fmt.Stringer), which never stops.
#   (L2)  PREMISE ARM — where the clause must NOT print: the 25 adversarial callers fixtures #866 grades floor (callbacks, macros,
#         virtual/interface dispatch, name-keyed lookups, decorators, a re-export, two definitions, 17 callers cut, 0 callers, an
#         unindexed hit, …) plus a --limit window. Each answer is printed grade-first; FAIL on any stop=, and FAIL when the arm saw no
#         non-exact answer (vacuous).
#   (L3)  defs verb: one definition -> stop="exact: every definition of NAME …", rows OFF's; NOT on --limit=1 over two definition
#         groups (why=cut). Premise counts both sides.
#   (L4)  grep verb: an exhaustive literal -> stop="complete: …"; a root next= naming another verb stays (one continuing the scan
#         would go); NOT on a regex scan nor on a --limit window.
#   (L5)  --for: a where-defined question routed to the defs verb (S2) -> stop= on the routed root, <route next=> kept; a where-defined
#         question served the tiny page (--no-verb-route) -> its lookup form: stop=, no <act, no <more, no confidence=, no <qs, the
#         sigs lines OFF's. NOT on a tiny page whose named symbol has a definition the page does not list (floor).
#   (L6)  INVARIANTS I6: a spelled --lookup-stop=off|on rides a cut callers page's next=; unspelled, none (premise: next= seen).
#   (L7)  --legend=full serves the same stop page (the root as the default posture prints it) and its legend reads stop=; under
#         --lookup-stop=off it has no stop=. Every ON answer is well formed (xmllint).
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" lookupstopcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "lookupstopcheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "lookupstopcheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "lookupstopcheck: BIN=$BIN"
unset RIPWIRE_LOOKUP_STOP RIPWIRE_ANSWER_GRADE
fail=0
python3 -I - "$BIN" "$WORK" <<'PY' || fail=1
import os, re, subprocess, sys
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

def run(repo, argv, env_off=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    if env_off: env["RIPWIRE_LOOKUP_STOP"] = "0"
    p = subprocess.run([BIN, repo, "--no-cache"] + list(argv), cwd=repo, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    return p.returncode, p.stdout.decode("utf8", "replace"), p.stderr.decode("utf8", "replace")

def root_open(a):
    body = re.sub(r"<!--.*?-->", "", a, flags=re.S)
    m = re.search(r"<[a-z][\w-]*\b[^>]*>", body)
    return m.group(0) if m else ""
def attr(tag, name):
    m = re.search(r' %s="([^"]*)"' % name, tag)
    return m.group(1) if m else None
def rows(a, tag):
    return re.findall(r"<%s [^>]*?/?>" % tag, re.sub(r"<!--.*?-->", "", a, flags=re.S))
def wellformed(label, a):
    x = subprocess.run(["xmllint", "--noout", "-"], input=a.encode(), capture_output=True)
    if x.returncode != 0: no("(L7) %s: not well formed: %s" % (label, x.stderr.decode()[:200]))

DROPPED = ("graph_ambiguous", "graph_unresolved", "graph_unindexed", "counts_floor", "hop_tested", "hop_untested", "next")
off_identity = [0, 0]   # (calls compared, ON != OFF)

def run_ok(repo, argv):
    """a valid query's answer; its status must be 0 (CodeRabbit #984)"""
    rc, out, err = run(repo, argv)
    if rc != 0: no("(L0) %s: a valid query exited %d" % (" ".join(argv), rc))
    return out

def three(repo, argv, label):
    """ON, OFF by env, OFF by flag; (L0) the two OFF answers byte-identical"""
    rc_on, on, _ = run(repo, argv)
    rc_env, off_env, _ = run(repo, argv, env_off=True)
    rc_arg, off_arg, _ = run(repo, argv + ["--lookup-stop=off"])
    off_identity[0] += 1
    # a valid query succeeds: XML followed by an error status is not an answer (CodeRabbit #984)
    if (rc_on, rc_env, rc_arg) != (0, 0, 0): no("(L0) %s: a valid query exited %s (ON, OFF env, OFF flag)" % (label, (rc_on, rc_env, rc_arg)))
    # I6: the spelled flag rides a continuation (next=, more next=) and est_tokens= prices those bytes; nothing else may move
    norm = lambda a: re.sub(r' est_tokens="\d+"', ' est_tokens="N"', a.replace(" --lookup-stop=off", ""))
    if norm(off_env) != norm(off_arg): no("(L0) %s: RIPWIRE_LOOKUP_STOP=0 and --lookup-stop=off differ" % label)
    if on != off_env: off_identity[1] += 1
    wellformed(label, on)
    return on, off_env

# ── fixtures (answergradecheck.sh's: the positive set graded exact, the adversarial set graded floor) ──────────────────────────
POS = {
 "C": ({"lib.c": "int pos_target(int x)\n{\n    return x + 1;\n}\n", "a.c": "int pos_target(int x);\nint use_a(void)\n{\n    return pos_target(1);\n}\n",
        "b.c": "int pos_target(int x);\nint use_b(void)\n{\n    return pos_target(2);\n}\n"}, "pos_target"),
 "C++": ({"lib.cpp": "int posTargetCc(int x)\n{\n    return x + 1;\n}\n", "a.cpp": "int posTargetCc(int x);\nint useA()\n{\n    return posTargetCc(1);\n}\n",
          "b.cpp": "int posTargetCc(int x);\nint useB()\n{\n    return posTargetCc(2);\n}\n"}, "posTargetCc"),
 "Go": ({"go.mod": "module example.com/fix\n\ngo 1.21\n", "lib/lib.go": "package lib\n\nfunc PosTarget(x int) int {\n\treturn x + 1\n}\n",
         "lib/a.go": "package lib\n\nfunc UseA() int {\n\treturn PosTarget(1)\n}\n", "lib/b.go": "package lib\n\nfunc UseB() int {\n\treturn PosTarget(2)\n}\n"}, "PosTarget"),
 "Python": ({"pkg/__init__.py": "", "pkg/lib.py": "def pos_target_py(x):\n    return x + 1\n",
             "pkg/a.py": "from pkg.lib import pos_target_py\n\n\ndef use_a():\n    return pos_target_py(1)\n",
             "pkg/b.py": "from pkg.lib import pos_target_py\n\n\ndef use_b():\n    return pos_target_py(2)\n"}, "pos_target_py"),
 "TS": ({"src/lib.ts": "export function posTargetTs(x: number): number {\n  return x + 1;\n}\n",
         "src/a.ts": "import { posTargetTs } from './lib';\n\nexport function useA(): number {\n  return posTargetTs(1);\n}\n",
         "src/b.ts": "import { posTargetTs } from './lib';\n\nexport function useB(): number {\n  return posTargetTs(2);\n}\n"}, "posTargetTs"),
 "Rust": ({"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "pub mod a;\n\npub fn pos_target_rs(x: i32) -> i32 {\n    x + 1\n}\n",
           "src/a.rs": "use crate::pos_target_rs;\n\npub fn use_a() -> i32 {\n    pos_target_rs(1)\n}\n\npub fn use_b() -> i32 {\n    pos_target_rs(2)\n}\n"}, "pos_target_rs"),
}
GO_RAWFOO = {"go.mod": "module example.com/fix\n\ngo 1.21\n", "lib/lib.go": "package lib\n\nfunc RawFoo(x int) int {\n\treturn x + 1\n}\n",
             "lib/a.go": "package lib\n\nfunc UseA() int {\n\treturn RawFoo(1)\n}\n", "lib/b.go": "package lib\n\nfunc UseB() int {\n\treturn RawFoo(2)\n}\n"}
def c_two(name, extra):
    f = {"lib.c": "int %s(int x)\n{\n    return x + 1;\n}\n" % name, "a.c": "int %s(int x);\nint use_a(void)\n{\n    return %s(1);\n}\n" % (name, name),
         "b.c": "int %s(int x);\nint use_b(void)\n{\n    return %s(2);\n}\n" % (name, name)}
    f.update(extra); return f
def py_two(name, lib, extra):
    f = {"pkg/__init__.py": "", "pkg/lib.py": lib, "pkg/a.py": "from pkg.lib import %s\n\n\ndef use_a():\n    return %s(1)\n" % (name, name),
         "pkg/b.py": "from pkg.lib import %s\n\n\ndef use_b():\n    return %s(2)\n" % (name, name)}
    f.update(extra); return f
def ts_two(name, lib, extra):
    f = {"src/lib.ts": lib, "src/a.ts": "import { %s } from './lib';\n\nexport function useA() {\n  return %s(1);\n}\n" % (name, name),
         "src/b.ts": "import { %s } from './lib';\n\nexport function useB() {\n  return %s(2);\n}\n" % (name, name)}
    f.update(extra); return f
# GO-DISPATCH: the CLOSED twin of ADV's open Runner: every element of Runner's method set is in the tree and T implements it, so
# `r.RunIt()` in Through is a proven dispatch edge and the caller set {Direct, Direct2, Through} is exact: a stop page (L1c)
GO_RUNNER_CLOSED = {"go.mod": "module example.com/fix\n\ngo 1.21\n", "p/p.go": "package p\n\ntype Runner interface {\n\tRunIt() int\n}\n\ntype T struct{}\n\n"
     "func (T) RunIt() int {\n\treturn 1\n}\n\nfunc Direct() int {\n\treturn T{}.RunIt()\n}\n\nfunc Direct2() int {\n\tvar t T\n\treturn t.RunIt()\n}\n\nfunc Through(r Runner) int {\n\treturn r.RunIt()\n}\n"}

ADV = [
 ("C callback in a struct initialiser", c_two("adv_exec", {"tab.c": "int adv_exec(int x);\nstruct cmd { int (*exec)(int); };\nstruct cmd tab = { .exec = adv_exec };\n"
     "void reg(int (*f)(int));\nvoid setup(void)\n{\n    reg(adv_exec);\n}\n"}), "adv_exec"),
 ("C ## token paste builds the name", c_two("do_paste", {"m.c": "#define CALL(n) do_##n(0)\nint do_paste(int x);\nint via(void)\n{\n    return CALL(paste);\n}\n"}), "do_paste"),
 ("C macro body calls it", c_two("adv_macro", {"m.c": "int adv_macro(int x);\n#define RUN() adv_macro(3)\nint via(void)\n{\n    return RUN();\n}\n"}), "adv_macro"),
 ("C++ virtual override called through the base", {"v.cpp": "struct Base {\n    virtual int vrun();\n};\nstruct D : Base {\n    int vrun() override;\n};\nint Base::vrun()\n{\n    return 0;\n}\n"
     "int D::vrun()\n{\n    return 1;\n}\nint go(Base* b)\n{\n    return b->vrun();\n}\nint go2(D* d)\n{\n    return d->vrun();\n}\n"}, "D::vrun"),
 ("C++ member of a class with an unindexed base", {"w.cpp": "#include <ext/base.h>\nclass W : public ext::Base {\npublic:\n    int hookIt();\n};\nint W::hookIt()\n{\n    return 1;\n}\n"
     "int callA(W& w)\n{\n    return w.hookIt();\n}\nint callB(W& w)\n{\n    return w.hookIt();\n}\n"}, "W::hookIt"),
 # GO-DISPATCH: the interface is OPEN (it embeds fmt.Stringer, outside the tree), so `r.RunIt()` stays a by-name match: no stop=.
 # The CLOSED Runner is a proven dispatch edge, grades exact and prints stop= (L1c below, GO_RUNNER_CLOSED)
 ("Go method called through an open in-tree interface", {"go.mod": "module example.com/fix\n\ngo 1.21\n", "p/p.go": "package p\n\nimport \"fmt\"\n\ntype Runner interface {\n\tRunIt() int\n\tfmt.Stringer\n}\n\ntype T struct{}\n\n"
     "func (T) RunIt() int {\n\treturn 1\n}\n\nfunc (T) String() string {\n\treturn \"t\"\n}\n\nfunc Direct() int {\n\treturn T{}.RunIt()\n}\n\nfunc Direct2() int {\n\tvar t T\n\treturn t.RunIt()\n}\n\nfunc Through(r Runner) int {\n\treturn r.RunIt()\n}\n"}, "T.RunIt"),
 ("Go method named String", {"go.mod": "module example.com/fix\n\ngo 1.21\n", "p/p.go": "package p\n\ntype T struct{}\n\nfunc (T) String() string {\n\treturn \"t\"\n}\n\n"
     "func A() string {\n\tvar t T\n\treturn t.String()\n}\n\nfunc B() string {\n\tvar t T\n\treturn t.String()\n}\n"}, "String"),
 ("Rust impl Trait for method", {"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "pub trait Shape {\n    fn area_of(&self) -> i32;\n}\n\npub struct Sq;\n\n"
     "impl Shape for Sq {\n    fn area_of(&self) -> i32 {\n        4\n    }\n}\n\npub fn a(s: &Sq) -> i32 {\n    s.area_of()\n}\n\npub fn b(s: &Sq) -> i32 {\n    s.area_of()\n}\n"}, "Sq::area_of"),
 ("Rust fn named in a macro_rules! body", {"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "pub fn rs_mac(x: i32) -> i32 {\n    x\n}\n\n"
     "macro_rules! go {\n    ($e:expr) => {\n        rs_mac($e)\n    };\n}\n\npub fn a() -> i32 {\n    rs_mac(1)\n}\n\npub fn b() -> i32 {\n    rs_mac(2)\n}\n\npub fn c() -> i32 {\n    go!(3)\n}\n"}, "rs_mac"),
 ("Rust attribute fn (#[test])", {"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "#[test]\npub fn rs_attr() {\n}\n\npub fn a() {\n    rs_attr()\n}\n\npub fn b() {\n    rs_attr()\n}\n"}, "rs_attr"),
 ("Python getattr name-keyed lookup", py_two("do_thing", "def do_thing(x):\n    return x\n", {"pkg/disp.py": "import pkg.lib as lib\n\n\ndef dispatch(cmd):\n    return getattr(lib, 'do_' + cmd)(1)\n"}), "do_thing"),
 ("Python decorated def", py_two("deco_fn", "import functools\n\n\ndef reg(f):\n    return f\n\n\n@reg\ndef deco_fn(x):\n    return x\n", {}), "deco_fn"),
 ("Python hook reached through self in a base class", {"pkg/__init__.py": "", "pkg/mw.py": "class Base:\n    def handle(self, r):\n        return self.process_hook(r)\n\n\nclass Mw(Base):\n"
     "    def process_hook(self, r):\n        return r\n\n\ndef a(m):\n    return m.process_hook(1)\n\n\ndef b(m):\n    return m.process_hook(2)\n"}, "Mw.process_hook"),
 ("Python name in a config-file string", py_two("cfg_entry", "def cfg_entry(x):\n    return x\n", {"setup.cfg": "[options.entry_points]\nconsole_scripts =\n    tool = pkg.lib:cfg_entry\n"}), "cfg_entry"),
 ("Python parameter named like the function", py_two("my_fixture", "def my_fixture():\n    return 1\n", {"pkg/test_x.py": "def test_x(my_fixture):\n    assert my_fixture == 1\n"}), "my_fixture"),
 ("TS name-keyed o['on' + e]", ts_two("onClickTs", "export function onClickTs(x: number): number {\n  return x;\n}\n",
     {"src/disp.ts": "import * as h from './lib';\n\nexport function fire(e: string) {\n  return (h as any)['on' + e](1);\n}\n"}), "onClickTs"),
 ("TS decorated method", {"src/c.ts": "function dec(t: any, k: string) {}\n\nexport class C {\n  @dec\n  decoM(): number {\n    return 1;\n  }\n}\n\nexport function a(c: C) {\n  return c.decoM();\n}\n\n"
     "export function b(c: C) {\n  return c.decoM();\n}\n"}, "C.decoM"),
 ("TS object-literal method", {"src/o.ts": "export const obj = {\n  litM(x: number): number {\n    return x;\n  },\n};\n\nexport function a() {\n  return obj.litM(1);\n}\n\n"
     "export function b() {\n  return obj.litM(2);\n}\n"}, "litM"),
 ("TS re-export under a second name", ts_two("renamedTs", "export function renamedTs(x: number): number {\n  return x;\n}\n",
     {"src/index.ts": "export { renamedTs as other } from './lib';\n", "src/c.ts": "import { other } from './index';\n\nexport function useC() {\n  return other(3);\n}\n"}), "renamedTs"),
 ("two definitions of the name", {"t.cpp": "struct A {\n    int twin();\n};\nstruct B {\n    int twin();\n};\nint A::twin()\n{\n    return 0;\n}\nint B::twin()\n{\n    return 1;\n}\n"
     "int ua(A& a)\n{\n    return a.twin();\n}\nint ub(A& a)\n{\n    return a.twin();\n}\n"}, "A::twin"),
 ("0 callers (zero)", {"lib.c": "int lonely_fn(int x)\n{\n    return x;\n}\n"}, "lonely_fn"),
 ("a hit in an unindexed file", c_two("unix_fn", {"scripts/run.tcl": "proc go {} { unix_fn 1 }\n"}), "unix_fn"),
 ("Go raw string holding an import path", dict(GO_RAWFOO, **{"app/c.go": "package app\n\nimport \"example.net/thing\"\n\nfunc Via(q thing.Doer) int {\n\treturn q.RawFoo(3)\n}\n\n"
     "var doc = `\n\"example.net/q\"\n`\n"}), "RawFoo"),
 ("a name in more than 64 hit files", dict(c_two("capfn", {}), **{"n%02d.c" % i: "/* capfn is documented here */\nint other_%02d(void)\n{\n    return %d;\n}\n" % (i, i)
     for i in range(70)}), "capfn"),
]

# ── (L1) callers verb, exact ───────────────────────────────────────────────────────────────────────────────────────────────────
stops = 0
for lang, (files, name) in POS.items():
    repo = fixture("pos-" + lang.replace("+", "p"), files)
    on, off = three(repo, ["--callers=" + name], "callers " + lang)
    ro, rf = root_open(on), root_open(off)
    print("  (L1) %-7s OFF set=%s  ON stop=%r  bytes %d -> %d" % (lang, attr(rf, "set"), attr(ro, "stop"), len(off), len(on)))
    if attr(rf, "set") != "exact":
        no("(L1) %s premise: the OFF callers answer is not set=exact (%s)" % (lang, rf[:200])); continue
    st = attr(ro, "stop")
    if st != "exact: every caller of %s in the indexed tree; call lines listed." % name:
        no("(L1) %s: stop= %r" % (lang, st)); continue
    stops += 1
    left = [a for a in DROPPED if attr(ro, a) is not None]
    if left: no("(L1) %s: an exact callers page still carries %s" % (lang, left))
    if rows(on, "s") != rows(off, "s"): no("(L1) %s: the <s> rows moved (page-1 items)" % lang)
    if "stop=:" not in on: no("(L1) %s: stop= has no legend reading on the page" % lang)
many = fixture("many", dict([("lib.c", "int many_fn(int x)\n{\n    return x;\n}\n")] + [("c%02d.c" % i, "int many_fn(int x);\nint caller_%02d(void)\n{\n    return many_fn(%d);\n}\n" % (i, i)) for i in range(17)]))
on, off = three(many, ["--callers=many_fn"], "callers 17")
print("  (L1) 17 callers served whole: OFF set=%s ON stop=%s rows %d/%d" % (attr(root_open(off), "set"), bool(attr(root_open(on), "stop")), len(rows(on, "s")), len(rows(off, "s"))))
if attr(root_open(off), "set") == "exact":
    if attr(root_open(on), "stop") and rows(on, "s") == rows(off, "s"): stops += 1
    else: no("(L1) 17 callers served whole and exact: no stop page / rows moved")
if stops == 0: no("(L1) premise: no exact callers stop page seen")
else: ok("(L1) %d/%d exact callers answers are stop pages, rows unchanged, gauges/floor/hop/next dropped" % (stops, len(POS) + 1))
# (L1c) GO-DISPATCH positive: the closed Go Runner's 3 callers are all proven (Through by dispatch), so the page is exact and stops
rc_repo = fixture("go-runner-closed", GO_RUNNER_CLOSED)
on, off = three(rc_repo, ["--callers=T.RunIt"], "callers go runner closed")
ro, rf = root_open(on), root_open(off)
n_c = len([r for r in rows(off, "s") if re.search(r'n="(?:Direct|Direct2|Through)"', r)]) if rows(off, "s") else 0
st = attr(ro, "stop")
print("  (L1c) closed Go Runner  OFF set=%s  ON stop=%r  callers judged %d" % (attr(rf, "set"), st, n_c))
if attr(rf, "set") == "exact" and st == "exact: every caller of T.RunIt in the indexed tree; call lines listed." and n_c == 3 and rows(on, "s") == rows(off, "s"):
    ok("(L1c) the closed Go Runner: set=exact over 3 judged callers, stop= printed, rows unchanged")
else:
    no("(L1c) the closed Go Runner: OFF set=%s, stop=%r, callers judged %d (want exact, the stop clause, 3)" % (attr(rf, "set"), st, n_c))

# ── (L2) premise arm: never on a floor, a cut or a name-only answer ─────────────────────────────────────────────────────────────
notexact = 0; printed = 0
for i, (label, files, name) in enumerate(ADV):
    repo = fixture("adv-%02d" % i, files)
    on, off = three(repo, ["--callers=" + name], "adv " + label)
    s = attr(root_open(off), "set"); st = attr(root_open(on), "stop")
    print("  (L2) %-50s OFF set=%-6s why=%-14s ON stop=%s" % (label[:50], s, attr(root_open(off), "why"), "PRINTED" if st else "-"))
    if s != "exact": notexact += 1
    if st: printed += 1; no("(L2) %s: stop= printed on a %s answer" % (label, s))
    elif on != off: no("(L2) %s: a non-stop answer moved under ON" % label)
cut = os.path.join(WORK, "pos-C")
on, off = three(cut, ["--callers=pos_target", "--limit=1"], "callers --limit=1")
print("  (L2) --limit=1 window                                   OFF set=%-6s ON stop=%s" % (attr(root_open(off), "set"), attr(root_open(on), "stop") or "-"))
notexact += attr(root_open(off), "set") != "exact"
if attr(root_open(on), "stop"): no("(L2) a --limit window printed stop="); printed += 1
print("  (L2) non-exact answers seen %d of %d, stop printed on %d" % (notexact, len(ADV) + 1, printed))
if notexact == 0: no("(L2) premise: no non-exact callers answer seen (vacuous arm)")
elif printed == 0: ok("(L2) no stop= on %d floor / cut / name-only callers answers" % notexact)

# ── (L3) defs verb ─────────────────────────────────────────────────────────────────────────────────────────────────────────────
drepo = fixture("defs", {"lib.c": "int only_def(int x)\n{\n    return x;\n}\n", "a.c": "int use_a(void)\n{\n    return only_def(1);\n}\n",
                          "two.cpp": "struct A {\n    int twin2();\n};\nstruct B {\n    int twin2();\n};\nint A::twin2()\n{\n    return 0;\n}\nint B::twin2()\n{\n    return 1;\n}\n"})
on, off = three(drepo, ["--defs=only_def"], "defs only_def")
st = attr(root_open(on), "stop")
print("  (L3) --defs=only_def ON stop=%r bytes %d -> %d" % (st, len(off), len(on)))
(ok if st == "exact: every definition of only_def in the indexed tree, with its lines. Nothing more to find." and rows(on, "d") == rows(off, "d") else no)("(L3) an exact defs answer is a stop page, rows unchanged")
on, off = three(drepo, ["--defs=twin2", "--limit=1"], "defs --limit=1")
ns = re.findall(r'<name [^>]*set="([a-z]+)"', off)
print("  (L3) --defs=twin2 --limit=1 OFF name set=%s ON stop=%s" % (ns, attr(root_open(on), "stop") or "-"))
if not ns or all(x == "exact" for x in ns): no("(L3) premise: the --limit=1 defs answer is not a floor (%s)" % ns)
elif attr(root_open(on), "stop") or on != off: no("(L3) a cut defs answer moved / printed stop=")
else: ok("(L3) a cut defs answer (set=floor) is served as before")

# ── (L4) grep verb ─────────────────────────────────────────────────────────────────────────────────────────────────────────────
grepo = fixture("grep", {"a.c": "const char *m = \"stopword-literal-xyz\";\nint f(void)\n{\n    return 1;\n}\n", "b.c": "const char *n = \"stopword-literal-xyz again\";\n"})
on, off = three(grepo, ["--grep=stopword-literal-xyz"], "grep literal")
ro = root_open(on); st = attr(ro, "stop")
print("  (L4) --grep literal OFF set=%s complete=%s ON stop=%r next=%r" % (attr(root_open(off), "set"), attr(root_open(off), "complete"), st, attr(ro, "next")))
if attr(root_open(off), "set") != "exact": no("(L4) premise: the literal scan is not set=exact")
else:
    # orch 12-01: the grep stop page drops only a next= that continues the scan; one naming another verb (--uses=, --at=, the
    # honest-lex --regex= reading of a regex-shaped literal) stays
    onx, offx = attr(ro, "next"), attr(root_open(off), "next")
    keep = offx is not None and not offx.startswith("--grep=")
    print("  (L4) OFF next=%r -> ON next=%r (cross-verb, kept: %s)" % (offx, onx, keep))
    if offx is None: no("(L4) premise: the OFF literal answer prints no next= (the keep rule is untested)")
    (ok if st == "complete: every occurrence in the indexed tree." and onx == (offx if keep else None) and rows(on, "hit") == rows(off, "hit") else no)("(L4) an exact grep answer is a stop page, a cross-verb next= kept, hits unchanged")
for argv, what in ((["--regex=stopword-literal-x.z"], "regex"), (["--grep=stopword-literal-xyz", "--limit=1"], "--limit=1")):
    on, off = three(grepo, argv, "grep " + what)
    s = attr(root_open(off), "set")
    print("  (L4) --grep %s OFF set=%s ON stop=%s" % (what, s, attr(root_open(on), "stop") or "-"))
    if s == "exact": no("(L4) premise: the %s scan is set=exact" % what)
    elif attr(root_open(on), "stop") or on != off: no("(L4) a %s grep answer printed stop= / moved" % what)
    else: ok("(L4) a %s grep answer (set=%s) is served as before" % (what, s))

# ── (L5) --for: routed where-defined, the tiny lookup form, and a tiny floor ───────────────────────────────────────────────────
trepo = fixture("tiny", {"src/util.ts": "export function uniqueLookupFn(a: number): number {\n  return a + 1;\n}\n",
                         "src/app.ts": "import { uniqueLookupFn } from './util';\n\nexport function run(): number {\n  return uniqueLookupFn(2);\n}\n"})
q = "Where is `uniqueLookupFn` defined?"
on, off = three(trepo, ["--for=" + q], "for routed where-defined")
ro = root_open(on); st = attr(ro, "stop")
print("  (L5) routed: root <%s> ON stop=%r route=%s" % (ro[1:ro.find(" ")], st, bool(re.search(r"<route [^>]*next=", on))))
(ok if st and "uniqueLookupFn" in st and re.search(r"<route [^>]*next=", on) else no)("(L5) a routed exact where-defined answer is a stop page, <route next=> kept")
on, off = three(trepo, ["--for=" + q, "--no-verb-route"], "for tiny where-defined")
ro = root_open(on); rf = root_open(off); st = attr(ro, "stop")
print("  (L5) tiny: OFF shape=%s grade=%s ON stop=%r bytes %d -> %d" % (attr(rf, "shape"), attr(rf, "grade"), st, len(off), len(on)))
sig_on = re.search(r"<sigs [^>]*><!\[CDATA\[(.*?)\]\]>", on, re.S); sig_off = re.search(r"<sigs [^>]*><!\[CDATA\[(.*?)\]\]>", off, re.S)
if attr(rf, "shape") != "tiny" or attr(rf, "grade") != "exact": no("(L5) premise: the OFF page is not an exact tiny where-defined page")
else:
    left = [w for w in ("<act ", "<more ", "<qs ", " confidence=") if w in on]
    (ok if st and "uniqueLookupFn" in st and not left and sig_on and sig_off and sig_on.group(1) == sig_off.group(1) else no)(
        "(L5) the tiny lookup form: stop=, sigs lines unchanged, none of %s left (%s)" % (("<act", "<more", "<qs", "confidence="), left))
frepo = fixture("tinyfloor", {"src/a.ts": "export function twinLookup(a: number): number {\n  return a;\n}\n",
                              **{"src/n%02d.ts" % i: "export function twinLookup(a: number): number {\n  return a + %d;\n}\n" % i for i in range(20)}})
on, off = three(frepo, ["--for=Where is `twinLookup` defined?", "--no-verb-route"], "for tiny floor")
rf = root_open(off)
print("  (L5) tiny floor: OFF shape=%s grade=%s ON stop=%s" % (attr(rf, "shape"), attr(rf, "grade"), attr(root_open(on), "stop") or "-"))
if attr(rf, "grade") in (None, "exact"): no("(L5) premise: the 21-definition tiny page is not a floor (grade=%s shape=%s)" % (attr(rf, "grade"), attr(rf, "shape")))
elif attr(root_open(on), "stop") or on != off: no("(L5) a floor where-defined page printed stop= / moved")
else: ok("(L5) a floor where-defined page (grade=%s) is served as before" % attr(rf, "grade"))
# (L5q) CodeRabbit #984: a qualified selector is graded as qualified — `Alpha.runIt` is not defined by the one row `Beta.runIt`, so the
# page never says stop= naming it (red on 49b3af707: stop="exact: every definition of Alpha.runIt …" over a Beta.runIt row). Control:
# `Beta.runIt` itself is still a stop page (the arm counts both sides and FAILs on a missing premise).
qrepo = fixture("tinyqual", {"src/beta.ts": "export class Beta {\n  runIt(a: number): number {\n    return a + 1;\n  }\n}\n",
                             "src/app.ts": "import { Beta } from './beta';\n\nexport function go(): number {\n  return new Beta().runIt(2);\n}\n"})
qual_seen = 0; qual_bad = 0
for argv in ([], ["--no-verb-route"]):
    on, _ = three(qrepo, ["--for=Where is `Beta.runIt` defined?"] + argv, "for qualified control " + " ".join(argv))
    ctl = attr(root_open(on), "stop")
    on, _ = three(qrepo, ["--for=Where is `Alpha.runIt` defined?"] + argv, "for qualified other owner " + " ".join(argv))
    ro = root_open(on); st = attr(ro, "stop")
    print("  (L5q) %-16s control Beta.runIt stop=%s | Alpha.runIt stop=%r grade=%s shape=%s" % (" ".join(argv) or "default", bool(ctl), st, attr(ro, "grade"), attr(ro, "shape")))
    if not ctl or "Beta.runIt" not in ctl: no("(L5q) premise: the Beta.runIt control is not a stop page (%s)" % " ".join(argv)); continue
    qual_seen += 1
    if st and "Alpha.runIt" in st: qual_bad += 1; no("(L5q) %s: stop= names Alpha.runIt over a Beta.runIt row" % (" ".join(argv) or "default"))
    elif attr(ro, "grade") == "exact" and "Alpha.runIt" not in on.split("<sigs", 1)[-1]: qual_bad += 1; no("(L5q) Alpha.runIt graded exact over Beta.runIt rows")
if qual_seen == 0: no("(L5q) premise: no qualified pair compared")
elif qual_bad == 0: ok("(L5q) a qualified selector's stop= is never served over another owner's rows (%d postures)" % qual_seen)

# ── (L0) the switch ────────────────────────────────────────────────────────────────────────────────────────────────────────────
print("  (L0) calls compared %d, ON != OFF on %d" % tuple(off_identity))
if off_identity[1] == 0: no("(L0) the switch changes nothing")
else: ok("(L0) RIPWIRE_LOOKUP_STOP=0 == --lookup-stop=off on every call; ON differs on %d" % off_identity[1])
crepo = os.path.join(WORK, "pos-C")
env_off_flag_on = subprocess.run([BIN, crepo, "--no-cache", "--callers=pos_target", "--lookup-stop=on"], cwd=crepo, capture_output=True,
                                 env={**{k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}, "HOME": os.path.join(WORK, "home"),
                                      "TMPDIR": os.path.join(WORK, "tmp") + "/", "RIPWIRE_LOOKUP_STOP": "0"}).stdout.decode()
on = run_ok(crepo, ["--callers=pos_target"])
(ok if env_off_flag_on == on else no)("(L0) flag over env: RIPWIRE_LOOKUP_STOP=0 with --lookup-stop=on serves the ON page")
for argv, what in ((["--callers=pos_target", "--lookup-stop=maybe"], "a bad value"), (["--lookup-stop=off"], "no verb"), (["--callees=pos_target", "--lookup-stop=off"], "--callees")):
    rc, out, err = run(crepo, argv)
    (ok if rc == 1 and not out and "lookup-stop" in err else no)("(L0) --lookup-stop refused on %s (rc=%d)" % (what, rc))

# ── (L6) INVARIANTS I6 ─────────────────────────────────────────────────────────────────────────────────────────────────────────
for spelled in ("--lookup-stop=off", "--lookup-stop=on"):
    a = run_ok(crepo, ["--callers=pos_target", "--limit=1", spelled])
    nx = attr(root_open(a), "next")
    print("  (L6) %s: next=%r" % (spelled, nx))
    if not nx: no("(L6) premise: the --limit=1 callers page printed no next=")
    elif spelled not in nx: no("(L6) %s does not ride the callers next=" % spelled)
    else: ok("(L6) %s rides the cut callers page's next=" % spelled)
a = run_ok(crepo, ["--callers=pos_target", "--limit=1"])
(no if "--lookup-stop" in (attr(root_open(a), "next") or "") else ok)("(L6) unspelled: next= carries no --lookup-stop")

# ── (L7) --legend=full ─────────────────────────────────────────────────────────────────────────────────────────────────────────
def names(tag): return set(re.findall(r' ([\w-]+)="', tag)) - {"schema"}   # the compact posture adds schema= only
for argv in (["--callers=pos_target"], ["--defs=pos_target"]):
    d = run_ok(crepo, argv); f = run_ok(crepo, argv + ["--legend=full"]); fo = run_ok(crepo, argv + ["--legend=full", "--lookup-stop=off"])
    if not attr(root_open(d), "stop"): no("(L7) premise: %s default is not a stop page" % argv[0])
    elif names(root_open(f)) != names(root_open(d)) or attr(root_open(f), "stop") != attr(root_open(d), "stop"):
        no("(L7) %s --legend=full root attributes / stop= differ from the default's: %s" % (argv[0], root_open(f)[:200]))
    elif "stop=: the set is exact" not in f[:f.find(root_open(f))]: no("(L7) %s --legend=full legend has no stop= reading" % argv[0])
    elif attr(root_open(fo), "stop"): no("(L7) %s --legend=full --lookup-stop=off still carries stop=" % argv[0])
    else: ok("(L7) %s --legend=full serves the same stop page, its legend reads stop=; off has none" % argv[0])
sys.exit(bad[0])
PY
[ "$fail" = 0 ] && echo "lookupstopcheck: PASS" || echo "lookupstopcheck: FAIL"
exit $fail

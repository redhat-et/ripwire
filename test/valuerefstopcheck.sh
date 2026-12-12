#!/usr/bin/env bash
# valuerefstopcheck.sh — VALUE-REF-STOP (#1027, the honesty stage; src/valuerefs.h valueRefCutBack / valueRefCutForward,
# src/lookupstop.h impactValueCutClause): a call-graph walk that stops at a function USED AS A VALUE says so, and never claims
# coverage past it. Issue #1027 (Go): Tree.Call runs setlk through `operations[m](…)`; setlk reaches overlap; --impact=overlap
# printed stop="covered: every function that reaches overlap … nothing further to search" and --exercises on the test stopped at
# Tree.Call in silence. No call edge is added here (the recall stage is separate): the answers name the cut.
# COMMON_RULES GATE-CONTRACT items 1, 2, 7, 10. Every positive arm is NEW: red on a binary without the cut (1a12b711e).
# ARMS
#   (V1)  --impact, one fixture per language (Go: the issue's own; Python: a dict of callables; C: a function-pointer table): of= is
#         reached through a function stored in a table -> root cut_at_value_ref="<that function>", stop="cut at a value use: … Continue
#         at --callers=<it> …", counts_floor="1", and no "covered:" claim anywhere; the legend defines cut_at_value_ref= (compact and
#         full postures); --json carries "cut_at_value_ref". Premise: the reached function's --callers answer carries value_refs=
#         (the same data), FAIL when it does not.
#   (V2)  of= ITSELF used as a value (C: reg( val_tgt )): cut_at_value_ref="val_tgt" and the cut stop=.
#   (V3)  --exercises on each fixture's test: the walk reaches a symbol that holds or calls through the table -> cut_at_value_ref=
#         on the root and its legend clause.
#   (V4)  NEGATIVE CONTROL: the same three fixtures with the table replaced by a direct call -> no cut_at_value_ref= /
#         value_ref_cuts= anywhere, --impact keeps stop="covered: every function that reaches …", and --exercises carries no cut.
#   (V5)  value_ref_cuts=N rides only when N > 1 (a fixture with two stored functions in the reach: N = 2).
#   (V6)  --exercises: the walk reaches run(), which calls through a struct field (`o->fn( x )`) that another production file
#         initializes with cb (`{ .fn = cb }`), outside the walk -> cut_at_value_ref="run" (CR #1030)         [FAILs on 8d478dc8b]
#   (V7)  --exercises=test/test_a.c reaches setup_h() in ANOTHER test file, which passes cb_h as a value -> cut_at_value_ref=
#         "setup_h" (CR #1030: the walk mask dropped reached test-path symbols)                                [FAILs on 8d478dc8b]
#   (P)   PREMISE: positive and negative answers counted; FAIL on zero of either.
#   (Z)   SELF-TEST: the checks run over mutated copies of real answers (cut attribute dropped; stop= turned back into the
#         covered claim; a cut added to a negative answer; the legend clause dropped; the exercises cut renamed to another
#         nonempty name) and each must FAIL — every arm bites.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "valuerefstopcheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "valuerefstopcheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "valuerefstopcheck: BIN=$BIN"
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

def run(repo, argv):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    p = subprocess.run([BIN, repo, "--no-cache"] + list(argv), cwd=repo, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    if p.returncode != 0: no("%s: exit %d (stderr %s)" % (" ".join(argv), p.returncode, p.stderr.decode("utf8", "replace")[:200]))
    return p.stdout.decode("utf8", "replace")

def body(a): return re.sub(r"<!--.*?-->", "", a, flags=re.S)
def legend(a): return "".join(re.findall(r"<!--.*?-->", a, flags=re.S))
def root_open(a):
    m = re.search(r"<[a-z][\w-]*\b[^>]*>", body(a))
    return m.group(0) if m else ""
def attr(tag, name):
    m = re.search(r' %s="([^"]*)"' % name, tag)
    return m.group(1) if m else None
def wellformed(label, a):
    x = subprocess.run(["xmllint", "--noout", "-"], input=a.encode(), capture_output=True)
    return x.returncode == 0

# ── the checks, as functions of an answer (the self-test (Z) feeds them mutated answers) ────────────────────────────────────────
def check_impact_cut(a, cut):
    """errors of an --impact answer that must name the cut at `cut`"""
    e, r = [], root_open(a)
    if attr(r, "cut_at_value_ref") != cut: e.append("cut_at_value_ref=%r, want %r" % (attr(r, "cut_at_value_ref"), cut))
    st = attr(r, "stop") or ""
    want = "cut at a value use: %s is used as a value (stored or passed), so a caller through it is not in this radius. Continue at --callers=%s (its vr rows, called_by=)." % (cut, cut)
    if st != want: e.append("stop=%r" % st)
    if "covered:" in body(a) or "covered to d=" in body(a): e.append("a coverage claim rides the answer")
    if attr(r, "counts_floor") != "1": e.append("counts_floor= missing")
    if "cut_at_value_ref=F:" not in legend(a): e.append("the legend does not define cut_at_value_ref=")
    if not wellformed("", a): e.append("not well formed")
    return e

def check_exercises_cut(a, cut):
    e, r = [], root_open(a)
    if attr(r, "cut_at_value_ref") != cut: e.append("cut_at_value_ref=%r, want %r" % (attr(r, "cut_at_value_ref"), cut))
    if "cut_at_value_ref=F:" not in legend(a): e.append("the legend does not define cut_at_value_ref=")
    if not wellformed("", a): e.append("not well formed")
    return e

def check_no_cut(a, covered_of=None):
    e = []
    if "cut_at_value_ref" in a or "value_ref_cuts" in a: e.append("a cut attribute or its reading rides")
    if covered_of is not None:
        st = attr(root_open(a), "stop") or ""
        if not st.startswith("covered: every function that reaches %s in the indexed call graph is listed" % covered_of): e.append("stop=%r" % st)
    return e

seen = dict(pos=0, neg=0, premise=0)
samples = {}

# ── fixtures: a table-dispatched chain per language, and its direct-call twin (the negative control) ──────────────────────────
GO_LOCK = '''package lock

import "context"

type Params struct{ Start, End int }
type Result struct{ OK bool }
type Tree struct{ recs []*lockRec }

type lockRec struct{ start, end int }

func (r *lockRec) conflicts(p Params) bool {
	return overlap(r.start, r.end, p.Start, p.End)
}

func overlap(a, b, c, d int) bool { return a < d && c < b }

func setlk(ctx context.Context, t *Tree, p Params) (Result, error) {
	for _, r := range t.recs {
		if r.conflicts(p) {
			return Result{}, nil
		}
	}
	t.recs = append(t.recs, &lockRec{p.Start, p.End})
	return Result{OK: true}, nil
}
'''
GO_TABLE = GO_LOCK + '''
var operations = map[string]func(ctx context.Context, t *Tree, p Params) (Result, error){
	"setlk": setlk,
}

func (t *Tree) Call(ctx context.Context, m string, p Params) (Result, error) {
	return operations[m](ctx, t, p)
}
'''
GO_DIRECT = GO_LOCK + '''
func (t *Tree) Call(ctx context.Context, m string, p Params) (Result, error) {
	return setlk(ctx, t, p)
}
'''
GO_TEST = '''package lock

import (
	"context"
	"testing"
)

func TestCall(t *testing.T) {
	tr := &Tree{}
	if _, err := tr.Call(context.Background(), "setlk", Params{1, 2}); err != nil {
		t.Fatal(err)
	}
}
'''
PY_BASE = '''def overlap_py(a, b):
    return a < b


def setlk_py(x):
    return overlap_py(x, 1)
'''
PY_TABLE = PY_BASE + '''

OPS = {"setlk": setlk_py}


def call_py(m, x):
    return OPS[m](x)
'''
PY_DIRECT = PY_BASE + '''

def call_py(m, x):
    return setlk_py(x)
'''
PY_TEST = '''from pkg.ops import call_py


def test_call():
    assert call_py("setlk", 0)
'''
C_BASE = '''static int overlap_c(int a, int b)
{
    return a < b;
}

int setlk_c(int x)
{
    return overlap_c(x, 1);
}
'''
C_TABLE = C_BASE + '''
typedef int (*op_fn)(int);
static op_fn ops[] = { setlk_c };

int call_c(int i, int x)
{
    return ops[i](x);
}
'''
C_DIRECT = C_BASE + '''
int call_c(int i, int x)
{
    return setlk_c(x + i);
}
'''
C_TEST = '''int call_c(int i, int x);

int test_call_c(void)
{
    return call_c(0, 0);
}
'''
LANGS = [
 # lang, table files, direct files, of=, the stored function, the test file, the symbol --exercises stops at
 ("Go", {"go.mod": "module example.com/fx\n\ngo 1.21\n", "lock/lock.go": GO_TABLE, "lock/lock_test.go": GO_TEST},
        {"go.mod": "module example.com/fx\n\ngo 1.21\n", "lock/lock.go": GO_DIRECT, "lock/lock_test.go": GO_TEST},
        "overlap", "setlk", "lock/lock_test.go", "operations"),
 ("Python", {"pkg/__init__.py": "", "pkg/ops.py": PY_TABLE, "tests/test_ops.py": PY_TEST},
            {"pkg/__init__.py": "", "pkg/ops.py": PY_DIRECT, "tests/test_ops.py": PY_TEST},
            "overlap_py", "setlk_py", "tests/test_ops.py", "call_py"),
 ("C", {"ops.c": C_TABLE, "test/test_ops.c": C_TEST}, {"ops.c": C_DIRECT, "test/test_ops.c": C_TEST},
       "overlap_c", "setlk_c", "test/test_ops.c", "call_c"),
]

for lang, table, direct, of, stored, test, ex_cut in LANGS:
    # (V1) --impact through the table
    r = fixture("table-" + lang, table)
    cl = run(r, ["--callers=" + stored, "--legend=compact"])
    if attr(root_open(cl), "value_refs") not in (None, "0"):
        seen["premise"] += 1; ok("(V1) %s premise: --callers=%s carries value_refs=%s" % (lang, stored, attr(root_open(cl), "value_refs")))
    else:
        no("(V1) %s premise lost: --callers=%s has no value_refs= (the fixture no longer stores it as a value): %s" % (lang, stored, root_open(cl)[:300]))
    for posture in ("compact", "full"):
        a = run(r, ["--impact=" + of, "--legend=" + posture])
        e = check_impact_cut(a, stored)
        if e: no("(V1) %s --impact=%s (%s): %s | root %s" % (lang, of, posture, "; ".join(e), root_open(a)[:400]))
        else:
            seen["pos"] += 1; ok("(V1) %s --impact=%s (%s): cut_at_value_ref=%s, stop names the cut" % (lang, of, posture, stored))
        samples.setdefault("impact", (a, stored))
    j = run(r, ["--impact=" + of, "--json"])
    try:
        jr = json.loads(j)
        if jr.get("cut_at_value_ref") == stored: seen["pos"] += 1; ok("(V1) %s --json: \"cut_at_value_ref\":\"%s\"" % (lang, stored))
        else: no("(V1) %s --json: cut_at_value_ref=%r" % (lang, jr.get("cut_at_value_ref")))
    except ValueError as x:
        no("(V1) %s --json: not JSON (%s)" % (lang, x))
    # (V3) --exercises on the test
    a = run(r, ["--exercises=" + test, "--legend=compact"])
    got = attr(root_open(a), "cut_at_value_ref")
    e = check_exercises_cut(a, ex_cut)   # CR #1030: an expected name per fixture (it was compared with itself for Python and C)
    if got is None or e: no("(V3) %s --exercises=%s: %s | root %s" % (lang, test, "; ".join(e) or "no cut_at_value_ref=", root_open(a)[:400]))
    else:
        seen["pos"] += 1; ok("(V3) %s --exercises=%s: cut_at_value_ref=%s" % (lang, test, got))
        samples.setdefault("exercises", (a, got))
    # (V4) the negative control: the direct-call twin
    r = fixture("direct-" + lang, direct)
    a = run(r, ["--impact=" + of, "--legend=compact"])
    e = check_no_cut(a, covered_of=of)
    if e: no("(V4) %s direct --impact=%s: %s | root %s" % (lang, of, "; ".join(e), root_open(a)[:300]))
    else:
        seen["neg"] += 1; ok("(V4) %s direct --impact=%s: no cut, stop=\"covered: …\" unchanged" % (lang, of))
        samples.setdefault("negative", (a, of))
    a = run(r, ["--exercises=" + test, "--legend=compact"])
    e = check_no_cut(a)
    if e or "<exercises " not in a: no("(V4) %s direct --exercises=%s: %s" % (lang, test, "; ".join(e) or "no answer"))
    else: seen["neg"] += 1; ok("(V4) %s direct --exercises=%s: no cut" % (lang, test))

# (V2) of= itself used as a value
r = fixture("self-value", {"lib.c": "int val_tgt(int x)\n{\n    return x + 1;\n}\n", "a.c": "int val_tgt(int x);\nint use_a(void)\n{\n    return val_tgt(1);\n}\n",
                           "tab.c": "int val_tgt(int x);\nvoid reg(int (*f)(int));\nvoid setup(void)\n{\n    reg(val_tgt);\n}\n"})
a = run(r, ["--impact=val_tgt", "--legend=compact"])
e = check_impact_cut(a, "val_tgt")
if e: no("(V2) of= used as a value: %s | root %s" % ("; ".join(e), root_open(a)[:400]))
else: seen["pos"] += 1; ok("(V2) of= used as a value: cut_at_value_ref=val_tgt and the cut stop=")

# (V5) two stored functions in the reach -> value_ref_cuts="2", the nearest named
r = fixture("two-cuts", {"ops.c": C_BASE + "\nint far_c(int x)\n{\n    return setlk_c(x);\n}\n"
                                   "typedef int (*op_fn)(int);\nstatic op_fn ops[] = { setlk_c, far_c };\n"})
a = run(r, ["--impact=overlap_c", "--legend=compact"])
ro = root_open(a)
if attr(ro, "value_ref_cuts") == "2" and attr(ro, "cut_at_value_ref") == "setlk_c": seen["pos"] += 1; ok("(V5) two cuts: value_ref_cuts=2, the nearest (setlk_c, d=1) named")
else: no("(V5) two cuts: root %s" % ro[:400])
a = run(fixture("one-cut", {"ops.c": C_TABLE}), ["--impact=overlap_c", "--legend=compact"])
if attr(root_open(a), "value_ref_cuts") is None and attr(root_open(a), "cut_at_value_ref") == "setlk_c": ok("(V5) one cut: no value_ref_cuts=")
else: no("(V5) one cut: root %s" % root_open(a)[:400])

# (V6) a call through a struct field whose stored function lies outside the walk (CR #1030)
SLOT = {"ops.h": "struct ops { int (*fn)(int); };\nint run(struct ops *o, int x);\nextern struct ops the_ops;\n",
        "run.c": "#include \"ops.h\"\nint run(struct ops *o, int x)\n{\n    return o->fn(x);\n}\n",
        "init.c": "#include \"ops.h\"\nstatic int cb(int x)\n{\n    return x + 1;\n}\nstruct ops the_ops = { .fn = cb };\n",
        "test/test_run.c": "#include \"../ops.h\"\nint test_run(void)\n{\n    return run(&the_ops, 1);\n}\n"}
a = run(fixture("slot-cut", SLOT), ["--exercises=test/test_run.c", "--legend=compact"])
e = check_exercises_cut(a, "run")
if e: no("(V6) slot call: %s | root %s" % ("; ".join(e), root_open(a)[:400]))
else: seen["pos"] += 1; ok("(V6) slot call: --exercises=test/test_run.c names cut_at_value_ref=run (o->fn may hold cb, outside the walk)")

# (V7) a reached helper in another test file hands on a function value (CR #1030)
HELPER = {"src/lib.c": "int cb_h(int x)\n{\n    return x * 2;\n}\nvoid reg_h(int (*f)(int))\n{\n    (void)f;\n}\n",
          "test/helpers.c": "int cb_h(int x);\nvoid reg_h(int (*f)(int));\nvoid setup_h(void)\n{\n    reg_h(cb_h);\n}\n",
          "test/test_a.c": "void setup_h(void);\nint test_a(void)\n{\n    setup_h();\n    return 0;\n}\n"}
a = run(fixture("helper-cut", HELPER), ["--exercises=test/test_a.c", "--legend=compact"])
e = check_exercises_cut(a, "setup_h")
if e: no("(V7) test helper: %s | root %s" % ("; ".join(e), root_open(a)[:400]))
else: seen["pos"] += 1; ok("(V7) test helper: --exercises=test/test_a.c names cut_at_value_ref=setup_h (it passes cb_h)")

# (P) premise
for k in ("pos", "neg", "premise"):
    if seen[k] == 0: no("(P) %s answers checked: 0 (vacuous)" % k)
ok("(P) checked: %d positive, %d negative, %d premise" % (seen["pos"], seen["neg"], seen["premise"])) if all(seen.values()) else None

# (Z) self-test: each check must FAIL on a mutated copy of a real answer
if {"impact", "exercises", "negative"} <= set(samples):
    a, cut = samples["impact"]
    mut = {
     "impact: cut attribute dropped": (check_impact_cut, re.sub(r' cut_at_value_ref="[^"]*"', "", a), cut),
     "impact: stop= turned back into the covered claim": (check_impact_cut, re.sub(r' stop="[^"]*"', ' stop="covered: every function that reaches x in the indexed call graph is listed, with its file. Read a listed file for a body; nothing further to search."', a), cut),
     "impact: legend clause dropped": (check_impact_cut, a.replace("cut_at_value_ref=F:", "x="), cut),
    }
    xa, xcut = samples["exercises"]
    mut["exercises: cut attribute dropped"] = (check_exercises_cut, re.sub(r' cut_at_value_ref="[^"]*"', "", xa), xcut)
    mut["exercises: cut renamed"] = (check_exercises_cut, re.sub(r' cut_at_value_ref="[^"]*"', ' cut_at_value_ref="unrelated_name"', xa), xcut)
    na, nof = samples["negative"]
    mut["negative: a cut added"] = (lambda d, o: check_no_cut(d, covered_of=o), na.replace("<impact ", '<impact cut_at_value_ref="x" ', 1), nof)
    for label, (fn, doc, arg) in mut.items():
        if fn(doc, arg): ok("(Z) self-test bites: %s" % label)
        else: no("(Z) self-test: the check passed a mutant (%s)" % label)
else:
    no("(Z) self-test: no sample answers to mutate (the positive or negative arms produced none)")

sys.exit(1 if bad[0] else 0)
PY
if [ "$fail" -ne 0 ]; then echo "valuerefstopcheck: FAIL"; exit 1; fi
echo "valuerefstopcheck: PASS"

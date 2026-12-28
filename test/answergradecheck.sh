#!/usr/bin/env bash
# answergradecheck.sh — ANSWER-GRADE (src/answergrade.h, report-only) + CLASS-SIGNAL (src/questionclass.h): the set= grade on a
# --for answer's callers hop and definitions blocks, and class="where-defined" on its root. Design of record: FABLE-NEXT-SET
# P0-3 RESULT.md §2 (rules C1-C8, D1-D4, gate §2.6) and P0-4b (one positive class). COMMON_RULES GATE-CONTRACT items 1, 7.
# ARMS (every arm is NEW: red on a binary without the grade — it refuses --answer-grade= as an unknown flag)
#   (A0)  OFF arm: RIPWIRE_ANSWER_GRADE=0 and --answer-grade=off are byte-identical to each other on every fixture; ON minus the
#         grade's attributes (set= why= unproven= on <callers>/<sigs>/<reexports>, class= answer= grade= on the root) and its two legend
#         clauses is byte-identical to OFF; and ON != OFF on the fixture set (FAIL when the switch changes nothing: a dead switch).
#         FLAG OVER ENV both ways: RIPWIRE_ANSWER_GRADE=0 --answer-grade=on is ON; the flag refused off --for and on a bad value.
#   (A1)  premise + positives: one uniquely named function with 2 direct callers per language (C, C++, Go, Python, TS, Rust) prints
#         <callers … set="exact">; the count of exact blocks seen is printed per language and the arm FAILs on zero
#   (A2)  adversarial: every wrong-exact shape (callbacks, token paste, macro bodies, virtual/interface/trait dispatch, unresolved
#         bases, decorators, hooks through self, name-keyed lookups, config strings, fixture parameters, re-exports under a second
#         name, namesakes, cut, zero, unindexed hits) prints set="floor" or "ranked" — never exact; the count seen is printed and the
#         arm FAILs on zero; each one's expected why= kind is checked where the rule is specific
#   (A2c) GO-DISPATCH: A2's Go interface shape is an OPEN Runner (it embeds fmt.Stringer); its CLOSED twin is a proven dispatch
#         edge and grades exact (3 callers judged, FAIL on fewer); (G1c) the same through the callers verb
#   (A3)  the external-qualifier namesake (Go `uniseg.StringWidth(` beside an in-tree StringWidth) stays exact
#   (A4)  definitions: the name-exact <sigs> head of a unique name is exact; two definitions print floor why=defs:2
#   (A5)  CLASS-SIGNAL: where-defined questions print class="where-defined" (and answer="defs" grade= when a definitions block is
#         graded); multi-hop, error-message and bare-key questions print NO class attribute (who-calls: G0) (premise: both counts > 0)
#   (A6)  legend: an answer carrying set= carries the set= clause once; one carrying class= the class clause once; OFF neither
#   (A7)  well formed (xmllint) on every ON answer
#   (A8)  CodeRabbit #866 round 2 (each red on the 8561c80bc binary): a Go raw string holding a line `"example.net/q"` is no
#         import (a `q.Foo()` on a local receiver stays unproven, floor why=declined) while a real `import q "…"` outside the module
#         still waives it (exact); a name in more than 64 hit files is classified in none of them (why=unscanned:N, N its hits,
#         no other closure kind); C2 counts only the definitions OUTSIDE the target group (A::twin beside B::twin: defs:1);
#         `which <25 x é> runs` is 26 characters, inside the frozen rule's .{0,40} (no class); the --for file page refuses an
#         explicit --answer-grade=on; a spelled --answer-grade=off rides the page's next= continuation
#   (A9)  CodeRabbit #866 round 3 (each red on the f2015f8cc binary): a Go block comment holding `import q "…"` is no import (floor
#         why=declined); every why= lists its kinds in one fixed order; RIPWIRE_ANSWER_GRADE=off is off; an explicit
#         --answer-grade=on with --format=candidates is refused (--json already refused the flag); the routed answer's fallback next= carries a spelled
#         --answer-grade=off; the where-does word limit counts U+00A0 as whitespace (Python's str.split()). A0's identity no
#         longer normalizes budget_bytes= (the cap never moves)
#   (A10) CodeRabbit #954 (each red on the 4df3479a3 binary): one `##` paste on a line of two is one name-key site (name-key:1, not 2);
#         a Python parameter that shadows the file's `import external as q` earns `q.leaf()` no import credit (floor why=declined; the
#         unshadowed twin stays exact); --signatures-only --token-budget=B serves the grade only while est_tokens= <= B; the grade's
#         <reexports> bytes stay out of the root's est_tokens= (the fitter prices that held block whole); a spelled --answer-grade=off
#         does not change a routed answer's fit (its carried page is the env-off answer's, flag aside). A2 also FAILs an adversarial
#         <callers> with no set= (ungraded is not refused), and A4 counts the bodied definitions INSIDE <sigs>, not dup_def( anywhere
#   (A11) CodeRabbit #968 (A11a-c red on the 547f96654 binary): a call after `;` on an import line is judged as a call, not an import
#         binding; `obj.q.leaf()` beside `import external as q` earns no import credit (an attribute is not the module); one value use
#         is value-use:1, not counted by both the callers verb's value rows and the literal scan; a routed answer's grade (its carried
#         page's too) moves no row: the ON answer minus the grade is the env-off answer (A11d, a premise-checked guard, green before)
# S3 GRADE-REACH (0.7.1 terminality chain, STAGE0 §5) — the grade on the tiny page and on the direct / routed verbs:
#   (G1)  callers VERB: --callers=NAME on every positive fixture prints a root set="exact" (count per language, FAIL on zero); on
#         every adversarial fixture it never prints exact (floor, or no set= when the selector is not one function; count seen, FAIL
#         on zero); OFF: --answer-grade=off == RIPWIRE_ANSWER_GRADE=0 == ON minus set=/why=/unproven= and the set= reading; ON != OFF
#   (G2)  ROUTED: "Who calls `NAME`?" (verb-routed) prints <callers … set=> on every positive fixture (premise counts, FAIL on zero)
#   (G3)  defs VERB: a unique name and two definitions both printed are set="exact"; --limit=1 of two is floor why=cut; a name that
#         binds nothing carries no set=; OFF identity as (G1)
#   (G4)  grep VERB: complete= mapped — set="exact" exactly when complete="1" (every grep run), floor why=cut under --limit=1,
#         why=regex on a regex, why=tier:N when comment hits are held back
#   (G5)  TINY page: a where-defined question in backticks about a unique name prints shape="tiny" <sigs … set="exact"> and the root's
#         answer="defs" grade="exact"; a name with 20 definitions never prints exact on a tiny page (premise: the positive count > 0)
#   (G5n) TINY-NS-FULLGRADE: `nope::tinyAnswer` (the leaf exists only as real::tinyAnswer) is never grade="exact", sigs set="exact" or
#         stop= on the tiny, default or whole page; `real::tinyAnswer` grades exact on at least one (premise)
#   (G6)  INVARIANTS I6: on every graded verb call, each paging next= under a spelled --answer-grade=off|on carries it (premise: one seen)
#   (G0)  CLASS who-calls: cue AND subject — a who-calls question whose callers hop bound one function prints class="who-calls"
#         answer="callers" grade=; a who-calls question with no bound subject prints no class (premise: both counts > 0)
#   (A12) audit 1227 F1 (red on the 972c96830 binary): a ZERO reads the unindexed-file scan too. A function whose ONLY caller is in a
#         file over the 4 MB size cap or in a file no grammar reads (.hs) answers --callers count="0" set="floor" with
#         why= holding unindexed:1 (CLI root and the MCP twin find_referencing_symbols); a true zero (no text anywhere else) stays
#         why="zero" exactly (premise: both shapes seen, FAIL on zero judged)
#   (A13) audit 1227 fix round 1, R2 (red on the 656323d33 binary): the scan reads only files that can hold CODE. A name whose only
#         mention is in a lock file, a jest snapshot, a .env, a minified .html, an oversize .json or a tree-sitter .scm query, or inside
#         a hyphenated word of a Lisp file (`fetch-http-handler` for handler), answers --callers why="zero" exactly; the same name called
#         from a .hs file (a programming-language extension no grammar reads) or an oversize .c still floors unindexed:1 (premise: 8 judged)
#   (A14) rev-h1 fxcap + rev-h1b fxtox (fix round 2: A14a/A14b red on the 174d47b4c binary): the files the zero scan reads row in their
#         own crawl class (CrawlSkips::unindexedCode), so the 500-row unsupported cap neither hides them nor caps every answer.
#         A14a: 600 .hs files and the sole .hs caller of r_cap0: --callers why= holds zero and unindexed:1 (the caller is read).
#         A14b: 1200 .txt files and ten .ini files that name nothing (premise: --skipped says the unsupported rows were capped):
#         --callers=dead_fn why="zero" exactly, --safe-delete risk=none-found, --impact carries no unindexed_candidates_capped=.
#         A14c (positive twin, green before and after): 5001 .hs files, more than kMaxUnindexedCodeRows: the scan honestly cannot
#         read them all: --callers why= holds zero and unread, --safe-delete risk=possible-callers, --impact unindexed_candidates_capped="1"
#   (A15) rev-h1 fxr (red on the 656323d33 binary): a name with two definitions (two .c files) and a C++ overload pair, called only from a
#         .hs file, are graded too: --callers set="floor" why= holds zero and unindexed:1; the same shapes named nowhere stay ungraded
#   (A16) G (red on the 656323d33 binary): a zero floored on unindexed sites continues at next="--grep=NAME" (CLI --callers, the MCP twin,
#         --safe-delete), and that grep lists the .hs line; a zero with no unindexed site keeps --callers next="--uses=NAME"
#   (A17) rev-h1b fxy / fxe (fix round 2: A17a and A17b red on the 174d47b4c binary): a caller set WITH indexed callers reads the
#         scan over the crawl's whole unsupported set, as before audit 1227, so a floor it gave never turns exact + stop: a .pyx caller
#         (A17a) and a .hbs template caller (A17b) beside one indexed caller answer --callers set="floor" why=unindexed:1 and no stop=.
#         A ZERO reads code files only, now Cython too: a sole .pyx caller floors zero,unindexed:1 (A17c); a name in a .hbs template only
#         stays why="zero" exactly (A17d, templates stay out of the zero floor). Negative twin: the same indexed caller and no other
#         mention is set="exact" with a stop= (premise: each shape judged, FAIL on zero)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "answergradecheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "answergradecheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "answergradecheck: BIN=$BIN"
unset RIPWIRE_ANSWER_GRADE
python3 -I - "$BIN" "$WORK" "$ROOT" <<'PY'
import os, re, subprocess, sys
sys.path.insert(0, os.path.join(sys.argv[3], "test", "lib")); from ungrade import ungrade   # the ON-minus-grade oracle (A11d)
BIN, WORK = sys.argv[1], sys.argv[2]
fail = [0]
def ok(m): print("  PASS  " + m)
arm_fail = {}
def no(m):
    print("  FAIL  " + m); fail[0] = 1
    k = m[1:m.index(")")] if m.startswith("(") else "?"
    arm_fail[k] = arm_fail.get(k, 0) + 1

def fixture(name, files):
    d = os.path.join(WORK, name)
    for p, t in files.items():
        f = os.path.join(d, p); os.makedirs(os.path.dirname(f), exist_ok=True)
        open(f, "w").write(t)
    return d

def run(repo, task, env_off=False, argv=(), extra_env=None, default_posture=False, unpaged_flag=True, routed=False):
    """the whole answer with its whole legend; default_posture: the shipped CLI page 1 (core legend, default paging, tiny shape);
    unpaged_flag=False leaves --page-bytes=0 out (a budget refuses it); routed: the verb route stays on"""
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    if not default_posture: env["RIPWIRE_NO_CORE_LEGEND"] = "1"
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    if env_off: env["RIPWIRE_ANSWER_GRADE"] = "0"
    if extra_env: env.update(extra_env)
    page = [] if default_posture or not unpaged_flag else ["--page-bytes=0"]
    p = subprocess.run([BIN, repo, "--no-cache"] + ([] if routed else ["--no-verb-route"]) + page + ["--for=" + task] + list(argv), cwd=repo, env=env,
                       capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    return p.returncode, p.stdout.decode("utf8", "replace"), p.stderr.decode("utf8", "replace")

SET_CLAUSES = ("; set=exact: in the indexed tree this block is the whole set", "; set=exact: the whole set in the indexed tree")
def strip(ans):
    """ON minus the grade: the block/root attributes and the legend clauses"""
    a = re.sub(r'(<(?:callers|sigs|reexports)\b[^>]*?) set="[a-z]+"(?: why="[^"]*")?(?: unproven="\d+")?', r"\1", ans)
    a = re.sub(r'(<ctx\b[^>]*?) class="where-defined"(?: answer="defs" grade="[a-z]+")?', r"\1", a)
    a = re.sub(r'(<ctx\b[^>]*?) class="who-calls" answer="callers" grade="[a-z]+"', r"\1", a)
    for full in (r"; set=exact: in the indexed tree this block is the whole set \(.*?\. set=ranked or no set=: a ranked search",
                 r"; set=exact: the whole set in the indexed tree \(.*?\. set=ranked or none: a ranked search",
                 r"; class=where-defined: the question reads as where is X defined \(a cue rule over its words\)\. answer=defs grade=: the definitions block and its set=",
                 r"; class=where-defined: a where-is-X-defined question \(cue rule\)\. answer=defs grade= that block's set=",
                 r"; class=who-calls: the question reads as who calls X \(a cue rule over its words\) and the callers block bound one function\. answer=callers grade=: that block and its set=",
                 r"; class=who-calls: a who-calls-X question \(cue rule\) whose callers block bound one function\. answer=callers grade= that block's set="):
        a = re.sub(full, "", a)
    return a

# the question-subject report (src/questionsubject.h subjectClause) rides a page only while the page has room for it under its
# budget_bytes= cap (bodypointercheck B4 masks it the same way). On a default page 1 near the lookup class cap (7,000 B) the grade's own
# bytes can decide whether it fits: measured on "17 callers (cut)" with a 48-56 char work path (the ubuntu CI shards), the ON page
# sheds subject="many_fn" and the OFF page keeps it, with every row on both. It is a room-dependent report, not a row.
SUBJ_ATTR = re.compile(r' subject(?:_type|_multi)?="[^"]*"')
SUBJ_CLAUSES = [lead + c for lead in ("; ", ". route ") for c in (
    "subject=: what the question asks about, read from its words (a symbol's selector unless subject_type= names another kind); report-only: nothing was routed, ranked or cut by it",
    "subject=: what the question asks about, read from its words (a symbol's selector unless subject_type= names another kind); report-only: the route did not read it",
    "subject_type=literal|file|glob: a quoted text, a file or a name pattern", "subject_multi=1: it asks for every definition")]
def unsubject(a):
    a = SUBJ_ATTR.sub("", a, count=1)
    for c in SUBJ_CLAUSES: a = a.replace(c, "")
    return a

def est(a):
    """est_tokens= prices the page's own bytes, so the grade's bytes move it; budget_bytes= caps the page and never moves"""
    return re.sub(r' est_tokens="\d+"', r' est_tokens="N"', a)   # budget_bytes= is the cap: never normalized, so a moved cap is red

def callers_set(ans):
    m = re.search(r'<callers\b[^>]*>', ans)
    if not m: return None, None
    t = m.group(0); s = re.search(r' set="([a-z]+)"', t); w = re.search(r' why="([^"]*)"', t)
    return (s.group(1) if s else "none"), (w.group(1) if w else "")

# ── fixtures ────────────────────────────────────────────────────────────────────────────────────────────────────────────────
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

# GO-DISPATCH: the CLOSED twin of ADV's open Runner: every element of Runner's method set is in the tree and T implements it, so
# `r.RunIt()` in Through is a proven dispatch edge and the whole caller set {Direct, Direct2, Through} is exact (A2c, G1c)
GO_RUNNER_CLOSED = {"go.mod": "module example.com/fix\n\ngo 1.21\n", "p/p.go": "package p\n\ntype Runner interface {\n\tRunIt() int\n}\n\ntype T struct{}\n\n"
     "func (T) RunIt() int {\n\treturn 1\n}\n\nfunc Direct() int {\n\treturn T{}.RunIt()\n}\n\nfunc Direct2() int {\n\tvar t T\n\treturn t.RunIt()\n}\n\nfunc Through(r Runner) int {\n\treturn r.RunIt()\n}\n"}

GO_RAWFOO = {"go.mod": "module example.com/fix\n\ngo 1.21\n", "lib/lib.go": "package lib\n\nfunc RawFoo(x int) int {\n\treturn x + 1\n}\n",
             "lib/a.go": "package lib\n\nfunc UseA() int {\n\treturn RawFoo(1)\n}\n", "lib/b.go": "package lib\n\nfunc UseB() int {\n\treturn RawFoo(2)\n}\n"}

def c_two(name, extra):   # a C function with two direct callers plus `extra` files
    f = {"lib.c": "int %s(int x)\n{\n    return x + 1;\n}\n" % name, "a.c": "int %s(int x);\nint use_a(void)\n{\n    return %s(1);\n}\n" % (name, name),
         "b.c": "int %s(int x);\nint use_b(void)\n{\n    return %s(2);\n}\n" % (name, name)}
    f.update(extra); return f
def py_two(name, lib, extra):
    f = {"pkg/__init__.py": "", "pkg/lib.py": lib, "pkg/a.py": "from pkg.lib import %s\n\n\ndef use_a():\n    return %s(1)\n" % (name, name),
         "pkg/b.py": "from pkg.lib import %s\n\n\ndef use_b():\n    return %s(2)\n" % (name, name)}
    f.update(extra); return f
def ts_two(name, lib, extra, call=None):
    call = call or (name + "(1)")
    f = {"src/lib.ts": lib, "src/a.ts": "import { %s } from './lib';\n\nexport function useA() {\n  return %s;\n}\n" % (name, call),
         "src/b.ts": "import { %s } from './lib';\n\nexport function useB() {\n  return %s;\n}\n" % (name, call)}
    f.update(extra); return f

ADV = [
 # (label, files, task, why-kinds any of which must appear, or None)
 ("C callback in a struct initialiser", c_two("adv_exec", {"tab.c": "int adv_exec(int x);\nstruct cmd { int (*exec)(int); };\nstruct cmd tab = { .exec = adv_exec };\n"
     "void reg(int (*f)(int));\nvoid setup(void)\n{\n    reg(adv_exec);\n}\n"}), "adv_exec", ("value-use", "mention")),
 ("C ## token paste builds the name", c_two("do_paste", {"m.c": "#define CALL(n) do_##n(0)\nint do_paste(int x);\nint via(void)\n{\n    return CALL(paste);\n}\n"}), "do_paste", ("name-key",)),
 ("C macro body calls it", c_two("adv_macro", {"m.c": "int adv_macro(int x);\n#define RUN() adv_macro(3)\nint via(void)\n{\n    return RUN();\n}\n"}), "adv_macro", ("macro", "mention")),
 ("C++ virtual override called through the base", {"v.cpp": "struct Base {\n    virtual int vrun();\n};\nstruct D : Base {\n    int vrun() override;\n};\nint Base::vrun()\n{\n    return 0;\n}\n"
     "int D::vrun()\n{\n    return 1;\n}\nint go(Base* b)\n{\n    return b->vrun();\n}\nint go2(D* d)\n{\n    return d->vrun();\n}\n"}, "who calls D::vrun", None),
 ("C++ member of a class with an unindexed base", {"w.cpp": "#include <ext/base.h>\nclass W : public ext::Base {\npublic:\n    int hookIt();\n};\nint W::hookIt()\n{\n    return 1;\n}\n"
     "int callA(W& w)\n{\n    return w.hookIt();\n}\nint callB(W& w)\n{\n    return w.hookIt();\n}\n"}, "W::hookIt", ("lang",)),
 # GO-DISPATCH: the interface is OPEN (it embeds fmt.Stringer, outside the tree), so `r.RunIt()` stays a by-name match and the answer
 # must not grade exact; the CLOSED Runner is a proven dispatch edge and grades exact (A2c / G1c below, GO_RUNNER_CLOSED)
 ("Go method called through an open in-tree interface", {"go.mod": "module example.com/fix\n\ngo 1.21\n", "p/p.go": "package p\n\nimport \"fmt\"\n\ntype Runner interface {\n\tRunIt() int\n\tfmt.Stringer\n}\n\ntype T struct{}\n\n"
     "func (T) RunIt() int {\n\treturn 1\n}\n\nfunc (T) String() string {\n\treturn \"t\"\n}\n\nfunc Direct() int {\n\treturn T{}.RunIt()\n}\n\nfunc Direct2() int {\n\tvar t T\n\treturn t.RunIt()\n}\n\nfunc Through(r Runner) int {\n\treturn r.RunIt()\n}\n"}, "T.RunIt", None),
 ("Go method named String", {"go.mod": "module example.com/fix\n\ngo 1.21\n", "p/p.go": "package p\n\ntype T struct{}\n\nfunc (T) String() string {\n\treturn \"t\"\n}\n\n"
     "func A() string {\n\tvar t T\n\treturn t.String()\n}\n\nfunc B() string {\n\tvar t T\n\treturn t.String()\n}\n"}, "String", ("lang",)),
 ("Rust impl Trait for method", {"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "pub trait Shape {\n    fn area_of(&self) -> i32;\n}\n\npub struct Sq;\n\n"
     "impl Shape for Sq {\n    fn area_of(&self) -> i32 {\n        4\n    }\n}\n\npub fn a(s: &Sq) -> i32 {\n    s.area_of()\n}\n\npub fn b(s: &Sq) -> i32 {\n    s.area_of()\n}\n"}, "Sq::area_of", None),
 ("Rust fn named in a macro_rules! body", {"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "pub fn rs_mac(x: i32) -> i32 {\n    x\n}\n\n"
     "macro_rules! go {\n    ($e:expr) => {\n        rs_mac($e)\n    };\n}\n\npub fn a() -> i32 {\n    rs_mac(1)\n}\n\npub fn b() -> i32 {\n    rs_mac(2)\n}\n\npub fn c() -> i32 {\n    go!(3)\n}\n"}, "rs_mac", ("mention", "macro")),
 ("Rust attribute fn (#[test])", {"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "#[test]\npub fn rs_attr() {\n}\n\npub fn a() {\n    rs_attr()\n}\n\npub fn b() {\n    rs_attr()\n}\n"}, "rs_attr", ("lang",)),
 ("Python getattr name-keyed lookup", py_two("do_thing", "def do_thing(x):\n    return x\n", {"pkg/disp.py": "import pkg.lib as lib\n\n\ndef dispatch(cmd):\n    return getattr(lib, 'do_' + cmd)(1)\n"}), "do_thing", ("name-key",)),
 ("Python decorated def", py_two("deco_fn", "import functools\n\n\ndef reg(f):\n    return f\n\n\n@reg\ndef deco_fn(x):\n    return x\n", {}), "deco_fn", ("lang",)),
 ("Python hook reached through self in a base class", {"pkg/__init__.py": "", "pkg/mw.py": "class Base:\n    def handle(self, r):\n        return self.process_hook(r)\n\n\nclass Mw(Base):\n"
     "    def process_hook(self, r):\n        return r\n\n\ndef a(m):\n    return m.process_hook(1)\n\n\ndef b(m):\n    return m.process_hook(2)\n"}, "Mw.process_hook", None),
 ("Python name in a config-file string", py_two("cfg_entry", "def cfg_entry(x):\n    return x\n", {"setup.cfg": "[options.entry_points]\nconsole_scripts =\n    tool = pkg.lib:cfg_entry\n"}), "cfg_entry", ("unindexed", "string-name")),
 ("Python parameter named like the function", py_two("my_fixture", "def my_fixture():\n    return 1\n", {"pkg/test_x.py": "def test_x(my_fixture):\n    assert my_fixture == 1\n"}), "my_fixture", ("mention", "value-use")),
 ("TS name-keyed o['on' + e]", ts_two("onClickTs", "export function onClickTs(x: number): number {\n  return x;\n}\n",
     {"src/disp.ts": "import * as h from './lib';\n\nexport function fire(e: string) {\n  return (h as any)['on' + e](1);\n}\n"}), "onClickTs", ("name-key",)),
 ("TS decorated method", {"src/c.ts": "function dec(t: any, k: string) {}\n\nexport class C {\n  @dec\n  decoM(): number {\n    return 1;\n  }\n}\n\nexport function a(c: C) {\n  return c.decoM();\n}\n\n"
     "export function b(c: C) {\n  return c.decoM();\n}\n"}, "C.decoM", None),
 ("TS object-literal method", {"src/o.ts": "export const obj = {\n  litM(x: number): number {\n    return x;\n  },\n};\n\nexport function a() {\n  return obj.litM(1);\n}\n\n"
     "export function b() {\n  return obj.litM(2);\n}\n"}, "litM", None),
 ("TS re-export under a second name", ts_two("renamedTs", "export function renamedTs(x: number): number {\n  return x;\n}\n",
     {"src/index.ts": "export { renamedTs as other } from './lib';\n", "src/c.ts": "import { other } from './index';\n\nexport function useC() {\n  return other(3);\n}\n"}), "renamedTs", ("mention",)),
 ("two definitions of the name", {"t.cpp": "struct A {\n    int twin();\n};\nstruct B {\n    int twin();\n};\nint A::twin()\n{\n    return 0;\n}\nint B::twin()\n{\n    return 1;\n}\n"
     "int ua(A& a)\n{\n    return a.twin();\n}\nint ub(A& a)\n{\n    return a.twin();\n}\n"}, "who calls A::twin", ("defs",)),
 ("17 callers (cut)", dict([("lib.c", "int many_fn(int x)\n{\n    return x;\n}\n")] + [("c%02d.c" % i, "int many_fn(int x);\nint caller_%02d(void)\n{\n    return many_fn(%d);\n}\n" % (i, i)) for i in range(17)]),
     "many_fn", ("cut",)),
 ("0 callers (zero)", {"lib.c": "int lonely_fn(int x)\n{\n    return x;\n}\n"}, "lonely_fn", ("zero",)),
 ("a hit in an unindexed file", c_two("unix_fn", {"scripts/run.tcl": "proc go {} { unix_fn 1 }\n"}), "unix_fn", ("unindexed",)),
 ("Go raw string holding an import path (A8)", dict(GO_RAWFOO, **{"app/c.go": "package app\n\nimport \"example.net/thing\"\n\nfunc Via(q thing.Doer) int {\n\treturn q.RawFoo(3)\n}\n\n"
     "var doc = `\n\"example.net/q\"\n`\n"}), "RawFoo", ("declined",)),
 ("a name in more than 64 hit files (A8)", dict(c_two("capfn", {}), **{"n%02d.c" % i: "/* capfn is documented here */\nint other_%02d(void)\n{\n    return %d;\n}\n" % (i, i)
     for i in range(70)}), "capfn", ("unscanned",)),
 ("one ## paste of two on a line builds the name (A10)", c_two("do_work", {"m.c": "#define BUILD(a,b) do_ ## a ## b\n"}), "do_work", ("name-key",)),
 ("Python parameter shadows an external import (A10)", py_two("refresh_widget", "def refresh_widget(x):\n    return x\n",
     {"pkg/c.py": "import external as q\n\n\ndef indirect(q):\n    return q.refresh_widget()\n"}), "refresh_widget", ("declined",)),
 ("Go block comment holding an import line (A9)", dict(GO_RAWFOO, **{"app/c.go": "package app\n\n/*\nimport q \"example.net/q\"\n*/\nimport \"example.net/thing\"\n\n"
     "func Via(q thing.Doer) int {\n\treturn q.RawFoo(3)\n}\n"}), "RawFoo", ("declined",)),
]

# ── (A0)-(A4), (A6), (A7) ───────────────────────────────────────────────────────────────────────────────────────────────────
cases = []   # (label, repo, task)
for lang, (files, task) in POS.items():
    cases.append(("pos " + lang, fixture("pos-" + lang.replace("+", "p"), files), task))
for i, (label, files, task, kinds) in enumerate(ADV):
    cases.append(("adv " + label, fixture("adv-%02d" % i, files), task))
extq = fixture("extq", {"go.mod": "module example.com/fix\n\ngo 1.21\n", "util/util.go": "package util\n\nfunc StringWidth(s string) int {\n\treturn len(s)\n}\n",
                        "util/a.go": "package util\n\nfunc A() int {\n\treturn StringWidth(\"a\")\n}\n",
                        "tui/t.go": "package tui\n\nimport (\n\t\"example.com/fix/util\"\n\t\"github.com/rivo/uniseg\"\n)\n\nfunc B() int {\n\treturn util.StringWidth(\"b\") + uniseg.StringWidth(\"c\")\n}\n"})
cases.append(("extq Go uniseg namesake", extq, "StringWidth"))
extq2 = fixture("extq2", dict(GO_RAWFOO, **{"app/c.go": "package app\n\nimport q \"example.net/thing\"\n\nfunc Via() int {\n\treturn q.RawFoo(3)\n}\n"}))
cases.append(("extq Go aliased import q", extq2, "RawFoo"))
defsfix = fixture("defs", c_two("only_def", {}))
cases.append(("defs unique name", defsfix, "only_def"))
twindefs = fixture("defs2", c_two("dup_def", {"other/d.c": "static int dup_def(int x)\n{\n    return x;\n}\n"}))
cases.append(("defs two definitions", twindefs, "dup_def"))

on = {}; differ = 0; dflt_differ = 0; seen = 0
for label, repo, task in cases:
    rc1, a_on, e1 = run(repo, task)
    rc2, a_env, _ = run(repo, task, env_off=True)
    rc3, a_arg, _ = run(repo, task, argv=("--answer-grade=off",))
    rc4, a_over, _ = run(repo, task, env_off=True, argv=("--answer-grade=on",))
    on[label] = a_on
    if rc1 != 0 or not a_on.startswith("<ctx"):
        no("(A0) %s: ON answer rc=%s, no <ctx> root (stderr %s)" % (label, rc1, e1.strip()[:160])); continue
    seen += 1
    if a_env != a_arg:
        no("(A0) %s: RIPWIRE_ANSWER_GRADE=0 and --answer-grade=off differ" % label)
    if est(strip(a_on)) != est(a_env):
        no("(A0) %s: ON minus the grade attributes and clauses != OFF" % label)
    if a_over != a_on:
        no("(A0) %s: RIPWIRE_ANSWER_GRADE=0 --answer-grade=on is not the ON answer (flag over env)" % label)
    differ += a_on != a_env
    _, d_on, _ = run(repo, task, default_posture=True)
    _, d_off, _ = run(repo, task, default_posture=True, env_off=True)   # the env OFF: a spelled flag also rides next= (A8)
    if est(unsubject(strip(d_on))) != est(unsubject(d_off)):
        no("(A0) %s: default posture (page 1, core legend): ON minus the grade != OFF (the room-dependent subject report aside)" % label)
    dflt_differ += d_on != d_off
    # the same default page with the lookup class cap off (int-071 round 3): no cap, no room decision, so nothing is masked
    _, u_on, _ = run(repo, task, default_posture=True, extra_env={"RIPWIRE_CLASS_BUDGET": "0"})
    _, u_off, _ = run(repo, task, default_posture=True, env_off=True, extra_env={"RIPWIRE_CLASS_BUDGET": "0"})
    if est(strip(u_on)) != est(u_off):
        no("(A0) %s: default posture, class budget off: ON minus the grade != OFF" % label)
    x = subprocess.run(["xmllint", "--noout", "-"], input=a_on.encode(), capture_output=True)
    if x.returncode != 0:
        no("(A7) %s: not well formed: %s" % (label, x.stderr.decode()[:200]))
    nset = len(re.findall(r'<(?:callers|sigs|reexports)\b[^>]* set="', a_on))
    nclause = sum(a_on.count(c) for c in SET_CLAUSES)
    if (nset > 0) != (nclause == 1) or nclause > 1:
        no("(A6) %s: %d graded blocks but the set= clause rides %d times" % (label, nset, nclause))
    if any(c in a_env for c in SET_CLAUSES) or "; class=where-defined:" in a_env or "; class=who-calls:" in a_env or re.search(r'<(?:callers|sigs|reexports)\b[^>]* set="[a-z]', a_env):
        no("(A6) %s: the OFF answer still carries a grade attribute or clause" % label)
print("  (A0) fixtures %d answered %d, ON != OFF on %d (whole answer) and %d (default page 1)" % (len(cases), seen, differ, dflt_differ))
if seen == 0 or differ == 0:
    no("(A0) the switch changed nothing on the fixture set (premise)")
elif not arm_fail.get("A0"):
    ok("(A0) OFF == ON minus the grade on every fixture; env and argv OFF agree; the flag decides over the variable")

per = {}
for lang, (files, task) in POS.items():
    s, w = callers_set(on.get("pos " + lang, ""))
    if s == "exact":
        per[lang] = per.get(lang, 0) + 1
    else:
        no("(A1) positive %s `%s`: callers set=%s why=%s (want exact)" % (lang, task, s, w))
print("  (A1) exact blocks seen per language:", per)
if sum(per.values()) == 0:
    no("(A1) premise: no set=\"exact\" block seen on any positive fixture")
elif len(per) == len(POS) and not arm_fail.get("A1"):
    ok("(A1) a uniquely named function with 2 direct callers is exact in every language (%d)" % len(per))

refused = 0; adv_seen = 0
for label, files, task, kinds in ADV:
    s, w = callers_set(on.get("adv " + label, ""))
    if s is None:
        sg = re.search(r'<sigs\b[^>]* set="([a-z]+)"', on.get("adv " + label, ""))
        print("  note (A2) %s: no <callers> block (sigs set=%s): counted as refused" % (label, sg.group(1) if sg else "none"))
        adv_seen += 1; refused += 1; continue
    adv_seen += 1
    if s == "exact":
        no("(A2) adversarial `%s` (%s): set=exact" % (task, label)); continue
    if s not in ("floor", "ranked"):   # CodeRabbit #954: an ungraded <callers> is not a refusal
        no("(A2) adversarial `%s` (%s): <callers> carries set=%s (want floor or ranked)" % (task, label, s)); continue
    refused += 1
    if kinds and s == "floor" and not any(re.search(r"(^|,)" + k + r"(:|,|$)", w) for k in kinds):
        no("(A2) adversarial `%s` (%s): floor why=%s, want one of %s" % (task, label, w, ",".join(kinds)))
print("  (A2) adversarial fixtures seen %d, refused %d" % (adv_seen, refused))
if adv_seen == 0:
    no("(A2) premise: no adversarial fixture answered")
elif refused == adv_seen and not arm_fail.get("A2"):
    ok("(A2) every adversarial fixture prints floor or ranked (%d/%d)" % (refused, adv_seen))
# (A2c) GO-DISPATCH positive: the closed Runner's caller set is proven whole, so it grades exact (3 callers, Through among them)
runner_closed = fixture("go-runner-closed", GO_RUNNER_CLOSED)
rc_c, a_c, _ = run(runner_closed, "T.RunIt")
s_c, w_c = callers_set(a_c)
n_c = len(re.findall(r'<s [^>]*n="(?:Direct|Direct2|Through)"', a_c))
if rc_c == 0 and s_c == "exact" and n_c == 3 and not re.search(r'<s [^>]*n="Through"[^>]* via="name"', a_c):
    ok("(A2c) the closed Go Runner: callers set=exact, 3 callers judged, Through proven (no via=)")
else:
    no("(A2c) the closed Go Runner: rc=%s set=%s why=%s, callers judged %d (want exact, 3, Through proven)" % (rc_c, s_c, w_c, n_c))

s, w = callers_set(on.get("extq Go uniseg namesake", ""))
(ok if s == "exact" else no)("(A3) Go external-qualifier namesake: callers set=%s why=%s (want exact)" % (s, w))
s, w = callers_set(on.get("extq Go aliased import q", ""))
(ok if s == "exact" else no)("(A3) Go `import q \"example.net/thing\"` + q.RawFoo(): callers set=%s why=%s (want exact: a real import still waives)" % (s, w))

d1 = re.search(r'<sigs\b[^>]* set="([a-z]+)"(?: why="([^"]*)")?', on.get("defs unique name", ""))
d2 = re.search(r'<sigs\b[^>]* set="([a-z]+)"(?: why="([^"]*)")?', on.get("defs two definitions", ""))
# CodeRabbit #954: the bodied dup_def definitions INSIDE the graded <sigs> block, one per path (a prototype row spans one line; the
# auto bodies print a definition again outside the block)
sigs2 = re.search(r'<sigs\b[^>]*>(.*?)</sigs>', on.get("defs two definitions", ""), re.S)
rows2 = len(set(m.group(1) for m in re.finditer(r'(?m)^(?:<!\[CDATA\[)?(\S+):(\d+)-(\d+) dup_def\b', sigs2.group(1) if sigs2 else "")
                if int(m.group(3)) > int(m.group(2))))
print("  (A4) unique name: sigs set=%s; two definitions: sigs set=%s why=%s, dup_def signatures printed %d"
      % (d1.group(1) if d1 else "none", d2.group(1) if d2 else "none", d2.group(2) if d2 else "", rows2))
# CodeRabbit #866: both grades must EXIST (an implementation that grades no definitions block must not pass)
if not d1 or d1.group(1) != "exact":
    no("(A4) unique name: the name-exact <sigs> head is not graded exact (%s)" % (d1.group(0) if d1 else "no set= on <sigs>"))
if not d2:
    no("(A4) two definitions: the name-exact <sigs> head carries no grade")
elif d2.group(1) == "exact" and rows2 < 2:
    no("(A4) two definitions: set=exact but fewer than 2 definitions printed (D3)")
elif d2.group(1) == "floor" and not re.search(r"(^|,)defs:\d", d2.group(2) or ""):
    no("(A4) two definitions: floor without a defs reason (why=%s)" % d2.group(2))
s, w = callers_set(on.get("adv two definitions of the name", ""))
(ok if s == "floor" and re.search(r"(^|,)defs:1(,|$)", w) else no)(
    "(A8) C2 counts the definitions outside the target group: A::twin beside B::twin -> why=%s (want defs:1)" % w)
s, w = callers_set(on.get("adv a name in more than 64 hit files (A8)", ""))
kinds = set(k.split(":")[0] for k in w.split(",") if k)
m = re.search(r"(^|,)unscanned:(\d+)", w)
(ok if s == "floor" and m and int(m.group(2)) == 75 and kinds <= {"unscanned"} else no)(
    "(A8) 73 hit files past the 64-file cap: why=%s (want unscanned:75 alone, every occurrence: 70 comments + 1 + 2 + 2; no partly classified subset)" % w)

# ── (A5) CLASS-SIGNAL ──────────────────────────────────────────────────────────────────────────────────────────────────────
rx3 = fixture("rx3", {"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "pub mod inner;\npub mod b;\npub mod c;\npub use inner::Gadget;\n",
                      "src/inner.rs": "pub struct Gadget {\n    pub w: i32,\n}\n", "src/b.rs": "pub struct Gadget {\n    pub b: i32,\n}\n",
                      "src/c.rs": "pub struct Gadget {\n    pub c: i32,\n}\n"})
rc, a3, _ = run(rx3, "where is Gadget defined")
g3 = [t for t in re.findall(r'<(?:reexports|sigs)\b[^>]*>', a3) if ' set="' in t]
print("  (A4) 3 definitions in tree, re-exported once: graded blocks", [re.sub(r"^<(\w+).*?( set=\"[a-z]+\"(?: why=\"[^\"]*\")?).*$", r"\1\2", t) for t in g3])
rx3g = [t for t in g3 if t.startswith("<reexports")]
if not rx3g:
    no("(A4) 3 definitions re-exported once: the <reexports> block carries no grade (CodeRabbit #866: the arm must see one)")
elif any(' set="exact"' in t and t.count("Gadget") < 3 for t in rx3g):
    no("(A4) a re-export chain of 1 of 3 tree definitions printed set=exact (D3)")
elif not any(' set="floor"' in t and re.search(r'why="[^"]*defs:\d', t) for t in rx3g):
    no("(A4) 3 definitions re-exported once: want floor why=defs:N, got %s" % rx3g)
else:
    ok("(A4) definitions graded: unique name exact, 1 of 3 re-exported floor with defs")

rx = fixture("rx", {"Cargo.toml": "[package]\nname = \"fix\"\nversion = \"0.1.0\"\n", "src/lib.rs": "pub mod inner;\npub use inner::Widget;\n",
                    "src/inner.rs": "pub struct Widget {\n    pub w: i32,\n}\n\npub fn make() -> Widget {\n    Widget { w: 1 }\n}\n"})
WD = ["where is Widget defined", "Where is `Widget` defined?", "where are the Widget fields defined", "Where does Widget come from?"]
NOT = ["trace the call path from make to Widget", "Where is the error \"bad widget\" raised?",
       "make", "how does make build a Widget", "what breaks if make changes"]
wd_seen = not_seen = 0
for q in WD:
    rc, a, e = run(rx, q)
    m = re.match(r"<ctx\b[^>]*>", a); root = m.group(0) if m else ""
    if ' class="where-defined"' in root:
        wd_seen += 1
        g = re.search(r' answer="defs" grade="([a-z]+)"', root)
        print("  (A5) %-45s class=where-defined %s" % (q, ("answer=defs grade=" + g.group(1)) if g else "(no definitions block graded)"))
        if a.count("; class=where-defined:") != 1:
            no("(A6) class= rides but its clause rides %d times: %s" % (a.count("; class=where-defined:"), q))
    else:
        no("(A5) where-defined question printed no class: %r (rc=%s %s)" % (q, rc, e.strip()[:120]))
for q in NOT:
    rc, a, e = run(rx, q)
    m = re.match(r"<ctx\b[^>]*>", a)
    if not m:
        print("  note (A5) %r: no <ctx> root (rc=%s) — not counted" % (q, rc)); continue
    not_seen += 1
    if " class=" in m.group(0):
        no("(A5) non-where-defined question printed a class attribute: %r" % q)
print("  (A5) where-defined questions with class %d/%d; other questions seen %d" % (wd_seen, len(WD), not_seen))
if wd_seen == 0 or not_seen == 0:
    no("(A5) premise: a side of the class arm saw nothing")
elif wd_seen == len(WD) and not arm_fail.get("A5"):
    ok("(A5) class=where-defined on where-defined questions only")

# (A8) the frozen `which .{0,40} runs` window counts characters: 25 x é is 26 characters (51 bytes) -> no class; 45 is past it
for q, want in (("Where is make defined, which " + "\u00e9" * 25 + " runs it?", False), ("Where is make defined, which " + "\u00e9" * 45 + " runs it?", True)):
    rc, a, e = run(rx, q)
    m = re.match(r"<ctx\b[^>]*>", a); got = bool(m) and ' class="where-defined"' in m.group(0)
    (ok if m and got == want else no)("(A8) `which <%d chars> runs`: class=where-defined %s (want %s)" % (q.count("\u00e9") + 1, got, want))
# (A8) the file page has no bundle to grade: an explicit ON is refused, not ignored
p = subprocess.run([BIN, rx, "--no-cache", "--for=make", "--limit=5", "--answer-grade=on"], capture_output=True, stdin=subprocess.DEVNULL, cwd=rx,
                   env={"PATH": os.environ["PATH"], "HOME": os.path.join(WORK, "home"), "TMPDIR": os.path.join(WORK, "tmp") + "/"})
(ok if p.returncode == 1 and not p.stdout and b"--answer-grade=on" in p.stderr else no)("(A8) --for --limit --answer-grade=on refused on the file page (rc=%d)" % p.returncode)
p = subprocess.run([BIN, rx, "--no-cache", "--for=make", "--limit=5"], capture_output=True, stdin=subprocess.DEVNULL, cwd=rx,
                   env={"PATH": os.environ["PATH"], "HOME": os.path.join(WORK, "home"), "TMPDIR": os.path.join(WORK, "tmp") + "/"})
(ok if p.returncode == 0 and p.stdout else no)("(A8) premise: the file page itself answers (rc=%d)" % p.returncode)
# (A8) a spelled --answer-grade=off continues: the page's next= carries it (else page 2 would come back graded)
pg = fixture("paged", dict([("lib.c", "int pg_fn(int x)\n{\n    return x;\n}\n")] + [("c%02d.c" % i, "int pg_fn(int x);\nint caller_%02d(void)\n{\n    return pg_fn(%d);\n}\n" % (i, i)) for i in range(12)]))
rc, a, e = run(pg, "who calls pg_fn", argv=("--answer-grade=off", "--page-bytes=1200"), default_posture=True)
nexts = re.findall(r'next="([^"]*--page-bytes=1200:2[^"]*)"', a)
(ok if nexts and all("--answer-grade=off" in n for n in nexts) else no)("(A8) page 1 under --answer-grade=off: next= %s (want it to carry --answer-grade=off)" % nexts[:2])
rc, a, e = run(pg, "who calls pg_fn", argv=("--page-bytes=1200",), default_posture=True)
nexts = re.findall(r'next="([^"]*--page-bytes=1200:2[^"]*)"', a)
(ok if nexts and not any("--answer-grade" in n for n in nexts) else no)("(A8) unspelled: next= %s carries no --answer-grade (the environment decides)" % nexts[:2])
# ── (G0) CLASS who-calls: cue AND subject ───────────────────────────────────────────────────────────────────────────────
WHO = [(os.path.join(WORK, "pos-C"), "who calls pos_target"), (os.path.join(WORK, "pos-Python"), "What calls `pos_target_py`?"),
       (os.path.join(WORK, "pos-Go"), "who calls PosTarget"), (os.path.join(WORK, "pos-TS"), "What calls `posTargetTs`?")]
WHO_NONE = [(rx, "who calls the widget builder"), (rx, "what calls it")]
wc_seen = wn_seen = 0
for repo, q in WHO:
    rc, a, e = run(repo, q)
    m = re.match(r"<ctx\b[^>]*>", a); root = m.group(0) if m else ""
    g = re.search(r' class="who-calls" answer="callers" grade="([a-z]+)"', root)
    if g:
        wc_seen += 1
        print("  (G0) %-36s class=who-calls answer=callers grade=%s" % (q, g.group(1)))
        if a.count("; class=who-calls:") != 1:
            no("(A6) class=who-calls rides but its clause rides %d times: %s" % (a.count("; class=who-calls:"), q))
        cs, _ = callers_set(a)
        if cs != g.group(1):
            no("(G0) %r: root grade=%s but the callers block says set=%s" % (q, g.group(1), cs))
    else:
        no("(G0) who-calls question with a bound subject printed no class: %r (rc=%s)" % (q, rc))
for repo, q in WHO_NONE:
    rc, a, e = run(repo, q)
    m = re.match(r"<ctx\b[^>]*>", a)
    if not m:
        print("  note (G0) %r: no <ctx> root (rc=%s) — not counted" % (q, rc)); continue
    wn_seen += 1
    if " class=" in m.group(0):
        no("(G0) who-calls question with no bound subject printed a class: %r" % q)
print("  (G0) who-calls with a bound subject %d/%d; with none, seen %d" % (wc_seen, len(WHO), wn_seen))
if wc_seen == 0 or wn_seen == 0:
    no("(G0) premise: a side of the who-calls arm saw nothing")
elif wc_seen == len(WHO) and not arm_fail.get("G0"):
    ok("(G0) class=who-calls on a who-calls question whose callers hop bound one function, never without one")

# ── (G1)-(G4): the verbs ───────────────────────────────────────────────────────────────────────────────────────────────
def verb(repo, argv, env_off=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    env["RIPWIRE_LOOKUP_STOP"] = "0"   # the grade alone: S4's stop page (built on set=exact) has its own gate, lookupstopcheck
    if env_off: env["RIPWIRE_ANSWER_GRADE"] = "0"
    p = subprocess.run([BIN, repo, "--no-cache"] + list(argv), cwd=repo, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    return p.returncode, p.stdout.decode("utf8", "replace"), p.stderr.decode("utf8", "replace")
VERB_READINGS = (
    "set=exact: the whole caller set in the indexed tree (one definition, every site of the name proven; by-name, framework and outside calls unseen). set=floor why=K:N unproven=: at least these, N sites of kind K unproven. ",
    " set=exact: the whole caller set in the indexed tree (one definition, every site of the name proven; by-name, framework and outside calls unseen). set=floor why=K:N unproven=: at least these, N sites of kind K unproven.",
    "set=exact: every parsed definition the name binds is a row here. set=floor why=: at least these, cut (a window of defs=), defs:K (K same-named definitions untied, unproven_defs=). ",
    " name set=exact: every parsed definition the name binds is a row here; set=floor why=: at least these, cut (a window of defs=), defs:K (K untied, unproven_defs=).",
    "<!-- set=exact: complete=1 restated, every occurrence in the indexed tree is a row here. set=floor why=: at least these; why= names what withheld complete=: regex (a regex scan), short (a file unread), cut (a window of the hits), tier:N (N comment or string hits held back, unproven=N). -->",
    # LEGEND-PRESENT-ALL: the compact dialect carries ONE value's reading, the one the page's set= prints (src/compactlegend.h)
    " set=exact: the whole caller set in the indexed tree (one definition, every site of the name proven; by-name, framework and outside calls unseen).",
    " set=floor why=K:N unproven=: at least these, N sites of kind K unproven.",
    " name set=exact: every parsed definition the name binds is a row here.",
    " name set=floor why=: at least these, cut (a window of defs=), defs:K (K untied, unproven_defs=).",
    " set=exact: complete=1 restated, every occurrence in the indexed tree is a row here.",
    " set=floor why=: at least these; why= names what withheld complete=: regex (a regex scan), short (a file unread), cut (a window of the hits), tier:N (N comment or string hits held back, unproven=N).")
def vstrip(a):
    a = re.sub(r' set="[a-z]+"(?: why="[^"]*")?(?: unproven="\d+")?', "", a)
    for r in VERB_READINGS:
        a = a.replace(r, "")
    return a
def root_set(a, tag):
    m = re.search(r"<" + tag + r"\b[^>]*>", a)
    if not m: return None, None
    s_ = re.search(r' set="([a-z]+)"', m.group(0)); w = re.search(r' why="([^"]*)"', m.group(0))
    return (s_.group(1) if s_ else "none"), (w.group(1) if w else "")
v_off_seen = v_differ = 0
carried = [0, 0]   # (G6) paging next= seen under a spelled --answer-grade=, and how many carry it
def verb_off(label, repo, argv):
    global v_off_seen, v_differ
    rc, on_, _ = verb(repo, argv)
    _, env_, _ = verb(repo, argv, env_off=True)
    _, arg_, _ = verb(repo, argv + ["--answer-grade=off"])
    _, over_, _ = verb(repo, argv + ["--answer-grade=on"], env_off=True)
    # (G6) INVARIANTS I6: a spelled --answer-grade= rides the verb's page next= (count every paging next= seen, and those carrying
    # the spelling); the carried flag is then dropped so the OFF and flag-over-env identities compare the rest byte for byte
    for spelled, txt in (("off", arg_), ("on", over_)):
        for n in re.findall(r'next="([^"]*--offset=[^"]*)"', txt):
            carried[0] += 1; carried[1] += ("--answer-grade=" + spelled) in n
    arg_ = arg_.replace(" --answer-grade=off", ""); over_ = over_.replace(" --answer-grade=on", "")
    v_off_seen += 1; v_differ += on_ != arg_
    if env_ != arg_: no("(G1) %s: RIPWIRE_ANSWER_GRADE=0 and --answer-grade=off differ" % label)
    if over_ != on_: no("(G1) %s: --answer-grade=on over RIPWIRE_ANSWER_GRADE=0 is not the ON answer" % label)
    if vstrip(on_) != arg_: no("(G1) %s: ON minus set= and its reading != OFF" % label)
    x = subprocess.run(["xmllint", "--noout", "-"], input=on_.encode(), capture_output=True)
    if rc == 0 and x.returncode != 0: no("(A7) %s: not well formed" % label)
    return rc, on_

vper = {}
for lang, (files, task) in POS.items():
    repo = os.path.join(WORK, "pos-" + lang.replace("+", "p"))
    rc, a = verb_off("callers pos " + lang, repo, ["--callers=" + task])
    s_, w = root_set(a, "callers")
    if s_ == "exact": vper[lang] = 1
    else: no("(G1) callers verb, positive %s `%s`: set=%s why=%s (want exact)" % (lang, task, s_, w))
print("  (G1) callers verb: exact roots per language:", vper)
if not vper: no("(G1) premise: no exact callers root on any positive fixture")
elif len(vper) == len(POS) and not arm_fail.get("G1"): ok("(G1) the callers verb grades a unique function with 2 callers exact in every language (%d)" % len(vper))
vadv = vref = 0
for i, (label, files, task, kinds) in enumerate(ADV):
    name = task[len("who calls "):] if task.startswith("who calls ") else task
    rc, a = verb_off("callers adv " + label, os.path.join(WORK, "adv-%02d" % i), ["--callers=" + name])
    if rc != 0 or "<callers" not in a:
        print("  note (G1) %s: --callers=%s rc=%d — not counted" % (label, name, rc)); continue
    vadv += 1
    s_, w = root_set(a, "callers")
    if kinds == ("cut",):
        # the --for hop cuts at 16 rows; the verb prints every caller (its own band), so its whole set may be exact — but never
        # with fewer rows than count=, and the verb's own window cut must be floor why=cut
        cnt = re.search(r'<callers\b[^>]* count="(\d+)"', a)
        if s_ == "exact" and (not cnt or a.count("<s ") < int(cnt.group(1))):
            no("(G1) callers verb `%s`: set=exact over a cut window" % name); continue
        _, ac = verb_off("callers adv cut window", os.path.join(WORK, "adv-%02d" % i), ["--callers=" + name, "--limit=5"])
        sc, wc = root_set(ac, "callers")
        print("  (G1) %s: whole answer set=%s; --limit=5 window set=%s why=%s" % (label, s_, sc, wc))
        if sc != "floor" or not re.search(r"(^|,)cut(:|,|$)", wc):
            no("(G1) callers verb `%s` --limit=5: set=%s why=%s (want floor cut)" % (name, sc, wc)); continue
        vref += 1; continue
    if s_ == "exact": no("(G1) callers verb, adversarial `%s` (%s): set=exact" % (name, label)); continue
    vref += 1
print("  (G1) callers verb, adversarial fixtures seen %d, never exact %d" % (vadv, vref))
if vadv == 0: no("(G1) premise: no adversarial fixture answered the callers verb")
elif vref == vadv and not arm_fail.get("G1"): ok("(G1) the callers verb never grades an adversarial fixture exact (%d/%d)" % (vref, vadv))
# (G1c) GO-DISPATCH positive: --callers=T.RunIt on the closed Runner prints a root set="exact" over its 3 callers
rc_g, a_g = verb_off("callers go runner closed", runner_closed, ["--callers=T.RunIt"])
s_g, w_g = root_set(a_g, "callers")
n_g = len(re.findall(r'<s [^>]*n="(?:Direct|Direct2|Through)"', a_g))
if rc_g == 0 and s_g == "exact" and n_g == 3:
    ok("(G1c) callers verb on the closed Go Runner: set=exact over 3 judged callers")
else:
    no("(G1c) callers verb on the closed Go Runner: rc=%s set=%s why=%s, callers judged %d (want exact, 3)" % (rc_g, s_g, w_g, n_g))

# (G2) routed
r_seen = 0
for lang, (files, task) in POS.items():
    repo = os.path.join(WORK, "pos-" + lang.replace("+", "p"))
    rc, a, _ = verb(repo, ["--for=Who calls `%s`?" % task])
    if "<route " not in a:
        no("(G2) %s: the positive who-calls question was not routed" % lang); continue   # every positive fixture routes (CodeRabbit #984)
    r_seen += 1
    s_, w = root_set(a, "callers")
    if s_ != "exact": no("(G2) routed %s: callers set=%s why=%s (want exact)" % (lang, s_, w))
print("  (G2) routed who-calls answers seen %d" % r_seen)
if r_seen != len(POS): no("(G2) premise: %d of %d positive questions were routed" % (r_seen, len(POS)))
elif not arm_fail.get("G2"): ok("(G2) a routed callers answer carries its set= grade (%d)" % r_seen)

# (G3) defs verb
_, d1 = verb_off("defs unique", defsfix, ["--defs=only_def"])
_, d2 = verb_off("defs two", twindefs, ["--defs=dup_def"])
_, d3 = verb_off("defs two, limit 1", twindefs, ["--defs=dup_def", "--limit=1"])
_, d4 = verb_off("defs missing among two", defsfix, ["--defs=only_def,no_such_name_zz"])
nm = lambda a, q: re.search(r'<name q="' + q + r'"[^>]*>', a)
g1 = nm(d1, "only_def"); g2 = nm(d2, "dup_def"); g3 = nm(d3, "dup_def"); g4 = nm(d4, "no_such_name_zz")
print("  (G3) defs: unique=%s two=%s rows=%d limit1=%s missing=%s" % (g1 and g1.group(0), g2 and g2.group(0), len(re.findall(r'<d n="', d2)), g3 and g3.group(0), g4 and g4.group(0)))
a10 = 0
if g1 and ' set="exact"' in g1.group(0): a10 += 1
else: no("(G3) a unique name's defs block is not set=exact")
n2 = re.search(r' defs="(\d+)"', g2.group(0)) if g2 else None
if g2 and ' set="exact"' in g2.group(0) and n2 and len(re.findall(r'<d n="', d2)) == int(n2.group(1)) >= 2: a10 += 1
else: no("(G3) two definitions, every group printed: not set=exact over defs= rows")
if g3 and ' set="floor"' in g3.group(0) and re.search(r'why="[^"]*\bcut\b', g3.group(0)): a10 += 1
else: no("(G3) --limit=1 of two definitions: not set=floor why=cut")
if g4 and " set=" not in g4.group(0): a10 += 1
else: no("(G3) a name that binds nothing carries a set=")
if a10 == 4: ok("(G3) the defs verb grades its blocks (4 cases)")

# (G4) grep verb: complete= mapped
gcases = [("literal", defsfix, ["--grep=only_def"]), ("limit 1", defsfix, ["--grep=only_def", "--limit=1"]), ("regex", defsfix, ["--regex=only_d[e]f"])]
cmt = fixture("grep-tier", {"lib.c": "int tier_fn(int x)\n{\n    return x;\n}\n", "b.c": "/* tier_word is only in this comment */\nint tier_fn(int x);\nint b(void)\n{\n    return tier_fn( 1 ) + tier_word_used;\n}\n",
                            "c.c": "/* tier_word again */\nint tier_word_used = 0;\n"})
gcases.append(("tier", cmt, ["--grep=tier_word"]))
want = {"literal": ("exact", None), "limit 1": ("floor", "cut"), "regex": ("floor", "regex"), "tier": ("floor", "tier")}
a11 = 0
for label, repo, argv in gcases:
    rc, a = verb_off("grep " + label, repo, argv)
    m = re.search(r"<grep\b[^>]*>", a)
    if rc != 0 or not m:
        no("(G4) grep %s: rc=%d, no <grep> root" % (label, rc)); continue
    root = m.group(0); s_, w = root_set(a, "grep")
    if (s_ == "exact") != (' complete="1"' in root):
        no("(G4) grep %s: set=%s but complete=%s (the map is exact iff complete=1)" % (label, s_, "1" if ' complete="1"' in root else "absent"))
    ws, wk = want[label]
    print("  (G4) grep %-8s set=%s why=%s complete=%s" % (label, s_, w, "1" if ' complete="1"' in root else "-"))
    if s_ == ws and (wk is None or re.search(r"(^|,)" + wk + r"(:|,|$)", w)): a11 += 1
    else: no("(G4) grep %s: set=%s why=%s, want %s %s" % (label, s_, w, ws, wk or ""))
if a11 == len(gcases): ok("(G4) grep set= maps complete= (%d cases)" % a11)

# (G6) INVARIANTS I6: continuations carry a spelled --answer-grade= (counted inside verb_off over every graded verb call above)
print("  (G6) paging next= under a spelled --answer-grade=: %d seen, %d carry it" % (carried[0], carried[1]))
if carried[0] == 0: no("(G6) premise: no paging next= seen under a spelled --answer-grade= (no cut page among the verb calls)")
elif carried[1] != carried[0]: no("(G6) %d of %d paging next= drop the spelled --answer-grade=" % (carried[0] - carried[1], carried[0]))
else: ok("(G6) a spelled --answer-grade= rides every paging next= of the callers, defs and grep verbs")

# (G5) tiny page
rc, t1, _ = run(defsfix, "Where is `only_def` defined?", default_posture=True)
many = fixture("tiny-many", dict([("d%02d.c" % i, "static int many_def(int x)\n{\n    return x + %d;\n}\nint use_%02d(void)\n{\n    return many_def(%d);\n}\n" % (i, i, i)) for i in range(20)]))
rc2, t2, _ = run(many, "Where is `many_def` defined?", default_posture=True)
tiny_seen = 0
if ' shape="tiny"' in t1[:800]:
    tiny_seen += 1
    sg = re.search(r'<sigs shown="\d+" total="\d+"( set="[a-z]+")?', t1); rg = re.search(r' answer="defs" grade="([a-z]+)"', t1[:800])
    print("  (G5) tiny unique: sigs%s root grade=%s" % (sg.group(1) if sg and sg.group(1) else " (no set=)", rg.group(1) if rg else "none"))
    if not (sg and sg.group(1) == ' set="exact"' and rg and rg.group(1) == "exact"): no("(G5) a unique name's tiny page is not set=exact / grade=exact")
else:
    no("(G5) premise: the unique where-defined question was not served the tiny page")
if ' shape="tiny"' in t2[:800]:
    tiny_seen += 1
    sg = re.search(r'<sigs shown="\d+" total="\d+"( set="[a-z]+")?( why="[^"]*")?', t2)
    print("  (G5) tiny 20 definitions: sigs%s" % ((sg.group(1) or " (no set=)") + (sg.group(2) or "") if sg else " none"))
    # the definition ROWS the tiny page lists (`P:L-E many_def` lines), not name occurrences elsewhere on the page (CodeRabbit #984)
    cd2 = re.search(r"<sigs [^>]*><!\[CDATA\[(.*?)\]\]>", t2, re.S)
    rows2 = len(re.findall(r"(?m)^\S+:\d+(?:-\d+)? many_def\b", cd2.group(1))) if cd2 else 0
    if sg and sg.group(1) == ' set="exact"' and rows2 < 20: no("(G5) a tiny page listing %d of 20 definition rows printed set=exact" % rows2)
else:
    print("  note (G5) 20 definitions: not a tiny page (the full page grades it) — not counted")
# (G5s) CodeRabbit #984: twelve definitions of one name on ONE line (one-line C++ structs): the tiny page lists one row there, so it
# is a floor naming the 11 it does not list — never exact by the shared path:line (red on 49b3af707: set="exact" grade="exact" and
# the lookup form's stop=), and defs:K counts the unlisted ones (the old count was every bodied definition, 12).
same = fixture("tiny-sameline", {"a.cpp": " ".join("struct S%d { int sameLineFn() { return %d; } };" % (i, i) for i in range(12))
                                 + "\nint useIt(S0& s)\n{\n    return s.sameLineFn();\n}\n"})
rc3, t3, _ = run(same, "Where is `sameLineFn` defined?", default_posture=True)
if ' shape="tiny"' in t3[:800]:
    tiny_seen += 1
    sg = re.search(r'<sigs shown="(\d+)" total="\d+"( set="[a-z]+")?( why="[^"]*")?', t3)
    rows3 = len(re.findall(r"(?m)^\S*a\.cpp:\d+", (re.search(r"<sigs [^>]*><!\[CDATA\[(.*?)\]\]>", t3, re.S) or re.match("()", "")).group(1)))
    print("  (G5s) tiny 12 same-line definitions: %s rows listed, sigs%s%s, stop=%s" % (rows3, sg.group(2) or " (no set=)", sg.group(3) or "", " stop=" in t3[:800]))
    if rows3 >= 12: no("(G5s) premise: the tiny page lists all 12 same-line definitions (nothing is unlisted)")
    elif not sg or sg.group(2) != ' set="floor"' or sg.group(3) != ' why="defs:%d"' % (12 - rows3): no("(G5s) %d of 12 same-line definitions listed: want set=floor why=defs:%d" % (rows3, 12 - rows3))
    elif " stop=" in t3[:800]: no("(G5s) a floor same-line page carries stop=")
else:
    no("(G5s) premise: the same-line where-defined question was not served the tiny page")
if tiny_seen and not arm_fail.get("G5") and not arm_fail.get("G5s"): ok("(G5) the tiny page grades the definitions it lists (%d tiny pages)" % tiny_seen)
# (G5n) TINY-NS-FULLGRADE (owner 12-04; found by cr984-r4, red on 49b3af707 and c58464b05): a namespace-qualified subject that does not
# exist (`nope::tinyAnswer`, the leaf defined only as real::tinyAnswer) is never graded exact, on any page — the tiny page, the default
# page 1 and the whole full page (the name-exact head graded the LEAF's definitions: grade="exact" with no stop=). Control: the same
# question about `real::tinyAnswer` still grades exact on at least one page (the fixture can grade).
nsfix = fixture("tiny-ns", {"real.cpp": "namespace real\n{\nint tinyAnswer(int x)\n{\n    return x + 1;\n}\n}\n",
                            "use.cpp": "namespace real\n{\nint tinyAnswer(int x);\n}\nint useAnswer()\n{\n    return real::tinyAnswer(2);\n}\n"})
ns_seen = [0, 0]
for posture in (dict(default_posture=True), dict(default_posture=True, routed=True), dict()):
    cn, tn, _ = run(nsfix, "Where is `nope::tinyAnswer` defined?", **posture)
    cr, tr, _ = run(nsfix, "Where is `real::tinyAnswer` defined?", **posture)
    # the answer's ROOT, whichever verb answered it (CodeRabbit #1009 #14: a routed answer may be a <defs> root, not <ctx>); a run
    # that failed or printed no root is no answer, never a pass (#15: the rc was discarded and an empty page carried no grade)
    rn = re.search(r"<(?![!?])[A-Za-z_][\w-]*\b[^>]*>", tn); rr = re.search(r"<(?![!?])[A-Za-z_][\w-]*\b[^>]*>", tr)
    rn = rn.group(0) if rn else ""; rr = rr.group(0) if rr else ""
    if cn != 0 or not rn or cr != 0 or not rr:
        no("(G5n) %s: a run failed or printed no answer root (nope:: rc=%d %dB, real:: rc=%d %dB)" % (posture or "whole full page", cn, len(tn), cr, len(tr)))
        continue
    gn = re.search(r' grade="([a-z]+)"', rn); sn = re.search(r'<sigs [^>]*set="([a-z]+)"', tn)
    print("  (G5n) %s: nope:: shape=%s grade=%s sigs set=%s stop=%s | real:: grade=%s" % (
        posture or "whole full page", (re.search(r' shape="(\w+)"', rn) or re.match("()", "")).group(1) or "full", gn.group(1) if gn else "-",
        sn.group(1) if sn else "-", " stop=" in rn, (re.search(r' grade="([a-z]+)"', rr) or re.match("()", "")).group(1) or "-"))
    ns_seen[0] += 1
    if (gn and gn.group(1) == "exact") or (sn and sn.group(1) == "exact") or " stop=" in rn:
        no("(G5n) `nope::tinyAnswer` (no such namespace) graded exact / stop= on the %s page" % (posture or "whole full"))
    if ' grade="exact"' in rr: ns_seen[1] += 1
if ns_seen[1] == 0: no("(G5n) premise: `real::tinyAnswer` graded exact on no page (the fixture cannot grade)")
elif not arm_fail.get("G5n"): ok("(G5n) a namespace-qualified subject that does not exist is never exact (%d pages; control exact on %d)" % tuple(ns_seen))

# ── (A9) CodeRabbit #866 round 3 (each red on the f2015f8cc binary) ────────────────────────────────────────────────────────────
# why= prints its kinds in one fixed vocabulary order, whichever file or family met them first
ORDER = ["defs", "zero", "cut", "by-name", "degraded", "lang", "hook", "declined", "value-use", "name-key", "macro", "type", "mention",
         "string-name", "unindexed", "unscanned", "chain", "unread"]
whys = [w for a in on.values() for w in re.findall(r'<(?:callers|sigs|reexports)\b[^>]* why="([^"]*)"', a)]
multi = [w for w in whys if "," in w]
bad = [w for w in whys if [ORDER.index(k.split(":")[0]) if k.split(":")[0] in ORDER else 99 for k in w.split(",")]
       != sorted(ORDER.index(k.split(":")[0]) if k.split(":")[0] in ORDER else 99 for k in w.split(","))]
print("  (A9) why= values seen %d, with several kinds %d" % (len(whys), len(multi)))
(ok if whys and not bad else no)("(A9) every why= lists its kinds in the fixed vocabulary order (out of order: %s)" % bad[:3])
# RIPWIRE_ANSWER_GRADE=off is off (it read as on), the same answer as --answer-grade=off
rc, a_envoff, e = run(defsfix, "only_def", extra_env={"RIPWIRE_ANSWER_GRADE": "off"})
rc2, a_argoff, _ = run(defsfix, "only_def", argv=("--answer-grade=off",))
(ok if rc == 0 and a_envoff == a_argoff and ' set="' not in a_envoff else no)("(A9) RIPWIRE_ANSWER_GRADE=off is the --answer-grade=off answer (rc=%d)" % rc)
# an explicit on where no grade can ride is refused (--format=candidates: new here; --json: its own guard refuses the flag, the
# arm's premise), and the same call without it answers
for extra in (["--json"], ["--format=candidates"]):
    p = subprocess.run([BIN, rx, "--no-cache", "--for=make", "--answer-grade=on"] + extra, capture_output=True, stdin=subprocess.DEVNULL, cwd=rx,
                       env={"PATH": os.environ["PATH"], "HOME": os.path.join(WORK, "home"), "TMPDIR": os.path.join(WORK, "tmp") + "/"})
    q = subprocess.run([BIN, rx, "--no-cache", "--for=make"] + extra, capture_output=True, stdin=subprocess.DEVNULL, cwd=rx,
                       env={"PATH": os.environ["PATH"], "HOME": os.path.join(WORK, "home"), "TMPDIR": os.path.join(WORK, "tmp") + "/"})
    (ok if p.returncode == 1 and not p.stdout and b"--answer-grade" in p.stderr and q.returncode == 0 and q.stdout else no)(
        "(A9) %s --answer-grade=on refused (rc=%d), %s alone answers (rc=%d)" % (extra[0], p.returncode, extra[0], q.returncode))
# a routed --for's <route next=> (the unrouted fallback) carries a spelled --answer-grade=off
p = subprocess.run([BIN, defsfix, "--no-cache", "--for=who calls `only_def`?", "--answer-grade=off"], capture_output=True, stdin=subprocess.DEVNULL, cwd=defsfix,
                   env={"PATH": os.environ["PATH"], "HOME": os.path.join(WORK, "home"), "TMPDIR": os.path.join(WORK, "tmp") + "/"})
route = re.search(r'<route [^>]*>', p.stdout.decode("utf8", "replace"))
(ok if route and "--no-verb-route" in route.group(0) and "--answer-grade=off" in route.group(0) else no)(
    "(A9) the routed answer's fallback next= carries --answer-grade=off: %s" % (route.group(0)[-160:] if route else "no <route> (premise)"))
# the word limit counts Unicode whitespace as Python's str.split() does: 25 words joined by U+00A0 are past 22, 22 ASCII words are not
for sep, n, want in (("\u00a0", 21, False), (" ", 18, True)):
    q = "Where does " + sep.join("zq%d" % i for i in range(n)) + " come from"
    rc, a, e = run(rx, q)
    m = re.match(r"<ctx\b[^>]*>", a); got = bool(m) and ' class="where-defined"' in m.group(0)
    (ok if m and got == want else no)("(A9) `where does` + %d words joined by %r: class=where-defined %s (want %s)" % (n + 4, sep, got, want))

# ── (A10) CodeRabbit #954 (each red on the 4df3479a3 binary) ───────────────────────────────────────────────────────────────────
s, w = callers_set(on.get("adv one ## paste of two on a line builds the name (A10)", ""))
(ok if s == "floor" and re.search(r"(^|,)name-key:1(,|$)", w) else no)("(A10) `do_ ## a ## b`: one matching paste is one site: why=%s (want name-key:1)" % w)
s, w = callers_set(on.get("adv Python parameter shadows an external import (A10)", ""))
(ok if s == "floor" and re.search(r"(^|,)declined:1(,|$)", w) else no)("(A10) `def indirect(q): q.refresh_widget()` beside `import external as q`: why=%s (want declined:1)" % w)
noshadow = fixture("noshadow", py_two("refresh_widget", "def refresh_widget(x):\n    return x\n",
                                      {"pkg/c.py": "import external as q\n\n\ndef indirect():\n    return q.refresh_widget()\n"}))
s, w = callers_set(run(noshadow, "refresh_widget")[1])
(ok if s == "exact" else no)("(A10) control: the same call with no parameter q keeps the import credit: set=%s (want exact)" % s)
# a budget answered without the fitter (--signatures-only): the grade rides only while est_tokens= stays within it
def est_of(a):
    m = re.search(r' est_tokens="(\d+)"', a); return int(m.group(1)) if m else None
# (a budget well above both prices: the same answer shape the probes below get, only the budget's own digits differ)
_, so_off, _ = run(defsfix, "only_def", env_off=True, argv=("--signatures-only", "--token-budget=1000"), unpaged_flag=False)
_, so_on, _ = run(defsfix, "only_def", argv=("--signatures-only", "--token-budget=1000"), unpaged_flag=False)
b_seen = []
if est_of(so_off) is None or est_of(so_on) is None or est_of(so_on) <= est_of(so_off) + 1:
    no("(A10) premise: --signatures-only --token-budget answers priced, the grade adding tokens (off %s on %s)" % (est_of(so_off), est_of(so_on)))
else:
    for B in (est_of(so_off) + 2, (est_of(so_off) + est_of(so_on)) // 2, est_of(so_on) - 2, est_of(so_on) + 20):
        rc, a, e = run(defsfix, "only_def", argv=("--signatures-only", "--token-budget=%d" % B), unpaged_flag=False)
        _, a_off, _ = run(defsfix, "only_def", env_off=True, argv=("--signatures-only", "--token-budget=%d" % B), unpaged_flag=False)
        graded = ' set="' in a
        b_seen.append((B, est_of(a), graded))
        if graded and est_of(a) > B:
            no("(A10) --signatures-only --token-budget=%d: graded at est_tokens=%s, past the budget" % (B, est_of(a)))
        if not graded and a != a_off:
            no("(A10) --signatures-only --token-budget=%d: ungraded but not the OFF answer" % B)
    print("  (A10) --signatures-only budgets (B, est_tokens, graded):", b_seen)
    if not any(g for _, _, g in b_seen) or all(g for _, _, g in b_seen):
        no("(A10) premise: the budgets did not both grade and refuse the grade (%s)" % b_seen)
    elif not arm_fail.get("A10"):
        ok("(A10) --signatures-only --token-budget: graded only within the budget, ungraded == OFF")
# <reexports> is a held block, priced outside the root's est_tokens=: its grade attributes do not move the root's price
_, rx_on, _ = run(rx3, "where is Gadget defined")
_, rx_off, _ = run(rx3, "where is Gadget defined", env_off=True)
ro, rf = re.search(r'<reexports\b[^>]*>', rx_on), re.search(r'<reexports\b[^>]*>', rx_off)
if not ro or not rf or ro.group(0) == rf.group(0) or est_of(rx_on) is None:
    no("(A10) premise: the re-export answer carries a graded <reexports> and an est_tokens=")
else:
    root_added = len(rx_on) - len(rx_off) - (len(ro.group(0)) - len(rf.group(0)))
    want, got = int(root_added / 2.5 + 0.5), est_of(rx_on) - est_of(rx_off)
    (ok if abs(got - want) <= 1 else no)("(A10) <reexports> grade bytes (%d) stay out of est_tokens=: est moved %d, the root-priced %d B price %d"
                                         % (len(ro.group(0)) - len(rf.group(0)), got, root_added, want))
# a spelled --answer-grade=off rides the <route next=> but is not counted toward the routed fit: 120 callers carry a page whose size
# would shrink by the flag's bytes
# (the head's size depends on the fixture's path, so several caller counts are tried; each must agree, and one must carry a page)
flagless = lambda x: re.sub(r' est_tokens="\d+"', "", x.replace(" --answer-grade=off", ""))
carried = []; rt_bad = []
for n in range(100, 150, 10):
    rt = fixture("routed%03d" % n, dict([("lib.c", "int rt_fn(int x)\n{\n    return x;\n}\n")] + [("c%03d.c" % i, "int rt_fn(int x);\nint caller_%03d(void)\n{\n    return rt_fn(%d);\n}\n" % (i, i)) for i in range(n)]))
    _, r_flag, _ = run(rt, "who calls `rt_fn`?", argv=("--answer-grade=off",), unpaged_flag=False, routed=True)
    _, r_env, _ = run(rt, "who calls `rt_fn`?", env_off=True, unpaged_flag=False, routed=True)
    if "<route " in r_env and ' page="1"' in r_env:
        carried.append(n)
    if flagless(r_flag) != flagless(r_env):
        rt_bad.append((n, "<route " in r_flag, "<route " in r_env))
print("  (A10) routed fixtures carrying a page: %s; flag != env-off at (n, routed flag, routed env): %s" % (carried, rt_bad))
if not carried:
    no("(A10) premise: no caller count routed with a carried page")
else:
    (ok if not rt_bad else no)("(A10) a routed answer under --answer-grade=off is the env-off answer, the flag and est_tokens= aside")

# ── (A11) CodeRabbit #968 (A11a/b/c red on the 547f96654 binary) ───────────────────────────────────────────────────────────
# a statement after `;` on an import line is not part of the import: its call is judged as a call (not an import binding)
semi = fixture("importsemi", py_two("load_config", "def load_config():\n    return 1\n",
                                    {"pkg/c.py": "def boot(obj):\n    import os; obj.load_config()\n    return os\n"}))
s, w = callers_set(run(semi, "load_config")[1])
(ok if s == "floor" else no)("(A11a) `import os; obj.load_config()`: the call after `;` is not an import binding: set=%s why=%s (want floor)" % (s, w))
# an attribute named like an import (`obj.pkg`) is not the imported module: no external-call credit
attr = fixture("attrq", py_two("refresh_widget", "def refresh_widget(x):\n    return x\n",
                               {"pkg/c.py": "import external as q\n\n\ndef indirect(obj):\n    return obj.q.refresh_widget()\n"}))
s, w = callers_set(run(attr, "refresh_widget")[1])
(ok if s == "floor" else no)("(A11b) `obj.q.refresh_widget()` beside `import external as q`: set=%s why=%s (want floor; control (A10) noshadow is exact)" % (s, w))
# one value use is one unproven site: the callers verb's value rows and the literal scan do not both count it
vu = fixture("valueuse", c_two("vu_fn", {"v.c": "int vu_fn(int x);\nint (*fp)(int);\nvoid set_fp(void)\n{\n    fp = vu_fn;\n}\n"}))
s, w = callers_set(run(vu, "vu_fn")[1])
(ok if s == "floor" and re.search(r"(^|,)value-use:1(,|$)", w) else no)("(A11c) one `fp = vu_fn;` value use: why=%s (want value-use:1)" % w)
# the grade on a routed answer's carried page never changes the rows: the ON answer minus the grade is the env-off answer
rt_on_bad = []; rt_on_carried = []
for n in range(100, 150, 10):
    rt = os.path.join(WORK, "routed%03d" % n)
    _, r_on, _ = run(rt, "who calls `rt_fn`?", unpaged_flag=False, routed=True)
    _, r_env, _ = run(rt, "who calls `rt_fn`?", env_off=True, unpaged_flag=False, routed=True)
    if "<route " in r_on and ' page="1"' in r_on and 'set="' in r_on:
        rt_on_carried.append(n)
    if ungrade(r_on) != r_env:
        rt_on_bad.append(n)
print("  (A11d) routed graded fixtures carrying a page: %s; ON minus the grade != env-off at: %s" % (rt_on_carried, rt_on_bad))
if not rt_on_carried:
    no("(A11d) premise: no graded routed answer carried a page")
else:
    (ok if not rt_on_bad else no)("(A11d) a routed answer's grade (its carried page's too) moves no row: ON minus the grade is the env-off answer")


# (A12) audit 1227 F1: the zero path runs the unindexed-file scan (answergrade.h gradeCallerSet)
z = fixture("zerounind", {
    "src/core.c": "int only_big(int v) { return v + 1; }\nint only_hs(int v) { return v + 2; }\nint lonely_zz(int v) { return v + 3; }\n",
    "src/big.c": "int big_caller(int v) { return only_big(v); }\n" + ("/* pad */\n" * 430000),   # 4.3 MB: over the default 4 MB crawl ceiling
    "src/other.hs": "main = print (only_hs 3)\n"})
def zcallers(sym, mcp=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    if not mcp:
        p = subprocess.run([BIN, z, "--no-cache", "--callers=" + sym], cwd=z, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
        m = re.search(r"<callers\b[^>]*>", re.sub(r"<!--.*?-->", "", p.stdout.decode("utf8", "replace"), flags=re.S))
        t = m.group(0) if m else ""
        g = lambda k: (re.search(r' %s="([^"]*)"' % k, t) or [None, None])[1]
        return g("count"), g("set"), g("why")
    req = ('{"jsonrpc":"2.0","id":1,"method":"initialize"}\n'
           '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"find_referencing_symbols","arguments":{"path":"%s","symbol":"%s"}}}\n' % (z, sym))
    p = subprocess.run([BIN, "--mcp"], input=req.encode(), env=env, capture_output=True, timeout=300)
    txt = ""
    for line in p.stdout.decode("utf8", "replace").splitlines():
        if '"id":2' in line:
            try: txt = json.loads(line)["result"]["content"][0]["text"]
            except Exception: txt = line
    g = lambda k: (lambda m: m and (m.group(1) if m.group(1) is not None else m.group(2)))(re.search(r'"%s":(?:"([^"]*)"|([^,}]*))' % k, txt))
    return g("count"), g("set"), g("why")
import json
judged = 0
for sym, where in (("only_big", "an oversize .c"), ("only_hs", "a .hs file")):
    for mcp in (False, True):
        c, st, w = zcallers(sym, mcp)
        judged += 1
        lbl = "MCP find_referencing_symbols" if mcp else "--callers"
        (ok if c == "0" and st == "floor" and w and re.search(r"(^|,)unindexed:1(,|$)", w) and re.search(r"(^|,)zero(,|$)", w) else no)(
            "(A12) %s=%s, sole caller in %s: count=%s set=%s why=%s (want 0 / floor / zero,unindexed:1)" % (lbl, sym, where, c, st, w))
c, st, w = zcallers("lonely_zz"); judged += 1
(ok if c == "0" and st == "floor" and w == "zero" else no)("(A12) control --callers=lonely_zz (a true zero): count=%s set=%s why=%s (want why=zero exactly)" % (c, st, w))
print("  (A12) premise: zero answers judged=%d" % judged)
if judged < 5: no("(A12) premise: fewer than 5 zero answers judged")

# (A13) R2: which unindexed files the scan reads (answergrade.h unindexedSites; lintrules.h kUnindexedCodeExts)
pad_json = '{"rows": [' + ",".join(['{"k": "pad%d"}' % i for i in range(160000)]) + ']}\n'   # > 4 MB: an oversize data file
n13 = fixture("noise13", {
    "src/core.c": "".join("int %s(int v) { return v + %d; }\n" % (f, i) for i, f in enumerate(
        ("in_lock", "in_snap", "in_env", "in_html", "in_json", "in_scm", "handler", "via_hs", "via_big"))),
    "yarn.lock": "in_lock@^1.0.0:\n  version \"1.0.0\"\n",
    "test/__snapshots__/a.test.js.snap": "exports[`renders in_snap 1`] = `<div>in_snap</div>`;\n",
    ".env.sample": "in_env=1\n",
    "web/index.html": "<script>var a=in_html(1);</script>\n",
    "bench/data.json": pad_json.replace('"pad7"', '"in_json"'),
    "queries/tags.scm": "((identifier) @name (#eq? @name \"in_scm\"))\n",
    "tools/client.el": "(defun run () (fetch-http-handler 3))\n",
    "src/other.hs": "main = print (via_hs 3)\n",
    "src/big.c": "int big13(int v) { return via_big(v); }\n" + ("/* pad */\n" * 430000)})
z = n13
judged13 = 0
for sym, where in (("in_lock", "yarn.lock"), ("in_snap", "a jest .snap"), ("in_env", ".env.sample"), ("in_html", "an .html"),
                   ("in_json", "an oversize .json"), ("in_scm", "a .scm query"), ("handler", "fetch-http-handler in a .el")):
    c, st, w = zcallers(sym); judged13 += 1
    (ok if c == "0" and w == "zero" else no)("(A13) --callers=%s, named only in %s: count=%s why=%s (want why=zero exactly: not code)" % (sym, where, c, w))
for sym, where in (("via_hs", "a .hs file"), ("via_big", "an oversize .c")):
    c, st, w = zcallers(sym); judged13 += 1
    (ok if c == "0" and w and re.search(r"(^|,)unindexed:1(,|$)", w) else no)("(A13) --callers=%s, called from %s: why=%s (want unindexed:1 kept)" % (sym, where, w))
print("  (A13) premise: answers judged=%d" % judged13)
if judged13 < 8: no("(A13) premise: fewer than 8 answers judged")

def rootattrs(argv, repo, tag):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    p = subprocess.run([BIN, repo, "--no-cache"] + argv, cwd=repo, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    out = p.stdout.decode("utf8", "replace")
    m = re.search(r"<%s\b[^>]*>" % tag, re.sub(r"<!--.*?-->", "", out, flags=re.S))
    return dict(re.findall(r' ([a-z_]+)="([^"]*)"', m.group(0))) if m else {}, out

# (A14) the crawl's 500-row unsupported cap: the zero scan's own candidate class is not subject to it
capfiles = {"many/f%03d.hs" % i: "main = print %d\n" % i for i in range(600)}
capfiles.update({"src/core.c": "int r_cap0(int v) { return v + 1; }\n", "src/zz_last.hs": "main = print (r_cap0 3)\n"})
z = fixture("cap14", capfiles)
c, st, w = zcallers("r_cap0")
(ok if c == "0" and w and re.search(r"(^|,)unindexed:1(,|$)", w) and re.search(r"(^|,)zero(,|$)", w) and "unread" not in w else no)(
    "(A14a) --callers=r_cap0, sole .hs caller among 600 .hs files: count=%s why=%s (want zero,unindexed:1: the caller is read)" % (c, w))
toxfiles = {"notes/n%04d.txt" % i: "note %d\n" % i for i in range(1200)}
toxfiles.update({("zz/t%02d.ini" % i if i else "tox.ini"): "[tox]\nenvlist = py3%d\n" % i for i in range(10)})
toxfiles.update({"src/core.c": "int dead_fn(int v) { return v + 1; }\n"})
z = fixture("tox14", toxfiles)
sk, _ = rootattrs(["--skipped"], z, "skipped")
(ok if sk.get("rows_capped") == "1" and sk.get("unsupported_ext") == "1210" else no)(
    "(A14b) premise: --skipped rows_capped=%s unsupported_ext=%s (want 1 / 1210: the 500-row cap is hit)" % (sk.get("rows_capped"), sk.get("unsupported_ext")))
c, st, w = zcallers("dead_fn")
(ok if c == "0" and w == "zero" else no)("(A14b) --callers=dead_fn, 1200 .txt + 10 .ini naming nothing: count=%s why=%s (want why=zero exactly)" % (c, w))
ra, _ = rootattrs(["--safe-delete=dead_fn"], z, "safe-delete")
(ok if ra.get("risk") == "none-found" and "callers_why" not in ra else no)(
    "(A14b) --safe-delete=dead_fn: risk=%s callers_why=%s (want none-found, no callers_why)" % (ra.get("risk"), ra.get("callers_why")))
ra, _ = rootattrs(["--impact=dead_fn"], z, "impact")
(ok if ra and "unindexed_candidates_capped" not in ra else no)("(A14b) --impact=dead_fn: unindexed_candidates_capped=%s (want absent)" % ra.get("unindexed_candidates_capped"))
honest = {"many/f%04d.hs" % i: "main = print %d\n" % i for i in range(5001)}
honest.update({"src/core.c": "int r_cap1(int v) { return v + 1; }\n"})
z = fixture("cap14c", honest)
c, st, w = zcallers("r_cap1")
(ok if c == "0" and w and re.search(r"(^|,)unread(,|$)", w) and re.search(r"(^|,)zero(,|$)", w) else no)(
    "(A14c) --callers=r_cap1, 5001 .hs files (over the code-row ceiling): count=%s why=%s (want zero + unread)" % (c, w))
ra, _ = rootattrs(["--safe-delete=r_cap1"], z, "safe-delete")
(ok if ra.get("risk") == "possible-callers" and "unread" in ra.get("callers_why", "") else no)(
    "(A14c) --safe-delete=r_cap1: risk=%s callers_why=%s (want possible-callers, unread)" % (ra.get("risk"), ra.get("callers_why")))
ra, _ = rootattrs(["--impact=r_cap1"], z, "impact")
(ok if ra.get("unindexed_candidates_capped") == "1" and "stop" not in ra else no)(
    "(A14c) --impact=r_cap1: unindexed_candidates_capped=%s stop=%s (want 1, none)" % (ra.get("unindexed_candidates_capped"), ra.get("stop")))

# (A15) multi-definition names and overloads are graded through the same scan
z = fixture("multi15", {
    "src/multi_a.c": "static int r_multi(int v) { return v + 1; }\nstatic int r_mctl(int v) { return v; }\n",
    "src/multi_b.c": "static int r_multi(int v) { return v + 2; }\nstatic int r_mctl(int v) { return v; }\n",
    "src/over.cpp": "int r_over(int v) { return v; }\ndouble r_over(double v) { return v; }\nint r_octl(int v) { return v; }\ndouble r_octl(double v) { return v; }\n",
    "src/other.hs": "main = print (r_multi 1) >> print (r_over 2)\n"})
judged15 = 0
for sym, what in (("r_multi", "two .c definitions"), ("r_over", "a C++ overload pair")):
    c, st, w = zcallers(sym); judged15 += 1
    (ok if c == "0" and st == "floor" and w and re.search(r"(^|,)unindexed:1(,|$)", w) else no)(
        "(A15) --callers=%s (%s), called only from a .hs file: count=%s set=%s why=%s (want floor, unindexed:1)" % (sym, what, c, st, w))
for sym in ("r_mctl", "r_octl"):
    c, st, w = zcallers(sym); judged15 += 1
    (ok if c == "0" and not (w and "unindexed" in w) else no)("(A15) control --callers=%s (named nowhere else): count=%s set=%s why=%s (want no unindexed)" % (sym, c, st, w))
if judged15 < 4: no("(A15) premise: fewer than 4 answers judged")

# (A16) G: the follow-up of a zero floored on unindexed sites is the literal grep that lists them
ra, _ = rootattrs(["--callers=via_hs"], n13, "callers")
(ok if ra.get("next") == "--grep=via_hs" else no)("(A16) --callers=via_hs (a .hs caller): next=%s (want --grep=via_hs)" % ra.get("next"))
ra, _ = rootattrs(["--safe-delete=via_hs"], n13, "safe-delete")
(ok if ra.get("next") == "--grep=via_hs" else no)("(A16) --safe-delete=via_hs: next=%s (want --grep=via_hs)" % ra.get("next"))
_, gout = rootattrs(["--grep=via_hs"], n13, "grep")
(ok if "other.hs" in gout else no)("(A16) premise: --grep=via_hs lists the .hs line (other.hs in the answer: %s)" % ("other.hs" in gout))
env16 = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
env16.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
req = ('{"jsonrpc":"2.0","id":1,"method":"initialize"}\n'
       '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"find_referencing_symbols","arguments":{"path":"%s","symbol":"via_hs"}}}\n' % n13)
mp = subprocess.run([BIN, "--mcp"], input=req.encode(), env=env16, capture_output=True, timeout=300).stdout.decode("utf8", "replace")
(ok if '--grep=via_hs' in mp else no)("(A16) MCP find_referencing_symbols via_hs: next names --grep=via_hs (%s)" % ('--grep=via_hs' in mp))
ra, _ = rootattrs(["--callers=in_lock"], n13, "callers")
(ok if ra.get("next") == "--uses=in_lock" else no)("(A16) control --callers=in_lock (no unindexed site): next=%s (want --uses=in_lock)" % ra.get("next"))

# (A17) the pre-existing path (indexed callers) keeps the whole unsupported set; the zero path reads code, Cython included
z = fixture("pre17", {
    "pkg/lib.py": "def y_pyx(v):\n    return v\n\ndef y_hbs(v):\n    return v\n\ndef y_ctl(v):\n    return v\n\ndef z_pyx(v):\n    return v\n\ndef z_hbs(v):\n    return v\n",
    "pkg/use.py": "from pkg.lib import y_pyx, y_hbs, y_ctl\n\ndef use_all(v):\n    return y_pyx(v) + y_hbs(v) + y_ctl(v)\n",
    "pkg/fast.pyx": "def go():\n    return y_pyx(1) + z_pyx(2)\n",
    "web/page.hbs": "<p>{{y_hbs 1}} {{z_hbs 2}}</p>\n"})
judged17 = {"pre": 0, "zero": 0, "ctl": 0}
for sym, where, arm in (("y_pyx", "a .pyx file", "A17a"), ("y_hbs", "a .hbs template", "A17b")):
    ra, _ = rootattrs(["--callers=" + sym], z, "callers")
    judged17["pre"] += 1 if ra.get("count") == "1" else 0
    (ok if ra.get("count") == "1" and ra.get("set") == "floor" and re.search(r"(^|,)unindexed:1(,|$)", ra.get("why", "")) and "stop" not in ra else no)(
        "(%s) --callers=%s, one indexed caller + one in %s: count=%s set=%s why=%s stop=%s (want floor, unindexed:1, no stop)" % (
            arm, sym, where, ra.get("count"), ra.get("set"), ra.get("why"), ra.get("stop")))
ra, _ = rootattrs(["--callers=y_ctl"], z, "callers")
judged17["ctl"] += 1 if ra.get("count") == "1" else 0
(ok if ra.get("set") == "exact" and "stop" in ra else no)("(A17) twin --callers=y_ctl, the same indexed caller and no other mention: set=%s stop=%s (want exact + stop)" % (
    ra.get("set"), "stop" in ra))
c, st, w = zcallers("z_pyx"); judged17["zero"] += 1 if c == "0" else 0
(ok if c == "0" and st == "floor" and w and re.search(r"(^|,)unindexed:1(,|$)", w) else no)("(A17c) --callers=z_pyx, sole caller in a .pyx file: count=%s set=%s why=%s (want floor, zero,unindexed:1)" % (c, st, w))
c, st, w = zcallers("z_hbs"); judged17["zero"] += 1 if c == "0" else 0
(ok if c == "0" and w == "zero" else no)("(A17d) --callers=z_hbs, named only in a .hbs template: count=%s why=%s (want why=zero exactly)" % (c, w))
print("  (A17) premise: judged pre=%(pre)d zero=%(zero)d ctl=%(ctl)d" % judged17)
if min(judged17.values()) == 0: no("(A17) premise: a shape was not judged (indexed caller count or zero not as built)")

# refusals (house shape: exit 1, empty stdout, one stderr sentence)
for argv, what in ((["--answer-grade=maybe"], "a bad value"), (["--answer-grade="], "an empty value")):
    p = subprocess.run([BIN, rx, "--for=make"] + argv, capture_output=True, stdin=subprocess.DEVNULL, cwd=rx,
                       env={"PATH": os.environ["PATH"], "HOME": os.path.join(WORK, "home"), "TMPDIR": os.path.join(WORK, "tmp") + "/"})
    (ok if p.returncode == 1 and not p.stdout and b"answer-grade" in p.stderr else no)("(A0) --answer-grade refused on %s (rc=%d)" % (what, p.returncode))
p = subprocess.run([BIN, rx, "--answer-grade=off"], capture_output=True, stdin=subprocess.DEVNULL, cwd=rx,
                   env={"PATH": os.environ["PATH"], "HOME": os.path.join(WORK, "home"), "TMPDIR": os.path.join(WORK, "tmp") + "/"})
(ok if p.returncode == 1 and not p.stdout and b"answer-grade" in p.stderr else no)("(A0) --answer-grade refused without --for / --callers / --defs / --grep (rc=%d)" % p.returncode)
sys.exit(fail[0])
PY
rc=$?
[ $rc -eq 0 ] && echo "answergradecheck: PASS" || echo "answergradecheck: FAIL"
exit $rc

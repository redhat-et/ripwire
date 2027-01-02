#!/usr/bin/env bash
# callerrangecheck.sh — CALLER-RANGE (owner 12-01: most edits happen at a USE site, not where the symbol is defined): a --callers
# row carries the caller's END line e= beside the start line its p= already has, and a --uses row carries in_at="L-E", the lines of
# the in_id= symbol it sits inside (on that symbol's first row of the page), so the pre-edit Read at the edit site can be ONE ranged
# Read of exactly the enclosing function. e= is serialize.h's defEndLine, the same value a --for sigs row prints: absent when the
# extent is not known (a module-scope owner, a doc, an extent_suspect span), never 0 and never a guess.
#
# ARMS — each counts what it checked and FAILS on a zero count; NEW arms are red on a binary without the attributes, UNCHANGED
# invariants are proven against the RIPWIRE_NO_CALLER_RANGE=1 twin of the same binary (the kill switch).
#   (R0)  presence: on the fixture, --callers of each language's target (C++, Python, TypeScript, Rust, Go) has >= 3 rows, and the
#         Python answer has a module-scope (t="modscope") row (else R2 is vacuous)
#   (R1)  NEW. known-count: every caller row of a function or method carries e= equal to the generator's own last line, and its p=
#         line equals the generator's name line (unchanged) — every language
#   (R2)  NEW. honesty: the module-scope caller row carries NO e=, and its --uses row carries NO in_at=
#   (R3)  UNCHANGED invariant: the answer with e= / in_at= and the one new legend clause removed is byte-identical to the
#         RIPWIRE_NO_CALLER_RANGE=1 twin (row order, count=, shown=, every other attribute) — --callers and --uses, every language,
#         the default (compact) and the full legend — and the twin carries neither attribute (the kill switch is complete)
#   (R4)  NEW. uses: each in_id= symbol of the fixture's --uses answers carries in_at= on its FIRST row of the page and on no later
#         one, the value the generator's name line to last line; the two-site holder method is the dedup case (>= 1 per language)
#   (R5)  NEW. legend: an answer whose rows carry e= defines it (the "e= on a caller row" clause), one whose rows carry in_at=
#         defines it; the --callers answer of a symbol whose only caller is module scope carries no e= clause (present-only)
#   (R6)  real code: on this repo's src/, --callers=defEndLine has >= 3 rows with e=, each e= >= its p= line and the source line e=
#         names closes a C++ body (holds a '}')
#   (R7)  well-formed (xmllint) and deterministic (two runs byte-identical) on every answer above
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" callerrangecheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "callerrangecheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "callerrangecheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "callerrangecheck: BIN=$BIN"
cd "$ROOT" || exit 2
unset RIPWIRE_NO_CALLER_RANGE RIPWIRE_USES_GROUP   # flat rows: grouping (in= for in_id=, merged sites) is usesgroupcheck.sh's

mkdir -p "$WORK/fx"
python3 - "$WORK/fx" "$WORK/truth.json" <<'PY'
import json, os, sys
d, out = sys.argv[1], sys.argv[2]
files = {
"rg.cpp": """int cpp_target(int x)
{
    return x + 1;
}

int cpp_caller_a(int v)
{
    int y = cpp_target(v);
    return y;
}

struct CppHolder
{
    int run(int v)
    {
        int a = cpp_target(v);
        int b = cpp_target(a);
        return b;
    }
};

int cpp_caller_c(int v) { return cpp_target(v) * 2; }
""",
"rg.py": """def py_target(x):
    return x + 1


def py_caller_a(v):
    y = py_target(v)
    return y


class PyHolder:
    def run(self, v):
        a = py_target(v)
        b = py_target(a)
        return b


def py_caller_c(v):
    w = v * 2
    return py_target(w)


py_target(3)
""",
"rg.ts": """export function ts_target(x: number): number {
  return x + 1;
}

export function tsCallerA(v: number): number {
  const y = ts_target(v);
  return y;
}

export class TsHolder {
  run(v: number): number {
    const a = ts_target(v);
    const b = ts_target(a);
    return b;
  }
}

export function tsCallerC(v: number): number {
  return ts_target(v) * 2;
}
""",
"rg.rs": """pub fn rs_target(x: i32) -> i32 {
    x + 1
}

pub fn rs_caller_a(v: i32) -> i32 {
    let y = rs_target(v);
    y
}

pub struct RsHolder;

impl RsHolder {
    pub fn run(&self, v: i32) -> i32 {
        let a = rs_target(v);
        let b = rs_target(a);
        b
    }
}

pub fn rs_caller_c(v: i32) -> i32 {
    rs_target(v) * 2
}
""",
"rg.go": """package rg

func goTarget(x int) int {
	return x + 1
}

func goCallerA(v int) int {
	y := goTarget(v)
	return y
}

type GoHolder struct{}

func (h GoHolder) Run(v int) int {
	a := goTarget(v)
	b := goTarget(a)
	return b
}

func goCallerC(v int) int {
	return goTarget(v) * 2
}
""",
}
# each caller: (name, a substring of its name line, a substring of its last line) — the last line found AFTER the name line
callers = {
"rg.cpp": [("cpp_caller_a", "int cpp_caller_a(", "}"), ("run", "int run(", "    }"), ("cpp_caller_c", "int cpp_caller_c(", "int cpp_caller_c(")],
"rg.py":  [("py_caller_a", "def py_caller_a(", "return y"), ("run", "def run(", "return b"), ("py_caller_c", "def py_caller_c(", "return py_target(w)")],
"rg.ts":  [("tsCallerA", "function tsCallerA(", "}"), ("run", "run(v", "  }"), ("tsCallerC", "function tsCallerC(", "}")],
"rg.rs":  [("rs_caller_a", "fn rs_caller_a(", "}"), ("run", "fn run(", "    }"), ("rs_caller_c", "fn rs_caller_c(", "}")],
"rg.go":  [("goCallerA", "func goCallerA(", "}"), ("Run", ") Run(", "}"), ("goCallerC", "func goCallerC(", "}")],
}
target = {"rg.cpp": "cpp_target", "rg.py": "py_target", "rg.ts": "ts_target", "rg.rs": "rs_target", "rg.go": "goTarget"}
truth = {}
for f, src in files.items():
    open(os.path.join(d, f), "w").write(src)
    lines = src.split("\n")
    rows = {}
    for name, head, tail in callers[f]:
        l = next(i for i, t in enumerate(lines) if head in t)
        e = l if head == tail else next(i for i in range(l + 1, len(lines)) if lines[i].startswith(tail) or (tail in lines[i] and not tail.startswith(" ") and tail != "}"))
        rows[name] = [l + 1, e + 1]
    truth[f] = {"target": target[f], "rows": rows}
json.dump(truth, open(out, "w"))
PY
[ -s "$WORK/truth.json" ] || { echo "  FAIL  the fixture generator wrote no truth"; exit 1; }

# run NAME VERB SYM [flags]: the answer (.on), its kill-switch twin (.off), a second run (.on2)
run(){ name="$1"; verb="$2"; sym="$3"; shift 3
    "$BIN" "$WORK/fx" --no-cache "--$verb=$sym" "$@" >"$WORK/$name.on" 2>/dev/null
    "$BIN" "$WORK/fx" --no-cache "--$verb=$sym" "$@" >"$WORK/$name.on2" 2>/dev/null
    RIPWIRE_NO_CALLER_RANGE=1 "$BIN" "$WORK/fx" --no-cache "--$verb=$sym" "$@" >"$WORK/$name.off" 2>/dev/null; }
for lang in cpp py ts rs go; do
    sym="$( python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["rg."+sys.argv[2]]["target"])' "$WORK/truth.json" "$lang" )"
    run "c_$lang"  callers "$sym"
    run "cc_$lang" callers "$sym" --legend=full
    run "u_$lang"  uses    "$sym"
    run "uc_$lang" uses    "$sym" --legend=full
done
# R5's present-only negative: a function whose ONLY caller is module scope
cat >"$WORK/fx/rg_mod.py" <<'PY'
def mod_only_target(x):
    return x


mod_only_target(1)
PY
run c_modonly callers mod_only_target
# R6: this repo's own C++
"$BIN" src --no-cache --callers=defEndLine >"$WORK/src.on" 2>/dev/null
"$BIN" src --no-cache --callers=defEndLine >"$WORK/src.on2" 2>/dev/null

python3 - "$WORK" "$ROOT" <<'PY'
import json, os, re, sys
W, ROOT = sys.argv[1], sys.argv[2]
truth = json.load(open(os.path.join(W, "truth.json")))
fail = 0
def ok(m): print("  PASS  " + m)
def no(m):
    global fail; fail = 1; print("  FAIL  " + m)
def rd(n):
    p = os.path.join(W, n)
    return open(p, encoding="utf-8", errors="replace").read() if os.path.exists(p) else ""
ATTR = re.compile(r'(\w+)="([^"]*)"')
def rows(txt, tag):
    txt = re.sub(r'<!--.*?-->', '', txt, flags=re.S)
    return [dict(ATTR.findall(m.group(1))) for m in re.finditer(r'<' + tag + r' ([^>]*?)/?>', txt)]
def last(n): return re.split(r"\.|::", n)[-1]
langs = ["cpp", "py", "ts", "rs", "go"]
E_CLAUSE, IN_CLAUSE = "so p= to e= is one ranged Read", "in_id='s name line to last line"   # in the full clause and the compact term

# R0 presence
for lg in langs:
    r = rows(rd("c_%s.on" % lg), "s")
    (ok if len(r) >= 3 else no)("(R0) %s --callers has %d rows (>= 3)" % (lg, len(r)))
mods = [r for r in rows(rd("c_py.on"), "s") if r.get("t") == "modscope"]
(ok if mods else no)("(R0) the Python --callers answer has %d module-scope row(s) (>= 1)" % len(mods))

# R1 known-count: e= and p= line against the generator, every language
for lg in langs:
    t = truth["rg." + lg]["rows"]; seen = 0; bad = []
    for r in rows(rd("c_%s.on" % lg), "s"):
        if r.get("t") == "modscope":
            continue
        want = t.get(last(r.get("n", "")))
        if want is None:
            bad.append("unexpected row n=%s" % r.get("n")); continue
        seen += 1
        line = r.get("p", "").rsplit(":", 1)[-1]
        if line != str(want[0]) or r.get("e") != str(want[1]):
            bad.append("n=%s p-line=%s e=%s want %d-%d" % (r.get("n"), line, r.get("e"), want[0], want[1]))
    if seen == 0: no("(R1) %s: zero caller rows checked" % lg)
    elif bad: no("(R1) %s: %s" % (lg, "; ".join(bad)))
    else: ok("(R1) %s: all %d caller rows carry e= = the generator's last line, p= its name line" % (lg, seen))

# R2 honesty: module scope has no range
if not mods: no("(R2) zero module-scope rows checked")
elif any("e" in r for r in mods): no("(R2) a module-scope caller row carries e=")
else: ok("(R2) %d module-scope caller row(s) carry no e=" % len(mods))
modu = [u for u in rows(rd("u_py.on"), "u") if "<file-scope>" in u.get("in_id", "") or u.get("in_id", "").endswith("&lt;file-scope&gt;")]
if not modu: no("(R2) zero module-scope --uses rows checked")
elif any("in_at" in u for u in modu): no("(R2) a module-scope --uses row carries in_at=")
else: ok("(R2) %d module-scope --uses row(s) carry no in_at=" % len(modu))

# R3 unchanged invariant vs the kill-switch twin
def strip(txt):
    txt = re.sub(r'(<s [^>]*?p="[^"]*") e="\d+"', r'\1', txt)
    return re.sub(r' in_at="\d+-\d+"', '', txt)
checked = 0
for lg in langs + ["modonly"]:
    for kind in (["c", "cc", "u", "uc"] if lg != "modonly" else ["c"]):
        on, off = rd("%s_%s.on" % (kind, lg)), rd("%s_%s.off" % (kind, lg))
        if not on or not off:
            no("(R3) %s_%s: an empty answer" % (kind, lg)); continue
        checked += 1
        if ' e="' in off and kind in ("c", "cc") and re.search(r'<s [^>]*? e="', off) or "in_at=" in off:
            no("(R3) %s_%s: the RIPWIRE_NO_CALLER_RANGE=1 twin still carries the attribute" % (kind, lg)); continue
        s = strip(on)
        if s == off:
            continue
        # the only other difference allowed: ONE inserted legend clause defining the attribute
        i = 0
        while i < min(len(s), len(off)) and s[i] == off[i]: i += 1
        j = 0
        while j < min(len(s), len(off)) - i and s[-1 - j] == off[-1 - j]: j += 1
        ins, rem = s[i:len(s) - j], off[i:len(off) - j]
        if rem == "" and (E_CLAUSE in ins or IN_CLAUSE in ins) and "-->" not in ins and i < s.find("-->"):
            continue
        no("(R3) %s_%s differs from its twin beyond the attribute and its legend clause: +%r -%r" % (kind, lg, ins[:160], rem[:160]))
(ok if checked >= 21 else no)("(R3) %d answers: attribute + clause removed == the kill-switch twin byte for byte (>= 21 checked)" % checked)

# R4 uses: in_at on each in_id's first row of the page, never on a later one; value from the generator
dedup = 0; seen = 0
for lg in langs:
    t = truth["rg." + lg]["rows"]; first = {}; bad = []
    for u in rows(rd("u_%s.on" % lg), "u"):
        iid = u.get("in_id", "")
        name = last(iid.split("::")[-1]) if iid else ""
        if not iid or "file-scope" in iid or name not in t:
            continue
        seen += 1
        if iid in first:
            first[iid] += 1
            if "in_at" in u: bad.append("a later row of %s carries in_at=" % iid)
            continue
        first[iid] = 1
        want = "%d-%d" % tuple(t[name])
        if u.get("in_at") != want: bad.append("first row of %s in_at=%s want %s" % (iid, u.get("in_at"), want))
    dups = sum(1 for v in first.values() if v >= 2)
    dedup += dups
    if not first: no("(R4) %s: zero in_id rows checked" % lg)
    elif dups == 0: no("(R4) %s: no in_id with two sites (the dedup case is vacuous)" % lg)
    elif bad: no("(R4) %s: %s" % (lg, "; ".join(bad)))
    else: ok("(R4) %s: %d enclosing symbols, in_at= once each with the generator's range, %d with a repeated site" % (lg, len(first), dups))
(ok if seen >= 15 and dedup >= 5 else no)("(R4) %d use rows checked, %d dedup cases (>= 15, >= 5)" % (seen, dedup))

# R5 legend present-only: an answer carrying the attribute defines it; one not carrying it pays no clause
n = 0; n5bad = False
for lg in langs:
    for kind, clause, attr in (("c", E_CLAUSE, "e"), ("cc", E_CLAUSE, "e"), ("u", IN_CLAUSE, "in_at"), ("uc", IN_CLAUSE, "in_at")):
        txt = rd("%s_%s.on" % (kind, lg))
        carries = any(attr in r for r in rows(txt, "s" if attr == "e" else "u"))
        if carries and clause not in txt: no("(R5) %s_%s carries %s= but not its clause %r" % (kind, lg, attr, clause)); n5bad = True
        elif not carries and clause in txt: no("(R5) %s_%s carries the %s= clause with no such row" % (kind, lg, attr)); n5bad = True
        elif carries: n += 1
mo = rd("c_modonly.on")
mrows = rows(mo, "s")
if not mrows: no("(R5) the module-scope-only answer has zero rows")
elif any("e" in r for r in mrows) or E_CLAUSE in mo: no("(R5) the module-scope-only answer carries e= or its clause")
elif n < 20: no("(R5) only %d answers carry the attribute and define it (>= 20)" % n)
elif n5bad: no("(R5) an answer's legend disagrees with its rows (above)")
else: ok("(R5) %d answers define what they carry; the module-scope-only answer (%d rows) pays no clause" % (n, len(mrows)))

# R6 real code
src = rd("src.on"); good = 0; bad = []
for r in rows(src, "s"):
    if "e" not in r: continue
    p, l = r["p"].rsplit(":", 1)
    path = os.path.join(ROOT, "src", p) if not os.path.isabs(p) else p
    try: lines = open(path, encoding="utf-8", errors="replace").read().split("\n")
    except OSError: bad.append("unreadable " + p); continue
    e = int(r["e"])
    if e < int(l) or e > len(lines) or "}" not in lines[e - 1]: bad.append("%s e=%d" % (r["p"], e))
    else: good += 1
if bad: no("(R6) src: " + "; ".join(bad[:5]))
elif good < 3: no("(R6) src: only %d rows with e= (>= 3)" % good)
else: ok("(R6) src --callers=defEndLine: %d rows, each e= >= its line and closing a body" % good)

# R7 well-formed + deterministic
import subprocess
names = sorted(f[:-3] for f in os.listdir(W) if f.endswith(".on"))
wf = det = 0
for nm in names:
    on = os.path.join(W, nm + ".on")
    if subprocess.run(["xmllint", "--noout", on], capture_output=True).returncode != 0: no("(R7) %s is not well-formed" % nm); continue
    wf += 1
    if rd(nm + ".on") != rd(nm + ".on2"): no("(R7) %s: two runs differ" % nm); continue
    det += 1
(ok if wf >= 22 and det == wf else no)("(R7) %d answers well-formed, %d deterministic (>= 22)" % (wf, det))
sys.exit(fail)
PY
rc=$?
[ $rc -eq 0 ] && echo "callerrangecheck: PASS" || echo "callerrangecheck: FAIL"
exit $rc

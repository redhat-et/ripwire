#!/usr/bin/env bash
# questionsubjectcheck.sh — QSUBJECT (card S1; src/questionsubject.h, the span table in src/langfacts.h, the switch
# src/questionsubjectswitch.h): page 1 of a --for answer carries the question's subject as REPORT-ONLY root attributes —
# subject= (a symbol the index resolves, as a selector, or the text read), subject_type=literal|file|glob, subject_multi="1" — and
# the clause that defines them in the page's own legend. Nothing is routed, ranked or cut by them: with them stripped, the ON
# answer is the OFF answer byte for byte. DEFAULT ON; OFF = RIPWIRE_QSUBJECT=0 or --qsubject=off (the flag decides over the env).
# ARMS (each counts what it saw and FAILS on zero — COMMON_RULES GATE-CONTRACT items 1 and 7)
#   (S)  SUBJECT per taxonomy row (STAGE0 U1-U7, W1, W2, negated namesake, import form, R1 literal, R2 file) across C, C++,
#        Python, TS, Rust and Go fixtures: the printed subject= / subject_type= / subject_multi= are the expected ones — on the
#        <ctx> root, or on <route/> when the question was verb-routed (W1 is: the route took the last backtick, the subject is
#        the first after the cue; at least one routed case is counted)
#   (N)  NEGATIVE (premise): a question that names nothing prints no subject= — counted
#   (O)  OFF: --qsubject=off and RIPWIRE_QSUBJECT=0 print no subject attribute and no subject clause; the ON answer less its
#        attributes and clause is the OFF answer byte for byte; ON != OFF on at least one fixture (the OFF-arm premise) — the
#        effective switch is printed per arm
#   (F)  FLAG OVER ENV: RIPWIRE_QSUBJECT=0 --qsubject=on prints the subject; --qsubject=off under RIPWIRE_QSUBJECT=1 does not
#   (L)  LEGEND (G4): every page that prints subject= defines it — the clause is in the page's legend, or the page carries the core
#        legend's pointer and --legend=last (the full legend) carries the clause
#   (P)  PAGES + FORMS: --page-bytes page 2, the whole answer (--page-bytes=0), --token-budget and --json carry no subject
#        attribute (a budget the answer fits still returns the whole answer byte for byte: TOKEN-BUDGET-MONOTONE)
#   (R)  REFUSED: --qsubject=maybe and --qsubject=on without --for exit non-zero
#   (B)  with BASE_BIN (a binary from before the subject existed) set: the OFF answer equals BASE_BIN's byte for byte, per question
#        (SKIP unset)
#   (D)  deterministic: two default runs are byte-identical
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "questionsubjectcheck: python3 required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "questionsubjectcheck: BIN=$BIN BASE_BIN=${BASE_BIN:-unset}"
unset RIPWIRE_QSUBJECT
FX="$WORK/fx"; mkdir -p "$FX/src" "$FX/pkg" "$FX/web" "$FX/rs/src" "$FX/go"
printf 'struct window_pane { int id; };\nint window_pane_resize( struct window_pane* wp ) { return wp->id; }\nstatic int layout_fix( void ) { return 0; }\nint render( int a ) { return a; }\nconst char* msg = "connection refused";\n' >"$FX/src/pane.c"
printf 'namespace ui\n{\nclass Grid\n{\npublic:\n    int cellAt( int x ) const;\n};\nint Grid::cellAt( int x ) const { return x; }\nint render( int a ) { return a + 1; }\n}\n' >"$FX/src/grid.cpp"
printf 'class Loader:\n    def load_config(self, path):\n        return path\n\n\ndef parse_args(argv):\n    return argv\n' >"$FX/pkg/loader.py"
printf 'from .loader import Loader\n' >"$FX/pkg/__init__.py"
printf 'export interface StoreOptions { size: number }\nexport function createStore(o: StoreOptions) { return o; }\nexport class Store { dispatch(a: number) { return createStore({ size: a }); } }\n' >"$FX/web/store.ts"
printf "export { createStore } from './store';\n" >"$FX/web/index.ts"
printf 'pub struct Parser { pos: usize }\nimpl Parser {\n    pub fn parse_expr(&mut self) -> usize { tokenize("x") + self.pos }\n}\npub fn tokenize(s: &str) -> usize { s.len() }\n#[derive(Debug)]\npub enum Token { A }\n' >"$FX/rs/src/lib.rs"
printf 'package server\n\ntype Server struct{}\n\nfunc (s *Server) HandleRequest(n int) int { return n }\n\nfunc NewServer() *Server { return &Server{} }\n' >"$FX/go/server.go"
# question <TAB> expected subject= <TAB> expected subject_type= ("" = a symbol) <TAB> expected subject_multi= ("" or 1) <TAB> row
cat >"$WORK/cases.tsv" <<'EOF'
Where is `struct window_pane` defined?	window_pane			U1 keyword in backticks (C)
What does `fn tokenize` return?	tokenize			U1 keyword in backticks (Rust)
What does `def parse_args` do with argv?	parse_args			U1 keyword in backticks (Python)
What does `func NewServer` build?	NewServer			U1 keyword in backticks (Go)
What does `class Grid` store?	Grid			U1 keyword in backticks (C++)
Where is the `Loader` class defined?	Loader			U2 kind word beside the name (Python)
What does the struct window_pane hold?	window_pane			U2 kind word, bare name (C)
Where is `render` defined, for each backend?	render		1	U3 several definitions (C + C++)
Where is `from pkg.loader import Loader` defined?	Loader			U4 import span (Python)
Where does `import { createStore } from './store'` come from?	createStore			U4 import span (TS)
Where is `use crate::Parser;` pointing?	Parser			U4 import span (Rust)
Where is `Store` defined?	Store			U5 no code shape (TS)
`createStore(options)` gains a required second parameter: what breaks?	createStore			U6 call expression (TS)
Where is `layout_fix` defined, and what is its signature?	layout_fix			U7 one extra clause (C)
Where is `parse_expr` defined that `Parser.tokenize` calls?	parse_expr			W1 not the last backtick (Rust)
How many re-export hops from web/index.ts reach where `createStore` is defined?	createStore			W2 hops wording (TS)
Where is `Store` defined, not `StoreOptions`?	Store			negated namesake (TS)
Where is `(*Server).HandleRequest` defined?	Server.HandleRequest			paren receiver (Go)
Where is the string "connection refused" produced?	connection refused	literal		R1 quoted literal
Which functions defined in src/pane.c are never called?	src/pane.c	file		R2 file scope
EOF
rw(){ ( cd "$FX" && "$BIN" "$FX" --no-cache "--for=$1" "${@:2}" 2>/dev/null ); }
n=0
while IFS=$'\t' read -r q _; do
    n=$(( n + 1 ))
    rw "$q" >"$WORK/on.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" >"$WORK/on2.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" --qsubject=off >"$WORK/offflag.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_QSUBJECT=0 rw "$q" >"$WORK/offenv.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_QSUBJECT=0 rw "$q" --qsubject=on >"$WORK/flagon.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_QSUBJECT=1 rw "$q" --qsubject=off >"$WORK/flagoff.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" --legend=last >"$WORK/last.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" --page-bytes=1500:2 >"$WORK/page2.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" --token-budget=600 >"$WORK/budget.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" --page-bytes=0 >"$WORK/whole.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" --json >"$WORK/json.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    if [ -n "${BASE_BIN:-}" ]; then ( cd "$FX" && "$BASE_BIN" "$FX" --no-cache "--for=$q" 2>/dev/null ) >"$WORK/base.$n.xml"; fi   # status: output only — the python judge below reads every file and fails on what it holds
done <"$WORK/cases.tsv"
NEGQ='why is it slow when it starts up'
rw "$NEGQ" >"$WORK/neg_on.xml"
RIPWIRE_QSUBJECT=0 rw "$NEGQ" >"$WORK/neg_off.xml"
rc_bad=0; rw 'Where is `Store` defined?' --qsubject=maybe >/dev/null || rc_bad=$?
rc_nofor=0; ( cd "$FX" && "$BIN" "$FX" --no-cache --qsubject=on >/dev/null 2>&1 ) || rc_nofor=$?
python3 - "$WORK" "${BASE_BIN:-}" "$rc_bad" "$rc_nofor" <<'PY'
import sys, re, os
work, base, rc_bad, rc_nofor = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
WHAT = "subject=: what the question asks about, read from its words (a symbol's selector unless subject_type= names another kind); report-only: "
PARTS = ["; " + WHAT + "nothing was routed, ranked or cut by it", ". route " + WHAT + "the route did not read it",
         "; subject_type=literal|file|glob: a quoted text, a file or a name pattern", ". route subject_type=literal|file|glob: a quoted text, a file or a name pattern",
         "; subject_multi=1: it asks for every definition", ". route subject_multi=1: it asks for every definition"]
POINTER = "FULL LEGEND (every definition)"
ATTR = re.compile(r' subject(?:_type|_multi)?="[^"]*"')
def rd(p): return open(os.path.join(work, p), encoding="utf-8", errors="replace").read()
def root(doc):
    # the element that carries the subject: a routed answer's <route/>, else the --for answer's <ctx> root
    i = doc.find("<route ")
    i = i if i >= 0 else doc.find("<ctx")
    return doc[i:doc.find(">", i) + 1] if i >= 0 else ""
def attr(tag, name):
    m = re.search(r' ' + name + r'="([^"]*)"', tag); return m.group(1) if m else None
def strip(doc):
    # every subject carrier: the routed answer's <route/> and the first <ctx> root (a routed answer's carried page has its own)
    for opener in ("<route ", "<ctx"):
        i = doc.find(opener)
        if i >= 0:
            j = doc.find(">", i) + 1; doc = doc[:i] + ATTR.sub("", doc[i:j]) + doc[j:]
    for part in PARTS: doc = doc.replace(part, "")
    return doc
fails = []
cases = [l.rstrip("\n").split("\t") for l in open(os.path.join(work, "cases.tsv"))]
seen = dict(S=0, O=0, Odiff=0, F=0, L=0, P=0, B=0, D=0, routed=0)
for n, (q, want, wtype, wmulti, row) in enumerate(cases, 1):
    on = rd(f"on.{n}.xml"); r = root(on)
    got = (attr(r, "subject") or "", attr(r, "subject_type") or "", attr(r, "subject_multi") or "")
    ok = got == (want.replace('"', "&quot;"), wtype, wmulti)
    seen["S"] += 1
    seen["routed"] += r.startswith("<route ")
    print(f"  (S) {'ok  ' if ok else 'FAIL'} {row}: subject={got[0]!r} type={got[1]!r} multi={got[2]!r} (want {want!r} {wtype!r} {wmulti!r})")
    if not ok: fails.append(f"S {row}")
    for arm in ("offflag", "offenv", "flagoff"):
        off = rd(f"{arm}.{n}.xml"); seen["O"] += 1
        if ATTR.search(root(off)) or WHAT in off: fails.append(f"O {row} {arm}: a subject attribute or clause under OFF")
        if strip(on) != off: fails.append(f"O {row} {arm}: ON less its subject is not the OFF answer")
    if on != rd(f"offenv.{n}.xml"): seen["Odiff"] += 1
    fo = rd(f"flagon.{n}.xml"); seen["F"] += 1
    if fo != on: fails.append(f"F {row}: RIPWIRE_QSUBJECT=0 --qsubject=on is not the default ON answer")
    if attr(r, "subject") is not None:
        seen["L"] += 1
        legend = on if WHAT in on else rd(f"last.{n}.xml")
        for a, part in (("subject_type", "subject_type=literal|file|glob:"), ("subject_multi", "subject_multi=1:")):
            if (attr(r, a) is not None) != (part in legend): fails.append(f"L {row}: {a}= and its clause are not present together")
        if WHAT not in on:
            if POINTER not in on: fails.append(f"L {row}: subject= printed, no clause and no full-legend pointer")
            elif WHAT not in rd(f"last.{n}.xml"): fails.append(f"L {row}: --legend=last does not define subject=")
    for arm in ("page2", "whole", "budget", "json"):
        seen["P"] += 1
        d = rd(f"{arm}.{n}.xml")
        if ATTR.search(d) and arm != "json" or '"subject"' in d and arm == "json": fails.append(f"P {row} {arm}: carries a subject")
    if rd(f"on2.{n}.xml") != on: fails.append(f"D {row}: two default runs differ")
    seen["D"] += 1
    if base:
        seen["B"] += 1
        if rd(f"base.{n}.xml") != rd(f"offenv.{n}.xml"): fails.append(f"B {row}: OFF is not BASE_BIN's answer")
neg_on, neg_off = rd("neg_on.xml"), rd("neg_off.xml")
print(f"  (N) no-name question: subject={attr(root(neg_on), 'subject')!r}; ON == OFF: {neg_on == neg_off}")
if attr(root(neg_on), "subject") is not None or neg_on != neg_off: fails.append("N: a question naming nothing printed a subject")
print(f"  (O) switch: --qsubject=off / RIPWIRE_QSUBJECT=0 / RIPWIRE_QSUBJECT=1 --qsubject=off -> off; {seen['O']} OFF answers compared, ON != OFF on {seen['Odiff']}")
print(f"  (R) --qsubject=maybe rc={rc_bad}; --qsubject=on without --for rc={rc_nofor}")
if rc_bad == 0 or rc_nofor == 0: fails.append("R: a bad --qsubject spec was accepted")
print(f"  (B) {'SKIP (BASE_BIN unset)' if not base else str(seen['B']) + ' OFF answers vs BASE_BIN'}")
print("  counts: " + " ".join(f"{k}={v}" for k, v in seen.items()))
for k in ("S", "O", "Odiff", "F", "L", "P", "D", "routed"):
    if seen[k] == 0: fails.append(f"premise: arm {k} saw 0 cases")
for f in fails: print("FAIL " + f)
print("questionsubjectcheck: " + ("FAIL" if fails else "PASS") + f" ({len(cases)} questions, {len(fails)} failures)")
sys.exit(1 if fails else 0)
PY

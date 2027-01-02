#!/usr/bin/env bash
# questionsubjectcheck.sh — QSUBJECT (card S1; src/questionsubject.h, the span table in src/langfacts.h, the switch
# src/questionsubjectswitch.h): page 1 of a --for answer carries the question's subject as REPORT-ONLY root attributes —
# subject= (a symbol the index resolves, as a selector, or the text read), subject_type=literal|file|glob, subject_multi="1" — and
# the clause that defines them in the page's own legend. Under report (RIPWIRE_QSUBJECT=report, so no spelled flag rides a next=)
# nothing is routed, ranked or cut by them: with them stripped, the REPORT answer is the OFF answer byte for byte. (The default,
# --qsubject=on, also ROUTES on the subject: card S2, test/subjectroutecheck.sh.) OFF = RIPWIRE_QSUBJECT=0 or
# --qsubject=off (the flag decides over the env).
# ARMS (each counts what it saw and FAILS on zero — COMMON_RULES GATE-CONTRACT items 1 and 7)
#   (S)  SUBJECT per taxonomy row (STAGE0 U1-U7, W1, W2, negated namesake, import form, R1 literal, R2 file) across C, C++,
#        Python, TS, Rust and Go fixtures: the printed subject= / subject_type= / subject_multi= are the expected ones — on the
#        <ctx> root, or on <route/> when the question was verb-routed (W1 is: the route took the last backtick, the subject is
#        the first after the cue; at least one routed case is counted)
#   (N)  NEGATIVE (premise): a question that names nothing prints no subject= — both calls served (exit 0, a root), ON == OFF
#   (O)  OFF: --qsubject=off and RIPWIRE_QSUBJECT=0 print no subject attribute and no subject clause; the REPORT answer less its
#        attributes and clause is the OFF answer byte for byte but its est_tokens= value, which (E) holds; ON != OFF on at least one
#        fixture (the OFF-arm premise) — the effective switch is printed per arm
#   (E)  PRICED: on a <ctx> root that prints subject=, est_tokens= grew by the subject's bytes at the markup rate (2.50 B/token, +-1)
#        over the OFF answer's — the subject is priced, not riding outside the root's price (estchargecheck #19 holds the exact
#        identity on a 6-file question) — counted, FAILS on zero
#   (F)  FLAG OVER ENV: RIPWIRE_QSUBJECT=0 --qsubject=report prints the subject (the REPORT answer, its carried flag
#        taken out); --qsubject=off under RIPWIRE_QSUBJECT=1 does not
#   (L)  LEGEND (G4): every page that prints subject= defines it — the clause is in the page's legend, or the page carries the core
#        legend's pointer and --legend=last (the full legend) carries the clause
#   (P)  PAGES + FORMS: --page-bytes page 2 and --json carry no subject attribute. Each is read only when it was SERVED: the --json
#        call exits 0 with parseable JSON (else FAIL); page 2 exits 0 with a page="2" root (counted), or is refused with nothing
#        printed when page 1 at the same --page-bytes states no pages= above 1 (a one-page answer, counted apart; a refusal where
#        page 1 says page 2 exists FAILS); served page-2 and JSON answers each FAIL on zero
#   (M)  BUDGETED: a REPORT --token-budget answer (600 and 100000), both calls served (exit 0, a document), less its subject attributes and
#        clause is the RIPWIRE_QSUBJECT=0 budgeted answer byte for byte, est_tokens= aside (the env OFF: a spelled --qsubject=off rides the shed next=, which est_tokens= prices); a budget that fits the whole answer (100000) carries the subject the one-page unbudgeted answer carries — both
#        counted, FAIL on zero. Byte-for-byte equality with the unbudgeted answer (TOKEN-BUDGET-MONOTONE) is pinned where it holds
#        before this change: forselfhookcheck Y3, attribmultidefcheck [S2], xfaliashopcheck, deckclaimcheck.
#        A budget that had to shed (shed= on its root) carries no subject attribute or clause, read before the subject is taken
#        out — counted, FAILS on zero
#   (C)  CARRY (I6): a spelled --qsubject=off rides every re-ask of the answer — each --page-bytes page's next=, the budget's shed
#        next= and the routed answer's --no-verb-route next= — each surface counted apart, each FAILS on zero; the OFF arms above compare the flag-spelled
#        answers with that carried " --qsubject=off" taken out (RIPWIRE_QSUBJECT=0 rides in the environment and adds nothing).
#        Csyms: the budget-held <syms held="budget" next=> (forfilesyms.h) of a budgeted `Server.HandleRequest` re-asks the answer too, so
#        the spelled flag rides it (it once carried only the ranking flags); FAILS when no held block is served (the premise)
#   (R)  REFUSED: --qsubject=maybe and --qsubject=on without --for exit non-zero
#   (K)  KEPT STATUSES: no call whose exit status (P)/(M) read was killed by a signal (status >= 128); FAILS on zero statuses read
#   (B)  with BASE_BIN (a binary from before the subject existed) set: the OFF answer equals BASE_BIN's byte for byte, per question
#        (SKIP unset)
#   (D)  deterministic: two REPORT runs are byte-identical
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" questionsubjectcheck   # a binary that cannot run fails every arm: stop before them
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
    RIPWIRE_QSUBJECT=report rw "$q" >"$WORK/on.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_QSUBJECT=report rw "$q" >"$WORK/on2.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" --qsubject=off >"$WORK/offflag.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_QSUBJECT=0 rw "$q" >"$WORK/offenv.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_QSUBJECT=0 rw "$q" --qsubject=report >"$WORK/flagon.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_QSUBJECT=1 rw "$q" --qsubject=off >"$WORK/flagoff.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_QSUBJECT=report rw "$q" --legend=last >"$WORK/last.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    rw "$q" --page-bytes=1500:2 >"$WORK/page2.$n.xml"; echo $? >"$WORK/page2.$n.rc"   # status: kept — (P) tells a served page 2 from a refused one
    RIPWIRE_QSUBJECT=report rw "$q" --token-budget=600 >"$WORK/budget.$n.xml"; echo $? >"$WORK/budget.$n.rc"   # status: kept — (M) reads only a served answer
    RIPWIRE_QSUBJECT=report rw "$q" --token-budget=100000 >"$WORK/bigbudget.$n.xml"; echo $? >"$WORK/bigbudget.$n.rc"   # status: kept — (M) reads only a served answer
    rw "$q" --token-budget=600 --qsubject=off >"$WORK/budgetoff.$n.xml"   # status: output only — the python judge below reads every file and fails on what it holds
    RIPWIRE_QSUBJECT=0 rw "$q" --token-budget=600 >"$WORK/budgetenv.$n.xml"; echo $? >"$WORK/budgetenv.$n.rc"   # status: kept — (M) reads only a served answer
    RIPWIRE_QSUBJECT=0 rw "$q" --token-budget=100000 >"$WORK/bigbudgetenv.$n.xml"; echo $? >"$WORK/bigbudgetenv.$n.rc"   # status: kept — (M) reads only a served answer
    rw "$q" --page-bytes=1500 --qsubject=off >"$WORK/pageoff.$n.xml"; echo $? >"$WORK/pageoff.$n.rc"   # status: kept — (P) accepts a refused page 2 only beside a served page 1
    rw "$q" --json >"$WORK/json.$n.xml"; echo $? >"$WORK/json.$n.rc"   # status: kept — (P) reads only a served, parseable --json answer
    if [ -n "${BASE_BIN:-}" ]; then ( cd "$FX" && "$BASE_BIN" "$FX" --no-cache "--for=$q" 2>/dev/null ) >"$WORK/base.$n.xml"; fi   # status: output only — the python judge below reads every file and fails on what it holds
done <"$WORK/cases.tsv"
NEGQ='why is it slow when it starts up'
RIPWIRE_QSUBJECT=report rw "$NEGQ" >"$WORK/neg_on.xml"; echo $? >"$WORK/neg_on.rc"   # status: kept — (N) compares only two served answers
RIPWIRE_QSUBJECT=0 rw "$NEGQ" >"$WORK/neg_off.xml"; echo $? >"$WORK/neg_off.rc"   # status: kept — (N) compares only two served answers
rc_bad=0; rw 'Where is `Store` defined?' --qsubject=maybe >/dev/null || rc_bad=$?
rc_nofor=0; ( cd "$FX" && "$BIN" "$FX" --no-cache --qsubject=on >/dev/null 2>&1 ) || rc_nofor=$?
rw 'Server.HandleRequest' --token-budget=600 --qsubject=off >"$WORK/symsoff.xml"; echo $? >"$WORK/symsoff.rc"   # status: kept — (Csyms) reads only a served answer
# (K) every kept status (*.rc): a call killed by a signal (status >= 128) is a crash, whatever (P)/(M) make of its bytes
st(){ cat "$WORK/$1.rc"; }
killed=""; nrc=0
for f in "$WORK"/*.rc; do
    k="$( basename "$f" .rc )"; nrc=$(( nrc + 1 ))
    if [ "$( st "$k" )" -ge 128 ]; then killed="$killed $k=$( st "$k" )"; fi
done
python3 - "$WORK" "${BASE_BIN:-}" "$rc_bad" "$rc_nofor" "$nrc" "$killed" <<'PY'
import sys, re, os, html, json
work, base, rc_bad, rc_nofor = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
nrc, killed = int(sys.argv[5]), sys.argv[6].split()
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
NEXT = re.compile(r' next="([^"]*)"')
EST = re.compile(r' est_tokens="(\d+)"')
def rc(p): return int(open(os.path.join(work, p)).read().strip() or "1")
def unpriced(doc): return EST.sub(' est_tokens=""', doc)
def est(doc):
    m = EST.search(doc[:doc.find(">") + 1]); return int(m.group(1)) if m else None
def strip(doc):
    # every subject carrier: the routed answer's <route/> and the first <ctx> root (a routed answer's carried page has its own)
    for opener in ("<route ", "<ctx"):
        i = doc.find(opener)
        if i >= 0:
            j = doc.find(">", i) + 1; doc = doc[:i] + ATTR.sub("", doc[i:j]) + doc[j:]
    for part in PARTS: doc = doc.replace(part, "")
    return unpriced(doc)   # est_tokens= prices the subject's bytes (E), so the ON answer less them is the OFF answer up to its price
fails = []
cases = [l.rstrip("\n").split("\t") for l in open(os.path.join(work, "cases.tsv"))]
seen = dict(S=0, O=0, Odiff=0, F=0, L=0, E=0, Pjson=0, Ppage2=0, Pone=0, M=0, Mfit=0, Mshed=0, C=0, Cpage=0, Cbudget=0, Croute=0, B=0, D=0, routed=0)
for n, (q, want, wtype, wmulti, row) in enumerate(cases, 1):
    on = rd(f"on.{n}.xml"); r = root(on)
    got = (attr(r, "subject") or "", attr(r, "subject_type") or "", attr(r, "subject_multi") or "")
    ok = got == (want.replace('"', "&quot;"), wtype, wmulti)
    seen["S"] += 1
    seen["routed"] += r.startswith("<route ")
    print(f"  (S) {'ok  ' if ok else 'FAIL'} {row}: subject={got[0]!r} type={got[1]!r} multi={got[2]!r} (want {want!r} {wtype!r} {wmulti!r})")
    if not ok: fails.append(f"S {row}")
    for arm in ("offflag", "offenv", "flagoff"):
        off = rd(f"{arm}.{n}.xml").replace(" --qsubject=off", ""); seen["O"] += 1
        if ATTR.search(root(off)) or WHAT in off: fails.append(f"O {row} {arm}: a subject attribute or clause under OFF")
        if strip(on) != unpriced(off): fails.append(f"O {row} {arm}: ON less its subject is not the OFF answer")
    off = rd(f"offenv.{n}.xml")
    if r.startswith("<ctx") and attr(r, "subject") is not None and est(on) is not None:
        seen["E"] += 1
        grew, want_e = est(on) - (est(off) or 0), round((len(on.encode()) - len(off.encode())) / 2.50)
        if abs(grew - want_e) > 1: fails.append(f"E {row}: est_tokens= grew {grew} for {len(on.encode()) - len(off.encode())} subject bytes (want ~{want_e}, markup at 2.50)")
    if on != rd(f"offenv.{n}.xml"): seen["Odiff"] += 1
    fo = rd(f"flagon.{n}.xml").replace(" --qsubject=report", ""); seen["F"] += 1
    if fo != on: fails.append(f"F {row}: RIPWIRE_QSUBJECT=0 --qsubject=report is not the RIPWIRE_QSUBJECT=report answer")
    if attr(r, "subject") is not None:
        seen["L"] += 1
        legend = on if WHAT in on else rd(f"last.{n}.xml")
        for a, part in (("subject_type", "subject_type=literal|file|glob:"), ("subject_multi", "subject_multi=1:")):
            if (attr(r, a) is not None) != (part in legend): fails.append(f"L {row}: {a}= and its clause are not present together")
        if WHAT not in on:
            if POINTER not in on: fails.append(f"L {row}: subject= printed, no clause and no full-legend pointer")
            elif WHAT not in rd(f"last.{n}.xml"): fails.append(f"L {row}: --legend=last does not define subject=")
    for arm in ("budget", "bigbudget"):
        b, be = rd(f"{arm}.{n}.xml"), rd(f"{arm}env.{n}.xml")
        if rc(f"{arm}.{n}.rc") or rc(f"{arm}env.{n}.rc") or not b.startswith("<") or not be.startswith("<"):
            fails.append(f"M {row} {arm}: no served answer (rc {rc(f'{arm}.{n}.rc')}/{rc(f'{arm}env.{n}.rc')}, {len(b)}/{len(be)} B)"); continue
        seen["M"] += 1
        if attr(root(b), "shed") is not None:
            # a budget that had to shed spends nothing on the subject: checked BEFORE strip() takes the subject out
            seen["Mshed"] += 1
            if ATTR.search(root(b)) or WHAT in b: fails.append(f"M {row} {arm}: a shed answer (shed={attr(root(b), 'shed')!r}) carries the subject")
        if strip(b) != unpriced(be): fails.append(f"M {row} {arm}: less its subject it is not the OFF budgeted answer")
    if r.startswith("<ctx") and attr(r, "pages") is None and attr(r, "subject") is not None:
        seen["Mfit"] += 1
        big = root(rd(f"bigbudget.{n}.xml"))
        if any(attr(big, a) != attr(r, a) for a in ("subject", "subject_type", "subject_multi")): fails.append(f"M {row}: --token-budget=100000 fits the whole answer and does not carry the unbudgeted subject")
    j = rd(f"json.{n}.xml")
    parsed = rc(f"json.{n}.rc") == 0
    if parsed:
        try: json.loads(j)
        except ValueError: parsed = False
    if not parsed: fails.append(f"P {row} json: no served, parseable --json answer (rc {rc(f'json.{n}.rc')}, {len(j)} B)")
    else:
        seen["Pjson"] += 1
        if '"subject' in j: fails.append(f"P {row} json: carries a subject")
    p2 = rd(f"page2.{n}.xml")
    if rc(f"page2.{n}.rc") == 0:
        if not p2.startswith("<") or attr(root(p2), "page") != "2": fails.append(f"P {row} page2: rc 0 but no page 2 served ({p2[:80]!r})")
        else:
            seen["Ppage2"] += 1
            if ATTR.search(p2): fails.append(f"P {row} page2: carries a subject")
    elif p2: fails.append(f"P {row} page2: refused (rc {rc(f'page2.{n}.rc')}) yet printed {len(p2)} B")
    elif attr(root(rd(f"pageoff.{n}.xml")), "pages") not in (None, "1"):
        # page 1 at the same --page-bytes=1500 says page 2 exists: refusing it is a failed call, not a one-page answer
        fails.append(f"P {row} page2: refused (rc {rc(f'page2.{n}.rc')}) though page 1 says pages={attr(root(rd(f'pageoff.{n}.xml')), 'pages')}")
    elif rc(f"pageoff.{n}.rc") != 0 or not root(rd(f"pageoff.{n}.xml")):
        # an absent pages= proves a one-page answer only on a served page 1 (CodeRabbit #984: two failed calls counted as one page)
        fails.append(f"P {row} page2: refused, and page 1 at the same size was not served either (rc {rc(f'pageoff.{n}.rc')})")
    else: seen["Pone"] += 1   # a one-page answer (page 1 states no pages= above 1): page 2 does not exist and is refused, nothing printed
    carried = [("Cpage", v) for v in NEXT.findall(rd(f"pageoff.{n}.xml")) if "--page-bytes=" in v]
    carried += [("Cbudget", v) for v in NEXT.findall(rd(f"budgetoff.{n}.xml")) if v.startswith("--for=") and q in html.unescape(v) and " --limit=" not in v and " --offset=" not in v]
    carried += [("Croute", v) for v in NEXT.findall(rd(f"offflag.{n}.xml")) if "--no-verb-route" in v]
    for surface, v in carried:
        seen["C"] += 1; seen[surface] += 1   # each surface counted apart: one surface's links cannot stand in for another's
        if " --qsubject=off" not in v: fails.append(f"C {row}: {surface} next={v!r} drops the spelled --qsubject=off")
    if rd(f"on2.{n}.xml") != on: fails.append(f"D {row}: two REPORT runs differ")
    seen["D"] += 1
    if base:
        seen["B"] += 1
        if rd(f"base.{n}.xml") != rd(f"offenv.{n}.xml"): fails.append(f"B {row}: OFF is not BASE_BIN's answer")
neg_on, neg_off = rd("neg_on.xml"), rd("neg_off.xml")
print(f"  (N) no-name question: subject={attr(root(neg_on), 'subject')!r}; ON == OFF: {neg_on == neg_off} (rc {rc('neg_on.rc')}/{rc('neg_off.rc')})")
if rc("neg_on.rc") or rc("neg_off.rc") or not root(neg_on) or not root(neg_off): fails.append(f"N: no served answer to compare (rc {rc('neg_on.rc')}/{rc('neg_off.rc')}, {len(neg_on)}/{len(neg_off)} B)")
if attr(root(neg_on), "subject") is not None or neg_on != neg_off: fails.append("N: a question naming nothing printed a subject")
print(f"  (O) switch: --qsubject=off / RIPWIRE_QSUBJECT=0 / RIPWIRE_QSUBJECT=1 --qsubject=off -> off; {seen['O']} OFF answers compared, ON != OFF on {seen['Odiff']}")
held = re.findall(r'<syms held="budget"[^>]*?next="([^"]*)"', rd("symsoff.xml")) if rc("symsoff.rc") == 0 else []
print(f"  (Csyms) budget-held <syms> next= under a spelled --qsubject=off: {held!r}")
if not held: fails.append(f"premise: Csyms served no <syms held=\"budget\"> block (rc {rc('symsoff.rc')})")
for v in held:
    if " --qsubject=off" not in v: fails.append(f"C Csyms: <syms held> next={v!r} drops the spelled --qsubject=off")
print(f"  (R) --qsubject=maybe rc={rc_bad}; --qsubject=on without --for rc={rc_nofor}")
if rc_bad == 0 or rc_nofor == 0: fails.append("R: a bad --qsubject spec was accepted")
print(f"  (K) {nrc} kept exit statuses, killed by a signal: {' '.join(killed) or 'none'}")
if nrc == 0: fails.append("premise: arm K read 0 kept exit statuses")
for k in killed: fails.append(f"K: {k} (killed by a signal)")
print(f"  (B) {'SKIP (BASE_BIN unset)' if not base else str(seen['B']) + ' OFF answers vs BASE_BIN'}")
print("  counts: " + " ".join(f"{k}={v}" for k, v in seen.items()))
for k in ("S", "O", "Odiff", "F", "L", "E", "Pjson", "Ppage2", "M", "Mfit", "Mshed", "C", "Cpage", "Cbudget", "Croute", "D", "routed"):
    if seen[k] == 0: fails.append(f"premise: arm {k} saw 0 cases")
for f in fails: print("FAIL " + f)
print("questionsubjectcheck: " + ("FAIL" if fails else "PASS") + f" ({len(cases)} questions, {len(fails)} failures)")
sys.exit(1 if fails else 0)
PY

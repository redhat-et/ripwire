#!/usr/bin/env bash
# subjectroutecheck.sh — S2 SUBJECT-ROUTE (card S2, TERMINAL-P1 stage 0 §1.6; src/forroute.h decideWithSubject,
# src/questionsubject.h routeSubjectOf, src/verbs_forroute.h routeDecisionFor): a bare --for question is routed on the subject
# QSUBJECT reads from its words, not on rule E's last backticked name. DEFAULT ON (--qsubject=on); the kill switch and the OFF arm
# of this gate is --qsubject=report (RIPWIRE_QSUBJECT=report): the subject is still reported, the route reads rule E as before S2.
# ARMS (each counts what it saw and FAILS on zero — COMMON_RULES GATE-CONTRACT items 1 and 7)
#   (W)  WHERE-DEFINED: "where is X defined" with one bound subject is answered by --defs on it (<route kind="where-defined"
#        verb="--defs=X">, the definitions root): a keyword in the backticks (C `struct`), a kind word beside the name (Python),
#        several definitions (C + C++: defs= counts both), a name with no code shape (TS), one extra clause (C); under report it is not.
#        A qualified subject (`Req.parseBody`) is not routed: the --for answer's <reexports> / <shortkey> rows prove the qualifier
#        (a two-wh-word question — "defined, and what is its signature?" — is multi-part: HOW-NOT-DEFS-ROUTE keeps it off --defs,
#        forroute.h multiPartQuestion, so its row wants no route)
#   (L)  FIND-LITERAL: a quoted text and no name is answered by --grep on it (<route kind="find-literal">); a text the tree does not
#        hold is not routed (the --for answer); under report neither is routed (the RT3 LITERAL veto). A dotted literal the tree does
#        not hold is not routed either, though its last segment has hits: P1's last-segment retry is a name's, never a literal's
#        (premise: --grep on that segment finds a hit, so the arm cannot pass on a segment the fixture lacks)
#   (X)  RE-EXPORT: a where-defined question that asks for the import / re-export hops is NOT routed (the --for answer, whose
#        <reexports> is the chain where the tree has one: the 105-lookup measurement holds that); under report "hops" sent it to --impact
#   (R)  RELATIVE IMPORT FORM (W1, ld-vscode-08): `f(...)`, imported from `./index.js`, behind an owner, a method and a path word:
#        ON the unrouted answer's <reexports> chain starts at f's definition (src/forreexport.h relativeSpecNameFirst); report routed
#        --impact to the owner's method. renderForReexports sees no Config: it reads the typed flag cli.h records
#        (questionsubjectswitch.h typedSpec), so the F arm holds here too
#   (E)  RULE E READS THE SUBJECT: the negated namesake (verb= on the scoped utility, not on the excluded method), `struct X` and a
#        call expression `f(args)` route on the name; under report they route on the excluded name or not at all
#   (N)  NEGATIVE (premise): questions that name nothing route as before — ON and report answers are byte-identical (counted)
#   (O)  OFF-ARM PREMISE: ON and report differ on at least 5 fixture questions; with BASE_BIN (a binary from before the subject
#        existed) set, --qsubject=off is BASE_BIN's answer byte for byte per question (SKIP unset); the effective switch is printed
#   (F)  FLAG OVER ENV: RIPWIRE_QSUBJECT=report --qsubject=on is the ON answer; --qsubject=report under an unset env is the
#        RIPWIRE_QSUBJECT=report answer; RIPWIRE_QSUBJECT=report --qsubject=on is the --qsubject=on answer and RIPWIRE_QSUBJECT=on
#        --qsubject=report the --qsubject=report answer byte for byte. A spelled flag rides its answer's next= (S1, I6) and the
#        tiny shape's est_tokens= prices it, so a spelled-vs-unspelled comparison takes both out
#   (G)  LEGEND + XML: every routed where-defined / find-literal answer defines its kind= value in its own legend and parses as XML
#   (C)  NO complete= ON AN S2 ROUTE: a routed where-defined / find-literal <route> carries no complete= (a call-edge statement; the
#        root of such an answer may say stop="complete: …"). The call-graph kinds keep complete="not-proven" (forverbroutecheck (1))
#   (D)  deterministic: two default runs are byte-identical
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "subjectroutecheck: python3 required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "subjectroutecheck: BIN=$BIN BASE_BIN=${BASE_BIN:-unset}"
unset RIPWIRE_QSUBJECT
FX="$WORK/fx"; mkdir -p "$FX/src" "$FX/pkg" "$FX/web/utils"
printf 'struct window_pane { int id; };\nstruct grid_cell { int ch; };\nint window_pane_resize( struct window_pane* wp ) { return wp->id; }\nint grid_cell_width( struct grid_cell* gc ) { return gc->ch; }\nstatic int layout_fix( void ) { return 0; }\nint render( int a ) { return a; }\nint redraw( void ) { return render( 1 ) + layout_fix(); }\nconst char* msg = "connection refused";\n' >"$FX/src/pane.c"
printf 'namespace ui\n{\nint render( int a ) { return a + 1; }\nint paint( void ) { return render( 2 ); }\n}\n' >"$FX/src/grid.cpp"
printf 'class Loader:\n    def load_config(self, path):\n        return path\n\n\ndef boot(argv):\n    return Loader().load_config(argv)\n' >"$FX/pkg/loader.py"
printf 'from .loader import Loader\n' >"$FX/pkg/__init__.py"
printf 'export class Store { size = 0 }\nexport function createStore(o: number) { return o; }\nexport function boot() { return createStore(1); }\n' >"$FX/web/store.ts"
printf "export { createStore } from './store';\n" >"$FX/web/index.ts"
printf 'export function parseBody(r: string) { return r; }\n' >"$FX/web/utils/body.ts"
printf "import { createStore } from './index.js';\nexport class AppShell { renderFrame() { return createStore(2); } }\n" >"$FX/web/appShell.ts"
printf "import { parseBody } from './utils/body';\nexport class Req { parseBody() { return parseBody('x'); } }\nexport function handle(q: Req) { return q.parseBody(); }\nexport function override(s: string) { return parseBody(s); }\n" >"$FX/web/request.ts"
# arm <TAB> question <TAB> ON: expected route kind ("-" = not routed) <TAB> ON: expected verb= <TAB> report: expected route kind
cat >"$WORK/cases.tsv" <<'EOF'
W	Where is `struct window_pane` defined?	where-defined	--defs=window_pane	-
W	Where is the `Loader` class defined?	where-defined	--defs=Loader	-
W	Where is `render` defined, for each backend?	where-defined	--defs=render	-
W	Where is `Store` defined?	where-defined	--defs=Store	-
W	Where is `layout_fix` defined, and what is its signature?	-	-	-
W	Where is `Req.parseBody` defined?	-	-	-
L	Where is the string "connection refused" produced?	find-literal	--grep='connection refused'	-
L	Where is the error text "no such message anywhere" raised?	-	-	-
L	Where is the error text "socket.refused" raised?	-	-	-
X	How many re-export hops from web/index.ts reach where `createStore` is defined?	-	-	transitive
R	`AppShell.renderFrame` (web/appShell.ts) calls `createStore(...)`, imported from `./index.js`. Through which re-export hops does that import resolve, and where is the function defined?	-	-	transitive
E	Who calls the `parseBody` utility function (web/utils/body.ts), as opposed to the `Req.parseBody` method?	who-calls	--callers=web/utils/body.ts:parseBody	who-calls
E	What is affected if I change the layout of `struct grid_cell`?	direct-radius	--uses=grid_cell	-
E	If `createStore(options)` gains a required second parameter, what breaks?	direct-radius	--uses=createStore	-
N	why is it slow when it starts up	-	-	-
N	Where does the loader read its config from?	-	-	-
E	Who calls `redraw`?	who-calls	--callers=redraw	who-calls
EOF
rw(){ ( cd "$FX" && "$BIN" "$FX" --no-cache "--for=$1" "${@:2}" 2>/dev/null ); }
n=0
while IFS=$'\t' read -r _ q _; do
    n=$(( n + 1 ))
    rw "$q" >"$WORK/on.$n.xml" || echo "$n on rc=$?" >>"$WORK/rc.bad"
    rw "$q" >"$WORK/on2.$n.xml" || echo "$n on2 rc=$?" >>"$WORK/rc.bad"
    rw "$q" --qsubject=report >"$WORK/rep.$n.xml" || echo "$n report rc=$?" >>"$WORK/rc.bad"
    RIPWIRE_QSUBJECT=report rw "$q" >"$WORK/repenv.$n.xml" || echo "$n repenv rc=$?" >>"$WORK/rc.bad"
    RIPWIRE_QSUBJECT=report rw "$q" --qsubject=on >"$WORK/flagon.$n.xml" || echo "$n flagon rc=$?" >>"$WORK/rc.bad"
    rw "$q" --qsubject=on >"$WORK/spelledon.$n.xml" || echo "$n spelledon rc=$?" >>"$WORK/rc.bad"
    RIPWIRE_QSUBJECT=on rw "$q" --qsubject=report >"$WORK/flagrep.$n.xml" || echo "$n flagrep rc=$?" >>"$WORK/rc.bad"
    rw "$q" --qsubject=off >"$WORK/off.$n.xml" || echo "$n off rc=$?" >>"$WORK/rc.bad"
    if [ -n "${BASE_BIN:-}" ]; then ( cd "$FX" && "$BASE_BIN" "$FX" --no-cache "--for=$q" 2>/dev/null ) >"$WORK/base.$n.xml" || echo "$n base rc=$?" >>"$WORK/rc.bad"; fi
done <"$WORK/cases.tsv"
( cd "$FX" && "$BIN" "$FX" --no-cache --grep=refused 2>/dev/null ) >"$WORK/segment.xml" || echo "segment grep rc=$?" >>"$WORK/rc.bad"
python3 - "$WORK" "${BASE_BIN:-}" <<'PY'
import sys, re, os
import xml.dom.minidom
work, base = sys.argv[1], sys.argv[2]
def rd(p): return open(os.path.join(work, p), encoding="utf-8", errors="replace").read()
def route(doc):
    i = doc.find("<route ")
    return doc[i:doc.find("/>", i) + 2] if i >= 0 else ""
def attr(tag, name):
    m = re.search(r' ' + name + r'="([^"]*)"', tag); return m.group(1) if m else None
# S1 (I6): a SPELLED --qsubject rides every next= of its answer, and the tiny shape's est_tokens= prices that next=. An arm that
# compares a spelled answer with an unspelled one takes the carried flag and est_tokens= out (norm); the flag-over-env arms compare
# two answers that spell the same flag, byte for byte.
EST = re.compile(r' est_tokens="[0-9]+"')
def norm(doc, flag=None): return EST.sub("", doc.replace(" --qsubject=" + flag, "") if flag else doc)
def unesc(s): return (s or "").replace("&quot;", '"').replace("&apos;", "'").replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&")
LEGEND = {"where-defined": "route kind=where-defined:", "find-literal": "route kind=find-literal:"}
fails = []
# every --for run exits 0: a refusal would leave an empty answer that an N arm (routes as before) could not tell apart
if os.path.exists(os.path.join(work, "rc.bad")): fails += ["exit status: " + l for l in open(os.path.join(work, "rc.bad")).read().split("\n") if l]
seen = dict(W=0, L=0, X=0, R=0, E=0, N=0, Odiff=0, B=0, F=0, G=0, C=0, D=0)
cases = [l.rstrip("\n").split("\t") for l in open(os.path.join(work, "cases.tsv"))]
for n, (arm, q, kon, von, krep) in enumerate(cases, 1):
    # S1 (I6): a SPELLED --qsubject rides every next= of its answer; the comparisons below take that carried flag out
    on, rep = rd(f"on.{n}.xml"), rd(f"rep.{n}.xml")
    ro, rr = route(on), route(rep)
    got_on = (attr(ro, "kind") or "-", unesc(attr(ro, "verb")) if ro else "-")
    got_rep = attr(rr, "kind") or "-"
    ok = got_on == (kon, von) and got_rep == krep and on.strip() != ""
    seen[arm if arm in seen else "N"] += 1
    print(f"  ({arm}) {'ok  ' if ok else 'FAIL'} {q[:70]!r}: on kind={got_on[0]} verb={got_on[1]!r} | report kind={got_rep} (want {kon} {von!r} | {krep})")
    if not ok: fails.append(f"{arm} {q[:50]}")
    if arm == "N" and norm(on) != norm(rep, "report"): fails.append(f"N {q[:50]}: ON and report differ on a question that routes as before")
    if arm == "X" and not on.startswith("<!-- ripwire for") and "<ctx " not in on: fails.append(f"X {q[:50]}: the unrouted answer is not the --for answer")
    # #866 ANSWER-GRADE: set= may ride <reexports>
    if arm == "R" and not re.search(r'<reexports(?: set="[a-z]+")?><def n="createStore" p="web/store.ts"', on): fails.append(f"R {q[:50]}: the ON answer's <reexports> does not start at createStore's definition")
    if norm(on) != norm(rep, "report"): seen["Odiff"] += 1
    if attr(ro, "kind") in LEGEND:
        # (C) complete= is a call-edge statement: a where-defined / find-literal route carries none (its root may say stop="complete: …")
        seen["C"] += 1
        if attr(ro, "complete") is not None: fails.append(f"C {q[:50]}: the {attr(ro, 'kind')} route carries complete={attr(ro, 'complete')!r}")
        seen["G"] += 1
        if LEGEND[attr(ro, "kind")] not in on: fails.append(f"G {q[:50]}: kind= {attr(ro, 'kind')} not defined in the answer's legend")
        try: xml.dom.minidom.parseString(on)
        except Exception as e: fails.append(f"G {q[:50]}: not well-formed XML ({e})")
    seen["F"] += 1
    if rd(f"flagon.{n}.xml") != rd(f"spelledon.{n}.xml"): fails.append(f"F {q[:50]}: RIPWIRE_QSUBJECT=report --qsubject=on is not the --qsubject=on answer")
    if rd(f"flagrep.{n}.xml") != rep: fails.append(f"F {q[:50]}: RIPWIRE_QSUBJECT=on --qsubject=report is not the --qsubject=report answer")
    if norm(rd(f"spelledon.{n}.xml"), "on") != norm(on): fails.append(f"F {q[:50]}: --qsubject=on is not the default answer (carried flag out)")
    if norm(rd(f"repenv.{n}.xml")) != norm(rep, "report"): fails.append(f"F {q[:50]}: RIPWIRE_QSUBJECT=report is not the --qsubject=report answer (carried flag out)")
    seen["D"] += 1
    if rd(f"on2.{n}.xml") != on: fails.append(f"D {q[:50]}: two default runs differ")
    if base:
        seen["B"] += 1
        if norm(rd(f"base.{n}.xml")) != norm(rd(f"off.{n}.xml"), "off"): fails.append(f"B {q[:50]}: --qsubject=off is not BASE_BIN's answer")
# the dotted-literal case's premise: its last segment ("refused") HAS hits, so "not routed" proves the retry was skipped
seg = re.search(r'<grep [^>]* hits="([0-9]+)"', rd("segment.xml"))
print(f"  (L) premise: --grep=refused hits={seg.group(1) if seg else '?'} (the segment the dotted literal must not be answered by)")
if not seg or seg.group(1) == "0": fails.append("premise: the dotted literal's last segment has no hit in the fixture, so its L case proves nothing")
print(f"  (O) switch: ON = default, OFF arm = --qsubject=report (and RIPWIRE_QSUBJECT=report); ON != report on {seen['Odiff']} of {len(cases)} questions")
print(f"  (B) {'SKIP (BASE_BIN unset)' if not base else str(seen['B']) + ' --qsubject=off answers vs BASE_BIN'}")
print("  counts: " + " ".join(f"{k}={v}" for k, v in seen.items()))
if seen["Odiff"] < 5: fails.append(f"premise: ON and report differ on {seen['Odiff']} questions (< 5)")
for k in ("W", "L", "X", "R", "E", "N", "F", "G", "C", "D"):
    if seen[k] == 0: fails.append(f"premise: arm {k} saw 0 cases")
for f in fails: print("FAIL " + f)
print("subjectroutecheck: " + ("FAIL" if fails else "PASS") + f" ({len(cases)} questions, {len(fails)} failures)")
sys.exit(1 if fails else 0)
PY

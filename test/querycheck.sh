#!/usr/bin/env bash
# querycheck.sh — gate for ABS-5: composable graph-query operators (--graph-query=EXPR). A FIXED, CLOSED
# operator set (NOT a Datalog engine): sources name()/all; filters kind/cx/ccx/fanin/file; bounded transitive-
# closure callers/callees(SET[,depth]); 2-relation joins and/or/not. Each evaluates to a deterministic,
# sorted node-set.
#
# Fixture test/queryfix/ has a hand-verifiable call graph:
#   chain.cpp:  d1 -> d2 -> d3 -> d4            (a linear chain — depth-bounded closure has exact answers)
#   util.cpp:   struct Gadget;  hot() (complex, cx>=3, called by caller_a + caller_b);  rec() (self-recursive)
# 8 functions + 1 class total.
#
# Usage:  RIPWIRE_BIN=build/ripwire bash test/querycheck.sh   |   RIPWIRE_BIN=asan/ripwire bash …
# Exits non-zero on any failure; prints PASS/FAIL per check, ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/queryfix"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" querycheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no test/queryfix dir — fixture missing"; exit 2; }
cd "$ROOT"

echo "querycheck: BIN=$BIN  CORPUS=test/queryfix"

# run a query (alarm-guarded so a hang fails loudly instead of blocking the gate)
q(){ perl -e 'alarm 15; exec @ARGV' "$BIN" "$FIX" --graph-query="$1" --no-cache 2>/dev/null; }
# the count="N" of a query's result set
cnt(){ q "$1" | grep -oE 'count="[0-9]+"' | grep -oE '[0-9]+'; }
# the exit code of a query (for the error/degrade paths)
ec(){ perl -e 'alarm 8; exec @ARGV' "$BIN" "$FIX" --graph-query="$1" --no-cache >/dev/null 2>&1; echo $?; }
# assert cnt(expr) == want
is(){ local got; got="$( cnt "$1" )"; [ "$got" = "$2" ] || { printf '%s' "  (got '$got' want '$2' for: $1)"; return 1; }; return 0; }

# ── sources ──────────────────────────────────────────────────────────────────────────────────────────
if is 'name("d4")' 1; then ok "source name(): d4 → 1"; else no "source name()$(is 'name("d4")' 1)"; fi

# ── bounded transitive closure: depth controls reach (the load-bearing operator) ──────────────────────
{ is 'callers(name("d4"),1)' 1 && is 'callers(name("d4"),2)' 2 && is 'callers(name("d4"),3)' 3; } \
    && ok "closure: callers(d4) at depth 1/2/3 → 1/2/3 (bounded transitive reach over the chain)" \
    || no "closure depth ladder wrong (callers(d4) 1/2/3 should be 1/2/3)"
if is 'callees(name("d1"),3)' 3; then ok "closure: callees(d1,3) → d2,d3,d4 (3, out-edge direction)"; else no "callees(d1,3) should be 3"; fi

# ── filters (node predicates) ─────────────────────────────────────────────────────────────────────────
if { is 'kind(all,fn)' 8 && is 'kind(all,cls)' 1; }; then ok "filter kind: 8 fn + 1 cls (Gadget)"; else no "kind filter counts wrong"; fi
if { is 'cx(name("hot"),3)' 1 && is 'cx(name("d4"),3)' 0; }; then ok "filter cx>=3: catches complex hot(), not trivial d4()"; else no "cx filter wrong"; fi
# ccx is cognitive complexity, not cx: hot()'s for (+1) and the if nested in it (+2) and its else (+1) make ccx=4, where its
# cyclomatic cx is 3 — so ccx(hot,4) keeps it and cx(hot,4) drops it. d4() has no control flow: ccx=0.
if { is 'ccx(name("hot"),4)' 1 && is 'ccx(name("hot"),5)' 0 && is 'cx(name("hot"),4)' 0 && is 'ccx(name("d4"),1)' 0; }; then
    ok "filter ccx>=4: hot() has cognitive complexity 4 (cyclomatic 3), trivial d4() has 0"
else
    no "ccx filter wrong"
fi
# #1027 (lean rows): a row carries ONLY the metric a filter tested — in= for fanin(), cx= for cx(), ccx= for ccx(), in --metrics'
# order (in, cx, ccx) — and cx=/ccx= on a fn/method row only, so class Gadget never carries a 0 it cannot have. A query with
# none of these filters prints the bare row, and its legend has no metric clause: plain queries keep their bytes.
hotrow(){ q "$1" | grep -oE '<s [^>]* n="hot"[^>]*>'; }
gadrow="$( q 'and(kind(all,cls),ccx(all,0))' | grep -oE '<s [^>]* n="Gadget"[^>]*>' )"
gadin="$( q 'fanin(kind(all,cls),0)' | grep -oE '<s [^>]* n="Gadget"[^>]*>' )"
if { hotrow 'name("hot")' | grep -qE ' p="[^"]*:[0-9]+"/>$' \
     && hotrow 'ccx(name("hot"),4)' | grep -qE ' p="[^"]*:[0-9]+" ccx="4"/>$' \
     && hotrow 'cx(name("hot"),3)' | grep -qE ' p="[^"]*:[0-9]+" cx="3"/>$' \
     && hotrow 'fanin(name("hot"),2)' | grep -qE ' p="[^"]*:[0-9]+" in="2"/>$' \
     && hotrow 'and(fanin(all,1),ccx(cx(name("hot"),1),1))' | grep -qE ' in="2" cx="3" ccx="4"/>$' \
     && printf '%s' "$gadrow" | grep -qE ' p="[^"]*:[0-9]+"/>$' && printf '%s' "$gadin" | grep -qE ' in="[0-9]+"/>$'; }; then
    ok "lean row metrics: bare row on name(); ccx(hot)→ccx=4 only, cx→cx=3, fanin→in=2, all three in in/cx/ccx order; Gadget no ccx="
else
    no "lean row metrics wrong: plain=[$(hotrow 'name("hot")')] ccx=[$(hotrow 'ccx(name("hot"),4)')] all=[$(hotrow 'and(fanin(all,1),ccx(cx(name("hot"),1),1))')] Gadget=[$gadrow]"
fi
# The full legend's clause rides only a query that tested a metric; the default (compact) legend defines each attribute it shows.
qf(){ perl -e 'alarm 15; exec @ARGV' "$BIN" "$FIX" --graph-query="$1" --no-cache --legend=full 2>/dev/null; }
lgPlain="$( qf 'name("hot")' | grep -c 'A query that ran fanin() prints' )"; lgCcx="$( qf 'ccx(name("hot"),4)' | grep -c 'A query that ran fanin() prints' )"
cmCcx="$( q 'ccx(name("hot"),4)' | head -1 | grep -c 's ccx=: cognitive complexity (fn/method)' )"; cmCx="$( q 'cx(name("hot"),3)' | head -1 | grep -c 's cx=: cyclomatic complexity (fn/method)' )"
cmIn="$( q 'fanin(name("hot"),2)' | head -1 | grep -c 's in=: callers (fanin() queries)' )"; cmPlain="$( q 'name("hot")' | head -1 | grep -cE 's (in|cx|ccx)=: ' )"
if [ "$lgPlain" = 0 ] && [ "$lgCcx" = 1 ] && [ "$cmCcx$cmCx$cmIn" = 111 ] && [ "$cmPlain" = 0 ]; then
    ok "metric legend: full clause only on a metric query (plain 0, ccx() 1); compact defines ccx=/cx=/in= where shown, none on a plain query"
else no "metric legend: full plain=$lgPlain ccx=$lgCcx (want 0 1); compact ccx/cx/in=$cmCcx$cmCx$cmIn (want 111) plain=$cmPlain (want 0)"; fi
# A threshold past 32 bits keeps NOTHING (a 64-bit compare): narrowed, 4294967296 wrapped to 0 and kept every node. Both the
# plain path and and()'s pushdown, for cx() ccx() fanin(). The premise arm: the same queries at a threshold of 0 keep all 9.
big=4294967296
if { is "ccx(all,$big)" 0 && is "cx(all,$big)" 0 && is "fanin(all,$big)" 0 && is "and(kind(all,fn),ccx(all,$big))" 0 \
     && is 'ccx(all,0)' 9 && is 'and(or(all,all),cx(all,0))' 9; }; then
    ok "threshold 2^32 keeps nothing (cx/ccx/fanin, plain + pushdown); threshold 0 keeps all 9"
else
    no "threshold past 32 bits wrapped$(is "ccx(all,$big)" 0)$(is "and(kind(all,fn),ccx(all,$big))" 0)"
fi
# The threshold parses in 64 bits on every platform (a `long` is 32 bits on native Windows, where 18 digits overflowed the
# accumulation): 10 and 18 digits keep nothing and exit 0 on the plain and pushdown paths; 19 digits is refused (exit 1).
d10=9999999999; d18=999999999999999999
if { is "ccx(all,$d10)" 0 && is "fanin(all,$d18)" 0 && is "and(kind(all,fn),cx(all,$d18))" 0 \
     && [ "$( ec "ccx(all,$d18)" )" = 0 ] && [ "$( ec "ccx(all,${d18}9)" )" = 1 ] && is 'ccx(all,0)' 9; }; then
    ok "threshold 10/18 digits keeps nothing, exit 0 (plain + pushdown); 19 digits refused exit 1; threshold 0 keeps all 9"
else
    no "64-bit threshold parse wrong: ccx d18 exit=$( ec "ccx(all,$d18)" ) (want 0), 19 digits exit=$( ec "ccx(all,${d18}9)" ) (want 1)"
fi
if { is 'fanin(name("hot"),2)' 1 && is 'fanin(name("hot"),3)' 0; }; then ok "filter fanin>=2: hot() has exactly 2 callers"; else no "fanin filter wrong"; fi
if is 'file(all,"chain")' 4; then ok "filter file~chain: 4 nodes (d1..d4)"; else no "file filter should be 4"; fi

# ── 2-relation joins ──────────────────────────────────────────────────────────────────────────────────
if is 'and(callers(name("d4"),3),file(all,"chain"))' 3; then ok "join and: callers(d4,3) ∩ file(chain) = 3 (d1,d2,d3)"; else no "and join wrong"; fi
if is 'or(name("d4"),name("hot"))' 2; then ok "join or: d4 ∪ hot = 2"; else no "or join wrong"; fi
if is 'not(callers(name("d4"),3),name("d2"))' 2; then ok "join not: callers(d4,3) − d2 = 2 (d1,d3)"; else no "not join wrong"; fi

# ── C3: and()'s predicate-pushdown, EXACT equivalence — X ∩ {n∈all:P(n)} ≡ {n∈X:P(n)}, same sorted-unique
#    vector either way. Byte-compare (query-header `expr=` attr stripped — it just echoes the literal query
#    text, which differs on purpose between these spellings) a pushdown-eligible query against BOTH and()-arg
#    orders and an "unpushed" control spelling: wrapping the source in `or(all,all)` (== all, but syntactically
#    NOT the bare literal `all` the pushdown shape-check looks for) forces the plain eager path even in a
#    binary that HAS the pushdown, giving a true byte-for-byte ground truth instead of just re-asserting a count.
norm(){ sed -E 's/expr="[^"]*"//'; }
PD1="$( q 'and(callers(name("d4"),3),file(all,"chain"))'          | norm )"   # node-set, then predicate(all,…)
PD2="$( q 'and(file(all,"chain"),callers(name("d4"),3))'          | norm )"   # predicate(all,…), then node-set
REF1="$( q 'and(callers(name("d4"),3),file(or(all,all),"chain"))' | norm )"   # unpushed control, order A
REF2="$( q 'and(file(or(all,all),"chain"),callers(name("d4"),3))' | norm )"   # unpushed control, order B
{ [ -n "$PD1" ] && [ "$PD1" = "$PD2" ] && [ "$PD1" = "$REF1" ] && [ "$PD1" = "$REF2" ]; } \
    && ok "pushdown equivalence: file(all,…) mixed with a node-set, both and()-arg orders, byte-identical to an unpushed control" \
    || no "pushdown equivalence broke: PD1/PD2/REF1/REF2 differ (file())"
PD4="$( q 'and(ccx(all,1),file(all,"util"))'          | norm )"           # ccx(all,…) as the FIRST arg
REF4="$( q 'and(ccx(or(all,all),1),file(all,"util"))' | norm )"
{ [ -n "$PD4" ] && [ "$PD4" = "$REF4" ]; } && ok "pushdown equivalence: ccx(all,…) as and()'s first arg matches its unpushed control" \
    || no "ccx(all,…) pushdown differs from its unpushed control"
PD3="$( q 'and(kind(all,fn),callers(name("d4"),3))'          | norm )"        # predicate(all,…) as the FIRST arg
REF3="$( q 'and(kind(or(all,all),fn),callers(name("d4"),3))' | norm )"
[ "$PD3" = "$REF3" ] && ok "pushdown equivalence: kind(all,…) as and()'s first arg matches its unpushed control" \
    || no "kind(all,…) pushdown differs from its unpushed control"

# ── C3: the and(∅,X) trap — one arm legitimately empty must NOT short-circuit evaluation of the OTHER arm.
#    cx(all,999999) is pushdown-eligible AND empty (no fixture function has cx that high) — a naive
#    implementation that skips the other and()-arm once either side looks empty would never call sourceName()
#    on the buried typo, so its did-you-mean refusal would silently vanish (exit 0, not exit 1). Both arg
#    orders, so the trap is caught whether the empty side parses first or second. ─────────────────────────
[ "$( ec 'and(cx(all,999999),name("notARealSymbolXYZ"))' )" = 1 ] \
    && ok "and(empty pushdown predicate, name()-typo): typo still refused — right arm still evaluated" \
    || no "and(empty pushdown side, typo side) did not refuse (exit != 1) — right arm was short-circuited away"
[ "$( ec 'and(name("notARealSymbolXYZ"),cx(all,999999))' )" = 1 ] \
    && ok "and(name()-typo, empty pushdown predicate): typo still refused — left arm still evaluated" \
    || no "and(typo side, empty pushdown side) did not refuse (exit != 1) — left arm was short-circuited away"

# ── ranking + --top-k cap: a broad node-set is ranked by importance and capped (no token bomb); count = the
#    TRUE total, shown = what was emitted. (8 fns in the fixture, capped to 3.) ──────────────────────────
capout="$( perl -e 'alarm 15; exec @ARGV' "$BIN" "$FIX" --graph-query='kind(all,fn)' --top-k=3 --no-cache 2>/dev/null )"
capc="$( printf '%s' "$capout" | grep -oE 'count="[0-9]+"' | grep -oE '[0-9]+' )"
caps="$( printf '%s' "$capout" | grep -oE 'shown="[0-9]+"' | grep -oE '[0-9]+' )"
capf="$( printf '%s' "$capout" | grep -oE 'capped="[01]"' | grep -oE '[01]' )"
{ [ "$capc" = 8 ] && [ "$caps" = 3 ] && [ "$capf" = 1 ]; } \
    && ok "--top-k cap: kind(all,fn) --top-k=3 → count=8 (true total) shown=3 capped=1 (ranked + capped)" \
    || no "--top-k cap wrong (count=$capc shown=$caps capped=$capf, want 8/3/1)"

# §P8 vocabulary: count=/shown= shipped with NO capped=, so a caller had to know the default top-k to tell
# a complete answer from a truncated one. Rule 3 (src/pageview.h, THE TRUNCATION VOCABULARY): the bit rides
# with shown= ALWAYS — including the untruncated case, where it must read "0" and never go missing.
fullout="$( perl -e 'alarm 15; exec @ARGV' "$BIN" "$FIX" --graph-query='kind(all,fn)' --no-cache 2>/dev/null )"
printf '%s' "$fullout" | grep -qE 'count="8" shown="8" capped="0"' \
    && ok "--graph-query untruncated: count=8 shown=8 capped=\"0\" (no false alarm, no missing bit)" \
    || no "--graph-query untruncated does not report count=8 shown=8 capped=\"0\""

# ── robustness: parse errors + a malformed regex DEGRADE to a clean exit 1 (no hang, no crash) ─────────
if [ "$( ec 'callers(name("x")' )" = 1 ]; then ok "malformed expression → exit 1 (parse error reported)"; else no "malformed expr should exit 1"; fi
if [ "$( ec 'frobnicate(all)' )"   = 1 ]; then ok "unknown operator → exit 1"; else no "unknown op should exit 1"; fi
if [ "$( ec 'file(all,"a{2,")' )"  = 1 ]; then ok "malformed file() regex → degrades to exit 1 (no hang/crash)"; else no "bad regex should exit 1"; fi

# ── cycle-safety: a self-recursive function's closure must terminate (seen-set caps each node once) ────
perl -e 'alarm 8; exec @ARGV' "$BIN" "$FIX" --graph-query='callers(name("rec"),9)' --no-cache >/dev/null 2>&1; rcy=$?
if [ "$rcy" = 0 ]; then ok "cycle-safety: self-recursive rec() closure terminates (no hang on a cyclic call graph)"; else no "rec closure hung/failed (exit $rcy)"; fi

# ── determinism + well-formedness ─────────────────────────────────────────────────────────────────────
A="$( q 'and(kind(all,fn),callers(name("d4"),3))' )"; B="$( q 'and(kind(all,fn),callers(name("d4"),3))' )"
if [ "$A" = "$B" ]; then ok "deterministic (composed query byte-identical run-to-run)"; else no "non-deterministic"; fi
if command -v xmllint >/dev/null 2>&1; then
    if q 'and(callers(name("d4"),3),kind(all,fn))' | xmllint --noout - 2>/dev/null; then ok "xml well-formed"; else no "xml malformed"; fi
else
    printf '  SKIP  xml well-formed (no xmllint)\n'
fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail

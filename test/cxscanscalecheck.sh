#!/usr/bin/env bash
# cxscanscalecheck.sh — CX-SCAN-SCALE: the two per-node scans the Clojure control forms (#997) and CX-PARITY added to the
# fused complexity walk do work linear in the width of the form they read.
#
# THE COSTS (both counted, never timed: the RIPWIRE_STATS line `[mem] cx_scan clj_bind_slots=S java_label_steps=J`).
#   Clojure. A control head (`if`, `when`, `and`, `or`, `for`, `case`, ...) is a keyword only while no enclosing scope binds
#   its name, so every head asks each enclosing let/loop/for/doseq/if-let/fn scope "do you bind me here". The answer was
#   taken by rescanning the scope's WHOLE binding vector for every head: `(let [a0 (if ..) ... aN (if ..)] ..)` visited
#   2N^2 slots, and an `(and ..)` list asked three times (its facts, its own boolean run, its parent's). A scope's answer
#   for one name is a byte range that does not depend on who asks, so it is now taken once per (scope, name) per function
#   (ingest_clojure.h clojureScopeBindSpan, kept in CcAccum::clojureScopes) and every head reads it with one lookup.
#   `clj_bind_slots` counts the form slots those scans visit.
#   Java. A `switch_block_statement_group` is the default arm when one of its leading labels is `default`. The labels were
#   read with an indexed `ts_node_named_child( n, i )` loop and each label's tokens with an indexed `ts_node_child`, which
#   restart from the first child on every call (src/infra/tschildren.h). Both are one cursor pass now.
#   `java_label_steps` counts child steps: one per group child the cursor passes plus every token of a label it reads. On a
#   binary that still indexes, the call at index i is charged i + 1 and a label of C tokens C( C + 1 ) / 2 (the restart,
#   the cost model of node.c's ts_node__child on a flat child list). That charge is a MODEL of the indexed loop, not a
#   reading of tree-sitter, and nothing here is timed: S5 proves the indexed loops are gone, not how slow they were.
#   The vendored grammar gives every stacked `case i:` its own group (f has cx N + 1 on S4), so S4 was linear before the
#   change too (2414 -> 4814 steps on the pre-change binary): it is a guard on that shape, and S5 is the arm that was red.
#
# THE ARMS, each at widths N and 2N of one generated function `f`:
#   P   PREMISE — every run exits 0, prints the counter line, and `f` has the cx its width implies, so the walk entered
#       the path the counter measures. FAILS otherwise (a ratio over a path that never ran proves nothing).
#   S1  let_if     `(let [a0 (if x 0 0) ... ] x)`: N control heads inside one N-pair binding vector.
#   S2  let_and    the same with `(and x i)` initialisers: the head that asked three times.
#   S3  let_body   an N-pair vector of plain bindings and N `(when ..)` forms in the body.
#   S4  java_labels  N stacked `case i:` labels over one body (one group each in the vendored grammar; a guard, see above).
#   S5  java_wide    one `case 0, /*c*/ 1, /*c*/ ... :` label of N constants with a comment after each.
#       Each: the counter at 2N is at most 2.5x the counter at N (linear is 2x; the rescan and the restart are 4x).
#   E   ANSWERS — shadowing still reads per site: one scope asked about one name before its binding, after it, and from
#       the body; an if-let whose else branch does not see the binding; a :let clause; a letfn; a function parameter.
#   D   determinism: two runs of the 2N let_if map are byte-identical.
#
# Usage:  bash test/cxscanscalecheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/cxscanscalecheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "cxscanscalecheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/home"; export HOME="$TMP/home"

N=300; N2=$(( 2 * N ))
python3 - "$TMP" "$N" "$N2" <<'PY'
import os, sys
tmp, sizes = sys.argv[1], [ int( a ) for a in sys.argv[2:] ]
def put( shape, n, name, text ):
    d = os.path.join( tmp, f"{shape}_{n}" ); os.makedirs( d, exist_ok=True )
    with open( os.path.join( d, name ), "w" ) as f:
        f.write( text )
for n in sizes:
    put( "let_if", n, "c.clj", "(ns p.c)\n(defn f [x]\n (let [\n" + "\n".join( f"  a{i} (if x {i} 0)" for i in range( n ) ) + "]\n  x))\n" )
    put( "let_and", n, "c.clj", "(ns p.c)\n(defn f [x]\n (let [\n" + "\n".join( f"  a{i} (and x {i})" for i in range( n ) ) + "]\n  x))\n" )
    put( "let_body", n, "c.clj", "(ns p.c)\n(defn f [x]\n (let [" + " ".join( f"b{i} {i}" for i in range( n ) ) + "]\n"
                                  + "\n".join( f"  (when x {i})" for i in range( n ) ) + "))\n" )
    put( "java_labels", n, "W.java", "class W {\n    int f( int x ) {\n        int r = 0;\n        switch( x ) {\n"
                                     + "".join( f"            case {i}:\n" for i in range( n ) )
                                     + "                r = 1;\n                break;\n            default:\n                r = 2;\n        }\n        return r;\n    }\n}\n" )
    put( "java_wide", n, "W.java", "class W {\n    int f( int x ) {\n        int r = 0;\n        switch( x ) {\n            case "
                                   + ", ".join( f"{i} /*c*/" for i in range( n ) )
                                   + ":\n                r = 1;\n                break;\n            default:\n                r = 2;\n        }\n        return r;\n    }\n}\n" )
d = os.path.join( tmp, "answers" ); os.makedirs( d, exist_ok=True )
with open( os.path.join( d, "c.clj" ), "w" ) as f:
    f.write( """(ns p.a)
(defn seqlet [x]
  (let [a (if x 1 2)
        if (fn [& _] 0)
        b (if x 1 2)
        c (when x 1)]
    (if x 1 2)
    (when x 2)))
(defn iflet [x]
  (if-let [when x]
    (when 1)
    (when x 2)))
(defn forlet [xs]
  (doseq [x xs :let [when inc]]
    (when x)
    (if x 1 2)))
(defn viaparam [when x]
  (when x 1)
  (if x 1 2))
(defn vialetfn [x]
  (letfn [(when [a] a)]
    (when x)
    (if x 1 2)))
(defn plain [x]
  (when x (if x 1 2)))
""" )
PY

# run DIR TAG: stdout, stderr and rc of one cold --metrics map of $TMP/DIR into $TMP/TAG.{out,err,rc}
run(){ ( cd "$TMP/$1" || exit 1; RIPWIRE_STATS=1 "$BIN" "$TMP/$1" --metrics --no-cache </dev/null >"$TMP/$2.out" 2>"$TMP/$2.err" ); echo $? >"$TMP/$2.rc"; }
count(){ grep -m1 '^\[mem\] cx_scan ' "$TMP/$1.err" | grep -oE "$2=[0-9]+" | cut -d= -f2; }
cxOf(){ python3 -c 'import sys, xml.etree.ElementTree as ET
print( next( ( s.get( "cx", "1" ) for s in ET.parse( sys.argv[1] ).iter( "s" ) if s.get( "n" ) == sys.argv[2] ), "none" ) )' "$TMP/$1.out" "$2" 2>/dev/null; }

# arm ID SHAPE FIELD CX_AT_N CX_AT_2N WHAT
arm(){
    local id="$1" shape="$2" field="$3" cx1="$4" cx2="$5" what="$6" a b
    run "${shape}_${N}" "${shape}_a"; run "${shape}_${N2}" "${shape}_b"
    a="$( count "${shape}_a" "$field" )"; b="$( count "${shape}_b" "$field" )"
    echo "  INFO  $id $shape: $field at N=$N: ${a:-none}, at N=$N2: ${b:-none}; cx(f) $( cxOf "${shape}_a" f ) / $( cxOf "${shape}_b" f )"
    if [ "$( cat "$TMP/${shape}_a.rc" )" = 0 ] && [ "$( cat "$TMP/${shape}_b.rc" )" = 0 ] && [ "${a:-0}" -gt 0 ] && [ "${b:-0}" -gt 0 ] \
       && [ "$( cxOf "${shape}_a" f )" = "$cx1" ] && [ "$( cxOf "${shape}_b" f )" = "$cx2" ]; then
        ok "P/$id premise: $shape ran, counted, and f has cx $cx1 / $cx2"
    else
        no "P/$id premise: $shape rc=$( cat "$TMP/${shape}_a.rc" )/$( cat "$TMP/${shape}_b.rc" ) $field='${a:-none}'/'${b:-none}' cx(f)=$( cxOf "${shape}_a" f )/$( cxOf "${shape}_b" f ), expected cx $cx1/$cx2 and a counter above 0"
        return
    fi
    if [ $(( b * 10 )) -le $(( a * 25 )) ]; then
        ok "$id $what: $field $a -> $b for 2x the width"
    else
        no "$id $what: $field $a -> $b for 2x the width (want <= 2.5x; a rescan or an indexed restart is 4x)"
    fi
}
arm S1 let_if      clj_bind_slots   $(( N + 1 )) $(( N2 + 1 )) "control heads inside one binding vector"
arm S2 let_and     clj_bind_slots   $(( N + 1 )) $(( N2 + 1 )) "(and ..) initialisers inside one binding vector"
arm S3 let_body    clj_bind_slots   $(( N + 1 )) $(( N2 + 1 )) "body forms under one wide binding vector"
arm S4 java_labels java_label_steps $(( N + 1 )) $(( N2 + 1 )) "stacked case labels over one body"
arm S5 java_wide   java_label_steps 2 2 "one case label of many constants, a comment after each"

run answers ans
want="seqlet:4 iflet:3 forlet:3 viaparam:2 vialetfn:2 plain:3"
got=""
for spec in $want; do got="$got ${spec%%:*}:$( cxOf ans "${spec%%:*}" )"; done
got="${got# }"
if [ "$( cat "$TMP/ans.rc" )" = 0 ] && [ "$got" = "$want" ]; then ok "E shadowing is read per site: $got"; else no "E shadowing answers: got '$got', expected '$want' (rc=$( cat "$TMP/ans.rc" ))"; fi

run "let_if_${N2}" det
if [ "$( cat "$TMP/det.rc" )" = 0 ] && cmp -s "$TMP/let_if_b.out" "$TMP/det.out"; then ok "D two runs of the 2N let_if map are byte-identical"; else no "D the 2N let_if map is not deterministic (rc=$( cat "$TMP/det.rc" ))"; fi

[ "$fail" = 0 ] && echo "cxscanscalecheck: PASS" || echo "cxscanscalecheck: FAIL"
exit "$fail"

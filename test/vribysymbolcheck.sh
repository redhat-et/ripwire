#!/usr/bin/env bash
# vribysymbolcheck.sh — VRI-BY-SYMBOL: a --path bridge walk reads each reached function's OWN index rows, not the whole index.
#
# THE COST. When from= has no directed call path to to=, the bridge walk (pathgaps.h pathBridge) asks every function the search
# reached for its forward hops (backhops.h ForwardHops::forwardHops). Each ask ran ValueRefIndex::madeIn (every container
# Through reference of the tree, and every parameter-Through owner), PatternIndex::sitesIn (every usable template lookup) and
# HandlerRules::sitesIn (every post site), keeping the few made in that one function: reached functions x index rows. The rows
# are now sorted by the function that makes them once (valuerefindex.h RefsByMaker), so an ask reads one range.
#
# THE ARMS (counts read off the RIPWIRE_STATS line `[stats] vri_by_symbol made_in_asks= made_in_steps= sites_in_asks=
# sites_in_steps= …`; steps = index rows the asks examined), on generated trees of N functions the walk reaches, at N and 2N:
#   P1  PREMISE — the walk enters: reachable="0", one ask per reached function (asks >= N) and steps > 0, on both trees; and the
#       C tree's --callees=node_000003 prints a through= row (the Through reference is indexed). FAILS on fewer: a walk that
#       never asks proves nothing about how its asks scale.
#   S1  C tree, every function calls through an element of its file's table (role Through): made_in_steps at 2N are at most
#       2.5x those at N (one row per function is 2x; a rescan of the index per function is 4x).
#   S2  Python tree, every function makes one template lookup (`getattr( h, 'on_' + k )( v )`, role Pattern): sites_in_steps at
#       2N are at most 2.5x those at N.
#   D   determinism: two runs of each 2N tree are byte-identical.
# The answers' bytes against the binary before the change are compared with cmp when the change lands, not by an arm: a gate has one binary.
#
# Usage:  bash test/vribysymbolcheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/vribysymbolcheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "vribysymbolcheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/home"; export HOME="$TMP/home"

# genc N: $TMP/c_N — a binary call tree node_000000 -> node_{2i+1}, node_{2i+2} over N C functions, 200 a file, each also
# calling through its file's static table; island_target is called by nothing
genc(){
    local n="$1" d="$TMP/c_$1"
    mkdir -p "$d"
    awk -v n="$n" -v d="$d" 'BEGIN {
        f = d "/ops.c"; print "typedef int (*op_t)( int );" > f
        for( k = 0; k < 8; k++ ) { printf "int h%d( int v ) { return v + %d; }\n", k, k > f }
        print "int island_target( int v ) { return v; }" > f; close( f )
        for( lo = 0; lo < n; lo += 200 ) {
            hi = lo + 200 < n ? lo + 200 : n; f = sprintf( "%s/tree_%05d.c", d, lo / 200 )
            print "typedef int (*op_t)( int );" > f
            for( k = 0; k < 8; k++ ) { printf "int h%d( int v );\n", k > f }
            print "static op_t ops[8] = { h0, h1, h2, h3, h4, h5, h6, h7 };" > f
            for( i = lo; i < hi; i++ ) { for( c = 2 * i + 1; c <= 2 * i + 2; c++ ) { if( c < n ) { printf "int node_%06d( int v );\n", c > f } } }
            for( i = lo; i < hi; i++ ) {
                printf "int node_%06d( int v )\n{\n    v += ops[%d]( v );\n", i, i % 8 > f
                for( c = 2 * i + 1; c <= 2 * i + 2; c++ ) { if( c < n ) { printf "    v += node_%06d( v );\n", c > f } }
                print "    return v;\n}" > f
            }
            close( f )
        }
    }'
}
# genpy N: $TMP/py_N — the same tree as Python functions, each making one template lookup on a class of 8 methods
genpy(){
    local n="$1" d="$TMP/py_$1"
    mkdir -p "$d"
    awk -v n="$n" 'BEGIN {
        print "class H:"
        for( k = 0; k < 8; k++ ) { printf "    def on_%d( self, v ):\n        return v + %d\n", k, k }
        print "\ndef island_target( v ):\n    return v\n"
        for( i = 0; i < n; i++ ) {
            printf "def node_%06d( h, k, v ):\n    v += getattr( h, \"on_\" + k )( v )\n", i
            for( c = 2 * i + 1; c <= 2 * i + 2; c++ ) { if( c < n ) { printf "    v += node_%06d( h, k, v )\n", c } }
            print "    return v\n"
        }
    }' > "$d/tree.py"
}
# run DIR TAG ARGS...: stdout, stderr and rc of one answer over $TMP/DIR into $TMP/TAG.{out,err,rc}
run(){ local d="$1" t="$2"; shift 2; ( cd "$TMP/$d" || exit 1; RIPWIRE_STATS=1 "$BIN" "$TMP/$d" --no-cache "$@" </dev/null >"$TMP/$t.out" 2>"$TMP/$t.err" ); echo $? >"$TMP/$t.rc"; }
count(){ grep -m1 '^\[stats\] vri_by_symbol ' "$TMP/$1.err" | grep -oE "(^| )$2=[0-9]+" | cut -d= -f2; }

N=1000; N2=$(( 2 * N )); PATHQ="--path=node_000000,island_target"
genc "$N"; genc "$N2"; genpy "$N"; genpy "$N2"
run "c_$N" c1 "$PATHQ"; run "c_$N2" c2 "$PATHQ"; run "py_$N" p1 "$PATHQ"; run "py_$N2" p2 "$PATHQ"
run "c_$N" callees --callees=node_000003

premise=1
for t in c1 c2 p1 p2; do
    n="$N"; case "$t" in *2) n="$N2" ;; esac
    f=made_in; case "$t" in p*) f=sites_in ;; esac
    rc="$( cat "$TMP/$t.rc" )"; a="$( count "$t" "${f}_asks" )"; s="$( count "$t" "${f}_steps" )"
    echo "  INFO  $t: functions=$n ${f}_asks=${a:-none} ${f}_steps=${s:-none} targets_steps=$( count "$t" targets_steps ) rc=$rc"
    if [ "$rc" != 0 ] || [ "${a:-0}" -lt "$n" ] || [ "${s:-0}" -le 0 ] || ! grep -q 'reachable="0"' "$TMP/$t.out"; then premise=0; fi
done
# the --callees premise reads its exit status too (CodeRabbit #1009 #26): a run that failed after printing a through= row is no premise
if [ "$( cat "$TMP/callees.rc" 2>/dev/null )" != 0 ]; then echo "  INFO  callees: rc=$( cat "$TMP/callees.rc" 2>/dev/null || echo none )"; premise=0; fi
grep -q 'through="' "$TMP/callees.out" || premise=0
if [ "$premise" = 1 ]; then
    ok "P1 every walk answers reachable=0, asks once per reached function and reads index rows; the C tree's Through is a through= row"
else
    no "P1 premise: a run failed, reached a path, asked fewer than its functions, read no row, or --callees shows no through= (INFO lines above)"
fi

# ratio ARM FIELD T1 T2 WHAT: steps at 2N <= 2.5x steps at N
ratio(){
    local s1 s2; s1="$( count "$3" "$2" )"; s2="$( count "$4" "$2" )"
    if [ "${s1:-0}" -gt 0 ] && [ $(( ${s2:-0} * 10 )) -le $(( s1 * 25 )) ]; then
        ok "$1 $5 grow with the functions, not their square: $2 $s1 -> $s2 for 2x the functions"
    else
        no "$1 $5: $2 '${s1:-none}' -> '${s2:-none}' for 2x the functions (want <= 2.5x; a rescan of the index per function is 4x)"
    fi
}
ratio S1 made_in_steps c1 c2 "Through rows read"
ratio S2 sites_in_steps p1 p2 "template lookups read"

run "c_$N2" c2b "$PATHQ"; run "py_$N2" p2b "$PATHQ"
if [ "$( cat "$TMP/c2b.rc" )" = 0 ] && cmp -s "$TMP/c2.out" "$TMP/c2b.out" && [ "$( cat "$TMP/p2b.rc" )" = 0 ] && cmp -s "$TMP/p2.out" "$TMP/p2b.out"; then
    ok "D two runs of each 2N tree are byte-identical"
else
    no "D a 2N answer is not deterministic (rc c=$( cat "$TMP/c2b.rc" ) py=$( cat "$TMP/p2b.rc" ))"
fi

[ "$fail" = 0 ] && echo "vribysymbolcheck: PASS" || echo "vribysymbolcheck: FAIL"
exit "$fail"

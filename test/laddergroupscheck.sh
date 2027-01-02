#!/usr/bin/env bash
# laddergroupscheck.sh — LADDER-GROUPS: the hedge ladder (resolveworker.h ladderProves) asks its per-candidate question of the
# candidates a call's own facts leave open, not of every namesake of every call.
#
# THE COST. A call no rule answers binds by name: the ladder asked ladderProves of EVERY definition of the name, for EVERY such
# call. For one popular name that is (call sites nothing proves) x (definitions): both grow with the corpus, so the work is
# quadratic in it. Most of those asks have an answer the call alone decides — a member call through a parameter or a local
# proves no candidate; a bare call inside a class can only be proven a member of a class in the caller's base cone (at most
# kWalkCap names) or a free function; a bare call outside any class only a free function. The candidates are grouped ONCE per
# (name, language) list — free ones, and class-owned ones by owner name — and a call visits the groups its facts leave open.
#
# WHAT THIS DOES NOT BOUND. The EDGES: a call nothing proves still keeps every same-directory namesake (via="name"), so the
# generated trees below still hold N x N edges and the tier loop and the edge store still cost N x N. That is the answer, and
# this gate pins it unchanged (E1). Only the proof work is gated.
#
# THE ARMS (counts read off the RIPWIRE_STATS line `[mem] ladder sites=S cands=C grouped=G`: S calls entered the hedge ladder,
# C candidates were asked ladderProves, G of the calls were answered through the groups), on generated C++ trees of N
# definitions of one method name (N classes, one file each) and N callers making 2 calls each, at N and 2N:
#   member  the callers call `box.helper()` through a template-typed parameter
#   bare    the callers are methods of N other classes making the bare call `helper()`
#   free    the callers are free functions making the bare call `helper()`
#   P1  PREMISE — every generated call reaches the ladder: sites == 2N at each size, for each shape. FAILS otherwise (a run
#       whose calls never reach the ladder proves nothing about how the ladder scales).
#   S1  ladder work (sites + cands) at 2N is at most 2.5x that at N, for each shape (a candidate asked per call is 4x).
#   E1  the answer is the one the per-candidate ladder gave: `[mem] edge marks edges=` and `name-only=` are N x N at each size.
#   D   determinism: two runs of the widest tree of each shape are byte-identical.
#
# Usage:  bash test/laddergroupscheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/laddergroupscheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" laddergroupscheck   # a binary that cannot run fails every arm: stop before them
echo "laddergroupscheck: BIN=$BIN"

TMP="$( mktemp -d )" || { echo "laddergroupscheck: mktemp -d failed"; exit 2; }
[ -d "$TMP" ] || { echo "laddergroupscheck: no scratch directory"; exit 2; }
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/home"; export HOME="$TMP/home"

# gen SHAPE N: $TMP/SHAPE_N holds N definitions of Box_i::helper (d_i.cpp) and N callers (c_i.cpp) of 2 calls each
gen(){
    local shape="$1" n="$2" d="$TMP/$1_$2" i
    mkdir -p "$d"
    for (( i = 0; i < n; i++ )); do
        printf 'struct Box_%05d { int helper( int x ); };\nint Box_%05d::helper( int x ) { return x + %d; }\n' "$i" "$i" "$i" > "$d/d_$i.cpp"
        case "$shape" in
            member) printf 'template<class T> int run_%05d( T& box, int v )\n{\n    int s = 0;\n    s += box.helper( v );\n    s += box.helper( v + 1 );\n    return s;\n}\n' "$i" ;;
            bare)   printf 'struct User_%05d { int run( int v ); };\nint User_%05d::run( int v )\n{\n    int s = 0;\n    s += helper( v );\n    s += helper( v + 1 );\n    return s;\n}\n' "$i" "$i" ;;
            free)   printf 'int run_%05d( int v )\n{\n    int s = 0;\n    s += helper( v );\n    s += helper( v + 1 );\n    return s;\n}\n' "$i" ;;
        esac > "$d/c_$i.cpp"
    done
}
# run DIR TAG: stdout, stderr and rc of one map of $TMP/DIR into $TMP/TAG.{out,err,rc}
run(){ ( cd "$TMP/$1" || exit 1; RIPWIRE_STATS=1 "$BIN" "$TMP/$1" --no-cache </dev/null >"$TMP/$2.out" 2>"$TMP/$2.err" ); echo $? >"$TMP/$2.rc"; }
# count TAG LINE FIELD: one field of one `[mem] LINE ` row
count(){ grep -m1 "^\[mem\] $2 " "$TMP/$1.err" | grep -oE "(^| )$3=[0-9]+" | cut -d= -f2; }

N=40; N2=$(( 2 * N ))
for shape in member bare free; do
    gen "$shape" "$N"; gen "$shape" "$N2"
    run "${shape}_$N" "${shape}1"; run "${shape}_$N2" "${shape}2"
    premise=1; answer=1
    for t in 1 2; do
        n="$N"; [ "$t" = 2 ] && n="$N2"
        rc="$( cat "$TMP/$shape$t.rc" )"
        s="$( count "$shape$t" ladder sites )"; c="$( count "$shape$t" ladder cands )"; g="$( count "$shape$t" ladder grouped )"
        e="$( count "$shape$t" 'edge marks' edges )"; o="$( count "$shape$t" 'edge marks' name-only )"
        echo "  INFO  $shape N=$n: sites=${s:-none} cands=${c:-none} grouped=${g:-none} edges=${e:-none} name-only=${o:-none} rc=$rc"
        if [ "$rc" != 0 ] || [ "${s:-0}" != $(( 2 * n )) ]; then premise=0; fi
        if [ "${e:-0}" != $(( n * n )) ] || [ "${o:-0}" != $(( n * n )) ]; then answer=0; fi
    done
    if [ "$premise" = 1 ]; then ok "P1 $shape: every run exits 0 and each of its 2N calls reaches the ladder"; else no "P1 $shape premise: a run failed or its ladder sites are not 2N (INFO lines above)"; fi
    s1="$( count "${shape}1" ladder sites )"; c1="$( count "${shape}1" ladder cands )"; w1=$(( ${s1:-0} + ${c1:-0} ))
    s2="$( count "${shape}2" ladder sites )"; c2="$( count "${shape}2" ladder cands )"; w2=$(( ${s2:-0} + ${c2:-0} ))
    # every counter must have printed (CodeRabbit #1009 #23: a missing cands= read as 0, so S1 passed at exactly 2x)
    if [ -z "$s1" ] || [ -z "$c1" ] || [ -z "$s2" ] || [ -z "$c2" ]; then
        no "S1 $shape: a ladder counter did not print (sites=${s1:-none}/${s2:-none} cands=${c1:-none}/${c2:-none})"
    elif [ "$w1" -gt 0 ] && [ $(( w2 * 10 )) -le $(( w1 * 25 )) ]; then
        ok "S1 $shape: ladder work (sites + cands) grows linearly: $w1 -> $w2 for 2x the definitions and calls"
    else
        no "S1 $shape: ladder work (sites + cands) $w1 -> $w2 for 2x the definitions and calls (want <= 2.5x; a candidate asked per call is 4x)"
    fi
    if [ "$answer" = 1 ]; then ok "E1 $shape: every call keeps every namesake by name (edges = name-only = N x N) at both sizes"; else no "E1 $shape: edges / name-only are not N x N (INFO lines above)"; fi
    run "${shape}_$N2" "${shape}d"
    if [ "$( cat "$TMP/${shape}d.rc" )" = 0 ] && cmp -s "$TMP/${shape}2.out" "$TMP/${shape}d.out"; then
        ok "D $shape: two runs at 2N are byte-identical"
    else
        no "D $shape: the 2N map is not deterministic (rc=$( cat "$TMP/${shape}d.rc" ))"
    fi
done

[ "$fail" = 0 ] && echo "laddergroupscheck: PASS" || echo "laddergroupscheck: FAIL"
exit "$fail"

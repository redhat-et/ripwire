#!/usr/bin/env bash
# louvainscratchcheck.sh — LOUVAIN-MEMSET: Louvain local-moving resets only the scratch a node touched, never a table the size of
# the largest neighbour set seen.
#
# THE COST. src/graph.h louvainLocalMoving sums, per node, the edge weight toward each neighbouring community. That sum lived in
# a HashMap cleared once per node per pass, and ankerl's clear() zeroes the whole bucket array, which grows to the largest
# neighbour-community set any node had (a hub) and never shrinks. Every node after the hub paid that memset: on openclaw
# --html, __bzero was 86-91 % of the page phase (21-34 s of 25-39 s, `sample`, GRAPH-MAP 12-07). The sum now lives in a dense
# array indexed by community plus the list of communities this node touched, and only that list is reset.
#
# THE ARMS (counts read off the RIPWIRE_STATS line `[stats] louvain nodes= passes= visits= reset_slots=`; visits = neighbour
# edges the passes read, reset_slots = scratch entries the per-node resets wrote), on a generated hub tree: hub() in a.c calls
# K leaves, so the hub (the lowest id, visited first) touches K communities and every leaf after it has one neighbour:
#   P  PREMISE — the --communities run prints the line with nodes >= K and visits >= 2K (both ends of each hub edge). FAILS on
#      a binary without the line: an arm that saw no count proves nothing about the reset.
#   S1 reset_slots <= visits, at K and 2K: each reset entry was touched by an edge visit. A full clear of the scratch per node
#      writes about nodes x communities entries, which is K^2-shaped here.
#   S2 reset_slots at 2K are at most 2.5x those at K (linear is 2x; a per-node clear sized by the hub is 4x).
#   D  determinism: two --communities runs of the 2K tree are byte-identical.
# The module answers' bytes against the binary before the change were compared with cmp when the change landed (--communities,
# --zoom, --partition, --plan-lanes and the --html page on this repo, fixtures and openclaw), not by an arm: a gate has one binary.
#
# MUTATION CONTROL. Restore the full clear (std::fill the scratch per node, counting N slots) and S1/S2 go red; point the gate at
# a binary built before the change and P goes red.
#
# Usage:  bash test/louvainscratchcheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/louvainscratchcheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" louvainscratchcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "louvainscratchcheck: python3 required"; exit 2; }
echo "louvainscratchcheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/home"; export HOME="$TMP/home"

# genhub K: $TMP/hub_K — hub() in a.c calls leaf_000000 .. leaf_<K-1>, 200 leaves a file in b_NNN.c
genhub(){
    python3 - "$TMP/hub_$1" "$1" <<'PY'
import os, sys
d, k = sys.argv[1], int(sys.argv[2])
os.makedirs(d, exist_ok=True)
with open(os.path.join(d, "a.c"), "w") as f:
    f.write("".join(f"int leaf_{i:06d}(int x);\n" for i in range(k)))
    f.write("int hub(int x)\n{\n    int s = 0;\n")
    f.write("".join(f"    s += leaf_{i:06d}(x);\n" for i in range(k)))
    f.write("    return s;\n}\n")
for b in range(0, k, 200):
    with open(os.path.join(d, f"b_{b // 200:03d}.c"), "w") as f:
        f.write("".join(f"int leaf_{i:06d}(int x)\n{{\n    return x + {i};\n}}\n" for i in range(b, min(k, b + 200))))
PY
}

# run K TAG ARGS…: RIPWIRE_STATS=1 --no-cache run on hub_K; stdout/stderr/rc in $TMP/TAG.{out,err,rc}
run(){ local k="$1" t="$2"; shift 2; ( cd "$TMP/hub_$k" || exit 1; RIPWIRE_STATS=1 "$BIN" "$TMP/hub_$k" --no-cache "$@" </dev/null >"$TMP/$t.out" 2>"$TMP/$t.err" ); echo $? >"$TMP/$t.rc"; }
# field TAG NAME: NAME= off the FIRST `[stats] louvain` line (the level-0 call), or empty
field(){ grep -m1 '^\[stats\] louvain ' "$TMP/$1.err" | tr ' ' '\n' | sed -n "s/^$2=//p"; }

K1=1500; K2=3000
genhub $K1; genhub $K2
run $K1 k1 --communities; run $K2 k2 --communities; run $K2 k2b --communities

echo "-- (P) premise: the louvain line is there and the passes read the hub's edges"
for t in k1 k2; do
    k=$K1; [ $t = k2 ] && k=$K2
    rc="$( cat "$TMP/$t.rc" )"; n="$( field $t nodes )"; v="$( field $t visits )"
    if [ "$rc" = 0 ] && [ -n "$n" ] && [ -n "$v" ] && [ "$n" -ge "$k" ] && [ "$v" -ge $(( 2 * k )) ]; then
        ok "P $t: rc=0, nodes=$n >= $k, visits=$v >= $(( 2 * k ))"
    else
        no "P $t: rc=$rc, no usable '[stats] louvain' line (nodes='$n' visits='$v', want nodes >= $k, visits >= $(( 2 * k ))): $( head -c 300 "$TMP/$t.err" )"
    fi
done

echo "-- (S) the per-node reset writes only what the node touched"
r1="$( field k1 reset_slots )"; v1="$( field k1 visits )"; r2="$( field k2 reset_slots )"; v2="$( field k2 visits )"
if [ -n "$r1" ] && [ -n "$v1" ] && [ -n "$r2" ] && [ -n "$v2" ]; then
    for kv in "$K1 $r1 $v1" "$K2 $r2 $v2"; do
        set -- $kv
        if [ "$2" -le "$3" ]; then
            ok "S1 K=$1: reset_slots=$2 <= visits=$3"
        else
            no "S1 K=$1: reset_slots=$2 > visits=$3 — the reset writes entries no edge touched"
        fi
    done
    if [ "$r1" -gt 0 ] && [ $(( r2 * 10 )) -le $(( r1 * 25 )) ]; then
        ok "S2 reset_slots $r1 -> $r2 at 2x leaves (<= 2.5x)"
    else
        no "S2 reset_slots $r1 -> $r2 at 2x leaves (want > 0 and <= 2.5x; a hub-sized clear per node is 4x)"
    fi
else
    no "S: no reset_slots/visits to compare (k1: '$r1'/'$v1', k2: '$r2'/'$v2')"
fi

echo "-- (D) determinism"
if [ -s "$TMP/k2.out" ] && cmp -s "$TMP/k2.out" "$TMP/k2b.out"; then
    ok "D two --communities runs of the K=$K2 tree are byte-identical ($( wc -c <"$TMP/k2.out" | tr -d ' ') B)"
else
    no "D two --communities runs of the K=$K2 tree differ, or are empty"
fi

[ "$fail" = 0 ] && { echo "ALL PASS"; exit 0; }
echo "FAILURES above"; exit 1

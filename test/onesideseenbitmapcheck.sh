#!/usr/bin/env bash
# onesideseenbitmapcheck.sh — ONESIDE-SEEN-BITMAP: the one-side reach walk dedups its next level with a byte per node, not
# with a scan of the level it is building (src/foronesidereach.h, addShortestPathNodes).
#
# WHAT WAS QUADRATIC. `!std::ranges::contains( next, v )` ran per EDGE and scanned the whole partial level, so the walk cost
# O( edges x level width ). A hub with thousands of same-distance callees is the input: every one of them lands in the same
# level, and each arrival re-reads the ones before it.
#
# WHAT THE HOIST ASSERTS, and what this gate measures. `seen` is a membership side-table allocated ONCE per call (a per-level
# allocation would trade the scan for a whole-graph zero-fill) and cleared for the nodes it marked; `next` stays the ordered
# vector whose order the rows carry, so no row moves. RIPWIRE_ONESIDE_SEEN_STATS=1 prints
# `nodes= path_nodes= probes= comparisons=` on stderr, once per walk.
#
# Arms:
#   P  [premise] the wide task answers and the walk is actually wide — probes at least 2x the level width the fixture
#      builds; an arm measured on a one-edge walk would be vacuous
#   A  [the hoist] comparisons == probes: ONE byte read per edge, whatever the level holds. RED on the unhoisted binary,
#      whose scan costs one comparison per node already in `next`: 3 239 comparisons for the same 160 edges
#   B  [the element] the one-side element really renders on this fixture (ptr="side" rows and its legend), so the hoisted
#      code is on the answer's own path and not only on a side walk
#   C  the stats line changes no byte of either answer, and two runs agree byte for byte
#   X  xmllint well-formed
#
# MEASURED, this binary vs the same source with the hoist reverted and the counters kept (lane lane/quadratic-hoists):
#   --for=sink_left_only_outer + sink_left_value   probes=160   comparisons 160 -> 3 239  (20x)
# and the two answers are byte-identical, which is what makes the two numbers comparable.
#
# Usage: bash test/onesideseenbitmapcheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "onesideseenbitmapcheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "  FAIL  python3 required"; exit 2; }
F="$ROOT/test/quadratichoistfix/oneside"
[ -f "$F/wide.ts" ] || { echo "  FAIL  fixture missing at $F/wide.ts"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
unset RIPWIRE_NO_ONE_SIDE_REACH RIPWIRE_ONESIDE_SEEN_STATS

WIDE='--for=sink_left_only_outer + sink_left_value'
ELEM='--for=sink_left_value + sink_right_value'
run_tag(){ # run_tag TAG TASK
    ( cd "$F" && RIPWIRE_ONESIDE_SEEN_STATS=1 "$BIN" . --no-cache "$2" >"$TMP/$1.on" 2>"$TMP/$1.err" )
    printf '%s\n' "$?" >"$TMP/$1.rc"
    ( cd "$F" && "$BIN" . --no-cache "$2" >"$TMP/$1.off" 2>/dev/null )
    ( cd "$F" && "$BIN" . --no-cache "$2" >"$TMP/$1.off2" 2>/dev/null )
}
run_tag wide "$WIDE"
run_tag elem "$ELEM"
have_xmllint=0
command -v xmllint >/dev/null 2>&1 && have_xmllint=1

python3 - "$TMP" "$have_xmllint" <<'PY'
import re, subprocess, sys
tmp, have_xmllint = sys.argv[1], sys.argv[2] == "1"
fail = 0
def ok( m ): print( "  PASS  " + m )
def no( m ):
    global fail
    fail = 1
    print( "  FAIL  " + m )
def check( c, m ): ( ok if c else no )( m )

def statsOf( tag ):
    err = open( f"{tmp}/{tag}.err", encoding = "utf-8", errors = "replace" ).read()
    return [ { k: int( v ) for k, v in re.findall( r"(\w+)=(\d+)", line ) }
             for line in err.splitlines() if line.startswith( "ripwire: one-side seen facts:" ) ]

wide, elem = statsOf( "wide" ), statsOf( "elem" )

# P — the premise: the walk is wide
widest = max( ( r.get( "probes", 0 ) for r in wide ), default = 0 )
check( open( f"{tmp}/wide.rc" ).read().strip() == "0" and widest >= 150,
       f"P the wide task walks {widest} edge(s) over {len( wide )} walk(s) — the fixture's 80 same-distance legs, twice" )

# A — one byte read per edge, in every walk of both tasks
rows = wide + elem
bad = [ r for r in rows if r.get( "comparisons" ) != r.get( "probes" ) ]
check( bool( rows ) and not bad,
       "A comparisons == probes in every walk: "
       + ", ".join( f"{r['probes']}/{r['comparisons']}" for r in rows )
       + ( f" — offenders {bad}" if bad else "" ) )

# B — the element is on the answer's path, not only a side walk
el = open( f"{tmp}/elem.on", encoding = "utf-8", errors = "replace" ).read()
ptr = len( re.findall( r'ptr="side"', el ) )
check( open( f"{tmp}/elem.rc" ).read().strip() == "0" and ptr >= 1 and bool( elem ),
       f"B the one-side element renders on this fixture: {ptr} ptr=\"side\" row(s), {len( elem )} walk(s) measured" )

# C — the counters are free of the answer, and the answer is deterministic
for tag in ( "wide", "elem" ):
    on  = open( f"{tmp}/{tag}.on",   "rb" ).read()
    off = open( f"{tmp}/{tag}.off",  "rb" ).read()
    of2 = open( f"{tmp}/{tag}.off2", "rb" ).read()
    check( bool( on ) and on == off, f"C {tag}: the answer is byte-identical with the stats line on ({len( on )} B)" )
    check( bool( off ) and off == of2, f"C {tag}: two runs agree byte for byte" )

if have_xmllint:
    for tag in ( "wide", "elem" ):
        p = subprocess.run( [ "xmllint", "--noout", f"{tmp}/{tag}.on" ], capture_output = True, text = True )
        check( p.returncode == 0, f"X {tag}: well formed ({p.stderr[:200]})" )

sys.exit( fail )
PY
rc=$?
if [ "$rc" -eq 0 ]; then echo "PASS onesideseenbitmapcheck"; exit 0; fi
echo "FAIL onesideseenbitmapcheck"; exit 1

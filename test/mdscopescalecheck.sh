#!/usr/bin/env bash
# mdscopescalecheck.sh — HEADING-LEVEL-STACK (row 11 of the 2026-11-28 super-linear audit): a markdown
# heading finds its parent on a level STACK, not by rescanning the headings before it.
#
# THE DEFECT. src/ingest_docs.h's (2) hierarchy pass gave each heading the nearest EARLIER heading of a
# strictly shallower level by walking BACKWARD from it until one turned up. On a flat run of N same-level
# siblings nothing shallower is ever near, so heading i walks i of them: N^2/2 cheap compares. A changelog
# with one `# Changelog` and 10,000 `### Entry` sections is ~5e7 of them, on an ordinary crawl — markdown is
# in ripwire's DEFAULT index.
#
# THE FIX. A monotonic level stack, the shape src/ingest_docpass.h pushHtmlUnitDefs already uses for HTML
# units: pop while the top is at this heading's level or deeper, and whatever is left on top IS the nearest
# earlier shallower heading. One push and at most one pop per heading. The FORWARD span scan just above it is
# a different loop and is NOT this row: it stops at the next same-or-higher heading, so a flat run breaks it
# at the very next heading, and only the <= 6 headings of a deepening chain can walk far (level 1..6).
#
# THE INSTRUMENT is a COUNTER, not wall clock: exact, load-independent, and it cannot pass because the
# machine was fast. RIPWIRE_STATS=1 makes src/ingest_docs.h print, per markdown file on stderr,
#   [mem] md_docs stem=<stem> headings=H anchors=A slug_builds=S scope_steps=P
# and `scope_steps` is every heading-level comparison the parent search made. RIPWIRE_PARSE_THREADS=1 keeps
# the lines from interleaving, so a fixture of one .md file prints exactly one line.
#
# ARMS
#   (P1) PREMISE — the pass ran at both sizes: headings = N+1, scope_steps > 0. S1 on two zeros would pass.
#   (S1) SCALING — 4x the input (2,500 -> 10,000 flat siblings) may cost at most 8x the counter.
#        Pre-fix: 3,126,250 -> 50,005,000 = 16.0x, RED. Post-fix: 5,002 -> 20,002 = 4.0x.
#   (S2) CEILING — scope_steps <= 2 x headings at each size: one push and at most one pop each. This is the
#        fix stated exactly; S1 alone would also pass a rewrite that merely halved the constant.
#   (A1) FLAT RUN — a flat run's siblings still read sc="Changelog". A1a checks ALL 150 of a 150-sibling
#        changelog (every row fits the default map, and the count 150 is asserted so a map that printed three
#        right rows cannot pass); A1b re-asks it at 2,500, where the ranked map prints a subset and the arm
#        says subset. The pass whose cost this gate bounds is the pass that produces this answer, so a cheap
#        wrong answer cannot pass S1 and A1 together.
#   (A2) THE THREE SHAPES A STACK CAN GET WRONG, each pinned against the backward rescan's own answer,
#        measured on the pre-fix binary (2026-11-29):
#          `# A` / `### C` / `## B`   -> C:A, B:A      (B must pop C and still see A)
#          `# A` / `## B`  / `### C`  -> B:A, C:B      (the ordinary deepening chain)
#          `## A` / `# B`  / `### C`  -> A:-, B:-, C:B (C must NOT reach past B to the deeper-but-earlier A)
#   (A3) SETEXT — the pass runs over the MERGED ATX+setext heading list, so a setext H1/H2 must take part:
#        `Setext One`/===, `### Deep`, `Setext Two`/---, `#### Deeper` -> Deep:Setext One, Deeper:Setext Two.
#   (A4) EQUIVALENCE ON A RANDOM LADDER — 60 uniquely named headings at pseudo-random levels 1..6 (fixed
#        seed, so the fixture is the same every run). python3 computes the expected scope of each heading by
#        the ORIGINAL rule in words -- "the nearest earlier heading of a strictly shallower level" -- and the
#        arm compares all 60 against the map's sc=. This is the arm that says the stack is the same function,
#        not merely right on three hand-picked shapes.
#   (D1) DETERMINISM — two runs on the 10,000-sibling changelog are byte-identical.
#
# MUTATION CONTROL: S1 and S2 are exactly what a revert to the backward rescan trips, while A1-A4 and D1
# stay green (the change is an algorithm, not a capability). Proven RED on a binary carrying the counters
# and the OLD loop (2026-11-29, this host): scope_steps 3,126,250 -> 50,005,000 (S1 16.0x of an 8x bar) and
# 50,005,000 of a 20,002 ceiling (S2), with A1, A2, A3, A4 and D1 all PASS on that same binary. Re-prove with
#   RIPWIRE_BIN=<pre-fix binary> bash test/mdscopescalecheck.sh    # arms S1 and S2 must FAIL
#
# Usage:  bash test/mdscopescalecheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/mdscopescalecheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "mdscopescalecheck: python3 required"; exit 2; }
echo "mdscopescalecheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT

# gen N -> $TMP/n<N>/CHANGES.md : one `# Changelog` parent over N flat `### Entry k` siblings, the changelog
# shape the row names and the worst case for a backward prefix rescan (nothing shallower is ever nearby).
gen(){
    local n="$1" d="$TMP/n$1"
    mkdir -p "$d"
    python3 -c "
import sys
n, out = int(sys.argv[1]), sys.argv[2]
rows = '\n'.join('### Entry %d\n\nchanged a thing.\n' % k for k in range(n))
open(out, 'w').write('# Changelog\n\n' + rows)
" "$n" "$d/CHANGES.md"
}

counters(){   # counters FIELD DIR -> the summed value over the run's `[mem] md_docs` lines ("" when none)
    local field="$1" dir="$2"
    ( cd "$dir" && RIPWIRE_STATS=1 RIPWIRE_PARSE_THREADS=1 "$BIN" . --no-cache 2>&1 >/dev/null ) \
        | grep '^\[mem\] md_docs ' | grep -o "$field=[0-9]*" | cut -d= -f2 \
        | awk '{ s += $1; n += 1 } END { if( n > 0 ) { print s } }'
}
mapOf(){ ( cd "$1" && "$BIN" . --no-cache 2>/dev/null ); }
# scopeOf NAME MAP -> that section row's sc= value, "-" when the row carries none, or MISSING-ROW when the
# map has no such row at all. The two zero cases MUST stay distinguishable: "-" is also a legitimate WANT (a
# heading whose expected parent is top level), so collapsing them let an arm pass on a heading the map never
# emitted -- it compared "-" against "-" and called that agreement. CodeRabbit on #910 caught it.
scopeOf(){
    local row
    row="$( printf '%s' "$2" | grep -o "<s t=\"sec\" n=\"$1\"[^>]*>" | head -1 )"
    if [ -z "$row" ]; then
        printf 'MISSING-ROW'
        return
    fi
    printf '%s' "$row" | grep -o 'sc="[^"]*"' | head -1 | cut -d'"' -f2 \
        | awk '{ print } END { if( NR == 0 ) { print "-" } }'
}

# The control for the fix above: a name the map cannot contain must NOT read as the unscoped "-", or every
# arm that expects "-" is vacuous. Asserted on the real map, not a fixture, so it cannot rot separately.
scopeOfSelfTest(){
    local absent
    absent="$( scopeOf "ZZ_no_such_heading_$$" "$1" )"
    if [ "$absent" = "MISSING-ROW" ]; then
        ok "(S) scopeOf separates a missing row from an unscoped one (absent -> MISSING-ROW, not \"-\")"
    else
        no "(S) scopeOf returned '$absent' for a heading the map has no row for - expected MISSING-ROW; every arm wanting \"-\" is vacuous"
    fi
}

echo "-- (P1) the hierarchy pass ran at both sizes"
gen 2500
gen 10000
H1="$( counters headings "$TMP/n2500" )";  P1C="$( counters scope_steps "$TMP/n2500" )"
H4="$( counters headings "$TMP/n10000" )"; P4C="$( counters scope_steps "$TMP/n10000" )"
premiseOk=1
if [ -z "$H1" ] || [ -z "$P1C" ] || [ -z "$H4" ] || [ -z "$P4C" ]; then
    no "P1: no '[mem] md_docs' counter line — RIPWIRE_STATS is not reaching src/ingest_docs.h, so S1/S2 would compare nothing"
    premiseOk=0
else
    echo "     1x (2500 siblings):  headings=$H1 scope_steps=$P1C"
    echo "     4x (10000 siblings): headings=$H4 scope_steps=$P4C"
    if [ "$H1" = 2501 ] && [ "$H4" = 10001 ]; then
        ok "P1: both fixtures reached the pass with the headings they were generated with (2501, 10001)"
    else
        no "P1: headings are not what the fixtures hold (want 2501 and 10001, got $H1 and $H4)"; premiseOk=0
    fi
    if [ "$P1C" -gt 0 ] && [ "$P4C" -gt 0 ]; then
        ok "P1b: scope_steps is non-zero at both sizes ($P1C, $P4C) — the arms below compare real work"
    else
        no "P1b: scope_steps is 0 at a size ($P1C, $P4C) — a run that searches for no parent cannot show how the search scales"
        premiseOk=0
    fi
fi

if [ "$premiseOk" = 1 ]; then
    echo "-- (S1) 4x the siblings costs at most 8x the parent-search steps"
    if [ "$P4C" -le $(( P1C * 8 )) ]; then
        ok "S1: 2500 -> 10000 siblings (4x) cost ${P1C} -> ${P4C} steps ($(( P4C * 100 / P1C )) % = $(( P4C / P1C ))x), within 8x"
    else
        no "S1: 2500 -> 10000 siblings (4x) cost ${P1C} -> ${P4C} steps ($(( P4C * 100 / P1C )) %), over the 8x bar — a prefix rescan, not a stack"
    fi

    echo "-- (S2) one push and at most one pop per heading: scope_steps <= 2 x headings"
    if [ "$P1C" -le $(( H1 * 2 )) ]; then
        ok "S2a: 1x took ${P1C} steps for ${H1} headings (ceiling $(( H1 * 2 )))"
    else
        no "S2a: 1x took ${P1C} steps for ${H1} headings, over the $(( H1 * 2 )) ceiling — the search is still re-walking the prefix"
    fi
    if [ "$P4C" -le $(( H4 * 2 )) ]; then
        ok "S2b: 4x took ${P4C} steps for ${H4} headings (ceiling $(( H4 * 2 )))"
    else
        no "S2b: 4x took ${P4C} steps for ${H4} headings, over the $(( H4 * 2 )) ceiling — the search is still re-walking the prefix"
    fi
fi

echo "-- (A1) a flat run of siblings still has the parent it had"
# A1a is COMPLETE: 150 siblings all fit under the default map's row budget, so every one is checked and the
# count is asserted (a map that printed 3 right rows would otherwise pass). A1b then re-asks it at 2,500,
# where the ranked map prints a subset — stated as a subset, not as "all of them".
flat(){ # flat N DIR
    mkdir -p "$2"
    python3 -c "
import sys
n, out = int(sys.argv[1]), sys.argv[2]
rows = '\n'.join('### Entry %d\n\nchanged a thing.\n' % k for k in range(n))
open(out, 'w').write('# Changelog\n\n' + rows)
" "$1" "$2/CHANGES.md"
}
flat 150 "$TMP/flat150"
MAPF="$( mapOf "$TMP/flat150" )"
ROWSF="$( printf '%s' "$MAPF" | grep -o '<s t="sec" n="Entry [0-9]*"[^>]*>' )"
SEENF="$( printf '%s' "$ROWSF" | grep -c . )"
BADF="$( printf '%s' "$ROWSF" | grep -cv 'sc="Changelog"' )"
if [ "$SEENF" = 150 ] && [ "$BADF" = 0 ]; then
    ok "A1a: all 150 of 150 Entry sections read sc=\"Changelog\" (every sibling of the flat run checked)"
else
    no "A1a: saw $SEENF of 150 Entry sections, $BADF of them not sc=\"Changelog\""
fi
MAP1="$( mapOf "$TMP/n2500" )"
ROWS1="$( printf '%s' "$MAP1" | grep -o '<s t="sec" n="Entry [0-9]*"[^>]*>' )"
SHOWN="$( printf '%s' "$ROWS1" | grep -c . )"
WRONG="$( printf '%s' "$ROWS1" | grep -cv 'sc="Changelog"' )"
if [ "$SHOWN" -gt 0 ] && [ "$WRONG" = 0 ]; then
    ok "A1b: at 2500 siblings the ${SHOWN} Entry rows the ranked map prints all read sc=\"Changelog\""
elif [ "$SHOWN" = 0 ]; then
    no "A1b: the 2500-sibling map printed no Entry section at all — the arm would be vacuous"
else
    no "A1b: ${WRONG} of the ${SHOWN} printed Entry sections do not read sc=\"Changelog\""
fi

echo "-- (A2) the three shapes a level stack can get wrong"
mkdir -p "$TMP/s1" "$TMP/s2" "$TMP/s3"
printf '# A\n\na\n\n### C\n\nc\n\n## B\n\nb\n' > "$TMP/s1/t.md"
printf '# A\n\na\n\n## B\n\nb\n\n### C\n\nc\n' > "$TMP/s2/t.md"
printf '## A\n\na\n\n# B\n\nb\n\n### C\n\nc\n' > "$TMP/s3/t.md"
shape(){ # shape DIR LABEL NAME WANT …
    local dir="$1" label="$2" m; shift 2
    m="$( mapOf "$dir" )"
    while [ "$#" -ge 2 ]; do
        local got; got="$( scopeOf "$1" "$m" )"
        if [ "$got" = "$2" ]; then
            ok "$label: $1 -> sc=$2"
        else
            no "$label: $1 -> sc=$got, wanted $2"
        fi
        shift 2
    done
}
shape "$TMP/s1" "A2a (# A / ### C / ## B)" C A B A
shape "$TMP/s2" "A2b (# A / ## B / ### C)" B A C B
shape "$TMP/s3" "A2c (## A / # B / ### C)" A - B - C B

echo "-- (A3) setext headings take part in the hierarchy"
mkdir -p "$TMP/sx"
printf 'Setext One\n==========\n\ns1\n\n### Deep\n\nd\n\nSetext Two\n----------\n\ns2\n\n#### Deeper\n\ndd\n' > "$TMP/sx/t.md"
shape "$TMP/sx" "A3" Deep "Setext One" Deeper "Setext Two" "Setext Two" "Setext One"

echo "-- (A4) equivalence with the ORIGINAL rule on a 60-heading pseudo-random ladder"
mkdir -p "$TMP/rnd"
python3 -c "
import random, sys
out = sys.argv[1]
rnd = random.Random( 20261129 )          # fixed seed: the same ladder every run
levels = [ rnd.randint( 1, 6 ) for _ in range( 60 ) ]
names  = [ 'Node%02d' % k for k in range( 60 ) ]
open( out + '/t.md', 'w' ).write( ''.join( '%s %s\n\nbody %d\n\n' % ( '#' * levels[ k ], names[ k ], k ) for k in range( 60 ) ) )
# the ORIGINAL rule, in words: the nearest EARLIER heading of a strictly shallower level
with open( out + '/expect.txt', 'w' ) as f:
    for i in range( 60 ):
        parent = '-'
        for p in range( i - 1, -1, -1 ):
            if levels[ p ] < levels[ i ]:
                parent = names[ p ]
                break
        f.write( '%s %s\n' % ( names[ i ], parent ) )
" "$TMP/rnd"
MAPR="$( mapOf "$TMP/rnd" )"
scopeOfSelfTest "$MAPR"
rndBad=0; rndSeen=0
while read -r nm want; do
    got="$( scopeOf "$nm" "$MAPR" )"
    rndSeen=$(( rndSeen + 1 ))
    if [ "$got" != "$want" ]; then
        rndBad=$(( rndBad + 1 ))
        [ "$rndBad" -le 5 ] && echo "     $nm -> sc=$got, the original rule says $want"
    fi
done < "$TMP/rnd/expect.txt"
if [ "$rndSeen" = 60 ] && [ "$rndBad" = 0 ]; then
    ok "A4: all 60 random-ladder headings have exactly the parent the backward-rescan rule gives"
elif [ "$rndSeen" != 60 ]; then
    no "A4: read $rndSeen of 60 expected rows — the fixture or the expectation file is wrong, the arm would be partly vacuous"
else
    no "A4: $rndBad of 60 random-ladder headings disagree with the backward-rescan rule"
fi

echo "-- (D1) determinism on the 10000-sibling changelog"
mapOf "$TMP/n10000" > "$TMP/det1"; mapOf "$TMP/n10000" > "$TMP/det2"
if cmp -s "$TMP/det1" "$TMP/det2" && [ -s "$TMP/det1" ]; then
    ok "D1: two runs on the 10000-sibling changelog are byte-identical ($( wc -c < "$TMP/det1" | tr -d ' ' ) bytes)"
else
    no "D1: two runs on the 10000-sibling changelog differ, or the map was empty"
fi

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "FAILURES ABOVE"
fi
exit "$fail"

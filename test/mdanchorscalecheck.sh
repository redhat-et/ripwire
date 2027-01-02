#!/usr/bin/env bash
# mdanchorscalecheck.sh — ANCHOR-SLUG-MAP (row 7 of the 2026-11-28 super-linear audit): the markdown anchor
# pass builds each heading's GitHub slug ONCE PER FILE, not once per (anchor, heading) pair.
#
# THE DEFECT. src/ingest_docs.h's (5c) pass resolves every pending `[x](#slug)` by walking ALL the file's
# headings and calling mdSlugOf( h.name ) — a freshly allocated std::string — on each one until it matches.
# The work is anchors x headings PER MARKDOWN FILE, with the allocation inside the inner loop. Markdown is in
# ripwire's DEFAULT index, so this runs on an ordinary crawl: a generated API reference with 3,000 headings and
# a 1,000-link table of contents built 501,500 slugs for 1,000 answers.
#
# THE FIX. One first-wins `slug -> heading index` map per file, then one lookup per anchor. "First wins" is the
# behaviour being preserved, not a new rule: the old inner loop `break`s at the first heading whose slug matches,
# so a map built with try_emplace in walk order lands on the same heading (arm A1 pins both orders).
#
# THE INSTRUMENT is a COUNTER, not wall clock: exact, load-independent, and it cannot pass because the machine
# was fast. RIPWIRE_STATS=1 makes src/ingest_docs.h print, per markdown file on stderr,
#   [mem] md_docs stem=<stem> headings=H anchors=A slug_builds=S scope_steps=P
# and `slug_builds` is every mdSlugOf() the anchor pass ran. RIPWIRE_PARSE_THREADS=1 keeps the lines from
# interleaving, so a fixture of one .md file prints exactly one line.
#
# ARMS
#   (P1) PREMISE — the pass actually RAN at both sizes: headings = H+1, anchors = A, slug_builds > 0. A run that
#        never resolves an anchor proves nothing about how its resolving scales, and S1 on two zeros would pass.
#   (S1) SCALING — 4x the input (750 headings/250 anchors -> 3,000/1,000) may cost at most 8x the counter.
#        Pre-fix: 31,625 -> 501,500 = 15.9x, RED. Post-fix: 751 -> 3,001 = 4.0x.
#   (S2) CEILING — slug_builds <= headings at each size: the index is built once per file, so the slug count is
#        bounded by the headings whatever the anchor count is. This is the fix stated exactly; S1 alone would
#        also pass a merely-better-constant rewrite.
#   (S3) ANCHORS ARE FREE — quadrupling the ANCHORS alone (3,000 headings, 250 -> 1,000 anchors) must not move
#        slug_builds at all (<= 1.25x). Pre-fix it is 15.9x, the SAME step S1 sees: in a document-order table of
#        contents the k-th link is the k-th heading, so the rescan walks k+2 headings for link k and the pre-fix
#        count is ~A^2/2 whatever H is (31,625 at both 750 and 3,000 headings — the printed numbers say so). S3
#        is therefore the arm that names the axis: the defect is paid per ANCHOR, and S1's 4x-of-everything step
#        would read the same if only the headings had grown.
#   (A1) TIE-BREAK, BOTH ORDERS — two headings with DIFFERENT names and the SAME slug (`## Foo Bar` and
#        `## Foo-Bar` both slugify to foo-bar). `[go](#foo-bar)` must bind the FIRST one in file order, so the
#        edge is n="Foo Bar" in one fixture and n="Foo-Bar" in its reverse. Two headings of the same NAME would
#        have made this arm blind (the ref is named by the heading, and both names would read alike).
#   (A2) RESOLVING vs DANGLING — the positive twin and the negative in one fixture: `#alpha` becomes a
#        via="link" edge, `#nope` becomes nothing. A bare "must not emit" arm passes on unfixed code too.
#   (A3) DEEP SCOPE — an anchor to a nested heading still binds it, and the bound heading keeps its scope
#        (sc="Alpha"): the map keys slugs, it does not flatten the hierarchy.
#   (D1) DETERMINISM — two runs on the 3,000/1,000 fixture are byte-identical.
#
# MUTATION CONTROL: arm S1, S2 and S3 are exactly what a revert to the per-anchor rescan trips, while A1-A3 and
# D1 stay green (the change is an index, not a capability). Proven RED on a binary carrying the counters and the
# OLD loop (2026-11-29, this host): slug_builds 31,625 -> 501,500 (S1 15.9x of an 8x bar), 501,500 slugs for
# 3,001 headings (S2), 31,625 -> 501,500 on the anchors-only step (S3 15.9x of a 1.25x bar); A1a, A1b, A2a, A2b,
# A3 and D1 all PASS on that same binary, so the four reds are the cost, not a capability change. Re-prove with
#   RIPWIRE_BIN=<pre-fix binary> bash test/mdanchorscalecheck.sh    # arms S1, S2, S3 must FAIL
#
# Usage:  bash test/mdanchorscalecheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/mdanchorscalecheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "mdanchorscalecheck: python3 required"; exit 2; }
echo "mdanchorscalecheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT

# gen H A -> $TMP/h<H>_a<A>/ref.md : an API reference of H `## Section k` headings under one `# API Reference`,
# with the first A of them linked from an intra-page table of contents. The TOC order matches the heading order,
# the realistic generated shape and the one the rescan is slowest on.
gen(){
    local h="$1" a="$2" d="$TMP/h$1_a$2"
    mkdir -p "$d"
    python3 -c "
import sys
h, a, out = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
toc  = '\n'.join('- [Section %d](#section-%d)' % (k, k) for k in range(a))
body = '\n'.join('## Section %d\n\nSome prose for section %d.\n' % (k, k) for k in range(h))
open(out, 'w').write('# API Reference\n\n' + toc + '\n\n' + body)
" "$h" "$a" "$d/ref.md"
}

# counters FIELD DIR -> the summed value of that field over the run's `[mem] md_docs` lines ("" when none)
counters(){
    local field="$1" dir="$2"
    ( cd "$dir" && RIPWIRE_STATS=1 RIPWIRE_PARSE_THREADS=1 "$BIN" . --no-cache 2>&1 >/dev/null ) \
        | grep '^\[mem\] md_docs ' | grep -o "$field=[0-9]*" | cut -d= -f2 \
        | awk '{ s += $1; n += 1 } END { if( n > 0 ) { print s } }'
}
mapOf(){ ( cd "$1" && "$BIN" . --no-cache 2>/dev/null ); }

echo "-- (P1) the anchor pass ran at both sizes"
gen 750 250
gen 3000 1000
gen 3000 250
H1="$( counters headings  "$TMP/h750_a250" )";  A1C="$( counters anchors "$TMP/h750_a250" )";  S1="$( counters slug_builds "$TMP/h750_a250" )"
H4="$( counters headings  "$TMP/h3000_a1000" )"; A4C="$( counters anchors "$TMP/h3000_a1000" )"; S4="$( counters slug_builds "$TMP/h3000_a1000" )"
HX="$( counters headings  "$TMP/h3000_a250" )";  SX="$( counters slug_builds "$TMP/h3000_a250" )"
premiseOk=1
for v in "$H1" "$A1C" "$S1" "$H4" "$A4C" "$S4" "$HX" "$SX"; do
    [ -n "$v" ] || { premiseOk=0; }
done
if [ "$premiseOk" = 0 ]; then
    no "P1: no '[mem] md_docs' counter line — RIPWIRE_STATS is not reaching src/ingest_docs.h, so S1/S2/S3 would compare nothing"
else
    echo "     1x (750/250):  headings=$H1 anchors=$A1C slug_builds=$S1"
    echo "     4x (3000/1000): headings=$H4 anchors=$A4C slug_builds=$S4"
    echo "     anchors-only (3000/250): headings=$HX slug_builds=$SX"
    if [ "$H1" = 751 ] && [ "$A1C" = 250 ] && [ "$H4" = 3001 ] && [ "$A4C" = 1000 ]; then
        ok "P1: both fixtures reached the pass with the headings and anchors they were generated with"
    else
        no "P1: headings/anchors are not what the fixtures hold (want 751/250 and 3001/1000, got $H1/$A1C and $H4/$A4C)"
        premiseOk=0
    fi
    if [ "$S1" -gt 0 ] && [ "$S4" -gt 0 ]; then
        ok "P1b: slug_builds is non-zero at both sizes ($S1, $S4) — the arms below compare real work"
    else
        no "P1b: slug_builds is 0 at a size ($S1, $S4) — a run that builds no slug cannot show how slug building scales"
        premiseOk=0
    fi
fi

if [ "$premiseOk" = 1 ]; then
    echo "-- (S1) 4x the input costs at most 8x the slug builds"
    if [ "$S4" -le $(( S1 * 8 )) ]; then
        ok "S1: 750/250 -> 3000/1000 (4x input) cost ${S1} -> ${S4} slug builds ($(( S4 * 100 / S1 )) % = $(( S4 / S1 ))x), within 8x"
    else
        no "S1: 750/250 -> 3000/1000 (4x input) cost ${S1} -> ${S4} slug builds ($(( S4 * 100 / S1 )) %), over the 8x bar — anchors x headings, not an index"
    fi

    echo "-- (S2) the slug index is built once per file: slug_builds <= headings"
    if [ "$S1" -le "$H1" ]; then
        ok "S2a: 1x builds ${S1} slugs for ${H1} headings"
    else
        no "S2a: 1x builds ${S1} slugs for only ${H1} headings — a heading's slug is being rebuilt per anchor"
    fi
    if [ "$S4" -le "$H4" ]; then
        ok "S2b: 4x builds ${S4} slugs for ${H4} headings"
    else
        no "S2b: 4x builds ${S4} slugs for only ${H4} headings — a heading's slug is being rebuilt per anchor"
    fi

    echo "-- (S3) 4x the ANCHORS alone does not move the slug builds"
    if [ "$S4" -le $(( SX * 125 / 100 )) ]; then
        ok "S3: 3000/250 -> 3000/1000 (4x anchors, same headings) cost ${SX} -> ${S4} slug builds, within 1.25x"
    else
        no "S3: 3000/250 -> 3000/1000 (4x anchors, same headings) cost ${SX} -> ${S4} slug builds, over the 1.25x bar — the slugs are rebuilt per anchor"
    fi
fi

echo "-- (A1) a slug collision binds the FIRST heading, in both file orders"
mkdir -p "$TMP/tieA" "$TMP/tieB"
printf '# Root\n\n[go](#foo-bar)\n\n## Foo Bar\n\none\n\n## Foo-Bar\n\ntwo\n' > "$TMP/tieA/t.md"
printf '# Root\n\n[go](#foo-bar)\n\n## Foo-Bar\n\none\n\n## Foo Bar\n\ntwo\n' > "$TMP/tieB/t.md"
OUT_A="$( mapOf "$TMP/tieA" )"; OUT_B="$( mapOf "$TMP/tieB" )"
if printf '%s' "$OUT_A" | grep -qF '<c n="Foo Bar" via="link"/>' && ! printf '%s' "$OUT_A" | grep -qF '<c n="Foo-Bar" via="link"/>'; then
    ok 'A1a: "## Foo Bar" first -> the anchor binds n="Foo Bar"'
else
    no 'A1a: "## Foo Bar" first did not bind n="Foo Bar" alone'; printf '%s\n' "$OUT_A" | grep -o '<c n="[^"]*" via="link"/>'
fi
if printf '%s' "$OUT_B" | grep -qF '<c n="Foo-Bar" via="link"/>' && ! printf '%s' "$OUT_B" | grep -qF '<c n="Foo Bar" via="link"/>'; then
    ok 'A1b: the reverse order -> the anchor binds n="Foo-Bar" (first wins, not a fixed name)'
else
    no 'A1b: the reversed fixture did not bind n="Foo-Bar" alone'; printf '%s\n' "$OUT_B" | grep -o '<c n="[^"]*" via="link"/>'
fi

echo "-- (A2) a resolving anchor is an edge, a dangling one is nothing (positive and negative twin)"
mkdir -p "$TMP/dang"
printf '# Root\n\n[go](#alpha) [dead](#nope)\n\n## Alpha\n\ntext\n\n### Deep\n\nmore\n' > "$TMP/dang/t.md"
OUT_D="$( mapOf "$TMP/dang" )"
LINKS_D="$( printf '%s' "$OUT_D" | grep -o '<c n="[^"]*" via="link"/>' | tr '\n' ' ' )"
if printf '%s' "$OUT_D" | grep -qF '<c n="Alpha" via="link"/>'; then
    ok "A2a: #alpha resolved to a via=\"link\" edge (the positive twin)"
else
    no "A2a: #alpha did not become a via=\"link\" edge — links: $LINKS_D"
fi
if printf '%s' "$LINKS_D" | grep -q 'n="nope"'; then
    no "A2b: the dangling #nope produced an edge — links: $LINKS_D"
else
    ok "A2b: the dangling #nope produced no edge"
fi

echo "-- (A3) an anchor to a nested heading binds it and the heading keeps its scope"
mkdir -p "$TMP/deep"
printf '# Root\n\n[go](#deep)\n\n## Alpha\n\ntext\n\n### Deep\n\nmore\n' > "$TMP/deep/t.md"
OUT_E="$( mapOf "$TMP/deep" )"
if printf '%s' "$OUT_E" | grep -qF '<c n="Deep" via="link"/>' && printf '%s' "$OUT_E" | grep -q '<s t="sec" n="Deep" sc="Alpha"'; then
    ok 'A3: #deep bound the nested heading, which still reads sc="Alpha"'
else
    no 'A3: #deep did not bind a nested heading that keeps sc="Alpha"'; printf '%s\n' "$OUT_E" | grep -o '<s t="sec" n="Deep"[^>]*>'
fi

echo "-- (D1) determinism on the 4x fixture"
# no `if [ -d ... ]` guard: gen 3000 1000 ran above, and a guard with no else arm would make this whole
# check disappear instead of fail on the day the fixture is not there (quality-delta: vacuous-assert).
mapOf "$TMP/h3000_a1000" > "$TMP/det1"; mapOf "$TMP/h3000_a1000" > "$TMP/det2"
if cmp -s "$TMP/det1" "$TMP/det2" && [ -s "$TMP/det1" ]; then
    ok "D1: two runs on the 3000/1000 reference are byte-identical ($( wc -c < "$TMP/det1" | tr -d ' ' ) bytes)"
else
    no "D1: two runs on the 3000/1000 reference differ, or the map was empty"
fi

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "FAILURES ABOVE"
fi
exit "$fail"

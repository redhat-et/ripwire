#!/usr/bin/env bash
# formacrodefinescheck.sh — MACRO-MINTED: defines= on a shown Rust `macro_rules!` row of a compact-route --for answer
# (card MR1; src/formacrodefines.h).
#
# THE CONTRACT THIS PINS (arms tagged [P] are RED on a binary without src/formacrodefines.h; [G] arms are twins and
# near-miss negatives that must keep holding — no gate erosion):
#   TRIGGER  CLI --for (XML) on the compact route, in the DEFAULT regime (the mem= posture). Not on: --json, an explicit
#            --token-budget=N, RIPWIRE_NO_MACRO_DEFINES=1 (the A/B handle).
#   WHAT     a SHOWN Rust `macro_rules!` row gains defines="a,b,…" (<= kForMacroDefinesCap item names its TRANSCRIBER
#            declares at ITS OWN top level, source order, first-wins) and defines_more="N" (names not listed).
#   NOT ON   a row whose body the fold or the body slot serves (the declarations are on screen); a non-macro row; an item
#            nested inside a minted item (that item's internals); a name a metavariable builds (not spelled literally).
#
# Arms:
#   A1 [P] plain: three item kinds (const, fn, struct) in source order
#   A2 [P] depth: a `const fn`/`const` inside a `const _: () = { … }` block and a `fn` inside a minted fn's body are NOT listed,
#          while the two top-level items ARE (the positive twin: the arm cannot pass by printing nothing)
#   A3 [P] hostile: a lone `{`/`}` inside a string literal, a line comment and a block comment do not shift the depth —
#          the item after them is still listed (this is what reading through clones.h scanCodeTokens buys)
#   A4 [P] the cap, READ FROM src/formacrodefines.h: 12 top-level items print kForMacroDefinesCap names and defines_more="4"
#   A5 [P] rules: a matcher's words are not items, a nested block comment hides what it holds, `static mut`/`const unsafe fn`
#          list the NAME not the modifier, `macro_rules! inner` lists inner and `macro_rules! $name` lists nothing
#   A6 [P] capdup: a name two arms both mint past the cap counts ONCE in defines_more= (distinct names, not occurrences)
#   (no arm for defines_unread="1": the CLI cannot reach it on purpose. A warm run re-crawls a file it cannot read, or whose
#   size moved, so the row is gone before the splice runs; only a file changed between the crawl and the splice reaches it.
#   Its DISCLOSE site is listed by test/selfcheckcheck.sh, and the legend clause that names it rides with defines=.)
#   B1 [G] the fold serves the macro's body (the default run): no defines= on it
#   B2 [G] a function row in the same answer never carries defines=
#   F1 [G] RIPWIRE_NO_MACRO_DEFINES=1: no defines=, no clause; --json carries none. Positive twin: unset, both are present
#   L1 [P] the clause defines defines= AND defines_more= in both dialects when a row carries them; L2 [G] absent when none does
#   X1 [G] determinism   X2 [G] xmllint well-formed (when xmllint is present)
#
# Usage:  bash test/formacrodefinescheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/formacrodefinescheck.sh
set -u
# theta5 (src/forpages.h): this gate reads the FULL page-1 legend of a default --for answer; the default's core legend is
# pinned by test/corelegendcheck.sh, so the full legend is switched back on here.
export RIPWIRE_NO_CORE_LEGEND=1
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text
# lines in one CDATA (lossless; test/rowlinescheck.sh pins it). This gate reads those rows as ELEMENTS, so the line form is off.
export RIPWIRE_NO_ROWLINES=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_NO_MACRO_DEFINES RIPWIRE_NO_MEMBER_NAMES RIPWIRE_NO_BODY_FOLD RIPWIRE_NO_BODY_SLOT
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
# THETA11-FLIP: L1 reads the document's FIRST comment as the legend; the question-sites legend comment would come first.
export RIPWIRE_THETA11=0
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "formacrodefinescheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
FIX="$ROOT/test/formacrodefinesfix"
for d in plain depth hostile cap rules capdup; do [ -d "$FIX/$d" ] || { echo "fixture $FIX/$d missing"; exit 2; }; done
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
Q="the tool table the macro mints"

# The cap is READ from the source, never restated here: a gate that hardcodes 8 passes a source that moved to 6.
CAP="$( sed -n 's/^inline constexpr std::size_t kForMacroDefinesCap = \([0-9]*\);.*/\1/p' "$ROOT/src/formacrodefines.h" | head -1 )"
case "$CAP" in ''|*[!0-9]*) echo "could not read kForMacroDefinesCap from src/formacrodefines.h"; exit 2;; esac
echo "  kForMacroDefinesCap=$CAP (read from src/formacrodefines.h)"

# One run per (fixture, posture). `unfolded` turns the fold and the body slot off so the macro's body is NOT on screen:
# with them on, B1's rule applies and the row carries nothing — which is arm B1, not a miss.
run(){ # run <fixture> <outfile> [extra env assignments...]
    local fx="$1" out="$2"; shift 2
    ( [ "$#" -gt 0 ] && export "$@"; "$BIN" "$FIX/$fx" --for="$Q" --legend=compact >"$out" 2>"$out.err" ) || true
}
unfolded(){ run "$1" "$2" RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_BODY_SLOT=1; }

for fx in plain depth hostile cap rules capdup; do
    unfolded "$fx" "$TMP/$fx.xml"
    [ -s "$TMP/$fx.xml" ] || { no "$fx: empty answer"; }
done

# ── A1..A4: the names, exactly ────────────────────────────────────────────────────────────────────────────────────────
python3 -I - "$TMP" "$CAP" <<'PY' > "$TMP/arms.txt" 2>&1 || true
import re, sys
tmp, cap = sys.argv[1], int( sys.argv[2] )
def attrs( path ):
    t = open( path, encoding = 'utf-8', errors = 'replace' ).read()
    rows = []
    for m in re.finditer( r'<d\s[^>]*>', t ):
        a = dict( re.findall( r'([a-z_]+)="([^"]*)"', m.group( 0 ) ) )
        rows.append( a )
    return t, rows
def one( path ):
    t, rows = attrs( path )
    hit = [ r for r in rows if 'defines' in r ]
    return t, rows, hit

want = {
    'plain':   'ALL_TOOL_NAMES,tool_supports_provider,ToolTable',
    'depth':   'ALL_TOOL_NAMES,built_in_tools',
    'hostile': 'OPENER,CLOSER,after_the_braces',
    'rules':   'COUNTER,unsafe_tool,inner,real_tool',
}
for fx, expect in want.items():
    t, rows, hit = one( f'{tmp}/{fx}.xml' )
    if len( hit ) != 1:
        print( f'FAIL A-{fx}: {len(hit)} rows carry defines=, want exactly 1' ); continue
    got = hit[0]['defines']
    print( ( 'PASS' if got == expect else 'FAIL' ) + f' A-{fx}: defines={got!r}' + ( '' if got == expect else f' want {expect!r}' ) )
    if 'defines_more' in hit[0]:
        print( f'FAIL A-{fx}: defines_more={hit[0]["defines_more"]} on a list under the cap' )

# A2's positive twin: the nested names are absent AND the top-level ones are present (not "absent because empty").
t, rows, hit = one( f'{tmp}/depth.xml' )
if hit:
    got = hit[0]['defines'].split( ',' )
    nested = [ n for n in ( 'nested_str_eq', 'NESTED_NAMES', 'nested_helper' ) if n in got ]
    top    = [ n for n in ( 'ALL_TOOL_NAMES', 'built_in_tools' ) if n in got ]
    print( ( 'PASS' if not nested and len( top ) == 2 else 'FAIL' )
           + f' A2-depth: nested listed={nested}, top-level listed={top}' )

# A4: the cap, read from source
t, rows, hit = one( f'{tmp}/cap.xml' )
if len( hit ) != 1:
    print( f'FAIL A4-cap: {len(hit)} rows carry defines=, want exactly 1' )
else:
    got  = hit[0]['defines'].split( ',' )
    more = hit[0].get( 'defines_more' )
    want_more = str( 12 - cap )
    good = len( got ) == cap and more == want_more and got[0] == 'SLOT_00'
    print( ( 'PASS' if good else 'FAIL' ) + f' A4-cap: {len(got)} names (cap {cap}), defines_more={more} (want {want_more}), first={got[0] if got else None}' )

# A6: distinct names past the cap, counted once each
t, rows, hit = one( f'{tmp}/capdup.xml' )
if len( hit ) != 1:
    print( f'FAIL A6-capdup: {len(hit)} rows carry defines=, want exactly 1' )
else:
    got  = hit[0]['defines'].split( ',' )
    more = hit[0].get( 'defines_more' )
    want_more = str( 13 - cap )   # 13 distinct names: SLOT_00..SLOT_10, EXTRA_A (twice), SLOT_11
    good = len( got ) == min( cap, 13 ) and more == want_more and len( set( got ) ) == len( got )
    print( ( 'PASS' if good else 'FAIL' ) + f' A6-capdup: {len(got)} names, defines_more={more} (want {want_more}: a repeat past the cap counts once)' )

# B2: a non-macro row never carries defines=
for fx in ( 'plain', 'cap' ):
    t, rows, hit = one( f'{tmp}/{fx}.xml' )
    bad = [ r.get( 'n' ) for r in rows if 'defines' in r and r.get( 'n' ) != 'tools' ]
    print( ( 'PASS' if not bad else 'FAIL' ) + f' B2-{fx}: non-macro rows carrying defines= = {bad}' )

# L1: the clause defines BOTH attributes, in both dialects, when a row carries them
for fx, dial in ( ( 'plain', 'compact' ), ( 'cap', 'compact' ) ):
    t, rows, hit = one( f'{tmp}/{fx}.xml' )
    legend = t.split( '-->' )[0]
    need = [ 'defines=' ] + ( [ 'defines_more=' ] if any( 'defines_more' in r for r in rows ) else [] )
    missing = [ n for n in need if n not in legend ]
    print( ( 'PASS' if hit and not missing else 'FAIL' ) + f' L1-{fx}-{dial}: legend missing {missing}' )
PY
while IFS= read -r line; do
    case "$line" in
        PASS*) ok "${line#PASS }";;
        FAIL*) no "${line#FAIL }";;
        *)     [ -n "$line" ] && no "arm script: $line";;
    esac
done < "$TMP/arms.txt"

# L1 full dialect: --legend=full names both attributes too
RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_BODY_SLOT=1 "$BIN" "$FIX/cap" --for="$Q" --legend=full >"$TMP/cap.full.xml" 2>/dev/null || true
if grep -q 'defines="' "$TMP/cap.full.xml"; then
    if grep -q 'defines_more=' "$TMP/cap.full.xml" && [ "$( sed 's/-->.*//' "$TMP/cap.full.xml" | grep -c 'defines_more=' )" -ge 1 ]; then
        ok "L1-full: the full dialect's legend defines defines= and defines_more="
    else
        no "L1-full: a row carries defines_more= but the full legend does not define it"
    fi
else
    no "L1-full: no row carries defines= under --legend=full (the arm cannot judge the legend)"
fi

# ── B1: the fold serves the macro's body — the DEFAULT run carries no defines= on it ─────────────────────────────────
run plain "$TMP/plain.default.xml"
if grep -q 'defines="' "$TMP/plain.default.xml"; then
    # not a failure by itself: the fold may not have served THIS body. Judge it by whether the body is on screen.
    if grep -q 'macro_rules! tools' "$TMP/plain.default.xml"; then
        no "B1: the answer serves the macro's body AND the row still carries defines="
    else
        ok "B1: the default run does not serve the macro's body, so defines= rides (the rule is about served text)"
    fi
else
    ok "B1: the default run serves the body (or shows no macro row) and carries no defines="
fi

# ── L2: an answer with no macro row carries no clause ────────────────────────────────────────────────────────────────
mkdir -p "$TMP/norow" && cp "$FIX/plain/main.rs" "$TMP/norow/main.rs"
RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_BODY_SLOT=1 "$BIN" "$TMP/norow" --for="run the agent" --legend=compact >"$TMP/norow.xml" 2>/dev/null || true
if ! grep -q 'defines="' "$TMP/plain.xml"; then
    no "L2: the macro-bearing twin carries no defines= — the macro-less half would pass on a binary that never emits it"
elif grep -q 'defines="' "$TMP/norow.xml"; then
    no "L2: a corpus with no macro_rules! still carries defines="
elif sed 's/-->.*//' "$TMP/norow.xml" | grep -q 'defines='; then
    no "L2: no row carries defines= and the clause is still in the legend"
else
    ok "L2: the macro-bearing corpus carries attribute and clause, the macro-less one carries neither"
fi

# ── F1: the A/B handle ───────────────────────────────────────────────────────────────────────────────────────────────
RIPWIRE_NO_MACRO_DEFINES=1 RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_BODY_SLOT=1 "$BIN" "$FIX/plain" --for="$Q" --legend=compact >"$TMP/off.xml" 2>/dev/null || true
# The twin is INSIDE the arm: the handle-off half alone would pass on a binary that never emits defines= at all.
if ! grep -q 'defines="' "$TMP/plain.xml" || ! sed 's/-->.*//' "$TMP/plain.xml" | grep -q 'defines='; then
    no "F1 twin: the handle unset and the answer carries no defines= or no clause — the handle-off half proves nothing"
elif grep -q 'defines="' "$TMP/off.xml"; then
    no "F1: RIPWIRE_NO_MACRO_DEFINES=1 and a row still carries defines="
elif sed 's/-->.*//' "$TMP/off.xml" | grep -q 'defines='; then
    no "F1: the handle is off and the clause is still in the legend"
else
    ok "F1: the handle unset carries defines= and its clause, RIPWIRE_NO_MACRO_DEFINES=1 drops both"
fi
# F1 --json
RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_BODY_SLOT=1 "$BIN" "$FIX/plain" --for="$Q" --json >"$TMP/plain.json" 2>/dev/null; jrc=$?
if ! grep -q 'defines="' "$TMP/plain.xml"; then
    no "F1-json: the XML twin of this question carries no defines= — the --json half proves nothing"
elif [ "$jrc" -ne 0 ] || ! python3 -I -c 'import json, sys; json.load( open( sys.argv[1] ) )' "$TMP/plain.json" 2>/dev/null; then
    # an empty or broken --json answer carries no defines= either: absence proves nothing until the answer itself is sound
    no "F1-json: --json exited $jrc or wrote no valid JSON — the absence check cannot judge it"
elif grep -q '"defines"' "$TMP/plain.json" || grep -q 'defines=' "$TMP/plain.json"; then
    no "F1-json: --json carries defines= (the posture excludes it)"
else
    ok "F1-json: the XML twin carries defines=, --json carries none"
fi

# ── X1 determinism, X2 well-formedness ──────────────────────────────────────────────────────────────────────────────
RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_BODY_SLOT=1 "$BIN" "$FIX/plain" --for="$Q" --legend=compact >"$TMP/d1" 2>/dev/null; s1=$?
RIPWIRE_NO_BODY_FOLD=1 RIPWIRE_NO_BODY_SLOT=1 "$BIN" "$FIX/plain" --for="$Q" --legend=compact >"$TMP/d2" 2>/dev/null; s2=$?
if [ "$s1" -ne 0 ] || [ "$s2" -ne 0 ]; then
    no "X1: a re-run exited $s1/$s2 (the determinism arm needs two clean runs)"
elif cmp -s "$TMP/d1" "$TMP/d2"; then
    ok "X1: two runs are byte-identical"
else
    no "X1: two runs differ"
fi
if command -v xmllint >/dev/null 2>&1; then
    for f in plain depth hostile cap rules capdup; do
        if xmllint --noout "$TMP/$f.xml" 2>/dev/null; then ok "X2-$f: well-formed"; else no "X2-$f: xmllint rejected the answer"; fi
    done
else
    ok "X2: xmllint absent — skipped (not a pass for the document, a pass for the arm's precondition)"
fi

[ "$fail" -eq 0 ] && echo "formacrodefinescheck: ALL PASS" || echo "formacrodefinescheck: FAILURES"
exit "$fail"

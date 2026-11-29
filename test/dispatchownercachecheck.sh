#!/usr/bin/env bash
# dispatchownercachecheck.sh — DISPATCH-OWNER-CACHE: the dispatch element's production test scans the corpus ONCE per answer,
# not once per candidate (src/fordispatchhop.h, class DispatchOwnerIndex).
#
# WHAT WAS QUADRATIC. ownerNamedByProduction walked `ing.symbols` AND `ing.references` whole for every candidate, and
# splitDispatchCands calls it once per declined-site candidate. On llvm (1.4 M symbols, 12.5 M references) an
# interface-dispatch site with dozens of candidates paid dozens of whole-corpus passes; the symbol pass was itself
# O( symbols x |ownFiles| ), because its dedup was a std::ranges::find INSIDE the loop.
#
# WHAT THE HOIST ASSERTS, and what this gate measures. The distinct ( scope, lang ) owners are collected first and the two
# passes happen ONCE for all of them, so the visit counters must equal the corpus sizes rather than a multiple of them:
#   candidates x ( symbols + references )   ->   ( symbols + references ) + candidates x bucket
# RIPWIRE_DISPATCH_OWNER_STATS=1 prints `owners= decided= symbols= symbol_visits= references= reference_visits= bucket_rows=
# caller_rows=` on stderr, once per owner index built (an answer builds one for the site pass and one for the render pass).
#
# Arms:
#   P  [premise] the fixture answers, the element renders, and the stats line reports the fixture's 12 owners with corpus
#      sizes that agree with the map header — an arm measured on zero owners, or on a count it made up, would be vacuous
#   A  [the hoist] EVERY stats line reports symbol_visits == symbols: exactly ONE pass over the corpus's symbols, whatever
#      the candidate count. RED on the unhoisted binary, which visits 585 = 13 x 45 (one pass per candidate, plus the
#      constructor's)
#   B  [the hoist, references] the same for the reference pass: reference_visits == references on every line. RED on the
#      unhoisted binary, which visits 1417 = 13 x 109
#   C  [the memo] decided == owners: each owner is decided once, however many of the site's candidates share it
#   D  the stats line changes no byte of the answer, and two runs agree byte for byte
#   X  xmllint well-formed
#
# ONE fixture, not one per candidate count: arms A and B are exact equalities that the unhoisted binary violates at any
# candidate count above one, so a second count would add no evidence — and a second copy of the same Loader::Load was a
# clone group with test/fordispatchhopfix/cpp, which --quality-delta rightly flags.
#
# MEASURED, this binary vs the same source with the hoist reverted and the counters kept (lane lane/quadratic-hoists):
#   symbols=45     symbol_visits     45 ->  585  (13x)
#   references=109 reference_visits 109 -> 1417  (13x)
# and the two answers are byte-identical, which is what makes the two numbers comparable.
#
# Usage: bash test/dispatchownercachecheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "dispatchownercachecheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "  FAIL  python3 required"; exit 2; }
F="$ROOT/test/quadratichoistfix/dispatch"
[ -f "$F/source.h" ] || { echo "  FAIL  fixture missing at $F/source.h"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
unset RIPWIRE_NO_DISPATCH_HOP RIPWIRE_DISPATCH_OWNER_STATS

TASK='--for=Loader::Load src_->Fetch'
RIPWIRE_DISPATCH_OWNER_STATS=1 "$BIN" "$F" --no-cache "$TASK" >"$TMP/on" 2>"$TMP/err"
printf '%s\n' "$?" >"$TMP/rc"
"$BIN" "$F" --no-cache "$TASK" >"$TMP/off" 2>/dev/null
"$BIN" "$F" --no-cache "$TASK" >"$TMP/off2" 2>/dev/null
"$BIN" "$F" --no-cache --legend=compact >"$TMP/map" 2>/dev/null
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

WANT_OWNERS = 12
err = open( f"{tmp}/err", encoding = "utf-8", errors = "replace" ).read()
stats = [ { k: int( v ) for k, v in re.findall( r"(\w+)=(\d+)", line ) }
          for line in err.splitlines() if line.startswith( "ripwire: dispatch owner facts:" ) ]
answer = open( f"{tmp}/on", encoding = "utf-8", errors = "replace" ).read()
rc = open( f"{tmp}/rc" ).read().strip()
m = re.search( r"\bsymbols=(\d+)", open( f"{tmp}/map", encoding = "utf-8", errors = "replace" ).read() )
mapSyms = int( m.group( 1 ) ) if m else -1

# P — the premise: without it every arm below is vacuous
check( rc == "0" and answer.count( "<dispatch " ) == 1 and len( stats ) >= 1,
       f"P exited {rc} with {answer.count( '<dispatch ' )} <dispatch> element(s) and {len( stats )} stats line(s)" )
check( bool( stats ) and all( s.get( "owners" ) == WANT_OWNERS for s in stats ),
       f"P every stats line reports owners={WANT_OWNERS} (the fixture's implementation count)" )
check( bool( stats ) and mapSyms > 0 and all( s.get( "symbols" ) == mapSyms for s in stats )
       and all( s.get( "references", 0 ) > 0 for s in stats ),
       f"P the line's symbols= agrees with the map header ({mapSyms}) and references= is "
       f"{stats[0].get( 'references' ) if stats else None}" )

# A — ONE symbol pass per owner index, whatever the candidate count
bad = [ ( s.get( "symbol_visits" ), s.get( "symbols" ) ) for s in stats if s.get( "symbol_visits" ) != s.get( "symbols" ) ]
check( bool( stats ) and not bad,
       f"A every owner index makes exactly ONE symbol pass (symbol_visits == symbols == {mapSyms}); offenders {bad}" )

# B — ONE reference pass per owner index, whatever the candidate count
bad = [ ( s.get( "reference_visits" ), s.get( "references" ) ) for s in stats if s.get( "reference_visits" ) != s.get( "references" ) ]
check( bool( stats ) and not bad,
       f"B every owner index makes exactly ONE reference pass (reference_visits == references == "
       f"{stats[0].get( 'references' ) if stats else None}); offenders {bad}" )

# C — one decision per owner, however many candidates share it
check( bool( stats ) and all( s.get( "decided" ) == WANT_OWNERS for s in stats ),
       f"C decided == owners == {WANT_OWNERS} on every index (the per-owner memo)" )

# D — the counters are free of the answer, and the answer is deterministic
on  = open( f"{tmp}/on",   "rb" ).read()
off = open( f"{tmp}/off",  "rb" ).read()
of2 = open( f"{tmp}/off2", "rb" ).read()
check( bool( on ) and on == off, f"D the answer is byte-identical with the stats line on ({len( on )} B)" )
check( bool( off ) and off == of2, "D two runs agree byte for byte" )

if have_xmllint:
    for name in ( "on", "map" ):
        p = subprocess.run( [ "xmllint", "--noout", f"{tmp}/{name}" ], capture_output = True, text = True )
        check( p.returncode == 0, f"X {name}: well formed ({p.stderr[:200]})" )

sys.exit( fail )
PY
rc=$?
if [ "$rc" -eq 0 ]; then echo "PASS dispatchownercachecheck"; exit 0; fi
echo "FAIL dispatchownercachecheck"; exit 1

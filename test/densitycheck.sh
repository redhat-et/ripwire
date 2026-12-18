#!/usr/bin/env bash
# densitycheck.sh — --metrics' dens="O/D/L/W" lens on function and method rows (lane3 quality-b, plan item Q7).
#
# WHAT. Four static density numbers per function or method, over its CODE LINES (a line carrying a token other than the grouping
# and separator punctuation ( ) [ ] { } , ; so a brace on its own line is not a line of code, and Allman reads like K&R):
#   O  operators per code line      punctuation operators (not grouping/separators, not ':'), plus the word operators and/or/not
#   D  decisions per code line      cx - 1, the cyclomatic count the row already carries, so no second classifier
#   L  literal-bearing share        code lines carrying a number or string literal, over all code lines
#   W  longest line                 characters on the definition's longest physical line (a tab is one)
# A LENS, never a gate, and density, never "readability": the legend says what each number counts and nothing more.
#
# ARMS
#   (A1) the C++ fixture's pick() reads dens="1.5/D/0.75/W", D = (cx-1)/4 off the row's own cx=, W the longest line counted here
#   (A2) the Python fixture's scale() reads O=0.8 and L=0.17 (5 operators and 1 literal line over 6 code lines)
#   (B)  brace style moves nothing: pick (Allman) and pick2 (K&R) carry the same O/D/L
#   (C)  present only under --metrics, and only on function/method rows: the class row K carries none
#   (D)  --json mirrors it: "dens" carries the same string as the XML row
#   (E)  the compact legend defines dens= and calls it density, not readability
#   (F)  two runs byte-identical
#
# Usage: bash test/densitycheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
echo "densitycheck: BIN=$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

R="$TMP/d"; mkdir -p "$R"
cat >"$R/a.cpp" <<'EOF'
int pick( int a, int b )
{
    if( a > b && b != 0 )
    {
        return a - b * 3;
    }
    return a + 1;
}
EOF
cat >"$R/b.cpp" <<'EOF'
int pick2( int a, int b ) {
    if( a > b && b != 0 ) {
        return a - b * 3;
    }
    return a + 1;
}
EOF
cat >"$R/p.py" <<'EOF'
def scale(xs, k):
    out = []
    for x in xs:
        if x > 0 and k:
            out.append(x * k)
    return out


class K:
    def size(self):
        return 2
EOF

out="$( "$BIN" "$R" --metrics 2>/dev/null )"
rowOf(){ printf '%s' "$out" | grep -o "<s t=\"[a-z]*\" n=\"$1\"[^>]*>" | head -1; }
densOf(){ printf '%s' "$1" | grep -o ' dens="[^"]*"' | sed 's/ dens="//;s/"$//'; }
pick="$( rowOf pick )"; pick2="$( rowOf pick2 )"; scale="$( rowOf scale )"; klass="$( rowOf K )"
if [ -z "$pick" ] || [ -z "$pick2" ] || [ -z "$scale" ] || [ -z "$klass" ]; then
    no "premise: rows pick/pick2/scale/K: '$pick' '$pick2' '$scale' '$klass'"
fi

# (A1) — D from the row's own cx=, W from the fixture's own bytes (awk length counts characters in a UTF-8 locale; this is ASCII)
cx="$( printf '%s' "$pick" | grep -o ' cx="[0-9]*"' | grep -o '[0-9]*' )"
w="$( awk '{ if( length( $0 ) > m ) m = length( $0 ) } END { print m }' "$R/a.cpp" )"
d="$( awk -v c="${cx:-0}" 'BEGIN { printf "%.2f", ( c - 1 ) / 4 }' )"
want="1.5/$d/0.75/$w"
if [ -n "$cx" ] && [ "$( densOf "$pick" )" = "$want" ]; then ok "(A1) pick dens=\"$want\" (cx=$cx)"
else no "(A1) pick: expected dens=\"$want\" (cx=${cx:-?}), row: $pick"; fi

# (A2)
sd="$( densOf "$scale" )"
case "$sd" in
    0.8/*/0.17/29) ok "(A2) scale dens=\"$sd\": O=0.8, L=0.17, W=29";;
    *)             no "(A2) scale: expected 0.8/*/0.17/29, got '$sd'";;
esac

# (B)
p1="$( densOf "$pick" | cut -d/ -f1-3 )"; p2="$( densOf "$pick2" | cut -d/ -f1-3 )"
if [ -n "$p1" ] && [ "$p1" = "$p2" ]; then ok "(B) Allman and K&R read alike: O/D/L $p1"
else no "(B) brace style moved the lens: pick '$p1' vs pick2 '$p2'"; fi

# (C)
if printf '%s' "$klass" | grep -q ' dens='; then no "(C) the class row carries dens=: $klass"; else ok "(C) no dens= on the class row"; fi
bare="$( "$BIN" "$R" 2>/dev/null )"
if printf '%s' "$bare" | grep -q ' dens='; then no "(C) dens= without --metrics"
elif printf '%s' "$bare" | grep -q 'n="pick"'; then ok "(C) the map without --metrics carries no dens="
else no "(C) premise: the bare map has no pick row"; fi

# (D)
js="$( "$BIN" "$R" --metrics --json 2>/dev/null | python3 -c '
import json, sys
doc = json.load( sys.stdin )
def walk( o ):
    if isinstance( o, dict ):
        if o.get( "n" ) == "pick" and "cx" in o:
            print( o.get( "dens", "" ) ); sys.exit( 0 )
        for v in o.values(): walk( v )
    elif isinstance( o, list ):
        for v in o: walk( v )
walk( doc )' 2>/dev/null )"
if [ -n "$js" ] && [ "$js" = "$( densOf "$pick" )" ]; then ok "(D) --json \"dens\":\"$js\" mirrors the XML"
else no "(D) --json dens '$js' vs XML '$( densOf "$pick" )'"; fi

# (E)
reading="$( printf '%s' "$out" | grep -o 'dens=O/D/L/W[^.]*' | head -1 )"
if [ -z "$reading" ]; then no "(E) the compact legend does not define dens="
elif printf '%s' "$reading" | grep -qi 'readab'; then no "(E) the dens= reading says readability: $reading"
elif printf '%s' "$reading" | grep -q 'density'; then ok "(E) legend: $reading"
else no "(E) the dens= reading does not say density: $reading"; fi

# (F)
"$BIN" "$R" --metrics >"$TMP/r1" 2>/dev/null; "$BIN" "$R" --metrics >"$TMP/r2" 2>/dev/null
if ! grep -q ' dens="' "$TMP/r1"; then no "(F) premise: the run compared carries no dens="
elif cmp -s "$TMP/r1" "$TMP/r2"; then ok "(F) two runs byte-identical"
else no "(F) two runs differ"; fi

if [ "$fail" -eq 0 ]; then echo "densitycheck: PASS"; exit 0; fi
echo "densitycheck: FAIL"; exit 1

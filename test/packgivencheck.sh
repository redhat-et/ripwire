#!/usr/bin/env bash
# packgivencheck.sh — `--pack-task=TASK --given=SYM` (and the MCP `explore` verb's `given` field): the one-call bundle once a site of
# the change is confirmed, and `--for --given`'s XML answer keeping the --given order.
#
# WHAT IT IS FOR. An agent that has confirmed one function of a fix asks for the rest of the change in one call. --for --given
# reranks the answer around the site (src/forgiven.h); the bundle takes that ranking, and it spends its one full body on the best
# PARTNER instead of the site the agent has already read. The site stays the ranking's first row, its body is a counted omission
# (<bodies given_sites="N">), never a silent one. The head round-robin (serialize.h reorderHeadRoundRobin: ranks 1..8 take distinct
# files' best rows first) would undo the --given order, whose partners are mostly in the site's own file — so it stands down when
# sites are given, on --for as on --pack-task. Without --given nothing changes (inertness is the A/B in the commit, not a gate).
#
# WHAT THIS GATE ASSERTS, on a three-file Python fixture (an order book, a billing module, a test):
#   (R) refusals: --given with neither --for nor --pack-task refuses and names both; --pack-task --given --partition=N refuses (N+1
#       slices, no one ranking to put the site in front of);
#   (P) --pack-task --given=SITE: the site is the ranking's r=1 row; <bodies> carries given_sites="1"; the served <b> is not the site
#       and is the first non-site row of the ranking; the site is not a <bn> pointer either; the bundle without --given has no
#       given_sites=; given_sites= is defined in the answer's own legend; well-formed; an unresolved --given leaves the bodies section
#       byte-identical to the plain bundle's and is named in the default (compact-legend) bundle; the rerank read body words;
#   (F) --for --given XML: no files_first= on <sigs>, and the rows after the site keep the --format=candidates order — while the same
#       task WITHOUT --given does round-robin its head (the premise: otherwise the arm is vacuous);
#   (D) deterministic: the same --pack-task --given call twice is byte-identical;
#   (M) MCP explore{given}: the same served body and given_sites= as the CLI; given:"" refuses (-32602); given with partition refuses;
#       MCP for{given}: no head round-robin either.
#
# Usage:  bash test/packgivencheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/packgivencheck.sh
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" packgivencheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "packgivencheck: BIN=$BIN"

# ── the fixture ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
FX="$TMP/fx"
mkdir -p "$FX/pkg" "$FX/tests"
cat > "$FX/pkg/orders.py" <<'EOF'
class OrderBook:
    def __init__(self):
        self.orders = []

    def add_order(self, item, quantity):
        order = self.validate_quantity(item, quantity)
        self.orders.append(order)
        return order

    def validate_quantity(self, item, quantity):
        if quantity < 0:
            raise ValueError("negative quantity")
        return (item, quantity)

    def total_quantity(self):
        return sum(q for _, q in self.orders)

    def remove_order(self, item):
        self.orders = [o for o in self.orders if o[0] != item]


def format_receipt(order):
    item, quantity = order
    return "%s x%d" % (item, quantity)
EOF
cat > "$FX/pkg/billing.py" <<'EOF'
def charge_order(order, price):
    item, quantity = order
    return quantity * price


def refund_order(order, price):
    item, quantity = order
    return -quantity * price


def order_quantity_total(orders):
    return sum(q for _, q in orders)
EOF
cat > "$FX/tests/test_orders.py" <<'EOF'
from pkg.orders import OrderBook


def test_add_order():
    return OrderBook().add_order("pen", 2)
EOF
TASK="an order with a zero quantity is accepted and stored, the quantity of an order must be positive before it is charged"
SITE="pkg/orders.py:validate_quantity"
SITEN="validate_quantity"

# ── (R) refusals ───────────────────────────────────────────────────────────────────────────────────────────────────────────────────
"$BIN" "$FX" --given="$SITE" --no-cache >/dev/null 2>"$TMP/r1.err"; rc=$?
if [ $rc -ne 0 ] && grep -q -- "--for" "$TMP/r1.err" && grep -q -- "--pack-task" "$TMP/r1.err"; then ok "(R1) --given alone refuses and names --for / --pack-task"
else no "(R1) --given alone: rc=$rc, stderr '$( head -c 200 "$TMP/r1.err" )'"; fi
"$BIN" "$FX" --pack-task="$TASK" --given="$SITE" --partition=2 --no-cache >/dev/null 2>"$TMP/r2.err"; rc=$?
if [ $rc -ne 0 ] && grep -q -- "--partition" "$TMP/r2.err" && grep -q -- "--given" "$TMP/r2.err"; then ok "(R2) --pack-task --given --partition refuses"
else no "(R2) --pack-task --given --partition: rc=$rc, stderr '$( head -c 200 "$TMP/r2.err" )'"; fi

# ── (P) --pack-task --given ────────────────────────────────────────────────────────────────────────────────────────────────────────
"$BIN" "$FX" --pack-task="$TASK" --no-cache > "$TMP/p0.xml" 2>/dev/null
"$BIN" "$FX" --pack-task="$TASK" --given="$SITE" --no-cache > "$TMP/p1.xml" 2>/dev/null
"$BIN" "$FX" --pack-task="$TASK" --given="$SITE" --no-cache > "$TMP/p1b.xml" 2>/dev/null
"$BIN" "$FX" --pack-task="$TASK" --given="pkg/orders.py:no_such_function" --no-cache > "$TMP/p2.xml" 2>/dev/null
python3 - "$TMP/p0.xml" "$TMP/p1.xml" "$TMP/p2.xml" "$SITEN" > "$TMP/p.chk" <<'PY'
import re, sys
raw0, raw1, raw2 = ( open( f, encoding="utf-8" ).read() for f in sys.argv[1:4] ); site = sys.argv[4]
uncomment = lambda d: re.sub( r"<!--.*?-->", "", d, flags=re.S )   # the legend quotes the tags it defines
p0, p1, p2 = uncomment( raw0 ), uncomment( raw1 ), uncomment( raw2 )
def attr( tag, a ):
    m = re.search( r'\s' + a + r'="([^"]*)"', tag ); return m.group( 1 ) if m else None
def bodies( doc ):
    m = re.search( r"<bodies[ >].*?</bodies>", doc, re.S ); return m.group( 0 ) if m else ""
def ranking( doc ):
    rows = [ ( int( attr( t, "r" ) ), attr( t, "n" ) ) for t in re.findall( r"<d [^>]*>", doc ) if attr( t, "r" ) ]
    return [ n.split( "." )[-1] for _, n in sorted( rows ) ]   # a row's n= may be Scope.name
b1 = bodies( p1 ); open1 = re.match( r"<bodies[^>]*>", b1 ); open1 = open1.group( 0 ) if open1 else ""
served = [ attr( t, "n" ) for t in re.findall( r"<b [^>]*>", b1 ) ]; pointers = [ attr( t, "n" ) for t in re.findall( r"<bn [^>]*>", b1 ) ]
rk = ranking( p1 )
print( "P1", bool( rk ) and rk[0] == site, rk[:4] )
print( "P2", attr( open1, "given_sites" ) == "1", open1 )
firstOther = next( ( n for n in rk if n != site ), None )
print( "P3", len( served ) == 1 and served[0] != site and served[0] == firstOther, served, firstOther )
print( "P4", bool( served ) and site not in pointers, pointers )
print( "P5", "given_sites=" not in bodies( p0 ) and bool( bodies( p0 ) ) )
print( "P6", any( "given_sites=" in c for c in re.findall( r"<!--.*?-->", raw1, re.S ) ) )
print( "P7", bodies( p2 ) == bodies( p0 ) and bool( bodies( p0 ) ) )
PY
for a in P1 P2 P3 P4 P5 P6 P7; do
  line="$( grep "^$a " "$TMP/p.chk" )"
  case "$a" in
    P1) d="the site is the ranking's r=1 row" ;;
    P2) d="<bodies> carries given_sites=\"1\"" ;;
    P3) d="the served body is not the site: it is the first non-site ranking row" ;;
    P4) d="the site is not a <bn> pointer row either" ;;
    P5) d="the bundle without --given carries no given_sites=" ;;
    P6) d="given_sites= is defined in the answer's own legend" ;;
    P7) d="an unresolved --given leaves <bodies> byte-identical to the plain bundle's" ;;
  esac
  if [ "${line#"$a "}" != "$line" ] && [ "$( echo "$line" | cut -d' ' -f2 )" = "True" ]; then ok "($a) $d"; else no "($a) $d: $( echo "$line" | head -c 300 )"; fi
done
# the compact legend (the CLI default) replaces the header comment the lens's notes ride: the given notes must survive it
if grep -q "given: 'pkg/orders.py:no_such_function' resolves to no definition" "$TMP/p2.xml"; then ok "(P9) an unresolved --given is named in the default bundle"
else no "(P9) the default bundle does not name the unresolved selector"; fi
if grep -q "given: 1 site leads" "$TMP/p1.xml" && ! grep -q "carries no body words" "$TMP/p1.xml"; then ok "(P10) the bundle's rerank read body words (rich ingest, as --for --given)"
else no "(P10) $( grep -o 'given: 1 site leads[^|]*' "$TMP/p1.xml" | head -c 300 )"; fi
if command -v xmllint >/dev/null 2>&1; then
  if xmllint --noout "$TMP/p1.xml" 2>/dev/null; then ok "(P8) the --given bundle is well-formed"; else no "(P8) the --given bundle is not well-formed"; fi
  # the full legend keeps the prose comment the lens's notes ride; "--" in it (the note's own "--for") is a malformed comment
  "$BIN" "$FX" --pack-task="$TASK" --given="$SITE" --legend=full --no-cache > "$TMP/p1f.xml" 2>/dev/null
  if [ -s "$TMP/p1f.xml" ] && xmllint --noout "$TMP/p1f.xml" 2>/dev/null; then ok "(P8f) the --given bundle under --legend=full is well-formed"
  else no "(P8f) the --given bundle under --legend=full is not well-formed: $( xmllint --noout "$TMP/p1f.xml" 2>&1 | head -2 | tr '\n' ' ' )"; fi
fi

# ── (F) --for --given keeps the --given order in the XML answer ────────────────────────────────────────────────────────────────────
"$BIN" "$FX" --for="$TASK" --no-cache > "$TMP/f0.xml" 2>/dev/null
"$BIN" "$FX" --for="$TASK" --given="$SITE" --no-cache > "$TMP/f1.xml" 2>/dev/null
"$BIN" "$FX" --for="$TASK" --given="$SITE" --format=candidates --top-k=40 --no-cache > "$TMP/f1c.xml" 2>/dev/null
python3 - "$TMP/f0.xml" "$TMP/f1.xml" "$TMP/f1c.xml" > "$TMP/f.chk" <<'PY'
import re, sys
f0, f1, fc = ( open( f, encoding="utf-8" ).read() for f in sys.argv[1:4] )
sig0 = re.search( r"<sigs[^>]*>", f0 ); sig1 = re.search( r"<sigs[^>]*>", f1 )
print( "F0", bool( sig0 ) and ' files_first="' in sig0.group( 0 ) )
print( "F1", bool( sig1 ) and ' files_first="' not in sig1.group( 0 ) )
# the XML rows in document order (element rows and line rows) vs the candidates order, by name
sigs = re.search( r"<sigs[^>]*>(.*?)</sigs>", f1, re.S ); sigs = sigs.group( 1 ) if sigs else ""
def names_xml( body ):   # element rows (<d n=>) or line rows (path:l-e Scope.name …), in document order
    out = []
    for m in re.finditer( r'<d [^>]*\bn="([^"]+)"|(?:^|\[CDATA\[)\S+?:\d+-\d+ ([\w.]+)', body, re.M ):
        out.append( m.group( 1 ) or m.group( 2 ).split( "." )[-1] )
    return out
cand = [ m.group( 1 ) for m in re.finditer( r'<cand [^>]*\bn="([^"]+)"', fc ) ]
xs = [ n for n in names_xml( sigs ) if n in cand ]
k = min( len( xs ), 8 )
print( "F2", k >= 3 and xs[:k] == [ n for n in cand if n in xs ][:k], xs[:k], cand[:k] )
PY
grep -q "^F0 True" "$TMP/f.chk" && ok "(F0) premise: without --given the same --for answer round-robins its head (files_first=)" \
  || no "(F0) premise failed — the plain --for answer does not round-robin, so (F1)/(F2) are vacuous: $( grep -o '<sigs[^>]*>' "$TMP/f0.xml" | head -c 200 )"
if grep -q "^F1 True" "$TMP/f.chk"; then ok "(F1) --for --given: no files_first= on <sigs>"
else no "(F1) --for --given still round-robins: $( grep -o '<sigs[^>]*>' "$TMP/f1.xml" | head -c 200 )"; fi
if grep -q "^F2 True" "$TMP/f.chk"; then ok "(F2) --for --given: the XML rows keep the --format=candidates order"
else no "(F2) $( grep '^F2' "$TMP/f.chk" | head -c 300 )"; fi

# ── (D) determinism ────────────────────────────────────────────────────────────────────────────────────────────────────────────────
if [ -s "$TMP/p1.xml" ] && cmp -s "$TMP/p1.xml" "$TMP/p1b.xml"; then ok "(D) --pack-task --given twice: byte-identical"
else no "(D) --pack-task --given is not deterministic"; fi

# ── (M) MCP explore ────────────────────────────────────────────────────────────────────────────────────────────────────────────────
cat > "$TMP/mcp.py" <<'PY'
import json, subprocess, sys
binp, fx, task, site, out = sys.argv[1:6]
calls = [ { "path": fx, "task": task, "given": site },
          { "path": fx, "task": task, "given": "" },
          { "path": fx, "task": task, "given": site, "partition": 2 } ]
calls4 = { "path": fx, "task": task, "given": site }
lines = [ json.dumps( { "jsonrpc": "2.0", "id": 0, "method": "initialize", "params": { "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": { "name": "gate", "version": "1" } } } ) ]
lines += [ json.dumps( { "jsonrpc": "2.0", "id": n, "method": "tools/call", "params": { "name": "explore", "arguments": a } } ) for n, a in enumerate( calls, 1 ) ]
lines += [ json.dumps( { "jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": { "name": "for", "arguments": calls4 } } ) ]
p = subprocess.run( [ binp, "--mcp" ], input = "\n".join( lines ) + "\n", capture_output = True, text = True )
byId = {}
for ln in p.stdout.splitlines():
    try: m = json.loads( ln )
    except Exception: continue
    byId[ m.get( "id" ) ] = m
def text( n ):
    c = byId.get( n, {} ).get( "result", {} ).get( "content", [] )
    return c[ 0 ].get( "text", "" ) if c else ""
open( out + ".1", "w", encoding = "utf-8" ).write( text( 1 ) )
open( out + ".4", "w", encoding = "utf-8" ).write( text( 4 ) )
for n in ( 2, 3 ): open( f"{out}.{n}", "w" ).write( str( byId.get( n, {} ).get( "error", {} ).get( "code", "" ) or ( "result-isError" if byId.get( n, {} ).get( "result", {} ).get( "isError" ) else "" ) ) )
PY
python3 "$TMP/mcp.py" "$BIN" "$FX" "$TASK" "$SITE" "$TMP/m"
c_b="$( grep -o '<bodies[^>]*>' "$TMP/p1.xml" | grep -o 'given_sites="[0-9]*"' )$( grep -o '<b [^>]*>' "$TMP/p1.xml" | grep -o ' n="[^"]*"' | head -1 )"
m_b="$( grep -o '<bodies[^>]*>' "$TMP/m.1" | grep -o 'given_sites="[0-9]*"' )$( grep -o '<b [^>]*>' "$TMP/m.1" | grep -o ' n="[^"]*"' | head -1 )"
if [ -n "$c_b" ] && [ "$c_b" = "$m_b" ]; then ok "(M1) MCP explore{given}: the same given_sites= and served body as the CLI ($c_b)"
else no "(M1) MCP explore{given}: '$m_b' vs CLI '$c_b'"; fi
if [ -s "$TMP/m.1" ] && [ "$( cat "$TMP/m.2" )" = "-32602" ]; then ok "(M2) given:\"\" refuses -32602"; else no "(M2) given:\"\" answered '$( cat "$TMP/m.2" )'"; fi
if [ -s "$TMP/m.1" ] && [ -n "$( cat "$TMP/m.3" )" ]; then ok "(M3) explore given + partition refuses ($( cat "$TMP/m.3" ))"; else no "(M3) explore given + partition answered"; fi

if [ -s "$TMP/m.4" ] && grep -q "<sigs" "$TMP/m.4" && ! grep -q '<sigs[^>]* files_first="' "$TMP/m.4"; then ok "(M4) MCP for{given}: no files_first= on <sigs> (the CLI twin's verdict)"
else no "(M4) MCP for{given}: $( grep -o '<sigs[^>]*>' "$TMP/m.4" | head -c 200 )"; fi

[ $fail -eq 0 ] && echo "packgivencheck: ALL PASS" || echo "packgivencheck: FAILURES"
exit $fail

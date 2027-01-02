#!/usr/bin/env bash
# usesgroupcheck.sh — USES-FILEGROUP: the --uses rows grouped by file (src/usesgroup.h) are LOSSLESS and never larger.
#
#   test/usesgroupcheck.sh                        # uses build/ripwire
#   RIPWIRE_BIN=asan/ripwire test/usesgroupcheck.sh
#
# With RIPWIRE_USES_GROUP=1 the --uses answer writes a run of consecutive sites in one file once, under <f p="FILE">, with the lines of
# equal rows joined in l= and the enclosing id's FILE:: prefix dropped (in=). The oracle for "nothing was lost" is the
# SAME binary's --format=columnar answer, which this change does not touch: it lists (path, line, role, in_id) per row.
#   A  inverse    test/usesungroup.py turns the grouped answer back into flat rows; their (role, path, line, in_id)
#                 multiset equals the columnar rows', on every fixture symbol; one answer is pinned byte for byte.
#   B  bytes      the grouped answer is never larger than its own flat inverse, and at least one answer groups
#                 (so the arm cannot pass on a binary that groups nothing).
#   C  paging     every --limit/--offset page carries the columnar page's shown=/total=/has_more=/next_offset=, and the
#                 pages' inverted rows, concatenated, are the unpaged answer's rows in order (the cut is at the same rows).
#   D  legend     the default (compact) and the full legend both define <f p=>, l= and in=.
#   E  form       well-formed XML, byte-identical run to run.
#   K  switch     the grouping is OPT-IN (RIPWIRE_USES_GROUP=1). Unset, the answer is the flat rows: its payload is the
#                 grouped answer's inverse byte for byte, and it carries no <f p=> and no grouping clause.
#   P  present    the grouping clause rides only an answer that carries an <f p=> group, in both legends.
# The fixture is written into a temp dir: a deep path with scoped callers (groups), and a short path with one
# scope-less caller (stays flat: grouping it would cost bytes).

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
unset RIPWIRE_NO_CALLER_RANGE   # A and P pin rows that carry the --uses in_at= range: an exported kill switch must not drop it
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
UNGROUP="$ROOT/test/usesungroup.py"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" usesgroupcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null || { echo "usesgroupcheck: python3 not found"; exit 2; }
echo "usesgroupcheck: BIN=$BIN"

# ── the fixture ──────────────────────────────────────────────────────────────────────────────────────────
FIX="$TMP/fix"; mkdir -p "$FIX/src/deep/dir"
cat >"$FIX/src/deep/dir/helper.cpp" <<'EOF'
namespace ns
{
int counter = 0;
int helper( int x )
{
    return x + 1;
}
}
EOF
cat >"$FIX/src/deep/dir/alpha.cpp" <<'EOF'
namespace ns
{
extern int counter;
int helper( int x );
int runA()
{
    int a = helper( 1 );
    int b = helper( 2 );
    counter = a + b;
    return helper( 3 ) + counter;
}
int runB()
{
    counter += 1;
    return helper( 4 );
}
}
EOF
cat >"$FIX/src/deep/dir/beta.cpp" <<'EOF'
namespace ns
{
int helper( int x );
int runC()
{
    helper( 5 );
    return helper( 6 );
}
}
EOF
cat >"$FIX/src/deep/dir/entry.cpp" <<'EOF'
namespace ns
{
int runA();
int runB();
int entry()
{
    int a = runA();
    int b = runA();
    return a + b + runB();
}
}
EOF
cat >"$FIX/a.c" <<'EOF'
int helper( int x );
int top( void )
{
    return helper( 7 );
}
int top2( void )
{
    return top();
}
EOF
SYMS="helper counter runA"

# The grouping is opt-in (RIPWIRE_USES_GROUP=1, src/usesgroup.h); every arm but K reads the grouped answer.
run(){ RIPWIRE_USES_GROUP=1 "$BIN" "$FIX" "$@" --no-cache 2>/dev/null; }

# rows.py MODE FILE — xml: the (role, path, line, in_id) of every flat <u> row, in order; columnar: the same from <cols>;
# head: the paging attributes of the root element.
cat >"$TMP/rows.py" <<'EOF'
import re, sys
mode, text = sys.argv[ 1 ], open( sys.argv[ 2 ], encoding='utf-8' ).read()
body = re.sub( r'<!--.*?-->', '', text, flags=re.S )
if mode == 'xml':
    for tok in re.findall( r'<u [^>]*/>', body ):
        a = dict( re.findall( r'([\w.-]+)="([^"]*)"', tok ) )
        path, line = a[ 'p' ].rsplit( ':', 1 )
        print( a[ 'role' ], path, line, a.get( 'in_id', '' ), sep='\t' )
elif mode == 'columnar':
    paths = dict( kv.split( '=', 1 ) for kv in re.search( r'<paths>(.*?)</paths>', body ).group( 1 ).split() )
    col = lambda name: ( re.search( rf'<{name}>(.*?)</{name}>', body ) or [ '', '' ] )[ 1 ].split( ',' )
    count = int( ( re.search( r'<cols n="(\d+)"', body ) or [ '', '0' ] )[ 1 ] )
    for i in range( count ):
        print( col( 'role' )[ i ], paths[ col( 'path' )[ i ] ], col( 'line' )[ i ], col( 'in_id' )[ i ], sep='\t' )
else:
    root = re.search( r'<uses [^>]*>', body ).group( 0 )
    a = dict( re.findall( r'([\w.-]+)="([^"]*)"', root ) )
    print( ' '.join( f'{k}={a.get( k, "-" )}' for k in ( 'count', 'shown', 'total', 'has_more', 'next_offset', 'offset' ) ) )
EOF

# ── A/B/E per symbol ─────────────────────────────────────────────────────────────────────────────────────
grouped_any=0
for sym in $SYMS; do
    run --uses="$sym" >"$TMP/g.xml"
    run --uses="$sym" >"$TMP/g2.xml"
    run --uses="$sym" --format=columnar >"$TMP/c.xml"
    python3 "$UNGROUP" <"$TMP/g.xml" >"$TMP/flat.xml"
    python3 "$TMP/rows.py" xml "$TMP/flat.xml" | LC_ALL=C sort >"$TMP/rows.flat"
    python3 "$TMP/rows.py" columnar "$TMP/c.xml" | LC_ALL=C sort >"$TMP/rows.col"
    rows="$( wc -l <"$TMP/rows.col" | tr -d ' ' )"
    if [ "$rows" -gt 0 ] && diff -q "$TMP/rows.flat" "$TMP/rows.col" >/dev/null; then ok "A inverse: --uses=$sym ungroups to the columnar row multiset ($rows rows)"
    else no "A inverse: --uses=$sym — ungrouped rows differ from the columnar rows ($rows columnar rows)"; diff "$TMP/rows.flat" "$TMP/rows.col" | head -6; fi
    gb="$( wc -c <"$TMP/g.xml" | tr -d ' ' )"; fb="$( wc -c <"$TMP/flat.xml" | tr -d ' ' )"
    if [ "$gb" -le "$fb" ]; then ok "B bytes: --uses=$sym grouped $gb B <= flat $fb B"; else no "B bytes: --uses=$sym grouped $gb B > flat $fb B"; fi
    grep -q '<f p="[^"]*"><u ' "$TMP/g.xml" && [ "$gb" -lt "$fb" ] && grouped_any=1
    if cmp -s "$TMP/g.xml" "$TMP/g2.xml"; then ok "E determinism: --uses=$sym byte-identical"; else no "E determinism: --uses=$sym differs run to run"; fi
    if command -v xmllint >/dev/null; then
        if xmllint --noout "$TMP/g.xml" 2>/dev/null; then ok "E well-formed: --uses=$sym"; else no "E well-formed: --uses=$sym fails xmllint"; fi
    fi
done
if [ "$grouped_any" = 1 ]; then ok "B bytes: at least one answer groups and is strictly smaller"; else no "B bytes: no answer carries an <f p=> group — the grouped form is not being written"; fi

# ── A pinned: the exact rows of --uses=helper — a group with joined lines, a group per file, and the flat short-path row ──
# CALLER-RANGE: in_at= (the enclosing function's name line to its last line, read off the fixture above) rides the FIRST
# row of each in_id on the page and is part of the row's tail, so the grouper keeps that first site on its own row and
# joins only the later ones (l="7" with in_at=, then l="8,10").
run --uses=helper | sed 's/<!--.*-->//' | grep -o '<f p=.*</f>\|<u [^>]*/>' | tr -d '\n' | sed -E 's/<def [^>]*>//g' >"$TMP/pin.got"
want_a='<f p="src/deep/dir/alpha.cpp"><u role="call" l="7" in="ns::runA" in_at="5-11"/><u role="call" l="8,10" in="ns::runA"/><u role="call" l="15" in="ns::runB" in_at="12-16"/></f>'
want_b='<f p="src/deep/dir/beta.cpp"><u role="call" l="6" in="ns::runC" in_at="4-8"/><u role="call" l="7" in="ns::runC"/></f>'
want_c='<u role="call" p="a.c:4" in_id="top" in_at="2-5"/>'
for want in "$want_a" "$want_b" "$want_c"; do
    if grep -qF -- "$want" "$TMP/pin.got"; then ok "A pinned: $want"; else no "A pinned: missing $want"; fi
done
[ "$fail" = 0 ] || { echo "  got: $( cat "$TMP/pin.got" )"; }

# ── C paging ─────────────────────────────────────────────────────────────────────────────────────────────
run --uses=helper >"$TMP/full.xml"
python3 "$UNGROUP" <"$TMP/full.xml" >"$TMP/full.flat"; python3 "$TMP/rows.py" xml "$TMP/full.flat" >"$TMP/full.rows"
total="$( wc -l <"$TMP/full.rows" | tr -d ' ' )"
: >"$TMP/pages.rows"; paging_ok=1; offset=0
while [ "$offset" -lt "$total" ]; do
    run --uses=helper --limit=3 --offset="$offset" >"$TMP/p.xml"
    run --uses=helper --limit=3 --offset="$offset" --format=columnar >"$TMP/pc.xml"
    hx="$( python3 "$TMP/rows.py" head "$TMP/p.xml" )"; hc="$( python3 "$TMP/rows.py" head "$TMP/pc.xml" )"
    [ "$hx" = "$hc" ] || { paging_ok=0; no "C paging: offset=$offset header [$hx] != columnar [$hc]"; }
    python3 "$UNGROUP" <"$TMP/p.xml" >"$TMP/p.flat"; python3 "$TMP/rows.py" xml "$TMP/p.flat" >>"$TMP/pages.rows"
    offset=$(( offset + 3 ))
done
[ "$total" -ge 7 ] || { paging_ok=0; no "C paging: expected at least 7 sites of helper, got $total"; }
[ "$paging_ok" = 1 ] && ok "C paging: every page of 3 carries the columnar page's shown/total/has_more/next_offset ($total sites)"
if cmp -s "$TMP/pages.rows" "$TMP/full.rows"; then ok "C paging: the pages' rows, concatenated, are the unpaged rows in order"; else no "C paging: paged rows differ from the unpaged answer"; fi

# ── D legend ─────────────────────────────────────────────────────────────────────────────────────────────
for posture in compact full; do
    legend="$( run --uses=helper --legend="$posture" | grep -o '<!--.*-->' )"
    miss=""
    for token in '<f p=file>' ' l=' ' in=' 'p::in'; do
        printf '%s' "$legend" | grep -qF -- "$token" || miss="$miss $token"
    done
    if [ -z "$miss" ]; then ok "D legend: --legend=$posture defines <f p=>, l= and in="; else no "D legend: --legend=$posture does not define:$miss"; fi
done

# ── K kill switch ───────────────────────────────────────────────────────────────────────
payload(){ sed 's/<!--.*-->//' "$1"; }
for sym in $SYMS; do
    run --uses="$sym" >"$TMP/kg.xml"
    env -u RIPWIRE_USES_GROUP "$BIN" "$FIX" --uses="$sym" --no-cache 2>/dev/null >"$TMP/kf.xml"
    python3 "$UNGROUP" <"$TMP/kg.xml" >"$TMP/kinv.xml"
    if [ -s "$TMP/kf.xml" ] && [ "$( payload "$TMP/kf.xml" )" = "$( payload "$TMP/kinv.xml" )" ] && ! payload "$TMP/kf.xml" | grep -q '<f p="[^"]*">'; then
        ok "K switch: the default (switch unset) --uses=$sym payload is the grouped answer's inverse, byte for byte"
    else no "K switch: the default (switch unset) --uses=$sym payload is not the inverse of the grouped answer (or still groups)"; fi
    if grep -o '<!--.*-->' "$TMP/kf.xml" | grep -qF -- '<f p=file>'; then no "K switch: the flat answer of $sym still carries the grouping clause"; else ok "K switch: the flat answer of $sym carries no grouping clause"; fi
done

# ── P present-only: --uses=top has one site, in a.c, scope-less: no group, so no clause ───────────────
for posture in compact full; do
    run --uses=top --legend="$posture" >"$TMP/top.xml"
    if ! grep -q '<u role="call" p="a.c:8" in_id="top2" in_at="6-9"/>' "$TMP/top.xml"; then no "P present: premise — --uses=top ($posture) has no flat a.c:8 row"
    elif grep -q '<f p="[^"]*">' "$TMP/top.xml"; then no "P present: premise — --uses=top ($posture) grouped a lone short-path site"
    elif grep -o '<!--.*-->' "$TMP/top.xml" | grep -qF -- '<f p=file>'; then no "P present: --legend=$posture defines <f p=file> on an answer with no group"
    else ok "P present: --legend=$posture carries no grouping clause on an answer with no group"; fi
done

if [ "$fail" = 0 ]; then echo "usesgroupcheck: OK"; else echo "usesgroupcheck: FAILED"; fi
exit "$fail"

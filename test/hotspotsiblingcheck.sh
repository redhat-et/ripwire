#!/usr/bin/env bash
# hotspotsiblingcheck.sh — R14/Q1 + Q2 + Q6 (research survey 2026-12-18): --hotspots prints its churn-only and size-only
# SIBLING rankings and the rank correlation between them, a per-file count against the absolute complexity bar, and
# the self-validation harness's outcome label (bench/hotspots/outcome_label.py) labels only what it says it labels.
#
# Why. Size absorbs many quality signals once it is controlled for, and the evidence is not one-sided, so the verb
# shows the siblings instead of picking a winner. Every number below is checked against an INDEPENDENT recomputation
# from the rows the binary printed, so an arm cannot pass by echoing the implementation.
#
#   A  every row carries fn_loc= churn_rk= loc_rk=; churn_rk=/loc_rk= equal competition ranks recomputed from churn=/fn_loc=
#   B  churn_rho=/loc_rho= equal Spearman's rho recomputed over every ranked row (to the two printed decimals)
#   C  over_bar= is present exactly on the file with a function at ccx_bar=, and ccx_bar= is the --quality-delta bar
#   D  on a one-row page, the page plus the <s> elements is each sibling's whole head, and hr= is the score position
#   E  the compact and full legends define every new attribute (name=)
#   F  determinism: two runs, identical bytes
#   G  outcome label: retouch within 14 days fires, 30 days apart does not, a revert fires, a bot commit is left out,
#      and a commit BEFORE the start commit is invisible (a future-only label cannot read the past)
#   H  the harness runs end to end on the fixture and its rho cross-check agrees with the binary
#
#   bash test/hotspotsiblingcheck.sh [BIN]            (or RIPWIRE_BIN=...)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
# ok() never returns non-zero (a failed write of the PASS line is itself a failure), so no verdict can misreport
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "SKIP: no git"; exit 0; }
echo "hotspotsiblingcheck: BIN=$BIN"

# ── fixture: four Python files with known churn, size and complexity ──────────────────────────────────────────────
R="$TMP/repo"; mkdir -p "$R"
g(){ git -C "$R" -c user.name=fixture -c user.email=fixture@example.invalid -c commit.gpgsign=false "$@"; }
commit_at(){   # commit_at DAY MESSAGE [AUTHOR]
    local when="2026-06-$( printf '%02d' "$1" )T12:00:00Z" who="${3:-fixture}"
    git -C "$R" add -A
    GIT_AUTHOR_DATE="$when" GIT_COMMITTER_DATE="$when" \
        git -C "$R" -c user.name="$who" -c user.email="$who@example.invalid" -c commit.gpgsign=false commit -q -m "$2"
}
g init -q
# a.py: one function with five nested ifs = cognitive complexity 15, the bar; 1 commit
cat >"$R/a.py" <<'EOF'
def deep(a, b, c, d, e):
    if a:
        if b:
            if c:
                if d:
                    if e:
                        return 1
    return 0
EOF
# b.py: a long flat function (large fn_loc, ccx 1); c.py, d.py: small
python3 - "$R" <<'EOF'
import sys, os
r = sys.argv[1]
with open( os.path.join( r, "b.py" ), "w" ) as fh:
    fh.write( "def flat(x):\n    if x:\n        return 0\n" + "".join( "    y%d = x + %d\n" % ( i, i ) for i in range( 60 ) ) + "    return x\n" )
with open( os.path.join( r, "c.py" ), "w" ) as fh:
    fh.write( "def mid(x):\n    if x:\n        if x > 1:\n            return 2\n    return 0\n" )
with open( os.path.join( r, "d.py" ), "w" ) as fh:
    fh.write( "def small(x):\n    if x:\n        return 1\n    return 0\n" )
EOF
commit_at 1 "init"
for day in 2 3 4 5; do echo "# b $day" >>"$R/b.py"; commit_at "$day" "b $day"; done        # b: 5 commits
for day in 6 7; do echo "# c $day" >>"$R/c.py"; commit_at "$day" "c $day"; done            # c: 3 commits
echo "# d" >>"$R/d.py"; commit_at 8 "d"                                                    # d: 2 commits

"$BIN" "$R" --hotspots --limit=100 --legend=full >"$TMP/full.xml" 2>"$TMP/err"; rc=$?
[ "$rc" -eq 0 ] || { no "--hotspots exited $rc: $( head -c 300 "$TMP/err" )"; echo "hotspotsiblingcheck: FAIL"; exit 1; }

python3 - "$TMP/full.xml" <<'EOF' >"$TMP/ab.txt"
import re, sys, math
doc = open( sys.argv[1] ).read()
root = dict( re.findall( r'([a-z_]+)="([^"]*)"', re.search( r"<hotspots ([^>]*)>", doc ).group( 1 ) ) )
rows = [ dict( re.findall( r'([a-z_]+)="([^"]*)"', m ) ) for m in re.findall( r"<f ([^>]*)/>", doc ) ]
def comp( vals ):
    return [ 1 + sum( 1 for w in vals if w > v ) for v in vals ]
def mid( vals ):
    s = sorted( vals, reverse=True )
    return [ ( 2 * s.index( v ) + 1 + s.count( v ) ) / 2.0 for v in vals ]
def rho( a, b ):
    ra, rb = mid( a ), mid( b ); m = ( len( a ) + 1 ) / 2.0
    sab = sum( ( x - m ) * ( y - m ) for x, y in zip( ra, rb ) )
    return sab / math.sqrt( sum( ( x - m ) ** 2 for x in ra ) * sum( ( y - m ) ** 2 for y in rb ) )
churn = [ int( r["churn"] ) for r in rows ]; loc = [ int( r["fn_loc"] ) for r in rows ]; score = [ int( r["score"] ) for r in rows ]
print( "ROWS", len( rows ) )
print( "RANKS_OK", int( [ int( r["churn_rk"] ) for r in rows ] == comp( churn ) and [ int( r["loc_rk"] ) for r in rows ] == comp( loc ) ) )
print( "CHURN_RHO", root.get( "churn_rho" ), "%.2f" % rho( score, churn ) )
print( "LOC_RHO", root.get( "loc_rho" ), "%.2f" % rho( score, loc ) )
print( "CCX_BAR", root.get( "ccx_bar" ) )
print( "OVER_BAR", " ".join( "%s:%s:%s" % ( r["p"], r.get( "over_bar", "-" ), r["top_ccx"] ) for r in rows ) )
EOF
if grep -q '^ROWS 4$' "$TMP/ab.txt"; then ok "A  four ranked rows"; else no "A  expected 4 ranked rows: $( cat "$TMP/ab.txt" )"; fi
grep -q '^RANKS_OK 1$' "$TMP/ab.txt" && ok "A  churn_rk=/loc_rk= equal competition ranks recomputed from churn=/fn_loc=" \
    || no "A  sibling ranks disagree with an independent recomputation: $( cat "$TMP/ab.txt" )"
for k in CHURN_RHO LOC_RHO; do
    line="$( grep "^$k " "$TMP/ab.txt" )"; set -- $line
    if [ "$#" -eq 3 ] && [ "$2" = "$3" ]; then ok "B  $k printed $2 = recomputed $3"; else no "B  $k printed/recomputed differ: $line"; fi
done
bar="$( awk '$1=="CCX_BAR"{print $2}' "$TMP/ab.txt" )"
srcbar="$( grep -oE 'kCcxBar *= *[0-9]+' "$ROOT/src/quality.h" | grep -oE '[0-9]+$' | head -1 )"
if [ -n "$bar" ] && [ "$bar" = "$srcbar" ]; then ok "C  ccx_bar=$bar is quality.h's kCcxBar"; else no "C  ccx_bar=$bar, kCcxBar=$srcbar"; fi
over="$( grep '^OVER_BAR' "$TMP/ab.txt" )"
case "$over" in *"a.py:1:15"*) ok "C  a.py (one function at ccx 15) carries over_bar=1 and top_ccx=15";; *) no "C  a.py over_bar/top_ccx wrong: $over";; esac
nover="$( echo "$over" | tr ' ' '\n' | grep -v '^OVER_BAR$' | grep -vc ':-:' )"
if [ "$nover" -eq 1 ]; then ok "C  over_bar= is absent on every file with no function at the bar"; else no "C  over_bar= on $nover files: $over"; fi

# ── D: a one-row page plus the <s> elements is each sibling's head; hr= is the score position ─────────────────────
"$BIN" "$R" --hotspots --limit=1 --legend=compact >"$TMP/page.xml" 2>/dev/null
python3 - "$TMP/full.xml" "$TMP/page.xml" <<'EOF' >"$TMP/d.txt"
import re, sys
full = [ dict( re.findall( r'([a-z_]+)="([^"]*)"', m ) ) for m in re.findall( r"<f ([^>]*)/>", open( sys.argv[1] ).read() ) ]
page = open( sys.argv[2] ).read()
shown = [ dict( re.findall( r'([a-z_]+)="([^"]*)"', m ) ) for m in re.findall( r"<f ([^>]*)/>", page ) ]
sib = [ dict( re.findall( r'([a-z_]+)="([^"]*)"', m ) ) for m in re.findall( r"<s ([^>]*)/>", page ) ]
pos = { r["p"]: i + 1 for i, r in enumerate( full ) }
good = True
for by, key, rk in ( ( "churn", "churn", "churn_rk" ), ( "loc", "fn_loc", "loc_rk" ) ):
    want = sorted( r["p"] for r in full )                      # 4 files < 10: the head is every ranked file
    got = sorted( [ r["p"] for r in shown ] + [ s["p"] for s in sib if s["by"] == by ] )
    good = good and got == want
    for s in sib:
        if s["by"] == by:
            f = next( r for r in full if r["p"] == s["p"] )
            good = good and int( s["hr"] ) == pos[ s["p"] ] and s["r"] == f[rk] and s[key] == f[key]
print( "HEADS_OK", int( good ), len( shown ), len( sib ) )
EOF
grep -q '^HEADS_OK 1 1 6$' "$TMP/d.txt" && ok "D  one row + six <s> elements = both siblings' heads; r=/hr=/churn=/fn_loc= agree with the full listing" \
    || no "D  sibling heads wrong: $( cat "$TMP/d.txt" )"

# ── E: the legends define every new attribute ─────────────────────────────────────────────────────────────────────
for a in fn_loc churn_rk loc_rk churn_rho loc_rho ccx_bar over_bar hr; do
    grep -o '<!--.*-->' "$TMP/page.xml" | grep -q "$a=" || no "E  compact legend does not define $a="
    grep -o '<!--.*-->' "$TMP/full.xml" | grep -q "$a=" || no "E  full legend does not define $a="
done
[ "$fail" -eq 0 ] && ok "E  compact and full legends define fn_loc= churn_rk= loc_rk= churn_rho= loc_rho= ccx_bar= over_bar= hr="

# ── F: determinism ────────────────────────────────────────────────────────────────────────────────────────────────
"$BIN" "$R" --hotspots --limit=100 --legend=full >"$TMP/full2.xml" 2>/dev/null
if cmp -s "$TMP/full.xml" "$TMP/full2.xml"; then ok "F  two runs, identical bytes"; else no "F  --hotspots output differs between two runs"; fi

# ── G: the outcome label ──────────────────────────────────────────────────────────────────────────────────────────
L="$TMP/lab"; mkdir -p "$L"; R="$L"
g init -q
cat >"$L/m.py" <<'EOF'
def foo(x):
    return x


def bar(x):
    return x


def baz(x):
    return x


def qux(x):
    return x
EOF
commit_at 1 "init"
sed -i.bak 's/^def qux(x):$/def qux(x):\n    x = x + 0/' "$L/m.py"; rm -f "$L/m.py.bak"; commit_at 2 "qux before T"
sed -i.bak 's/^def qux(x):$/def qux(x):\n    x = x + 1/' "$L/m.py"; rm -f "$L/m.py.bak"; commit_at 3 "qux again before T"
start="$( git -C "$L" rev-parse HEAD )"
edit(){ python3 - "$L/m.py" "$1" "$2" <<'EOF'
import sys
p, fn, tag = sys.argv[1:]
s = open( p ).read().replace( "def %s(x):\n" % fn, "def %s(x):\n    x = x  # %s\n" % ( fn, tag ), 1 )
open( p, "w" ).write( s )
EOF
}
edit foo 1; commit_at 5 "foo one"
edit foo 2; commit_at 8 "foo two (3 days later)"
edit bar 1; commit_at 9 "bar one"
edit baz 1; commit_at 10 "baz change"
git -C "$L" -c user.name=fixture -c user.email=f@example.invalid revert --no-edit HEAD >/dev/null 2>&1
git -C "$L" -c user.name=fixture -c user.email=f@example.invalid commit -q --amend --no-edit --date="2026-06-11T12:00:00Z" >/dev/null 2>&1
GIT_COMMITTER_DATE="2026-06-11T12:00:00Z" git -C "$L" -c user.name=fixture -c user.email=f@example.invalid commit -q --amend --no-edit >/dev/null 2>&1
edit bar 2; commit_at 30 "bar two (21 days later)"
edit qux 9; commit_at 12 "qux by a bot" "renovate[bot]"
until="$( date -u -j -f '%Y-%m-%dT%H:%M:%SZ' 2026-07-01T00:00:00Z +%s 2>/dev/null || date -u -d 2026-07-01T00:00:00Z +%s )"
python3 "$ROOT/bench/hotspots/outcome_label.py" --repo "$L" --start "$start" --until "$until" >"$TMP/label.json" 2>"$TMP/label.err" \
    || no "G  outcome_label.py failed: $( head -c 300 "$TMP/label.err" )"
python3 - "$TMP/label.json" <<'EOF' >"$TMP/g.txt"
import json, sys
d = json.load( open( sys.argv[1] ) )["symbols"]
def lab( fn ):
    hits = [ v for k, v in d.items() if k.endswith( "def %s(x):" % fn ) ]
    return ( hits[0]["retouch"], hits[0]["revert"], hits[0]["commits"] ) if hits else None
for fn in ( "foo", "bar", "baz", "qux" ):
    print( fn, lab( fn ) )
EOF
if grep -q "^foo (True, False, 2)$" "$TMP/g.txt"; then ok "G  foo: two commits 3 days apart -> retouch"; else no "G  foo: $( grep '^foo' "$TMP/g.txt" )"; fi
if grep -q "^bar (False, False, 2)$" "$TMP/g.txt"; then ok "G  bar: two commits 21 days apart -> not retouch (14-day horizon)"; else no "G  bar: $( grep '^bar' "$TMP/g.txt" )"; fi
if grep -q "^baz (True, True, 2)$" "$TMP/g.txt"; then ok "G  baz: changed then reverted the next day -> revert (and retouch)"; else no "G  baz: $( grep '^baz' "$TMP/g.txt" )"; fi
grep -q "^qux None$" "$TMP/g.txt" && ok "G  qux: two edits BEFORE the start commit and one bot commit after -> no label (future-only, bots left out)" \
    || no "G  qux leaked: $( grep '^qux' "$TMP/g.txt" )"

# ── H: the harness end to end on the first fixture ────────────────────────────────────────────────────────────────
R="$TMP/repo"
echo "# later" >>"$R/b.py"; commit_at 20 "b later"; echo "# later2" >>"$R/b.py"; commit_at 22 "b later again"
python3 "$ROOT/bench/hotspots/selfval.py" run --repo "$R" --ripwire "$BIN" --work "$TMP/sv" --out "$TMP/sv.json" \
    --cutoffs 1 --horizon-days 14 --step-days 14 >/dev/null 2>"$TMP/sv.err" || no "H  selfval.py run failed: $( tail -c 300 "$TMP/sv.err" )"
python3 - "$TMP/sv.json" <<'EOF' >"$TMP/h.txt"
import json, sys
d = json.load( open( sys.argv[1] ) )
c = d["cutoffs"][0]
worst = max( abs( float( got ) - want ) for got, want in c["rho_check"].values() if got is not None and want is not None )
print( "ARMS", sorted( c["arms"] ) == sorted( [ "score", "churn", "fn_loc", "ccx", "ccx_max", "over_bar" ] ), "RANKED", c["ranked"],
       "POS", c["positives"], "RHO", worst <= 0.006 )
EOF
grep -q "^ARMS True RANKED 4 POS 1 RHO True$" "$TMP/h.txt" && ok "H  harness: six arms over 4 ranked files, b.py labelled, binary rho = recomputed rho" \
    || no "H  harness result unexpected: $( cat "$TMP/h.txt" )"

[ "$fail" -eq 0 ] && { echo "hotspotsiblingcheck: PASS"; exit 0; }
echo "hotspotsiblingcheck: FAIL"; exit 1

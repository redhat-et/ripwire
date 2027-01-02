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
#   I  the harness's parts, one by one (PR #1072 review): label keys are the real paths for a path with ' b/', a tab or a
#      quote (git C-quotes those) and a hunk line that reads like a header cannot move them; the bot predicate is
#      isBotAuthor's (renovate / action@github.com without [bot] are bots, a name merely CONTAINING [bot] is not);
#      equal-size files share a size stratum; cutoffs are distinct and a step apart; --root . / ./src normalise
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
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" hotspotsiblingcheck   # a binary that cannot run fails every arm: stop before them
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

# ── I: the harness's parts on their own (no binary needed) ──────────────────────────────────────────────────────────
mkdir -p "$TMP/i"
python3 - "$ROOT/bench/hotspots" "$TMP/i" <<'EOF' >"$TMP/i.txt" 2>"$TMP/i.err"
# arm I: outcome_label.py / selfval.py unit checks. argv: BENCHDIR WORKDIR
import os, subprocess, sys
bench, work = sys.argv[1:3]
sys.path.insert( 0, bench )
import outcome_label, selfval
def say( tag, cond, detail="" ):
    print( "%s %s %s" % ( tag, "ok" if cond else "BAD", detail ) )
R = os.path.join( work, "ir" )
os.makedirs( R )
def g( *a, who=( "dev", "dev@example.invalid" ), when=None ):
    env = dict( os.environ, GIT_AUTHOR_NAME=who[0], GIT_AUTHOR_EMAIL=who[1], GIT_COMMITTER_NAME=who[0], GIT_COMMITTER_EMAIL=who[1] )
    if when:
        env.update( GIT_AUTHOR_DATE=when, GIT_COMMITTER_DATE=when )
    return subprocess.run( [ "git", "-C", R, "-c", "commit.gpgsign=false", *a ], check=True, capture_output=True, text=True, env=env ).stdout.strip()
def write( rel, text ):
    p = os.path.join( R, rel )
    os.makedirs( os.path.dirname( p ), exist_ok=True )
    open( p, "w" ).write( text )
def commit( day, msg, who=( "dev", "dev@example.invalid" ) ):
    g( "add", "-A" )
    g( "commit", "-q", "--allow-empty", "-m", msg, who=who, when="2026-06-%02dT12:00:00Z" % day )
g( "init", "-q" )
FN = "def f(x):\n    return x\n"
NAMES = [ "a b/test.py", "t\tab.py", "q\"uote.py", "gone.py", "dash.py", "bot1.py", "bot2.py", "fan.py" ]
for n in NAMES:
    write( n, FN )
write( "dash.py", "def f(x):\n    return x\n-- a/zz\n\n\ndef g(x):\n    return x\n" )
commit( 1, "init" )
start = g( "rev-parse", "HEAD" )
def touch( n, tag ):
    p = os.path.join( R, n ); s = open( p ).read()
    open( p, "w" ).write( s.replace( "def f(x):\n", "def f(x):\n    x = x  # %s\n" % tag, 1 ) )
# I1 paths: two touches 1 day apart on each; a deletion after a touch; a removed line that reads like '--- x'
for n in ( "a b/test.py", "t\tab.py", "q\"uote.py", "gone.py" ):
    touch( n, 1 )
commit( 3, "one" )
for n in ( "a b/test.py", "t\tab.py", "q\"uote.py" ):
    touch( n, 2 )
os.remove( os.path.join( R, "gone.py" ) )
write( "dash.py", "def f(x):\n    return x\n++ b/zz\n\n\ndef g(x):\n    return x + 1\n" )
commit( 4, "two" )
# I2 bots: two edits 1 day apart by a no-suffix automation account each; a human whose name merely CONTAINS [bot]
touch( "bot1.py", 1 ); commit( 5, "r1", who=( "renovate", "renovate@example.invalid" ) )
touch( "bot1.py", 2 ); commit( 6, "r2", who=( "renovate", "renovate@example.invalid" ) )
touch( "bot2.py", 1 ); commit( 5, "a1", who=( "GitHub Action", "action@github.com" ) )
touch( "bot2.py", 2 ); commit( 6, "a2", who=( "GitHub Action", "action@github.com" ) )
touch( "fan.py", 1 ); commit( 7, "h1", who=( "[bot] fan", "fan@example.invalid" ) )
touch( "fan.py", 2 ); commit( 8, "h2", who=( "[bot] fan", "fan@example.invalid" ) )
files = outcome_label.mine( R, start, "HEAD", 2000000000 )["files"]
want = { "a b/test.py", "t\tab.py", "q\"uote.py", "gone.py" }
say( "I1", want <= set( files ) and all( files[n]["positive"] for n in want - { "gone.py" } ),
     "paths %r" % sorted( files ) )
say( "I1dash", "dash.py" in files and files["dash.py"]["touched_syms"] == 2 and set( files ) <= want | { "dash.py", "fan.py" }, "keys %r" % sorted( files ) )
say( "I2", "bot1.py" not in files and "bot2.py" not in files and files.get( "fan.py", {} ).get( "positive" ) is True,
     "bot1=%r bot2=%r fan=%r" % ( files.get( "bot1.py" ), files.get( "bot2.py" ), files.get( "fan.py" ) ) )
# I3 stratified AUC: eight equal-size files, four positives first in score order: one tie group, pairs exist
st = selfval.stratified_auc( [ 8, 7, 6, 5, 4, 3, 2, 1 ], [ 1, 1, 1, 1, 0, 0, 0, 0 ], [ 10 ] * 8 )
say( "I3", st == 1.0, "tied stratified auc=%r" % st )
# no ties: the plain equal-count split is unchanged (n=10: strata of 2,3,2,3)
of = selfval.size_strata( list( range( 10 ) ) ) if hasattr( selfval, "size_strata" ) else None
say( "I3split", of == [ 0, 0, 1, 1, 1, 2, 2, 3, 3, 3 ], "untied strata %r" % of )
# I4 cutoffs: commits on Jan 1, Jun 1, Jul 1; horizon = step = 30 -> Jun 1 then Jan 1, once each
C = os.path.join( work, "ic" ); os.makedirs( C )
for when in ( "2026-01-01", "2026-06-01", "2026-07-01" ):
    e = dict( os.environ, GIT_AUTHOR_DATE=when + "T12:00:00Z", GIT_COMMITTER_DATE=when + "T12:00:00Z" )
    if when == "2026-01-01":
        subprocess.run( [ "git", "-C", C, "init", "-q" ], check=True )
    subprocess.run( [ "git", "-C", C, "-c", "user.name=d", "-c", "user.email=d@example.invalid", "-c", "commit.gpgsign=false",
                      "commit", "-q", "--allow-empty", "-m", when ], check=True, env=e )
cuts = selfval.cutoff_commits( C, "HEAD", 3, 30, 30 )
msgs = [ subprocess.run( [ "git", "-C", C, "log", "-1", "--format=%s", s ], capture_output=True, text=True ).stdout.strip() for s, _ in cuts ]
say( "I4", msgs == [ "2026-06-01", "2026-01-01" ], "cutoffs %r" % msgs )
# I5 --root normalisation: "." is the empty prefix; "./src", "src/" and "src" all name src/
rp = getattr( selfval, "root_prefix", None )
got = [ rp( r ) for r in ( "", ".", "./", "src", "./src", "src/" ) ] if callable( rp ) else None
say( "I5", got == [ "", "", "", "src/", "src/", "src/" ], "prefixes %r" % ( got, ) )
EOF
[ -s "$TMP/i.txt" ] || no "I  unit checks did not run: $( tail -c 300 "$TMP/i.err" )"
while read -r tag verdict detail; do
    if [ "$verdict" = ok ]; then ok "I  $tag"; else no "I  $tag: $detail"; fi
done <"$TMP/i.txt"
[ "$( grep -c ' ok ' "$TMP/i.txt" )" -eq 7 ] || no "I  expected 7 ok lines: $( tr '\n' ';' <"$TMP/i.txt" | head -c 400 )"

[ "$fail" -eq 0 ] && { echo "hotspotsiblingcheck: PASS"; exit 0; }
echo "hotspotsiblingcheck: FAIL"; exit 1

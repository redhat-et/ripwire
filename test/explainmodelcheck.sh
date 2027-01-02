#!/usr/bin/env bash
# explainmodelcheck.sh — the learned tables read back: --explain-model (src/explainmodel.h, src/learnedtrees.h) and --explain-rank
# (src/forstage2learn.h stage2ExplainXml; MCP explain_rank on for / explore / pack_task).
#
# --explain-model prints a compiled tree table whole; --explain-rank appends, before </ctx>, why each row the learned stage-2 pass scored
# sits where it does: its exact score, its place before and after, and its top-3 path-based (Saabas) feature credits. The score must be
# the one the pass sorted by, the credits must sum to it, and an answer without the flag must not move by a byte.
#
# ONE generated Python tree (packreordercheck's: 70 config functions sharing the task's words, and a filler module) where stage 2 fires.
# ARMS (all [G]: the surfaces are new, so every arm is red before them):
#   M1 bare --explain-model = --explain-model=stage2; well-formed; schema ripwire.explain_model/v1; answered beside a dir and other flags
#   M2 the dump reproduces the compiled table, bench/stage2/model_pooled_title.txt (the 31-column default since 2026-12-18): sha, counts, leaf shift, start, and every tree's nodes (feature, threshold BITS) and
#      leaves (exact integers) in preorder, parsed back from the XML
#   M3 every feature: names in order, splits = the table's node count per feature, unused="1" exactly when 0 (decl_def_elsewhere), a meaning
#   M4 --explain-model=ltr: well-formed, trees_schema names ripwire.ltr_trees/v1 (the runtime format; swap= names RIPWIRE_LTR_MODEL), 650 trees (the pooled first pass), 65 features, its sha; bogus and two different tables refuse with exit 1
#   M5 legend coverage: every attribute and element of either dump is defined in its own legend comment
#   R0 fixture precondition: --for on the task carries the stage 2 note
#   R1 --for --explain-rank: one <stage2_explain ran="1">, last before </ctx>; removing it gives the default answer byte for byte
#   R2 each listed row: s = q / 2^leaf_shift, and s = start + base + the top credits + rest (4-decimal rounding, tolerance 0.0004)
#   R3 q is what applyStage2 sorted by: the compiled table (model_pooled_title.txt) run in Python on the RIPWIRE_STAGE2_FEATURES dump of the same call gives
#      q for every listed row, the Python attribution gives the same top-3 features, to= is the order of the block, and rows= is the
#      dump's row count. R2/R3 run on the default listing and on --explain-rank=all.
#   R10 the default lists exactly the rows in the head (head_rows) before or after the pass — listed= of rows=, why= naming the cut
#       and --explain-rank=all — pinned on the fixture; =all lists exactly rows= rows and carries no why=
#   R11 a --for routed to a verb (CLI RT1, MCP routed for) still carries the block: ran="0" why="routed to --callers=…"
#   R4 determinism: two --explain-rank runs are byte-identical
#   R5 no learned pass: RIPWIRE_STAGE2=0, RIPWIRE_STAGE2_MODEL=hand, a short task and --no-route each give ran="0" with a why= and no row
#   R6 --pack-task --explain-rank: the block once, and removing it gives the default bundle
#   R7 MCP for / explore / pack_task with explain_rank="head": the block once (ran="1"); removed, the answer without the argument;
#      explain_rank="all" lists every scored row and names explain_rank="all" nowhere (no cut); a value outside head|all refuses
#   R8 refusals: --explain-rank without --for/--pack-task, with --format=candidates, and --explain-rank=bogus
#   R9 legend coverage of the block (ran=1 and ran=0): every attribute defined in its own comment, which no legend dialect strips
#   X1 xmllint well-formed (when xmllint exists)
#   B1 with RIPWIRE_EXPLAIN_BASE=<binary built before the surfaces>: default --for, --pack-task and MCP for are byte-identical (SKIP without)
#
# Usage:  bash test/explainmodelcheck.sh [BIN]   |   RIPWIRE_EXPLAIN_BASE=<old binary> bash test/explainmodelcheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_LTR RIPWIRE_STAGE2 RIPWIRE_STAGE2_MODEL RIPWIRE_STAGE2_FEATURES RIPWIRE_LTR_FEATURES
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
BASE="${RIPWIRE_EXPLAIN_BASE:-}"
MODEL="$ROOT/bench/stage2/model_pooled_title.txt"   # the compiled default (src/stage2model_gen.h); the 30-column refit and model.txt are opt-ins
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" explainmodelcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
[ -f "$MODEL" ] || { echo "no $MODEL"; exit 2; }
echo "explainmodelcheck: BIN=$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"

TASK='Parsing a widget config file with an empty section crashes the loader. When the config reader hits an empty section header the parser raises KeyError instead of skipping it, and the widget registry is left half populated. Expected: empty sections are ignored and the remaining widget values load normally. Steps: create a config with [widgets] and an empty [extra] section, then call the parser.'
FIX="$TMP/py"
python3 - "$FIX" <<'PY' || { echo "fixture generator failed"; exit 2; }
import os, sys
d = sys.argv[1]; os.makedirs( d, exist_ok = True )
words = [ "config", "section", "widget", "parser", "reader", "loader", "registry", "empty", "header", "values", "skip", "error" ]
s = ""
for i in range( 70 ):
    a, b, c = words[i % 12], words[( i * 5 + 3 ) % 12], words[( i * 7 + 1 ) % 12]
    s += "def %s_%s_%02d(path):\n    \"\"\"Handle the %s %s for %s.\"\"\"\n    return %s_%s_%02d(path) if path else None\n\n\n" % ( a, b, i, a, b, c, words[( i + 1 ) % 12], words[( i * 5 + 8 ) % 12], ( i + 1 ) % 70 )
open( os.path.join( d, "configparse.py" ), "w" ).write( s )
o = ""
for i in range( 30 ):
    o += "def helper_%02d(x):\n    return x\n\n\n" % i
open( os.path.join( d, "other.py" ), "w" ).write( o )
PY
printf '%s' "$TASK" >"$TMP/task.txt"
XL=0; command -v xmllint >/dev/null 2>&1 && XL=1
wf(){ [ "$XL" -eq 0 ] || xmllint --noout "$1" 2>/dev/null; }

# ---------------------------------------------------------------- the static dump
"$BIN" --explain-model >"$TMP/m.xml" 2>"$TMP/m.err"; rc=$?
"$BIN" --explain-model=stage2 >"$TMP/m2.xml" 2>/dev/null
"$BIN" "$FIX" --for=x --explain-model=stage2 --json >"$TMP/m3.xml" 2>/dev/null
if [ "$rc" = 0 ] && cmp -s "$TMP/m.xml" "$TMP/m2.xml" && cmp -s "$TMP/m.xml" "$TMP/m3.xml" && wf "$TMP/m.xml" \
   && grep -q '^<model schema="ripwire.explain_model/v1" table="stage2"' "$TMP/m.xml"; then
    ok "M1 bare --explain-model = =stage2, well-formed, schema ripwire.explain_model/v1, answered beside a dir and other flags"
else no "M1 rc=$rc, bare vs =stage2 vs beside flags: $( cmp -s "$TMP/m.xml" "$TMP/m2.xml" && echo same || echo differ )/$( cmp -s "$TMP/m.xml" "$TMP/m3.xml" && echo same || echo differ ): $( head -c 200 "$TMP/m.xml" ) $( head -c 200 "$TMP/m.err" )"; fi

python3 - "$TMP/m.xml" "$MODEL" >"$TMP/m.out" 2>&1 <<'PY'
import hashlib, re, struct, sys
import xml.etree.ElementTree as ET
doc, model = sys.argv[1], sys.argv[2]
raw = open( model, "rb" ).read()
lines = raw.decode( "ascii" ).split( "\n", 1 )
v = [ int( x ) for x in lines[1].split() ]
F, S, IF, IW, T, N, L = v[:7]
roots = v[7:7 + T]
at = 7 + T
feat, thr, left, right = [], [], [], []
for n in range( N ):
    feat.append( v[at] ); thr.append( v[at + 1] ); left.append( v[at + 2] ); right.append( v[at + 3] ); at += 4
leaves = v[at:]
r = ET.parse( doc ).getroot()
bad = []
def want( k, got, exp ):
    if str( got ) != str( exp ): bad.append( "%s=%r want %r" % ( k, got, exp ) )
want( "sha", r.get( "sha" ), hashlib.sha256( raw ).hexdigest()[:16] )
want( "trees_schema", r.get( "trees_schema" ), lines[0] )
want( "trees", r.get( "trees" ), T ); want( "nodes", r.get( "nodes" ), N ); want( "leaves", r.get( "leaves" ), L )
want( "features", r.get( "features" ), F ); want( "leaf_shift", r.get( "leaf_shift" ), S )
want( "init_weight", r.get( "init_weight" ), "%+.4f" % ( IW / 2.0 ** S ) )
names = [ f.get( "n" ) for f in r.find( "feats" ) ]
want( "init_feature", r.get( "init_feature" ), names[IF] if IF < len( names ) else "?" )
idx = { n: i for i, n in enumerate( names ) }
def ref( k, out ):
    while k >= 0:
        out.append( ( "if", feat[k], thr[k] ) ); ref( left[k], out ); k = right[k]
    out.append( ( "leaf", leaves[-1 - k] ) )
def fromxml( e, out ):
    if e.tag == "leaf":
        out.append( ( "leaf", int( e.get( "q" ) ) ) )
        if e.get( "v" ) != "%+.4f" % ( int( e.get( "q" ) ) / 2.0 ** S ): bad.append( "leaf v=%s q=%s" % ( e.get( "v" ), e.get( "q" ) ) )
        return
    kids = list( e )
    if e.tag != "if" or len( kids ) != 2 or kids[1].tag != "else" or len( list( kids[1] ) ) != 1:
        bad.append( "malformed node <%s> with %d children" % ( e.tag, len( kids ) ) ); return
    out.append( ( "if", idx.get( e.get( "f" ), -1 ), struct.unpack( "<I", struct.pack( "<f", float( e.get( "le" ) ) ) )[0] ) )
    fromxml( kids[0], out ); fromxml( list( kids[1] )[0], out )
ts = list( r.find( "trees" ) )
want( "tree elements", len( ts ), T )
diff = 0
for t, te in enumerate( ts ):
    a, b = [], []
    ref( roots[t], a )
    kids = list( te )
    if len( kids ) == 1: fromxml( kids[0], b )
    if a != b:
        diff += 1
        if diff <= 3: bad.append( "tree %d differs: %r vs %r" % ( t, a[:4], b[:4] ) )
splits = [ 0 ] * F
for f in feat: splits[f] += 1
fs = list( r.find( "feats" ) )
for i, f in enumerate( fs ):
    want( "f%d i" % i, f.get( "i" ), i )
    want( "f%d splits" % i, f.get( "splits" ), splits[i] if i < F else "?" )
    if ( f.get( "unused" ) == "1" ) != ( splits[i] == 0 ): bad.append( "f%d unused=%r with %d splits" % ( i, f.get( "unused" ), splits[i] ) )
    if not f.get( "m" ): bad.append( "f%d (%s) has no meaning" % ( i, f.get( "n" ) ) )
print( "M2", "ok" if not [ b for b in bad if not b.startswith( "f" ) ] else "bad", "; ".join( b for b in bad if not b.startswith( "f" ) )[:600] )
print( "M3", "ok" if not [ b for b in bad if b.startswith( "f" ) ] else "bad", "; ".join( b for b in bad if b.startswith( "f" ) )[:600],
       "unused:", ",".join( f.get( "n" ) for f in fs if f.get( "unused" ) == "1" ) )
PY
for arm in M2 M3; do
    line="$( grep "^$arm " "$TMP/m.out" )"
    case "$line" in
        "$arm ok"*) ok "$arm ${line#"$arm ok"}" ;;
        *) no "$arm ${line:-$( head -c 400 "$TMP/m.out" )}" ;;
    esac
done
if [ "$( grep -c '<f i="27" n="decl_def_elsewhere" m="[^"]*" splits="0" unused="1"/>' "$TMP/m.xml" )" = 1 ]; then
    ok "M3b decl_def_elsewhere is labelled unused"
else
    no "M3b decl_def_elsewhere is not labelled unused"
fi

"$BIN" --explain-model=ltr >"$TMP/l.xml" 2>/dev/null; lrc=$?
"$BIN" --explain-model=bogus >/dev/null 2>"$TMP/bog.err"; brc=$?
"$BIN" --explain-model=ltr --explain-model=stage2 >/dev/null 2>&1; drc=$?
"$BIN" --explain-model=ltr --explain-model=ltr >"$TMP/l2.xml" 2>/dev/null; src=$?
LSHA="$( grep -o 'kLtrModelDigest = "[0-9a-f]*"' "$ROOT/src/ltrmodel_gen.h" | grep -o '[0-9a-f]\{16\}' )"
if [ "$lrc" = 0 ] && wf "$TMP/l.xml" && grep -q '^<model schema="ripwire.explain_model/v1" table="ltr" trees_schema="ripwire.ltr_trees/v1" sha="'"$LSHA"'" trees="650" [^>]* features="65"' "$TMP/l.xml" \
   && [ "$brc" = 1 ] && grep -q "stage2" "$TMP/bog.err" && [ "$drc" = 1 ] && [ "$src" = 0 ] && cmp -s "$TMP/l.xml" "$TMP/l2.xml"; then
    ok "M4 =ltr well-formed (650 trees, 65 features, sha $LSHA); =bogus and two tables refuse (exit 1); the same table twice is one answer"
else no "M4 ltr rc=$lrc bogus rc=$brc two-tables rc=$drc same-twice rc=$src: $( head -c 300 "$TMP/l.xml" )"; fi

# legend coverage: every attribute name used in the document appears as `name=` in the legend comment, and every element as `name:` or `<name`
cover(){ python3 - "$1" <<'PY'
import re, sys
s = open( sys.argv[1], encoding = "utf-8" ).read()
miss = []
for block in re.finditer( r"<(model|stage2_explain)\b.*?</\1>", s, re.S ):
    b = block.group( 0 )
    leg = " ".join( re.findall( r"<!--(.*?)-->", b, re.S ) )
    body = re.sub( r"<!--.*?-->", "", b, flags = re.S )
    for a in sorted( set( re.findall( r' ([a-z_]+)="', body ) ) ):
        if not re.search( r"(^|[\s(;,])%s=" % re.escape( a ), leg ): miss.append( "%s: %s=" % ( block.group( 1 ), a ) )
    for e in sorted( set( re.findall( r"<([a-z_0-9]+)[ />]", body ) ) - { block.group( 1 ) } ):
        if not re.search( r"(^|[\s.;])%s:" % re.escape( e ), leg ) and not re.search( r"<%s\b|\b%s child" % ( e, e ), leg ):
            miss.append( "%s: <%s>" % ( block.group( 1 ), e ) )
print( "ok" if not miss else "missing " + " ".join( miss ) )
PY
}
c1="$( cover "$TMP/m.xml" )"; c2="$( cover "$TMP/l.xml" )"
if [ "$c1" = ok ] && [ "$c2" = ok ]; then
    ok "M5 every attribute and element of both dumps is defined in its own legend"
else
    no "M5 stage2: $c1 | ltr: $c2"
fi

# ---------------------------------------------------------------- the per-query read-back
forq(){ local b="$1"; shift; "$b" "$FIX" --for="$TASK" --no-cache "$@" 2>/dev/null; }
forq "$BIN" >"$TMP/for.xml"
if grep -qE '\[stage 2: [^]]*\(RIPWIRE_STAGE2=0 turns it off\)\]' "$TMP/for.xml"; then
    ok "R0 --for on the task: stage 2 fires"
else
    no "R0 fixture precondition: no stage 2 note on --for"
fi

forq "$BIN" --explain-rank >"$TMP/fx.xml"
forq "$BIN" --explain-rank >"$TMP/fx2.xml"
RIPWIRE_STAGE2_FEATURES="$TMP/feat.tsv" "$BIN" "$FIX" --for="$TASK" --no-cache --explain-rank >"$TMP/fx3.xml" 2>/dev/null
RIPWIRE_STAGE2_FEATURES="$TMP/featall.tsv" "$BIN" "$FIX" --for="$TASK" --no-cache --explain-rank=all >"$TMP/fxall.xml" 2>/dev/null
python3 - "$TMP/for.xml" "$TMP/fx.xml" >"$TMP/r1.out" <<'PY'
import re, sys
d, x = open( sys.argv[1], encoding = "utf-8" ).read(), open( sys.argv[2], encoding = "utf-8" ).read()
m = list( re.finditer( r'<stage2_explain [^>]*>.*?</stage2_explain>', x, re.S ) )
if len( m ) != 1: print( "bad blocks=%d" % len( m ) ); sys.exit()
b = m[0].group( 0 )
print( "ok" if 'ran="1"' in b.split( ">", 1 )[0] and x.endswith( b + "</ctx>" ) and x.replace( b, "", 1 ) == d
       else "bad ran1=%s last=%s stripped-equal=%s" % ( 'ran="1"' in b[:200], x.endswith( b + "</ctx>" ), x.replace( b, "", 1 ) == d ) )
PY
r1="$( cat "$TMP/r1.out" )"
if [ "$r1" = ok ]; then
    ok "R1 --for --explain-rank: one ran=\"1\" block, last before </ctx>; removed, the default answer byte for byte"
else
    no "R1 $r1"
fi
if cmp -s "$TMP/fx.xml" "$TMP/fx2.xml" && cmp -s "$TMP/fx.xml" "$TMP/fx3.xml"; then
    ok "R4 --explain-rank is deterministic (three runs, one with the feature dump armed)"
else
    no "R4 two --explain-rank runs differ"
fi

cat >"$TMP/r23.py" <<'PY'
import re, sys
import xml.etree.ElementTree as ET
x, tsv, model, label = sys.argv[1:5]
s = open( x, encoding = "utf-8" ).read()
b = re.search( r'<stage2_explain [^>]*>.*?</stage2_explain>', s, re.S ).group( 0 )
e = ET.fromstring( b )
S = int( e.get( "leaf_shift" ) ); base = float( e.get( "base" ) )
rows = e.findall( "r" )
r2, r3 = [], []
if e.get( "listed" ) != str( len( rows ) ): r2.append( "listed=%s but %d <r>" % ( e.get( "listed" ), len( rows ) ) )
for r in rows:
    sv, q = float( r.get( "s" ) ), int( r.get( "q" ) )
    if abs( q / 2.0 ** S - sv ) > 0.00005 + 1e-12: r2.append( "%s: s=%s vs q=%d" % ( r.get( "n" ), r.get( "s" ), q ) )
    credits = [ float( t.rsplit( ":", 1 )[1] ) for t in r.get( "top" ).split() ] if r.get( "top" ) else []
    tot = float( r.get( "start", "0" ) ) + base + sum( credits ) + float( r.get( "rest" ) )
    if abs( tot - sv ) > 0.0004: r2.append( "%s: start+base+top+rest=%.5f vs s=%s" % ( r.get( "n" ), tot, r.get( "s" ) ) )
    if len( credits ) > 3: r2.append( "%s: %d top credits" % ( r.get( "n" ), len( credits ) ) )
tos = [ int( r.get( "to" ) ) for r in rows ]
if tos != sorted( tos ) or len( set( tos ) ) != len( tos ): r3.append( "to= is not the block order: %r" % tos[:12] )
froms = [ int( r.get( "from" ) ) for r in rows ]
if len( set( froms ) ) != len( froms ): r3.append( "from= repeats" )
# the table in Python on the feature rows the same call dumped
raw = open( model ).read().split( "\n", 1 )
v = [ int( t ) for t in raw[1].split() ]
F, MS, IF, IW, T, N, L = v[:7]
roots = v[7:7 + T]; at = 7 + T
feat, thr, left, right = [], [], [], []
for n in range( N ):
    feat.append( v[at] ); thr.append( v[at + 1] ); left.append( v[at + 2] ); right.append( v[at + 3] ); at += 4
leaves = v[at:]
import struct
thf = [ struct.unpack( "<f", struct.pack( "<I", t ) )[0] for t in thr ]
def tdiv( a, b ): return -( -a // b ) if a < 0 else a // b
ssum, cnt = [ None ] * N, [ None ] * N
def agg( k ):
    if k < 0: return leaves[-1 - k], 1
    if ssum[k] is None:
        a, b = agg( left[k] ), agg( right[k] ); ssum[k], cnt[k] = a[0] + b[0], a[1] + b[1]
    return ssum[k], cnt[k]
def mean( k ): s_, c_ = agg( k ); return s_ if k < 0 else tdiv( s_, c_ )
lines = [ l for l in open( tsv, encoding = "utf-8" ).read().split( "\n" ) if l and not l.startswith( "#" ) ]
hdr = lines[0].split( "\t" ); names = hdr[5:]
by = {}
for l in lines[1:]:
    c = l.split( "\t" ); f = [ struct.unpack( "<f", struct.pack( "<f", float( t ) ) )[0] for t in c[5:] ]
    score = int( round( f[IF] * IW ) ); credit = [ 0 ] * F
    for rt in roots:
        k = rt
        while k >= 0:
            nx = left[k] if f[feat[k]] <= thf[k] else right[k]
            credit[feat[k]] += mean( nx ) - mean( k ); k = nx
        score += leaves[-1 - k]
    order = sorted( [ i for i in range( F ) if credit[i] != 0 ], key = lambda i: ( -abs( credit[i] ), i ) )[:3]
    by[( c[1], c[2], c[4] )] = ( score, [ names[i] for i in order ] )
if str( len( by ) ) != e.get( "rows" ): r3.append( "feature dump has %d rows, rows=%s" % ( len( by ), e.get( "rows" ) ) )
for r in rows:
    k = ( r.get( "p" ), r.get( "l" ), r.get( "n" ) )
    if k not in by: r3.append( "%r not in the feature dump" % ( k, ) ); continue
    if by[k][0] != int( r.get( "q" ) ): r3.append( "%s: Python score %d, q=%s" % ( k[2], by[k][0], r.get( "q" ) ) )
    got = [ t.split( "=", 1 )[0] for t in r.get( "top" ).split() ] if r.get( "top" ) else []
    if got != by[k][1]: r3.append( "%s: top %r vs Python %r" % ( k[2], got, by[k][1] ) )
print( "R2", "ok" if not r2 else "bad", "(%s) %s" % ( label, "; ".join( r2 )[:600] ), "listed=%d" % len( rows ) )
print( "R3", "ok" if not r3 else "bad", "(%s) %s" % ( label, "; ".join( r3 )[:600] ), "rows=%s" % e.get( "rows" ) )
PY
python3 "$TMP/r23.py" "$TMP/fx3.xml" "$TMP/feat.tsv" "$MODEL" default >"$TMP/r2.out" 2>&1
python3 "$TMP/r23.py" "$TMP/fxall.xml" "$TMP/featall.tsv" "$MODEL" all >>"$TMP/r2.out" 2>&1
for arm in R2 R3; do
    while IFS= read -r line; do   # process substitution, not a pipe: no's fail=1 must reach this shell
        case "$line" in
            "$arm ok"*) ok "$arm ${line#"$arm ok"}" ;;
            *) no "$line" ;;
        esac
    done < <( grep "^$arm " "$TMP/r2.out" )
    [ "$( grep -c "^$arm " "$TMP/r2.out" )" = 2 ] || no "$arm did not run on both listings: $( head -c 600 "$TMP/r2.out" )"
done

# R10: the default listing's rule, and the pin on this fixture (70 scored rows; the head before or after the pass). The pin is the compiled
# tables' on this fixture: 70/26/20 under model.json + model.txt; 70/22/17 under the pooled first pass + the stage-2 refit; 70/23/17 since
# 2026-12-18 under the pooled first pass + the 31-column refit (title_cover)
# (the rule checks above did not move; only which rows the pass lifts into the head did).
r10="$( python3 - "$TMP/fx3.xml" "$TMP/fxall.xml" <<'PY'
import re, sys
import xml.etree.ElementTree as ET
def blk( f ):
    return ET.fromstring( re.search( r'<stage2_explain [^>]*>.*?</stage2_explain>', open( f, encoding = "utf-8" ).read(), re.S ).group( 0 ) )
d, a = blk( sys.argv[1] ), blk( sys.argv[2] )
H = int( d.get( "head_rows" ) ); bad = []
want = [ ( r.get( "p" ), r.get( "l" ), r.get( "n" ) ) for r in a.findall( "r" ) if int( r.get( "from" ) ) <= H or int( r.get( "to" ) ) <= H ]
got = [ ( r.get( "p" ), r.get( "l" ), r.get( "n" ) ) for r in d.findall( "r" ) ]
if got != want: bad.append( "default lists %d rows, the head-before-or-after rule %d" % ( len( got ), len( want ) ) )
if d.get( "rows" ) != a.get( "rows" ): bad.append( "rows= differs: %s vs %s" % ( d.get( "rows" ), a.get( "rows" ) ) )
if a.get( "listed" ) != a.get( "rows" ) or len( a.findall( "r" ) ) != int( a.get( "rows" ) ) or a.get( "why" ) is not None:
    bad.append( "=all: listed=%s rows=%s <r>=%d why=%r" % ( a.get( "listed" ), a.get( "rows" ), len( a.findall( "r" ) ), a.get( "why" ) ) )
cut = int( d.get( "listed" ) ) < int( d.get( "rows" ) )
if cut != ( d.get( "why" ) is not None ) or ( cut and "--explain-rank=all" not in d.get( "why" ) ): bad.append( "why=%r with listed=%s rows=%s" % ( d.get( "why" ), d.get( "listed" ), d.get( "rows" ) ) )
if ( d.get( "rows" ), d.get( "listed" ), d.get( "moved" ) ) != ( "70", "23", "17" ): bad.append( "pin: rows=%s listed=%s moved=%s, want 70/23/17" % ( d.get( "rows" ), d.get( "listed" ), d.get( "moved" ) ) )
print( "ok" if not bad else "; ".join( bad ) )
PY
)"
if [ "$r10" = ok ]; then
    ok "R10 the default lists the head before or after the pass (23 of 70 here, why= names --explain-rank=all); =all lists all 70"
else
    no "R10 $r10"
fi

# R11: routed --for still says so
"$BIN" "$FIX" --for='who calls `helper_01`?' --no-cache --explain-rank >"$TMP/routed.xml" 2>/dev/null
"$BIN" "$FIX" --for='who calls `helper_01`?' --no-cache >"$TMP/routed0.xml" 2>/dev/null
r11=0
if grep -q '<route from="for" ' "$TMP/routed.xml" && grep -q '<stage2_explain schema="ripwire.explain_rank/v1" ran="0" why="routed to --callers=helper_01: no lens ranking ran' "$TMP/routed.xml"    && wf "$TMP/routed.xml" && [ "$( python3 -c "import re,sys; x=open(sys.argv[1]).read(); print(re.sub(r'<stage2_explain .*?</stage2_explain>','',x,flags=re.S)==open(sys.argv[2]).read())" "$TMP/routed.xml" "$TMP/routed0.xml" )" = True ]; then :
else r11=1; no "R11 CLI routed --for: $( grep -o '<stage2_explain[^>]*>' "$TMP/routed.xml" | head -1 ) route=$( grep -c '<route from' "$TMP/routed.xml" )"; fi
python3 - "$BIN" "$FIX" >"$TMP/r11.out" <<'PY'
import json, re, subprocess, sys
binp, fx = sys.argv[1:3]
def call( a ):
    req = json.dumps( { "jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": { "name": "for", "arguments": a } } )
    p = subprocess.run( [ binp, "--mcp" ], input = req + "\n", capture_output = True, text = True )
    for ln in p.stdout.splitlines():
        try: d = json.loads( ln )
        except Exception: continue
        if d.get( "id" ) == 1: return d
d = call( { "path": fx, "task": "who calls `helper_01`?", "explain_rank": "head" } )
t = d.get( "result", {} ).get( "content", [ {} ] )[0].get( "text", "" )
print( "ok" if '<route from="for" ' in t and 'ran="0" why="routed to --callers=helper_01: no lens ranking ran' in t else "bad: " + t[:300] )
PY
[ "$( cat "$TMP/r11.out" )" = ok ] || { r11=1; no "R11 MCP routed for: $( head -c 300 "$TMP/r11.out" )"; }
[ "$r11" = 0 ] && ok "R11 a --for routed to a verb (CLI and MCP) carries ran=\"0\" why=\"routed to --callers=helper_01: …\"; removed, the routed answer"

# R5: no learned pass — each way it can be off says so, with no row
r5=0
chk0(){ # FILE LABEL WHY-REGEX
    if [ "$( grep -c '<stage2_explain schema="ripwire.explain_rank/v1" ran="0" why="' "$1" )" = 1 ] && grep -qE "why=\"[^\"]*$3" "$1" \
       && ! grep -q '<stage2_explain[^>]*ran="1"' "$1" && ! grep -qE '</stage2_explain>.*</stage2_explain>' "$1" && wf "$1"; then :
    else r5=1; no "R5 $2: $( grep -o '<stage2_explain[^>]*>' "$1" | head -2 )"; fi
}
RIPWIRE_STAGE2=0 "$BIN" "$FIX" --for="$TASK" --no-cache --explain-rank >"$TMP/off.xml" 2>/dev/null; chk0 "$TMP/off.xml" "RIPWIRE_STAGE2=0" "RIPWIRE_STAGE2"
RIPWIRE_STAGE2_MODEL=hand "$BIN" "$FIX" --for="$TASK" --no-cache --explain-rank >"$TMP/hand.xml" 2>/dev/null; chk0 "$TMP/hand.xml" "RIPWIRE_STAGE2_MODEL=hand" "hand blend"
"$BIN" "$FIX" --for="empty config section crashes the parser" --no-cache --explain-rank >"$TMP/short.xml" 2>/dev/null; chk0 "$TMP/short.xml" "a short task" "under 200 characters"
"$BIN" "$FIX" --for="$TASK" --no-route --no-cache --explain-rank >"$TMP/nr.xml" 2>/dev/null; chk0 "$TMP/nr.xml" "--no-route" "not routed"
[ "$r5" = 0 ] && ok "R5 RIPWIRE_STAGE2=0, the hand blend, a short task and --no-route each say ran=\"0\" with a why= and no row"

"$BIN" "$FIX" --pack-task="$TASK" --no-cache >"$TMP/pk.xml" 2>/dev/null
"$BIN" "$FIX" --pack-task="$TASK" --no-cache --explain-rank >"$TMP/pkx.xml" 2>/dev/null
r6="$( python3 - "$TMP/pk.xml" "$TMP/pkx.xml" <<'PY'
import re, sys
d, x = open( sys.argv[1], encoding = "utf-8" ).read(), open( sys.argv[2], encoding = "utf-8" ).read()
m = re.findall( r'<stage2_explain [^>]*ran="1".*?</stage2_explain>', x, re.S )
print( "ok" if len( m ) == 1 and x.replace( m[0], "", 1 ) == d else "bad blocks=%d stripped-equal=%s" % ( len( m ), len( m ) == 1 and x.replace( m[0], "", 1 ) == d ) )
PY
)"
if [ "$r6" = ok ] && wf "$TMP/pkx.xml"; then
    ok "R6 --pack-task --explain-rank: the block once; removed, the default bundle"
else
    no "R6 $r6"
fi

cat >"$TMP/mcp.py" <<'PY'
import json, os, re, subprocess, sys
binp, corpus, taskf = sys.argv[1:4]
task = open( taskf, encoding = "utf-8" ).read()
calls = []
for t in ( "for", "explore", "pack_task" ):
    calls.append( ( t, False ) ); calls.append( ( t, "head" ) ); calls.append( ( t, "all" ) )
by = {}
for n, ( t, x ) in enumerate( calls, 1 ):   # one server per call: each answer is its session's first, so the two legends compare
    a = { "path": corpus, "task": task }
    if x: a["explain_rank"] = x
    req = json.dumps( { "jsonrpc": "2.0", "id": n, "method": "tools/call", "params": { "name": t, "arguments": a } } )
    p = subprocess.run( [ binp, "--mcp" ], input = req + "\n", capture_output = True, text = True )
    for ln in p.stdout.splitlines():
        try: d = json.loads( ln )
        except Exception: continue
        c = d.get( "result", {} ).get( "content" )
        if c and d.get( "id" ) == n: by[n] = c[0].get( "text", "" )
bad = []
for n, ( t, x ) in enumerate( calls, 1 ):
    if not x: continue
    plain, ex = by.get( n - ( 1 if x == "head" else 2 ), "" ), by.get( n, "" )
    m = re.findall( r'<stage2_explain [^>]*ran="1".*?</stage2_explain>', ex, re.S )
    if len( m ) != 1: bad.append( "%s %s: %d blocks" % ( t, x, len( m ) ) ); continue
    root = m[0].split( ">", 1 )[0]
    rows, listed = re.search( r' rows="(\d+)"', root ).group( 1 ), re.search( r' listed="(\d+)"', root ).group( 1 )
    if x == "all" and ( listed != rows or " why=" in root ): bad.append( "%s all: listed=%s rows=%s" % ( t, listed, rows ) )
    if x == "head" and int( listed ) < int( rows ) and 'explain_rank=&quot;all&quot;' not in root: bad.append( "%s head: the cut does not name explain_rank=\"all\"" % t )
    if ex.replace( m[0], "", 1 ) != plain:
        bad.append( "%s: removing the block does not give the answer without explain_rank" % t )
    if not ex.endswith( m[0] + "</ctx>" ): bad.append( "%s: block is not last before </ctx>" % t )
req = json.dumps( { "jsonrpc": "2.0", "id": 9, "method": "tools/call", "params": { "name": "for", "arguments": { "path": corpus, "task": task, "explain_rank": "every" } } } )
p = subprocess.run( [ binp, "--mcp" ], input = req + "\n", capture_output = True, text = True )
if '"error"' not in p.stdout or "explain_rank" not in p.stdout: bad.append( "explain_rank=\"every\" is not refused: " + p.stdout[:200] )
print( "ok" if not bad else "; ".join( bad ) )   # after the refusal check, so a value accepted outside head|all fails R7
if len( sys.argv ) > 4: open( sys.argv[4], "w", encoding = "utf-8" ).write( by.get( 2, "" ) )
PY
r7="$( python3 "$TMP/mcp.py" "$BIN" "$FIX" "$TMP/task.txt" "$TMP/mcpfor.xml" )"
if [ "$r7" = ok ]; then
    ok "R7 MCP for / explore / pack_task with explain_rank=head|all: the block once, last before </ctx>; removed, the plain answer; all lists every row; a value outside head|all refuses"
else
    no "R7 $r7"
fi

"$BIN" "$FIX" --explain-rank >/dev/null 2>"$TMP/e1"; e1=$?
"$BIN" "$FIX" --for="$TASK" --format=candidates --explain-rank >/dev/null 2>"$TMP/e2"; e2=$?
"$BIN" "$FIX" --for="$TASK" --explain-rank=bogus >/dev/null 2>"$TMP/e3"; e3=$?
[ "$e1" != 0 ] && grep -q -- "--explain-rank" "$TMP/e1" && [ "$e2" != 0 ] && grep -q -- "--explain-rank" "$TMP/e2" && [ "$e3" != 0 ] && grep -q -- "--explain-rank=" "$TMP/e3" \
    && ok "R8 --explain-rank alone, with --format=candidates, and =bogus refuse, naming the flag" \
    || no "R8 alone rc=$e1 ($( head -c 120 "$TMP/e1" )) candidates rc=$e2 ($( head -c 120 "$TMP/e2" )) bogus rc=$e3 ($( head -c 120 "$TMP/e3" ))"

c3="$( cover "$TMP/fx.xml" )"; c4="$( cover "$TMP/off.xml" )"
forq "$BIN" --explain-rank --legend=full >"$TMP/fxfull.xml"; forq "$BIN" --explain-rank --legend=compact >"$TMP/fxcomp.xml"
if [ "$c3" = ok ] && [ "$c4" = ok ] && grep -q '<!-- stage2_explain: ' "$TMP/fxfull.xml" && grep -q '<!-- stage2_explain: ' "$TMP/fxcomp.xml" \
   && grep -q '<!-- stage2_explain: ' "$TMP/mcpfor.xml"; then
    ok "R9 the block defines every attribute it carries (ran=1 and ran=0), and its comment survives --legend=full|compact and MCP"
else no "R9 ran=1: $c3 | ran=0: $c4 | full/compact/mcp comment: $( grep -c 'stage2_explain: ' "$TMP/fxfull.xml" )/$( grep -c 'stage2_explain: ' "$TMP/fxcomp.xml" )/$( grep -c 'stage2_explain: ' "$TMP/mcpfor.xml" )"; fi

if [ "$XL" = 1 ]; then
    x1=0; for f in m.xml l.xml fx.xml off.xml pkx.xml fxfull.xml fxcomp.xml mcpfor.xml; do xmllint --noout "$TMP/$f" 2>/dev/null || { x1=1; no "X1 $f is not well-formed"; }; done
    [ "$x1" = 0 ] && ok "X1 every answer here is well-formed XML"
else echo "  SKIP  X1 (no xmllint)"; fi

if [ -n "$BASE" ] && [ -x "$BASE" ]; then
    forq "$BASE" >"$TMP/b_for.xml"; "$BASE" "$FIX" --pack-task="$TASK" --no-cache >"$TMP/b_pk.xml" 2>/dev/null
    b1=0
    cmp -s "$TMP/for.xml" "$TMP/b_for.xml" || { b1=1; no "B1 default --for differs from the base binary"; }
    cmp -s "$TMP/pk.xml" "$TMP/b_pk.xml" || { b1=1; no "B1 default --pack-task differs from the base binary"; }
    [ "$b1" = 0 ] && ok "B1 default --for and --pack-task are byte-identical to the base binary"
else echo "  SKIP  B1 (set RIPWIRE_EXPLAIN_BASE=<binary built before the surfaces>)"; fi

[ "$fail" = 0 ] && { echo "explainmodelcheck: PASS"; exit 0; }
echo "explainmodelcheck: FAIL"; exit 1

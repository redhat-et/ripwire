#!/usr/bin/env bash
# forltrrerankcheck.sh — LTR-RERANK (src/forltrrerank.h): the learned tree table (src/ltrmodel_gen.h, generated from bench/ltr/model.json)
# reorders the ranked head of an issue-sized routed --for task. ON by default; RIPWIRE_LTR=0 turns it off.
#
# ONE generated Python tree: a config module of 70 functions whose names and docs share the task's words to different degrees (so the
# head is full and the model has something to reorder) and a filler module. ARMS
#   (g)  the table is the committed model: bench/ltr/gen_header.py on bench/ltr/model.json reproduces src/ltrmodel_gen.h byte for byte
#   (s)  a short task (under 200 bytes) is untouched: candidates and the bundle are byte-identical with RIPWIRE_LTR=0 and without
#   (p)  PARITY (no train/serve skew): python recomputes the ensemble from model.json in the same fixed point on the feature rows the
#        LTR-FEATURE-DUMP writes for the un-reranked order (RIPWIRE_LTR=0), orders the head by (prediction desc, old rank asc), and that
#        is the default run's head, row for row
#   (k)  the head moves only among itself: the rows past it keep their order, and the head holds the same rows as with RIPWIRE_LTR=0;
#        the arm FAILs when nothing moved (the fixture must exercise the table)
#   (n)  the bundle says so: the default --for answer on the long task carries the "learned rerank" note; RIPWIRE_LTR=0 does not
#   (d)  determinism: two default runs are byte-identical
#   (t)  a TIE across the head boundary (70 identical definitions, one score): the reranker fires and the top 50 hold the same rows as
#        with RIPWIRE_LTR=0 — lowering tied head scores to keep the new order strict must not let tied rows past the head in
#        (PR #1042 review)
#   (v)  VALIDATE: a malformed RIPWIRE_LTR (`off`) says so on stderr and turns the reranker off: the answer is byte-identical to
#        RIPWIRE_LTR=0 on a task where the default reranks (PR #1042 review)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "forltrrerankcheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
unset RIPWIRE_LTR RIPWIRE_LTR_FEATURES RIPWIRE_ROW_FEATURES
SHORT='how does parse widget config work'
LONG='Parsing a widget config file with an empty section crashes the loader. When the config reader hits an empty section header the parser raises KeyError instead of skipping it, and the widget registry is left half populated. Expected: empty sections are ignored and the remaining widget values load normally. Steps: create a config with [widgets] and an empty [extra] section, then call the parser.'
[ "${#LONG}" -ge 200 ] || { echo "fixture task too short"; exit 2; }

python3 - "$TMP/py" <<'PY' || { echo "fixture generator failed"; exit 2; }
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

run(){ # run <outprefix> <ltr-value-or-UNSET> args...
    local pre="$1" val="$2"; shift 2
    if [ "$val" = UNSET ]; then ( cd "$TMP" && env -u RIPWIRE_LTR "$BIN" "$@" >"$pre.out" 2>"$pre.err"; echo $? >"$pre.rc" )
    else ( cd "$TMP" && RIPWIRE_LTR="$val" "$BIN" "$@" >"$pre.out" 2>"$pre.err"; echo $? >"$pre.rc" ); fi
    [ "$( cat "$pre.rc" )" = 0 ] || no "ripwire exited $( cat "$pre.rc" ) (RIPWIRE_LTR=$val): $*"
}
same(){ cmp -s "$1.out" "$2.out" && cmp -s "$1.err" "$2.err" && cmp -s "$1.rc" "$2.rc"; }

# (g) the table is the committed model
if python3 "$ROOT/bench/ltr/gen_header.py" "$ROOT/bench/ltr/model.json" "$TMP/gen.h" >/dev/null 2>&1 && cmp -s "$TMP/gen.h" "$ROOT/src/ltrmodel_gen.h"
    then ok "(g) src/ltrmodel_gen.h = gen_header.py(bench/ltr/model.json)"; else no "(g) src/ltrmodel_gen.h is not the committed model's table"; fi

# (s) short tasks untouched
n=0
for args in "--format=candidates --top-k=200" ""; do
    n=$(( n + 1 ))
    run "$TMP/s$n.a" UNSET "$TMP/py" --for="$SHORT" $args --no-cache
    run "$TMP/s$n.b" 0 "$TMP/py" --for="$SHORT" $args --no-cache
    same "$TMP/s$n.a" "$TMP/s$n.b" && [ -s "$TMP/s$n.a.out" ] && ok "(s$n) a short task is byte-identical with RIPWIRE_LTR=0 ($( [ -n "$args" ] && echo candidates || echo bundle ))" \
        || no "(s$n) a short task moved"
done

# (p) parity and (k) head-only movement
mkdir -p "$TMP/dump/"
( cd "$TMP" && RIPWIRE_LTR=0 RIPWIRE_LTR_FEATURES="$TMP/dump/" "$BIN" "$TMP/py" --for="$LONG" --format=candidates --top-k=200 --no-cache >"$TMP/off.xml" 2>/dev/null )
run "$TMP/on" UNSET "$TMP/py" --for="$LONG" --format=candidates --top-k=200 --no-cache
python3 - "$ROOT/bench/ltr/model.json" "$TMP/dump" "$TMP/off.xml" "$TMP/on.out" <<'PY' > "$TMP/pk.txt" 2>&1
import glob, json, math, struct, sys, xml.etree.ElementTree as ET
m = json.load( open( sys.argv[1] ) ); SHIFT = 20
f = glob.glob( sys.argv[2] + "/*.tsv" ); assert len( f ) == 1, f
L = open( f[0] ).read().split( "\n" )[1:-1]; cols = L[0].split( "\t" ); fi = cols.index( "gen" ) + 1
assert cols[fi:] == m["feature_names"], "dump columns are not the model's features"
R = m["params"]["R"]
def f32( v ): return struct.unpack( "<f", struct.pack( "<f", v ) )[0]
def pred( x ):
    p = m["params"]   # the start value: C++ std::llround (half away from zero) of a double product; the leaves: gen_header.py's round()
    v = x[p["init_feature"]] * round( p["init_weight"] * ( 1 << SHIFT ) ) if p["init_feature"] is not None else 0.0
    s = int( math.copysign( math.floor( abs( v ) + 0.5 ), v ) )
    for t in m["trees"]:
        if not t["feature"]: s += round( t["leaf"][0] * ( 1 << SHIFT ) ); continue
        k = 0
        while True:
            c = t["left"][k] if x[t["feature"][k]] <= f32( t["threshold"][k] ) else t["right"][k]
            if c < 0: s += round( t["leaf"][-1 - c] * ( 1 << SHIFT ) ); break
            k = c
    return s
head = []
for row in L[1:]:
    c = row.split( "\t" )
    if int( c[cols.index( "gen" )] ) & 1 and int( c[cols.index( "rank" )] ) <= R:
        head.append( ( int( c[cols.index( "rank" )] ), c[cols.index( "name" )], c[cols.index( "path" )], [ f32( float( v ) ) for v in c[fi:] ] ) )
head.sort()
P = [ pred( h[3] ) for h in head ]
want = [ ( head[i][1], head[i][2] ) for i in sorted( range( len( head ) ), key=lambda i: ( -P[i], head[i][0] ) ) ]
def rows( p ): return [ ( c.get( "n" ), c.get( "p" ) ) for c in ET.fromstring( open( p ).read().split( "-->", 1 )[1] ).findall( "cand" ) ]
off, on = rows( sys.argv[3] ), rows( sys.argv[4] )
n = len( head )
print( "HEAD", n, "MOVED", sum( 1 for a, b in zip( off[:n], on[:n] ) if a != b ) )
print( "PARITY", "ok" if on[:n] == want else "BAD %s vs %s" % ( on[:n][:5], want[:5] ) )
print( "SAMESET", "ok" if sorted( off[:n] ) == sorted( on[:n] ) else "BAD" )
print( "TAIL", "ok" if off[n:] == on[n:] else "BAD" )
PY
if grep -q "^PARITY ok" "$TMP/pk.txt"; then ok "(p) C++ head order = python's fixed-point ensemble on the dumped features ($( grep HEAD "$TMP/pk.txt" ))"
else no "(p) parity"; cat "$TMP/pk.txt"; fi
moved=$( awk '/^HEAD/{print $4}' "$TMP/pk.txt" )
if grep -q "^SAMESET ok" "$TMP/pk.txt" && grep -q "^TAIL ok" "$TMP/pk.txt" && [ "${moved:-0}" -gt 0 ]; then ok "(k) the head moved only among itself ($moved rows moved; the tail kept its order)"
else no "(k) head-only movement (moved=${moved:-?})"; cat "$TMP/pk.txt"; fi

# (n) the bundle note
run "$TMP/n.a" UNSET "$TMP/py" --for="$LONG" --no-cache
run "$TMP/n.b" 0 "$TMP/py" --for="$LONG" --no-cache
if grep -q "learned rerank" "$TMP/n.a.out" && ! grep -q "learned rerank" "$TMP/n.b.out"; then ok "(n) the bundle discloses the rerank; RIPWIRE_LTR=0 does not"
else no "(n) bundle note missing or present when off"; fi

# (d) determinism
run "$TMP/d" UNSET "$TMP/py" --for="$LONG" --format=candidates --top-k=200 --no-cache
if same "$TMP/d" "$TMP/on"; then ok "(d) two default runs are byte-identical"; else no "(d) nondeterministic"; fi

# (t) a tie across the head boundary keeps the head's membership
TFX="$TMP/tie"; mkdir -p "$TFX/pkg"
for i in $( seq -w 0 69 ); do printf 'def parse_config(path):\n    """Parse the config file at path."""\n    return path\n' > "$TFX/pkg/mod_$i.py"; done
TT="The parse_config helper fails to parse the config file when the path contains spaces; every call to parse_config returns the raw path instead of the parsed config values, so the loader keeps the unparsed config and later steps crash reading keys from it."
tset(){ "$BIN" "$TFX" --no-cache --for="$TT" --format=candidates --top-k=50 2>/dev/null | grep -o ' p="[^"]*"' | sort; }
tOff="$( RIPWIRE_LTR=0 tset )"; tOn="$( unset RIPWIRE_LTR; tset )"
tFired="$( unset RIPWIRE_LTR; "$BIN" "$TFX" --no-cache --for="$TT" 2>/dev/null | grep -c '\[learned rerank: ' )"
tTied="$( RIPWIRE_LTR=0 "$BIN" "$TFX" --no-cache --for="$TT" --format=candidates --top-k=51 2>/dev/null | grep -o '<cand r="\(1\|50\|51\)" s="[^"]*"' | sed 's/.* s=//' | sort -u | wc -l | tr -d ' ' )"
if [ "$tTied" != 1 ] || [ "$tFired" -lt 1 ]; then no "(t) fixture precondition: ranks 1, 50 and 51 tie ($tTied distinct scores, want 1) and the reranker fires ($tFired)"
elif [ "$( printf '%s\n' "$tOn" | grep -c . )" = 50 ] && [ "$tOn" = "$tOff" ]; then ok "(t) a tie across the head boundary: the reranked top 50 are the same rows as with RIPWIRE_LTR=0"
else no "(t) tied rows past the head entered it: $( comm -13 <( printf '%s\n' "$tOff" ) <( printf '%s\n' "$tOn" ) | wc -l | tr -d ' ' ) of the top 50 are new"; fi

# (v) a malformed value is reported and means off
vZero="$( RIPWIRE_LTR=0 "$BIN" "$TFX" --no-cache --for="$TT" --format=candidates --top-k=50 2>/dev/null )"
vOff="$( RIPWIRE_LTR=off "$BIN" "$TFX" --no-cache --for="$TT" --format=candidates --top-k=50 2>"$TMP/v.err" )"
vDef="$( unset RIPWIRE_LTR; "$BIN" "$TFX" --no-cache --for="$TT" --format=candidates --top-k=50 2>/dev/null )"
if [ "$vDef" = "$vZero" ]; then no "(v) precondition: the default run must rerank this task (it equals RIPWIRE_LTR=0)"
elif [ "$vOff" = "$vZero" ] && grep -q 'RIPWIRE_LTR is set but malformed' "$TMP/v.err"; then ok "(v) RIPWIRE_LTR=off: notice on stderr, answer identical to RIPWIRE_LTR=0"
else no "(v) RIPWIRE_LTR=off did not turn the reranker off with a notice"; fi

[ "$fail" = 0 ] && echo "forltrrerankcheck: PASS" || echo "forltrrerankcheck: FAIL"
exit "$fail"

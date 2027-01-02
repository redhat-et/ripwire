#!/usr/bin/env bash
# forltrfeaturescheck.sh — LTR-FEATURE-DUMP (src/forltrfeatures.h): RIPWIRE_LTR_FEATURES=<dir>/ makes `--for --format=candidates` write one
# TSV per call, <dir>/<fnv1a64(task) as 16 hex>.tsv, with the learned reranker's feature vector for a wide candidate set (the ranked head
# plus graph / file / class neighbours of the top rows). KEY = fnv1a64( TASK + NUL + the --cache= basename ); --no-cache here, so TASK + NUL.
# The answer itself never changes.
#
# ONE generated Python tree: a parse/check/reader trio (the lexical head), a callee with no query word (reached only by the graph), a
# class with members, and 40 filler helpers so some rows sit past a small --top-k. ARMS
#   (u)  byte identity: stdout, stderr and rc of --format=candidates are the same with the variable unset and set, on two tasks and at
#        --top-k=3 (the dump forces exhaustive scoring; the MaxScore-pruned top-k must not move)
#   (h)  schema: line 1 is `# ripwire.ltr_features/v2 columns=N features=F`, line 2 the N column names, every row N fields; the task
#        column reads the task; the file name is KEY in 16 lowercase hex digits (python recomputes it)
#   (r)  the rows with gen_ranked=1, ordered by their rank column, are the candidates answer's positive-score rows (same n= and p=,
#        r= = rank), all of them, at --top-k=200
#   (g)  wider generation: the graph-only callee (no query word, score 0) has a line with gen_callee=1 and gen_ranked=0
#   (m)  task mentions: the row a task names as code (`parse_widget_config()`, in widget.py) carries name_exact/name_code/stem_in_task
#   (d)  determinism: two runs write byte-identical files
#   (v)  VALIDATE: a value that is not an existing directory ending in '/' writes nothing, says so on stderr, stdout + rc unchanged
#   (p)  a posture the dump does not read (the plain --for bundle) writes nothing and the bundle is byte-identical
# Every negative arm counts what it saw and FAILs on zero.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "forltrfeaturescheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" forltrfeaturescheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
unset RIPWIRE_LTR_FEATURES RIPWIRE_LTR
TASK='how does parse widget config work'
TASK2='widget config check fails on empty values'

python3 - "$TMP/py" <<'PY' || { echo "fixture generator failed"; exit 2; }
import os, sys
d = sys.argv[1]; os.makedirs( d, exist_ok = True )
s = '''from blobutil import zzq_normalize_bytes


def parse_widget_config(path):
    """Parse the widget config file."""
    data = widget_config_reader(path)
    zzq_normalize_bytes(data)
    return widget_config_check(data)


def widget_config_reader(path):
    """Read the widget config bytes."""
    return path


def widget_config_check(data):
    """Check the widget config."""
    return data


class WidgetVault:
    """Holds parsed widget config values."""

    def widget_config_get(self, key):
        return key

    def vault_size(self):
        return 0
'''
open( os.path.join( d, "widget.py" ), "w" ).write( s )
open( os.path.join( d, "blobutil.py" ), "w" ).write( "def zzq_normalize_bytes(blob):\n    return blob\n" )
o = ""
for i in range( 40 ):
    o += "def helper_%02d(x):\n    \"\"\"Helper %d for config values.\"\"\"\n    return x\n\n\n" % ( i, i )
open( os.path.join( d, "other.py" ), "w" ).write( o )
PY

run(){ # run <outprefix> <env-value-or-UNSET> args...
    local pre="$1" val="$2"; shift 2
    if [ "$val" = UNSET ]; then
        ( cd "$TMP" && env -u RIPWIRE_LTR_FEATURES "$BIN" "$@" >"$pre.out" 2>"$pre.err"; echo $? >"$pre.rc" )
    else
        ( cd "$TMP" && RIPWIRE_LTR_FEATURES="$val" "$BIN" "$@" >"$pre.out" 2>"$pre.err"; echo $? >"$pre.rc" )
    fi
}
same(){ cmp -s "$1.out" "$2.out" && cmp -s "$1.err" "$2.err" && cmp -s "$1.rc" "$2.rc"; }
hashof(){ python3 -c 'import sys
h=0xcbf29ce484222325
for b in ( sys.argv[1] + "\0" ).encode(): h=((h^b)*0x100000001b3)&0xFFFFFFFFFFFFFFFF
print("%016x"%h)' "$1"; }

D="$TMP/dump/"; mkdir -p "$D"
# (u) byte identity, two tasks and a small top-k
n=0
for spec in "$TASK|200" "$TASK2|200" "$TASK|3"; do
    t="${spec%|*}"; k="${spec#*|}"; n=$(( n + 1 ))
    run "$TMP/u$n.a" UNSET "$TMP/py" --for="$t" --format=candidates --top-k="$k" --no-cache
    run "$TMP/u$n.b" "$D" "$TMP/py" --for="$t" --format=candidates --top-k="$k" --no-cache
    if same "$TMP/u$n.a" "$TMP/u$n.b" && [ "$(cat "$TMP/u$n.a.rc")" = 0 ]; then ok "(u$n) candidates answer byte-identical with the dump armed (top-k=$k)"
    else no "(u$n) the answer moved with the dump armed (top-k=$k)"; diff "$TMP/u$n.a.out" "$TMP/u$n.b.out" | head -5; fi
done

H="$( hashof "$TASK" )"; F="$D$H.tsv"
# (h) schema
if [ -s "$F" ]; then
    if python3 - "$F" "$TASK" <<'PY'
import sys
L = open( sys.argv[1] ).read().split( "\n" )
assert L[-1] == "", "file must end with a newline"
L = L[:-1]
import re
m = re.fullmatch( r"# ripwire\.ltr_features/v2 columns=(\d+) features=(\d+)", L[0] ); assert m, L[0]
n = int( m.group( 1 ) ); cols = L[1].split( "\t" ); assert len( cols ) == n, ( len( cols ), n )
assert len( L ) > 3, "no rows"
for row in L[2:]:
    f = row.split( "\t" ); assert len( f ) == n, ( len( f ), n, row[:80] )
    assert f[cols.index( "task" )] == sys.argv[2]
PY
    then ok "(h) schema header, column count on every row, task column"; else no "(h) schema"; fi
else no "(h) no dump file at $F (ls: $(ls "$D" | head -3))"; fi

# (r) the ranked rows are the answer's rows
if python3 - "$F" "$TMP/u1.a.out" <<'PY'
import sys, xml.etree.ElementTree as ET
L = open( sys.argv[1] ).read().split( "\n" )[1:-1]
cols = L[0].split( "\t" ); rows = [ dict( zip( cols, r.split( "\t" ) ) ) for r in L[1:] ]
ranked = sorted( ( r for r in rows if r["gen_ranked"] == "1" ), key=lambda r: int( r["rank"] ) )
ans = [ c for c in ET.fromstring( open( sys.argv[2] ).read().split( "-->", 1 )[1] ).findall( "cand" ) if float( c.get( "s" ) ) > 0 ]
assert ans, "empty answer"
assert len( ranked ) == len( ans ), ( len( ranked ), len( ans ) )   # the head is every positive-score row (fewer than kLtrRankedRows here)
assert len( ranked ) >= len( ans ), ( len( ranked ), len( ans ) )
for a, r in zip( ans, ranked ):
    assert ( a.get( "n" ), a.get( "p" ), a.get( "r" ) ) == ( r["name"], r["path"], r["rank"] ), ( a.attrib, r["name"], r["path"], r["rank"] )
PY
then ok "(r) gen_ranked rows by rank = the candidates answer's rows"; else no "(r) ranked rows disagree with the answer"; fi

# (g) wider generation reaches the callee in a file with no query word: with GRAPH PULL off it has no score (gen_ranked=0) and is still a
#     candidate through the call edge (gen_callee=1); (g2) with the default ranking it carries gen_callee=1 whatever its score
callee(){ awk -F'\t' -v want="$2" 'NR==2{for(i=1;i<=NF;i++)h[$i]=i} NR>2 && $h["name"]=="zzq_normalize_bytes" && $h["gen_callee"]=="1" && (want=="any" || $h["gen_ranked"]==want){n++} END{print n+0}' "$1"; }
DG="$TMP/dumpg/"; mkdir -p "$DG"
( cd "$TMP" && RIPWIRE_NO_GRAPH_PULL=1 RIPWIRE_LTR_FEATURES="$DG" "$BIN" "$TMP/py" --for="$TASK" --format=candidates --top-k=200 --no-cache >/dev/null 2>&1 )
c=$( callee "$DG$H.tsv" 0 )
if [ "$c" -ge 1 ]; then ok "(g) the zero-score callee is a generated candidate (gen_callee=1, gen_ranked=0)"; else no "(g) the zero-score callee is missing ($c lines)"; fi
c=$( callee "$F" any )
if [ "$c" -ge 1 ]; then ok "(g2) the callee carries gen_callee=1 in the default ranking"; else no "(g2) the callee has no gen_callee=1 line"; fi

# (m) task mentions: a task writing the identifier and the file name sets name_exact_in_task / name_code_in_task / stem_in_task on that
#     row, and a row the task does not name reads 0 on name_exact_in_task
TM='why does parse_widget_config() fail when widget.py reads empty bytes'
DM="$TMP/dumpm/"; mkdir -p "$DM"
( cd "$TMP" && RIPWIRE_LTR_FEATURES="$DM" "$BIN" "$TMP/py" --for="$TM" --format=candidates --top-k=200 --no-cache >/dev/null 2>&1 )
m=$( awk -F'\t' 'NR==2{for(i=1;i<=NF;i++)h[$i]=i}
    NR>2 && $h["name"]=="parse_widget_config" && $h["name_exact_in_task"]=="1" && $h["name_code_in_task"]=="1" && $h["stem_in_task"]=="1"{y++}
    NR>2 && $h["name"]=="widget_config_reader" && $h["name_exact_in_task"]=="0"{z++} END{print (y+0)*(z+0)}' "$DM$( hashof "$TM" ).tsv" )
if [ "$m" -ge 1 ]; then ok "(m) the named identifier and file set the mention features; an unnamed row reads 0"; else no "(m) mention features wrong"; fi

# (d) determinism
D2="$TMP/dump2/"; mkdir -p "$D2"
run "$TMP/d" "$D2" "$TMP/py" --for="$TASK" --format=candidates --top-k=200 --no-cache
if cmp -s "$F" "$D2$H.tsv"; then ok "(d) two runs write byte-identical dumps"; else no "(d) the dump differs between runs"; fi

# (v) VALIDATE: not a directory / no trailing slash / missing directory
nv=0
for bad in "$TMP/dump" "$TMP/nope/" ""; do
    run "$TMP/v" "$bad" "$TMP/py" --for="$TASK" --format=candidates --top-k=200 --no-cache
    if cmp -s "$TMP/v.out" "$TMP/u1.a.out" && cmp -s "$TMP/v.rc" "$TMP/u1.a.rc" && grep -q "RIPWIRE_LTR_FEATURES" "$TMP/v.err"; then nv=$(( nv + 1 )); else no "(v) bad value '$bad': answer moved or no notice"; fi
done
[ ! -e "$TMP/nope" ] || no "(v) the dump created a directory it was not given"
if [ "$nv" -eq 3 ]; then ok "(v) three unusable values: notice on stderr, nothing written, answer unchanged"; else no "(v) only $nv of 3 unusable values handled"; fi

# (p) the plain bundle posture is not read
D3="$TMP/dump3/"; mkdir -p "$D3"
run "$TMP/p.a" UNSET "$TMP/py" --for="$TASK" --no-cache
run "$TMP/p.b" "$D3" "$TMP/py" --for="$TASK" --no-cache
np=$( ls "$D3" | wc -l | tr -d ' ' )
if cmp -s "$TMP/p.a.out" "$TMP/p.b.out" && cmp -s "$TMP/p.a.rc" "$TMP/p.b.rc" && [ "$np" = 0 ] && [ -s "$TMP/p.a.out" ]; then ok "(p) the bundle posture writes no dump and is byte-identical"
else no "(p) bundle posture: files=$np"; fi

[ "$fail" = 0 ] && echo "forltrfeaturescheck: PASS" || echo "forltrfeaturescheck: FAIL"
exit "$fail"

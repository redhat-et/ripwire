#!/usr/bin/env bash
# dumpgraphcheck.sh — #477 slice 1: `--dump-graph [--role=import]`, the resolved file/import graph as one uncapped,
# versioned JSON document for tool consumers. The six arms the design asked for, written before the emitter existed:
#   (1) LOSSLESS: totals equal len(nodes)/len(edges), the edge set equals the fixture's ground truth, and the edge count
#       equals an independent recount from --deps (distinct written targets per file; includes= on a row --deps capped). The mutation control drops one
#       edge from the emitter (RIPWIRE_FAULT_DUMP_DROP_EDGE, compiled out under NDEBUG) and the same check must red.
#   (2) UNCAPPED: a file with 45 includes (past --deps' historic 40-row cap) appears with all 45 edges.
#   (3) NO FLOOR: the charge-buffer fault (RIPWIRE_FAULT_CHARGE_BUFFER) exits non-zero with nothing on stdout.
#   (4) SCHEMA PIN: the emitted key paths are the set committed below for schemaVersion; a new key without a bump reds.
#   (5) DETERMINISM: two runs byte-identical; the JSON parses with no duplicate keys; ids are crawl order.
#   (6) ALLOW-LIST: --dump-graph --json is served (same bytes), the walk's other payload verbs still refuse, --role
#       refuses call/all (naming slice 1), an unknown value, and use without --dump-graph.
# Plus: per-language fileEdges availability (go is "unmeasured", never zero edges), at= is the house stamp or null.
# And the review arms (PR #986): (R) a git-URL root dumps paths relative to the clone and stamps it, (W) a failed stdout
# write exits non-zero, (W2) the default posture never stages the dump in a capture file, (T) an unread tsconfig base is counted in omitted.tsconfigUnread, (U) a path that is not UTF-8
# refuses the dump instead of printing a rewritten path, (OC) an Objective-C .h dumps lang objc (CodeRabbit #1009 #19).
# Usage: test/dumpgraphcheck.sh [BIN]   (needs git and python3)
set -u
. "$( cd "$( dirname "$0" )" && pwd )/lib/clean-env.sh"
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
skip(){ printf '  SKIP  %s\n' "$*"; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" dumpgraphcheck   # a binary that cannot run fails every arm: stop before them

# ── the fixture: 51 files, 48 distinct directed import edges ───────────────────────────────────────────────
P="$TMP/p"; mkdir -p "$P/src"
printf '#include "b.h"\n#include "c.h"\n#include "b.h"\nint a() { return b() + c(); }\n' >"$P/src/a.cpp"   # b.h twice: ONE edge
printf '#pragma once\n#include "c.h"\nint b();\n' >"$P/src/b.h"
printf '#pragma once\nint c();\n' >"$P/src/c.h"
printf 'package main\n\nfunc main() {}\n' >"$P/src/m.go"                                                  # a no-file-edges language
printf 'name: ci\non: push\n' >"$P/src/cfg.yml"                                                       # a crawled DATA file: lang yaml, never "unknown"
: >"$P/src/wide.cpp"
for i in $( seq -w 0 44 ); do
    printf '#pragma once\nint h%s();\n' "$i" >"$P/src/h$i.h"
    printf '#include "h%s.h"\n' "$i" >>"$P/src/wide.cpp"
done
printf 'int wide() { return 0; }\n' >>"$P/src/wide.cpp"
( cd "$P" && git init -q && git add -A && git -c user.email=x@y -c user.name=x commit -qm fixture ) || { echo "git fixture failed"; exit 2; }

run(){ "$BIN" "$P" --no-cache "$@"; }
run --dump-graph >"$TMP/d1" 2>"$TMP/d1.err"; rc1=$?
run --dump-graph >"$TMP/d2" 2>/dev/null
run --dump-graph --json >"$TMP/dj" 2>"$TMP/dj.err"; rcj=$?
run --deps --limit=1000 >"$TMP/deps" 2>/dev/null

# The checker: ground truth + --deps recount + totals. Exit 0 when lossless; prints the first disagreement otherwise.
cat >"$TMP/check.py" <<'PY'
import json, re, sys
doc, deps = open( sys.argv[1] ).read(), open( sys.argv[2] ).read()
def nodupes( pairs ):
    keys = [ k for k, _ in pairs ]
    if len( keys ) != len( set( keys ) ):
        raise SystemExit( "duplicate key in " + repr( keys ) )
    return dict( pairs )
try:
    d = json.loads( doc, object_pairs_hook=nodupes )
except Exception as e:
    raise SystemExit( "not JSON: %s" % e )
nodes, edges, totals = d[ "nodes" ], d[ "edges" ], d[ "totals" ]
if totals[ "nodes" ] != len( nodes ) or totals[ "edges" ] != len( edges ):
    raise SystemExit( "totals %r vs %d nodes / %d edges" % ( totals, len( nodes ), len( edges ) ) )
path = { n[ "id" ]: n[ "path" ] for n in nodes }
got = { ( path[ e[ "from" ] ], path[ e[ "to" ] ] ) for e in edges }
if len( got ) != len( edges ):
    raise SystemExit( "an edge is listed twice" )
want = { ( "src/a.cpp", "src/b.h" ), ( "src/a.cpp", "src/c.h" ), ( "src/b.h", "src/c.h" ) }
want |= { ( "src/wide.cpp", "src/h%02d.h" % i ) for i in range( 45 ) }
if got != want:
    raise SystemExit( "edge set: missing %s, extra %s" % ( sorted( want - got )[ :3 ], sorted( got - want )[ :3 ] ) )
# --deps lists at most 40 inc t= rows per file and marks the rest with <!-- +more -->; such a row is counted by its
# includes= directive count instead (the fixture's capped file, src/wide.cpp, repeats no directive, so the two agree).
recount = 0
for inc, body in re.findall( r'<f p="[^"]*" includes="(\d+)"[^>]*>(.*?)</f>', deps ):
    recount += int( inc ) if "<!-- +more -->" in body else len( set( re.findall( r'<inc t="([^"]*)"', body ) ) )
if recount != len( edges ):
    raise SystemExit( "--deps recount %d vs %d edges" % ( recount, len( edges ) ) )
PY
chk(){ python3 -I "$TMP/check.py" "$1" "$TMP/deps"; }

# ── (1) lossless, with the mutation control ───────────────────────────────────────────────────────────────
if [ "$rc1" -ne 0 ]; then no "(1) --dump-graph exited $rc1: $( head -c 300 "$TMP/d1.err" )"
elif why="$( chk "$TMP/d1" 2>&1 )"; then ok "(1) lossless: totals = listed = ground truth = the --deps recount (48 edges, 51 nodes)"
else no "(1) lossless: $why"; fi
RIPWIRE_FAULT_DUMP_DROP_EDGE=1 run --dump-graph >"$TMP/mut" 2>/dev/null
if cmp -s "$TMP/mut" "$TMP/d1"; then
    skip "(1m) RIPWIRE_FAULT_DUMP_DROP_EDGE injects nothing in this binary (NDEBUG): CI's plain leg proves this arm"
elif chk "$TMP/mut" >/dev/null 2>&1; then no "(1m) a dump with one edge dropped still passed the losslessness check"
else ok "(1m) mutation control: one dropped edge reds the check ($( chk "$TMP/mut" 2>&1 | head -c 120 ))"; fi

# ── (2) uncapped ──────────────────────────────────────────────────────────────────────────────────────────
n="$( python3 -I -c 'import json,sys; d=json.load(open(sys.argv[1])); w=[n["id"] for n in d["nodes"] if n["path"]=="src/wide.cpp"]; print(sum(1 for e in d["edges"] if w and e["from"]==w[0]))' "$TMP/d1" 2>/dev/null )"
if [ "${n:-0}" = 45 ]; then ok "(2) uncapped: src/wide.cpp carries all 45 of its edges (past the historic 40)"; else no "(2) uncapped: src/wide.cpp has ${n:-?} edges, want 45"; fi

# ── (3) no floor is reachable ─────────────────────────────────────────────────────────────────────────────
RIPWIRE_FAULT_CHARGE_BUFFER=1 run --dump-graph >"$TMP/f.out" 2>"$TMP/f.err"; rcf=$?
if [ "$rc1" -ne 0 ] || [ ! -s "$TMP/d1" ]; then no "(3) no floor: there is no working dump to fault (rc=$rc1)"
elif [ "$rcf" -eq 0 ] && cmp -s "$TMP/f.out" "$TMP/d1"; then
    skip "(3) RIPWIRE_FAULT_CHARGE_BUFFER injects nothing in this binary (NDEBUG): CI's plain leg proves this arm"
# exactly exit 1 and exactly one user-facing line (a plain build adds DISCLOSE's "[math degraded]" trace, which is not one)
elif [ "$rcf" -eq 1 ] && [ ! -s "$TMP/f.out" ] && [ "$( grep -c '^ripwire: ' "$TMP/f.err" )" = 1 ] \
     && [ "$( grep -vc '^\[math degraded\]' "$TMP/f.err" )" = 1 ]; then ok "(3) no floor: a failed buffer exits 1 with an empty stdout and one stderr line"
else no "(3) no floor: rc=$rcf, stdout $( wc -c <"$TMP/f.out" | tr -d ' ' ) B, stderr '$( head -c 200 "$TMP/f.err" )'"; fi

# ── (4) schemaVersion pinned to the field set ─────────────────────────────────────────────────────────────
# Adding, removing or renaming a key means bumping schemaVersion AND adding its set here. Never edit a set in place.
SCHEMA_V1='at edges edges[].from edges[].role edges[].to languages languages[].fileEdges languages[].lang nodes nodes[].id nodes[].lang nodes[].path omitted omitted.lazyEdges omitted.tsconfigUnread omitted.unresolvedImports role schema schemaVersion totals totals.edges totals.nodes'
keys="$( python3 -I -c '
import json, sys
d = json.load( open( sys.argv[1] ) ); out = set()
def walk( v, pre ):
    if isinstance( v, dict ):
        for k, x in v.items():
            p = pre + "." + k if pre else k; out.add( p ); walk( x, p )
    elif isinstance( v, list ):
        for x in v: walk( x, pre + "[]" )
walk( d, "" ); print( d.get( "schemaVersion" ), " ".join( sorted( out ) ) )' "$TMP/d1" 2>/dev/null )"
ver="${keys%% *}"; set="${keys#* }"
if [ "$ver" = 1 ] && [ "$set" = "$SCHEMA_V1" ]; then ok "(4) schemaVersion=1 and the emitted key set is the committed v1 set"
else no "(4) schemaVersion=$ver with keys: $set"; fi

# ── (5) determinism, well-formedness, crawl-order ids ─────────────────────────────────────────────────────
if [ -s "$TMP/d1" ] && cmp -s "$TMP/d1" "$TMP/d2"; then ok "(5) two runs are byte-identical"; else no "(5) two runs differ (or are empty)"; fi
if python3 -I -c '
import json, sys
d = json.load( open( sys.argv[1] ) )
ids = [ n[ "id" ] for n in d[ "nodes" ] ]; paths = [ n[ "path" ] for n in d[ "nodes" ] ]
assert ids == list( range( len( ids ) ) ), "ids are not 0..n-1"
assert paths == sorted( paths, key=lambda s: s.encode() ), "ids are not byte-sorted crawl order"
pairs = [ ( e[ "from" ], e[ "to" ] ) for e in d[ "edges" ] ]
assert pairs == sorted( pairs ), "edges are not in (from, to) order"
assert all( e[ "role" ] == "import" and "prov" not in e for e in d[ "edges" ] ), "an import edge carries prov= or another role"
assert d[ "schema" ] == "ripwire.graph/v1" and d[ "role" ] == "import"' "$TMP/d1" 2>"$TMP/v.err"; then ok "(5) ids are byte-sorted crawl order, edges (from,to)-sorted, import edges carry no prov"
else no "(5) shape: $( tail -1 "$TMP/v.err" )"; fi

# ── per-language availability and the at= stamp ──────────────────────────────────────────────────────────
av="$( python3 -I -c '
import json, sys
d = json.load( open( sys.argv[1] ) ); L = { x[ "lang" ]: x[ "fileEdges" ] for x in d[ "languages" ] }
g = [ n[ "lang" ] for n in d[ "nodes" ] if n[ "path" ] == "src/m.go" ]
y = [ n[ "lang" ] for n in d[ "nodes" ] if n[ "path" ] == "src/cfg.yml" ]
print( L.get( "go" ), L.get( "cpp" ), g[ 0 ] if g else None, d[ "at" ], y[ 0 ] if y else None )' "$TMP/d1" 2>/dev/null )"
set -- $av
if [ "${1:-}" = unmeasured ] && [ "${2:-}" = resolved ] && [ "${3:-}" = go ]; then ok "(L) languages: go is unmeasured, cpp resolved; src/m.go is a node with lang go"
else no "(L) languages: go=${1:-?} cpp=${2:-?} m.go lang=${3:-?}"; fi
# (L2) a node's lang is the CRAWL's language for the file, not the lint table's: a .yml the crawl parses as YAML reads
# "yaml". The first cut read lintrules.h langOfPath, which knows code languages only, and called every data file unknown.
if [ "${5:-}" = yaml ]; then ok "(L2) a crawled data file carries its crawl language: src/cfg.yml is yaml"
else no "(L2) src/cfg.yml lang=${5:-?}, want yaml (the crawl's language, not unknown)"; fi
sha="$( git -C "$P" rev-parse --short=9 HEAD )"
if [ "${4:-}" = "$sha" ]; then ok "(S) at is the house stamp ($sha)"; else no "(S) at=${4:-?}, want $sha"; fi
mkdir -p "$TMP/nogit"; printf 'int x();\n' >"$TMP/nogit/x.h"
"$BIN" "$TMP/nogit" --no-cache --dump-graph >"$TMP/ng" 2>/dev/null
if python3 -I -c 'import json,sys; sys.exit(0 if json.load(open(sys.argv[1]))["at"] is None else 1)' "$TMP/ng" 2>/dev/null; then ok "(S) a non-git root says at: null, never a made-up sha"
else no "(S) non-git root: $( head -c 200 "$TMP/ng" )"; fi

# ── (6) the --json allow-list and --role ──────────────────────────────────────────────────────────────────
if [ "$rcj" -eq 0 ] && cmp -s "$TMP/dj" "$TMP/d1"; then ok "(6) --dump-graph --json is served, byte-identical to the bare verb"
else no "(6) --dump-graph --json: rc=$rcj, $( head -c 200 "$TMP/dj.err" )"; fi
refuses(){   # refuses WHAT NEEDLE ARGS... — exit != 0, empty stdout, stderr names NEEDLE
    local what="$1" needle="$2"; shift 2
    run "$@" >"$TMP/r.out" 2>"$TMP/r.err"; local rc=$?
    if [ "$rc" -ne 0 ] && [ ! -s "$TMP/r.out" ] && grep -qF -- "$needle" "$TMP/r.err"; then ok "(6) refused: $what"
    else no "(6) $what: rc=$rc stdout=$( wc -c <"$TMP/r.out" | tr -d ' ' )B stderr='$( head -c 200 "$TMP/r.err" )'"; fi
}
refuses "--expand still refuses under --json" "--expand" --expand=a --json
refuses "--role=call names slice 1" "slice 1" --dump-graph --role=call
refuses "--role=all names slice 1" "slice 1" --dump-graph --role=all
refuses "--role=zzqq9 is not a role" "--role" --dump-graph --role=zzqq9
refuses "--role without --dump-graph" "--dump-graph" --role=import
run --dump-graph --role=import >"$TMP/ri" 2>/dev/null
if [ -s "$TMP/ri" ] && cmp -s "$TMP/ri" "$TMP/d1"; then ok "(6) --role=import is the default, byte-identical"; else no "(6) --role=import differs from the default"; fi
"$BIN" "$P" "$TMP/nogit" --no-cache --dump-graph >"$TMP/mr.out" 2>"$TMP/mr.err"; rc=$?
if [ "$rc" -ne 0 ] && [ ! -s "$TMP/mr.out" ] && grep -q -- '--dump-graph' "$TMP/mr.err" && grep -q 'root' "$TMP/mr.err" && ! grep -q 'unknown flag' "$TMP/mr.err"; then ok "(6) two roots refuse: node paths are root-relative, one root per dump"
else no "(6) two roots: rc=$rc stderr='$( head -c 200 "$TMP/mr.err" )'"; fi

# ── review arms (PR #986) ─────────────────────────────────────────────────────────────────────────────────
# (R) a git-URL root: cfg.rootPath stays the URL, so paths and at must come from the crawl root (the clone). The clone
# cache is seeded the way clonecachecheck.sh does it, so no network is reached.
fnv1a64(){ python3 -I -c '
import sys
h = 1469598103934665603
for b in sys.argv[1].encode( "utf-8" ):
    h ^= b; h = ( h * 1099511628211 ) & 0xFFFFFFFFFFFFFFFF
print( "%016x" % h )' "$1"; }
URL="git@example.invalid:dumpgraph/repo.git"
XDG="$TMP/xdg"; mkdir -p "$XDG/ripwire"; cp -R "$P" "$XDG/ripwire/ripwire-remote-$( fnv1a64 "$URL" )"
env -u TMPDIR XDG_CACHE_HOME="$XDG" "$BIN" "$URL" --no-cache --dump-graph >"$TMP/url" 2>"$TMP/url.err"; rc=$?
if [ "$rc" -eq 0 ] && python3 -I -c '
import json, sys
a = json.load( open( sys.argv[1] ) ); b = json.load( open( sys.argv[2] ) )
assert [ n[ "path" ] for n in a[ "nodes" ] ] == [ n[ "path" ] for n in b[ "nodes" ] ], "node paths differ from a local run"
assert a[ "at" ] == b[ "at" ] and a[ "at" ] is not None, "at=%r, want %r" % ( a[ "at" ], b[ "at" ] )' "$TMP/url" "$TMP/d1" 2>"$TMP/url.v"
then ok "(R) a git-URL root: node paths are relative to the clone and at is its stamp"
else no "(R) git-URL root: rc=$rc $( tail -1 "$TMP/url.v" 2>/dev/null ) $( head -c 200 "$TMP/url.err" )"; fi

# (W) a stdout that cannot be written: the document did not reach the reader, so the exit code must say so. The default
# posture replays a captured answer through main.cpp's checked write; --json and --legend=full write the dump straight to
# stdout, so the dump has to check its own write. Every spelling is held to the same outcome.
for spell in "" --json --legend=full; do
    run --dump-graph $spell >&- 2>"$TMP/w.err"; rc=$?
    if [ "$rc" -ne 0 ] && grep -q 'stdout' "$TMP/w.err"; then ok "(W) a closed stdout under --dump-graph ${spell:-(default)} exits $rc with a stderr line"
    else no "(W) closed stdout under --dump-graph ${spell:-(default)}: rc=$rc stderr='$( head -c 200 "$TMP/w.err" )'"; fi
done
# (W2) the default posture must not stage the dump in a capture FILE: a write that failed there replayed the prefix the
# file held, truncated JSON on stdout beside exit 1. A 1 KiB file-size limit (SIGXFSZ ignored, so a write past it fails
# with EFBIG) fails any regular-file staging of this ~5 KB document; stdout is a pipe, which the limit does not reach.
bash -c 'trap "" XFSZ; ulimit -f 1 && exec "$@"' _ "$BIN" "$P" --no-cache --dump-graph 2>"$TMP/w2.err" | cat >"$TMP/w2.out"
rc="${PIPESTATUS[0]}"
if [ "$( wc -c <"$TMP/d1" | tr -d ' ' )" -le 1024 ]; then no "(W2) premise: the dump is $( wc -c <"$TMP/d1" | tr -d ' ' ) B, not past the 1 KiB limit"
elif [ "$rc" -eq 0 ] && cmp -s "$TMP/w2.out" "$TMP/d1"; then ok "(W2) the default posture streams the dump: a 1 KiB file-size limit still gets the whole document"
else no "(W2) under a 1 KiB file-size limit: rc=$rc stdout=$( wc -c <"$TMP/w2.out" | tr -d ' ' )B (want the whole $( wc -c <"$TMP/d1" | tr -d ' ' )B) stderr='$( grep -v '^\[math' "$TMP/w2.err" | head -c 200 )'"; fi
if [ -w /dev/full ]; then
    run --dump-graph --json >/dev/full 2>"$TMP/wf.err"; rc=$?
    if [ "$rc" -ne 0 ] && grep -q 'stdout' "$TMP/wf.err"; then ok "(W) --json >/dev/full exits $rc with a stderr line"
    else no "(W) --json /dev/full: rc=$rc stderr='$( head -c 200 "$TMP/wf.err" )'"; fi
fi

# (T) a tsconfig whose extends base is not in the tree could declare the alias an import uses: the edge is missing for a
# reason the consumer must see, so omitted.tsconfigUnread counts it (the tsconfig_unread= --deps already discloses).
T="$TMP/ts"; mkdir -p "$T/src"
printf '{ "extends": "@acme/tsconfig/base.json", "compilerOptions": { "baseUrl": "." } }\n' >"$T/tsconfig.json"
printf "import { b } from '~/b';\nexport const a = b;\n" >"$T/src/a.ts"
printf "import { a } from '~/a';\nexport const b = a;\n" >"$T/src/b.ts"
"$BIN" "$T" --no-cache --dump-graph >"$TMP/ts.out" 2>/dev/null
tu="$( python3 -I -c 'import json,sys; print( json.load( open( sys.argv[1] ) )[ "omitted" ].get( "tsconfigUnread" ) )' "$TMP/ts.out" 2>/dev/null )"
t0="$( python3 -I -c 'import json,sys; print( json.load( open( sys.argv[1] ) )[ "omitted" ].get( "tsconfigUnread" ) )' "$TMP/d1" 2>/dev/null )"
if [ "$tu" = 1 ] && [ "$t0" = 0 ]; then ok "(T) an unread extends base is omitted.tsconfigUnread=1 (0 on the C++ fixture, never absent)"
else no "(T) omitted.tsconfigUnread=$tu on the unread base, $t0 on the C++ fixture (want 1 and 0)"; fi

# (U) a path whose bytes are not UTF-8 cannot be a JSON string. Rewriting it (U+FFFD) could make two files one path, so
# the dump refuses: exit non-zero, nothing on stdout, a stderr line.
U="$TMP/u"; mkdir -p "$U"; printf 'int x();\n' >"$U/ok.h"
if ( printf 'int y();\n' >"$U/$( printf 'bad\377.h' )" ) 2>/dev/null && [ "$( ls "$U" | wc -l | tr -d ' ' )" = 2 ]; then
    "$BIN" "$U" --no-cache --dump-graph >"$TMP/u.out" 2>"$TMP/u.err"; rc=$?
    if [ "$rc" -ne 0 ] && [ ! -s "$TMP/u.out" ] && grep -q 'UTF-8' "$TMP/u.err"; then ok "(U) a non-UTF-8 path refuses the dump (rc=$rc), never a rewritten path"
    else no "(U) non-UTF-8 path: rc=$rc stdout=$( wc -c <"$TMP/u.out" | tr -d ' ' )B stderr='$( head -c 200 "$TMP/u.err" )'"; fi
else
    skip "(U) this filesystem will not hold a non-UTF-8 filename"
fi

# (OC) CodeRabbit #1009 #19: a `.h` the crawl parses as Objective-C (looksObjC: an @interface) is lang "objc" in nodes[], as its symbols
# are; a plain C++ `.h` beside it stays "cpp" (control). Red on d0d7aabfa: the extension row said cpp for both.
O="$TMP/objc"; mkdir -p "$O"
printf '#import <Foundation/Foundation.h>\n@interface Widget : NSObject\n- (int)spin;\n@end\n' >"$O/Widget.h"
printf '#import "Widget.h"\n@implementation Widget\n- (int)spin { return 1; }\n@end\n' >"$O/Widget.m"
printf '#pragma once\nint plain();\n' >"$O/plain.h"
"$BIN" "$O" --no-cache --dump-graph >"$TMP/objc.out" 2>/dev/null; rc=$?
ol="$( python3 -I -c 'import json,sys; d = json.load( open( sys.argv[1] ) ); print( " ".join( "%s=%s" % ( n[ "path" ], n[ "lang" ] ) for n in d[ "nodes" ] ) )' "$TMP/objc.out" 2>/dev/null )"
oc=0
case " $ol " in *" Widget.h=objc "*) case " $ol " in *" plain.h=cpp "*) oc=1 ;; esac ;; esac
if [ "$rc" = 0 ] && [ "$oc" = 1 ]; then ok "(OC) an Objective-C .h dumps lang objc, a C++ .h cpp ($ol)"
else no "(OC) rc=$rc nodes: '${ol:-none}' (want rc=0, Widget.h=objc and plain.h=cpp)"; fi

[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "SOME CHECKS FAILED"
exit "$fail"

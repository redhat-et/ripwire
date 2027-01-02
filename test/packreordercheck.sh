#!/usr/bin/env bash
# packreordercheck.sh — the task bundle discloses the two learned reorders of its ranking (src/packtask.h reorderNote).
#
# --pack-task, MCP explore and MCP pack_task rank through computeLensRankingFor, so the learned rerank (src/forltrrerank.h, on by
# default, RIPWIRE_LTR=0 off) and stage 2 (src/forstage2.h, on by default, RIPWIRE_STAGE2=0 off) reorder their ranking exactly as they
# reorder --for's. Their notes rode the bundle's legend comment, which the compact dialect (the bundle's default) strips whole, so the
# answer changed with neither note and no switch named. Each clause now leaves that comment for its own data comment after it, as
# PATH-FROM-UPSTREAM's already did.
#
# ONE generated Python tree (forltrrerankcheck's: 70 config functions sharing the task's words, and a filler module) where both fire.
# ARMS ([P] RED before the fix; [G] must hold either way):
#   P0 [G] fixture precondition: --for on the task carries both notes (both reorders fire here)
#   P1 [P] --pack-task (default dialect) carries both notes, each once, in a comment of its own, naming RIPWIRE_LTR=0 / RIPWIRE_STAGE2=0
#   P2 [P] --pack-task --legend=full: the same two notes, each once (moved out of the legend comment, not copied)
#   P3 [P] MCP explore and MCP pack_task carry both notes, each once
#   G1 [G] MCP for carries both notes (forTaskText's header, unchanged)
#   G2 [G] RIPWIRE_LTR=0 RIPWIRE_STAGE2=0: no note on --pack-task, explore or pack_task, and no empty data comment
#   G3 [G] each switch alone drops its own note and keeps the other
#   G4 [G] with RIPWIRE_PACKREORDER_BASE=<binary built before the fix>: both off, --pack-task (default and --legend=full) and MCP
#          explore are byte-identical to it (SKIP without it)
#   X1 [G] two default --pack-task runs are byte-identical   X2 [G] xmllint well-formed (when xmllint exists)
#
# Usage:  bash test/packreordercheck.sh [BIN]   |   RIPWIRE_PACKREORDER_BASE=<old binary> bash test/packreordercheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_LTR RIPWIRE_STAGE2 RIPWIRE_STAGE2_MODEL RIPWIRE_STAGE2_FEATURES RIPWIRE_LTR_FEATURES
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
BASE="${RIPWIRE_PACKREORDER_BASE:-}"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" packreordercheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "packreordercheck: BIN=$BIN"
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

# mcp.py BIN OUTDIR TOOL...: one server, one request per tool on the fixture and the task; each answer's text to OUTDIR/TOOL
cat >"$TMP/mcp.py" <<'PY'
import json, os, subprocess, sys
binp, corpus, taskf, outdir = sys.argv[1:5]
tools = sys.argv[5:]
task = open( taskf, encoding = "utf-8" ).read()
lines = [ json.dumps( { "jsonrpc": "2.0", "id": n, "method": "tools/call", "params": { "name": t, "arguments": { "path": corpus, "task": task } } } )
          for n, t in enumerate( tools, 1 ) ]
p = subprocess.run( [ binp, "--mcp" ], input = "\n".join( lines ) + "\n", capture_output = True, text = True )
by = {}
for ln in p.stdout.splitlines():
    try: d = json.loads( ln )
    except Exception: continue
    c = d.get( "result", {} ).get( "content" )
    if c and d.get( "id" ) is not None: by[d["id"]] = c[0].get( "text", "" )
os.makedirs( outdir, exist_ok = True )
for n, t in enumerate( tools, 1 ):
    open( os.path.join( outdir, t ), "w", encoding = "utf-8" ).write( by.get( n, "" ) )
PY
mcp(){ local b="$1" out="$2"; shift 2; python3 "$TMP/mcp.py" "$b" "$FIX" "$TMP/task.txt" "$out" "$@"; }
pack(){ local b="$1"; shift; "$b" "$FIX" --pack-task="$TASK" --no-cache "$@" 2>/dev/null; }
LTRRE='\[learned rerank: [^]]*\(RIPWIRE_LTR=0 turns it off\)\]'
S2RE='\[stage 2: [^]]*\(RIPWIRE_STAGE2=0 turns it off\)\]'
count(){ grep -oE "$1" "$2" 2>/dev/null | grep -c .; }
# own(): the note opens its own comment ("<!-- [learned rerank: " or "<!-- [stage 2: " after the other's clause)
own(){ grep -qE '<!-- \[(learned rerank|stage 2): ' "$1"; }

"$BIN" "$FIX" --for="$TASK" --no-cache >"$TMP/for.xml" 2>/dev/null
if [ "$( count "$LTRRE" "$TMP/for.xml" )" -ge 1 ] && [ "$( count "$S2RE" "$TMP/for.xml" )" -ge 1 ]; then ok "P0 --for on the task: both reorders fire"
else no "P0 fixture precondition: --for must carry both notes (learned rerank $( count "$LTRRE" "$TMP/for.xml" ), stage 2 $( count "$S2RE" "$TMP/for.xml" ))"; fi

pack "$BIN" >"$TMP/pk.xml"
pack "$BIN" --legend=full >"$TMP/pkfull.xml"
if [ "$( count "$LTRRE" "$TMP/pk.xml" )" = 1 ] && [ "$( count "$S2RE" "$TMP/pk.xml" )" = 1 ] && own "$TMP/pk.xml"; then
    ok "P1 --pack-task carries both notes once, in their own comment, naming RIPWIRE_LTR=0 and RIPWIRE_STAGE2=0"
else no "P1 --pack-task: learned rerank $( count "$LTRRE" "$TMP/pk.xml" ), stage 2 $( count "$S2RE" "$TMP/pk.xml" ) (want 1 and 1, in a comment of their own)"; fi
if [ "$( count "$LTRRE" "$TMP/pkfull.xml" )" = 1 ] && [ "$( count "$S2RE" "$TMP/pkfull.xml" )" = 1 ] && own "$TMP/pkfull.xml"; then
    ok "P2 --pack-task --legend=full: both notes once each, in their own comment"
else no "P2 --legend=full: learned rerank $( count "$LTRRE" "$TMP/pkfull.xml" ), stage 2 $( count "$S2RE" "$TMP/pkfull.xml" ) (want 1 and 1)"; fi

mcp "$BIN" "$TMP/on" for explore pack_task
p3=0
for t in explore pack_task; do
    if [ "$( count "$LTRRE" "$TMP/on/$t" )" != 1 ] || [ "$( count "$S2RE" "$TMP/on/$t" )" != 1 ]; then
        p3=1; no "P3 MCP $t: learned rerank $( count "$LTRRE" "$TMP/on/$t" ), stage 2 $( count "$S2RE" "$TMP/on/$t" ) (want 1 and 1)"
    fi
done
[ "$p3" -eq 0 ] && ok "P3 MCP explore and pack_task carry both notes, once each"
if [ "$( count "$LTRRE" "$TMP/on/for" )" -ge 1 ] && [ "$( count "$S2RE" "$TMP/on/for" )" -ge 1 ]; then ok "G1 MCP for carries both notes"
else no "G1 MCP for: learned rerank $( count "$LTRRE" "$TMP/on/for" ), stage 2 $( count "$S2RE" "$TMP/on/for" )"; fi

export RIPWIRE_LTR=0 RIPWIRE_STAGE2=0
pack "$BIN" >"$TMP/off.xml"
pack "$BIN" --legend=full >"$TMP/offfull.xml"
mcp "$BIN" "$TMP/off" explore pack_task
g2=0
for f in "$TMP/off.xml" "$TMP/offfull.xml" "$TMP/off/explore" "$TMP/off/pack_task"; do
    if [ ! -s "$f" ] || grep -qE 'learned rerank: |\[stage 2: |<!-- -->|<!---->' "$f"; then g2=1; no "G2 both off: $( basename "$f" ) is empty or still carries a note / an empty comment"; fi
done
[ "$g2" -eq 0 ] && ok "G2 RIPWIRE_LTR=0 RIPWIRE_STAGE2=0: no note anywhere, no empty comment"
if [ -n "$BASE" ] && [ -x "$BASE" ]; then
    pack "$BASE" >"$TMP/base.xml"; pack "$BASE" --legend=full >"$TMP/basefull.xml"; mcp "$BASE" "$TMP/base" explore pack_task
    if cmp -s "$TMP/off.xml" "$TMP/base.xml" && cmp -s "$TMP/offfull.xml" "$TMP/basefull.xml" && cmp -s "$TMP/off/explore" "$TMP/base/explore" \
       && cmp -s "$TMP/off/pack_task" "$TMP/base/pack_task"; then ok "G4 both off: --pack-task (both dialects), explore and pack_task byte-identical to $BASE"
    else no "G4 both off: an answer differs from $BASE"; fi
else
    echo "  SKIP  G4 (set RIPWIRE_PACKREORDER_BASE to a binary built before the fix)"
fi
unset RIPWIRE_LTR RIPWIRE_STAGE2

RIPWIRE_LTR=0 pack "$BIN" >"$TMP/ltroff.xml"
RIPWIRE_STAGE2=0 pack "$BIN" >"$TMP/s2off.xml"
if [ "$( count "$LTRRE" "$TMP/ltroff.xml" )" = 0 ] && [ "$( count "$S2RE" "$TMP/ltroff.xml" )" = 1 ] \
   && [ "$( count "$LTRRE" "$TMP/s2off.xml" )" = 1 ] && [ "$( count "$S2RE" "$TMP/s2off.xml" )" = 0 ]; then
    ok "G3 each switch drops its own note and keeps the other"
else no "G3 RIPWIRE_LTR=0: rerank $( count "$LTRRE" "$TMP/ltroff.xml" ) stage2 $( count "$S2RE" "$TMP/ltroff.xml" ); RIPWIRE_STAGE2=0: rerank $( count "$LTRRE" "$TMP/s2off.xml" ) stage2 $( count "$S2RE" "$TMP/s2off.xml" ) (want 0 1; 1 0)"; fi

pack "$BIN" >"$TMP/pk2.xml"
if [ -s "$TMP/pk.xml" ] && cmp -s "$TMP/pk.xml" "$TMP/pk2.xml"; then ok "X1 deterministic"; else no "X1 two default --pack-task runs differ (or are empty)"; fi
if command -v xmllint >/dev/null 2>&1; then
    x=0
    for f in "$TMP/pk.xml" "$TMP/pkfull.xml" "$TMP/on/explore" "$TMP/on/pack_task"; do xmllint --noout "$f" 2>/dev/null || { x=1; no "X2 xmllint rejects $( basename "$f" )"; }; done
    [ "$x" -eq 0 ] && ok "X2 xmllint well-formed (--pack-task both dialects, explore, pack_task)"
fi

if [ "$fail" -eq 0 ]; then echo "packreordercheck: PASS"; else echo "packreordercheck: FAIL"; exit 1; fi

#!/usr/bin/env bash
# mcplensparitycheck.sh — the MCP `for` and `explore` verbs rank a task exactly as the CLI --for / --pack-task do.
#
# WHAT BROKE. The 073 ranking sprint added routed passes inside computeLensRanking (src/verbs_for.h): the query-template
# strip, name-prose fusion, the text-anchor lifts, graph pull, the member ladders, the file-evidence prior, multi-gold,
# row signal and class rows. The MCP verbs ranked through their own copy of the pre-sprint pipeline
# (mcpverbs.h forTaskText / packTaskText) and ran none of them, so an agent asking over MCP got a different ranking than
# the CLI gave for the same task (forsoftbudgetcheck (C5) and (D5), fordemoteallcheck (x) were the symptoms). Both
# surfaces now call ONE ranking function (rw::computeLensRankingFor), so they cannot drift again.
#
# WHAT THIS GATE ASSERTS, for a long issue-like task (multi-gold and row signal read its length) and a short one, on this repo's
# src/ and on test/fixture:
#   (F) MCP `for`'s <sigs> entries, in r= order, equal the CLI --for answer's (p:l:name per entry);
#   (T) MCP `for`'s <tail> rows equal the CLI --for answer's;
#   (P) MCP `for` limit=20 (the file page) serves the CLI --for --limit=20 page's <f> rows;
#   (E) MCP `explore`'s ranked <d> rows, in r= order, equal the CLI --pack-task's. The head fold's <t> rows are left out: a file the
#       CLI bundle's <tail> names is not folded into its <sigs>, and the two answers fit that tail to the budget under different
#       legend prices (MCP pays for the session legend), so the fold is presentation, not ranking.
#   premise (S): on src/ each task's CLI ranking differs from the same call with the sprint passes off — the arms
#       above compare a ranking those passes actually shaped, so a surface that skipped them cannot pass by accident.
# Presentation passes that read the ranked rows (rows as CDATA lines, SIGX, the same-directory tail order) are off on both
# sides: they rewrite how a row is spelled, not which row ranks where, and each has its own gate.
#
# Usage:  bash test/mcplensparitycheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/mcplensparitycheck.sh
# Exits non-zero on any failure.

set -u
export RIPWIRE_NO_ROWLINES=1        # FMT2: rows read as elements (rowlinescheck pins the line form)
export RIPWIRE_NO_SIGX=1            # TL1 M1: rows read in place (forsigxcheck pins SIGX)
export RIPWIRE_NO_TAIL_SAMEDIR=1    # TL1 M2: the tail in rank order on both surfaces (foranswerfirstcheck pins M2)
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" mcplensparitycheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
cd "$ROOT"
echo "mcplensparitycheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
LONG="When an agent calls the MCP server for a task, the ranked rows it gets back differ from the CLI answer for the same task, because the lens ranking passes such as the file evidence prior and multi gold never run on the server path."
SHORT="rank symbols by pagerank"

# entries.py ELEMENT FILE: the entries of <ELEMENT> as "r p:l:name" in r= order (sigs: <d> rows and <t> demote pointers;
# tail: <t p= sym=>, document order); files: the file page's <f> rows; sigs-d: the <sigs> <d> rows only. exit 3 when the
# element is absent.
cat > "$TMP/entries.py" <<'PY'
import re, sys
el, path = sys.argv[ 1 ], sys.argv[ 2 ]
kinds = "d" if el == "sigs-d" else "d|t"
el = "sigs" if el == "sigs-d" else el
s = re.sub( r'<!--.*?-->', '', open( path, encoding = "utf-8", errors = "replace" ).read(), flags = re.S )   # a legend names <sigs> too
if el == "files":
    rows = re.findall( r'<f ([^>]*)/?>', s )
    if not rows: sys.exit( 3 )
    for a in rows:
        g = lambda k: ( re.search( r'\b' + k + r'="([^"]*)"', a ) or [ None, "" ] )[ 1 ]
        print( "%s score=%s n=%s sym=%s" % ( g( "p" ), g( "score" ), g( "n" ), g( "sym" ) ) )
    sys.exit( 0 )
m = re.search( r'<' + el + r'\b[^>]*>(.*?)</' + el + r'>', s, re.S )
if not m: sys.exit( 3 )
out = []
for i, d in enumerate( re.finditer( r'<(' + kinds + r') ([^>]*)>', m.group( 1 ) ) ):
    a = d.group( 2 )
    g = lambda k: ( re.search( r'\b' + k + r'="([^"]*)"', a ) or [ None, "" ] )[ 1 ]
    r = g( "r" )
    key = ( int( r ), i ) if r.isdigit() else ( 10**9, i )
    out.append( ( key, "%s %s:%s:%s" % ( r, g( "p" ), g( "l" ), g( "n" ) or g( "sym" ) ) ) )
out.sort()
print( "\n".join( x[ 1 ] for x in out ) )
PY
# mcp.py CORPUS OUTDIR NAME TOOL TASK [LIMIT] ...: one server, every request in one session; each answer's text to OUTDIR/NAME
cat > "$TMP/mcp.py" <<'PY'
import json, subprocess, sys
binp, corpus, outdir = sys.argv[ 1 ], sys.argv[ 2 ], sys.argv[ 3 ]
specs = [ sys.argv[ i:i + 4 ] for i in range( 4, len( sys.argv ), 4 ) ]
lines = []
for n, ( name, tool, task, limit ) in enumerate( specs, 1 ):
    args = { "path": corpus, "task": task }
    if limit != "0": args[ "limit" ] = int( limit )
    lines.append( json.dumps( { "jsonrpc": "2.0", "id": n, "method": "tools/call", "params": { "name": tool, "arguments": args } } ) )
p = subprocess.run( [ binp, "--mcp" ], input = "\n".join( lines ) + "\n", capture_output = True, text = True )
byId = {}
for ln in p.stdout.splitlines():
    try: d = json.loads( ln )
    except Exception: continue
    c = d.get( "result", {} ).get( "content" )
    if c and d.get( "id" ) is not None: byId[ d[ "id" ] ] = c[ 0 ].get( "text", "" )
for n, ( name, _, _, _ ) in enumerate( specs, 1 ):
    open( outdir + "/" + name, "w", encoding = "utf-8" ).write( byId.get( n, "" ) )
PY
ent(){ python3 "$TMP/entries.py" "$1" "$2" > "$3"; }
lines(){ local c; c="$( grep -c . "$1" 2>/dev/null )"; echo "${c:-0}"; }
same(){ # same LABEL CLI MCP: the two entry lists are equal and non-empty
    if [ -s "$2" ] && cmp -s "$2" "$3"; then ok "$1: $( lines "$2" ) entries equal"
    else no "$1: MCP differs from the CLI ($( lines "$3" ) vs $( lines "$2" ) entries); first difference: $( diff "$2" "$3" | grep -m2 '^[<>]' | tr '\n' ' ' )"; fi; }

for CORPUS in src test/fixture; do
    tag="$( printf '%s' "$CORPUS" | tr '/' '_' )"
    CC="--cache=$TMP/c_$tag"
    python3 "$TMP/mcp.py" "$BIN" "$CORPUS" "$TMP" \
        "m_${tag}_for_long"  for     "$LONG"  0 "m_${tag}_for_short"  for     "$SHORT" 0 \
        "m_${tag}_page_long" for     "$LONG" 20 "m_${tag}_page_short" for     "$SHORT" 20 \
        "m_${tag}_exp_long"  explore "$LONG"  0 "m_${tag}_exp_short"  explore "$SHORT" 0
    for kind in long short; do
        if [ "$kind" = long ]; then T="$LONG"; else T="$SHORT"; fi
        "$BIN" "$CORPUS" --for="$T" --page-bytes=0 "$CC" > "$TMP/c_${tag}_for_$kind" 2>/dev/null
        "$BIN" "$CORPUS" --for="$T" --limit=20 "$CC" > "$TMP/c_${tag}_page_$kind" 2>/dev/null
        "$BIN" "$CORPUS" --pack-task="$T" "$CC" > "$TMP/c_${tag}_exp_$kind" 2>/dev/null
        for side in c m; do
            ent sigs  "$TMP/${side}_${tag}_for_$kind"  "$TMP/${side}F"
            ent tail  "$TMP/${side}_${tag}_for_$kind"  "$TMP/${side}T"
            ent files "$TMP/${side}_${tag}_page_$kind" "$TMP/${side}P"
            ent sigs-d "$TMP/${side}_${tag}_exp_$kind" "$TMP/${side}E"
        done
        same "(F) $CORPUS $kind: MCP for <sigs> in r= order == CLI --for" "$TMP/cF" "$TMP/mF"
        if [ -s "$TMP/cT" ] || [ -s "$TMP/mT" ]; then
            same "(T) $CORPUS $kind: MCP for <tail> == CLI --for" "$TMP/cT" "$TMP/mT"
        elif [ "$CORPUS" = src ]; then
            no "(T) $CORPUS $kind: neither answer carries a <tail> — the arm measures nothing on the corpus that has one"
        fi
        same "(P) $CORPUS $kind: MCP for limit=20 file page == CLI --for --limit=20" "$TMP/cP" "$TMP/mP"
        same "(E) $CORPUS $kind: MCP explore ranked <d> rows in r= order == CLI --pack-task" "$TMP/cE" "$TMP/mE"
    done
done

# (S) premise: the sprint passes shape each task's CLI ranking on src/ (else F/E compare a ranking they never touched)
for kind in long short; do
    if [ "$kind" = long ]; then T="$LONG"; else T="$SHORT"; fi
    RIPWIRE_NO_FILE_PRIOR=1 RIPWIRE_MULTIGOLD=0 RIPWIRE_ROWSIGNAL=0 RIPWIRE_NO_GRAPH_PULL=1 \
        "$BIN" src --for="$T" --page-bytes=0 "--cache=$TMP/c_src" > "$TMP/c_off" 2>/dev/null
    ent sigs "$TMP/c_off" "$TMP/offF"; ent sigs "$TMP/c_src_for_$kind" "$TMP/onF"
    if [ -s "$TMP/onF" ] && [ -s "$TMP/offF" ] && ! cmp -s "$TMP/onF" "$TMP/offF"; then
        ok "(S) premise: the $kind task's CLI ranking on src/ moves when the sprint passes are off"
    else
        no "(S) premise: the $kind task's CLI ranking on src/ is the same with the sprint passes off — F/E would compare an unshaped ranking"
    fi
done

if [ "$fail" -ne 0 ]; then echo "FAILURES ABOVE"; exit 1; fi
echo "mcplensparitycheck: all arms PASS"

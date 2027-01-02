#!/usr/bin/env bash
# warmrevcheck.sh — WARM-REV: an answer asked the instant after a file is renamed, moved or deleted, a symbol is
# renamed inside its file, or a file's lines shift, never mixes rows from two revisions.
#
# WHY. Codetrip (arXiv 2611.21616) asked two graph MCP servers, right after a rename, and got mixed-revision context
# (the old path beside the new one, a deleted symbol beside its replacement, a stale line range) in 30 of 30 trials
# until the servers converged. ripwire has two warm paths that could do the same: the CLI's warm snapshot
# (src/warmsnap.h — the crawl, the model and the resolved graph loaded from the cache dir) and the MCP server's
# in-process index (getIndex's stat sweep + incremental reingest). The 0.7.2 WARM-REV-PROBE ran 30 seeded trials per
# path x edit x verb on test/fixture and on a real Python repo (1,200 trials, 0 mixed, 0 stale, 0 warm != cold);
# this gate keeps one trial per edit on the fixture so that result cannot regress quietly.
#
# THE INSTRUMENT, per edit, per verb (--for, --callers, --defs, --impact; MCP: for, find_referencing_symbols,
# find_symbol, impact), queried AT ONCE after the edit (no pause):
#   equal   the WARM answer is byte-identical to a COLD one on the same post-edit tree (CLI --no-cache; MCP a fresh
#           process under a fresh TMPDIR). Equality to a cold build is the whole claim: a cold build cannot mix.
#   rows    every path the answer names (p=, any FILE.ext[:L] token, JSON "file") exists in the post-edit tree.
# PREMISES (a pass that saw nothing is a FAIL, never a pass):
#   P1  CLI: the run just before each edit SERVED the warm snapshot (RIPWIRE_SNAPSHOT_STATS tree=replayed
#       graph=loaded), so the post-edit query really started from warm state. ctime cannot be backdated, so the
#       tree is backdated and the gate waits out warmsnap's 2 s racy slack before recording.
#   P2  MCP: the warm server answered the PRE-edit query (it holds an index of the old revision).
#   P3  positive control: the PRE-edit answer, read against the POST-edit tree, is flagged by the row reader on
#       every rename/move/delete (it names the file that is gone), so "no stale row" is not a blind reader.
#   P4  the edit moved the answer: on every edit at least one verb's post-edit answer differs from its pre-edit one.
#   P5  answers checked > 0 on each path.
#
#   test/warmrevcheck.sh                       # build/ripwire
#   RIPWIRE_BIN=asan/ripwire test/warmrevcheck.sh
#
# Exits non-zero on any failure; prints ALL PASS on success. Never edits test/fixture (works on a scratch copy).

set -u
export RIPWIRE_NO_ROWLINES=1
export PYTHONDONTWRITEBYTECODE=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" warmrevcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
echo "warmrevcheck: BIN=$BIN"

python3 - "$BIN" "$ROOT/test/fixture" "$TMP" <<'PY'
import json, os, re, shutil, subprocess, sys, time
BIN, FIX, TMP = sys.argv[ 1: 4 ]
WORK = os.path.join( TMP, "work" ); CACHE = os.path.join( TMP, "cache" )
fails = 0
def ok( m ): print( f"  PASS  {m}" )
def no( m ):
    global fails; fails += 1; print( f"  FAIL  {m}" )

shutil.copytree( FIX, WORK ); os.makedirs( CACHE )
def git( *a ): return subprocess.run( [ "git", "-C", WORK, *a ], capture_output=True, text=True )
for c in ( [ "init", "-q" ], [ "config", "user.email", "w@x.com" ], [ "config", "user.name", "W" ], [ "add", "-A" ], [ "commit", "-q", "-m", "init" ] ):
    git( *c )

SYM, FILE = "distance", "geometry.cpp"          # defined in geometry.cpp, called from geometry.cpp and sub/consumer.cpp
EDITS = [ "rename", "move", "delete", "symrename", "shift" ]
VERBS = [ "for", "callers", "defs", "impact" ]

def revert( backdate ):
    git( "reset", "-q", "--hard" ); git( "clean", "-qfd" )
    if backdate:
        for dp, _, fn in os.walk( WORK ):
            if ".git" not in dp.split( os.sep ):
                for f in fn:
                    os.utime( os.path.join( dp, f ), ( 1767225600, 1767225600 ) )

def edit( kind ):
    src = os.path.join( WORK, FILE )
    if kind == "rename":
        os.rename( src, os.path.join( WORK, "geometry_renamed.cpp" ) ); return [ SYM ], FILE
    if kind == "move":
        os.makedirs( os.path.join( WORK, "movedto" ) ); os.rename( src, os.path.join( WORK, "movedto", FILE ) ); return [ SYM ], FILE
    if kind == "delete":
        os.remove( src ); return [ SYM ], FILE
    b = open( src ).read()
    if kind == "symrename":
        open( src, "w" ).write( re.sub( r"\bdistance\b", "distanceRenamed", b ) ); return [ "distanceRenamed", SYM ], None
    open( src, "w" ).write( "// shifted\n" * 5 + b ); return [ SYM ], None

ENV = dict( os.environ ); ENV[ "TMPDIR" ] = CACHE; ENV.pop( "RIPWIRE_SNAPSHOT_STATS", None )
def cli( verb, sym, cold=False, stats=False ):
    a = { "for": f"--for=where is {sym} defined and who calls {sym}", "callers": f"--callers={sym}", "defs": f"--defs={sym}", "impact": f"--impact={sym}" }[ verb ]
    env = dict( ENV )
    if stats: env[ "RIPWIRE_SNAPSHOT_STATS" ] = "1"
    r = subprocess.run( [ BIN, ".", a, "--legend=compact" ] + ( [ "--no-cache" ] if cold else [] ), cwd=WORK, env=env, capture_output=True, text=True )
    if r.returncode != 0:   # CodeRabbit #1009 #24: a failed run is no answer — "" here, which check() and P2 refuse
        no( f"cli {verb}({sym}){' cold' if cold else ''}: exited {r.returncode}: {r.stderr.strip()[:200]}" )
        return "", r.stderr
    return r.stdout, r.stderr

TOOL = { "for": ( "for", "task" ), "callers": ( "find_referencing_symbols", "symbol" ), "defs": ( "find_symbol", "symbol" ), "impact": ( "impact", "symbol" ) }
class Mcp:
    def __init__( self, tmp ):
        env = dict( ENV ); env[ "TMPDIR" ] = tmp
        self.p = subprocess.Popen( [ BIN, "--mcp", "--mcp-legend=inline" ], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, env=env )
        self.rid = 1; self.call( { "jsonrpc": "2.0", "id": 1, "method": "initialize" } )
    def call( self, req ):
        self.p.stdin.write( json.dumps( req ) + "\n" ); self.p.stdin.flush()
        while True:
            l = self.p.stdout.readline()
            if not l: return None
            try: r = json.loads( l )
            except ValueError: continue
            if r.get( "id" ) == req[ "id" ]: return r
    def ask( self, verb, sym ):
        self.rid += 1; tool, key = TOOL[ verb ]
        val = f"where is {sym} defined and who calls {sym}" if verb == "for" else sym
        r = self.call( { "jsonrpc": "2.0", "id": self.rid, "method": "tools/call", "params": { "name": tool, "arguments": { "path": WORK, key: val } } } )
        if r is None: return ""
        # CodeRabbit #1009 #25: an error reply (JSON-RPC error, or a result with isError) is no answer. It is "" here, which check()
        # refuses: two servers' identical error strings used to compare equal and count as answers
        if "error" in r or r.get( "result", {} ).get( "isError" ):
            print( f"  ....  mcp {tool}({val}): error reply {json.dumps( r.get( 'error' ) or r.get( 'result' ) )[:200]}" )
            return ""
        return r[ "result" ][ "content" ][ 0 ][ "text" ]
    def close( self ):
        self.p.stdin.close(); self.p.wait( timeout=60 )

PATHTOK = re.compile( r"(?<![\w/.-])((?:[\w.-]+/)*[\w.-]+\.(?:cpp|h|py|md))(?::\d+)?(?!\w)" )
def gone_paths( text ):
    """Every path the answer names that the tree does not hold now (p= values, file tokens, JSON "file")."""
    names = set( re.findall( r'\sp="([^":]+)(?::\d+)?"', text ) ) | { m.group( 1 ) for m in PATHTOK.finditer( text ) }
    names |= set( re.findall( r'"file":"([^"]+)"', text ) )
    return sorted( n for n in names if not os.path.exists( os.path.join( WORK, n ) ) )

# prose the fixture itself carries names files (notes.md mentions geometry.cpp): a path a COLD answer also names is
# the tree's own text, not a stale row — so a stale row is a gone path the warm answer names and the cold one does not.
def check( where, kind, verb, q, warm, cold, pre ):
    if warm == "" or cold == "":
        no( f"{where} {kind} {verb}({q}): empty answer (warm={len( warm )}B cold={len( cold )}B)" ); return 0
    if warm == cold:
        ok( f"{where} {kind} {verb}({q}): warm == cold ({len( warm )} B)" )
    else:
        no( f"{where} {kind} {verb}({q}): the warm answer DIFFERS from a cold build of the same tree" )
    stale = sorted( set( gone_paths( warm ) ) - set( gone_paths( cold ) ) )
    if stale:
        no( f"{where} {kind} {verb}({q}): STALE rows name paths gone from the tree: {stale[ :4 ]}" )
    return 1

total = { "cli": 0, "mcp": 0 }
for where in ( "cli", "mcp" ):
    print( f"\n=== {where}: warm path, one trial per edit ===" )
    if where == "mcp":
        os.makedirs( os.path.join( TMP, "warm-mcp" ) )
    srv = Mcp( os.path.join( TMP, "warm-mcp" ) ) if where == "mcp" else None
    for kind in EDITS:
        revert( backdate=( where == "cli" ) )
        pre = {}
        if where == "cli":
            time.sleep( 2.2 )   # wait out warmsnap's racy slack (ctime cannot be backdated) so the TREE is recorded
            served = 0
            for v in VERBS:
                cli( v, SYM ); pre[ v ], err = cli( v, SYM, stats=True )
                served += ( "tree=replayed" in err and "graph=loaded" in err )
            if served == len( VERBS ): ok( f"P1 cli {kind}: every pre-edit run served the warm snapshot (tree=replayed graph=loaded)" )
            else: no( f"P1 cli {kind}: only {served}/{len( VERBS )} pre-edit runs served the warm snapshot — the post-edit query would not start warm" )
        else:
            for v in VERBS: pre[ v ] = srv.ask( v, SYM )
            if all( pre[ v ] for v in VERBS ): ok( f"P2 mcp {kind}: the warm server answered every pre-edit query" )
            else: no( f"P2 mcp {kind}: a pre-edit query went unanswered" )
        qs, gone = edit( kind )
        warm = { ( v, q ): ( srv.ask( v, q ) if srv else cli( v, q )[ 0 ] ) for v in VERBS for q in qs }     # AT ONCE
        if srv:
            ct = os.path.join( TMP, f"cold-{kind}" ); os.makedirs( ct ); c = Mcp( ct )
            cold = { k: c.ask( *k ) for k in warm }; c.close()
        else:
            cold = { k: cli( *k, cold=True )[ 0 ] for k in warm }
        if gone:
            seen = sum( 1 for v in VERBS if gone in gone_paths( pre[ v ] ) )
            if seen: ok( f"P3 {where} {kind}: the row reader flags {seen}/{len( VERBS )} PRE-edit answers naming the gone {gone}" )
            else: no( f"P3 {where} {kind}: no pre-edit answer named {gone} — the stale-row read below is blind" )
        moved = sum( 1 for v in VERBS if warm[ ( v, qs[ 0 ] ) ] != pre[ v ] )
        if moved: ok( f"P4 {where} {kind}: the edit moved {moved}/{len( VERBS )} answers (equality below is not vacuous)" )
        else: no( f"P4 {where} {kind}: no answer moved — the edit did not reach the index" )
        for ( v, q ), w in warm.items():
            total[ where ] += check( where, kind, v, q, w, cold[ ( v, q ) ], pre[ v ] )
    if srv: srv.close()
for where, n in total.items():
    if n > 0: ok( f"P5 {where}: {n} warm answers checked against a cold build" )
    else: no( f"P5 {where}: zero answers checked" )
print( "\nALL PASS" if fails == 0 else f"\n{fails} CHECK(S) FAILED" )
sys.exit( 1 if fails else 0 )
PY

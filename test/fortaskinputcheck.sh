#!/usr/bin/env bash
# fortaskinputcheck.sh — --for=@FILE and --for=- read the task whole (src/fortaskinput.h, lane 9 2026-12-18).
#
# WHY. Agents condense an issue before it reaches --for (arm H: median --for text 16% of the issue); a hook or agent that
# holds the issue in a file should pass the FILE, not shell-quote a document full of quotes, `$`, backticks and newlines.
# And a long task pasted literally is echoed on the root and on every --for= follow-up, which spends page 1's budget:
# a 3.5 KB issue measured a 20 KB page 1 carrying ONE row; the same task as @FILE, 7 KB and 40 rows.
#
# Arms:
#   (A) parity: --for=@F ranks exactly what --for="$(cat F)" ranks (candidates byte-identical), trailing newlines dropped
#       as "$(cat F)" drops them; a task full of shell metacharacters included.
#   (B) --for=- (stdin) ranks exactly what the literal ranks.
#   (C) echo: the root's task= is "@F"; every --for= follow-up spells --for=@F; the file's text appears nowhere on page 1.
#   (D) a pasted follow-up runs: page 1's --for= next= exits 0 and serves page 2.
#   (E) a long task as @F keeps page 1's rows: at least as many rows as the literal, and no more bytes.
#   (F) literal stays literal: "@Override is ignored" (whitespace) ranks as text, its task= verbatim; an ordinary task's
#       task= and next= are its own text (no @ spelling leaks onto a task that did not come from a file).
#   (G) refusals, exit 1 + stderr naming the cause + empty stdout: a missing file; an empty file; --for=- on empty stdin;
#       --for=- beside --from-trace=-, --batch=-, --edit-payload=- and --lsp (each reads stdin itself); --for=- whose stdin
#       read FAILS (a directory as stdin: the read errors, which must not pass for an empty or truncated task).
#   (H) literal replay: a stdin task that reads as the file form (`@geometry.cpp`) echoes as --for=@@geometry.cpp on the root
#       and every follow-up, and that spelling ranks the same literal text (candidates equal), never the file's bytes.
#   (I) CLI only: under --mcp, a startup --for=@F records no echo — an MCP `for` request whose task equals F's text echoes
#       that text on its root, not @F.
#
# Usage: test/fortaskinputcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire test/fortaskinputcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "fortaskinputcheck: BIN=$BIN"
cp -R "$ROOT/test/fixture" "$TMP/fx"
cd "$TMP/fx" || exit 2
export PYTHONDONTWRITEBYTECODE=1
python3 - "$BIN" "$TMP" <<'PY'
import os, re, subprocess, sys
BIN, TMP = sys.argv[1], sys.argv[2]
fail = 0
def ok( m ): print( "  PASS  " + m )
def no( m ):
    global fail; fail = 1; print( "  FAIL  " + m )
def rw( args, stdin = None ):
    p = subprocess.run( [ BIN, "." ] + args, capture_output = True, text = True, input = stdin, timeout = 300 )
    return p.stdout, p.returncode, p.stderr
def cands( x ): return re.findall( r'<cand r="\d+"[^>]*? id="([^"]*)"', x )

# a task a shell would mangle: quotes, $, backticks, a trailing newline pair; long enough that its echo costs page 1
TITLE = "geometry area is wrong for a \"degenerate\" polygon"
LINE = "The helper `area()` returns $NaN when 'points' repeat; see geometry.cpp and app.py, value != 0 && x < y.\n"
TASK = TITLE + "\n" + LINE * 40 + "ZQXTOKEN marks the body\n"
F = os.path.join( TMP, "task.txt" )
open( F, "w" ).write( TASK + "\n\n" )
TASK_STRIPPED = TASK.rstrip( "\n" )
SPELL = "@" + F

# (A) parity with the literal ("$(cat F)" drops trailing newlines)
lit, rcl, _ = rw( [ "--for=" + TASK_STRIPPED, "--format=candidates", "--top-k=30" ] )
at, rca, _ = rw( [ "--for=" + SPELL, "--format=candidates", "--top-k=30" ] )
( ok if rcl == 0 and rca == 0 and cands( lit ) and cands( lit ) == cands( at ) else no )(
    f"(A) --for=@F ranks the literal task's candidates ({len( cands( at ) )} rows, rc {rca})" )
READ = rca == 0 and bool( cands( lit ) ) and cands( lit ) == cands( at )   # arms C and E mean something only once F was read
# (B) stdin
st, rcs, _ = rw( [ "--for=-", "--format=candidates", "--top-k=30" ], stdin = TASK + "\n" )
( ok if rcs == 0 and cands( st ) == cands( lit ) else no )( f"(B) --for=- ranks the literal task's candidates (rc {rcs})" )

# (C) echo
page, rcp, _ = rw( [ "--for=" + SPELL ] )
root = page[: page.find( ">" ) + 1]
( ok if READ and rcp == 0 and f'task="{SPELL}"' in root else no )( "(C) the root's task= is the @FILE spelling" )
fornext = re.findall( r'next="(--for=[^"]*)"', page )
( ok if fornext and all( n.startswith( "--for=" + SPELL ) for n in fornext ) else no )(
    f"(C) every --for= follow-up spells --for=@F ({len( fornext )} next=)" )
( ok if READ and "ZQXTOKEN" not in page and TITLE not in page else no )( "(C) the file's text appears nowhere on page 1" )

# (D) a pasted follow-up runs
paged = [ n for n in fornext if n != "--for=" + SPELL ]
if paged:
    import shlex
    p2, rc2, e2 = rw( shlex.split( paged[0] ) )
    ( ok if rc2 == 0 and p2.startswith( "<" ) and f'task="{SPELL}"' in p2[: p2.find( ">" ) + 1] else no )(
        f"(D) the follow-up '{paged[0][:60]}…' exits 0 and serves a page for the same @F (rc {rc2})" )
else:
    no( "(D) page 1 names no --for=@F follow-up to replay" )

# (E) the long task as @F keeps page 1's rows
def nrows( x ):
    i = x.find( "<sigs" ); j = x.find( "</sigs>", i )
    seg = x[i:j]
    k = seg.find( "<![CDATA[" )
    return len( [ l for l in seg[k + 9:].split( "\n" ) if l.strip() and l.strip() != "]]>" ] ) if k >= 0 else len( re.findall( r"<d ", seg ) )
litpage, _, _ = rw( [ "--for=" + TASK_STRIPPED ] )
( ok if READ and nrows( page ) >= max( 1, nrows( litpage ) ) and len( page ) < len( litpage ) else no )(
    f"(E) @F page 1: {nrows( page )} rows / {len( page )} B vs literal {nrows( litpage )} rows / {len( litpage )} B" )

# (F) literal stays literal
o, rco, _ = rw( [ "--for=@Override is ignored" ] )
( ok if rco == 0 and 'task="@Override is ignored"' in o[: o.find( ">" ) + 1] else no )( "(F) '@Override is ignored' ranks as text (rc %d)" % rco )
o, rco, _ = rw( [ "--for=polygon area" ] )
( ok if rco == 0 and 'task="polygon area"' in o and "@" not in "".join( re.findall( r'next="--for=([^"]*)"', o ) ) else no )(
    "(F) an ordinary task echoes itself, never an @ spelling" )

# (G) refusals
E = os.path.join( TMP, "empty.txt" ); open( E, "w" ).write( "\n\n" )
for name, args, inp, needle in (
        ( "missing file", [ "--for=@" + os.path.join( TMP, "nope.txt" ) ], None, "cannot open" ),
        ( "empty file", [ "--for=@" + E ], None, "empty task" ),
        ( "empty stdin", [ "--for=-" ], "", "empty task" ),
        ( "--from-trace=- claims stdin", [ "--for=-", "--from-trace=-" ], "x\n", "--from-trace=-" ),
        ( "--batch=- claims stdin", [ "--for=-", "--batch=-" ], "x\n", "--batch=-" ),
        ( "--edit-payload=- claims stdin", [ "--for=-", "--edit-payload=-" ], "x\n", "--edit-payload=-" ),
        ( "--lsp claims stdin", [ "--for=-", "--lsp" ], "x\n", "--lsp" ) ):
    o, rc, e = rw( args, inp )
    ( ok if rc == 1 and o == "" and needle in e else no )( f"(G) {name}: exit {rc}, stdout {len( o )} B, stderr names it: {needle in e}" )
# a stdin whose read fails: a directory opened as stdin (read(2) errors with EISDIR)
dfd = os.open( TMP, os.O_RDONLY )
try:
    p = subprocess.run( [ BIN, ".", "--for=-" ], stdin = dfd, capture_output = True, text = True, timeout = 300 )
finally:
    os.close( dfd )
( ok if p.returncode == 1 and p.stdout == "" and "failed part-way" in p.stderr else no )(
    f"(G) a failing stdin read: exit {p.returncode}, stdout {len( p.stdout )} B, stderr names the failed read: {'failed part-way' in p.stderr}" )

# (H) a stdin task that reads as the file form replays as the literal
LIT = "@geometry.cpp"
hs, rch, _ = rw( [ "--for=-", "--limit=1" ], stdin = LIT + "\n" )   # --limit=1: a one-row page names its --for= continuation
hroot = hs[: hs.find( ">" ) + 1]
hnext = re.findall( r'next="(--for=[^"]*)"', hs )
( ok if rch == 0 and 'task="@@geometry.cpp"' in hroot else no )( f"(H) stdin '{LIT}' echoes task=\"@@geometry.cpp\" (rc {rch}; root {hroot[:80]!r})" )
( ok if hnext and all( n.startswith( "--for=@@geometry.cpp" ) for n in hnext ) else no )(
    f"(H) every --for= follow-up spells --for=@@geometry.cpp ({len( hnext )} next=)" )
if hnext:
    import shlex
    h2, rch2, _ = rw( shlex.split( hnext[0] ) )
    ( ok if rch2 == 0 and 'task="@@geometry.cpp"' in h2[: h2.find( ">" ) + 1] else no )(
        f"(H) the follow-up '{hnext[0]}' exits 0 on the same literal (rc {rch2})" )
hc_in, rc1, _ = rw( [ "--for=-", "--format=candidates", "--top-k=30" ], stdin = LIT + "\n" )
hc_esc, rc2, _ = rw( [ "--for=@@geometry.cpp", "--format=candidates", "--top-k=30" ] )
( ok if rc1 == 0 and rc2 == 0 and cands( hc_in ) and cands( hc_in ) == cands( hc_esc ) else no )(
    f"(H) --for=@@geometry.cpp ranks stdin's literal '{LIT}' (rc {rc1}/{rc2}, {len( cands( hc_esc ) )} rows)" )

# (I) CLI only: a server's requests never inherit the startup --for=@F spelling
import json
F2 = os.path.join( TMP, "short.txt" ); open( F2, "w" ).write( "polygon area\n" )
req = json.dumps( { "jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": { "name": "for", "arguments": { "path": ".", "task": "polygon area" } } } )
p = subprocess.run( [ BIN, "--mcp", "--for=@" + F2 ], input = req + "\n", capture_output = True, text = True, timeout = 300 )
mtext = ""
for ln in p.stdout.splitlines():
    try: d = json.loads( ln )
    except Exception: continue
    c = d.get( "result", {} ).get( "content" )
    if c: mtext = c[0].get( "text", "" )
mroot = mtext[: mtext.find( ">" ) + 1]
( ok if 'task="polygon area"' in mroot and "@" + F2 not in mtext else no )(
    f"(I) --mcp --for=@F: a `for` request with F's text echoes the text, not @F (rc {p.returncode}; root {mroot[:80]!r})" )
sys.exit( fail )
PY
rc=$?
[ "$rc" = 0 ] && echo "fortaskinputcheck: PASS" || echo "fortaskinputcheck: FAIL"
exit "$rc"

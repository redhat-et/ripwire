#!/usr/bin/env bash
# mcpbodydedupcheck.sh — R12 (src/mcpbodydedup.h): within one MCP session a body already delivered rides as a repeat note.
#
#   (A) A FRESH session's first pack_task answer serves the key body in full (<b …><![CDATA[…) and carries no rep=.
#   (B) A DIFFERENT call in that session whose answer serves the same body: it is a self-closing note <b … rep="1" rank="1" next="--expand=…"/>, the
#       session-once reading of rep=/rank= rides this answer (before the trailing <about>), and the answer is smaller.
#   (C) A third different call: still rep="1" (a note is not a full delivery), and the reading is NOT repeated.
#   (K) An IDENTICAL repeat of an earlier call (same verb, byte-identical arguments) is answered whole: the agent asked again.
#   (D) A NEW process is a fresh session: its first answer is byte-identical to (A)'s.
#   (E) DETERMINISM: two sessions running the same call sequence produce byte-identical answers, call by call.
#   (F) A body edited between two calls is a different body: served in full again, no rep= on it.
#   (G) RIPWIRE_MCP_BODY_DEDUP=0: the repeat call serves the body in full.
#   (H) Across verbs: a body pack_task delivered is a note in a later explore answer of the same session. (MCP `for` serves
#       signatures only — bundle="sigs", bodies by fetch_body — so it has no body to repeat; it is a dedup verb for the
#       routes that do inline one.)
#   (I) The CLI is unchanged: two --pack-task runs are byte-identical and carry no rep=.
#   (J) Every answer is well-formed XML.
#   (L) CHILD CONTEXT (CodeRabbit #1072): a callee's signature edited between two calls, the caller's body unchanged — the caller
#       is served in full again (its <calls> row changed); the unedited control sequence notes it.
#   (M) A CUT BODY (CodeRabbit #1072): a body capped to lines="1-120/T" and noted later carries next= the DELIVERED range
#       (…:1-120), not the cut's continuation (…:121-T); pasting it serves exactly the text the note stands for.
#   (N) QUOTED (CodeRabbit #1072): in a path with a space, every note's next= shell-splits into ONE argument, and pasting it
#       (decoded from XML, split by shlex) runs and serves a body.
#   (O) A FILE VIEW (CodeRabbit #1072): no verb re-serves an <fv>, so a session's repeat of one is served whole, never noted.
#
# Usage:  bash test/mcpbodydedupcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/mcpbodydedupcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "mcpbodydedupcheck: BIN=$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
unset RIPWIRE_MCP_BODY_DEDUP RIPWIRE_PACK_FILE_VIEW

python3 - "$BIN" "$TMP" <<'PY'
import html, json, os, re, shlex, subprocess, sys, time
import xml.dom.minidom as md
BIN, T = sys.argv[1], sys.argv[2]
fail = 0
def ok( c, m ):
    global fail
    print( ( "  PASS  " if c else "  FAIL  " ) + m )
    fail |= ( not c )

def w( p, s ):
    os.makedirs( os.path.dirname( p ), exist_ok=True )
    open( p, "w" ).write( s )
FX = f"{T}/fx"
w( f"{FX}/src/widgets.py", '''import json


def parse_widget_config(path):
    """Parse the widget config file and return the widget settings."""
    with open(path) as fh:
        return json.load(fh)


def validate_widget_config(cfg):
    """Validate a parsed widget config: every widget needs a name."""
    for widget in cfg.get("widgets", []):
        if "name" not in widget:
            raise ValueError("widget config entry without a name")
    return cfg
''' )
w( f"{FX}/src/pages.py", 'def render_page(title):\n    return "<h1>" + title + "</h1>"\n' )
TASK = "parse widget config"

def session( calls, env=None, edit_before=None ):
    """One stdio server process = one session. calls: [(verb, args)]. edit_before: {call_index: callable} run before that call."""
    e = dict( os.environ ); e.update( env or {} )
    p = subprocess.Popen( [ BIN, "--mcp" ], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, env=e, cwd=FX )
    def rpc( obj ):
        p.stdin.write( json.dumps( obj ) + "\n" ); p.stdin.flush()
        return json.loads( p.stdout.readline() )
    rpc( { "jsonrpc": "2.0", "id": 0, "method": "initialize", "params": { "protocolVersion": "2024-11-05", "capabilities": {}, "clientInfo": { "name": "t", "version": "1" } } } )
    out = []
    for i, ( verb, args ) in enumerate( calls ):
        if edit_before and i in edit_before:
            edit_before[i]()
        a = dict( args ); a.setdefault( "path", FX )
        r = rpc( { "jsonrpc": "2.0", "id": i + 1, "method": "tools/call", "params": { "name": verb, "arguments": a } } )
        out.append( r["result"]["content"][0]["text"] if "result" in r else "ERROR " + json.dumps( r ) )
    p.stdin.close(); p.wait()
    return out

def wf( s ):
    try:
        md.parseString( s ); return True
    except Exception:
        return False
FULL = re.compile( r'<b [^>]*n="parse_widget_config"[^>]*><!\[CDATA\[' )
NOTE = re.compile( r'<b [^>]*n="parse_widget_config"[^>]*rep="(\d+)" rank="(\d+)" next="--expand=[^"]+"/>' )
READING = "<!-- rep=K:"

pt  = ( "pack_task", { "task": TASK } )
pt2 = ( "pack_task", { "task": "parse the widget config file" } )
pt3 = ( "pack_task", { "task": "widget config parse json file" } )
s1 = session( [ pt, pt2, pt3, pt ] )
ok( FULL.search( s1[0] ) and "rep=" not in s1[0], "(A) a fresh session's first answer serves the key body in full, no rep=" )
m = NOTE.search( s1[1] )
ok( m and m.group( 1 ) == "1" and m.group( 2 ) == "1" and not FULL.search( s1[1] ), "(B) a different call serving the same body carries the note rep=\"1\" rank=\"1\" next=…, not the body" )
ok( s1[1].count( READING ) == 1 and s1[1].find( READING ) < s1[1].rfind( "<about " ), "(B) the reading rides the first answer with a note, before <about>" )
ok( len( s1[1] ) < len( s1[0] ), f"(B) the repeat answer is smaller ({len( s1[1] )} < {len( s1[0] )} chars)" )
m3 = NOTE.search( s1[2] )
ok( m3 and m3.group( 1 ) == "1" and READING not in s1[2], "(C) third call: still rep=\"1\", the reading is not repeated" )
ok( FULL.search( s1[3] ) and not NOTE.search( s1[3] ), "(K) an identical repeat of call 1 is answered whole" )

s2 = session( [ pt, pt2, pt3, pt ] )
ok( s2[0] == s1[0], "(D) a new process is a fresh session: its first answer is byte-identical to (A)" )
ok( s2 == s1, "(E) deterministic: the same call sequence gives byte-identical answers in two sessions" )

src = f"{FX}/src/widgets.py"
orig = open( src ).read()
def edit():
    time.sleep( 1.1 )   # a new mtime the server's re-stat sees
    open( src, "w" ).write( orig.replace( "return json.load(fh)", "return json.load(fh) or {}" ) )
s3 = session( [ pt, pt2 ], edit_before={ 1: edit } )
open( src, "w" ).write( orig )
ok( FULL.search( s3[1] ) and not NOTE.search( s3[1] ), "(F) an edited body is a different body: served in full again" )

s4 = session( [ pt, pt2 ], env={ "RIPWIRE_MCP_BODY_DEDUP": "0" } )
ok( FULL.search( s4[1] ) and "rep=" not in s4[1], "(G) RIPWIRE_MCP_BODY_DEDUP=0: the repeat serves the body in full" )

ex = ( "explore", { "task": "parse the widget config file" } )
s5 = session( [ pt, ex ] )
ok( FULL.search( s5[0] ) and NOTE.search( s5[1] ) and not FULL.search( s5[1] ),
    "(H) across verbs: a body pack_task delivered is a note in the session's next explore answer" )

cli = lambda: subprocess.run( [ BIN, ".", "--pack-task=" + TASK ], capture_output=True, text=True, cwd=FX ).stdout
c1, c2 = cli(), cli()
ok( c1 == c2 and "rep=" not in c1 and FULL.search( c1 ), "(I) the CLI is unchanged: deterministic, full body, no rep=" )

# (L) the caller's body is unchanged; only its callee's signature line moves
FXL = f"{T}/fxl"
w( f"{FXL}/src/my loader.py", '''def read_widget_file(path):
    """Read the raw widget settings file."""
    return open(path).read()


def load_widget_settings(path):
    """Load the widget settings from the settings file."""
    text = read_widget_file(path)
    return text.strip()
''' )
w( f"{FXL}/src/pages.py", 'def render_page(title):\n    return "<h1>" + title + "</h1>"\n' )
lsrc = f"{FXL}/src/my loader.py"
lorig = open( lsrc ).read()
def sig_edit():
    time.sleep( 1.1 )
    open( lsrc, "w" ).write( lorig.replace( "def read_widget_file(path):", "def read_widget_file(path, encoding=\"utf-8\"):" ) )
LFULL = re.compile( r'<b [^>]*n="load_widget_settings"[^>]*><!\[CDATA\[' )
LNOTE = re.compile( r'<b [^>]*n="load_widget_settings"[^>]*rep="\d+"' )
lcalls = [ ( "pack_task", { "task": "load widget settings", "path": FXL } ), ( "pack_task", { "task": "load the widget settings file", "path": FXL } ) ]
sl0 = session( lcalls )
sl1 = session( lcalls, edit_before={ 1: sig_edit } )
open( lsrc, "w" ).write( lorig )
ok( LFULL.search( sl0[0] ) and "<calls" in sl0[0] and LNOTE.search( sl0[1] ), "(L) premise: unedited, the caller (with its <calls>) is noted on the second call" )
ok( LFULL.search( sl1[1] ) and not LNOTE.search( sl1[1] ) and 'encoding=' in sl1[1], "(L) a callee's signature edited, the caller's body not: served in full with the new <calls> row" )

# (M)(N) a body capped at 120 lines, in a path with a space
FXM = f"{T}/fxm"
weights = "\n".join( f"    total += widget_weight(cfg, {i})" for i in range( 160 ) )
w( f"{FXM}/src/my widgets.py", f'''import json


def widget_weight(cfg, i):
    """Weight of one widget in the config."""
    return cfg.get(str(i), 0)


def parse_widget_config(path):
    """Parse the widget config file and return the widget settings."""
    cfg = json.load(open(path))
    total = 0
{weights}
    return total
''' )
w( f"{FXM}/src/pages.py", 'def render_page(title):\n    return "<h1>" + title + "</h1>"\n' )
mcalls = [ ( "pack_task", { "task": TASK, "path": FXM } ), ( "pack_task", { "task": "parse the widget config file", "path": FXM } ) ]
sm = session( mcalls )
CUT = re.compile( r'<b [^>]*n="parse_widget_config"[^>]*lines="1-(\d+)/(\d+)"[^>]*><!\[CDATA\[(.*?)\]\]>', re.S )
cut = CUT.search( sm[0] )
mnote = re.search( r'<b [^>]*n="parse_widget_config"[^>]*rep="\d+"[^>]*/>', sm[1] )
ok( cut is not None and mnote is not None, "(M) premise: a capped body (lines=\"1-N/T\") is served, then noted" )
# every note's next=, wherever it sits in the tag, decoded from XML
nexts = lambda doc: [ html.unescape( n.group( 1 ) ) for t in re.findall( r'<b [^>]*rep="\d+"[^>]*/>', doc ) for n in [ re.search( r' next="([^"]*)"', t ) ] if n ]
def replay( nxt, root ):
    argv = shlex.split( nxt )
    r = subprocess.run( [ BIN, "." ] + argv, capture_output=True, text=True, cwd=root )
    m = re.search( r'<(?:b|src) [^>]*><!\[CDATA\[(.*?)\]\]>', r.stdout, re.S )   # --expand may answer a small file whole, as <src>
    return argv, r.returncode, ( m.group( 1 ) if m else None )
if cut and mnote:
    mn = nexts( mnote.group( 0 ) )
    ok( len( mn ) == 1 and mn[0].endswith( f":1-{cut.group( 1 )}'" ) and f":{int( cut.group( 1 ) ) + 1}-" not in mn[0],
        f"(M) the note's next= asks for the delivered lines 1-{cut.group( 1 )}, not the continuation ({mn[0] if mn else 'none'})" )
    if mn:
        argv, rc, text = replay( mn[0], FXM )
        ok( rc == 0 and text == cut.group( 3 ), "(M) pasting it serves exactly the text the note stands for" )
notes_n = [ ( n, FXM ) for n in nexts( sm[1] ) ] + [ ( n, FXL ) for n in nexts( sl0[1] ) ]   # a cut body and a whole one
splits = [ ( n, replay( n, root ) ) for n, root in notes_n ]
ok( notes_n and all( len( a ) == 1 and rc == 0 and text for _, ( a, rc, text ) in splits ),
    f"(N) every note's next= in a spaced path is ONE shell argument that runs and serves a body ({len( notes_n )} notes)" )
pn = nexts( s1[1] )
ok( pn and all( replay( n, FX )[1] == 0 for n in pn ), "(N) and the plain-path note of (B) pastes and runs too" )

# (O) a file view: three task functions in one file make the head concentrate there
FXO = f"{T}/fxo"
w( f"{FXO}/src/widgets.py", open( f"{FX}/src/widgets.py" ).read() + '''

def load_widget_config(path):
    """Load the widget config: parse it, then validate it."""
    return validate_widget_config(parse_widget_config(path))
''' )
w( f"{FXO}/src/pages.py", 'def render_page(title):\n    return "<h1>" + title + "</h1>"\n' )
so = session( [ ( "pack_task", { "task": "parse validate load widget config", "path": FXO } ),
                ( "pack_task", { "task": "load validate parse the widget config file", "path": FXO } ),
                ( "pack_task", { "task": "widget config load validate parse", "path": FXO } ) ] )
FV = re.compile( r'<fv p="[^"]*"[^>]*>.*?</fv>', re.S )
ok( FV.search( so[0] ) and all( FV.search( a ) and not re.search( r'<fv [^>]*rep=', a ) for a in so[1:] ),
    "(O) a file view repeated in a different call is served whole (no verb re-serves it), never noted" )

allans = s1 + s3 + s4 + s5 + sl0 + sl1 + sm + so
ok( all( wf( a ) for a in allans ), f"(J) every one of {len( allans )} answers is well-formed XML" )
sys.exit( fail )
PY
rc=$?
[ $rc -eq 0 ] && echo "mcpbodydedupcheck: PASS" || echo "mcpbodydedupcheck: FAIL"
exit $rc

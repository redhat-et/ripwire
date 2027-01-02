#!/usr/bin/env bash
# packfileviewcheck.sh — R11 (src/packescalate.h): --pack-task serves the key body's FILE when the head concentrates in it.
#
# What must hold, each arm on a generated fixture:
#   (A) CONCENTRATED, SMALL FILE, default (on): <bodies shown="1" total="1" file_view="1"> keeps today's key body <b> as its one
#       direct row, then one <fv whole="1" conc="H/K"> with H >= 3: <v l= e=> runs that are source lines VERBATIM and, with the key
#       body's <kb l= e=/> mark, partition the whole file; the key <b> holds the <kb> lines; the legend defines conc= (the compact
#       term) and the bundle is well-formed XML.
#   (B) CONCENTRATED, LARGE FILE (a budget the file cannot fit): <fv whole="0">, at least one more whole symbol beside the key's
#       <kb>; every <b lines=L-E> run's CDATA equals source lines L..E exactly (never a partial line), and the runs, the <kb> and
#       the <gap>s partition lines 1..N with no overlap and no hole; lines= names exactly the view's runs; shown_syms= counts them.
#   (C) NOT CONCENTRATED (one task row per file), knob on: no <fv>, and the bundle is byte-identical to the knob off.
#   (D) THE KNOB: the view is ON by default (owner 2026-12-18): unset is byte-identical to RIPWIRE_PACK_FILE_VIEW=1, and the
#       opt-out RIPWIRE_PACK_FILE_VIEW=0 on (A) is the old one-key-body bundle (no <fv>).
#   (E) DETERMINISM: two runs of (B) are byte-identical.
#   (G) GIVEN: a --given site in the concentrated file turns the view off (the agent read that file; a site is never served).
#   (F) THE KEY BODY OR NOTHING: when the key body alone does not fit the budget, the view does not fire (two small symbols in its
#       place would drop the row the bundle ranks first) — the bundle is byte-identical to the knob off. (B) serves the key body
#       as one of its runs, and carries syms_total= >= shown_syms= with syms_capped= (the truncation vocabulary's rule).
#   (H) DECORATORS (CodeRabbit #1072): a span starts where the served body does, at the decorator. Whole view: the key <b> holds
#       exactly the <kb> lines (the decorator is not repeated in a <v> run). Partial view: no run and no <kb> starts just after a
#       decorator line (a served symbol is never cut from its decorator).
#   (I) SHARED BOUNDARY LINES (CodeRabbit #1072): a C file whose every task symbol shares its line with another function. A view
#       that fires must not lose source: every function name is in the key <b> or in the view. (The view does not fire here.)
#   (J) PRICED AS SERIALIZED (CodeRabbit #1072): a file whose non-key function is full of "]]>" (each split by the CDATA escape):
#       the bundle's own est_tokens= stays within budget_tokens=; the premise twin (same bytes, "]]x") gets whole="1" there.
#   (P) A LINE-CAPPED KEY (kCappedBodyLines, R11 follow-up): its <b> is cut and says capped="1"; the view still fires and serves the
#       key's whole lines with the rest (whole="1": the whole file verbatim, no <kb> mark); knob off: the capped key body alone.
#   (R) Every fixture invocation exits 0 with output (an invocation that fails would otherwise feed the byte comparisons empty
#       files, which compare equal).
#   (K) THE MEASUREMENT HARNESS (bench/packview, PR #1072 review): --defs gold spans are matched to the gold's OWNER (A.run and
#       B.run in one file never share a span); a failed --defs / --pack-task / --mcp call (non-zero exit, a JSON-RPC error, a
#       missing id) raises instead of scoring its output; the base commit extracts with no shell (paths holding ' " $( ) work);
#       summarize.py reads strict (all gold) against the FULL gold count, over fully located tasks, and counts rc!=0 as errored.
#
# Usage:  bash test/packfileviewcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/packfileviewcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" packfileviewcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "packfileviewcheck: BIN=$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
unset RIPWIRE_PACK_FILE_VIEW

python3 - "$TMP" <<'PY'
import os, sys
t = sys.argv[1]
def w( p, s ):
    os.makedirs( os.path.dirname( p ), exist_ok=True )
    open( p, "w" ).write( s )
conc = '''import json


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


def load_widget_config(path):
    """Load the widget config: parse it, then validate it."""
    return validate_widget_config(parse_widget_config(path))
'''
other = '''def render_page(title):
    return "<h1>" + title + "</h1>"


def count_items(items):
    return len(items)
'''
w( f"{t}/a/src/widgets.py", conc )
w( f"{t}/a/src/pages.py", other )
filler = "".join( f'''

def unrelated_helper_{i}(x):
    """Bookkeeping step {i} for the report totals."""
    total = 0
    for k in range(x):
        total += k * {i}
    return total
''' for i in range( 120 ) )
w( f"{t}/b/src/widgets.py", conc + filler )
w( f"{t}/b/src/pages.py", other )
huge = "\n".join( f"    settings['k{i}'] = cfg.get('k{i}', {i})" for i in range( 260 ) )
# both bodies that can rank first on this task (load_ and parse_widget_config) made too big for the budget, so the key is too big
w( f"{t}/d/src/widgets.py", conc.replace( "    return validate_widget_config(parse_widget_config(path))",
                                          "    cfg = validate_widget_config(parse_widget_config(path))\n    settings = {}\n" + huge + "\n    return settings" )
                                 .replace( "        return json.load(fh)", "        cfg = json.load(fh)\n    settings = {}\n" + huge + "\n    return settings" ) + filler )
w( f"{t}/d/src/pages.py", other )
mid = "\n".join( f"    settings['k{i}'] = cfg.get('k{i}', {i})" for i in range( 150 ) )
w( f"{t}/q/src/widgets.py", conc.replace( "    return validate_widget_config(parse_widget_config(path))",
                                          "    cfg = validate_widget_config(parse_widget_config(path))\n    settings = {}\n" + mid + "\n    return settings" )
                                 .replace( "        return json.load(fh)", "        cfg = json.load(fh)\n    settings = {}\n" + mid + "\n    return settings" ) )
w( f"{t}/q/src/pages.py", other )
w( f"{t}/c/src/parse.py", 'def parse_widget_config(path):\n    """Parse the widget config file."""\n    return open(path).read()\n' )
w( f"{t}/c/src/check.py", 'def validate_widget_config(cfg):\n    """Validate a widget config."""\n    return cfg\n' )
w( f"{t}/c/src/load.py", 'def load_widget_config(path):\n    """Load the widget config."""\n    return path\n' )
w( f"{t}/c/src/pages.py", other )
# (H) every function decorated; e small (whole view), f with decorated filler (partial view)
dec = conc.replace( "import json\n", "from functools import lru_cache\nimport json\n" ).replace( "\ndef ", "\n@lru_cache(maxsize=None)\ndef " )
w( f"{t}/e/src/widgets.py", dec )
w( f"{t}/e/src/pages.py", other )
w( f"{t}/f/src/widgets.py", dec + filler.replace( "\ndef ", "\n@lru_cache(maxsize=None)\ndef " ) )
w( f"{t}/f/src/pages.py", other )
# (I) every task function shares its line with a spare one
w( f"{t}/h/src/widgets.c", "int parse_widget_config(const char *path){ return path != 0; } int spare_alpha(void){ return 1; }\n\n"
                           "int validate_widget_config(int cfg){ return cfg > 0; } int spare_beta(void){ return 2; }\n\n"
                           "int load_widget_config(const char *path){ return validate_widget_config(parse_widget_config(path)); } "
                           "int spare_gamma(void){ return 3; }\n" )
w( f"{t}/h/src/pages.c", "int render_page(int t){ return t; }\n" )
# (J) a non-key function of CDATA terminators, and its byte-for-byte twin without them
marks = "\n".join( f'    out.append("]]>]]>]]>]]>{i}")' for i in range( 60 ) )
mfile = conc + f'''

def widget_markers():
    """Markers for the report."""
    out = []
{marks}
    return out
'''
w( f"{t}/m/src/widgets.py", mfile )
w( f"{t}/m/src/pages.py", other )
w( f"{t}/mx/src/widgets.py", mfile.replace( "]]>", "]]x" ) )
w( f"{t}/mx/src/pages.py", other )
PY

TASK="parse validate load widget config"
run(){ ( cd "$TMP/$1" && "$BIN" . --pack-task="$TASK" "${@:2}" 2>/dev/null ); }
# cap NAME FIXTURE ARGS…: the bundle to $TMP/NAME, its exit status to $TMP/NAME.rc (arm R reads every one)
CAPS=""
cap(){ local name="$1"; shift; run "$@" > "$TMP/$name"; echo $? > "$TMP/$name.rc"; CAPS="$CAPS $name"; }
RIPWIRE_PACK_FILE_VIEW=0 cap a_off   a
                         cap a_unset a
RIPWIRE_PACK_FILE_VIEW=1 cap a_on    a
RIPWIRE_PACK_FILE_VIEW=1 cap b_on    b --token-budget=1800
RIPWIRE_PACK_FILE_VIEW=1 cap b_on2   b --token-budget=1800
RIPWIRE_PACK_FILE_VIEW=0 cap c_off   c
RIPWIRE_PACK_FILE_VIEW=0 cap d_off   d --token-budget=1800
RIPWIRE_PACK_FILE_VIEW=1 cap d_on    d --token-budget=1800
RIPWIRE_PACK_FILE_VIEW=0 cap g_off   a --given=src/widgets.py:parse_widget_config
RIPWIRE_PACK_FILE_VIEW=1 cap g_on    a --given=src/widgets.py:parse_widget_config
RIPWIRE_PACK_FILE_VIEW=1 cap c_on    c
RIPWIRE_PACK_FILE_VIEW=1 cap e_on    e
RIPWIRE_PACK_FILE_VIEW=1 cap f_on    f --token-budget=2400
RIPWIRE_PACK_FILE_VIEW=1 cap h_on    h
RIPWIRE_PACK_FILE_VIEW=1 cap m_on    m --token-budget=3200
RIPWIRE_PACK_FILE_VIEW=1 cap mx_on   mx --token-budget=3200
RIPWIRE_PACK_FILE_VIEW=0 cap q_off   q --token-budget=16000
                         cap q_on    q --token-budget=16000
                         cap q_part  q --token-budget=10000
RFAIL=0
for n in $CAPS; do
    [ "$( cat "$TMP/$n.rc" )" = 0 ] || { echo "  FAIL  (R) fixture invocation $n exited $( cat "$TMP/$n.rc" )"; RFAIL=1; }
done
[ $RFAIL -eq 0 ] && echo "  PASS  (R) every fixture invocation exited 0"

python3 - "$TMP" $CAPS <<'PY'
import re, sys
t = sys.argv[1]
fail = 0
def ok( c, m ):
    global fail
    print( ( "  PASS  " if c else "  FAIL  " ) + m )
    fail |= ( not c )
rd = lambda n: open( f"{t}/{n}" ).read()
import xml.dom.minidom as md
def wf( s ):
    try:
        md.parseString( s ); return True
    except Exception:
        return False

a, b, c_off, c_on = rd( "a_on" ), rd( "b_on" ), rd( "c_off" ), rd( "c_on" )
src_a = rd( "a/src/widgets.py" )
src_b = rd( "b/src/widgets.py" )

def srclines( src ):
    ls = src.split( "\n" )
    return ls[:-1] if src.endswith( "\n" ) else ls
def span( src, l, e ):
    return "".join( x + "\n" for x in srclines( src )[ l - 1 : e ] )
KEYB = r'<bodies [^>]*file_view="1">\s*<b t="[^"]*" l="\d+" p="src/widgets.py" n="([A-Za-z_]+)"[^>]*><!\[CDATA\[(.*?)\]\]>'

# (A)
fv = re.findall( r'<fv (p="[^>]*)>(.*?)</fv>', a, re.S )   # p=" skips the legend's own <fv p= …> spelling
ok( len( fv ) == 1 and 'whole="1"' in fv[0][0], f"(A) one <fv whole=\"1\"> served ({len( fv )} found)" )
kb = re.search( KEYB, a, re.S )
ok( kb is not None, "(A) the key body rides first, as today's <b n=> in widgets.py (direct child of <bodies>)" )
if fv:
    m = re.search( r'conc="(\d+)/(\d+)"', fv[0][0] )
    ok( m and int( m.group( 1 ) ) >= 3, f"(A) conc= names >= 3 head rows in the file ({m.group( 0 ) if m else 'absent'})" )
    inner = fv[0][1]
    vs = [ ( int( l ), int( e ), body ) for l, e, body in re.findall( r'<v l="(\d+)" e="(\d+)"><!\[CDATA\[(.*?)\]\]></v>', inner, re.S ) ]
    km = re.search( r'<kb l="(\d+)" e="(\d+)"/>', inner )
    ok( km is not None and len( vs ) >= 1, "(A) the rest of the file: <v> runs around the key body's <kb l= e=/>" )
    if km:
        kl, ke = int( km.group( 1 ) ), int( km.group( 2 ) )
        ok( all( body == span( src_a, l, e ) for l, e, body in vs ), "(A) every <v l=L e=E> is source lines L..E verbatim" )
        cover = sorted( [ ( l, e ) for l, e, _ in vs ] + [ ( kl, ke ) ] )
        tiles = all( cover[ i ][1] + 1 == cover[ i + 1 ][0] for i in range( len( cover ) - 1 ) )
        ok( cover[0][0] == 1 and cover[-1][1] == len( srclines( src_a ) ) and tiles, "(A) <v> runs + <kb> partition the file: the whole file is served" )
        ok( kb is not None and span( src_a, kl, ke ).strip() == kb.group( 2 ).strip(), "(A) the key body's <b> holds exactly the <kb> lines" )
ok( re.search( r'<bodies shown="1" total="1" capped="0" file_view="1">', a ) is not None, "(A) <bodies shown=1 total=1 file_view=\"1\">: one <b> row, the key" )
ok( "conc=H/K" in a, "(A) the legend defines conc= (present-only compact term)" )
ok( wf( a ), "(A) well-formed XML" )

# (B)
m = re.search( r'<fv (p="[^>]*)>(.*?)</fv>', b, re.S )
ok( m is not None and 'whole="0"' in m.group( 1 ), "(B) a <fv whole=\"0\"> view is served under the small budget" )
ok( re.search( KEYB, b, re.S ) is not None, "(B) the key body rides first, as today's <b n=> in widgets.py" )
if m:
    attrs, inner = m.group( 1 ), m.group( 2 )
    n = len( srclines( src_b ) )
    runs = [ ( int( l ), int( e ), body ) for l, e, body in re.findall( r'<b [^>]*lines="(\d+)-(\d+)"><!\[CDATA\[(.*?)\]\]></b>', inner, re.S ) ]
    gaps = [ ( int( l ), int( e ) ) for l, e in re.findall( r'<gap l="(\d+)" e="(\d+)"/>', inner ) ]
    kbs  = [ ( int( l ), int( e ) ) for l, e in re.findall( r'<kb l="(\d+)" e="(\d+)"/>', inner ) ]
    ok( len( runs ) >= 1 and len( kbs ) == 1, f"(B) at least one more whole symbol beside the key's <kb> ({len( runs )} runs, {len( kbs )} kb)" )
    exact = all( body == span( src_b, l, e ) for l, e, body in runs )
    ok( exact, "(B) every <b lines=L-E> run's CDATA is source lines L..E exactly (whole lines only)" )
    cover = sorted( [ ( l, e ) for l, e, _ in runs ] + gaps + kbs )
    tiles = all( cover[ i ][1] + 1 == cover[ i + 1 ][0] for i in range( len( cover ) - 1 ) )
    ok( cover and cover[0][0] == 1 and cover[-1][1] == n and tiles, f"(B) the runs, <kb> and <gap>s partition lines 1..{n} (no overlap, no hole)" )
    lm = re.search( r'lines="([^"]*)/(\d+)"', attrs )
    ok( lm and lm.group( 1 ) == ",".join( f"{l}-{e}" for l, e, _ in runs ) and int( lm.group( 2 ) ) == n, "(B) lines= names exactly the view's runs, /N the file's lines" )
    sm = re.search( r'shown_syms="(\d+)"', attrs )
    ok( sm and int( sm.group( 1 ) ) == len( runs ), "(B) shown_syms= counts the view's runs" )
    ok( '<bodies shown="1" total="1"' in b, "(B) <bodies shown= total=> count its own <b> row, the key body" )
    ok( wf( b ), "(B) well-formed XML" )
    tm = re.search( r'syms_total="(\d+)" syms_capped="([01])"', attrs )
    ok( tm and sm and int( tm.group( 1 ) ) >= int( sm.group( 1 ) ), "(F) syms_total= >= shown_syms=, with syms_capped=" )
# (F)
d_on, d_off = rd( "d_on" ), rd( "d_off" )
ok( "<fv p=" not in d_on and d_on == d_off, "(F) a key body too big for the budget: no view, byte-identical to the knob off" )
# (G)
ok( "<fv p=" not in rd( "g_on" ) and rd( "g_on" ) == rd( "g_off" ), "(G) a --given site in the file: no view, byte-identical to the knob off" )
# (C)
ok( "<fv " not in c_on and c_on == c_off, "(C) a spread head: no <fv>, byte-identical to the knob off" )
# (D)
ok( rd( "a_unset" ) == rd( "a_on" ), "(D) unset is byte-identical to RIPWIRE_PACK_FILE_VIEW=1 (default on)" )
ok( "<fv " not in rd( "a_off" ) and "<b t=" in rd( "a_off" ), "(D) =0 opts out: the one-key-body bundle, no <fv>" )
# (P) the key body is LINE-CAPPED (kCappedBodyLines): its <b> is cut, and the view serves the key's whole lines with the rest
q_on, q_off = rd( "q_on" ), rd( "q_off" )
src_q = rd( "q/src/widgets.py" )
ok( re.search( r'<bodies shown="1" total="1" capped="1" file_view="1">', q_on ) is not None, "(P) a line-capped key: <bodies capped=\"1\" file_view=\"1\"> (the cut stays disclosed)" )
ok( "<fv p=" not in q_off and "capped=\"1\"" in q_off, "(P) knob off: the capped key body alone, no view" )
mh = re.search( r'<fv (p="[^>]*)>(.*?)</fv>', q_on, re.S )
if mh:
    vs = [ ( int( l ), int( e ), body ) for l, e, body in re.findall( r'<v l="(\d+)" e="(\d+)"><!\[CDATA\[(.*?)\]\]></v>', mh.group( 2 ), re.S ) ]
    ok( 'whole="1"' in mh.group( 1 ) and "<kb " not in mh.group( 2 ) and len( vs ) == 1 and vs[0][0] == 1 and vs[0][1] == len( srclines( src_q ) )
        and vs[0][2] == span( src_q, 1, len( srclines( src_q ) ) ), "(P) the view is the whole file verbatim, key lines included, no <kb> mark" )
else:
    ok( False, "(P) a line-capped key in a concentrated file still gets its view" )
ok( wf( q_on ), "(P) well-formed XML" )
# (P) partial: a capped key with too little room for the whole file is a run of a whole="0" view; syms_total= counts it (the file's
#     three functions), so shown_syms= <= syms_total= and syms_capped= says one was left out (CodeRabbit #1073)
q_part = rd( "q_part" )
mp = re.search( r'<fv [^>]*whole="0" shown_syms="(\d+)" syms_total="(\d+)" syms_capped="([01])"', q_part )
mb = re.search( r'est_tokens="(\d+)" budget_tokens="(\d+)"', q_part )
ok( mp is not None and int( mp.group( 2 ) ) == 3 and int( mp.group( 1 ) ) <= 3 and ( mp.group( 3 ) == "1" ) == ( int( mp.group( 1 ) ) < 3 ),
    "(P) capped key, partial view: syms_total=3 counts the key, shown_syms <= syms_total, syms_capped agrees (%s)" % ( mp.groups() if mp else None, ) )
ok( mb is not None and int( mb.group( 1 ) ) <= int( mb.group( 2 ) ) and wf( q_part ), "(P) capped key, partial view: within budget, well-formed" )
# (E)
ok( b == rd( "b_on2" ), "(E) deterministic: two runs of (B) are byte-identical" )
# (H)
def view( doc ):
    m = re.search( r'<fv (p="[^>]*)>(.*?)</fv>', doc, re.S )
    return ( m.group( 1 ), m.group( 2 ) ) if m else ( None, None )
e_doc, src_e = rd( "e_on" ), rd( "e/src/widgets.py" )
eattrs, einner = view( e_doc )
ekb, ekey = re.search( r'<kb l="(\d+)" e="(\d+)"/>', einner or "" ), re.search( KEYB, e_doc, re.S )
ok( eattrs is not None and 'whole="1"' in eattrs and ekb and ekey, "(H) premise: the decorated small file gets a whole view after its key <b>" )
if ekb and ekey:
    ok( span( src_e, int( ekb.group( 1 ) ), int( ekb.group( 2 ) ) ).strip() == ekey.group( 2 ).strip() and ekey.group( 2 ).startswith( "@" ),
        "(H) whole view: the key <b> holds exactly the <kb> lines, decorator included (no decorator repeated in a <v> run)" )
f_doc, src_f = rd( "f_on" ), rd( "f/src/widgets.py" )
fattrs, finner = view( f_doc )
fl = srclines( src_f )
starts = [ int( l ) for l in re.findall( r'<b [^>]*lines="(\d+)-\d+">', finner or "" ) ] + [ int( l ) for l in re.findall( r'<kb l="(\d+)"', finner or "" ) ]
ok( fattrs is not None and 'whole="0"' in fattrs and len( starts ) >= 2, f"(H) premise: the decorated large file gets a partial view with a run beside the <kb> ({len( starts )} starts)" )
ok( all( l < 2 or not fl[ l - 2 ].lstrip().startswith( "@" ) for l in starts ), "(H) partial view: no run and no <kb> starts just after a decorator line" )
# (I)
h_doc = rd( "h_on" )
hkey = re.search( r'<bodies [^>]*>\s*<b t="[^"]*" l="\d+" p="src/widgets.c" n="([a-z_]+)"[^>]*><!\[CDATA\[(.*?)\]\]>', h_doc, re.S )
ok( hkey is not None and hkey.group( 1 ) in ( "parse_widget_config", "validate_widget_config", "load_widget_config" ),
    "(I) premise: the key body is a task function, which shares its line with a spare one" )
_, hinner = view( h_doc )
served = ( hkey.group( 2 ) if hkey else "" ) + "".join( re.findall( r'<!\[CDATA\[(.*?)\]\]>', hinner or "", re.S ) )
ok( hinner is None or all( n in served for n in ( "spare_alpha", "spare_beta", "spare_gamma" ) ),
    "(I) a view never drops source sharing the key's line (every function is in the key <b> or the view, or no view fires)" )
# (J)
def priced( doc ):
    e, b = re.search( r'est_tokens="(\d+)"', doc ), re.search( r'budget_tokens="(\d+)"', doc )
    return ( int( e.group( 1 ) ), int( b.group( 1 ) ) ) if e and b else ( None, None )
mxattrs, _ = view( rd( "mx_on" ) )
ok( mxattrs is not None and 'whole="1"' in mxattrs, "(J) premise: the terminator-free twin gets whole=\"1\" at this budget" )
est, bud = priced( rd( "m_on" ) )
ok( est is not None and est <= bud, f"(J) the ]]>-laden file's bundle stays within its budget (est_tokens={est} budget_tokens={bud})" )
ok( wf( rd( "m_on" ) ) and wf( e_doc ) and wf( f_doc ) and wf( h_doc ), "(H)(I)(J) well-formed XML" )
# (R)
empty = [ n for n in sys.argv[2:] if not rd( n ).strip() ]
ok( len( sys.argv ) > 2 and not empty, f"(R) every one of {len( sys.argv ) - 2} fixture invocations wrote output" + ( f" (empty: {' '.join( empty )})" if empty else "" ) )
sys.exit( fail )
PY
rc=$?
# (K)
mkdir -p "$TMP/kh"
python3 -I - "$ROOT/bench/packview" "$BIN" "$TMP/kh" <<'PY' >"$TMP/kh.txt" 2>"$TMP/kh.err"
# (K) the R11/R12 measurement harness (bench/packview, PR #1072 review). argv: BENCHDIR BIN WORKDIR
import json, os, subprocess, sys, types
bench, binp, work = sys.argv[1:4]
sys.path.insert( 0, bench )
import run_packview as rp
def say( tag, cond, detail="" ):
    print( "%s %s %s" % ( tag, "ok" if cond else "BAD", detail ) )
def raises( f ):
    try:
        f()
    except Exception as ex:
        return repr( ex )[:120]
    return None
fx = os.path.join( work, "fx" ); os.makedirs( fx )
open( os.path.join( fx, "mod.py" ), "w" ).write( "class A:\n    def run(self):\n        return 1\n\n\nclass B:\n    def run(self):\n        return 2\n\n\ndef run():\n    return 3\n" )
open( os.path.join( fx, "nest.py" ), "w" ).write( "class Outer:\n    class Inner:\n        def go(self):\n            return 1\n\n\ndef f():\n    def inner():\n        return 2\n    return inner\n" )
env = dict( os.environ, RIPWIRE_CACHE_DIR=os.path.join( work, "cache" ) )
gold = [ "mod.py:A.run", "mod.py:B.run", "mod.py:run", "nest.py:Outer.Inner.go", "nest.py:f.inner", "mod.py:nosuch" ]
sp = rp.gold_spans( binp, fx, gold, env )
want = { "mod.py:A.run": [ ( "mod.py", 2, 3 ) ], "mod.py:B.run": [ ( "mod.py", 7, 8 ) ], "mod.py:run": [ ( "mod.py", 11, 12 ) ],
         "nest.py:Outer.Inner.go": [ ( "nest.py", 3, 4 ) ], "nest.py:f.inner": [ ( "nest.py", 8, 9 ) ], "mod.py:nosuch": [] }
say( "K1", sp == want, "spans %r" % ( sp, ) )
# every name of the call undefined: --defs exits 1 with found="0", which is an answer (nothing located), not a failure
e = raises( lambda: rp.gold_spans( binp, fx, [ "mod.py:nosuch" ], env ) )
say( "K1none", e is None, "raised %s" % e )
fake = os.path.join( work, "fake" )
def fake_bin( body ):
    open( fake, "w" ).write( "#!/bin/sh\n" + body + "\n" )
    os.chmod( fake, 0o755 )
    return fake
e = raises( lambda: rp.gold_spans( fake_bin( "echo boom >&2; exit 3" ), fx, [ "mod.py:run" ], env ) )
say( "K2", e is not None, "a failed --defs raised: %s" % e )
err = json.dumps( { "jsonrpc": "2.0", "id": 2, "error": { "code": -32000, "message": "x" } } )
ok0 = json.dumps( { "jsonrpc": "2.0", "id": 0, "result": {} } )
ok1 = json.dumps( { "jsonrpc": "2.0", "id": 1, "result": { "content": [ { "type": "text", "text": "<a/>" } ] } } )
e1 = raises( lambda: rp.mcp_session( fake_bin( "cat >/dev/null; printf '%s\\n%s\\n%s\\n' '" + ok0 + "' '" + ok1 + "' '" + err + "'" ), fx, [ "t1", "t2" ], env ) )
e2 = raises( lambda: rp.mcp_session( fake_bin( "cat >/dev/null; exit 1" ), fx, [ "t1" ], env ) )
e3 = raises( lambda: rp.mcp_session( fake_bin( "cat >/dev/null; printf '%s\\n' '" + ok0 + "'" ), fx, [ "t1" ], env ) )
say( "K3", None not in ( e1, e2, e3 ), "error id / exit 1 / missing id raised: %s | %s | %s" % ( e1, e2, e3 ) )
a = types.SimpleNamespace( bin=fake_bin( "echo '<x/>'; exit 2" ), budgets=[ 6000 ] )
e = raises( lambda: rp.r11_arms( a, fx, "task", [], {}, env, {} ) )
say( "K4", e is not None, "a failed --pack-task raised: %s" % e )
repo = os.path.join( work, "it's \"q\" $(x)", "repo" ); os.makedirs( repo )
g = lambda *x: subprocess.run( [ "git", "-C", repo, "-c", "user.name=d", "-c", "user.email=d@example.invalid", "-c", "commit.gpgsign=false", *x ],
                                check=True, capture_output=True, text=True ).stdout.strip()
g( "init", "-q" ); open( os.path.join( repo, "x.py" ), "w" ).write( "x = 1\n" ); g( "add", "-A" ); g( "commit", "-q", "-m", "c" )
tree = os.path.join( work, "tree's" ); os.makedirs( tree )
ext = getattr( rp, "extract", None )
r1 = ext( repo, g( "rev-parse", "HEAD" ), tree ) if ext else "no extract()"
os.makedirs( os.path.join( work, "t2" ) )
r2 = ext( repo, "0" * 40, os.path.join( work, "t2" ) ) if ext else None
say( "K5", r1 is None and os.path.isfile( os.path.join( tree, "x.py" ) ) and r2 is not None and "git archive rc=" in r2,
     "quoted paths: %r; bad commit: %r" % ( r1, r2 ) )
arm = lambda c, rc=0: { "complete": c, "est": 100, "fv": None, "gold_file_whole": False, "rc": rc, "bytes": 1 }
recs = [ { "id": "partial", "gold": 2, "gold_located": 1, "off6000": arm( 1 ), "on6000": arm( 1 ) },
         { "id": "full", "gold": 1, "gold_located": 1, "off6000": arm( 0 ), "on6000": arm( 1 ) },
         { "id": "failed", "gold": 1, "gold_located": 1, "off6000": arm( 1, rc=1 ), "on6000": arm( 1 ) } ]
jl = os.path.join( work, "s.jsonl" )
open( jl, "w" ).write( "".join( json.dumps( r ) + "\n" for r in recs ) )
out = subprocess.run( [ sys.executable, os.path.join( bench, "summarize.py" ), jl ], capture_output=True, text=True ).stdout
say( "K6", "| 6000 | off | 0/1 (0.0%)" in out and "| 6000 | on | 1/1 (100.0%)" in out and ", 1 errored," in out,
     "summary %r" % out[:300] )
PY
[ -s "$TMP/kh.txt" ] || { echo "  FAIL  (K) harness checks did not run: $( tail -c 300 "$TMP/kh.err" )"; rc=1; }
while read -r tag verdict detail; do
    if [ "$verdict" = ok ]; then echo "  PASS  (K) $tag"; else echo "  FAIL  (K) $tag: $( printf '%s' "$detail" | head -c 400 )"; rc=1; fi
done <"$TMP/kh.txt"
[ "$( grep -c ' ok ' "$TMP/kh.txt" )" -eq 7 ] || { echo "  FAIL  (K) expected 7 ok lines"; rc=1; }
[ $RFAIL -eq 0 ] || rc=1
[ $rc -eq 0 ] && echo "packfileviewcheck: PASS" || echo "packfileviewcheck: FAIL"
exit $rc

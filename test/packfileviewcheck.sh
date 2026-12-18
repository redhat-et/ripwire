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
#
# Usage:  bash test/packfileviewcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/packfileviewcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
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
w( f"{t}/e/src/widgets.py", conc.replace( "    return validate_widget_config(parse_widget_config(path))",
                                          "    cfg = validate_widget_config(parse_widget_config(path))\n    settings = {}\n" + mid + "\n    return settings" )
                                 .replace( "        return json.load(fh)", "        cfg = json.load(fh)\n    settings = {}\n" + mid + "\n    return settings" ) )
w( f"{t}/e/src/pages.py", other )
w( f"{t}/c/src/parse.py", 'def parse_widget_config(path):\n    """Parse the widget config file."""\n    return open(path).read()\n' )
w( f"{t}/c/src/check.py", 'def validate_widget_config(cfg):\n    """Validate a widget config."""\n    return cfg\n' )
w( f"{t}/c/src/load.py", 'def load_widget_config(path):\n    """Load the widget config."""\n    return path\n' )
w( f"{t}/c/src/pages.py", other )
PY

TASK="parse validate load widget config"
run(){ ( cd "$TMP/$1" && "$BIN" . --pack-task="$TASK" "${@:2}" 2>/dev/null ); }
RIPWIRE_PACK_FILE_VIEW=0 run a          > "$TMP/a_off"
run a                                   > "$TMP/a_unset"
RIPWIRE_PACK_FILE_VIEW=1 run a          > "$TMP/a_on"
RIPWIRE_PACK_FILE_VIEW=1 run b --token-budget=1800 > "$TMP/b_on"
RIPWIRE_PACK_FILE_VIEW=1 run b --token-budget=1800 > "$TMP/b_on2"
RIPWIRE_PACK_FILE_VIEW=0 run c          > "$TMP/c_off"
RIPWIRE_PACK_FILE_VIEW=0 run d --token-budget=1800 > "$TMP/d_off"
RIPWIRE_PACK_FILE_VIEW=1 run d --token-budget=1800 > "$TMP/d_on"
RIPWIRE_PACK_FILE_VIEW=0 run a --given=src/widgets.py:parse_widget_config > "$TMP/g_off"
RIPWIRE_PACK_FILE_VIEW=1 run a --given=src/widgets.py:parse_widget_config > "$TMP/g_on"
RIPWIRE_PACK_FILE_VIEW=1 run c          > "$TMP/c_on"
RIPWIRE_PACK_FILE_VIEW=0 run e --token-budget=16000 > "$TMP/e_off"
run e --token-budget=16000 > "$TMP/e_on"

python3 - "$TMP" <<'PY'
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
        ok( kb is not None and span( src_a, kl, ke ).strip() in kb.group( 2 ), "(A) the key body's <b> holds the <kb> lines" )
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
# (H) the key body is LINE-CAPPED (kCappedBodyLines): its <b> is cut, and the view serves the key's whole lines with the rest
e_on, e_off = rd( "e_on" ), rd( "e_off" )
src_e = rd( "e/src/widgets.py" )
ok( re.search( r'<bodies shown="1" total="1" capped="1" file_view="1">', e_on ) is not None, "(H) a line-capped key: <bodies capped=\"1\" file_view=\"1\"> (the cut stays disclosed)" )
ok( "<fv p=" not in e_off and "capped=\"1\"" in e_off, "(H) knob off: the capped key body alone, no view" )
mh = re.search( r'<fv (p="[^>]*)>(.*?)</fv>', e_on, re.S )
if mh:
    vs = [ ( int( l ), int( e ), body ) for l, e, body in re.findall( r'<v l="(\d+)" e="(\d+)"><!\[CDATA\[(.*?)\]\]></v>', mh.group( 2 ), re.S ) ]
    ok( 'whole="1"' in mh.group( 1 ) and "<kb " not in mh.group( 2 ) and len( vs ) == 1 and vs[0][0] == 1 and vs[0][1] == len( srclines( src_e ) )
        and vs[0][2] == span( src_e, 1, len( srclines( src_e ) ) ), "(H) the view is the whole file verbatim, key lines included, no <kb> mark" )
else:
    ok( False, "(H) a line-capped key in a concentrated file still gets its view" )
ok( wf( e_on ), "(H) well-formed XML" )
# (E)
ok( b == rd( "b_on2" ), "(E) deterministic: two runs of (B) are byte-identical" )
sys.exit( fail )
PY
rc=$?
[ $rc -eq 0 ] && echo "packfileviewcheck: PASS" || echo "packfileviewcheck: FAIL"
exit $rc

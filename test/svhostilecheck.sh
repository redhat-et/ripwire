#!/usr/bin/env bash
# svhostilecheck.sh — hostile SystemVerilog keeps every output well-formed (the OPTIONAL grammar,
# -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON).
#
# test/hostilecheck.sh and test/utf8scrubcheck.sh feed hostile content through the default grammars; neither
# holds a .sv file. This gate does it for SystemVerilog, where such input is ordinary: Latin-1 comments,
# escaped identifiers that hold almost any byte, generated netlists on one line, huge macros.
#
# The tree is written at run time (raw bytes, and one 2 MB line), one hostile shape per file:
#   bytes.sv         0xE9 / 0xFF in comments, a string and an escaped identifier; "</m>" in a string
#   escaped.sv       module names made of XML metacharacters, a quote and 0xFF
#   deep_*.sv        250 nested begin..end, generate-if blocks, and ifs
#   macro.svh        a 10,000-line `define with continuations; header.sv uses a macro in a module header
#   open_*.sv        a block comment and a string that never close
#   netlist.v        a 2 MB netlist on one line
#   include.sv       `include of a file that does not exist, and of itself
#
#   (P) premise — the binary names the grammar, every file is indexed, and the symbols written before and after
#                 each hostile part are found. A build without the grammar would otherwise pass every other arm.
#   (X) XML     — exit 0, xmllint-clean, valid UTF-8, and the hostile text is in the answer, scrubbed and escaped.
#   (J) JSON    — --json, one MCP tools/call, and the NODES literal of --html: each parses.
#   (D) health  — --skipped names every file whose parse the grammar could not vouch for.
#   (W) cache   — a warm run answers byte for byte what the cold run did.
#
# Pinned as is (queries/systemverilog/tags.scm says so): an escaped identifier is not a symbol. It shows as the
# scope of what it holds.
#
# SVCHECK_EXPECT is test/svcheck.sh's switch: `on` makes a build without the grammar a FAILURE; unset, the gate
# prints one SKIP line there and exits 0 (svcheck.sh's OFF arm covers what a default build says about .sv).
#
# Usage:  SVCHECK_EXPECT=on bash test/svhostilecheck.sh build-sv/ripwire

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "svhostilecheck: no ripwire binary at $BIN — build first"; exit 2; }
for tool in xmllint iconv python3; do
    command -v "$tool" >/dev/null 2>&1 || { echo "svhostilecheck: $tool required"; exit 2; }
done
echo "svhostilecheck: BIN=$BIN"

# run OUT ARGS… — stdout to OUT, at most 120 s; the exit status is ripwire's own (142 = the time ran out).
run() { local out="$1"; shift; python3 -c 'import os,signal,sys; signal.alarm( 120 ); os.execv( sys.argv[1], sys.argv[1:] )' "$BIN" "$@" >"$out" 2>"$TMP/err"; }

# Only a binary that answers --version as ripwire may take the SKIP below: a broken one must fail.
run "$TMP/version" --version || { no "premise: --version failed: exit $?: $( head -c 300 "$TMP/err" )"; exit 1; }
VERSION="$( cat "$TMP/version" )"
case "$VERSION" in "ripwire "*) ;; *) no "premise: --version does not name ripwire: $VERSION"; exit 1 ;; esac
case "$VERSION" in
    *"grammars+=systemverilog"*) ok "premise: --version names grammars+=systemverilog" ;;
    *)  if [ "${SVCHECK_EXPECT:-auto}" = on ]; then
            no "premise: --version lacks grammars+=systemverilog (a default build?): $VERSION"; exit 1
        fi
        echo "  SKIP  this build has no SystemVerilog grammar (configure with -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON)"; exit 0 ;;
esac

# ── fixture ──────────────────────────────────────────────────────────────────────────────────────────
FIX="$TMP/fix"; mkdir "$FIX"
python3 - "$FIX" <<'PY' || { echo "svhostilecheck: could not write the fixture"; exit 2; }
import os, sys
def w( name, body ):
    with open( os.path.join( sys.argv[1], name ), 'wb' ) as f:
        f.write( body )
DEEP, LINES, GATES = 250, 10000, 56000

w( 'bytes.sv', b'// caf\xe9 \xff comment\nmodule bytes_m;\n  string s = "raw \xe9\xff </m> & \\"q\\"";\n'
               b'  wire \\bus\xff[0] ;\n  function int latin(int x); /* \xe9 */ return x + 1; endfunction\n'
               b'  initial $display("%0d \xff", latin(1));\nendmodule\n' )
w( 'escaped.sv', b'module \\a<b>&c ;\n  function int inner_e(int x); return x; endfunction\n'
                 b'  function int calls_e(int x); return inner_e(x); endfunction\nendmodule\n'
                 b'module \\n\xff"m ;\n  function int inner_n(int x); return x; endfunction\nendmodule\n'
                 b'module after_escaped;\n  \\a<b>&c  u0();\nendmodule\n' )
w( 'deep_begin.sv', b'module deep_begin;\n  function int leaf_b(int x); return x; endfunction\n  initial '
                    + b'begin ' * DEEP + b'$display(leaf_b(1)); ' + b'end ' * DEEP
                    + b'\nendmodule\nmodule after_begin;\nendmodule\n' )
w( 'deep_gen.sv', b'module deep_gen;\n  generate\n' + b''.join( b'if (1) begin : g%d\n' % i for i in range( DEEP ) )
                  + b'wire w;\n' + b'end\n' * DEEP + b'  endgenerate\nendmodule\nmodule after_gen;\nendmodule\n' )
w( 'deep_if.sv', b'module deep_if;\n  int a;\n  initial ' + b'if (a) ' * DEEP + b'a = 1;\nendmodule\nmodule after_if;\nendmodule\n' )
w( 'macro.svh', b'`define HUGE(x) \\\n' + b''.join( b'  x + %d + \\\n' % i for i in range( LINES ) ) + b'  0\n'
                b'`define PORTS input logic clk, input logic rst\nfunction int after_macro(int x); return x; endfunction\n' )
w( 'header.sv', b'`include "macro.svh"\nmodule header_m (`PORTS);\n'
                b'  function int in_header(int x); return after_macro(x); endfunction\nendmodule\n' )
w( 'open_comment.sv', b'module before_comment;\nendmodule\n/* never closed </m> \xff\nmodule in_comment;\nendmodule\n' )
w( 'open_string.sv', b'module before_string;\nendmodule\nmodule open_string;\n  string s = "never ended <x>' )
w( 'netlist.v', b'module netlist_m; ' + b''.join( b'nand g%d (w%d, w%d, w%d); ' % ( i, i + 2, i + 1, i ) for i in range( GATES ) )
                + b'endmodule\nmodule after_netlist;\nendmodule\n' )
w( 'include.sv', b'`include "no_such_file.svh"\n`include "include.sv"\nmodule include_m;\nendmodule\n' )
PY

utf8_ok() { iconv -f UTF-8 -t UTF-8 <"$1" >/dev/null 2>&1; }

# xml LABEL NEEDLE ARGS… — one XML verb: status, well-formedness, encoding, and text the answer must hold.
# The answer stays in $TMP/out.
xml() {
    local label="$1" needle="$2" rc; shift 2
    run "$TMP/out" "$FIX" "$@" --no-cache; rc=$?
    if [ "$rc" -ne 0 ]; then no "$label: exit $rc: $( head -c 300 "$TMP/err" )"; return; fi
    if ! xmllint --noout "$TMP/out" 2>"$TMP/lint"; then no "$label: xmllint: $( head -1 "$TMP/lint" | cut -c1-300 | cat -v )"; return; fi
    if ! utf8_ok "$TMP/out"; then no "$label: the output is not valid UTF-8"; return; fi
    if ! grep -qF -- "$needle" "$TMP/out"; then no "$label: '$needle' is not in the answer"; return; fi
    ok "$label: well-formed, and holds $needle"
}

# json LABEL FILE NEEDLE — FILE is valid UTF-8, parses as JSON, and holds NEEDLE in a string value or key.
json() {
    if python3 - "$2" "$3" >"$TMP/json" 2>&1 <<'PY'
import json, sys
def strings( v ):
    if isinstance( v, dict ):
        for k, x in v.items():
            yield k
            yield from strings( x )
    elif isinstance( v, list ):
        for x in v:
            yield from strings( x )
    elif isinstance( v, str ):
        yield v
text = open( sys.argv[1], 'rb' ).read().decode( 'utf-8' )
sys.exit( 0 if any( sys.argv[2] in s for s in strings( json.loads( text ) ) ) else 'text not found' )
PY
    then ok "$1: parses, and holds $3"
    else no "$1: $( tail -1 "$TMP/json" )"
    fi
}

echo; echo "=== (P) the tree is indexed ==="
run "$TMP/map" "$FIX" --no-cache; rc=$?
[ "$rc" -eq 0 ] || no "premise: the map exited $rc: $( head -c 300 "$TMP/err" )"
if python3 - "$TMP/map" >"$TMP/py" 2>&1 <<'PY'
import sys
from xml.etree import ElementTree as ET
got = { ( f.get( 'p' ), s.get( 'n' ), s.get( 'sc', '' ) ) for f in ET.parse( sys.argv[1] ).getroot().iter( 'f' ) for s in f.iter( 's' ) }
want = {
    ( 'bytes.sv', 'bytes_m', '' ), ( 'bytes.sv', 'latin', 'bytes_m' ),
    ( 'escaped.sv', 'inner_e', '\\a<b>&c' ), ( 'escaped.sv', 'calls_e', '\\a<b>&c' ), ( 'escaped.sv', 'inner_n', '\\n?"m' ),
    ( 'escaped.sv', 'after_escaped', '' ),
    ( 'deep_begin.sv', 'deep_begin', '' ), ( 'deep_begin.sv', 'leaf_b', 'deep_begin' ), ( 'deep_begin.sv', 'after_begin', '' ),
    ( 'deep_gen.sv', 'deep_gen', '' ), ( 'deep_gen.sv', 'after_gen', '' ),
    ( 'deep_if.sv', 'deep_if', '' ), ( 'deep_if.sv', 'after_if', '' ),
    ( 'macro.svh', 'after_macro', '' ), ( 'header.sv', 'header_m', '' ), ( 'header.sv', 'in_header', 'header_m' ),
    ( 'open_comment.sv', 'before_comment', '' ), ( 'open_string.sv', 'before_string', '' ),
    ( 'netlist.v', 'netlist_m', '' ), ( 'netlist.v', 'after_netlist', '' ), ( 'include.sv', 'include_m', '' ),
}
if want - got:
    sys.exit( f'missing symbols: {sorted( want - got )}' )
named = sorted( n for _, n, _ in got if n.startswith( '\\' ) )
if named:
    sys.exit( f'an escaped identifier is a symbol now, update the pin: {named}' )
print( f'{len( want )} symbols in {len( { p for p, _, _ in want } )} files, before and after every hostile part' )
PY
then ok "premise: $( cat "$TMP/py" )"
else no "premise: $( tail -1 "$TMP/py" )"; fi

echo; echo "=== (X) XML answers ==="
xml "map"                 'sc="\a&lt;b&gt;&amp;c"'
xml "map, invalid byte"   'sc="\n?&quot;m"'
xml "--for"               'in_header'                   --for=in_header
xml "--callers"           'n="calls_e"'                 --callers=inner_e
xml "--expand, bytes"     '"raw ?? </m> & \"q\""'       --expand=bytes_m
xml "--expand, 2 MB line" 'nand g55999 '                --expand=netlist_m
xml "--grep, bytes"       '"raw ?? </m> & \"q\""'       --grep=raw
xml "--grep, open ends"   'never closed </m> ?'         --grep=never
xml "--match"             'module \a&lt;b&gt;&amp;c ;'  '--match=(module_declaration) @m'
xml "--lint"              'schema="ripwire.lint/v1"'    --lint
xml "--metrics"           'n="latin"'                   --metrics

echo; echo "=== (D) --skipped ==="
xml "--skipped" 'indexed="11"' --skipped
for f in bytes.sv escaped.sv header.sv open_comment.sv open_string.sv; do
    if grep -qF "<h p=\"$f\" why=\"degraded-parse\"" "$TMP/out"; then ok "--skipped: $f is degraded-parse"
    else no "--skipped: $f has no degraded-parse row"; fi
done

echo; echo "=== (J) JSON, MCP and HTML ==="
FFFD="$( printf '\xef\xbf\xbd' )"   # U+FFFD, what JSON holds for an invalid byte
for spec in 'map --json|\a<b>&c|--json' "map --json, invalid byte|\\n$FFFD\"m|--json" '--callers --json|calls_e|--callers=inner_e --json'; do
    IFS='|' read -r label needle args <<<"$spec"
    # shellcheck disable=SC2086 -- args is a list of flags
    if run "$TMP/j" "$FIX" $args --no-cache; then json "$label" "$TMP/j" "$needle"
    else no "$label: ripwire failed: $( head -c 300 "$TMP/err" )"; fi
done
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"fetch_body","arguments":{"path":"'"$FIX"'","handle":"bytes.sv:bytes_m"}}}' \
    | run "$TMP/mcp" --mcp || no "MCP: ripwire failed: $( head -c 300 "$TMP/err" )"
tail -1 "$TMP/mcp" >"$TMP/mcp1"
json "MCP fetch_body, the envelope" "$TMP/mcp1" 'bytes_m'
python3 -c 'import json,sys; sys.stdout.buffer.write( json.load( open( sys.argv[1], encoding="utf-8" ) )["result"]["content"][0]["text"].encode() )' \
    "$TMP/mcp1" >"$TMP/mcp2" 2>/dev/null
json "MCP fetch_body, the answer" "$TMP/mcp2" "raw $FFFD$FFFD </m> &"
if run "$TMP/html" "$FIX" --html --no-cache && utf8_ok "$TMP/html"; then ok "--html: valid UTF-8"
else no "--html: failed, or not valid UTF-8"; fi
# The page holds symbol and file names, no source text and no scope, so nothing hostile from this tree reaches it.
python3 -c 'import re,sys; t = open( sys.argv[1], "rb" ).read().decode( "utf-8" ); sys.stdout.buffer.write( re.search( r"const NODES = (\[.*?\n?\]);", t, re.S ).group( 1 ).encode() )' \
    "$TMP/html" >"$TMP/nodes" 2>/dev/null
json "--html, the NODES literal" "$TMP/nodes" 'inner_n'

echo; echo "=== (W) warm equals cold ==="
for v in map --skipped --metrics; do
    args=""; [ "$v" = map ] || args="$v"
    rm -f "$TMP/cache"
    # shellcheck disable=SC2086 -- args is one flag or nothing
    if ! run "$TMP/cold" "$FIX" $args --cache="$TMP/cache" || [ ! -s "$TMP/cache" ]; then
        no "$v: the cold run failed, or wrote no cache: $( head -c 300 "$TMP/err" )"
    elif ! run "$TMP/warm" "$FIX" $args --cache="$TMP/cache"; then no "$v: the warm run failed: $( head -c 300 "$TMP/err" )"
    elif [ -s "$TMP/cold" ] && cmp -s "$TMP/cold" "$TMP/warm"; then ok "$v: the warm answer is the cold answer"
    else no "$v: warm differs from cold"; fi
done

echo
if [ "$fail" -eq 0 ]; then echo "ALL PASS"; exit 0; else echo "SOME CHECKS FAILED"; exit 1; fi

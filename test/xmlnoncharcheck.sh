#!/usr/bin/env bash
# xmlnoncharcheck.sh — G4: a source file holding a Unicode NONCHARACTER (U+FFFE / U+FFFF, valid UTF-8 but not an XML 1.0
# Char) must still produce well-formed XML on every surface that copies source text.
#
# WHAT WENT WRONG (2026-12-13, fn073 fresh2 eval): a Python signature `def stats(..., until: str = "<U+FFFF>")` reached
# `--query --format=candidates` verbatim; expat rejected the document ("not well-formed (invalid token)") and the LocBench
# harness, by its zero-silent-skip contract, refused the whole run. escapeXml/appendCdataSafe scrubbed only C0 bytes and
# INVALID UTF-8; a noncharacter is valid UTF-8, so it passed through. XML forbids it even as a character reference.
#
# Arms (fixture created at runtime):
#   W1 [P] every XML surface below parses with a strict XML parser (python3 xml.etree / expat): the flagless map, --for,
#          --for --format=candidates, --query --format=candidates, --pack-task (CDATA bodies), --expand=SYM
#   W2 [P] the noncharacter is scrubbed to '?' in the candidates <sig> (the same substitution invalid UTF-8 gets)
#   W3 [G] the scrub is disclosed like every other lossy scrub: --pack-task's <b> body carries scrubbed="1"
#   W4 [G] a file WITHOUT a noncharacter is byte-identical to before (U+FFFD and other BMP text pass through unchanged)
#
# Usage:  bash test/xmlnoncharcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/xmlnoncharcheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "xmlnoncharcheck: SKIP (no python3 for the strict XML parse)"; exit 0; }
echo "xmlnoncharcheck: BIN=$BIN"

FIX="$TMP/fix"; mkdir -p "$FIX/store" "$FIX/clean"
python3 - "$FIX" <<'PY'
import sys, os
d = sys.argv[1]
src = ( 'def window_stats(conn, *, since="", until="￿"):\n'
        '    """Summarize ticks in a time window; the sentinel ￾ marks an open end."""\n'
        '    return conn.execute("select count(*) from ticks where t < ?", (until,))\n\n'
        'def parse_tick(line):\n'
        '    """Parse one tick line from the window log."""\n'
        '    return line.split(",")\n' )
open( os.path.join( d, "store", "ticks.py" ), "w", encoding="utf-8" ).write( src )
clean = ( 'def replace_bad(text):\n'
          '    """Replace undecodable bytes with � in the window log."""\n'
          '    return text.replace("\\x00", "�")\n' )
open( os.path.join( d, "clean", "text.py" ), "w", encoding="utf-8" ).write( clean )
PY

parses(){ python3 -c 'import sys, xml.etree.ElementTree as ET
data = sys.stdin.buffer.read()
try:
    ET.fromstring( data ); print( "ok" )
except ET.ParseError as e:
    print( "BAD %s" % e )'; }

TASK="window stats over the tick store returns the wrong count when the until sentinel is used for an open-ended window of ticks"
declare -a NAMES=( "flagless map" "--for" "--for --format=candidates" "--query --format=candidates" "--pack-task" "--expand=window_stats" )
run_case(){
    case "$1" in
        0) "$BIN" "$FIX" --no-cache ;;
        1) "$BIN" "$FIX" --no-cache --for="$TASK" ;;
        2) "$BIN" "$FIX" --no-cache --for="$TASK" --format=candidates --top-k=50 ;;
        3) "$BIN" "$FIX" --no-cache --query="$TASK" --format=candidates --top-k=1000000000 ;;
        4) "$BIN" "$FIX" --no-cache --pack-task="$TASK" ;;
        5) "$BIN" "$FIX" --no-cache --expand=window_stats ;;
    esac
}
# W1 [P]
for i in 0 1 2 3 4 5; do
    out="$( run_case "$i" 2>/dev/null | parses )"
    if [ "$out" = "ok" ]; then ok "W1 ${NAMES[$i]}: well-formed"; else no "W1 ${NAMES[$i]}: $out"; fi
done
# W2 [P]
cands="$( run_case 3 2>/dev/null )"
if printf '%s' "$cands" | grep -q 'until=&quot;?&quot;'; then ok "W2 the noncharacter in the signature is scrubbed to '?'"; else no "W2 no 'until=\"?\"' in the candidates sig: $( printf '%s' "$cands" | grep -o '<sig>def window_stats[^<]*' | head -1 )"; fi
# W3 [G]
if run_case 4 2>/dev/null | grep -q '<b [^>]*n="window_stats"[^>]*scrubbed="1"'; then ok "W3 --pack-task discloses the lossy scrub on the body (scrubbed=\"1\")"; else no "W3 --pack-task's window_stats body lost bytes without scrubbed=\"1\""; fi
# W4 [G] U+FFFD is a legal Char: it must survive untouched, and the clean file's own rows are unchanged
clean="$( "$BIN" "$FIX/clean" --no-cache --pack-task="replace bad bytes in the window log text" 2>/dev/null )"
if printf '%s' "$clean" | grep -q $'\xef\xbf\xbd' && ! printf '%s' "$clean" | grep -q 'scrubbed="1"'; then ok "W4 U+FFFD passes through, no scrub marker"; else no "W4 U+FFFD was altered or a scrub marker fired on clean text"; fi

if [ "$fail" -eq 0 ]; then echo "xmlnoncharcheck: ALL PASS"; else echo "xmlnoncharcheck: FAIL"; fi
exit "$fail"

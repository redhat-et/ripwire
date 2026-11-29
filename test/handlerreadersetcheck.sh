#!/usr/bin/env bash
# handlerreadersetcheck.sh — HANDLER-READERS-SET: a handler rule's readers are deduped by a hash side-table and their line
# numbers counted once per file, not by a linear scan and a from-zero count per occurrence (src/handlerrule.h, collectReaders).
#
# WHAT WAS QUADRATIC. The `.attr` occurrence loop ran once per occurrence of the attribute name in every non-test Python file,
# and per occurrence it did
#   * `std::ranges::contains( rule.readers, fn, &HandlerReader::fn )` — a LINEAR scan of the readers found so far; and
#   * `std::ranges::count( t.substr( 0, at ), '\n' )` — the new reader's line, counted from byte 0.
# A common attribute name in a large Python repo is the input: O( occurrences x readers ) and O( readers x file ).
#
# WHAT THE HOIST ASSERTS, and what this gate measures. A `HashSet<NodeId>` answers membership in one step, and a running
# ( offset, line ) pair per file counts each file's newlines once, because `find` hands occurrences back in ascending byte
# order. `rule.readers` STAYS the ordered vector — the set is a side-table, so no row moves.
# RIPWIRE_HANDLER_READER_STATS=1 prints `attr= readers= probes= reader_cmps= line_bytes= text_bytes=` on stderr per rule.
#
# Arms:
#   P  [premise] the rule is found, the fixture's 61 readers are all collected, and probes is in the hundreds — an arm
#      measured on a two-reader rule would be vacuous
#   A  [the hoist, membership] reader_cmps == probes: ONE unit of membership work per occurrence, whatever the reader list
#      holds. RED on the unhoisted binary, whose scan costs one comparison per reader already held (5 610 against 181)
#   B  [the hoist, lines] line_bytes <= text_bytes: the scanned files' newlines are walked once in all, not once per reader.
#      RED on the unhoisted binary, which walks 371 152 bytes against this fixture's 13 431
#   C  [ordering and the line numbers, the guards that matter most] the <hrd> reader rows are the exact ordered list the
#      pre-hoist binary printed, with their exact p=file:line — and `passes=` on Pump._on_message, which pathgaps.h
#      derives by reading back the SOURCE LINE the running counter produced (handlerRuleLine( text, reader.line )): a
#      line off by one loses the attribute. A set in rule.readers' place would reorder these rows
#   D  the stats line changes no byte of the answer, and two runs agree byte for byte
#   X  xmllint well-formed
#
# MEASURED, this binary vs the same source with the hoist reverted and the counters kept (lane lane/quadratic-hoists):
#   readers=61 probes=181   reader_cmps 181 -> 5 610 (31x)   line_bytes 12 196 -> 371 152 (30x)
# and the two answers are byte-identical, which is what makes the two numbers comparable.
#
# Usage: bash test/handlerreadersetcheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "handlerreadersetcheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "  FAIL  python3 required"; exit 2; }
F="$ROOT/test/quadratichoistfix/handler"
[ -f "$F/readers.py" ] || { echo "  FAIL  fixture missing at $F/readers.py"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
unset RIPWIRE_HANDLER_READER_STATS

TASK='--path=post_message,on_*'
( cd "$F" && RIPWIRE_HANDLER_READER_STATS=1 "$BIN" . --no-cache "$TASK" >"$TMP/on" 2>"$TMP/err" )
printf '%s\n' "$?" >"$TMP/rc"
( cd "$F" && "$BIN" . --no-cache "$TASK" >"$TMP/off" 2>/dev/null )
( cd "$F" && "$BIN" . --no-cache "$TASK" >"$TMP/off2" 2>/dev/null )
have_xmllint=0
command -v xmllint >/dev/null 2>&1 && have_xmllint=1

python3 - "$TMP" "$have_xmllint" <<'PY'
import re, subprocess, sys
tmp, have_xmllint = sys.argv[1], sys.argv[2] == "1"
fail = 0
def ok( m ): print( "  PASS  " + m )
def no( m ):
    global fail
    fail = 1
    print( "  FAIL  " + m )
def check( c, m ): ( ok if c else no )( m )

err = open( f"{tmp}/err", encoding = "utf-8", errors = "replace" ).read()
rows = [ { k: ( int( v ) if v.isdigit() else v ) for k, v in re.findall( r"(\w+)=(\S+)", line.split( "facts: ", 1 )[-1] ) }
         for line in err.splitlines() if line.startswith( "ripwire: handler reader facts:" ) ]
answer = open( f"{tmp}/on", encoding = "utf-8", errors = "replace" ).read()
rc = open( f"{tmp}/rc" ).read().strip()
rule = re.search( r"<handler_rule\b[^>]*>", answer )

# P — the premise
check( rc == "0" and rule is not None and len( rows ) == 1 and rows and rows[0].get( "attr" ) == "handler_name"
       and rows[0].get( "readers", 0 ) >= 50 and rows[0].get( "probes", 0 ) >= 100,
       f"P exited {rc}, a <handler_rule> element, {len( rows )} rule(s) measured: "
       + ( f"attr={rows[0].get( 'attr' )} readers={rows[0].get( 'readers' )} probes={rows[0].get( 'probes' )}" if rows else "none" ) )

# A — one unit of membership work per occurrence
bad = [ r for r in rows if r.get( "reader_cmps" ) != r.get( "probes" ) ]
check( bool( rows ) and not bad,
       "A reader_cmps == probes (O(1) membership per occurrence): "
       + ", ".join( f"attr={r['attr']} {r['reader_cmps']}/{r['probes']}" for r in rows )
       + ( f" — offenders {bad}" if bad else "" ) )

# B — each file's newlines walked once in all
bad = [ r for r in rows if r.get( "line_bytes", 1 ) > r.get( "text_bytes", 0 ) ]
check( bool( rows ) and not bad,
       "B line_bytes <= text_bytes (one walk over the scanned text): "
       + ", ".join( f"attr={r['attr']} {r['line_bytes']}/{r['text_bytes']}" for r in rows )
       + ( f" — offenders {bad}" if bad else "" ) )

# C — the ordered vector stayed ordered, and the running line count is the one pathgaps.h reads back from the source
hrd = re.findall( r"<hrd [^>]*/>", answer )
wantHrd = [ '<hrd n="Pump._on_message" p="pump.py:6" passes="Pump._get_dispatch_methods" passes_p="pump.py:11"/>',
            '<hrd n="Route00.dispatch" p="readers.py:8"/>',
            '<hrd n="Route01.dispatch" p="readers.py:16"/>',
            '<hrd n="Route02.dispatch" p="readers.py:24"/>' ]
check( hrd == wantHrd, f"C the reader rows are the ordered list, with their lines: {hrd}" )
posts = re.search( r'\bposts="(\d+)"', rule.group( 0 ) if rule else "" )
check( posts is not None and int( posts.group( 1 ) ) >= 1,
       f"C the rule still counts its posts ({posts.group( 1 ) if posts else None})" )

# D — the counters are free of the answer, and the answer is deterministic
on  = open( f"{tmp}/on",   "rb" ).read()
off = open( f"{tmp}/off",  "rb" ).read()
of2 = open( f"{tmp}/off2", "rb" ).read()
check( bool( on ) and on == off, f"D the answer is byte-identical with the stats line on ({len( on )} B)" )
check( bool( off ) and off == of2, "D two runs agree byte for byte" )

if have_xmllint:
    p = subprocess.run( [ "xmllint", "--noout", f"{tmp}/on" ], capture_output = True, text = True )
    check( p.returncode == 0, f"X well formed ({p.stderr[:200]})" )

sys.exit( fail )
PY
rc=$?
if [ "$rc" -eq 0 ]; then echo "PASS handlerreadersetcheck"; exit 0; fi
echo "FAIL handlerreadersetcheck"; exit 1

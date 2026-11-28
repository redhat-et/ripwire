#!/usr/bin/env bash
# recalllinerunningcheck.sh — RECALL-LINE-RUNNING: a section-granular recall body counts the document's lines ONCE, not from
# byte 0 twice per picked unit (src/recall.h, buildSectionGranularBody).
#
# WHAT WAS QUADRATIC. `layout::lineOf( text, off )` counts newlines from byte 0, and the unit loop called it TWICE per pick
# (lineLo and lineHi) with picks uncapped in document order: O( picks x doc ). A generated markdown document with thousands
# of headings is the input — the repo's own docs/EVALS.md already gives 101 picks over 1.5 MB.
#
# WHAT THE HOIST ASSERTS, and what this gate measures. `picks` is in BYTE ORDER, so the offsets asked for only move forward
# and a running ( offset, line ) pair resumes where the last question ended: the bytes walked for the WHOLE document can
# never exceed the document. RIPWIRE_RECALL_LINE_STATS=1 prints `file= picks= doc_bytes= line_bytes=` on stderr, once per
# document whose section-granular body is built.
#
# Arms:
#   P  [premise] the fixture answers, the note says the units are section-granular, and the stats line reports a document
#      with many picks — an arm measured on a one-pick document would be vacuous
#   A  [the hoist] line_bytes <= doc_bytes on EVERY document: one walk over the text, not one per pick. RED on the unhoisted
#      binary, which walks 47 679 799 bytes against this fixture's 119 000 (401 picks, two counts each)
#   B  [the ascending premise] the running count and the from-zero count agree: the fixture's own lines= ranges are the ones
#      the pre-hoist binary printed, which arm C's byte comparison against a recorded answer cannot show on its own, so the
#      line numbers are checked against an independent count of the document's newlines
#   C  the stats line changes no byte of the answer, and two runs agree byte for byte
#   D2 the same corpus answered through --for is byte-identical too (a second surface over the same documents)
#   X  the corpus's default map is xmllint-clean. NOT the --recall answer: that surface is prose plus the section note, not
#      an XML document, so xmllint has nothing to judge there — arms A/B/C are what cover the hoisted bytes
#
# MEASURED, this binary vs the same source with the hoist reverted and the counters kept (lane lane/quadratic-hoists):
#   test/quadratichoistfix/recall  picks=401 doc_bytes=119000  line_bytes 118 999 -> 47 679 799  (401x)
# and the two answers are byte-identical, which is what makes the two numbers comparable. The repo's own docs/EVALS.md
# reaches 101 picks over 1 532 238 bytes on the same verb, which is the real-world shape the fixture stands in for.
#
# Usage: bash test/recalllinerunningcheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "recalllinerunningcheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "  FAIL  python3 required"; exit 2; }
F="$ROOT/test/quadratichoistfix/recall"
[ -f "$F/budget.md" ] || { echo "  FAIL  fixture missing at $F/budget.md"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
unset RIPWIRE_RECALL_LINE_STATS

TASK='--recall=determinism contract token budget'
RIPWIRE_RECALL_LINE_STATS=1 "$BIN" "$F" --no-cache "$TASK" >"$TMP/on" 2>"$TMP/err"
printf '%s\n' "$?" >"$TMP/rc"
"$BIN" "$F" --no-cache "$TASK" >"$TMP/off" 2>/dev/null
"$BIN" "$F" --no-cache "$TASK" >"$TMP/off2" 2>/dev/null
RIPWIRE_RECALL_LINE_STATS=1 "$BIN" "$F" --no-cache '--for=determinism contract token budget' >"$TMP/for.on" 2>/dev/null
"$BIN" "$F" --no-cache '--for=determinism contract token budget' >"$TMP/for.off" 2>/dev/null
"$BIN" "$F" --no-cache --legend=compact >"$TMP/map" 2>/dev/null
have_xmllint=0
command -v xmllint >/dev/null 2>&1 && have_xmllint=1

python3 - "$TMP" "$F" "$have_xmllint" <<'PY'
import re, subprocess, sys
tmp, fix, have_xmllint = sys.argv[1], sys.argv[2], sys.argv[3] == "1"
fail = 0
def ok( m ): print( "  PASS  " + m )
def no( m ):
    global fail
    fail = 1
    print( "  FAIL  " + m )
def check( c, m ): ( ok if c else no )( m )

err = open( f"{tmp}/err", encoding = "utf-8", errors = "replace" ).read()
rows = [ { k: int( v ) for k, v in re.findall( r"(\w+)=(\d+)", line ) }
         for line in err.splitlines() if line.startswith( "ripwire: recall line facts:" ) ]
answer = open( f"{tmp}/on", encoding = "utf-8", errors = "replace" ).read()
rc = open( f"{tmp}/rc" ).read().strip()

# P — the premise
check( rc == "0" and len( rows ) >= 1 and any( r.get( "picks", 0 ) >= 50 for r in rows ) and "section-granular" in answer,
       f"P exited {rc}, {len( rows )} document(s) measured, max picks "
       f"{max( ( r.get( 'picks', 0 ) for r in rows ), default = 0 )}, the note says section-granular" )

# A — the whole document is walked once, not once per pick
bad = [ r for r in rows if r.get( "line_bytes", 1 ) > r.get( "doc_bytes", 0 ) ]
check( bool( rows ) and not bad,
       "A line_bytes <= doc_bytes on every document: "
       + ", ".join( f"file={r['file']} picks={r['picks']} {r['line_bytes']}/{r['doc_bytes']}" for r in rows )
       + ( f" — offenders {bad}" if bad else "" ) )

# B — the line numbers the running count produced are the document's own
text = open( f"{fix}/budget.md", encoding = "utf-8", errors = "replace" ).read()
ranges = re.findall( r"(\d+)-(\d+)", re.search( r'lines="([^"]*)"', answer ).group( 1 ) if re.search( r'lines="([^"]*)"', answer ) else "" )
starts = [ int( a ) for a, _ in ranges ]
heads = [ 1 + text.count( "\n", 0 , m.start() ) for m in re.finditer( r"(?m)^## ", text ) ]
check( bool( starts ) and all( s in heads or s == 1 for s in starts ),
       f"B every lines= range starts on a heading line (or line 1, the folded preamble): {len( starts )} range(s) checked" )
check( bool( starts ) and starts == sorted( starts ),
       f"B the ranges are in ascending document order, which is what lets the count run forward" )

# C — the counters are free of the answer, and the answer is deterministic
on  = open( f"{tmp}/on",   "rb" ).read()
off = open( f"{tmp}/off",  "rb" ).read()
of2 = open( f"{tmp}/off2", "rb" ).read()
check( bool( on ) and on == off, f"C the answer is byte-identical with the stats line on ({len( on )} B)" )
check( bool( off ) and off == of2, "C two runs agree byte for byte" )

# D2 — a second surface over the same documents
forOn  = open( f"{tmp}/for.on",  "rb" ).read()
forOff = open( f"{tmp}/for.off", "rb" ).read()
check( bool( forOn ) and forOn == forOff, f"D2 --for over the same corpus is byte-identical with the stats line on ({len( forOn )} B)" )

# X — well formed, on the surfaces that ARE XML
if have_xmllint:
    for name in ( "map", "for.on" ):
        p = subprocess.run( [ "xmllint", "--noout", f"{tmp}/{name}" ], capture_output = True, text = True )
        check( p.returncode == 0, f"X {name}: well formed ({p.stderr[:200]})" )

sys.exit( fail )
PY
rc=$?
if [ "$rc" -eq 0 ]; then echo "PASS recalllinerunningcheck"; exit 0; fi
echo "FAIL recalllinerunningcheck"; exit 1

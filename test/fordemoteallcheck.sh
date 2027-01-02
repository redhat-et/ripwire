#!/usr/bin/env bash
# fordemoteallcheck.sh — DEMOTE-ALL-DIALECTS (src/fordemoteall.h, card B26): SIBLING-DEMOTE and DECL-TWIN in every dialect of --for, so a
# question gets one answer shape: the no-budget XML answer (CLI and MCP `for`), --json (a demoted row is the pointer object
# {"pointer":"demote"|"decl-twin","p":,"sym":,"r":}), and a soft target (--token-budget / budget_tokens), where the rules run before the
# rows settle and the bytes they free buy rows past the cut.
#
# ONE C++ tree, generated here: cfg.h declares WidgetConfigHdr::parse_widget_config / check_widget_config (one-line prototypes whose
# out-of-line bodies are in cfg.cc: DECL-TWIN), cfg.cc holds 16 same-file sibling helpers widget_config_variant_NN (past <d> rank 10:
# SIBLING-DEMOTE), and five one-row files o1..o5.cc. No row carries a guard the dialects read differently (no hop callee, slot or
# mem= row among the picks), so the pointer sets of the dialects agree here.
# ARMS (RED on a binary without the lane: (j), (j2), (jb), (b+), (xb); the rest hold on both)
#   (d)  precondition: the CLI default answer prints >= 1 demote pointer and >= 1 decl-twin pointer in <sigs>
#   (x)  MCP `for` (no budget): its <sigs> ROWS are byte-identical to the CLI's, and each pointer note it carries is in the CLI
#        answer once (AF4 T-C: the CLI's answer-first order lifts the notes into its legend; MCP keeps them in place)
#   (j)  --json: the pointer objects are at exactly the ranks the XML default points at, each rule named as the XML legend names it
#        (the decl-twin ranks are the XML rows the decl-twin legend covers); (j2) each pointer's p / r are the off twin's row at that r,
#        its sym the XML row's n= there, and every other row object is byte-identical to the off twin's
#   (b)  --token-budget sweep N = 1000 1300 1600 2000, each against its RIPWIRE_NO_SIBLING_DEMOTE=1 RIPWIRE_NO_DECL_TWIN=1 twin:
#        (bp) the ranked entries (<d> rows and <t r=> pointers) are r = 1..K (a rank prefix, score order), (b>=, retired 2026-11-14: see the arm),
#        (bm) K never falls as N grows; (b+) at some N the freed bytes buy rows: K > the twin's rows; (bw) well formed
#   (jb) --json --token-budget=1300: pointer objects present, rows + pointers >= the twin's rows, r = 1..K
#   (xb) MCP budget_tokens=1300: pointers present, r = 1..K, K >= its twin's rows, and a rank both MCP and the CLI (--token-budget=1300)
#        show is a pointer in both or a row in both
#   (xf) a failed MCP refill render keeps the render before it whole (CodeRabbit 4543325946): RIPWIRE_TEST_MCP_ROWS_RENDER_FAIL=1 fails
#        every re-render (round C's refill, the demote refill) at budget_tokens=1100, so the answer ships its first render; its readings
#        must be that render's: (xf1) dropped_positive= is the <sigs> tag's total= - shown= (every fixture row scores > 0; premise,
#        checked: the same identity holds in the no-seam answer), (xf2) the variants <sigs> does not show are listed in order by the tail
#        (it excludes the rows the block shows, no more): variants 01..K in <sigs> + tail, no gap. Premise, counted: the seam answer
#        shows fewer rows than the no-seam answer (a refill was tried and failed) and its tail lists >= 1 variant; FAILS on zero.
#        Red before: dropped_positive 4 against 26 - 19 = 7, and the tail skipped variants 10..12 the failed render had shown.
#        RE-PINNED 1300 -> 1100 (sprint073r2 MCP parity): MCP `for` now ranks as the CLI --for does (the member ladders and multi-gold
#        run), and at 1300 its answer shows all 16 variants — none is left for the tail, so the premise counted zero. At 1100 the
#        seam answer shows 15 rows against the no-seam twin's 16 and the tail lists 3 variants (the pre-parity binary: 16 vs 19).
#   (k8) TERM-HIT (K8, B26-FIX; MCP only since TOKEN-BUDGET-MONOTONE, (k8c) for the CLI): under a budget, a row a question term hits (K4's taskNames; an identifier token of the row's name, sc=
#        or printed signature) stays whole. TASK_K8 names zorbQuux, the parameter of variants 05..16: under --token-budget=2000 and MCP
#        budget_tokens=2000 every hit variant past <d> rank 10 is a <d> row (>= 1 such, counted); (k8n) premise: the variants no term
#        hits (01..04) past rank 10 are still pointers in those answers (counted; FAILS on zero); (k8d) no budget: K8 does not run, a
#        hit variant past rank 10 is a pointer in the default answer (counted; FAILS on zero)
#   (jt) the --json tail's charge (CodeRabbit 4543056277): a soft target funds the tail from the rows AT THE CUT as rendered, so the
#        bytes the pointers free (already spent on rows by the refill) are not funded again: on a wider tree (t2: 24 more long-signature
#        variants, 55 more one-row files) the demoted answer's tail shows no more files than its undemoted twin's at N = 1600, 2000,
#        2500 (red before: 29 / 50 / 62 against 24 / 29 / 36). Premise, counted: each answer carries >= 1 pointer and its twin's tail
#        >= 1 file; FAILS on zero.
set -u
# θ5 (src/forpages.h): this gate reads the FULL page-1 legend of a default --for answer (or pins its bytes/rows); the default's
# core legend is pinned by test/corelegendcheck.sh, so the full legend is switched back on here.
export RIPWIRE_NO_CORE_LEGEND=1
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
# ISOLATION (sprint073r4): the file-evidence prior (src/filepool.h, default on, conceptual route) pools cfg.cc's 18 matching rows
# and lifts every one of them by the same amount, so cfg.h's two documented prototypes fall from r9/r10 past rank 10, where
# SIBLING-DEMOTE claims them before DECL-TWIN can — (d) then finds no decl-twin pointer and every arm that needs one is vacuous.
# That is the prior's designed file order, not a dialect disagreement; this gate pins that the two pointer rules read the same in
# every dialect, so it runs on the fixture's pre-prior order. The CLI, MCP and --json runs all inherit the same switch.
export RIPWIRE_NO_FILE_PRIOR=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "fordemoteallcheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" fordemoteallcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
unset RIPWIRE_NO_SIBLING_DEMOTE RIPWIRE_NO_DECL_TWIN   # an inherited value (even 0) turns a rule off
TASK='how is the widget config parsed and checked'
TASK_K8='how is the widget config parsed and checked, and where is zorbQuux read'

python3 - "$TMP/t/src" <<'PY' || { echo "fixture generator failed"; exit 2; }
import os, sys
d = sys.argv[1]; os.makedirs( d )
w = lambda p, s: open( os.path.join( d, p ), "w" ).write( s )
# (d) re-pinned (LP1, rule 4): the prototypes carry a short doc comment. Undocumented, they scored on their names alone and sat
# at r9/r10 by length normalisation — once --for scores the file basename (lexical.h kForBasenameFieldW) the extra basename tokens
# moved them to r13/r14, past rank 10, where SIBLING-DEMOTE (same-file WidgetConfigHdr above) claims them first and no decl-twin
# pointer is left. With this comment they rank inside the top 10 with the field on AND off, and every arm holds on both binaries.
# Measured and NOT taken: the definitions' own wording ("Parse the widget config value.") lifts the prototype to r1, where the
# MCP budget_tokens=1300 answer keeps it a row while the CLI --token-budget=1300 answer points it (xb, on the pre-LP1 binary
# too) — a CLI/MCP decl-twin disagreement at the head row, reported by LP1 and not pinned here.
w( "cfg.h", "struct WidgetConfigHdr {\n  // Widget config field parser.\n  int parse_widget_config(int x);\n  // Widget config field checker.\n  int check_widget_config(int x);\n};\n" )
s = '''#include "cfg.h"
// Parse the widget config value.
int WidgetConfigHdr::parse_widget_config(int x) {
  int y = x + 1;
  return y;
}
// Check the widget config value.
int WidgetConfigHdr::check_widget_config(int x) {
  int y = x - 1;
  return y;
}
'''
for i in range( 1, 17 ):
    # (k8): variants 05..16 name zorbQuux in their signatures (a parameter: no row is named that), the term K8's task asks about
    s += f'''// Widget config variant {i}: a helper that reads one widget config field.
int widget_config_variant_{i:02d}(int {"zorbQuux" if i >= 5 else "x"}) {{
  int y = {"zorbQuux" if i >= 5 else "x"} * {i};
  return y;
}}
'''
w( "cfg.cc", s )
for i in range( 1, 6 ):
    w( f"o{i}.cc", f"// Widget config other {i}.\nint widget_config_other_{i}(int x) {{ return x + {i}; }}\n" )
PY

cat >"$TMP/ranks.py" <<'PY'
"""ranks.py FILE xml|json -> one line: rows pointers r-list (r+kind, answer order), kinds per pointer (xml: from each <t>'s ptr=)"""
import json, re, sys
f, kind = sys.argv[1], sys.argv[2]
if kind == "json":
    d = json.load( open( f ) )
    ent = [ ( x["r"], "t" if "pointer" in x else "d", x.get( "pointer", "" ) ) for x in d["sigs"] ]
else:
    # AF4 T-C: a pointer's kind is its ptr= (twin = decl-twin, side = one-side, none = demote), read off the ROW. It used to be read
    # from the legend comment before it, by position; the answer-first order now lifts those notes into the trailing legend.
    s = open( f ).read(); s = s[s.find( "<sigs" ):s.find( "</sigs>" )]
    ent = []
    for m in re.finditer( r'<(d|t) ([^>]*?)/?>', re.sub( r"<!--.*?-->", "", s, flags = re.S ) ):
        r = re.search( r'\br="(\d+)"', m.group( 2 ) ); k = re.search( r'\bptr="([a-z]+)"', m.group( 2 ) )
        rule = { None: "demote", "twin": "decl-twin", "side": "one-side" }.get( k and k.group( 1 ), "?" ) if m.group( 1 ) == "t" else ""
        if r: ent.append( ( int( r.group( 1 ) ), m.group( 1 ), rule ) )
rows = sum( 1 for e in ent if e[1] == "d" )
print( rows, len( ent ), " ".join( "%d%s" % ( e[0], e[1] ) for e in ent ), " ".join( "%d:%s" % ( e[0], e[2] ) for e in ent if e[1] == "t" ) )
PY
rk(){ python3 "$TMP/ranks.py" "$1" "${2:-xml}"; }
prefix(){ python3 - "$1" <<'PY'
import sys
r = [ int( x[:-1] ) for x in sys.argv[1].split() ]   # in answer order, unsorted: ranks 2, 1 are not a rank prefix (CodeRabbit 4543056282)
print( "yes" if r and r == list( range( 1, len( r ) + 1 ) ) else "no" )
PY
}
OFF=( env RIPWIRE_NO_SIBLING_DEMOTE=1 RIPWIRE_NO_DECL_TWIN=1 )
run(){ ( cd "$TMP/t" && "$BIN" . --no-cache "--for=$TASK" "$@" ); }
runoff(){ ( cd "$TMP/t" && "${OFF[@]}" "$BIN" . --no-cache "--for=$TASK" "$@" ); }
mcp(){ # mcp OUT [BUDGET] [env...]
    local out="$1" b=""; shift; [ -n "${1:-}" ] && b=",\"budget_tokens\":$1"; shift || true
    printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"for","arguments":{"path":"%s","task":"%s"%s}}}\n' "$TMP/t" "${MCPTASK:-$TASK}" "$b" \
      | ( cd "$TMP/t" && "$@" "$BIN" --mcp 2>/dev/null ) | python3 -c '
import json, sys
for line in sys.stdin:
    d = json.loads( line )
    if d.get( "id" ) == 1: print( d["result"]["content"][0]["text"], end="" )
' >"$out"
}
sigs(){ python3 -c 'import sys; s = open( sys.argv[1] ).read(); print( s[s.find( "<sigs" ):s.find( "</sigs>" ) + 7] )' "$1"; }

# (d) precondition
run >"$TMP/on.xml" || no "(d) the default run exited non-zero"
dkinds="$( rk "$TMP/on.xml" | awk '{ for( i = 1; i <= NF; ++i ) if( $i ~ /:/ ) printf "%s ", $i }' )"
case "$dkinds" in *":demote "*) case "$dkinds" in *":decl-twin "*) ok "(d) the default answer points at deep siblings and twinned prototypes: $dkinds";; *) no "(d) no decl-twin pointer: $dkinds";; esac;; *) no "(d) no demote pointer: $dkinds";; esac

# (x) MCP no-budget <sigs> == CLI
mcp "$TMP/m.xml" "" env
# AF4 T-C: the CLI default is answer-first, which lifts <sigs>' pointer notes into its trailing legend (the kind is on the row as
# ptr=); MCP `for` is not answer-first and keeps them in place. So the ROWS must be byte-identical, and each note the MCP <sigs>
# carries must be in the CLI answer once.
nocom(){ python3 -c 'import re, sys; print( re.sub( r"<!--.*?-->", "", sys.stdin.read(), flags = re.S ) )'; }
xnotes="$( python3 - "$TMP/m.xml" "$TMP/on.xml" <<'PY'
import re, sys
m, c = open( sys.argv[1] ).read(), open( sys.argv[2] ).read(); s = m[m.find( "<sigs" ):m.find( "</sigs>" )]
notes = re.findall( r"<!-- (?:demote|decl-twin|one-side):.*?-->", s, re.S )
print( "ok" if notes and all( c.count( n ) == 1 for n in notes ) else "notes=%d in CLI=%s" % ( len( notes ), [ c.count( n ) for n in notes ] ) )
PY
)"
if [ -s "$TMP/m.xml" ] && [ "$( sigs "$TMP/m.xml" | nocom )" = "$( sigs "$TMP/on.xml" | nocom )" ] && [ "$xnotes" = ok ]; then ok "(x) MCP for: <sigs> rows byte-identical to the CLI's; each pointer note it carries is in the CLI answer once"; else no "(x) MCP <sigs> rows differ from the CLI's, or a note is missing ($xnotes)"; fi

# (j) --json pointers at the XML default's ranks, each named for its rule; (j2) the rows around them unchanged
run --json >"$TMP/on.json"; runoff --json >"$TMP/off.json"; runoff >"$TMP/off.xml"
jk="$( rk "$TMP/on.json" json | awk '{ for( i = 1; i <= NF; ++i ) if( $i ~ /:/ ) printf "%s ", $i }' )"
if [ -n "$jk" ] && [ "$jk" = "$dkinds" ]; then ok "(j) --json: pointer objects at the XML default's ranks, same rules ($( echo "$jk" | wc -w | tr -d ' ' ) pointers)"
else no "(j) --json pointers [$jk] vs XML [$dkinds]"; fi
j2="$( python3 - "$TMP/on.json" "$TMP/off.json" "$TMP/off.xml" <<'PY'
import html, json, re, sys
on, off = json.load( open( sys.argv[1] ) )["sigs"], json.load( open( sys.argv[2] ) )["sigs"]
x = open( sys.argv[3] ).read(); x = x[x.find( "<sigs" ):x.find( "</sigs>" )]
xn = { int( r ): html.unescape( n ) for n, r in re.findall( r'<d [^>]*?\bn="([^"]*)"[^>]*?\br="(\d+)"', x ) }
offr = { o["r"]: o for o in off }
bad = []
if [ o["r"] for o in on ] != [ o["r"] for o in off ]: bad.append( "ranks differ" )
for o in on:
    t = offr.get( o["r"] )
    if t is None: bad.append( "r%d not in the twin" % o["r"] ); continue
    if "pointer" in o:
        if sorted( o ) != [ "p", "pointer", "r", "sym" ] or o["p"] != t["p"] or o["sym"] != xn.get( o["r"] ): bad.append( "pointer r%d %s" % ( o["r"], o ) )
    elif json.dumps( o, sort_keys = True ) != json.dumps( t, sort_keys = True ): bad.append( "row r%d changed" % o["r"] )
print( ";".join( bad ) or "ok" )
PY
)"
if [ "$j2" = ok ]; then ok "(j2) --json: each pointer is the twin's row (p, r, the XML n= as sym), every other row unchanged"; else no "(j2) $j2"; fi

# (b) the soft target sweep
prev=0; plus=""; bok=1
for N in 1000 1300 1600 2000; do
    run --token-budget=$N >"$TMP/b$N.xml"; rcon=$?; runoff --token-budget=$N >"$TMP/b$N.off"; rcoff=$?
    # a failed run (either side) is no comparison: its empty answer reads as 0 rows and would pass (b>=) / (b+) (CodeRabbit 4543056289)
    if [ "$rcon" -ne 0 ] || [ "$rcoff" -ne 0 ] || [ ! -s "$TMP/b$N.xml" ] || [ ! -s "$TMP/b$N.off" ]; then
        no "(b) N=$N: the run exited $rcon, its undemoted twin $rcoff (both must answer)"; bok=0; prev=0; continue
    fi
    on="$( rk "$TMP/b$N.xml" )"; of="$( rk "$TMP/b$N.off" )"
    ent="$( echo "$on" | awk '{ print $2 }' )"; offrows="$( echo "$of" | awk '{ print $1 }' )"
    list="$( echo "$on" | awk '{ for( i = 3; i <= NF; ++i ) if( $i !~ /:/ ) printf "%s ", $i }' )"
    [ "$( prefix "$list" )" = yes ] || { no "(bp) N=$N: the ranked entries are not r = 1..K: $list"; bok=0; }
    # (b>=) retired by TOKEN-BUDGET-MONOTONE (2026-11-14): it held the soft target's refill, which spent the bytes the pointers
    # free on more rows. The budget now sheds the unbudgeted answer, worst rank first; the demoted answer's own legend clauses can
    # outweigh what its pointers save at a given N (N=1600: 5 entries against the twin's 7), so only (b+) — at some N the
    # pointers buy rows — and the rank prefix / monotone arms stay.
    [ "$ent" -ge "$prev" ] || { no "(bm) N=$N: $ent ranked entries < $prev at the smaller N"; bok=0; }
    [ "$ent" -gt "$offrows" ] && plus="$plus N=$N:$offrows->$ent"
    if command -v xmllint >/dev/null 2>&1; then xmllint --noout "$TMP/b$N.xml" 2>/dev/null || { no "(bw) N=$N is not well formed"; bok=0; }; fi
    prev="$ent"
done
[ "$bok" = 1 ] && ok "(bp/bm/bw) --token-budget 1000..2000: rank prefixes, monotone in N, well formed"
if [ -n "$plus" ]; then ok "(b+) the freed bytes buy rows:$plus"; else no "(b+) no budget served more ranked entries than its undemoted twin"; fi

# (jb) --json under a soft target
run --json --token-budget=1300 >"$TMP/jb.json"; rcjb=$?; runoff --json --token-budget=1300 >"$TMP/jb.off"; rcjbo=$?
[ "$rcjb" -eq 0 ] && [ "$rcjbo" -eq 0 ] && [ -s "$TMP/jb.json" ] && [ -s "$TMP/jb.off" ] || no "(jb) the --json run exited $rcjb, its twin $rcjbo (both must answer)"
jb="$( rk "$TMP/jb.json" json )"; jbo="$( rk "$TMP/jb.off" json | awk '{ print $1 }' )"
jbl="$( echo "$jb" | awk '{ for( i = 3; i <= NF; ++i ) if( $i !~ /:/ ) printf "%s ", $i }' )"
if echo "$jb" | grep -q ':demote' && [ "$( echo "$jb" | awk '{ print $2 }' )" -ge "$jbo" ] && [ "$( prefix "$jbl" )" = yes ]; then
    ok "(jb) --json --token-budget=1300: pointers, $( echo "$jb" | awk '{ print $2 }' ) entries >= the twin's $jbo rows, a rank prefix"
else no "(jb) --json --token-budget=1300: [$jb] twin rows $jbo"; fi

# (xb) MCP budget_tokens
mcp "$TMP/xb.xml" 1300 env; mcp "$TMP/xb.off" 1300 "${OFF[@]}"
# an MCP call that answered nothing (the server failed, or returned no tool text) is no comparison: 0 rows would pass K >= the twin's
for f in xb.xml xb.off; do grep -q '<sigs' "$TMP/$f" || no "(xb) MCP $f holds no <sigs> block (the call failed)"; done
xb="$( rk "$TMP/xb.xml" )"; xbo="$( rk "$TMP/xb.off" | awk '{ print $1 }' )"
xbl="$( echo "$xb" | awk '{ for( i = 3; i <= NF; ++i ) if( $i !~ /:/ ) printf "%s ", $i }' )"
agree="$( python3 - "$xbl" "$( echo "$( rk "$TMP/b1300.xml" )" | awk '{ for( i = 3; i <= NF; ++i ) if( $i !~ /:/ ) printf "%s ", $i }' )" <<'PY'
import sys
a = { x[:-1]: x[-1] for x in sys.argv[1].split() }; b = { x[:-1]: x[-1] for x in sys.argv[2].split() }
print( ",".join( r for r in a if r in b and a[r] != b[r] ) or "ok" )
PY
)"
if echo "$xb" | grep -q ':demote' && [ "$( echo "$xb" | awk '{ print $2 }' )" -ge "$xbo" ] && [ "$( prefix "$xbl" )" = yes ] && [ "$agree" = ok ]; then
    ok "(xb) MCP budget_tokens=1300: pointers, $( echo "$xb" | awk '{ print $2 }' ) entries >= the twin's $xbo rows, a rank prefix, the CLI's reading on every shared rank"
else no "(xb) MCP budget_tokens=1300: [$xb] twin rows $xbo, disagreeing ranks: $agree"; fi

# (xf) a failed MCP refill render: the shipped block's readings are its own (CodeRabbit 4543325946)
mcp "$TMP/xf.xml" 1100 env RIPWIRE_TEST_MCP_ROWS_RENDER_FAIL=1
mcp "$TMP/xfn.xml" 1100 env   # the no-seam twin at the same budget
readings(){ python3 - "$1" <<'PY'
import re, sys
s = open( sys.argv[1] ).read()
tag = re.search( r'<sigs ([^>]*)>', s )
if not tag: print( "none" ); sys.exit()
a = dict( re.findall( r'(\w+)="([^"]*)"', tag.group( 1 ) ) )
dp = re.search( r'dropped_positive="(\d+)"', s )
sig = s[s.find( "<sigs" ):s.find( "</sigs>" )]
tail = s[s.find( "<tail" ):]; tail = tail[:tail.find( "</tail>" )] if "</tail>" in tail else ""
var = lambda t: [ int( m ) for m in re.findall( r'widget_config_variant_(\d+)', t ) ]
shown, tailed = var( sig ), var( tail )
allv = sorted( set( shown ) | set( tailed ) )
gap = "nogap" if allv and allv == list( range( 1, len( allv ) + 1 ) ) else "gap:" + ",".join( map( str, allv ) )
print( a.get( "shown", "?" ), a.get( "total", "?" ), dp.group( 1 ) if dp else "-", len( tailed ), gap )
PY
}
xf="$( readings "$TMP/xf.xml" )"; xn="$( readings "$TMP/xfn.xml" )"
read -r xfs xft xfd xftl xfg <<<"$xf"; read -r xns xnt xnd _ _ <<<"$xn"
if [ "$xf" = none ] || [ "$xn" = none ]; then no "(xf) an MCP answer holds no <sigs> tag (seam [$xf], no seam [$xn])"
elif [ "$xnd" != "$(( xnt - xns ))" ]; then no "(xf) premise: the no-seam answer's dropped_positive=$xnd is not total - shown = $(( xnt - xns )) (the identity this arm reads does not hold here)"
elif [ "$xfs" -ge "$xns" ] || [ "$xftl" -eq 0 ]; then no "(xf) premise: the seam answer shows $xfs rows (no-seam $xns) and its tail lists $xftl variants — no refill failed here"
else
    [ "$xfd" = "$(( xft - xfs ))" ] && ok "(xf1) a failed refill render: dropped_positive=$xfd = total $xft - shown $xfs (the shipped render's)" \
        || no "(xf1) a failed refill render: dropped_positive=$xfd, but the shipped <sigs> is total $xft - shown $xfs = $(( xft - xfs )) (a failed render's reading)"
    [ "$xfg" = nogap ] && ok "(xf2) a failed refill render: the tail lists the $xftl variants <sigs> does not show, in order (no gap)" \
        || no "(xf2) a failed refill render: variants in <sigs> + tail [$xfg] — the tail excluded rows a failed render showed"
fi

# (k8) TERM-HIT: a budgeted row a question term hits stays whole; (k8n) its premise; (k8d) the no-budget answer is untouched
k8(){ # k8 FILE -> "<hit rows past r10> <hit pointers> <unhit pointers>" over widget_config_variant_NN (hit: NN >= 05)
    python3 - "$1" <<'PY'
import re, sys
s = open( sys.argv[1] ).read(); s = s[s.find( "<sigs" ):s.find( "</sigs>" )]
hr = hp = up = 0
for m in re.finditer( r'<(d|t) [^>]*?(?:n|sym)="widget_config_variant_(\d+)"[^>]*?\br="(\d+)"', s ):
    hit = int( m.group( 2 ) ) >= 5
    if m.group( 1 ) == "t": hp += hit; up += not hit
    elif hit and int( m.group( 3 ) ) > 10: hr += 1
print( hr, hp, up )
PY
}
( cd "$TMP/t" && "$BIN" . --no-cache "--for=$TASK_K8" --token-budget=2000 ) >"$TMP/k8.xml"
( cd "$TMP/t" && "$BIN" . --no-cache "--for=$TASK_K8" ) >"$TMP/k8d.xml"
MCPTASK="$TASK_K8" mcp "$TMP/k8m.xml" 2000 env
read -r k8r k8h k8u <<<"$( k8 "$TMP/k8.xml" )"; read -r k8mr k8mh k8mu <<<"$( k8 "$TMP/k8m.xml" )"; read -r _ k8dh _ <<<"$( k8 "$TMP/k8d.xml" )"
# TOKEN-BUDGET-MONOTONE (2026-11-14): K8 is a budget-only regime (it runs only under a budget). The CLI's XML --for no longer
# re-decides its answer under --token-budget: it trims the default answer (test/budgetmonotonecheck.sh), so there K8 does not
# run and every ranked entry it keeps is the default answer's entry at that rank, pointer or row (k8c). MCP budget_tokens= keeps
# its own budget path, and K8 with it (k8 / k8n on the MCP answer, as before).
k8same(){ python3 - "$1" "$2" <<'PY'
import re, sys
ent = lambda p: { m.group( 3 ): m.group( 1 ) + ":" + m.group( 2 ) for m in re.finditer( r'<(d|t) [^>]*?(?:n|sym)="([^"]*)"[^>]*?\br="(\d+)"', ( lambda s: s[ s.find( "<sigs" ):s.find( "</sigs>" ) ] )( open( p ).read() ) ) }
a, d = ent( sys.argv[ 1 ] ), ent( sys.argv[ 2 ] )
bad = [ r for r in a if d.get( r ) != a[ r ] ]
print( "ok %d" % len( a ) if a and not bad else "bad ranks %s (of %d kept)" % ( ",".join( bad[ :6 ] ), len( a ) ) )
PY
}
k8c="$( k8same "$TMP/k8.xml" "$TMP/k8d.xml" )"
if [ "${k8c%% *}" = ok ]; then ok "(k8c) --token-budget=2000 (CLI XML): every kept ranked entry is the default answer's at that rank (${k8c#ok } kept): no budget-only regime"
else no "(k8c) the CLI budgeted answer is not the default one trimmed: $k8c"; fi
if [ "$k8mr" -ge 1 ] && [ "$k8mh" = 0 ]; then
    ok "(k8) MCP budget_tokens=2000: every variant zorbQuux hits stays a row ($k8mr of them past rank 10), none is a pointer"
else no "(k8) a term-hit variant was pointed under an MCP budget: rows past r10 $k8mr, pointers $k8mh"; fi
if [ "$k8mu" -ge 1 ]; then ok "(k8n) premise: the same MCP budgeted answer still points $k8mu variants no term hits"
else no "(k8n) premise: no pointer among the variants no term hits (MCP $k8mu) — the arm proves nothing"; fi
if [ "$k8dh" -ge 1 ]; then ok "(k8d) no budget: K8 does not run — $k8dh hit variant(s) past rank 10 are pointers in the default answer"
else no "(k8d) no hit variant is a pointer in the default answer ($k8dh): K8 ran without a budget, or the premise is gone"; fi

# (jt) the --json tail is funded from the rows at the cut as rendered, not from the bytes the pointers free
cp -R "$TMP/t" "$TMP/t2"
python3 - "$TMP/t2/src" <<'PY' || { echo "fixture generator failed"; exit 2; }
import os, sys
d = sys.argv[1]
for i in range( 6, 61 ):
    open( os.path.join( d, f"o{i}.cc" ), "w" ).write( f"// Widget config other {i}.\nint widget_config_other_{i}(int x) {{ return x + {i}; }}\n" )
s = ""
for i in range( 17, 41 ):
    s += f"""// Widget config variant {i}: a helper that reads one widget config field and checks the widget config parsed value.
int widget_config_variant_{i:02d}(int widget_config_parsed_value_argument_{i}, int widget_config_checked_value_argument_{i}) {{
  return widget_config_parsed_value_argument_{i} * {i} + widget_config_checked_value_argument_{i};
}}
"""
open( os.path.join( d, "cfg.cc" ), "a" ).write( s )
PY
jt=0
for N in 1600 2000 2500; do
    ( cd "$TMP/t2" && "$BIN" . --no-cache "--for=$TASK" --json --token-budget=$N ) >"$TMP/jt$N.json"; rca=$?
    ( cd "$TMP/t2" && "${OFF[@]}" "$BIN" . --no-cache "--for=$TASK" --json --token-budget=$N ) >"$TMP/jt$N.off"; rcb=$?
    r="$( python3 - "$TMP/jt$N.json" "$TMP/jt$N.off" <<'PY'
import json, sys
try:
    on, off = json.load( open( sys.argv[1] ) ), json.load( open( sys.argv[2] ) )
    ptr = sum( 1 for x in on["sigs"] if "pointer" in x ); a, b = on["tail"]["shown"], off["tail"]["shown"]
    print( "%d %d %d" % ( ptr, a, b ) )
except Exception as e:
    print( "ERR %s" % e )
PY
)"
    set -- $r
    if [ "$rca" -ne 0 ] || [ "$rcb" -ne 0 ] || [ "$1" = ERR ]; then no "(jt) N=$N: the runs exited $rca / $rcb ($r)"
    elif [ "$1" -lt 1 ] || [ "$3" -lt 1 ]; then no "(jt) N=$N premise: $1 pointers, the twin's tail $3 files (want >= 1 each)"
    elif [ "$2" -gt "$3" ]; then no "(jt) N=$N: the demoted answer's tail shows $2 files > its undemoted twin's $3 (the freed bytes funded twice)"
    else jt=$(( jt + 1 )); fi
done
[ "$jt" = 3 ] && ok "(jt) --json tail at N = 1600 2000 2500: never more files than the undemoted twin's (pointers and twin tails counted)"

[ "$fail" = 0 ] && echo "fordemoteallcheck: PASS" || echo "fordemoteallcheck: FAIL"
exit "$fail"

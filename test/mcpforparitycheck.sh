#!/usr/bin/env bash
# mcpforparitycheck.sh — round-4 finding F-03: the MCP `for` verb and the CLI `--for` lens must serve the
# SAME ranked candidate pool under defaults.
#
# WHAT BROKE. `forTaskText` (src/mcpverbs.h) took an `int topK` and both of its call sites — the `for`
# dispatch arm in src/mcp.h and the `batch` sub-verb — fed it the SERVER-WIDE `--top-k`, whose default is
# 200. That is the ranked MAP's row cap; the --for lens is documented to IGNORE it (cli.h honorsTopK, and
# --help's own --top-k paragraph), and the CLI lens accordingly caps its head at 40. So every MCP `for` call
# an agent could make ranked a 5x wider candidate pool than its CLI twin, and the `for` tool schema exposes
# no cap of its own, so no argument could reach the CLI's behavior. Measured on this repo before the fix:
# `parse arguments` reported dropped_positive="169" through MCP against the CLI's "11", off a 200-symbol head
# against a 40-symbol one, with a substantially different served symbol set.
#
# WHAT THIS GATE ASSERTS, and why it is these facts and not "byte-identical bundles". The two dialects
# deliberately serve DIFFERENT PAYLOAD: the CLI --for folds the Q3 quality lens onto each row (churn=/amp=/
# tested=) and reserves budget for the auto <bodies> block, while the MCP verb runs no git/clone pass. So
# their bundles differ in bytes by design, and the H1 trim ladder therefore drops a different NUMBER of rows
# on each side. What must NOT differ is the ranked candidate pool the ladder starts from:
#
#   (1) served + dropped_positive == the shared cap (serialize.h kForLensDefaultTopN) on BOTH dialects, for
#       every conceptual task. This is exactly droppedPositiveCount's three-bucket partition read back out:
#       the pool is the kept head, and both sides must have kept the same head.
#   (2) no CLI-served row is missing from the MCP set — the ladder drops tail-first, so the heavier CLI
#       bundle serves a SUBSET, never a different selection.
#   (3) on a narrow name-exact query, where neither bundle reaches its ceiling, the served sets are EXACTLY
#       equal and dropped_positive is absent on both — the exact-value parity arm.
#   (4) the server-wide `--top-k` is INERT for the MCP `for` verb, exactly as it is for the CLI `--for`.
#       This is the bug itself, asserted directly: `--mcp --top-k=5` and `--mcp --top-k=400` must produce
#       byte-identical `for` output, and so must the CLI at the same two values.
#
# Every arm was run RED against the pre-fix binary before the fix landed.
#
# Usage:  bash test/mcpforparitycheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/mcpforparitycheck.sh
# Exits non-zero on any failure.

set -u
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
# SIBLING-DEMOTE / DECL-TWIN run in every dialect (DEMOTE-ALL-DIALECTS, fordemoteall.h): the pools are read off the ranked entries
# (rows and the pointers printed in their place, rows.py below), so the gate reads the answers as shipped. fordemoteallcheck pins
# MCP's <sigs> byte-equal to the CLI's where the two answers carry the same guard inputs.
unset RIPWIRE_NO_SIBLING_DEMOTE RIPWIRE_NO_DECL_TWIN
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" mcpforparitycheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
cd "$ROOT"
echo "mcpforparitycheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
CORPUS="src"

# THE SHARED CAP, read out of the source rather than re-typed here: a gate that hardcodes 40 goes quietly
# inert the day the constant moves, and this whole file exists because two spellings of one number drifted.
CAP="$( sed -n 's/^inline constexpr int kForLensDefaultTopN *= *\([0-9]*\);.*/\1/p' src/serialize.h )"
if [ -z "$CAP" ]; then
    no "could not read kForLensDefaultTopN out of src/serialize.h — every arm below would measure nothing"
    echo "FAILURES ABOVE"; exit 1
fi
ok "shared cap read from source: kForLensDefaultTopN=$CAP"

# ── the two dialects, and the two facts read off each ────────────────────────────────────────────────────
# The served set is (file, rank, name) per ranked entry inside <sigs> — a <d> row, or a <t p= sym= r=/> demote pointer printed in its
# place (DEMOTE-ALL-DIALECTS: which rows print as pointers follows each dialect's own guards — the CLI's <h> hop rows keep their callees
# as rows, MCP's answer has none — so the pool is read off the entries, not their spelling) — NOT id=, which the emitter omits whenever
# it would equal the bare name, so an id-keyed comparison silently undercounts the scope-less rows (measured
# while writing this gate: 24 of 29 CLI rows on one task). RE-PINNED: P7 (terminality round A, lane R, 2026-09-05): the lens <sigs> is FLAT — <d … p="FILE" … r=N> rows in rank order, no <f p=> wrapper (test/forrankordercheck.sh) — the file is the row's own p=.
cat > "$TMP/rows.py" <<'PY'
import re, sys
s = sys.stdin.read()
m = re.search( r'<sigs[^>]*>(.*?)</sigs>', s, re.S )
body = m.group( 1 ) if m else ''
out = []
for d in re.finditer( r'<d ([^>]*)>|<t ([^>]* r="[0-9]+"[^>]*)>', body ):   # a row, or a demote pointer in its place (DEMOTE-ALL-DIALECTS)
    a = d.group( 1 ) or d.group( 2 )
    p = re.search( r'\bp="([^"]*)"', a )
    n = re.search( r'\b(?:n|sym)="([^"]*)"', a )
    r = re.search( r'\br="([^"]*)"', a )
    out.append( ( p.group( 1 ) if p else "?" ) + ":" + ( r.group( 1 ) if r else "?" ) + ":" + ( n.group( 1 ) if n else "?" ) )
print( "\n".join( sorted( out ) ) )
PY
cat > "$TMP/mcptext.py" <<'PY'
import sys, json
for line in sys.stdin:
    line = line.strip()
    if not line: continue
    try: d = json.loads( line )
    except Exception: continue
    c = d.get( "result", {} ).get( "content" )
    if c: print( c[0].get( "text", "" ) )
PY
dropped(){ python3 -c '
import re, sys
m = re.search( r"dropped_positive=\"([0-9]+)\"", sys.stdin.read() )
print( m.group( 1 ) if m else "0" )
'; }
cli_for(){ "$BIN" "$CORPUS" --for="$1" ${2:-} 2>/dev/null; }
mcp_for(){ printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"for","arguments":{"path":"%s","task":"%s"}}}\n' \
                  "$CORPUS" "$1" | "$BIN" --mcp ${2:-} 2>/dev/null | python3 "$TMP/mcptext.py"; }

# ── (1)+(2) the candidate pool, on four conceptual tasks ─────────────────────────────────────────────────
CONCEPTUAL=( "resolve call edges by name"
             "budget the emitted payload bytes"
             "cache the ingest result on disk"
             "quality delta baseline snapshot" )
pool_fail=0
subset_fail=0
for q in "${CONCEPTUAL[@]}"; do
    cli_for "$q"  >"$TMP/c.xml"
    mcp_for "$q"  >"$TMP/m.xml"
    if ! grep -q '<sigs' "$TMP/c.xml" || ! grep -q '<sigs' "$TMP/m.xml"; then
        no "(1) '$q' produced no <sigs> block on one of the two dialects — this task measured nothing"
        pool_fail=1; continue
    fi
    python3 "$TMP/rows.py" <"$TMP/c.xml" >"$TMP/c.rows"
    python3 "$TMP/rows.py" <"$TMP/m.xml" >"$TMP/m.rows"
    cserved=$( grep -c . "$TMP/c.rows" ); mserved=$( grep -c . "$TMP/m.rows" )
    cdrop=$( dropped <"$TMP/c.xml" );     mdrop=$( dropped <"$TMP/m.xml" )
    cpool=$(( cserved + cdrop ));         mpool=$(( mserved + mdrop ))
    if [ "$cpool" != "$CAP" ] || [ "$mpool" != "$CAP" ]; then
        no "(1) '$q': candidate pool CLI=$cpool MCP=$mpool, both must equal the shared cap $CAP (CLI $cserved+$cdrop, MCP $mserved+$mdrop)"
        pool_fail=1
    fi
    only_cli=$( LC_ALL=C comm -23 "$TMP/c.rows" "$TMP/m.rows" | grep -c . )
    if [ "$only_cli" != 0 ]; then
        no "(2) '$q': $only_cli row(s) served by the CLI are absent from the MCP set — the two ladders started from different heads"
        LC_ALL=C comm -23 "$TMP/c.rows" "$TMP/m.rows" | head -5
        subset_fail=1
    fi
done
[ "$pool_fail"   = 0 ] && ok "(1) served+dropped_positive == $CAP on BOTH dialects, all ${#CONCEPTUAL[@]} conceptual tasks"
[ "$subset_fail" = 0 ] && ok "(2) every CLI-served row is present in the MCP set on all ${#CONCEPTUAL[@]} tasks (the heavier bundle serves a subset)"

# ── (3) exact-value parity where neither bundle reaches its ceiling ──────────────────────────────────────
# A name-exact query serves a handful of rows, so the H1 ladder never fires and the two dialects have
# nothing left to differ about: identical sets, and dropped_positive absent on both. This is the arm that
# pins the VALUE, which the pre-existing droppedpositivecheck arm #6 (presence/absence only) could not.
NARROW=( "relevanceFloorCut" "editCheckContractVsHead" "adaptiveCut" )
exact_fail=0
for q in "${NARROW[@]}"; do
    cli_for "$q" >"$TMP/c.xml"
    mcp_for "$q" >"$TMP/m.xml"
    python3 "$TMP/rows.py" <"$TMP/c.xml" >"$TMP/c.rows"
    python3 "$TMP/rows.py" <"$TMP/m.xml" >"$TMP/m.rows"
    if [ "$( grep -c . "$TMP/c.rows" )" = 0 ]; then
        no "(3) '$q' resolved to nothing on the CLI — this arm measured nothing"
        exact_fail=1; continue
    fi
    if ! cmp -s "$TMP/c.rows" "$TMP/m.rows"; then
        no "(3) '$q': the served sets differ on a query neither bundle's ceiling touches"
        diff "$TMP/c.rows" "$TMP/m.rows" | head -6
        exact_fail=1
    fi
    if grep -q 'dropped_positive=' "$TMP/c.xml" || grep -q 'dropped_positive=' "$TMP/m.xml"; then
        no "(3) '$q': dropped_positive= present on a non-dropping query (CLI or MCP) — this arm's premise is gone"
        exact_fail=1
    fi
done
[ "$exact_fail" = 0 ] && ok "(3) identical served sets and no dropped_positive= on either dialect, all ${#NARROW[@]} narrow queries"

# ── (4) the server-wide --top-k is inert for BOTH surfaces (the bug, asserted directly) ──────────────────
INERT_Q="resolve call edges by name"
mcp_for "$INERT_Q" "--top-k=5"   >"$TMP/mk5.xml"
mcp_for "$INERT_Q" "--top-k=400" >"$TMP/mk400.xml"
if [ ! -s "$TMP/mk5.xml" ] || [ ! -s "$TMP/mk400.xml" ]; then
    no "(4) one of the --top-k MCP runs produced nothing — the inertness arm measured nothing"
elif cmp -s "$TMP/mk5.xml" "$TMP/mk400.xml"; then
    ok "(4) MCP for: --mcp --top-k=5 and --top-k=400 are byte-identical (the map's row cap does not reach this lens)"
else
    no "(4) MCP for honors the server-wide --top-k: $( wc -c <"$TMP/mk5.xml" ) vs $( wc -c <"$TMP/mk400.xml" ) bytes — the F-03 defect"
fi
cli_for "$INERT_Q" "--top-k=5"   >"$TMP/ck5.xml"
cli_for "$INERT_Q" "--top-k=400" >"$TMP/ck400.xml"
cmp -s "$TMP/ck5.xml" "$TMP/ck400.xml" \
    && ok "(4) CLI --for: --top-k is inert too (the documented behavior the MCP twin now matches)" \
    || no "(4) CLI --for moved with --top-k — the reference this parity is measured against is not what it claims"

# ── (5) budget_tokens on this twin is never a SILENT overshoot — the CLI rule, stated for the dialect ─────
# forbudget-soft (2026-10-14, rule 4): budget_tokens is now a SOFT target over the <sigs> rows on both the CLI and this twin —
# est_tokens may exceed it and over_ceiling= never fires on it. The "est_tokens <= budget OR over_ceiling" clause described
# below is replaced by NOLBL + ST + NX (see the arm); the echo and served-or-declared price clauses are unchanged.
# THE FAMILY RULE (METHODOLOGY §9 #2 + #4, and the CLI half of it: fornotesbudgetcheck arm 6). A caller who
# states a ceiling gets one of exactly two honest answers, never a third:
#   • the price is SERVED — est_tokens= on the root — and then est_tokens <= budget_tokens, or the root
#     carries over_ceiling="1" saying it does not (the CLI's rule, verbs_for.h, F2);
#   • the price is DECLARED ABSENT — est_tokens named in this dialect's lens= list — which is the posture
#     this twin holds today: it is shaped by the server's payload byte cap, not priced against the caller's
#     ceiling, so it says so on the root instead of printing a number it did not compute.
# Silence is the third answer and the one this arm forbids: no price, no declaration, and a budget_tokens=
# the caller cannot check the answer against. The disjunction is written so lane F's F5 (pricing this bundle
# rather than declaring it) LANDS THROUGH this gate instead of needing it rewritten — the day est_tokens is
# served here, the first clause takes over and the overshoot must be labelled exactly as the CLI labels it.
# Also asserted: the stated ceiling is echoed at all (H9's budget_tokens= on the root); a bundle shaped
# against a ceiling nobody can read is the defect H9 closed on the CLI and this twin inherited.
# RED, MEASURED, three ways: on 77004e5c (pre-F2) the served-price clause fails the moment a price is served
# unlabelled; dropping the lens= declaration while still not serving the number fails the second clause; and
# removing the budget_tokens= splice (mcpverbs.h, the H9 insert) fails the echo clause on every rung.
mcp_for_budget(){ printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"for","arguments":{"path":"%s","task":"%s","budget_tokens":%s}}}\n' \
                         "$CORPUS" "$1" "$2" | "$BIN" --mcp 2>/dev/null | python3 "$TMP/mcptext.py"; }
# forbudget-soft (rule 4): the soft target's bytes per token (read from source: a missing constant FAILS every rung) and the
# uncut reference (a wide target serves the MCP rows uncut) the ST maximality reads the next row's bytes from.
TBPT="$( python3 -c "import re,sys; s=open(sys.argv[1]).read(); g=lambda k:float(re.search(r'inline constexpr double '+k+r' *= *([0-9.]+);',s).group(1)); print(g('kMinBytesPerToken')*g('kBudgetHeadroom'))" src/serialize.h 2>/dev/null )"
# ST-RANK (lane fx1-two-reds, 2026-11-21): the reference is read with the two demote rules OFF. Under budget_tokens SIBLING-DEMOTE and
# DECL-TWIN run AFTER the ladder has cut the rows (fordemoteall.h: the rows stay a rank prefix, priced as rows), so the next unit past
# a cut is the next RANK at its ROW cost. The demoted reference prints those ranks as <t r=> pointers with no row cost, and the
# rows-only reading skipped them: on the merged src/ at budget_tokens=1600 the cut is ranks 1..11 + rank 12 (demoted to a pointer),
# and ST compared rank 15 (120 B) where the ladder's next unit is rank 13 (a 367 B row that first fits at budget_tokens=1621).
RIPWIRE_NO_SIBLING_DEMOTE=1 RIPWIRE_NO_DECL_TWIN=1 mcp_for_budget "$INERT_Q" 100000 >"$TMP/mcp_ref.xml"
cat > "$TMP/mcpst.py" <<'PY'
# mcpst.py REF N BYTES_PER_TOKEN < answer: "OK|BAD ST ..." — the rows' charge (bytes inside <sigs> plus the zero cx=/ccx=/in=
# the lean spelling elides: the ladder's entryCost) fits T or is the 1..4 floor; a cut is maximal and carries next_budget_tokens > N
import re, sys
def rows( s, lean = False ):
    m = re.search( r'<sigs\b([^>]*)>(.*?)</sigs>', s, re.S )
    if not m: return None
    out = []; elided = 0
    ptrs = [ int( p ) for p in re.findall( r'<t [^>]*\br="(\d+)"', m.group( 2 ) ) ]   # ranks served as DEMOTE pointers in place of a row
    for d in re.finditer( r'<d ([^>]*)>.*?</d>|<d ([^>]*)/>', m.group( 2 ), re.S ):
        a = d.group( 1 ) or d.group( 2 ); r = re.search( r'\br="(\d+)"', a ); row = d.group( 0 )
        # lean: the row as the ladder serves it past a cut — no <doc>, no e= (the uncut reference keeps both; it never cuts)
        row = re.sub( r' e="\d+"', '', re.sub( r'<doc>.*?</doc>', '', row, flags = re.S ) ) if lean else row; pr = len( row.encode() )
        c = pr + sum( n for k, n in ( ( "cx", 7 ), ( "ccx", 8 ), ( "in", 7 ) ) if not re.search( r'\b' + k + r'="', a ) )
        elided += c - pr; out.append( ( int( r.group( 1 ) ) if r else 10**9, c ) )
    out.sort()
    return m.group( 1 ), out, len( m.group( 2 ).encode() ) + elided, ptrs
try: n, bpt = int( sys.argv[ 2 ] ), float( sys.argv[ 3 ] )
except ValueError: print( "BAD premise: no numeric budget / bytes-per-token constant" ); sys.exit( 0 )
ans = sys.stdin.read()
a, ref = rows( ans ), rows( open( sys.argv[ 1 ] ).read(), lean = True )
# round C (forbudget-soft, owner decision 2026-10-14: RESERVE SECTIONS FIRST; rule 4): the sections served before the tail
# (<hdr> rows, <lego>, <compose>, <routes>) are reserved first and the rows past the cut fill what they leave of T — the
# maximality bound is T less those sections' bytes (U, read off the answer); the tail rides on top on this twin
after = ans.split( '</sigs>', 1 )[ 1 ] if '</sigs>' in ans else ''
U = len( after.split( '<tail', 1 )[ 0 ].encode() ) + sum( len( h.encode() ) for h in re.findall( r'<hdr [^>]*/>', ans.split( '<sigs', 1 )[ 0 ] ) )
if a is None or ref is None or not ref[ 1 ]: print( "BAD premise: no <sigs> rows (answer or uncut reference)" ); sys.exit( 0 )
T = int( n * bpt ); attrs, ar, charged, ptrs = a; k = len( ar ); bad = []
# ST-RANK: the next unit past the cut is the lowest rank the answer serves neither as a row nor as a pointer, at its row cost in the
# undemoted reference (a rank prefix: the first rank past the last served one), read lean: a row past the cut ships without its
# <doc> and e= (measured on this corpus: ranks 11-15 at budget_tokens=1800 are exactly the reference rows less both), so the
# uncut row's doc bytes no longer hide an under-fill (an under-fill mutant of 200 B passed the uncut reading at every rung)
served = { r for r, _ in ar } | set( ptrs ); cost = dict( ref[ 1 ] ); nxt = 1
while nxt in served: nxt += 1
if not ( charged <= T or k <= 4 ): bad.append( "rows charged %d B > T=%d with %d rows (floor 4)" % ( charged, T, k ) )
if nxt in cost:
    if charged + cost[ nxt ] <= T - U - 160: bad.append( "cut at %d rows + %d pointers with the next rank (r=%d, %d B) fitting T less the sections (U=%d)" % ( k, len( ptrs ), nxt, cost[ nxt ], U ) )
    nb = re.search( r'\bnext_budget_tokens="([0-9]+)"', attrs )
    if not ( 'capped="1"' in attrs and nb and int( nb.group( 1 ) ) > n ): bad.append( "NX: a cut without capped + next_budget_tokens > %d" % n )
print( "%s ST rows=%d/%d ptrs=%d next_r=%s charged=%d T=%d U=%d%s" % ( "BAD" if bad else "OK", k, len( ref[ 1 ] ), len( ptrs ), nxt if nxt in cost else "-", charged, T, U,
                                                                     ( ": " + "; ".join( bad ) ) if bad else "" ) )
PY
for tb in 900 1200 1600 2000 6000; do
    b="$( mcp_for_budget "$INERT_Q" "$tb" )"
    root="$( printf '%s' "$b" | sed -n 's/^\(<[^>]*>\).*/\1/p' | head -1 )"
    if [ -z "$root" ]; then
        no "(5) budget_tokens=$tb: the MCP for verb produced no root element — nothing to check the ceiling against"
        continue
    fi
    case "$root" in
        *"budget_tokens=\"$tb\""*) ;;
        *) no "(5) budget_tokens=$tb: the stated ceiling is not echoed on the root — a bundle shaped against a ceiling nobody can read (H9)"; continue ;;
    esac
    est="$( printf '%s' "$root" | grep -o 'est_tokens="[0-9]*"' | head -1 | tr -dc '0-9' )"
    if [ -n "$est" ]; then
        # forbudget-soft (rule 4): MCP `for` budget_tokens is a SOFT target over the <sigs> rows, so "est_tokens <= budget OR
        # over_ceiling" is replaced by NOLBL (never over_ceiling= on budget_tokens; est_tokens may exceed it) + ST (the rows'
        # charged bytes fit T = N x kMinBytesPerToken x kBudgetHeadroom, or are the rank 1..4 floor; a cut is maximal against
        # the uncut wide-target answer) + NX (a cut carries next_budget_tokens= above N). RED on base (d4325a8c): over_ceiling="1"
        # at 900/2000 and a hard cut far short of T (900: 4 rows).
        st="$( printf '%s' "$b" | python3 "$TMP/mcpst.py" "$TMP/mcp_ref.xml" "$tb" "$TBPT" )"
        case "$root" in *'over_ceiling'*) lab=1 ;; *) lab=0 ;; esac
        if [ "$lab" -eq 0 ] && [ "${st%% *}" = OK ]; then
            ok "(5) budget_tokens=$tb: price SERVED (est_tokens=$est), no over_ceiling on the soft target, $st"
        else
            no "(5) budget_tokens=$tb: est_tokens=$est over_ceiling=$lab (NOLBL: must be 0) — $st"
        fi
    else
        case "$root" in
            *'lens="'*'est_tokens'*'"'*) ok "(5) budget_tokens=$tb: price DECLARED ABSENT in lens= (shaped by the server's byte cap, not priced) — not silent" ;;
            *) no "(5) budget_tokens=$tb: no est_tokens= and no est_tokens in lens= — the caller cannot tell the bundle fits the ceiling it stated" ;;
        esac
    fi
done

# ── (6) no_route: the CLI's own recovery from a route MIS-FIRE, reachable from MCP (audit F-R1-07) ────────
# `for`'s header names WHICH ranker answered and why. Until 2026-09-10 an agent that read route= and
# disagreed had no way to ask for the other one: the server refused `no_route` by name, so the CLI's own
# answer to a mis-fire was unreachable from the MCP surface. These arms are RED against a pre-change binary
# (the first returns -32602 "unknown field: 'no_route'").
mcp_for_nr(){ printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"for","arguments":{"path":"%s","task":"%s","no_route":%s}}}\n' \
                     "$CORPUS" "$1" "$2" | "$BIN" --mcp 2>/dev/null | python3 "$TMP/mcptext.py"; }
# RE-AUTHORED 2026-09-12 (row 6, route= as a code): "parse tree" routes subtoken+body:broad on this corpus — the SAME
# ranker no_route forces — so the served sets could only ever differ by what the 97 B route note displaced from the
# byte-shaped <sigs>; with the note down to 23 B they were identical, and the arm went red on an artefact. An
# identifier query routes name-exact, so no_route:true really changes the ranker (and the served set) here.
NR_Q="escapeXml"
mcp_for     "$NR_Q"        >"$TMP/nr.routed.xml"
mcp_for_nr  "$NR_Q" true   >"$TMP/nr.off.xml"
cli_for     "$NR_Q"        >"$TMP/nr.cli.routed.xml"
cli_for     "$NR_Q" --no-route >"$TMP/nr.cli.off.xml"
grep -q 'route="' "$TMP/nr.routed.xml" \
    && ok "(6) MCP for still discloses route= by default" \
    || no "(6) MCP for lost its route= disclosure"
# FIRST, that the call ANSWERED. A refused call returns no content, and an empty document trivially
# satisfies "no route=" and "not the routed row set" — the two arms below would then pass against a binary
# that does not know the argument at all. Measured while writing this gate: against the pre-change binary
# those two arms went green on emptiness, which is exactly the false-green this arm exists to prevent.
if ! grep -q '<sigs' "$TMP/nr.off.xml"; then
    no "(6) no_route:true returned no bundle at all (refused?) — every arm below would measure emptiness"
fi
# The CLI emits NO route= under --no-route (there is no route to disclose), and the MCP twin must not
# invent one. Asserted against the CLI's own behavior, not against a remembered rule.
if grep -q 'route="' "$TMP/nr.cli.off.xml"; then
    no "(6) the CLI --no-route now emits a route= — this arm's premise moved, re-derive it"
else
    grep -q 'route="' "$TMP/nr.off.xml" \
        && no "(6) MCP no_route:true still emitted a route= the CLI --no-route does not" \
        || ok "(6) MCP no_route:true emits no route=, exactly as the CLI --no-route"
fi
# The point of the escape hatch: it must actually change the answer the way the CLI's does. Same served
# set as the CLI's --no-route on this repo's own measured mis-fire ("parse tree" routes name-exact and
# misses parseTree, which --no-route finds at rank 1) — subset, for the same payload reason arm (2) gives.
python3 "$TMP/rows.py" <"$TMP/nr.off.xml"     >"$TMP/nr.off.rows"
python3 "$TMP/rows.py" <"$TMP/nr.cli.off.xml" >"$TMP/nr.cli.off.rows"
python3 "$TMP/rows.py" <"$TMP/nr.routed.xml"  >"$TMP/nr.routed.rows"
if [ ! -s "$TMP/nr.off.rows" ] || [ ! -s "$TMP/nr.cli.off.rows" ]; then
    no "(6) one of the two no-route dialects served no rows — this arm measured nothing"
else
    cmp -s "$TMP/nr.off.rows" "$TMP/nr.routed.rows" \
        && no "(6) no_route:true served the SAME rows as the routed call — the argument is inert" \
        || ok "(6) no_route:true changes the served set, as --no-route does on the CLI"
    missing="$( LC_ALL=C comm -23 "$TMP/nr.cli.off.rows" "$TMP/nr.off.rows" | head -3 )"
    [ -z "$missing" ] \
        && ok "(6) every CLI --no-route row is present in the MCP no_route set" \
        || no "(6) MCP no_route dropped CLI --no-route rows: $( printf '%s' "$missing" | tr '\n' ' ' )"
fi
# Typed, like every other MCP argument: a quoted "true" is a STRING and refuses rather than being guessed.
QT="$( printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"for","arguments":{"path":"%s","task":"x","no_route":"true"}}}\n' "$CORPUS" | "$BIN" --mcp 2>/dev/null )"
case "$QT" in *'invalid value for field: no_route'*) ok "(6) a quoted \"true\" refuses by name, never read as absent";; *) no "(6) no_route:\"true\" did not refuse: $( printf '%s' "$QT" | head -c 160 )";; esac
# explore (and its pack_task alias) route too, and declare the same argument.
EX="$( printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"pack_task","arguments":{"path":"%s","task":"%s","no_route":true}}}\n' "$CORPUS" "$NR_Q" | "$BIN" --mcp 2>/dev/null | python3 "$TMP/mcptext.py" )"
{ [ -n "$EX" ] && ! printf '%s' "$EX" | grep -q 'route="'; } \
    && ok "(6) explore/pack_task honors no_route too (bundle served, no route=)" \
    || no "(6) explore/pack_task did not honor no_route"
# A verb that does NOT route must still refuse the argument — the declaration is per-verb, not global.
GR="$( printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"grep","arguments":{"path":"%s","pattern":"x","no_route":true}}}\n' "$CORPUS" | "$BIN" --mcp 2>/dev/null )"
case "$GR" in *"unknown field: 'no_route'"*) ok "(6) a non-routing verb still refuses no_route by name";; *) no "(6) grep accepted no_route: $( printf '%s' "$GR" | head -c 160 )";; esac

# ── (6b) T14 REGRESSION (review rv-t14a.md finding 1): confidence=/margin_pct= must agree between the
#    CLI and MCP dialects under no-route, on a query with a genuine sharp cliff and a LARGE positive-
#    score population — exactly the shape runForLens's own homonym-decline gate used to mislabel (it
#    read the route as `!isConceptualRoute(routeTag)`, true on BOTH "subtoken+body" and the un-routed
#    default "no-route", so --no-route --adaptive declined a real cliff and reported a fabricated
#    same-name count). MCP `for`'s confidence=/margin_pct= is disclosure-only (H14) and was already
#    correct (it reads rc.which directly) — the CLI is what drifted, so this arm is CLI-vs-MCP, not
#    just CLI-vs-itself. estimateExpandBodyTokens is the same query arm (e)/(i) of adaptivecheck.sh use
#    for its large scored population (>50) and floor-clamped kept (5).
SHARP_Q="estimateExpandBodyTokens"
cli_for    "$SHARP_Q" --no-route >"$TMP/sharp.cli.xml"
mcp_for_nr "$SHARP_Q" true       >"$TMP/sharp.mcp.xml"
CLI_CONF="$( grep -oE 'confidence="[^"]*" margin_pct="[^"]*"' "$TMP/sharp.cli.xml" | head -1 )"
MCP_CONF="$( grep -oE 'confidence="[^"]*" margin_pct="[^"]*"' "$TMP/sharp.mcp.xml" | head -1 )"
{ [ -n "$CLI_CONF" ] && [ "$CLI_CONF" = "$MCP_CONF" ] && printf '%s' "$CLI_CONF" | grep -q 'confidence="high"'; } \
    && ok "(6b) CLI/MCP agree under no-route on a sharp cliff: $CLI_CONF (never a homonym-decline low)" \
    || no "(6b) CLI/MCP disagree or mislabeled under no-route: cli='$CLI_CONF' mcp='$MCP_CONF'"

# ── determinism + well-formedness on the MCP dialect ─────────────────────────────────────────────────────
mcp_for "$INERT_Q" >"$TMP/d1.xml"; mcp_for "$INERT_Q" >"$TMP/d2.xml"
cmp -s "$TMP/d1.xml" "$TMP/d2.xml" \
    && ok "MCP for output is byte-identical across two runs" \
    || no "MCP for output is not deterministic"
if command -v xmllint >/dev/null 2>&1; then
    xmllint --noout "$TMP/d1.xml" 2>/dev/null \
        && ok "MCP for output is well-formed XML (G4)" || no "MCP for output is not well-formed"
else
    printf '  SKIP  xmllint (not installed)\n'
fi


# ── (7) THE sc= READING IS PRESENT-ONLY ON BOTH DIALECTS (CodeRabbit, PR #215) ───────────────────────────
# THE DEFECT. The CLI lens made both droppable readings present-only — the sc= clause rides only when a row
# this bundle could serve actually carries a scope (verbs_for.h forScPresent), the route= code only when the
# root carries route= — while this twin appended kForIdRouteLegend UNCONDITIONALLY. On a scope-free corpus the
# MCP answer therefore DEFINED an attribute no row carried, and the signatures-budget exemption a few lines
# below hand-built the same decision a second time, so the bytes emitted and the bytes exempted could disagree.
# Both surfaces now ask rw::forIdRouteLegendParts once and use `.sc`/`.route` to append and `.bytes()` to
# exempt: four sites, one rule.
#
# WHY BOTH DIRECTIONS. A one-sided pin (absent on a flat corpus) would pass on a binary that never emits the
# clause at all, which is the opposite defect — a first-screen attribute with no definition anywhere in the
# document. So the arm reads the same rule twice: the scope-free fixture must have it on NEITHER dialect, and
# the scoped corpus must have it on BOTH. RED on the pre-fix binary: flat corpus, CLI 0, MCP 1.
SC_CLAUSE='sc=scope (full id p::sc::n)'
FLAT="$TMP/flatcorpus"
mkdir -p "$FLAT"
cat > "$FLAT/flat.c" <<'FLATSRC'
int widgetPingRouteAlpha( int a ) { return a + 1; }
int widgetPingRouteBeta( int a ) { return widgetPingRouteAlpha( a ) + 2; }
int widgetPingRouteGamma( int a ) { return widgetPingRouteBeta( a ) + 3; }
FLATSRC
mcp_for_at(){ printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"for","arguments":{"path":"%s","task":"%s"}}}\n' \
                     "$1" "$2" | "$BIN" --mcp 2>/dev/null | python3 "$TMP/mcptext.py"; }
FLAT_Q="widget ping route"
# L1 (2026-09-19): the CLI default legend is compact and words the scope reading differently; this arm reads the
# FULL legend's sc= clause (the MCP twin serves that wording), so both CLI runs ask for --legend=full -- class cap off, since over
# it --legend=full is served the default page and its core legend (LEGEND-FULL-LEAK, legendfullcapcheck).
RIPWIRE_CLASS_BUDGET=0 "$BIN" "$FLAT" --for="$FLAT_Q" --no-cache --legend=full >"$TMP/sc_flat_cli.xml" 2>/dev/null   # status: the (7) sc= arm reads the content (an empty answer fails it)
mcp_for_at "$FLAT" "$FLAT_Q"                >"$TMP/sc_flat_mcp.xml"
RIPWIRE_CLASS_BUDGET=0 cli_for "$INERT_Q" --legend=full >"$TMP/sc_scoped_cli.xml"   # status: the (7) sc= arm reads the content (an empty answer fails it)
mcp_for "$INERT_Q" >"$TMP/sc_scoped_mcp.xml"
sc_has(){ grep -qF "$SC_CLAUSE" "$1" && echo 1 || echo 0; }
# the premise: both fixtures must have produced a bundle with a header at all
if ! grep -q '<sigs' "$TMP/sc_flat_cli.xml" || ! grep -q '<sigs' "$TMP/sc_flat_mcp.xml" \
   || ! grep -q '<sigs' "$TMP/sc_scoped_cli.xml" || ! grep -q '<sigs' "$TMP/sc_scoped_mcp.xml"; then
    no "(7) one of the four runs served no <sigs> bundle — the sc= presence arm measured nothing"
else
    flatC="$( sc_has "$TMP/sc_flat_cli.xml" )"; flatM="$( sc_has "$TMP/sc_flat_mcp.xml" )"
    scopC="$( sc_has "$TMP/sc_scoped_cli.xml" )"; scopM="$( sc_has "$TMP/sc_scoped_mcp.xml" )"
    { [ "$flatC" = 0 ] && [ "$flatM" = 0 ]; } \
        && ok "(7) scope-free corpus: NEITHER dialect defines sc= (CLI=$flatC MCP=$flatM) — no reading for an attribute no row carries" \
        || no "(7) scope-free corpus: the sc= reading is present-only on one dialect and unconditional on the other (CLI=$flatC MCP=$flatM) — the parity gap"
    { [ "$scopC" = 1 ] && [ "$scopM" = 1 ]; } \
        && ok "(7) scoped corpus ($CORPUS): BOTH dialects define sc= (CLI=$scopC MCP=$scopM) — the attribute a reader meets has a definition" \
        || no "(7) scoped corpus ($CORPUS): sc= rides the rows but only $((scopC + scopM)) of 2 dialects define it (CLI=$scopC MCP=$scopM)"
fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit "$fail"

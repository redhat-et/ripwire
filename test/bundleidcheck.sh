#!/usr/bin/env bash
# bundleidcheck.sh — the P2.3/P2.4 "the flagship bundles carry a usable chain key, and never a false zero" gate.
#
#   test/bundleidcheck.sh                       # uses build/ripwire on test/fixture
#   RIPWIRE_BIN=asan/ripwire test/bundleidcheck.sh
#
# --for / --pack-task / --from-trace are the verbs an agent ORIENTS with, and the next move after reading one
# is always to chain into --expand=SYM / --callers=SYM. Before P2.3 their <d> rows carried l=/cx=/ccx= and the
# raw signature text but NO name and NO id, so chaining meant parsing a C++ declarator out of text like
# `inline HashMap<...> loadCache( const std::string&...`. And --pack-task/--from-trace printed in="0" on EVERY
# row while --for reported the real fan-in for the same symbol in the same run — a false zero that reads as
# "nobody calls this". This gate asserts:
#   * every <d> row of all three verbs carries n=.
#   * id= is emitted exactly when the canonical id ADDS an enclosing scope, and equals the DEFAULT map's id=
#     for the same symbol (one canonical id form across lenses — the --plan-lanes prerequisite).
#   * --for and --pack-task agree on in= for every symbol both bundles name (never 0-vs-real).
#   * no bundle asserts in="0" without a fan-in source: --from-trace OMITS the attribute instead.
#   * the added attributes are ACCOUNTED for, not overflowed — a --token-budget=N run's SECTIONS still fit its own
#     reported ceiling (forbudget-soft: an explicit --pack-task --token-budget is a soft target — the header is never
#     charged and never labelled over_ceiling; the default --pack-task keeps the hard fit-or-label rule), and --for's
#     est_tokens still matches the bytes actually delivered.
#   * determinism (run twice → byte-identical) + well-formed XML on all three verbs.
# Mutation-tested: the n=-presence assertion is checked to actually FAIL on a row stripped of n=.
# Exits non-zero on any failure.

set -u
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" bundleidcheck   # a binary that cannot run fails every arm: stop before them
cd "$ROOT"
echo "bundleidcheck: BIN=$BIN"

# LB-A (relevance floor, r10 round): the task names Point explicitly. It used to be "compute perimeter
# distance", on which the fixture's only SCOPED symbol (Point) scores zero — it reached the bundle purely as
# quota padding, which the floor now drops. Arm (2) is about whether a scoped row's id= matches the default
# map's canonical id, not about whether an unrelated row gets padded in, so the task reaches Point directly.
TASK="compute perimeter distance Point"
FIX="test/fixture"

# a stack trace pointing INTO the fixture, so --from-trace has in-corpus frames to rank
cat > "$TMP/trace.txt" <<'EOF'
    #0 0x1 in distance test/fixture/geometry.cpp:5
    #1 0x2 in perimeter test/fixture/geometry.cpp:13
    #2 0x3 in diagonal test/fixture/sub/consumer.cpp:9
EOF

"$BIN" "$FIX" --no-cache --for="$TASK"        >"$TMP/for.xml"   2>/dev/null
# L1 (2026-09-19): the CLI default legend is compact and spells `<sigs><d n= sc= l= p=>` inside its comment, which
# drows() reads as a row; the --pack-task runs ask for the full legend (rows identical across postures).
"$BIN" "$FIX" --no-cache --pack-task="$TASK" --legend=full >"$TMP/task.xml"  2>/dev/null
"$BIN" "$FIX" --no-cache --from-trace="$TMP/trace.txt" >"$TMP/trace.xml" 2>/dev/null
"$BIN" "$FIX" --no-cache                      >"$TMP/map.xml"   2>/dev/null

for f in for task trace map; do
    [ -s "$TMP/$f.xml" ] || no "$f bundle is empty — the rest of this gate is meaningless"
done

# every <d …> opening tag, one per line
drows(){ sed 's/></>\n</g' "$1" | grep -E '^<d ' ; }

# ── 1) every <d> row of all three flagship bundles carries n= ─────────────────────────────────────────
for v in for task trace; do
    TOTAL="$( drows "$TMP/$v.xml" | wc -l | tr -d ' ' )"
    NAMED="$( drows "$TMP/$v.xml" | grep -cE '^<d [^>]* n="' )"
    [ "$TOTAL" -gt 0 ] || { no "$v: no <d> rows at all — cannot assert n="; continue; }
    [ "$TOTAL" = "$NAMED" ] \
        && ok "$v: all $TOTAL <d> rows carry n= (the chain key into --expand/--callers)" \
        || no "$v: only $NAMED of $TOTAL <d> rows carry n="
done

# mutation control: the same assertion must FAIL on a row with n= stripped
MUT="$( drows "$TMP/for.xml" | head -1 | sed 's/ n="[^"]*"//' )"
printf '%s\n' "$MUT" | grep -qE '^<d [^>]* n="' \
    && no "mutation control: an n=-stripped row still matched the presence test (the test is vacuous)" \
    || ok "mutation control: an n=-stripped row correctly fails the presence test"

# ── 2) id= — emitted exactly when scoped, and identical to the DEFAULT map's canonical id ─────────────
# The fixture's only scoped symbol is Point (a C++ class); free functions must stay id-less (zero token cost).
# row 6 (2026-09-12): the identity attribute is the SHORT id sc= (the enclosing scope) on both surfaces; the
# canonical id composes as p::sc::n, so agreement is "the same sc= for Point" — the path half is the row's own p=.
MAP_ID="$( grep -o '<s [^>]*n="Point"[^>]*>' "$TMP/map.xml" | grep -o 'sc="[^"]*"' | head -1 )"
FOR_ID="$( drows "$TMP/for.xml" | grep -E ' n="Point"' | grep -o 'sc="[^"]*"' | head -1 )"
if [ -n "$MAP_ID" ]; then
    [ "$MAP_ID" = "$FOR_ID" ] \
        && ok "sc= agrees with the default map's scope for Point ($MAP_ID)" \
        || no "sc= disagrees with the default map: map=$MAP_ID bundle=${FOR_ID:-<absent>}"
else
    no "default map emitted no sc= for Point — the fixture changed; re-anchor this assertion"
fi
SCOPELESS_WITH_ID="$( drows "$TMP/for.xml" | grep -E ' n="(distance|perimeter)"' | grep -c 'sc="\| id="' )"
[ "$SCOPELESS_WITH_ID" = "0" ] \
    && ok "sc= omitted on scope-less symbols (canonical id == bare name → no token cost)" \
    || no "id= emitted on $SCOPELESS_WITH_ID scope-less row(s) — it must add disambiguation or be absent"

# ── 3) --for and --pack-task agree on in= for every symbol BOTH bundles name ──────────────────────────
python3 - "$TMP/for.xml" "$TMP/task.xml" <<'PY' >"$TMP/incmp.txt" 2>&1
import re, sys

def rows( path ):
    text = open( path, encoding = 'utf-8' ).read()
    out  = {}
    # RE-PINNED: P7 (terminality round A, lane R, 2026-09-05): the lens <sigs> is FLAT — <d … p="FILE" … r=N> rows in rank order, no <f p=> wrapper (test/forrankordercheck.sh) — every <d> row carries its own p=, so the key reads it off the row
    for m in re.finditer( r'<d ([^>]*)>', text ):
        attrs = dict( re.findall( r'(\w+)="([^"]*)"', m.group( 1 ) ) )
        if 'n' not in attrs or 'l' not in attrs: continue
        # lean-answers lane: the --for lens omits a zero in= on an r= row and its legend says so ("absent cx/ccx/in = 0"),
        # so on THAT answer an absent in= reads 0 — the same fact in the new spelling; pack-task still prints every in=.
        if zeroAbsent and 'r' in attrs and 'in' not in attrs: attrs[ 'in' ] = '0'
        out[ ( attrs.get( 'p', '' ), attrs['l'], attrs['n'] ) ] = attrs.get( 'in' )
    return out

forText = open( sys.argv[1], encoding = 'utf-8' ).read()
if 'absent cx/ccx/in = 0' not in forText and 'each absent when 0' not in forText:
    print( 'MISMATCH legend: the --for answer omits zeros without saying absent = 0' )
zeroAbsent = True
a = rows( sys.argv[1] )
zeroAbsent = False
b = rows( sys.argv[2] )
shared = sorted( set( a ) & set( b ) )
bad    = [ ( k, a[k], b[k] ) for k in shared if a[k] != b[k] ]
print( 'shared=%d' % len( shared ) )
print( 'missing_in_task=%d' % sum( 1 for k in shared if b[k] is None ) )
for k, x, y in bad: print( 'MISMATCH %s for=%s task=%s' % ( k, x, y ) )
PY
SHARED="$( grep -o 'shared=[0-9]*' "$TMP/incmp.txt" | cut -d= -f2 )"
MISM="$( grep -c '^MISMATCH' "$TMP/incmp.txt" )"
[ -n "${SHARED:-}" ] && [ "$SHARED" -gt 0 ] \
    && ok "--for and --pack-task name $SHARED symbol(s) in common (the comparison is non-vacuous)" \
    || no "--for and --pack-task share no symbols — cannot compare in=; $( head -3 "$TMP/incmp.txt" )"
[ "$MISM" = "0" ] \
    && ok "--for and --pack-task agree on in= for every shared symbol" \
    || no "in= disagrees between --for and --pack-task: $( grep '^MISMATCH' "$TMP/incmp.txt" | head -3 )"
# and the real values must actually be present (not "agreeing" by both being absent)
grep -q 'missing_in_task=0' "$TMP/incmp.txt" \
    && ok "--pack-task carries a real in= on every shared row (no dropped attribute)" \
    || no "--pack-task omitted in= on some shared rows: $( grep 'missing_in_task' "$TMP/incmp.txt" )"

# ── 4) never a FALSE zero — --from-trace must either omit in= or carry the TRUE value ─────────────────
# The original rule here was "omit, because this bundle has no fan-in source". The orchestrator then gave
# --from-trace a real source (fanInFromInEdges off the in-edge CSR, hoisted to graph.h), so omission is no
# longer the only honest answer — and the STRONGER property is what actually matters to a reader: whatever
# in= --from-trace prints must equal what --for prints for that same symbol. A silent all-zeros regression
# would have passed the old assertion by simply not printing; it cannot pass this one.
TRACE_ZEROS="$( drows "$TMP/trace.xml" | grep -c ' in="0"' )"
TRACE_IN="$( drows "$TMP/trace.xml" | grep -c ' in="' )"
if [ "$TRACE_IN" = "0" ]; then
    ok "--from-trace omits in= (no fan-in source) instead of asserting in=\"0\""
else
    # every in= it DOES print must match the --for value for the same symbol — keyed by (name, FILE): the
    # fixture defines `distance`/`perimeter` twice (geometry.h decl, geometry.cpp def) with different fan-in,
    # and a name-only lookup picked whichever row --for printed FIRST. RE-PINNED 2026-09-05 (terminality
    # round A, lane R, P7): --for's rows are in RANK order now (the file-grouped order happened to put the
    # matching row first), and every <d> row carries its own p=, so the key can finally be exact.
    mism=0
    while read -r nm fp val; do
        [ -n "$nm" ] || continue
        ref="$( drows "$TMP/for.xml" | grep -oE "n=\"$nm\"[^>]* p=\"$fp\"[^>]* in=\"[0-9]+\"" | grep -oE 'in="[0-9]+"' | head -1 | tr -cd '0-9' )"
        # lean-answers lane: a --for r= row with no in= is a 0 (its legend: absent cx/ccx/in = 0), not "no row"
        [ -n "$ref" ] || { drows "$TMP/for.xml" | grep -qE "n=\"$nm\"[^>]* p=\"$fp\"[^>]* r=\"[0-9]+\"" && ref=0; }
        [ -n "$ref" ] || continue
        [ "$val" = "$ref" ] || { mism=$(( mism + 1 )); echo "    mismatch $nm ($fp): trace=$val for=$ref"; }
    done <<< "$( drows "$TMP/trace.xml" | grep -oE 'n="[A-Za-z_][A-Za-z0-9_]*"[^>]* p="[^"]*"[^>]* in="[0-9]+"' \
                 | sed -E 's/n="([^"]*)".* p="([^"]*)".* in="([0-9]+)"/\1 \2 \3/' )"
    [ "$mism" = "0" ] \
        && ok "--from-trace in= agrees with --for on every shared symbol ($TRACE_IN row(s), $TRACE_ZEROS zero)" \
        || no "--from-trace in= disagrees with --for on $mism row(s) — one of them is lying"
fi

# ── 5) budget accounting survives the added attributes ────────────────────────────────────────────────
# the header states its own byte budget + ceiling; the delivered document must fit BOTH.
for B in 600 1200 6000; do
    # L1 (2026-09-19): the budget=/ceiling ledger is prose in the FULL legend's header comment; this arm reads it.
    "$BIN" "$FIX" --no-cache --pack-task="$TASK" --token-budget=$B --legend=full >"$TMP/b.$B" 2>/dev/null
    BYTES="$( wc -c < "$TMP/b.$B" | tr -d ' ' )"
    BUDGET="$( grep -o 'budget=[0-9]* bytes' "$TMP/b.$B" | head -1 | tr -dc '0-9' )"
    CEIL="$( grep -o 'ceiling [0-9][0-9]*' "$TMP/b.$B" | head -1 | tr -dc '0-9' )"
    # §B1.7 fixup (2026-07-29): the strict BYTES<=CEIL arm was passing by a 28-byte accident — the DESIGN
    # contract has always been ceiling + the single-entry overshoot tolerance (the ranking section emits its
    # first entry whole; partitioncheck.sh committed the same TOL=1.15 for the same reason). The verbatim
    # task= root attribute (charged to the budget, route= dropped-and-disclosed at tight ceilings) consumed
    # the accident. Meaning half kept: the ledger is readable and the document fits ceiling*1.15.
    CEILTOL=$(( CEIL * 115 / 100 ))
    # CA4 §B7.5 / trap #28: this arm asserted the unconditional fit and therefore CONTRADICTED arm 5b twelve
    # lines below, which has always accepted an overshoot that DISCLOSES over_ceiling — that is the documented
    # contract (serialize.h climbCeilingLadder rung (d): "a caller who hit the wall is owed the complete bundle
    # and an honest label"). Two arms in one file asserting opposite things about one property means one of
    # them fails whenever the code is right. Asserted here as the BICONDITIONAL, which is strictly stronger
    # than either: it still fails an undisclosed overshoot (the original catch) AND now also fails a document
    # that fits while CLAIMING over_ceiling, which the old form could not see. Grepped from the HEADER COMMENT
    # only — the bundle emits source text, and this repo's own sources contain the string "over_ceiling"
    # (trap #15). Measured margin note: at B=600 on this fixture the pre-CA4 binary delivered 1618 B against a
    # 1628 B bar — a 10-byte accident, the same shape as the 28-byte one the fixup above records.
    # M11 (2026-09-04): the header comment now also DEFINES over_ceiling= ("over_ceiling=1 when …"); the
    # label is the ladder's colon note (or the root attribute), never the bare word.
    OVERLBL="$( sed -n 's/.*<!-- ripwire task bundle\(.*\)-->.*/\1/p' "$TMP/b.$B" | grep -cE 'over_ceiling(="1"|:)' )"
    [ "${OVERLBL:-0}" -gt 0 ] && OVERLBL=1 || OVERLBL=0
    grep -qE '^<ctx [^>]* over_ceiling=' "$TMP/b.$B" && OVERLBL=1
    # forbudget-soft (rule 4): an EXPLICIT --pack-task --token-budget is a SOFT target. The biconditional above (whole document
    # <= ceiling*1.15 iff no over_ceiling) priced the header against a hard ceiling; it is replaced by NOLBL (never over_ceiling=
    # / an "over_ceiling:" note on an explicit budget) + ST (the SECTIONS — everything past the root and its header comments —
    # fit the ledger's ceiling*1.15: the quota cascade is unchanged, the header is never charged) + the legend names the soft
    # target. RED on base (d4325a8c): 600/1200 carry over_ceiling="1" and a legend without "soft token target". The hard twin
    # (the DEFAULT --pack-task keeps fit-or-label) follows the loop.
    PAY="$( python3 -c 'import re,sys; s=open(sys.argv[1],"rb").read(); m=re.match(rb"<ctx [^>]*>(?:<!--.*?-->)*",s,re.S); print(len(s)-m.end() if m else "")' "$TMP/b.$B" 2>/dev/null )"
    if [ -z "$BUDGET" ] || [ -z "$CEIL" ] || [ -z "$PAY" ]; then
        no "--token-budget=$B: header reported no budget/ceiling (or no root to split the sections off) — the ledger is unreadable"
    elif [ "$OVERLBL" = 0 ] && [ "$PAY" -le "$CEILTOL" ] && grep -q 'soft token target' "$TMP/b.$B"; then
        ok "--token-budget=$B: soft target — sections $PAY B <= ceiling $CEIL B * 1.15 (document $BYTES B, header uncharged), no over_ceiling, legend names the soft target"
    else
        no "--token-budget=$B: soft target broken — over_ceiling=$OVERLBL (must be 0), sections $PAY B vs ceiling*1.15 $CEILTOL B, soft-target legend $( grep -c 'soft token target' "$TMP/b.$B" )"
    fi
    # the truncation ledger must still reconcile: every "kept X of Y" has X <= Y
    python3 - "$TMP/b.$B" <<'PY' || no "--token-budget=$B: truncation ledger does not reconcile"
import re, sys
head = open( sys.argv[1], encoding = 'utf-8' ).read().split( '-->' )[0]
bad  = [ ( a, b ) for a, b in re.findall( r'(?:kept )?(\d+) of (\d+)', head ) if int( a ) > int( b ) ]
sys.exit( 1 if bad else 0 )
PY
done
[ $fail -eq 0 ] && ok "truncation ledgers reconcile (kept <= total on every section)"
# (twin) the DEFAULT --pack-task (no --token-budget) keeps its HARD ceiling: the biconditional this arm used to state for every
# budget — the document fits ceiling*1.15 iff it carries no over_ceiling label (a fitting answer that claims over_ceiling fails too).
"$BIN" "$FIX" --no-cache --pack-task="$TASK" --legend=full >"$TMP/b.def" 2>/dev/null
D_BYTES="$( wc -c < "$TMP/b.def" | tr -d ' ' )"; D_CEIL="$( grep -o 'ceiling [0-9][0-9]*' "$TMP/b.def" | head -1 | tr -dc '0-9' )"
D_LBL="$( sed -n 's/.*<!-- ripwire task bundle\(.*\)-->.*/\1/p' "$TMP/b.def" | grep -cE 'over_ceiling(="1"|:)' )"
grep -qE '^<ctx [^>]* over_ceiling="1"' "$TMP/b.def" && D_LBL=1
if [ -z "$D_CEIL" ] || [ -z "$D_BYTES" ]; then
    no "(twin) default --pack-task: header reported no ceiling — the hard ledger is unreadable"
elif { [ "$D_BYTES" -le $(( D_CEIL * 115 / 100 )) ] && [ "${D_LBL:-0}" -eq 0 ]; } || { [ "$D_BYTES" -gt $(( D_CEIL * 115 / 100 )) ] && [ "${D_LBL:-0}" -gt 0 ]; }; then
    ok "(twin) default --pack-task: hard ceiling honest — $D_BYTES B vs ceiling $D_CEIL B * 1.15, over_ceiling label=${D_LBL:-0}"
else
    no "(twin) default --pack-task: $D_BYTES B vs ceiling $D_CEIL B * 1.15 with over_ceiling label=${D_LBL:-0} — fit-or-label broken on the hard default"
fi

# ── 5b) W3FIX M1 — the FIXTURE BLIND SPOT the arm above had: a THREE-WORD task ──────────────────────────
# $TASK is "compute perimeter distance" — 26 bytes. The header echoes the task TWICE (verbatim in task=, and
# dash-scrubbed in the comment), so at 26 bytes the user's own text is ~52 of a ~1400-byte ceiling and the arm
# above could never see the defect it was written to catch: a fixed kPackTaskHeaderReserve of 1024 being asked
# to bound USER-LENGTH bytes. At a 320-byte task the same budget=600 point was 1.7x over the ceiling. So the
# same accounting, with a task long enough for the echo to matter — and the honest bar, because past some task
# length the header floor exceeds the ceiling and no trim can fix it: fit ceiling*1.15, or SAY over_ceiling.
LONGTASK="$( python3 -c "print(('shape the bundle under one budget and disclose every cut '*8)[:320])" 2>/dev/null )"
if [ -z "$LONGTASK" ]; then
    no "5b: python3 unavailable — the long-task ceiling arm could not build its 320-byte task"
else
    for B in 600 1200; do
        "$BIN" "$FIX" --no-cache --pack-task="$LONGTASK" --token-budget=$B --legend=full >"$TMP/lt.$B" 2>/dev/null
        LT_BYTES="$( wc -c < "$TMP/lt.$B" | tr -d ' ' )"
        LT_CEIL="$( grep -o 'ceiling [0-9][0-9]*' "$TMP/lt.$B" | head -1 | tr -dc '0-9' )"
        # forbudget-soft (rule 4): "fit ceiling*1.15 or SAY over_ceiling" is gone on an explicit budget (a soft target labels
        # nothing; the old grep -q 'over_ceiling' then passed on the legend's own "no over_ceiling" words). Replaced by HL + NOLBL
        # + the floor: the 320-byte task rides VERBATIM in task= and in the header echo, no clause is dropped "(ceiling)", no
        # task_echo: dropped, no over_ceiling= / "over_ceiling:" note, a ranking section with >= 1 row ships, and the sections
        # fit ceiling*1.15. RED on base (d4325a8c: over_ceiling="1" + the "over_ceiling: the header floor" note).
        LT_HDR="$( python3 -c 'import re,sys; s=open(sys.argv[1],encoding="utf-8").read(); m=re.match(r"<ctx [^>]*>(?:<!--.*?-->)*",s,re.S); print(m.group(0) if m else "")' "$TMP/lt.$B" 2>/dev/null )"
        LT_PAY="$( python3 -c 'import re,sys; s=open(sys.argv[1],"rb").read(); m=re.match(rb"<ctx [^>]*>(?:<!--.*?-->)*",s,re.S); print(len(s)-m.end() if m else "")' "$TMP/lt.$B" 2>/dev/null )"
        lt_bad=""
        [ -n "$LT_CEIL" ] && [ -n "$LT_PAY" ] || lt_bad="$lt_bad; no ceiling ledger / no root (premise)"
        printf '%s' "$LT_HDR" | grep -qF "<ctx task=\"$LONGTASK\"" || lt_bad="$lt_bad; task= not verbatim"
        printf '%s' "$LT_HDR" | grep -qF "ripwire task bundle for \"$LONGTASK\"" || lt_bad="$lt_bad; header task echo dropped"
        printf '%s' "$LT_HDR" | grep -qE '\(ceiling\)|task_echo: dropped' && lt_bad="$lt_bad; a header clause/echo dropped at the ceiling"
        printf '%s' "$LT_HDR" | grep -qE 'over_ceiling(="1"|:)|^<ctx [^>]* over_ceiling=' && lt_bad="$lt_bad; over_ceiling on a soft target"
        grep -qE '<sigs shown="[1-9][0-9]*"[^>]*><d ' "$TMP/lt.$B" || lt_bad="$lt_bad; no ranking row served (floor)"
        [ -n "$LT_PAY" ] && [ -n "$LT_CEIL" ] && [ "$LT_PAY" -gt $(( LT_CEIL * 115 / 100 )) ] && lt_bad="$lt_bad; sections $LT_PAY B past ceiling $LT_CEIL B * 1.15"
        [ -z "$lt_bad" ] \
            && ok "5b --token-budget=$B (320-byte task): $LT_BYTES B, task echoed verbatim, no header drop, no over_ceiling, floor ranking served, sections $LT_PAY B <= ceiling $LT_CEIL B * 1.15" \
            || no "5b --token-budget=$B (320-byte task): $LT_BYTES B${lt_bad}"
    done
fi

# --for's est_tokens must still describe the bytes actually delivered. T3 (contract update, same wave):
# the default bundle is MIXED-rate — markup at ~2.50 B/token plus the auto <bodies> span at ~3.80 — so the
# band is checked against the blended expectation for THIS document's own markup/body split, ±10%.
EST="$( grep -o 'est_tokens="[0-9]*"' "$TMP/for.xml" | head -1 | tr -dc '0-9' )"
FORBYTES="$( wc -c < "$TMP/for.xml" | tr -d ' ' )"
if [ -n "$EST" ] && [ "$EST" -gt 0 ]; then
    python3 -c "
import sys
est, b = $EST, $FORBYTES
d = open( '$TMP/for.xml', 'rb' ).read()
# θ11 (default on since THETA11-FLIP): the question-sites block (<!-- qs: --> + its <qs> elements, ahead of the trailing legend) is
# outside est_tokens by design (its legend says so); the estimate is checked against the rest of the document
import re
d = re.sub( rb'<!-- qs:(?:(?!-->).)*-->(?:<qs [^>]*>[^<]*</qs>)*(?=(?:<!--(?:(?!-->).)*-->)*</ctx>\s*\Z)', b'', d, count = 1, flags = re.S ); b = len( d )
a2 = d.find( b'<bodies ' ); b2 = d.find( b'</bodies>' )
span = ( b2 + 9 ) - a2 if a2 >= 0 and b2 >= 0 else 0
expected = ( b - span ) / 2.50 + span / 3.80
sys.exit( 0 if 0.90 <= est / expected <= 1.10 else 1 )" \
        && ok "--for est_tokens=$EST still describes the delivered $FORBYTES B (blended rate in band)" \
        || no "--for est_tokens=$EST does not match the delivered $FORBYTES B — the estimate drifted"
else
    no "--for emitted no est_tokens — the budget report vanished"
fi

# ── 6) determinism + well-formed XML on all three verbs ───────────────────────────────────────────────
"$BIN" "$FIX" --no-cache --for="$TASK" >"$TMP/for2.xml" 2>/dev/null
"$BIN" "$FIX" --no-cache --pack-task="$TASK" --legend=full >"$TMP/task2.xml" 2>/dev/null
"$BIN" "$FIX" --no-cache --from-trace="$TMP/trace.txt" >"$TMP/trace2.xml" 2>/dev/null
for v in for task trace; do
    diff -q "$TMP/$v.xml" "$TMP/${v}2.xml" >/dev/null \
        && ok "$v: byte-identical run-to-run (det-gate)" || no "$v: non-deterministic output"
done
if command -v xmllint >/dev/null 2>&1; then
    for v in for task trace; do
        xmllint --noout "$TMP/$v.xml" 2>/dev/null \
            && ok "$v: G4 xmllint clean with n=/id= present" || no "$v: G4 xmllint FAILED"
    done
else
    ok "xmllint absent — G4 checks skipped"
fi

[ $fail -eq 0 ] && { echo "bundleidcheck: ALL PASS"; exit 0; }
echo "bundleidcheck: FAILURES"; exit 1

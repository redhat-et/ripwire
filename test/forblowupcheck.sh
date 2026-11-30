#!/usr/bin/env bash
# forblowupcheck.sh — the INPUT BLOW-UP guard on --for/--pack-task's query-term dedupe
# (src/lexical.h kMaxUniqueQueryTerms / dedupeQueryTerms).
#
# THE DEFECT. --for/--pack-task's task string is agent-supplied text, not a hand-typed query: an agent
# can paste a whole file, log or issue body. Before this guard, the query's DISTINCT term count had no
# ceiling, so lexicalScoresTiered's tfFlat allocation (S symbols x that many unique query terms x 4
# bytes) grew with the PASTE, not with the corpus — a measured 480 KB task string cost 5.2 GB RSS on one
# request. Deduping to unique terms was already correct (a repeated query word does not double-count);
# the gap was that "unique" itself had no bound.
#
# THE FIX. dedupeQueryTerms caps the KEPT unique-term count at kMaxUniqueQueryTerms (1024 — about 102x the
# longest real --for/--pack-task query on record in bench/ and docs/, a 10-word one; see lexical.h for the
# grep this cap is set from). A term seen after the cap fills scores zero (it owns no tf row) rather than
# growing the allocation further, and the cut is disclosed via the SAME CapDisclosure channel every other
# indexing cap on a --for/--pack-task bundle uses: `terms_capped="1" terms_total="N"` on the XML root
# (CLI) and the MCP `for`/`explore`/`pack_task` responses, never a silent truncation.
#
# Every arm asserts the same three things capdisclosurecheck/mentioncapcheck do:
#   1. CROSSING — the fixture really exceeds the cap (proved by the term count itself, not guessed).
#   2. DISCLOSURE — the crossed answer carries terms_capped="1" and a terms_total= that EXCEEDS 1024.
#   3. SILENCE — an uncrossed query (<=1024 unique terms, including right AT the boundary) carries
#      neither attribute — never `terms_capped="0"`, never a total equal to the kept count.
#
# MUTATION CONTROL: assertion 2 is exactly what reverting dedupeQueryTerms's cap removes (the loop
# reverts to appending every unique term unconditionally); assertion 1 proves the fixture still reaches
# it. Run against a pre-fix binary —  RIPWIRE_BIN=<base>/ripwire bash test/forblowupcheck.sh  — and
# assertion 2 must FAIL (no such attribute exists yet) while assertion 1 still passes.
#
# Usage:  bash test/forblowupcheck.sh   |   RIPWIRE_BIN=asan/ripwire bash test/forblowupcheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "forblowupcheck: BIN=$BIN"

# a small real corpus — the cap's effect (RSS/attribute) does not depend on corpus size, so keep it cheap
mkdir -p "$TMP/pkg"
cat > "$TMP/pkg/mod.py" <<'PY'
def cache_invalidate(path):
    """Drop the cached entry for path."""
    return path
PY

attr(){ printf '%s' "$2" | grep -o "$1=\"[0-9]*\"" | head -1; }
num(){ attr "$1" "$2" | grep -o '[0-9]*' | head -1; }
has(){ printf '%s' "$2" | grep -q "$1"; }

# build a task string of N space-separated, mutually-distinct terms
terms(){
    python3 -c "print(' '.join('qterm%06d' % i for i in range($1)))"
}
# (E) ONLY: the same count of unique terms in a SHORTER spelling, because Linux caps one argv entry at
# MAX_ARG_STRLEN = 131072 bytes while macOS does not. `terms 20000` is 239,999 bytes, so on Linux the exec
# of peakwall's python -- and then the `--for=` entry it builds for the binary -- fails E2BIG, peakwall
# prints nothing, and arm E0 correctly refuses to judge (seen in CI as
# "/usr/bin/python3: Argument list too long"). Base-36 suffixes keep all 20000 terms unique and distinct
# in 98,667 bytes. BOTH E calls use this generator: mixing spellings across the pair would confound the
# ratio the arms are built on. A/C/D keep terms() so the 1024/1025 boundary arms are untouched.
shortterms(){
    python3 -c "
import sys
D = '0123456789abcdefghijklmnopqrstuvwxyz'
def b36( i ):
    if i == 0:
        return '0'
    out = ''
    while i:
        out = D[ i % 36 ] + out
        i //= 36
    return out
print( ' '.join( 'q' + b36( i ) for i in range( $1 ) ) )"
}

# ===================================================================================================
# (A) CROSSING + DISCLOSURE — a task with far more than kMaxUniqueQueryTerms (1024) distinct terms
# ===================================================================================================
echo "-- (A) --for: a task with 5000 unique terms is capped and discloses it"
TASK_A="$( terms 5000 )"
OUT_A="$( "$BIN" "$TMP" --for="$TASK_A" --no-cache 2>"$TMP/a.err" )"
RC_A=$?
if [ "$RC_A" = 0 ]; then
    ok "A0: rc=0 on a 5000-unique-term task (no crash, no refusal)"
else
    no "A0: --for exited $RC_A on a 5000-unique-term task"; cat "$TMP/a.err"
fi
if printf '%s' "$OUT_A" | xmllint --noout - 2>/dev/null; then
    ok "A1: the capped bundle is still well-formed XML"
else
    no "A1: the capped bundle is NOT well-formed XML"
fi
if has 'terms_capped="1"' "$OUT_A"; then
    ok "A2: terms_capped=\"1\" fired"
else
    no "A2: terms_capped=\"1\" did not fire on a 5000-unique-term task"
fi
TOTAL_A="$( num terms_total "$OUT_A" )"
if [ -n "$TOTAL_A" ] && [ "$TOTAL_A" -gt 1024 ]; then
    ok "A3: terms_total=\"$TOTAL_A\" exceeds the 1024 cap (a real count, not a fabricated one)"
else
    no "A3: terms_total='$TOTAL_A' is missing or does not exceed the cap"
fi

# ===================================================================================================
# (B) SILENCE — an ordinary task (well under the cap) discloses NOTHING
# ===================================================================================================
echo "-- (B) --for: an ordinary task carries no terms_capped/terms_total"
OUT_B="$( "$BIN" "$TMP" --for="drop the cached entry for a file path" --no-cache 2>/dev/null )"
if has 'terms_capped' "$OUT_B" || has 'terms_total' "$OUT_B"; then
    no "B1: an ordinary 8-word task discloses a cap that never fired"
else
    ok "B1: an ordinary task is silent (no terms_capped, no terms_total)"
fi

# ===================================================================================================
# (C) BOUNDARY PRECISION — exactly at the cap vs. one past it
# ===================================================================================================
echo "-- (C) boundary: 1024 unique terms is silent, 1025 fires"
OUT_C1024="$( "$BIN" "$TMP" --for="$( terms 1024 )" --no-cache 2>/dev/null )"
OUT_C1025="$( "$BIN" "$TMP" --for="$( terms 1025 )" --no-cache 2>/dev/null )"
if has 'terms_capped' "$OUT_C1024"; then
    no "C1: exactly 1024 unique terms already trips terms_capped — the cap is off by one"
else
    ok "C1: exactly 1024 unique terms is silent"
fi
if has 'terms_capped="1"' "$OUT_C1025" && [ "$( num terms_total "$OUT_C1025" )" = "1025" ]; then
    ok "C2: 1025 unique terms trips terms_capped=\"1\" terms_total=\"1025\" exactly"
else
    no "C2: 1025 unique terms did not trip the cap at the expected boundary"
fi
# C3: terms_total is a DISTINCT count, not an occurrence count. 1026 distinct terms, then the two spellings the cap
# dropped (qterm001024, qterm001025) repeated 40 more times each: the total stays 1026. It read 1106 (1024 kept plus
# every post-cap OCCURRENCE) while repeats of a dropped spelling missed the kept-terms lookup and counted again
# (CodeRabbit on #277).
TASK_C3="$( terms 1026 ) $( python3 -c "print(' '.join(['qterm001024', 'qterm001025'] * 40))" )"
OUT_C3="$( "$BIN" "$TMP" --for="$TASK_C3" --no-cache 2>/dev/null )"
TOTAL_C3="$( num terms_total "$OUT_C3" )"
if has 'terms_capped="1"' "$OUT_C3" && [ "$TOTAL_C3" = "1026" ]; then
    ok "C3: repeats of a dropped term do not count again — terms_total=\"1026\" for 1026 distinct terms in 1106 occurrences"
else
    no "C3: terms_total='$TOTAL_C3' for 1026 distinct terms (1106 occurrences) — want 1026, a distinct count"
fi

# ===================================================================================================
# (D) MCP surface — the same disclosure over --mcp (both the routed `for` verb and `pack_task`)
# ===================================================================================================
echo "-- (D) MCP: the same cap/disclosure over stdio JSON-RPC"
mcp_call(){ # $1 = JSON-RPC request line
    printf '%s\n' "$1" | "$BIN" "$TMP" --mcp 2>/dev/null
}
TASK_D="$( terms 5000 )"
REQ_D="$( python3 -c "
import json
print(json.dumps({'jsonrpc':'2.0','id':1,'method':'tools/call','params':{'name':'for','arguments':{'task':'$TASK_D'}}}))
" )"
OUT_D="$( mcp_call "$REQ_D" )"
if has 'terms_capped=\\"1\\"' "$OUT_D" || has 'terms_capped=&quot;1&quot;' "$OUT_D" || has 'terms_capped' "$OUT_D"; then
    ok "D1: MCP 'for' discloses the cap on a 5000-unique-term task"
else
    no "D1: MCP 'for' did not disclose the cap"; printf '%s\n' "$OUT_D" | head -c 300
fi
REQ_D2="$( python3 -c "
import json
print(json.dumps({'jsonrpc':'2.0','id':2,'method':'tools/call','params':{'name':'for','arguments':{'task':'drop the cached entry for a file path'}}}))
" )"
OUT_D2="$( mcp_call "$REQ_D2" )"
if has 'terms_capped' "$OUT_D2"; then
    no "D2: MCP 'for' discloses a cap on an ordinary task"
else
    ok "D2: MCP 'for' is silent on an ordinary task"
fi

# ===================================================================================================
# (E) NO BLOW-UP — the pathological task costs no more than the AT-CAP task, in peak memory and in wall
# time, because past the cap every further unique term owns no tf row and must buy no allocation.
#
# BOTH BOUNDS ARE RATIOS OF TWO BACK-TO-BACK RUNS, never an absolute bar. The arm this replaces was
# `wall <= 10s` on one run, and it went red on main's CI at 11s on the macOS shard of a run whose own
# summary line reads wall=4109.4s for 242 gates — i.e. on a loaded shared runner, while the Ubuntu and
# Release twins of the same shard passed. An absolute second-count cannot separate "the walk went
# superlinear" from "the box was busy", so it reports the runner and calls it the tool. Two adjacent runs
# on the same box are slow together, so their RATIO cancels the load the absolute bar was measuring.
#
# The PEAK bound is the faithful one, and it is NEW: this section's own comment has always claimed "RSS
# stays bounded, not proportional to the corpus x term count product the pre-fix tfFlat allocation would
# have paid", but the code only ever looked at the clock. The defect was an allocation defect — a measured
# 480 KB task string cost 5.2 GB RSS — so peak memory is what the fix is actually about, and a ratio of
# 1.25 against the at-cap run leaves that blow-up three orders of magnitude outside the bar.
#
# The WALL bound is kept, loosened to a ratio, because a cap on the ALLOCATION does not by itself bound a
# scan over the uncapped term list: an O(terms^2) walk that allocates nothing would pass the peak arm. The
# 20000-term task carries ~382x the term pairs of the at-cap one, so a genuine quadratic walk clears 5x
# without effort, while load drift does not.
# ===================================================================================================
echo "-- (E) the pathological task costs no more than the at-cap task"
# peak MB and wall ms of ONE run: ru_maxrss is bytes on macOS and kilobytes on Linux (the largeallocpeakcheck
# idiom), and both come from the same wait4 so the two numbers describe the same process.
peakwall(){ # $1 = task string -> "peakMB wallMs"
    HOME="$TMP" python3 -I -c '
import os, subprocess, sys, time
bin_, root, task = sys.argv[ 1 ], sys.argv[ 2 ], sys.argv[ 3 ]
t0 = time.monotonic()
with open( os.devnull, "wb" ) as null:
    p = subprocess.Popen( [ bin_, root, "--for=" + task, "--no-cache" ], stdout = null, stderr = null )
    _, _, ru = os.wait4( p.pid, 0 )
ms   = int( ( time.monotonic() - t0 ) * 1000 )
peak = ru.ru_maxrss // ( 1048576 if sys.platform == "darwin" else 1024 )
print( "%d %d" % ( peak, ms ) )' "$BIN" "$TMP" "$1"
}
# The comparators, named so the mutation control can exercise the SAME code the arms are judged by.
PEAK_RATIO_PCT=125   # peak( 20000 ) <= 125 % of peak( at cap ) + the floor below
PEAK_FLOOR_MB=8      # allocator noise and the ~92 KB longer task string itself
WALL_RATIO_PCT=500   # wall( 20000 ) <= 5 x wall( at cap ) + the floor below
WALL_FLOOR_MS=2000   # process start-up and one-off I/O, which do not scale with the paste
peakOk(){ [ "$1" -le $(( $2 * PEAK_RATIO_PCT / 100 + PEAK_FLOOR_MB )) ]; }
wallOk(){ [ "$1" -le $(( $2 * WALL_RATIO_PCT / 100 + WALL_FLOOR_MS )) ]; }

read -r PEAK_CAP WALL_CAP <<EOF2
$( peakwall "$( shortterms 1024 )" )
EOF2
read -r PEAK_BIG WALL_BIG <<EOF2
$( peakwall "$( shortterms 20000 )" )
EOF2
if [ -z "${PEAK_CAP:-}" ] || [ -z "${PEAK_BIG:-}" ] || [ "${PEAK_CAP:-0}" -le 0 ]; then
    no "E0: could not read a peak/wall pair (at-cap='$PEAK_CAP $WALL_CAP', 20000='$PEAK_BIG $WALL_BIG') — E1/E2 cannot judge anything"
else
    ok "E0: both runs measured — at-cap ${PEAK_CAP}MB/${WALL_CAP}ms, 20000-term ${PEAK_BIG}MB/${WALL_BIG}ms"
    if peakOk "$PEAK_BIG" "$PEAK_CAP"; then
        ok "E1: peak ${PEAK_BIG}MB on 20000 unique terms is within ${PEAK_RATIO_PCT}% + ${PEAK_FLOOR_MB}MB of the at-cap run's ${PEAK_CAP}MB — the allocation follows the cap, not the paste"
    else
        no "E1: peak ${PEAK_BIG}MB on 20000 unique terms against ${PEAK_CAP}MB at the cap — past the cap a term owns no tf row, so it must buy no allocation"
    fi
    if wallOk "$WALL_BIG" "$WALL_CAP"; then
        ok "E2: wall ${WALL_BIG}ms on 20000 unique terms is within ${WALL_RATIO_PCT}% + ${WALL_FLOOR_MS}ms of the at-cap run's ${WALL_CAP}ms — no scan over the uncapped list"
    else
        no "E2: wall ${WALL_BIG}ms on 20000 unique terms against ${WALL_CAP}ms at the cap — ~382x the term pairs, so this is the shape of a walk over the UNCAPPED list"
    fi
fi
# E3 MUTATION CONTROL. A ratio arm passes on any binary when the ratio is wide enough, so both comparators are
# shown to fire on a fabricated pair and to accept an honest one. This exercises peakOk/wallOk themselves, which
# is what E1/E2 are judged by, so neither arm can be inert.
e3=0
peakOk 5200 40   && { no "E3: peakOk accepted 5200MB against a 40MB at-cap run (the 5.2 GB blow-up this guard exists for)"; e3=1; }
wallOk 400000 900 && { no "E3: wallOk accepted 400000ms against a 900ms at-cap run"; e3=1; }
peakOk 44 40     || { no "E3: peakOk rejected 44MB against 40MB — inside ${PEAK_RATIO_PCT}% + ${PEAK_FLOOR_MB}MB, so the bar is too tight to pass honestly"; e3=1; }
wallOk 3000 900  || { no "E3: wallOk rejected 3000ms against 900ms — inside ${WALL_RATIO_PCT}% + ${WALL_FLOOR_MS}ms, so the bar is too tight to pass honestly"; e3=1; }
[ "$e3" = 0 ] && ok "E3: mutation control — both comparators reject the historical blow-up (5.2 GB vs 40 MB; 400 s vs 0.9 s) and accept an honest pair"

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "FAILURES ABOVE"
fi
exit "$fail"

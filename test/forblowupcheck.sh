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
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" forblowupcheck   # a binary that cannot run fails every arm: stop before them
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
# (E) NO BLOW-UP — the pathological task stays within a bounded multiple of an ordinary --for's cost
# ===================================================================================================
# TIMING-ARMS-CPU (12-01). E1 was a 10 s WALL deadline read with `date +%s`. Locally the run takes 4-5 s; on
# overloaded macOS CI runners it read 12 s and 15 s (two reds in one evening, a rerun hour each) because the
# wall clock also counts the time the process waits for a core. Two changes keep the arm's power and drop the
# wait:
#   1. CPU, not wall. Every sample is the child's user+sys CPU time (test/lib/caprun.py --clock cpu), which a
#      runnable-but-waiting process does not accrue. caprun's 120 s cap stays wall: a hang may burn no CPU.
#   2. A same-minute yardstick, not a fixed number of seconds. CPU time still moves with the core the run lands
#      on: a background (E-core) run costs ~1.8x a P-core one on an M2, and an ASan binary several times more.
#      So E0 times an ORDINARY --for (an 8-word task) on a ~770 KB generated corpus — work that never touches the
#      paste path — and E1 bars the 20000-term task at E_CAP_X times that. Measured on an M2 (main 22574c41d):
#      P-core 2.20 s vs 0.253 s (8.7x), E-core (taskpolicy -b) 3.65 s vs 0.63 s (5.8x) -- the ratio itself moves
#      with the core type, so the cap keeps the old deadline's headroom (10 s over ~4.5 s, ~2.2x) over the WORST
#      ratio seen: E_CAP_X = 19. The paste path must cost ~2.2x what it costs today before E1 goes red, under any load.
#   3. The 20000-term task goes in on STDIN, as an MCP `for` call (the same front door arm D uses), never on argv.
#      It is ~240 KB, and Linux caps ONE argv string at MAX_ARG_STRLEN = 128 KB (macOS caps only the total): the
#      first CPU version put it on python3's argv and every Linux leg failed E0 with "Argument list too long"
#      (#959). The old wall arm put it on ripwire's argv and timed the failed exec, so on Linux it never measured
#      anything. An agent pasting that much text reaches ripwire through MCP anyway. E0 also requires the answer
#      to carry terms_capped="1": a run that never reached the paste path must not read as cheap.
# WHY A YARDSTICK AND NOT A RATIO OF TWO PASTE SIZES: the paste path is itself ~quadratic in the task's word
# count today (5000 -> 10000 -> 20000 terms cost 4.6 / 16.1 / 60.9 e9 instructions; the time is in
# rw::qsites rawTokens/candidates and GrepScanBatch::expectKeys, outside the 1024-term cap — card
# FOR-PASTE-QUADRATIC), so a 4x size step already reads ~12x and a new quadratic term could never push it past
# 16x. A bar on the MAGNITUDE of the pathological run is what catches "this got much worse"; the yardstick only
# takes the host's speed out of that magnitude. Each side keeps its MINIMUM of E_REPS: CPU noise only adds.
echo "-- (E) the pathological task's CPU cost is bounded relative to an ordinary --for (same minute, same host)"
CAPRUN="$ROOT/test/lib/caprun.py"
TIMED_OUT_MS=99999999
E_CAP_X=19; E_REPS=3
# The yardstick corpus lives OUTSIDE $TMP: E1 indexes $TMP itself, and a second corpus there would change E1's own work.
# The MCP request and answers (EIO) stay outside $TMP for the same reason: ~240 KB of qterm text in the indexed
# corpus made each rep's paste path costlier than the last (3.2 -> 5.6 -> 8.4 s).
YARD="$( mktemp -d )"; EIO="$( mktemp -d )"; trap 'rm -rf "$TMP" "$YARD" "$EIO"' EXIT
python3 - "$YARD" <<'PYEOF'
import os, sys
d = sys.argv[1]
os.makedirs(d, exist_ok=True)
w = ["/* generated yardstick corpus */\n", "extern void reg( int );\n"]
for i in range(13000):
    w.append("static int g_slot_%06d = %d;\n" % (i, i))
for f in range(65):
    w.append("static void drive_%06d( void )\n{\n" % f)
    for k in range(f * 200, f * 200 + 200):
        w.append("    reg( g_slot_%06d );\n" % k)
    w.append("}\n")
open(os.path.join(d, "yard.c"), "w").write("".join(w))
PYEOF
python3 - "$EIO/e_req.json" <<'PYEOF'
import json, sys
task = " ".join("qterm%06d" % i for i in range(20000))
open(sys.argv[1], "w").write(json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                                         "params": {"name": "for", "arguments": {"task": task}}}) + "\n")
PYEOF
cpuRun(){ python3 "$CAPRUN" 120 --stdout /dev/null --stderr /dev/null --clock cpu -- "$@" 2>&1 | tail -1; }
cpuRunMcp(){ python3 "$CAPRUN" 120 --stdin "$EIO/e_req.json" --stdout "$EIO/e_out.$1" --stderr /dev/null --clock cpu -- "$BIN" "$TMP" --mcp --no-cache 2>&1 | tail -1; }
cpuMs(){ case "$1" in "rc=0 ms="*) printf '%s' "${1#rc=0 ms=}" ;; *) printf '%s' "$TIMED_OUT_MS" ;; esac; }
ES=(); EP=()
for (( rep = 0; rep < E_REPS; ++rep )); do
    ES+=( "$( cpuRun "$BIN" "$YARD" --for="drop the cached entry for a file path" --no-cache )" )
    EP+=( "$( cpuRunMcp "$rep" )" )
done
eSamplesOk=1
for (( rep = 0; rep < E_REPS; ++rep )); do
    if ! grep -q 'terms_capped=\\"1\\"' "$EIO/e_out.$rep" 2>/dev/null; then
        eSamplesOk=0; no "E0: 20000-term MCP run $rep did not answer with terms_capped=\"1\" — it never reached the paste path ($( head -c 160 "$EIO/e_out.$rep" 2>/dev/null ))"
    fi
done
for r in "${ES[@]}" "${EP[@]}"; do
    case "$r" in "rc=0 ms="*|"TIMEOUT "*) ;; *) eSamplesOk=0; no "E0: a run is not a timing sample — $r (a failed or unstarted run must never read as cheap)" ;; esac
done
eMin(){ local r; for r in "$@"; do cpuMs "$r"; echo; done | sort -n | head -1; }
yard=$( eMin "${ES[@]}" ); patho=$( eMin "${EP[@]}" )
echo "     samples (cpu ms): yardstick [ $( for r in "${ES[@]}"; do printf '%s ' "$( cpuMs "$r" )"; done)]  20000 terms [ $( for r in "${EP[@]}"; do printf '%s ' "$( cpuMs "$r" )"; done)]"
E_FLOOR_MS=100   # a timer-granular yardstick must not make the cap absurdly tight
eWithin(){ # $1 = yardstick ms, $2 = pathological ms -> 0 when within E_CAP_X x the floored yardstick
    if [ "$1" -ge "$TIMED_OUT_MS" ] || [ "$2" -ge "$TIMED_OUT_MS" ]; then return 1; fi
    local base="$1"; [ "$base" -lt "$E_FLOOR_MS" ] && base="$E_FLOOR_MS"
    [ "$2" -le $(( base * E_CAP_X )) ]
}
if [ "$eSamplesOk" = 1 ]; then
    eCap=$(( ( yard < E_FLOOR_MS ? E_FLOOR_MS : yard ) * E_CAP_X ))
    if eWithin "$yard" "$patho"; then
        ok "E1: a 20000-unique-term task costs ${patho} cpu ms, within ${eCap} ms (${E_CAP_X}x an ordinary --for's ${yard} ms) — bounded"
    else
        no "E1: a 20000-unique-term task cost ${patho} cpu ms, over ${eCap} ms (${E_CAP_X}x an ordinary --for's ${yard} ms) — looks unbounded"
    fi
fi
# E2: the rule on fixed numbers, so a green E1 is never an arithmetic slip
en=0
eRule(){ en=$(( en + 1 )); local got=fail; eWithin "$2" "$3" && got=pass
         if [ "$got" = "$4" ]; then ok "E2.$en: E1 rule, $1 -> $got"; else no "E2.$en: E1 rule, $1 -> said $got, wanted $4"; fi; }
eRule "M2 P-core today (yardstick 253, 20000 terms 2202 ms, 8.7x)" 253 2202 pass
eRule "M2 E-core today (yardstick 628, 20000 terms 3645 ms, 5.8x)" 628 3645 pass
eRule "the paste path 2.5x costlier (253 -> 5505 ms, 21.8x)" 253 5505 fail
eRule "a pathological run that hit the 120 s cap" 255 "$TIMED_OUT_MS" fail
eRule "a yardstick that hit the cap (a sentinel is not a baseline)" "$TIMED_OUT_MS" "$TIMED_OUT_MS" fail
[ "$en" = 5 ] || no "E2: expected 5 rule self-tests, ran $en"

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "FAILURES ABOVE"
fi
exit "$fail"

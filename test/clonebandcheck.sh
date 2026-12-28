#!/usr/bin/env bash
# clonebandcheck.sh — gate for the Y3 minhash pre-gate in src/clones.h (findClonesType3).
#
# The Type-3 pass used to run the exact k-gram-set Jaccard merge on EVERY distinct length-band-surviving pair
# (O(|fp|) each, millions of pairs on real corpora — the --quality-delta floor). Y3 inserts a deterministic
# 128-component minhash sketch gate (fixed multiplier constants, zero randomness) between the pair de-dup and
# the exact merge. This gate proves, on a self-contained fixture:
#
#   1. RECALL PARITY — the emitted Type-3 pair set with the pre-gate ON is byte-identical to the exact
#      (pre-gate compiled out via -DCTX_TYPE3_SKETCH_OFF) pair set, including a borderline pair engineered
#      at fp-Jaccard 0.4884 (just above the 0.40 gate) — the tripwire a broken/correlated hash family fails.
#   2. PAIR-VISIT REDUCTION — the ON build's `jaccardMerges` counter is ≥ 8× smaller than `distinctPairs`
#      on the chaff-heavy fixture (deterministic COUNTER assert; wall time is never asserted).
#   3. DETERMINISM — two runs byte-identical (also asserted inside the harness across counters).
#
# Regenerating expectations: none are pinned — parity is a live A/B diff between the two compiled binaries.
#
# Usage:  bash test/clonebandcheck.sh            (compiles with c++/clang++)
#         CXX=clang++ bash test/clonebandcheck.sh

set -u
# the walk's knobs come from the arms below, never from the caller's shell: a stray pin would thread the serial oracle
unset RIPWIRE_TYPE3_WORKERS RIPWIRE_FAULT_TYPE3_RANGE_THROW RIPWIRE_TEST_MEM_AVAILABLE_MB
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
CXX="${CXX:-c++}"

# §CI-P3: ask THIS front end how it spells C++23 rather than assuming the Clang-17 spelling — an
# AppleClang 15 (LLVM 16) macos-14 runner rejects `-std=c++23` outright and took this gate with it
# (PR #1, run 30732976779). Rationale + the CMake mapping this mirrors: scripts/cxxstd.sh.
. "$ROOT/scripts/cxxstd.sh"
CXXSTD="$( ripwire_cxx_std_flag "$CXX" )"
HARNESS="$ROOT/test/cloneband_harness.cpp"
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT

echo "clonebandcheck: CXX=$CXX"

# ── compile the harness twice: pre-gate ON (shipped) and OFF (exact baseline). Same include path + diagnostics.cpp
#    link as type3clonecheck.sh (Diagnostics' DISCLOSE seam). ─────────────────────────────────────────
build_one() {   # $1 = tag, $2.. = extra flags
    local tag="$1"; shift
    if ! "$CXX" "$CXXSTD" -O2 -g -Wall -Wextra "$@" \
            -I"$ROOT/src/infra" -I"$ROOT/third_party" -I"$ROOT/src" \
            "$HARNESS" "$ROOT/src/infra/diagnostics.cpp" -o "$WORK/harness_$tag" 2> "$WORK/cc_$tag.log"; then
        echo "  FAIL  harness ($tag) failed to compile"; sed 's/^/    /' "$WORK/cc_$tag.log"; exit 2
    fi
    echo "  PASS  harness compiled ($tag)"
}
build_one on
build_one off -DCTX_TYPE3_SKETCH_OFF

# ── run both; each enforces its own S-checks (nonzero exit = fail) ───────────────────────────────────────────────
mkdir -p "$WORK/fix_on" "$WORK/fix_off"
if ! "$WORK/harness_on"  "$WORK/fix_on"  > "$WORK/out_on.txt";  then echo "clonebandcheck: FAIL (ON harness)";  sed 's/^/    /' "$WORK/out_on.txt";  exit 2; fi
if ! "$WORK/harness_off" "$WORK/fix_off" > "$WORK/out_off.txt"; then echo "clonebandcheck: FAIL (OFF harness)"; sed 's/^/    /' "$WORK/out_off.txt"; exit 2; fi
sed 's/^/    /' "$WORK/out_on.txt"

# ── recall parity: the emitted pair lines (PAIR id id sim) must be byte-identical ON vs OFF ─────────────────────
grep '^PAIR\|^EMITTED' "$WORK/out_on.txt"  > "$WORK/pairs_on.txt"
grep '^PAIR\|^EMITTED' "$WORK/out_off.txt" > "$WORK/pairs_off.txt"
if ! diff -u "$WORK/pairs_off.txt" "$WORK/pairs_on.txt" > "$WORK/pairs.diff"; then
    echo "  FAIL  recall parity: pre-gate ON emitted a different Type-3 pair set than the exact baseline"
    sed 's/^/    /' "$WORK/pairs.diff"
    echo "clonebandcheck: FAIL"
    exit 2
fi
echo "  PASS  recall parity: ON pair set byte-identical to the exact (OFF) baseline"

# ── the fixture emitted something (belt-and-suspenders against a vacuous parity) ────────────────────────────────
n="$( grep -c '^PAIR' "$WORK/pairs_on.txt" )"
if [ "$n" -lt 3 ]; then echo "  FAIL  fixture emitted only $n pairs (expected >= 3)"; echo "clonebandcheck: FAIL"; exit 2; fi
echo "  PASS  fixture emitted $n Type-3 pairs (near-clones + borderline present)"

# ── T3-PAIRSEEN walk parity (QD-ENVOY-TIME): the candidate-major walk against the bucket walk it replaced ───────────
# findClonesType3 de-duplicates pairs per candidate (sorted partner lists) instead of through a global pair hash, and
# re-runs the bucket walk when the pair cap is reached, so the capped "first N" stay the bucket walk's. Two parities,
# each on PAIR + EMITTED + STATS + CAP lines (every counter, not just the pairs):
#   W1  uncapped: the shipped build vs -DCTX_TYPE3_BUCKET_WALK (the bucket walk alone);
#   W2  capped at 2: the same pair of builds with -DCTX_TYPE3_MAX_PAIRS=2. Its premise: the cap really fired (CAP 1) with
#       two pairs kept. On this fixture the two kept pairs happen not to depend on the visit order, so W2 pins the rest of
#       what the re-run restores: the bucket walk's counters (a build that keeps the candidate walk's own first N instead
#       reports raw=47844 against the bucket walk's 2133, measured 2026-11-11) and the disclosure.
#   W3  the cap re-run does not pay the LCS twice (CodeRabbit 4542253199): the capped build's LCS DPs (LCSDP, every DP run)
#       are fewer than its candidate walk's (the cap, 2) plus the bucket walk's own (the capped bucket-walk build's LCSDP), and
#       never fewer than the bucket walk's. Premise: both LCSDP readings present and the cap fired. Read from a one-worker
#       build: WHICH cap pairs a threaded candidate walk computes is thread timing, so its total is not a fixed reading.
#   W4  the partner list is bounded by the candidates (CodeRabbit 4542253208): the candidate walk's largest partner list
#       (PARTNERS) is <= cands - 1, with each partner held once, while its raw bucket visits (raw=) exceed cands (the premise:
#       counted, FAILS when the fixture stops repeating partners).
#   W5-W8 the pair cap under the parallel walk (#1105), test/type3walk_harness.cpp: synthetic candidates handed to
#       Type3PairSearch, at caps 3 and 1, with RIPWIRE_LCS_VERIFY's check both off and on. Builds: the serial candidate walk
#       (one worker), two forced range schedules (ascending / descending), the threaded walk (200 runs per case, at 8 and
#       at 2 workers) and the bucket walk.
#       W5 every candidate-walk build accepts a complete exact-cap walk (the two-candidate one included), hands an
#          over-cap or exact-then-pair walk to the bucket walk, and counts lcs-verify pairs from the answering walk alone;
#       W6 every candidate-walk build prints the serial build's CASE lines: no schedule changes an answer or a counter;
#       W7 each discarded case prints the bucket-walk build's line;
#       W8 a finished range drops its LCS scratch: live token-id tables never exceed the running ranges.
#   W9  a thrown range: under RIPWIRE_FAULT_TYPE3_RANGE_THROW=1 the first range to finish throws, once per walk, its state
#       full; the serial retry's answer and counters are the serial walk's. Forced ascending = the first range throws,
#       descending = the last. A build that keeps a partial range state counts that range twice.
#   W10 the walk's worker count follows the house pool rule (poolworkers.h, the gates of qdfilewalk.h workersFor), read from
#       Type3Stats::walkWorkers: no answer byte depends on it, so no parity arm can see it.
# The capped harnesses fail their own S2 check by design (two pairs kept of three), so their exit code is not read; the
# uncapped bucket-walk harness has no such excuse, and its exit code is (CodeRabbit 4542253220).
build_one walk -DCTX_TYPE3_BUCKET_WALK
build_one cap -DCTX_TYPE3_MAX_PAIRS=2
build_one capwalk -DCTX_TYPE3_MAX_PAIRS=2 -DCTX_TYPE3_BUCKET_WALK
build_one capser -DCTX_TYPE3_MAX_PAIRS=2 -DCTX_TYPE3_MAX_WALK_WORKERS=1   # W3's reading
walk_lines() { grep '^PAIR\|^EMITTED\|^STATS\|^CAP' "$1"; }
mkdir -p "$WORK/fix_walk" "$WORK/fix_cap" "$WORK/fix_capwalk" "$WORK/fix_capser"
"$WORK/harness_walk"    "$WORK/fix_walk"    > "$WORK/out_walk.txt"; rcwalk=$?
if [ "$rcwalk" -ne 0 ]; then
    echo "  FAIL  W1 the uncapped bucket-walk harness exited $rcwalk (its own S-checks)"; grep 'FAIL' "$WORK/out_walk.txt" | sed 's/^/    /'; echo "clonebandcheck: FAIL"; exit 2
fi
"$WORK/harness_cap"     "$WORK/fix_cap"     > "$WORK/out_cap.txt"
"$WORK/harness_capwalk" "$WORK/fix_capwalk" > "$WORK/out_capwalk.txt"
"$WORK/harness_capser"  "$WORK/fix_capser"  > "$WORK/out_capser.txt"
walk_lines "$WORK/out_on.txt" > "$WORK/w_on.txt"; walk_lines "$WORK/out_walk.txt" > "$WORK/w_walk.txt"
if ! diff -u "$WORK/w_walk.txt" "$WORK/w_on.txt" > "$WORK/w1.diff"; then
    echo "  FAIL  W1 walk parity (uncapped): the candidate walk differs from the bucket walk"; sed 's/^/    /' "$WORK/w1.diff"; echo "clonebandcheck: FAIL"; exit 2
fi
grep -q '^CAP 0$' "$WORK/w_on.txt" || { echo "  FAIL  W1 premise: the uncapped run reports the cap fired"; echo "clonebandcheck: FAIL"; exit 2; }
echo "  PASS  W1 walk parity (uncapped): pairs and every Type3Stats counter identical to the bucket walk"
walk_lines "$WORK/out_cap.txt" > "$WORK/w_cap.txt"; walk_lines "$WORK/out_capwalk.txt" > "$WORK/w_capwalk.txt"
if ! grep -q '^CAP 1$' "$WORK/w_cap.txt" || ! grep -q '^EMITTED 2$' "$WORK/w_cap.txt"; then
    echo "  FAIL  W2 premise: the cap-2 build did not fire the cap with two pairs kept"; sed 's/^/    /' "$WORK/w_cap.txt"; echo "clonebandcheck: FAIL"; exit 2
fi
if ! diff -u "$WORK/w_capwalk.txt" "$WORK/w_cap.txt" > "$WORK/w2.diff"; then
    echo "  FAIL  W2 walk parity (cap 2): the capped pass kept other pairs than the bucket walk"; sed 's/^/    /' "$WORK/w2.diff"; echo "clonebandcheck: FAIL"; exit 2
fi
echo "  PASS  W2 walk parity (cap 2, cap fired): the bucket walk's first-N pairs, counters and disclosure"

lcsdp(){ sed -n 's/^LCSDP \([0-9][0-9]*\) PARTNERS [0-9][0-9]*$/\1/p' "$1"; }
dpcap="$( lcsdp "$WORK/out_capser.txt" )"; dpwalk="$( lcsdp "$WORK/out_capwalk.txt" )"
if [ -z "$dpcap" ] || [ -z "$dpwalk" ]; then
    echo "  FAIL  W3 premise: no LCSDP line (cap ${dpcap:-?}, bucket walk ${dpwalk:-?})"; echo "clonebandcheck: FAIL"; exit 2
fi
if [ "$dpcap" -ge $(( dpwalk + 2 )) ] || [ "$dpcap" -lt "$dpwalk" ]; then
    echo "  FAIL  W3 the capped pass ran $dpcap LCS DPs (want < the candidate walk's 2 + the bucket walk's $dpwalk, and >= $dpwalk)"; echo "clonebandcheck: FAIL"; exit 2
fi
echo "  PASS  W3 the cap re-run reuses the candidate walk's LCS: $dpcap DPs (the bucket walk alone: $dpwalk; both walks in full: $(( dpwalk + 2 )))"
cands="$( sed -n 's/^STATS cands=\([0-9][0-9]*\) raw=.*/\1/p' "$WORK/out_on.txt" )"; raw="$( sed -n 's/^STATS cands=[0-9]* raw=\([0-9][0-9]*\) .*/\1/p' "$WORK/out_on.txt" )"
peak="$( sed -n 's/^LCSDP [0-9][0-9]* PARTNERS \([0-9][0-9]*\)$/\1/p' "$WORK/out_on.txt" )"
if [ -z "$cands" ] || [ -z "$raw" ] || [ -z "$peak" ] || [ "$raw" -le "$cands" ]; then
    echo "  FAIL  W4 premise: cands=${cands:-?} raw=${raw:-?} partners=${peak:-?} (want raw > cands: partners repeat across buckets)"; echo "clonebandcheck: FAIL"; exit 2
fi
if [ "$peak" -ge "$cands" ]; then
    echo "  FAIL  W4 the largest partner list holds $peak entries (want <= cands - 1 = $(( cands - 1 )): each partner once)"; echo "clonebandcheck: FAIL"; exit 2
fi
echo "  PASS  W4 the largest partner list holds $peak entries <= cands - 1 ($(( cands - 1 ))), over $raw raw visits"

# ── the pair cap under the parallel walk (#1105) ────────────────────────────────────────────────────────────────
# Fail-fast like the arms above (gateexitcheck.sh pins this gate as such): every check exits at its site.
build_walk3() {   # $1 = tag, $2.. = extra flags
    local tag="$1"; shift
    if ! "$CXX" "$CXXSTD" -O1 -Wall -Wextra -pthread "$@" \
            -I"$ROOT/src/infra" -I"$ROOT/third_party" -I"$ROOT/src" \
            "$ROOT/test/type3walk_harness.cpp" "$ROOT/src/infra/diagnostics.cpp" -o "$WORK/t3_$tag" 2> "$WORK/cc_t3_$tag.log"; then
        echo "  FAIL  type3walk harness ($tag) failed to compile"; sed 's/^/    /' "$WORK/cc_t3_$tag.log"; echo "clonebandcheck: FAIL"; exit 2
    fi
}
run_walk3() {   # $1 = tag, $2.. = harness arguments; the harness checks its own expectations
    local tag="$1"; shift
    if ! "$WORK/t3_$tag" "$@" > "$WORK/t3_$tag.txt" 2> "$WORK/t3_$tag.err" || ! grep -q '^TYPE3WALK: OK$' "$WORK/t3_$tag.txt"; then
        echo "  FAIL  W5/W8 type3walk ($tag)"; grep -v '^CASE' "$WORK/t3_$tag.txt" | sed 's/^/    /'; tail -3 "$WORK/t3_$tag.err" | sed 's/^/    /'; echo "clonebandcheck: FAIL"; exit 2
    fi
    grep '^CASE' "$WORK/t3_$tag.txt" > "$WORK/t3_$tag.cases"
}
for cap in 3 1; do
    build_walk3 "serial$cap" -DCTX_TYPE3_MAX_PAIRS=$cap -DCTX_TYPE3_MAX_WALK_WORKERS=1
    build_walk3 "thr$cap"    -DCTX_TYPE3_MAX_PAIRS=$cap
    build_walk3 "bucket$cap" -DCTX_TYPE3_MAX_PAIRS=$cap -DCTX_TYPE3_BUCKET_WALK
done
build_walk3 asc3  -DCTX_TYPE3_MAX_PAIRS=3 -DCTX_TYPE3_WALK_ORDER=1
build_walk3 desc3 -DCTX_TYPE3_MAX_PAIRS=3 -DCTX_TYPE3_WALK_ORDER=2
build_walk3 two3  -DCTX_TYPE3_MAX_PAIRS=3 -DCTX_TYPE3_MAX_WALK_WORKERS=2
for tag in serial3 serial1 asc3 desc3 bucket3 bucket1; do run_walk3 "$tag" cap 2; done
# pinned, so a host under memory pressure cannot quietly turn the threaded arms serial
for tag in thr3 thr1; do RIPWIRE_TYPE3_WORKERS=8 run_walk3 "$tag" cap 200; done
RIPWIRE_TYPE3_WORKERS=2 run_walk3 two3 cap 200
echo "  PASS  W5 cap acceptance and lcs-verify totals: serial, forced-schedule and threaded walks"

for pair in "serial3 asc3 desc3 thr3 two3" "serial1 thr1"; do
    set -- $pair; oracle="$1"; shift
    n="$( grep -c '^CASE' "$WORK/t3_$oracle.cases" )"
    if [ "$n" -ne 12 ]; then echo "  FAIL  W6 premise: $oracle printed $n CASE lines (want 12)"; echo "clonebandcheck: FAIL"; exit 2; fi
    for tag in "$@"; do
        if ! diff -u "$WORK/t3_$oracle.cases" "$WORK/t3_$tag.cases" > "$WORK/w6.diff"; then
            echo "  FAIL  W6 $tag differs from the serial candidate walk ($oracle)"; sed 's/^/    /' "$WORK/w6.diff"; echo "clonebandcheck: FAIL"; exit 2
        fi
    done
done
echo "  PASS  W6 the CASE lines do not depend on the schedule or the worker count"

for cap in 3 1; do
    grep ' rerun=1 ' "$WORK/t3_serial$cap.cases" > "$WORK/w7_serial.txt"
    n="$( grep -c '^CASE' "$WORK/w7_serial.txt" )"
    if [ "$n" -ne 4 ]; then echo "  FAIL  W7 premise: cap $cap discarded $n case lines (want 4)"; echo "clonebandcheck: FAIL"; exit 2; fi
    sed 's/ rerun=1 / /' "$WORK/w7_serial.txt" > "$WORK/w7_want.txt"
    grep -E '^CASE (over|exact-then-pair) ' "$WORK/t3_bucket$cap.cases" | sed 's/ rerun=0 / /' > "$WORK/w7_got.txt"
    if ! diff -u "$WORK/w7_got.txt" "$WORK/w7_want.txt" > "$WORK/w7.diff"; then
        echo "  FAIL  W7 cap $cap: a discarded walk left something in the answer"; sed 's/^/    /' "$WORK/w7.diff"; echo "clonebandcheck: FAIL"; exit 2
    fi
done
echo "  PASS  W7 a discarded walk answers exactly as the bucket walk alone"

build_walk3 scratch_asc -DCTX_TYPE3_WALK_ORDER=1
build_walk3 scratch_thr
run_walk3 scratch_asc scratch
RIPWIRE_TYPE3_WORKERS=8 run_walk3 scratch_thr scratch
echo "  PASS  W8 finished ranges drop their LCS scratch: $( grep -h '^SCRATCH' "$WORK/t3_scratch_asc.txt" | cut -d' ' -f2-3 ) (ascending schedule)"

# ── W9: a range throws ──────────────────────────────────────────────────────────────────────────────────────────
# no build of its own (this gate compiles enough): the pin makes the default-cap build of W8 the serial oracle
RIPWIRE_TYPE3_WORKERS=1 run_walk3 scratch_thr throw 2
cp "$WORK/t3_scratch_thr.cases" "$WORK/t3_throw_serial.cases"
n="$( grep -c '^CASE throw-.* out=[0-9]' "$WORK/t3_throw_serial.cases" )"
if [ "$n" -ne 6 ]; then echo "  FAIL  W9 premise: the serial oracle printed $n CASE lines with pairs (want 6)"; echo "clonebandcheck: FAIL"; exit 2; fi
retry_walk3() {   # $1 = tag, $2 = oracle tag, $3.. = harness arguments, called with the throw switch set; every walk must take the serial retry
    local tag="$1" oracle="$2"; shift 2
    if ! "$WORK/t3_$tag" "$@" > "$WORK/w9.txt" 2> "$WORK/w9.err" || ! grep -q '^TYPE3WALK: OK$' "$WORK/w9.txt"; then
        echo "  FAIL  W9 type3walk ($tag $1) under a thrown range"; grep -v '^CASE' "$WORK/w9.txt" | sed 's/^/    /'; tail -3 "$WORK/w9.err" | sed 's/^/    /'; echo "clonebandcheck: FAIL"; exit 2
    fi
    grep '^CASE' "$WORK/w9.txt" > "$WORK/w9.cases"
    local want; want="$( grep -c '^CASE' "$WORK/t3_$oracle.cases" )"
    if ! grep -qx "RETRIED $want" "$WORK/w9.txt"; then
        echo "  FAIL  W9 premise: $tag $1 did not retry all $want walks ($( grep '^RETRIED' "$WORK/w9.txt" ))"; echo "clonebandcheck: FAIL"; exit 2
    fi
    if ! diff -u "$WORK/t3_$oracle.cases" "$WORK/w9.cases" > "$WORK/w9.diff"; then
        echo "  FAIL  W9 $tag $1: the answer after a thrown range differs from the serial walk ($oracle)"; sed 's/^/    /' "$WORK/w9.diff"; echo "clonebandcheck: FAIL"; exit 2
    fi
}
RIPWIRE_FAULT_TYPE3_RANGE_THROW=1 RIPWIRE_TYPE3_WORKERS=1 retry_walk3 scratch_thr throw_serial throw 2
RIPWIRE_FAULT_TYPE3_RANGE_THROW=1 retry_walk3 scratch_asc throw_serial throw 2
RIPWIRE_FAULT_TYPE3_RANGE_THROW=1 RIPWIRE_TYPE3_WORKERS=8 retry_walk3 scratch_thr throw_serial throw 50
for tag in asc3 desc3; do RIPWIRE_FAULT_TYPE3_RANGE_THROW=1 retry_walk3 "$tag" serial3 cap 2; done
RIPWIRE_FAULT_TYPE3_RANGE_THROW=1 RIPWIRE_TYPE3_WORKERS=8 retry_walk3 thr3 serial3 cap 50
echo "  PASS  W9 a thrown range (one range, first, last, threaded; under and over the cap): the serial walk's pairs and counters"

# ── W10: the worker count ───────────────────────────────────────────────────────────────────────────────────────
min(){ if [ "$1" -lt "$2" ]; then echo "$1"; else echo "$2"; fi; }
# $1 = want: a number, or aK = min(cores, K); aK reads 1 when the run saw OS memory pressure >= 2 (a sized path).
# $2 = candidates, $3 = memory limit mode, $4.. = environment assignments
workers_case() {
    local want="$1" n="$2" limit="$3"; shift 3
    if ! env "$@" "$WORK/t3_scratch_thr" workers "$n" "$limit" > "$WORK/w10.txt" 2> "$WORK/w10.err" || ! grep -q '^TYPE3WALK: OK$' "$WORK/w10.txt"; then
        echo "  FAIL  W10 type3walk workers $n $limit $*"; sed 's/^/    /' "$WORK/w10.txt"; tail -3 "$WORK/w10.err" | sed 's/^/    /'; echo "clonebandcheck: FAIL"; exit 2
    fi
    local got cores pressure expect
    got="$( sed -n 's/^WORKERS \([0-9][0-9]*\) CORES [0-9][0-9]* PRESSURE [0-9]$/\1/p' "$WORK/w10.txt" )"
    cores="$( sed -n 's/^WORKERS [0-9][0-9]* CORES \([0-9][0-9]*\) PRESSURE [0-9]$/\1/p' "$WORK/w10.txt" )"
    pressure="$( sed -n 's/^WORKERS [0-9][0-9]* CORES [0-9][0-9]* PRESSURE \([0-9]\)$/\1/p' "$WORK/w10.txt" )"
    if [ -z "$got" ] || [ -z "$cores" ] || [ -z "$pressure" ]; then
        echo "  FAIL  W10 premise: no WORKERS line for $n $limit $*"; echo "clonebandcheck: FAIL"; exit 2
    fi
    expect="$want"
    case "$want" in
        a*) expect="$( min "$cores" "${want#a}" )"; [ "$pressure" -lt 2 ] || expect="$( min 1 "$cores" )" ;;
    esac
    if [ "$got" -ne "$expect" ]; then
        echo "  FAIL  W10 $n candidates, limit $limit, ${*:-no knob}: $got workers, want $expect ($cores cores, pressure $pressure)"; echo "clonebandcheck: FAIL"; exit 2
    fi
}
# the table: want  candidates  limit  [environment]
#   default: one per core up to 8, one below the parallel floor; these rows seam the available-memory reading to 4 GiB, so
#   a loaded host cannot lower their count (cores and OS pressure are read back from the run)
#   memory the OS can hand out now: each worker costs 8 MiB + 8 B per candidate
#   a --max-memory / RIPWIRE_MAX_MEMORY limit: below the default is one worker, the default itself and above are not
#   the pin: taken past the ceiling and the memory gates, never past n / 8 or below the floor
w10=0
while read -r want n limit knobs; do
    workers_case "$want" "$n" "$limit" $knobs
    w10=$(( w10 + 1 ))
done <<'CASES'
a8 200 default RIPWIRE_TEST_MEM_AVAILABLE_MB=4096
1 63 default
a8 64 default RIPWIRE_TEST_MEM_AVAILABLE_MB=4096
1 200 default RIPWIRE_TEST_MEM_AVAILABLE_MB=16
a2 200 default RIPWIRE_TEST_MEM_AVAILABLE_MB=17
a2 200 default RIPWIRE_TEST_MEM_AVAILABLE_MB=20
a4 200 default RIPWIRE_TEST_MEM_AVAILABLE_MB=40
1 200 flag-below
1 200 env-below
a8 200 exact RIPWIRE_TEST_MEM_AVAILABLE_MB=4096
a8 200 above RIPWIRE_TEST_MEM_AVAILABLE_MB=4096
1 200 default RIPWIRE_TYPE3_WORKERS=1
8 200 default RIPWIRE_TYPE3_WORKERS=8
16 200 default RIPWIRE_TYPE3_WORKERS=16
25 200 default RIPWIRE_TYPE3_WORKERS=64
8 200 flag-below RIPWIRE_TYPE3_WORKERS=8
8 200 default RIPWIRE_TYPE3_WORKERS=8 RIPWIRE_TEST_MEM_AVAILABLE_MB=16
1 63 default RIPWIRE_TYPE3_WORKERS=8
CASES
# a value that is no pin is refused by name, one line, and pins nothing: the walk is sized as if unset, so it
# stays at the ceiling of 8 and the memory gates still bite (a typo must not fan out past either)
for bad in 0 65 eight 18446744073709551616; do
    workers_case a8 200 default "RIPWIRE_TYPE3_WORKERS=$bad" RIPWIRE_TEST_MEM_AVAILABLE_MB=4096
    if [ "$( grep -c '^ripwire: ignoring RIPWIRE_TYPE3_WORKERS=' "$WORK/w10.err" )" -ne 1 ]; then
        echo "  FAIL  W10 RIPWIRE_TYPE3_WORKERS=$bad was not refused with one line"; sed 's/^/    /' "$WORK/w10.err"; echo "clonebandcheck: FAIL"; exit 2
    fi
    w10=$(( w10 + 1 ))
done
workers_case 1 200 flag-below RIPWIRE_TYPE3_WORKERS=65
workers_case 1 200 default RIPWIRE_TYPE3_WORKERS=eight RIPWIRE_TEST_MEM_AVAILABLE_MB=16
workers_case a8 200 default RIPWIRE_TYPE3_WORKERS= RIPWIRE_TEST_MEM_AVAILABLE_MB=4096
if grep -q '^ripwire: ignoring RIPWIRE_TYPE3_WORKERS=' "$WORK/w10.err"; then
    echo "  FAIL  W10 an empty RIPWIRE_TYPE3_WORKERS was refused instead of reading as unset"; echo "clonebandcheck: FAIL"; exit 2
fi
w10=$(( w10 + 3 ))
if [ "$w10" -ne 25 ]; then echo "  FAIL  W10 ran $w10 cases (want 25)"; echo "clonebandcheck: FAIL"; exit 2; fi
echo "  PASS  W10 the walk's worker count follows the pool rule: $w10 cases"

echo "clonebandcheck: OK"
exit 0

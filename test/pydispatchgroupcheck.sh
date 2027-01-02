#!/usr/bin/env bash
# pydispatchgroupcheck.sh — pythonDispatchedMethodIds (src/quality.h) walks each base class's implementor
# closure ONCE PER BASE, not once per (base, name) request.
#
# THE DEFECT. The Python self/cls dispatch evidence that keeps a subclass override out of the dead-code
# candidate set is computed from a list of (base class, called method name) requests. The original loop
# called pythonDispatchClasses( g, base ) INSIDE the per-request loop, so a base asked for K distinct
# method names walked its whole implementor closure K times and heap-allocated K ImplementorRow vectors
# for one answer: Theta( K * C ) class visits for K names over a C-class closure, where ONE walk suffices.
# MEASURED on django (2,937 .py files) with a throwaway in-function steady_clock probe, warm
# --quality-delta: 22,160 (base, name) requests drove 686,840 class visits and 175 ms of a 2,750 ms
# answer — 6.4% of that verb's wall. cpython: 46,868 requests, 1,182,636 visits, 105 ms of 8,730 ms.
#
# THE FIX. pythonDispatchRequests already returns its pairs sortUnique'd by (base, name), so every request
# for one base is ALREADY a contiguous run: the run is found by scanning forward, the closure is walked
# once for it, and each class's methods are answered against the whole run by binary search over the run's
# (sorted, distinct) names. The same probe over the grouped form: django 22,160 requests -> 6,234 walks and
# 44,458 class visits (15.4x fewer), cpython -> 10,308 walks and 175,446 visits (6.7x fewer).
#
# Arms:
#   (P) THE RUNNER — every timing goes through test/lib/caprun.py, never timeout(1). Stock macOS ships no
#       timeout(1), and `timeout 20 …` then answers 127 in about a millisecond, which an arm would read as
#       a fast TIMING SAMPLE (CodeRabbit on #277, via test/traceasanlinearcheck.sh). The runner is proven
#       on this host first: it passes an exit status through, enforces its cap, and reports a command it
#       cannot start as EXECFAIL.
#   (A) CORRECTNESS, WITH ITS POSITIVE TWIN — two six-name fixtures that differ ONLY in whether `B.go`
#       dispatches through `self.mX()`. With the dispatch (A1) the snapshot's dead set holds exactly the
#       two symbols nothing can reach; without it (A2) it holds those two plus the six overrides and the
#       six base methods, i.e. 14. A2 is what keeps A1 from passing on an empty or unparsed dead set, and
#       the pair is the one observable this function has: `dead ` rows in `.ripwire_quality_baseline`.
#   (B) SCALING — the fixture at four sizes, each 2x the last (S names dispatched on one base, S subclasses
#       of that base, so the defect costs Theta( S^2 ) and the fix Theta( S )). B1 bars the 4x size step at
#       8x time; B2 bars the 8x size step at 20x (2.5x linear). The bars are RELATIVE — each run's own
#       smallest minimum is the baseline — because this is a timing arm on a shared host and an absolute
#       cap flakes the moment the box is loaded (test/traceasanlinearcheck.sh B3 learned the same thing on
#       #641). Both measurement runs below are medians of 3, the SAME fixtures, one host:
#         calibration, load avg ~20-28 on 18 cores:
#           fixed   2500 148 ms  5000 192 ms  10000 347 ms  20000 1,127 ms  -> 4x step 2.34x, 8x step 7.6x
#           pre-fix 2500 416 ms  5000 1,325 ms 10000 3,813 ms 20000 21,359 ms -> 4x step 9.17x, 8x step 51.3x
#         re-run, load avg ~10:
#           fixed   2500  75 ms  5000 130 ms  10000 182 ms  20000   347 ms  -> 4x step 2.43x, 8x step 4.6x
#           pre-fix 2500 127 ms  5000 346 ms  10000 1,229 ms 20000 5,355 ms -> 4x step 9.68x, 8x step 42.2x
#       The RATIOS barely move with the load (8x step: fixed 7.6x then 4.6x, pre-fix 51x then 42x) — which is
#       the property a relative cap buys. B2 is the arm with real margin on both sides: the fix used 23% of
#       its cap on the quiet run, the pre-fix walk 210% of it. B1 keeps the house 4x/8x shape, and the
#       pre-fix side cleared it by 15-21% on both runs, so B2 is the arm to believe if they ever disagree.
#   (B4) PREMISE SELF-TEST — the B rules on fixed numbers, no timing, so a green B is never a green vacuum.
#
# MUTATION CONTROL: arm B is exactly what a revert to the per-request closure walk trips; arm A passes
# either way (the fix is a rewrite, not a capability change). Proven by running this gate against a
# pre-fix binary — RIPWIRE_BIN=<prefix>/ripwire bash test/pydispatchgroupcheck.sh — where B2 fails.
#
# Usage:  bash test/pydispatchgroupcheck.sh   |   RIPWIRE_BIN=asan/ripwire bash test/pydispatchgroupcheck.sh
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
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" pydispatchgroupcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "pydispatchgroupcheck: python3 required"; exit 2; }
echo "pydispatchgroupcheck: BIN=$BIN"

# ===================================================================================================
# (P) THE RUNNER — proven on THIS host before any arm trusts a number it produced.
# ===================================================================================================
echo "-- (P) the capped runner works on this host"
CAPRUN="$ROOT/test/lib/caprun.py"
capRun(){ python3 "$CAPRUN" "$@" 2>&1 | tail -1; }   # capRun SECONDS [opts] -- CMD… -> "rc=N ms=M" | "TIMEOUT ms=M" | "EXECFAIL …"
if [ ! -f "$CAPRUN" ]; then
    no "P0: the runner test/lib/caprun.py is missing — arm B cannot time anything"
else
    # P1/P3/P4/P5 caps are 30-60 s, not 5: they only stop a hang, and under 8 background copies on an M2 starting even
    # `sh -c 'exit 3'` took over 5 s (TIMING-ARMS-CPU 12-01) -- a cap that tight is itself a wall-clock arm.
    P1="$( capRun 30 -- sh -c 'exit 3' )"; P2="$( capRun 1 -- sleep 5 )"; P3="$( capRun 30 -- "$TMP/no-such-binary" )"
    case "$P1" in "rc=3 "*) ok "P1: an exit status passes through the runner ($P1)" ;; *) no "P1: the runner did not report rc=3: $P1" ;; esac
    case "$P2" in "TIMEOUT "*) ok "P2: the runner enforces its cap ($P2)" ;; *) no "P2: the runner did not time out a 5 s sleep under a 1 s cap: $P2" ;; esac
    case "$P3" in "EXECFAIL "*) ok "P3: a command that cannot start is EXECFAIL, never a timing" ;; *) no "P3: a missing command was not reported as EXECFAIL: $P3" ;; esac
    # P4/P5: the arms below time with --clock cpu. A process that only WAITS accrues no CPU (P4: a 1 s sleep reads under
    # 300 ms), and one that works does (P5: a 0.4 s busy loop reads at least 200 ms) -- so a samples row can be neither
    # wall time in disguise nor a clock stuck at its 1 ms floor.
    P4="$( capRun 30 --clock cpu -- sleep 1 )"
    P5="$( capRun 60 --clock cpu -- python3 -c 'import time
t = time.process_time()
while time.process_time() - t < 0.4: pass' )"
    p4ms=-1; case "$P4" in "rc=0 ms="*) p4ms="${P4#rc=0 ms=}" ;; esac
    p5ms=-1; case "$P5" in "rc=0 ms="*) p5ms="${P5#rc=0 ms=}" ;; esac
    if [ "$p4ms" -ge 0 ] && [ "$p4ms" -lt 300 ]; then
        ok "P4: --clock cpu does not count waiting (a 1 s sleep reads $P4)"
    else
        no "P4: a 1 s sleep read '$P4' under --clock cpu -- the clock counts waiting, or did not time it"
    fi
    if [ "$p5ms" -ge 200 ]; then
        ok "P5: --clock cpu counts work (a 0.4 s busy loop reads $P5)"
    else
        no "P5: a 0.4 s busy loop read '$P5' under --clock cpu -- the clock misses work, or did not time it"
    fi
fi

# ===================================================================================================
# (A) CORRECTNESS — the dispatch evidence still protects exactly the overrides it should, and the dead
#     set it feeds is demonstrably non-empty on the twin that removes the dispatch.
# ===================================================================================================
echo "-- (A) the dead set still honours (and still needs) the self/cls dispatch evidence"

genSmall(){ # $1 = how many dispatched names, $2 = output dir, $3 = "dispatch" | "nodispatch"
    mkdir -p "$2"
    python3 -c "
n = $1; out = '$2'; dispatch = '$3' == 'dispatch'
nl = chr( 10 )
with open( out + '/base.py', 'w' ) as f:
    f.write( 'class B:' + nl )
    for i in range( n ):
        f.write( '    def m%d(self):' % i + nl + '        return %d' % i + nl )
    f.write( '    def go(self):' + nl )
    if dispatch:
        for i in range( n ):
            f.write( '        self.m%d()' % i + nl )
    else:
        f.write( '        return 0' + nl )
with open( out + '/subs.py', 'w' ) as f:
    f.write( 'from base import B' + nl )
    for i in range( n ):
        f.write( 'class S%d(B):' % i + nl + '    def m%d(self):' % i + nl + '        return %d' % i + nl )
with open( out + '/lonely.py', 'w' ) as f:
    f.write( 'class Lonely:' + nl + '    def dead_never_dispatched(self):' + nl + '        return 0' + nl )
with open( out + '/orphan.py', 'w' ) as f:
    f.write( 'def never_called_free_fn():' + nl + '    return 7' + nl )
with open( out + '/main.py', 'w' ) as f:
    f.write( 'from base import B' + nl + 'from lonely import Lonely' + nl + nl )
    f.write( 'def main():' + nl + '    B().go()' + nl + '    return Lonely' + nl )
"
}

deadRows(){ # $1 = fixture dir -> the number of `dead ` rows the snapshot wrote, or "ERR"
    rm -f "$1/.ripwire_quality_baseline"
    if ! ( cd "$1" && "$BIN" . --no-cache --quality-baseline >/dev/null 2>&1 ); then printf 'ERR'; return 0; fi
    [ -f "$1/.ripwire_quality_baseline" ] || { printf 'ERR'; return 0; }
    grep -c '^dead ' "$1/.ripwire_quality_baseline" || true
}

genSmall 6 "$TMP/withDispatch" dispatch
genSmall 6 "$TMP/noDispatch"   nodispatch
A1="$( deadRows "$TMP/withDispatch" )"
A2="$( deadRows "$TMP/noDispatch" )"
# 2 = `Lonely.dead_never_dispatched` + `never_called_free_fn`: the only two symbols nothing can reach.
if [ "$A1" = 2 ]; then
    ok "A1: with self.mX() dispatch the dead set is exactly the 2 unreachable symbols (the 6 overrides are protected)"
else
    no "A1: expected 2 dead rows with the dispatch present, got '$A1' — the dispatch evidence changed shape"
fi
# 14 = those 2 + the 6 overrides + the 6 base methods, which lose their only caller when `go` stops calling them.
if [ "$A2" = 14 ]; then
    ok "A2: removing the dispatch puts all 14 now-uncalled bodies in the dead set — A1 is not a vacuous zero"
else
    no "A2: expected 14 dead rows with the dispatch removed, got '$A2' — A1 cannot be trusted without this twin"
fi

# ===================================================================================================
# (B) SCALING — one base, S dispatched names, S subclasses. The defect is Theta( S^2 ), the fix Theta( S ).
# ===================================================================================================
echo "-- (B) scaling: S = 2500 / 5000 / 10000 / 20000 dispatched names over an equally large closure"

genScale(){ # $1 = S, $2 = output dir. A `self.mX()` line is ONE request and ONE line, and a `pass`
            # subclass is ONE closure class and ONE line, so the fixture's BYTES grow linearly in S
            # while the per-request walk grows as S^2 — which is the whole point of the arm.
    mkdir -p "$2"
    python3 -c "
s = $1; out = '$2'; nl = chr( 10 )
with open( out + '/base.py', 'w' ) as f:
    f.write( 'class B:' + nl + '    def go(self):' + nl )
    for i in range( s ):
        f.write( '        self.m%d()' % i + nl )
with open( out + '/subs.py', 'w' ) as f:
    f.write( 'from base import B' + nl )
    for i in range( s ):
        f.write( 'class S%d(B): pass' % i + nl )
with open( out + '/main.py', 'w' ) as f:
    f.write( 'from base import B' + nl + nl + 'def main():' + nl + '    B().go()' + nl )
"
}

for s in 2500 5000 10000 20000; do
    genScale "$s" "$TMP/s$s"
done

# TIMED_OUT_MS: a run that never returned is the quadratic failure mode itself, not a slow measurement. A
# per-run 120 s ceiling (the fixed implementation needs ~1.1 s at S=20000) turns "it never came back" into
# an explicit, ranked-huge number instead of killing the harness out from under this gate.
TIMED_OUT_MS=99999999
# --clock cpu: ms= is the child's user+sys CPU time, not wall; the 120 s cap stays wall (a hang may burn no CPU).
timedSnap(){ capRun 120 --cwd "$TMP/s$1" --clock cpu -- "$BIN" . --no-cache --quality-baseline; }
msOf(){ case "$1" in "rc=0 ms="*) printf '%s' "${1#rc=0 ms=}" ;; *) printf '%s' "$TIMED_OUT_MS" ;; esac; }

# REPS round-robin across the sizes, so a burst of host load lands on one rep of every size rather than on
# every rep of one size. Each sample is CPU time, not wall (TIMING-ARMS-CPU 12-01: wall ratio arms flipped on
# overloaded macOS runners, where every rep waits for a core), and since CPU noise can only ADD cost the bars
# compare each size's MINIMUM. A real quadratic is slow on every rep, so the minimum keeps it.
REPS=3
R2500=(); R5000=(); R10000=(); R20000=()
for (( rep = 0; rep < REPS; ++rep )); do
    R2500+=( "$( timedSnap 2500 )" );   R5000+=( "$( timedSnap 5000 )" )
    R10000+=( "$( timedSnap 10000 )" ); R20000+=( "$( timedSnap 20000 )" )
done
samplesOk=1
checkSamples(){ # $1 = label, $2.. = runner lines. A failed or unstarted run must never read as "fast".
    local label="$1" r; shift
    for r in "$@"; do
        case "$r" in
            "rc=0 ms="*|"TIMEOUT "*) ;;
            *) samplesOk=0; no "B0: an S=$label run is not a timing sample — $r" ;;
        esac
    done
}
checkSamples 2500 "${R2500[@]}"; checkSamples 5000 "${R5000[@]}"; checkSamples 10000 "${R10000[@]}"; checkSamples 20000 "${R20000[@]}"
minMs(){ local r; for r in "$@"; do msOf "$r"; echo; done | sort -n | head -1; }   # a timeout counts as TIMED_OUT_MS
allMs(){ local r; for r in "$@"; do printf '%s ' "$( msOf "$r" )"; done; }
ms2500=$( minMs "${R2500[@]}" ); ms5000=$( minMs "${R5000[@]}" )
ms10000=$( minMs "${R10000[@]}" ); ms20000=$( minMs "${R20000[@]}" )
echo "     samples (cpu ms): 2500 [ $(allMs "${R2500[@]}")]  5000 [ $(allMs "${R5000[@]}")]  10000 [ $(allMs "${R10000[@]}")]  20000 [ $(allMs "${R20000[@]}")]"
echo "     min of $REPS (cpu): 2500: ${ms2500} ms   5000: ${ms5000} ms   10000: ${ms10000} ms   20000: ${ms20000} ms"

# B1_CAP_PCT / B2_CAP_PCT are percentages so the whole comparison stays in shell integers. B1: a 4x size
# step at 8x time (linear is ~4x; the pre-fix walk measured 9.17x). B2: an 8x size step at 20x time, i.e.
# 2.5x linear (the fix measured 7.6x, the pre-fix walk 51.3x). CAP_FLOOR_MS keeps a timer-granular small
# median from making a relative cap absurdly tight. B2_INJECT_PCT is a TEST-ONLY knob the B4 arm does not
# need but a future triage might: it scales the measured top median, and is 100 in every real run.
B1_CAP_PCT=800; B2_CAP_PCT=2000; CAP_FLOOR_MS=40
within(){ # $1 = small median, $2 = big median, $3 = cap percent -> 0 when within the cap.
          # A timed-out baseline is not a baseline: with both sides at the sentinel a relative cap would
          # scale with the sentinel itself and PASS (CodeRabbit, #670). A timeout on either side is out.
    if [ "$1" -ge "$TIMED_OUT_MS" ] || [ "$2" -ge "$TIMED_OUT_MS" ]; then return 1; fi
    local base="$1"; [ "$base" -lt "$CAP_FLOOR_MS" ] && base="$CAP_FLOOR_MS"
    [ $(( $2 * 100 )) -le $(( base * $3 )) ]
}
if [ "$samplesOk" = 1 ]; then
    cap1=$(( ( ms2500 < CAP_FLOOR_MS ? CAP_FLOOR_MS : ms2500 ) * B1_CAP_PCT / 100 ))
    if within "$ms2500" "$ms10000" "$B1_CAP_PCT"; then
        ok "B1: S=2500 -> S=10000 (4x size) cost ${ms2500} -> ${ms10000} ms, within ${cap1} ms (8x) — not quadratic"
    else
        no "B1: S=2500 -> S=10000 (4x size) cost ${ms2500} -> ${ms10000} ms, over ${cap1} ms (8x) — looks quadratic"
    fi
    ms20000m=$(( ms20000 * ${B2_INJECT_PCT:-100} / 100 ))
    cap2=$(( ( ms2500 < CAP_FLOOR_MS ? CAP_FLOOR_MS : ms2500 ) * B2_CAP_PCT / 100 ))
    if within "$ms2500" "$ms20000m" "$B2_CAP_PCT"; then
        ok "B2: S=2500 -> S=20000 (8x size) cost ${ms2500} -> ${ms20000m} ms, within ${cap2} ms (20x = 2.5x linear)"
    else
        no "B2: S=2500 -> S=20000 (8x size) cost ${ms2500} -> ${ms20000m} ms, over ${cap2} ms (20x = 2.5x linear) — the walk is per-request"
    fi
    echo "     B2 margin: ${ms20000m} ms of ${cap2} ms cap ($(( ms20000m * 100 / cap2 )) % used)"

    # B4: the rules themselves, on the fixed numbers measured above, so a green B1/B2 is never a green
    # vacuum. Each line names the measured run it encodes and the verdict that run must get.
    b4n=0
    b4(){ # $1 = label, $2 = small, $3 = big, $4 = cap pct, $5 = want (pass|fail)
        local got=fail; within "$2" "$3" "$4" && got=pass; b4n=$(( b4n + 1 ))
        if [ "$got" = "$5" ]; then ok "B4: $1 -> the rule says $got"; else no "B4: $1 -> the rule said $got, wanted $5"; fi
    }
    b4 "B1 on the fixed medians (148 -> 347 ms, 2.34x)"            148 347   "$B1_CAP_PCT" pass
    b4 "B1 on the pre-fix medians (416 -> 3813 ms, 9.17x)"         416 3813  "$B1_CAP_PCT" fail
    b4 "B2 on the fixed medians (148 -> 1127 ms, 7.6x)"            148 1127  "$B2_CAP_PCT" pass
    b4 "B2 on the pre-fix medians (416 -> 21359 ms, 51.3x)"        416 21359 "$B2_CAP_PCT" fail
    b4 "B2 with a timed-out top size (sentinel is not a sample)"   416 "$TIMED_OUT_MS" "$B2_CAP_PCT" fail
    b4 "B2 with every size timed out (sentinel baseline)"          "$TIMED_OUT_MS" "$TIMED_OUT_MS" "$B2_CAP_PCT" fail
    [ "$b4n" = 6 ] || no "B4: expected 6 rule self-tests, ran $b4n"
fi

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "FAILURES ABOVE"
fi
exit "$fail"

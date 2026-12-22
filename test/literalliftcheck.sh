#!/usr/bin/env bash
# literalliftcheck.sh — THE LITERAL-RUN LIFT of a routed --for task (src/forliteralrank.h literalRunsOf / dropRepeatedRuns).
#
# THE CONTRACT THIS PINS:
#   LIFT   a "double-quoted message" of three words or more that one function in the corpus raises lifts that function's lens
#          score (toward the top score, src/forliteralrank.h applyLiteralSiteLift), whether the task quotes the message once (L1)
#          or next to another quoted phrase the task repeats (L2: the repeat is dropped, every run before it kept). Observed as its fused score s= being HIGHER than with
#          RIPWIRE_NO_LITERAL_LIFT=1 — the lift lands below the top lens score, so on this small fixture the rank need not move.
#   KEEP   the dedup never blanks a run it keeps (PR #1038 review: `runs[kept++] = std::move( runs[k] )` self-moved every run
#          before the first repeat, libc++ and libstdc++ both left it empty, and an empty pattern matches every offset — so the
#          lift never fired). L1 and L2 are RED on that binary (54620a792): s= equal with and without the lift.
#   SCAN   a run whose scan missed a file (unread_files) lifts nothing, and the default page carries the reason (U0 control, U1).
#   Every arm FAILS on zero rows.
#
# Usage:  bash test/literalliftcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/literalliftcheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_LTR=0   # the lift is observed through s=; the learned rerank (forltrrerank.h) re-hands the head's scores by place, so it is held off
export RIPWIRE_STAGE2=0   # stage 2 (forstage2.h, on by default) runs after the rerank and re-hands the head's scores by place too: held off
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "literalliftcheck: BIN=$BIN"

FIX="$TMP/fix"
mkdir -p "$FIX/pkg"
cat > "$FIX/pkg/slots.py" <<'PY'
def acquire_slot(pool):
    """Take one free slot."""
    if pool is None:
        raise RuntimeError("connection could not initialize the worker pool")
    return pool
PY
cat > "$FIX/pkg/connection.py" <<'PY'
def initialize_connection(worker):
    """Initialize the connection for a worker."""
    return worker


def connection_pool_worker(pool):
    """The worker that serves the connection pool."""
    return pool


def initialize_worker_pool(size):
    """Initialize the worker pool with size workers."""
    return [None] * size
PY

ids(){ grep -o '<cand r="[0-9]*" [^>]* id="[^"]*"' | sed -E 's/.* id="([^"]*)"$/\1/'; }
cand(){ "$BIN" "$FIX" --no-cache --for="$1" --format=candidates --top-k=10 2>/dev/null; }
rankOf(){ printf '%s\n' "$1" | grep -nxF "$2" | head -1 | cut -d: -f1; }
gold='acquire_slot'

T1='Starting the server fails with "connection could not initialize the worker pool" right after the upgrade; the worker pool connection never comes up and the initialize step for each worker connection times out.'
T2='Starting the server fails with "connection could not initialize the worker pool" right after the upgrade, see "the attached startup log" for details; the initialize step for each worker connection times out, as "the attached startup log" shows.'

scoreOf(){ grep -o "<cand r=\"[0-9]*\" s=\"[0-9.]*\" n=\"[^\"]*\" id=\"$1\"" | sed -E 's/.* s="([0-9.]*)".*/\1/' | head -1; }
for arm in L1:"$T1" L2:"$T2"; do
    tag="${arm%%:*}"; task="${arm#*:}"
    on="$( cand "$task" )"; off="$( RIPWIRE_NO_LITERAL_LIFT=1 cand "$task" )"
    n="$( printf '%s' "$on" | ids | grep -c . )"; s1="$( printf '%s' "$on" | scoreOf "$gold" )"; s0="$( printf '%s' "$off" | scoreOf "$gold" )"
    if [ "$n" -gt 0 ] && [ -n "$s1" ] && [ -n "$s0" ] && awk -v a="$s1" -v b="$s0" 'BEGIN{ exit !( a > b ) }'; then
        ok "$tag the quoted message lifts its raiser: $gold s=$s1 with the lift, s=$s0 without ($n rows)"
    else
        no "$tag the quoted message did not lift $gold: s='${s1:-absent}' with the lift, s='${s0:-absent}' without ($n rows)"
    fi
done

# COMPLETE SCANS ONLY (PR #1038 review, forliteralrank.h:685/687): the same message raised in a second source file. Readable (U0) both
# raisers are owners and acquire_slot lifts, with no skip note; that file unreadable (U1), the scan is a floor (unread_files=1), so the
# lift is skipped (s= equal with and without it) and the default --for page says why. U1 is RED on be1073482 (the partial scan lifted).
FIX2="$TMP/fix2"
cp -R "$FIX" "$FIX2"
cat > "$FIX2/pkg/pool.py" <<'PY2'
def open_pool_worker(pool):
    """Open one worker of the pool."""
    if not pool:
        raise RuntimeError("connection could not initialize the worker pool")
    return pool[0]
PY2
cand2(){ "$BIN" "$FIX2" --no-cache --for="$1" --format=candidates --top-k=10 2>/dev/null; }
page2(){ "$BIN" "$FIX2" --no-cache --for="$1" 2>/dev/null; }
skipNote='quoted messages not lifted, the scan missed a file'
on="$( cand2 "$T1" )"; off="$( RIPWIRE_NO_LITERAL_LIFT=1 cand2 "$T1" )"; pg0="$( page2 "$T1" )"; prc=$?
n="$( printf '%s' "$on" | ids | grep -c . )"; s1="$( printf '%s' "$on" | scoreOf "$gold" )"; s0="$( printf '%s' "$off" | scoreOf "$gold" )"
# The note's absence counts only on a page that was served: rc 0 and non-empty, or a broken page would pass as "no note".
if [ "$n" -gt 0 ] && [ -n "$s1" ] && [ -n "$s0" ] && awk -v a="$s1" -v b="$s0" 'BEGIN{ exit !( a > b ) }' \
   && [ "$prc" -eq 0 ] && [ -n "$pg0" ] && ! printf '%s' "$pg0" | grep -qF "$skipNote"; then
    ok "U0 two readable raisers: $gold s=$s1 with the lift, s=$s0 without, no skip note on a ${#pg0}-byte page ($n rows)"
else
    no "U0 two readable raisers: $gold s='${s1:-absent}' with the lift, s='${s0:-absent}' without; page rc=$prc ${#pg0} B, skip note $( printf '%s' "$pg0" | grep -cF "$skipNote" ) ($n rows)"
fi
chmod 000 "$FIX2/pkg/pool.py"
if [ -r "$FIX2/pkg/pool.py" ]; then
    echo "  SKIP  U1 (chmod 000 does not stop this user reading)"
else
    on="$( cand2 "$T1" )"; off="$( RIPWIRE_NO_LITERAL_LIFT=1 cand2 "$T1" )"; pg="$( page2 "$T1" )"
    n="$( printf '%s' "$on" | ids | grep -c . )"; s1="$( printf '%s' "$on" | scoreOf "$gold" )"; s0="$( printf '%s' "$off" | scoreOf "$gold" )"
    if [ "$n" -gt 0 ] && [ -n "$s1" ] && [ "$s1" = "$s0" ] && printf '%s' "$pg" | grep -qF "$skipNote"; then
        ok "U1 a raiser's file unreadable: the lift is skipped ($gold s=$s1 both ways) and the page says why ($n rows)"
    else
        no "U1 a raiser's file unreadable: $gold s='${s1:-absent}' with the lift, s='${s0:-absent}' without; skip note $( printf '%s' "$pg" | grep -cF "$skipNote" ) ($n rows)"
    fi
fi
chmod 644 "$FIX2/pkg/pool.py"

x1="$( cand "$T1" )"; x2="$( cand "$T1" )"
if [ -n "$x1" ] && [ "$x1" = "$x2" ]; then ok "X1 deterministic"; else no "X1 two runs differ, or the answer is empty"; fi

if [ "$fail" -eq 0 ]; then echo "literalliftcheck: ALL PASS"; else echo "literalliftcheck: FAIL"; fi
exit "$fail"

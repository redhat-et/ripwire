#!/usr/bin/env bash
# filepriormincheck.sh — the FILE-EVIDENCE PRIOR's minimum task length (src/filepool.h filePriorMinTask, read in verbs_for.h
# routedRankPassesFor).
#
# THE CONTRACT THIS PINS ([P] arms are RED on a binary whose file prior fires on every prose-routed task; [G] arms are
# identities and negatives that must hold either way):
#
#   WHAT  a --for task shorter than RIPWIRE_FILE_PRIOR_MINTASK bytes (default 120) is a query, not a pasted issue, and the
#         file prior does not run on it: its answer is byte-identical to RIPWIRE_NO_FILE_PRIOR=1. A task of 120 bytes or
#         more keeps the prior. RIPWIRE_FILE_PRIOR_MINTASK=0 restores the prior on every length; a malformed value is
#         reported on stderr and the default holds.
#
# Arms (corpus: test/fixture; every task below is one the prior moves when it runs — F2/F4 prove that):
#   F1 [P] a 17-byte task is byte-identical to the prior off
#   F2 [G] the same task with RIPWIRE_FILE_PRIOR_MINTASK=0 differs from the prior off (the minimum, not the task, is the reason)
#   F3 [G] a 120-byte task (exactly the minimum) differs from the prior off: long tasks keep it
#   F4 [P] the same task cut to 119 bytes is byte-identical to the prior off, and differs from it with the minimum at 0
#   F5 [P] a malformed RIPWIRE_FILE_PRIOR_MINTASK is reported on stderr and answers as the default does
#   F6 [G] RIPWIRE_NO_FILE_PRIOR=1 on the 120-byte task still wins over the minimum (prior off)
#   X1 [G] determinism   X2 [G] xmllint well-formed (when xmllint exists)
#
# Usage:  bash test/filepriormincheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/filepriormincheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
unset RIPWIRE_FILE_PRIOR RIPWIRE_FILE_PRIOR_MINTASK RIPWIRE_NO_FILE_PRIOR
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
echo "filepriormincheck: BIN=$BIN"
FIX="$ROOT/test/fixture"

SHORT="geometry distance"
LONG_SRC="find the geometry distance between two points and explain why the distance helper returns the wrong value for vector inputs"
Q120="${LONG_SRC:0:120}"
Q119="${LONG_SRC:0:119}"
# Precondition: the cut lengths are what the arms say, and neither cut ends in a space (a trimmed task would blur the boundary).
if [ "${#Q120}" != 120 ] || [ "${#Q119}" != 119 ] || [ "${Q120: -1}" = " " ] || [ "${Q119: -1}" = " " ]; then
    no "precondition: the boundary tasks are not 120/119 bytes ending in a non-space (${#Q120}/${#Q119})"
fi

ans(){ local q="$1"; shift; env "$@" "$BIN" "$FIX" --for="$q" --format=candidates --top-k=40 --no-cache 2>/dev/null; }
off(){ ans "$1" RIPWIRE_NO_FILE_PRIOR=1; }

S_DEF="$( ans "$SHORT" )"; S_OFF="$( off "$SHORT" )"; S_ZERO="$( ans "$SHORT" RIPWIRE_FILE_PRIOR_MINTASK=0 )"
[ -n "$S_DEF" ] && [ "$S_DEF" = "$S_OFF" ] && ok "F1: a ${#SHORT}-byte task is byte-identical to the prior off" \
    || no "F1: a ${#SHORT}-byte task moved under the default minimum (or the answer was empty)"
[ -n "$S_ZERO" ] && [ "$S_ZERO" != "$S_OFF" ] && ok "F2: the same task with RIPWIRE_FILE_PRIOR_MINTASK=0 differs from the prior off" \
    || no "F2: with the minimum at 0 the short task did not move — F1 proves nothing on this corpus"

L_DEF="$( ans "$Q120" )"; L_OFF="$( off "$Q120" )"
[ -n "$L_DEF" ] && [ "$L_DEF" != "$L_OFF" ] && ok "F3: a 120-byte task keeps the prior (differs from the prior off)" \
    || no "F3: a 120-byte task answered as the prior off"

B_DEF="$( ans "$Q119" )"; B_OFF="$( off "$Q119" )"; B_ZERO="$( ans "$Q119" RIPWIRE_FILE_PRIOR_MINTASK=0 )"
[ -n "$B_DEF" ] && [ "$B_DEF" = "$B_OFF" ] && [ "$B_ZERO" != "$B_OFF" ] && ok "F4: the 119-byte cut is byte-identical to the prior off, and moves with the minimum at 0" \
    || no "F4: the 119-byte cut moved under the default minimum, or did not move with the minimum at 0"

BADERR="$( RIPWIRE_FILE_PRIOR_MINTASK=12x "$BIN" "$FIX" --for="$SHORT" --format=candidates --top-k=40 --no-cache 2>&1 >/dev/null )"
BAD="$( ans "$SHORT" RIPWIRE_FILE_PRIOR_MINTASK=12x )"
[ "$BAD" = "$S_DEF" ] && printf '%s' "$BADERR" | grep -q 'RIPWIRE_FILE_PRIOR_MINTASK' && ok "F5: a malformed minimum is reported on stderr and the default holds" \
    || no "F5: a malformed minimum was silent, or changed the answer"

N="$( ans "$Q120" RIPWIRE_NO_FILE_PRIOR=1 RIPWIRE_FILE_PRIOR_MINTASK=0 )"
[ "$N" = "$L_OFF" ] && ok "F6: RIPWIRE_NO_FILE_PRIOR=1 wins over the minimum" || no "F6: the minimum re-armed a prior that RIPWIRE_NO_FILE_PRIOR=1 turned off"

[ -n "$L_DEF" ] && [ "$( ans "$Q120" )" = "$L_DEF" ] && ok "X1: deterministic" || no "X1: two runs differ (or the answer was empty)"
if command -v xmllint >/dev/null 2>&1; then
    X="$( "$BIN" "$FIX" --for="$Q120" --no-cache 2>/dev/null )"
    if [ -n "$X" ] && printf '%s' "$X" | xmllint --noout - 2>/dev/null; then ok "X2: well-formed XML"; else no "X2: not well-formed (or empty)"; fi
fi

[ "$fail" = 0 ] && echo "filepriormincheck: ALL PASS" || echo "filepriormincheck: FAILURES"
exit "$fail"

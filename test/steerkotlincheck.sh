#!/usr/bin/env bash
# steerkotlincheck.sh — QD-TANGLE steering locals in Kotlin (#873): the steer walk reads a `var` as a slot and `a = …` / `a += …` /
# `a++` as its write, the four shapes test/tanglecheck.sh (s1)-(s4) holds for C++ plus one Kotlin one, written by
# `test/lib/tanglefixtures.py kotlin`.
#   (s1) STEER FAR: a flag set in a loop, then tested 12 statements later: steer="1" in --metrics. Kotlin wraps no statement node,
#        so the twelve bare assignments between them are the clock (a member of a `statements` list is one step).
#   (s2) STEER NEAR: tested in the next statement: no steer=.
#   (s3) CURSOR: a local advanced, then read 12 statements later only as a bound (`pos < limit`) and as an index (`xs[pos]`):
#        no steer= (`xs[i]` is an indexing_expression: its index is a position).
#   (s4) SCOPE: a counter rewritten inside a `run { … }` lambda that then closes; 12 statements later `for (a in 0..10)` names a
#        new `a` and the loop tests it: the lambda's `a` is out of scope, no steer=.
#   (s5) VAL: steerfar's flag declared `val` and never written: a val cannot be rewritten, no steer=.
#   (s6) COMMENTS: steerfar's flag tested 4 statements after its loop, with 12 comment lines and a `checked@` label between:
#        a comment and a label stand in a Kotlin `statements` list but are no step, no steer=.
# s3-s6 read their premise (over 50 lines) from the same --metrics row.
# Red on main (4ae6a2b7): s1 (Kotlin had no steer declaration shape, so no steer= at all).
# Usage: test/steerkotlincheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
export HOME="$TMP/home"; mkdir -p "$HOME"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "steerkotlincheck: BIN=$BIN"

R="$TMP/fx"; mkdir -p "$R"
python3 "$ROOT/test/lib/tanglefixtures.py" kotlin "$R" || { echo "fixture writer failed"; exit 2; }
M="$( "$BIN" "$R" --metrics --page-bytes=0 --no-cache 2>/dev/null )"; rcm=$?
[ "$rcm" = 0 ] || no "--metrics exit status $rcm"

attr(){ printf '%s' "$1" | grep -oE " $2=\"[^\"]*\"" | head -1 | sed -E "s/.*=\"([^\"]*)\"/\1/"; }
mrow(){ printf '%s' "$M" | tr '>' '\n' | grep "n=\"$1\"" | head -1; }

mf="$( mrow steerfar )"; mn="$( mrow steernear )"
if [ -z "$mf" ] || [ -z "$mn" ]; then no "(s) PREMISE: steerfar/steernear missing from --metrics"
else
    if [ "$( attr "$mf" steer )" = 1 ]; then ok "(s1) steerfar: steer=\"1\""; else no "(s1) steerfar: want steer=\"1\", got $mf"; fi
    if [ -z "$( attr "$mn" steer )" ]; then ok "(s2) steernear: no steer="; else no "(s2) steernear: want no steer=, got $mn"; fi
fi
near(){ local label="$1" sym="$2" why="$3" m; m="$( mrow "$sym" )"
    if [ -z "$m" ] || [ "$( attr "$m" loc )" -le 50 ]; then no "($label) PREMISE: $sym (over 50 lines) missing from --metrics, got '${m:-none}'"
    elif [ -z "$( attr "$m" steer )" ]; then ok "($label) $sym: no steer= ($why)"
    else no "($label) $sym: want no steer=, got $m"; fi; }
near s3 steercursor "bound + index reads"
near s4 steerscope "closed lambda's local"
near s5 steerval "a val is never rewritten"
near s6 steercomment "comments and a label are no step"

if [ "$fail" = 0 ]; then echo "steerkotlincheck: PASS"; else echo "steerkotlincheck: FAIL"; fi
exit "$fail"

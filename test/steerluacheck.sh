#!/usr/bin/env bash
# steerluacheck.sh — QD-TANGLE steering locals in Lua (#873): the steer walk reads a `local` as a slot and `a = …` as its write,
# the four shapes test/tanglecheck.sh (s1)-(s4) holds for C++ plus two Lua ones, written by `test/lib/tanglefixtures.py lua`.
#   (s1) STEER FAR: a flag set in a loop, then tested 12 statements later: steer="1" in --metrics.
#   (s2) STEER NEAR: tested in the next statement: no steer=.
#   (s3) CURSOR: a local advanced, then read 12 statements later only as a bound (`pos < limit`) and as an index (`xs[pos]`):
#        no steer= (`t[i]` is a subscript: its index is a position).
#   (s4) SCOPE: a counter rewritten inside a `do … end` block that then closes; 12 statements later a numeric for names a new `a`
#        and the loop tests it: the closed block's `a` is out of scope, no steer=.
#   (s5) ONE STEP PER LOCAL: six `local v = k` lines between the write and the test: six statements, too near, no steer=. Each
#        `local` wraps an assignment_statement, and counting both would put the test 12 statements away.
#   (s6) ELSEIF: steerfar's flag tested by an `elseif` arm 12 statements later: steer="1" (Lua's elseif_statement carries its own
#        condition).
#   (s7) BARE CALLS: twelve `print(k)` call statements between the write and the test: steer="1". Lua wraps no call in a statement
#        node, so a call is a step only through the row's statement clock (tanglelang.h stepParents: a member of a `block`).
#   (s8) COMMENTS: twelve comment lines there instead: a comment is no step, so no steer=.
#   (s9) ELSEIF LINKS: a six-arm if / elseif chain there instead, one assignment per arm: the if, its five elseif clauses and
#        the six assignments are twelve steps: steer="1". The block-member clock alone never counts an elseif clause (it is a
#        child of the if, not of a block), so the row's clock is the `_statement` rule PLUS block members.
# s3-s5 read their premise (over 50 lines) from the same --metrics row.
# Red on main (bac0afa49): s1 s6 (Lua had no steer declaration shape, so no steer= at all).
# Red before lane 1 (TANGLE-DISPATCH-DATA): s7 (the clock counted `_statement` kinds and six declarations, never a bare call).
# Red on fb159d2da (the block-member clock alone): s9 (an elseif clause stopped being a step, so steer= went away).
# Usage: test/steerluacheck.sh [BIN]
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
echo "steerluacheck: BIN=$BIN"

R="$TMP/fx"; mkdir -p "$R"
python3 "$ROOT/test/lib/tanglefixtures.py" lua "$R" || { echo "fixture writer failed"; exit 2; }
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
me="$( mrow steerelseif )"
if [ "$( attr "$me" steer )" = 1 ]; then ok "(s6) steerelseif: steer=\"1\""; else no "(s6) steerelseif: want steer=\"1\", got '${me:-none}'"; fi
near(){ local label="$1" sym="$2" why="$3" m; m="$( mrow "$sym" )"
    if [ -z "$m" ] || [ "$( attr "$m" loc )" -le 50 ]; then no "($label) PREMISE: $sym (over 50 lines) missing from --metrics, got '${m:-none}'"
    elif [ -z "$( attr "$m" steer )" ]; then ok "($label) $sym: no steer= ($why)"
    else no "($label) $sym: want no steer=, got $m"; fi; }
near s3 steercursor "bound + index reads"
near s4 steerscope "closed block's local"
near s5 steerlocals "six locals are six statements"
mc="$( mrow steercalls )"
if [ "$( attr "$mc" steer )" = 1 ]; then ok "(s7) steercalls: steer=\"1\" (twelve bare calls are twelve steps)"; else no "(s7) steercalls: want steer=\"1\", got '${mc:-none}'"; fi
near s8 steercomments "a comment is no step"
mg="$( mrow steerelseifgap )"
if [ "$( attr "$mg" steer )" = 1 ]; then ok "(s9) steerelseifgap: steer=\"1\" (an elseif link is a step)"; else no "(s9) steerelseifgap: want steer=\"1\", got '${mg:-none}'"; fi

if [ "$fail" = 0 ]; then echo "steerluacheck: PASS"; else echo "steerluacheck: FAIL"; fi
exit "$fail"

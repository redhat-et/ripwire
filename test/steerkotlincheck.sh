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
#   (s4b) SCOPE, NO FOR HEAD: (s4) with the closed lambda's `a` read by a plain `if (a == 5)`: out of scope, no steer=.
#   (s4c) SCOPE, INSIDE: the same read before the `run { … }` closes: steer="1" (s4b's control).
#   (s7) DESTRUCTURE: steerfar's flag, then `run { val (seen, n) = … }` holding the 12 statements and the test: the inner
#        `seen` hides the outer one, no steer=.
#   (s8) FOR PAIR: the same with `for ((seen, n) in …)`: no steer=.
#   (s9) NESTED: the same `run { }` with no new `seen`: the outer flag is read, steer="1" (s7's and s8's control).
#   (s10) MEMBER: a never-written outer `val seen`, then a local `class Holder { var seen = false; init { seen = true } }` and the
#        test 12 statements later: the member's slot closes with the class body, no steer=.
#   (s11) LAMBDA PARAM: steerfar's flag, then `listOf(false).forEach { seen -> … }` holding the 12 statements and the test: the
#        parameter hides the outer flag, no steer=. (s11b) the same with a destructured `{ (seen, n) -> … }`: no steer=.
#        (s11c) the same with an `item` parameter: the outer flag is read, steer="1" (their control).
#   (s12) CATCH: the same inside `catch (seen: Exception) { … }`: the catch parameter hides the outer flag, no steer=.
#   (s13) WHEN BINDING: the same inside the `else` arm of `when (val seen = …)`: the subject's binding hides the flag, no steer=.
#   (s14) WHEN SUBJECT: `when (val seen = xs.isEmpty())` 12 statements after the write: the binding's name is no read, no steer=.
#   (s15) DO-WHILE: `do { seen = false } while (seen)` 12 statements after the write: the condition is read after the body's
#        write, no steer=. (s15b) the same body writing `total` only: steer="1" (its control).
#   (s16) NAMED ARG: `if (accept(seen = false))`: an argument label is no read, no steer=. (s16b) `if (accept(seen))`: steer="1".
# s3-s16 read their premise (over 50 lines) from the same --metrics row; a row with no loc= is a premise FAIL.
# Red on main (4ae6a2b7): s1, s4c, s9 (Kotlin had no steer declaration shape, so no steer= at all). s7 and s8 were red
# while a destructured name made no slot.
# Usage: test/steerkotlincheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" steerkotlincheck   # a binary that cannot run fails every arm: stop before them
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
check(){ local label="$1" sym="$2" want="$3" why="$4" m loc; m="$( mrow "$sym" )"; loc="$( attr "$m" loc )"
    if [ -z "$m" ] || [ -z "$loc" ] || [ "$loc" -le 50 ]; then no "($label) PREMISE: $sym (over 50 lines) missing from --metrics, got '${m:-none}'"
    elif [ "$( attr "$m" steer )" = "$want" ]; then ok "($label) $sym: steer=\"$want\" ($why)"
    else no "($label) $sym: want steer=\"$want\", got $m"; fi; }
check s3 steercursor "" "bound + index reads"
check s4 steerscope "" "closed lambda's local"
check s4b steerscopeif "" "closed lambda's local, no for head"
check s4c steerscopein 1 "read before the lambda closes"
check s5 steerval "" "a val is never rewritten"
check s6 steercomment "" "comments and a label are no step"
check s7 steerdestructure "" "a destructured name hides the outer flag"
check s8 steerforpair "" "a destructured for head hides the outer flag"
check s9 steernested 1 "the outer flag read in a nested scope"
check s10 steermember "" "a local class's member closes with its body"
check s11 steerlambdaparam "" "a lambda parameter hides the outer flag"
check s11b steerlambdapair "" "a destructured lambda parameter hides the outer flag"
check s11c steerlambdaitem 1 "an unrelated lambda parameter leaves the outer flag visible"
check s12 steercatch "" "a catch parameter hides the outer flag"
check s13 steerwhenbind "" "a when subject's binding hides the outer flag"
check s14 steerwhensubject "" "a when subject's binding name is no read"
check s15 steerdowhile "" "a do-while condition is read after its body"
check s15b steerdowhilefar 1 "a do-while body that leaves the flag alone"
check s16 steernamedarg "" "a named argument's label is no read"
check s16b steerargread 1 "an argument value is a read"

if [ "$fail" = 0 ]; then echo "steerkotlincheck: PASS"; else echo "steerkotlincheck: FAIL"; fi
exit "$fail"

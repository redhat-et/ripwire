#!/usr/bin/env bash
# steerdartcheck.sh — QD-TANGLE steering locals in Dart (#873): the steer walk reads a `var` or a written primitive local as a
# slot and `a = …` / `a += …` / `++a` as its write, the four shapes test/tanglecheck.sh (s1)-(s4) holds for C++, plus the Dart ones
# below, written by `test/lib/tanglefixtures.py dart`. Dart wraps each assignment target in an assignable_expression and puts a
# call's parts side by side (`accept` then a selector holding its arguments).
#   (s1) STEER FAR: a flag set in a loop, then tested 12 statements later: steer="1" in --metrics.
#   (s2) STEER NEAR: tested in the next statement: no steer=.
#   (s3) CURSOR: a local advanced, then read 12 statements later only as a bound (`pos < limit`, a relational_expression) and
#        as an index (`xs[pos]`, an index selector): no steer=.
#   (s4) SCOPE: a counter rewritten inside a bare `{ … }` block that then closes; 12 statements later `for (var a = 0; …)` names
#        a new `a` and the loop tests it: the closed block's `a` is out of scope, no steer=. (s4c) the same read before the
#        block closes: steer="1" (s4's control). (s4b) a plain `if (a == 5)` 12 statements after it closed: no steer=.
#   (s5) FINAL: the flag declared `final` and never written: no steer=. (s5b) TYPED: `bool seen = false`: a written bool is
#        primitive, steer="1". (s5c) NULLABLE: `bool? seen`: not primitive, no steer=.
#   (s6) COMMENTS: the flag tested 4 statements after its loop, with 12 comment lines and a `checked:` label between: a comment
#        is no step and a labelled statement is one step, no steer=.
#   (s7) PATTERN: the flag, then `{ var (seen, n) = … }` holding the 12 statements and the test: the pattern's `seen` hides the
#        outer one, no steer=. (s8) FOR-IN: the same with `for (final seen in [false])`: no steer=. (s9) NESTED: the same `{ }`
#        with no new `seen`: the outer flag is read, steer="1" (s7's and s8's control).
#   (s10) CLOSURE PARAM: the flag, then `[false].forEach((seen) { … })` holding the 12 statements and the test: the parameter
#        hides the outer flag, no steer=. (s10c) the same with an `item` parameter: steer="1" (its control).
#   (s11) LOCAL FUNCTION: the same inside `int inner(bool seen) { … }`: no steer=.
#   (s12) CATCH: the same inside `catch (seen) { … }`: the catch parameter hides the outer flag in its block, no steer=.
#   (s13) NAMED ARG: `if (accept(seen: false))`: an argument label is no read, no steer=. (s13b) `if (accept(seen))`: steer="1".
#   (s14) SWITCH: `switch (seen) { … }`: the switch subject is read, steer="1".
#   (s15) PREFIX STEP: a counter advanced by `++hits` in a loop and tested 12 statements later: steer="1".
#   (s16) MEMBER NAME: a rewritten local `isEmpty`, then `if (xs.isEmpty)`: the member name is no read, no steer=.
#        (s16b) `if (isEmpty.hashCode == 1)`: the member's object is read, steer="1".
#   (s17) MEMBER INIT: `var seen = ''.codeUnits`: a literal and then a selector is no primitive, no steer=; (s17b) the same as a
#        second name. (s17c) `var k = 0, seen /* flag */ = false`: a comment before the value changes nothing, steer="1".
#   (s18) FOR HEAD: `for (var i = 0; …)` tested 12 statements into its body: an induction variable, no steer=.
#   (s19) DEEP PATTERN: ten nested list patterns around `seen`: no steer=. (s20) FOR-IN PATTERN: `for (final (seen, n) in …)`: no steer=.
#   (s21) OPTIONAL PARAM: `int inner([bool seen = false])`: no steer=. (s21b) FUNCTION PARAM: `int inner(bool seen(int q))`: no
#        steer=. (s21c) `int inner(bool item(int seen))`: that `seen` names nothing in the body, steer="1".
#   (s22) CATCH NOTE: a comment between `catch (seen)` and its block: no steer=.
#   (s23) NAMED VALUE: `if (accept(value: seen.hashCode))`: the value's object is read, steer="1".
# s3-s23 read their premise (over 50 lines) from the same --metrics row; a row with no loc= is a premise FAIL.
# Red on main (8b38ad7c): s1, s4c, s5b, s9, s10c, s13b, s14, s15, s16b (Dart had no steer declaration shape, so no steer= at all).
# Usage: test/steerdartcheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" steerdartcheck   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
export HOME="$TMP/home"; mkdir -p "$HOME"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "steerdartcheck: BIN=$BIN"

R="$TMP/fx"; mkdir -p "$R"
python3 "$ROOT/test/lib/tanglefixtures.py" dart "$R" || { echo "fixture writer failed"; exit 2; }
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
check s4 steerscope "" "closed block's local"
check s4b steerscopeif "" "closed block's local, read by name"
check s4c steerscopein 1 "read before the block closes"
check s5 steerfinal "" "a final is never rewritten"
check s5b steertyped 1 "a written bool is primitive"
check s5c steernullable "" "a nullable bool is not primitive"
check s6 steercomment "" "comments and a label are no step"
check s7 steerdestructure "" "a pattern's name hides the outer flag"
check s8 steerforin "" "a for-in name hides the outer flag"
check s9 steernested 1 "the outer flag read in a nested block"
check s10 steerclosureparam "" "a closure parameter hides the outer flag"
check s10c steerclosureitem 1 "an unrelated closure parameter leaves the outer flag visible"
check s11 steerlocalfn "" "a local function's parameter hides the outer flag"
check s12 steercatch "" "a catch parameter hides the outer flag"
check s13 steernamedarg "" "an argument label is no read"
check s13b steerargread 1 "an argument value is a read"
check s14 steerswitch 1 "a switch subject is read"
check s15 steerprefix 1 "++hits is a write"
check s16 steermembername "" "a member name is no read"
check s16b steermemberobject 1 "a member's object is a read"
check s17 steermember "" "a literal's member is no primitive"
check s17b steermembers "" "the same as a second name"
check s17c steerinitcomment 1 "a comment before the value"
check s18 steerforhead "" "an induction variable"
check s19 steerdeeppattern "" "a deeply nested pattern's name"
check s20 steerforpattern "" "a for-in pattern's name"
check s21 steeroptional "" "an optional parameter hides the outer flag"
check s21b steerfnparam "" "a function-typed parameter hides the outer flag"
check s21c steerfnparamitem 1 "a function type's parameter names nothing"
check s22 steercatchnote "" "a comment before the catch block"
check s23 steernamedvalue 1 "a named argument's object is a read"

if [ "$fail" = 0 ]; then echo "steerdartcheck: PASS"; else echo "steerdartcheck: FAIL"; fi
exit "$fail"

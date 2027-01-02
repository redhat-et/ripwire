#!/usr/bin/env bash
# Swift steering locals (#873). The grammar puts bare assignments directly under statements.
# Test both sides of scope, argument and distance boundaries on the same long-function shape.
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
echo "steerswiftcheck: BIN=$BIN"

R="$TMP/fx"; mkdir -p "$R"
python3 "$ROOT/test/lib/tanglefixtures.py" swift "$R" || { echo "fixture writer failed"; exit 2; }
M="$( "$BIN" "$R" --metrics --page-bytes=0 --no-cache 2>/dev/null )"; rcm=$?
[ "$rcm" = 0 ] || no "--metrics exit status $rcm"

attr(){ printf '%s' "$1" | grep -oE " $2=\"[^\"]*\"" | head -1 | sed -E "s/.*=\"([^\"]*)\"/\1/"; }
mrow(){ printf '%s' "$M" | tr '>' '\n' | grep "n=\"$1\"" | head -1; }

check(){ local label="$1" sym="$2" want="$3" why="$4" m loc; m="$( mrow "$sym" )"; loc="$( attr "$m" loc )"
    if [ -z "$m" ] || [ -z "$loc" ] || [ "$loc" -le 50 ]; then no "($label) PREMISE: $sym (over 50 lines) missing from --metrics, got '${m:-none}'"
    elif [ "$( attr "$m" steer )" = "$want" ]; then ok "($label) $sym: steer=\"$want\" ($why)"
    else no "($label) $sym: want steer=\"$want\", got $m"; fi; }
check s1 steerfar 1 "flag tested after twelve statements"
check s2 steernear "" "flag tested immediately"
check s3 steercursor "" "bound and index"
check s3b steerindex "" "index alone"
check s4 steerscope "" "inner flag is out of scope"
check s4b steerscopein 1 "same flag tested inside the block"
check s5 steerlet "" "let shadows the outer flag"
check s6 steerfor "" "loop binding shadows the outer flag"
check s6b steerparam "" "closure parameter shadows the outer flag"
check s6c steerafter 1 "the outer flag is visible again after the closure"
check s7 steercomment "" "comments do not advance the clock"
check s8 steertyped 1 "explicit Bool type"
check s9 steercount 1 "compound assignment"
check s10 steerlabel "" "argument label is not a read"
check s10b steerarg 1 "argument value is a read"
check s11 steeriflet "" "if let shadows the outer flag"
check s11b steerwhilelet "" "while let shadows the outer flag"
check s11c steerifafter 1 "the outer flag is visible again after the if"
check s11d steerifelse 1 "an if let name is not in scope in the else"
check s11e steeriffirst 1 "a clause before the binding reads the outer flag"
check s12 steerguard "" "guard let shadows the outer flag for the rest of its block"
check s12b steerguardafter 1 "the outer flag is visible again after that block"
check s13 steercapture "" "closure capture shadows the outer flag"
check s13b steercaptureafter 1 "the outer flag is visible again after the closure"
# CodeRabbit on #1120: red before the fix on s14, s14b, s15, s16, s17, s17b, s18, s18b, s18c.
check s14 steercatch "" "catch let shadows the outer flag in its handler"
check s14b steercatchas "" "catch let … as shadows the outer flag in its handler"
check s14c steercatchafter 1 "the outer flag is visible again after the handler"
check s15 steerguardelse 1 "a guard name is not in scope in its own else body"
check s16 steerfuncparam "" "a nested function's parameter shadows the outer flag"
check s16b steerfunclabel 1 "an external label alone is no parameter name"
check s16c steerfuncafter 1 "the outer flag is visible again after the nested function"
check s17 steertuple "" "a tuple let shadows the outer flag"
check s17b steerfortuple "" "a tuple loop binding shadows the outer flag"
check s17c steertupleafter 1 "the outer flag is visible again after the block"
check s18 steerswitch 1 "a switch subject is a read"
check s18b steerclause 1 "a second if clause is a read"
check s18c steerwhileclause 1 "a second while clause is a read"
check s18d steerclausebound "" "a clause after an if let reads the bound name"
check s18e steerclausetuple "" "a clause after an if case let tuple reads the bound name"
# The #873 follow-up: red before the fix on s19, s19c, s19d, s20, s20d, s21, s21b, s21c, s21d.
check s19 steerguardread 1 "a guard condition is a read"
check s19b steerguardnear "" "a guard right after the write"
check s19c steerguardsecond 1 "a second guard clause is a read"
check s19d steerguardfirst 1 "a guard clause before the binding reads the outer flag"
check s19e steerguardbound "" "a guard clause after the binding reads the bound name"
check s20 steerrepeat 1 "a repeat-while condition is a read"
check s20b steerrepeatnear "" "a repeat-while right after the write"
check s20c steerrepeatwrite "" "the body rewrites the flag just before the condition"
check s20d steerrepeatlocal 1 "a name declared in the body is not in scope in the condition"
check s21 steerarm "" "case let .some(seen) shadows the outer flag in its arm"
check s21b steerarminner "" "case .some(let seen) shadows the outer flag in its arm"
check s21c steerarmoptional "" "case let seen? shadows the outer flag in its arm"
check s21d steerarmtuple "" "a tuple arm shadows the outer flag"
check s21e steerarmafter 1 "the outer flag is visible again after the switch"
check s21f steerarmother 1 "the name is not in scope in another arm"
check s21g steerarmplain 1 "an arm that binds nothing hides nothing"
check s21h steerarmvalue 1 "a name without let is compared, not bound"
# A clause's own value is read before its name binds: red before the fix on s22, s22b, s22c.
check s22 steerinitguard 1 "guard let seen = Optional(seen) reads the outer flag"
check s22b steerinitif 1 "if let seen = Optional(seen) reads the outer flag"
check s22b2 steerinitwhile 1 "while let seen = Optional(seen) reads the outer flag"
check s22c steerinittuple 1 "if case let (seen, n) = (seen, 1) reads the outer flag"
check s22d steerinitnext "" "a later clause's value reads the bound name"
# #1182: red before the fix on s23, s23b, s23c, s23d, s23e, s23f, s23h.
check s23 steerafterless 1 "a flag after an order comparison and && is a read"
check s23b steerafterlesswhile 1 "the same in a while condition"
check s23c steerafterlessrepeat 1 "the same in a repeat-while condition"
check s23d steerafterlessor 1 "a flag after an order comparison and || is a read"
check s23e steerafterlesschain 1 "a flag after two comparisons and another flag is a read"
check s23f steerafterlessdefault 1 "a flag after a comparison with a ?? bound is a read"
check s23g steerbeforeless 1 "the same flag before the comparison"
check s23h steerafterlessguard 1 "the same in a guard condition"
check s24 steerboundleft "" "the left operand of a comparison before && stays a bound"
check s24b steerboundright "" "the right operand of a comparison before && stays a bound"
check s24c steerboundlater "" "a bound in a later comparison stays a bound"
if [ "$fail" = 0 ]; then echo "steerswiftcheck: PASS"; else echo "steerswiftcheck: FAIL"; fi
exit "$fail"

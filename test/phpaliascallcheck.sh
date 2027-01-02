#!/usr/bin/env bash
# phpaliascallcheck.sh — PHP-USE-ALIAS-CALL (#552): a static call through a `use A\B as C;` class alias reaches A\B's
# method, the PHP twin of pyaliascallcheck.sh (CONTRIBUTING family 2, slice 2b row "PHP `use ... as`").
#
# Before #552 the rename never reached the call resolver: every call below was declined between the two `build` methods
# (declined_calls=1, cands=2), although --deps already named the real class as the file's Include target.
#
# Fixture test/phpaliascallfix (src/Lib/Real.php and src/Other/Decoy.php each define a static build();
# src/Lib/funcs.php and src/Other/funcs.php each define a free helper()):
#   POSITIVE (target src/Lib/Real.php:1 build, a proven edge: no via= hedge, no Decoy row, no declined site)
#     use_alias.php     use Lib\Real as R;      R::build()          the defect's own shape
#     use_samename.php  use Lib\Real as Decoy;  Decoy::build()      the alias spells another namespace's class
#     use_group.php     use Lib\{Real as Q};    Q::build()          the group form: the prefix sits in a sibling namespace_name
#   NEAR MISSES (must never reach either build through an alias)
#     use_missing.php   use Lib\Absent as M;    M::build()          the aliased class is not in the tree
#     use_function.php  use function Lib\helper as h; h()           a function alias is a different resolver question: no edge
#     use_braced.php    namespace App { use Lib\Real as BR; BR::build() }   KNOWN GAP: a `use` inside a braced namespace is not read,
#                       by --deps or here (kImportContainersByLang lists no PHP container)
#   FLOOR
#     use_plain.php     use Lib\Real;  Real::build()                never Other\Decoy (declined on main; may gain Real)
#   WRITTEN AT RUN TIME (section 5): a class outside the tree, a class without the method, an inherited and a trait's method, an alias
#     two `namespace` parts write differently, an enum, a mixed group, `use const`, and the global-class known gap (slice 6a)
#   UNCHANGED
#     --deps: the alias files keep the real class as their Include target (Lib\Real)
#
# Usage: bash test/phpaliascallcheck.sh [BIN]     (default build/ripwire; exits non-zero on any failure)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/phpaliascallfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
show(){ { perl -0pe 's/<!--.*?-->//gs' "$1"; echo; } | grep -v '^[[:space:]]*$' | sed 's/^/        | /'; }

[ -x "$BIN" ] || { echo "FAIL: no binary at $BIN"; exit 1; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" phpaliascallcheck   # a binary that cannot run fails every arm: stop before them
echo "phpaliascallcheck: $( "$BIN" --version 2>/dev/null )"

# the query's own exit status is every arm's premise: a selector that is no longer indexed answers nonzero, and a
# near-miss arm that only looks for a forbidden path would pass on that
callees(){ ( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callees="$1" --legend=compact ) 2>/dev/null >"$TMP/$1"; local rc=$?
           [ "$rc" -eq 0 ] || { no "$1: the --callees query failed (rc=$rc), so its arm below proves nothing"; return 1; }
           grep -q "<callees [^>]*of=\"$1\" defs=\"1\"" "$TMP/$1" || { no "$1: not one indexed definition, so its arm proves nothing"; return 1; }; return 0; }

# ── 0. presence: every fixture file parses (a file that fails to parse would pass the near misses inert) ──
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --skipped --legend=compact ) >"$TMP/skipped" 2>/dev/null
perl -0pe 's/<!--.*?-->//gs' "$TMP/skipped" >"$TMP/skipped.body"
if ! grep -q 'degraded_parse="0"' "$TMP/skipped.body" || ! grep -q 'indexed="11"' "$TMP/skipped.body" || grep -q '<f \|<h ' "$TMP/skipped.body"; then
    no "a fixture file was skipped or degraded"; show "$TMP/skipped" | head -5
else ok "every fixture file indexed with no parse degrade"; fi

# ── 1. positive arms: the alias binds Lib\Real::build only ──
for c in viaAlias viaSameName viaGroup; do
    callees "$c" || continue
    row=$( grep -o '<s [^>]*n="build" p="src/Lib/Real.php:1"[^>]*/>' "$TMP/$c" )
    if [ -n "$row" ] && ! printf '%s' "$row" | grep -q 'via=' && ! grep -q 'p="src/Other/' "$TMP/$c" && ! grep -q '<dc ' "$TMP/$c"; then
        ok "$c binds src/Lib/Real.php:1 build as a proven edge, no Decoy row, no declined site"
    else no "$c: expected src/Lib/Real.php:1 build (proven, no via=), no Decoy row and no declined site"; show "$TMP/$c"; fi
done
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callers=src/Lib/Real.php:build --legend=compact ) >"$TMP/callers" 2>/dev/null
if grep -q '<s [^>]*n="viaAlias"' "$TMP/callers" && grep -q '<s [^>]*n="viaSameName"' "$TMP/callers" && grep -q '<s [^>]*n="viaGroup"' "$TMP/callers"; then
    ok "--callers=src/Lib/Real.php:build names every aliased caller"
else no "--callers=src/Lib/Real.php:build misses an aliased caller"; show "$TMP/callers"; fi
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callers=src/Other/Decoy.php:build --legend=compact ) >"$TMP/decoy" 2>/dev/null
if grep -q '<s [^>]*n="via[A-Z][A-Za-z]*"' "$TMP/decoy"; then no "--callers=src/Other/Decoy.php:build lists an aliased caller"; show "$TMP/decoy"
else ok "--callers=src/Other/Decoy.php:build lists no aliased caller"; fi

# ── 2. near misses: no build or helper reached through the alias ──
for c in viaMissing viaFunction viaBraced; do
    callees "$c" || continue
    if grep -q '<s [^>]*p="src/' "$TMP/$c"; then no "$c: bound through an alias it must not read"; show "$TMP/$c"
    else ok "$c: no edge into src/"; fi
done

# ── 3. floor: a plain use never reaches the other namespace's class ──
callees viaPlain && if grep -q '<s [^>]*p="src/Other/' "$TMP/viaPlain"; then no "viaPlain: bound Other\\Decoy"; show "$TMP/viaPlain"
else ok "viaPlain: never Other\\Decoy"; fi

# ── 4. unchanged: the Include target is the real class, not the alias ──
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --deps --limit=1000 ) >"$TMP/deps" 2>/dev/null
for f in use_alias.php use_samename.php; do
    if perl -0pe 's/<!--.*?-->//gs' "$TMP/deps" | tr '>' '\n' | grep -A1 "^<f p=\"$f\"" | grep -qF '<inc t="Lib\Real"/'; then ok "--deps: $f includes Lib\\Real"
    else no "--deps: $f does not include Lib\\Real"; show "$TMP/deps"; fi
done

# ── 5. the import names one class: which answers follow, and which do not ──
# One tree per arm, since each needs a different set of classes named `build`'s owner. put DIR FILE <<text ; reach DIR FN = the
# rows FN calls ("file:line ..."), or `none`; a query that fails or finds no FN answers `query-failed`, which no arm expects.
put(){ mkdir -p "$( dirname "$TMP/$1/$2" )"; cat >"$TMP/$1/$2"; }
reach(){ "$BIN" "$TMP/$1" --no-cache --callees="$2" --legend=compact >"$TMP/r" 2>/dev/null || { echo query-failed; return; }
         grep -q "<callees [^>]*of=\"$2\" defs=\"1\"" "$TMP/r" || { echo query-failed; return; }
         { perl -0pe 's/<!--.*?-->//gs' "$TMP/r" | grep -o '<s [^>]*/>' | grep -o ' p="[^"]*"' | sed 's/^ p="//; s/"$//' | sort | tr '\n' ' ' | sed 's/ $//' | grep . ; } || echo none; }
want(){ local got; got=$( reach "$1" "$2" ); if [ "$got" = "$3" ]; then ok "$2: $4"; else no "$2: $4 (want: $3, got: $got)"; show "$TMP/r"; fi; }
klass(){ printf '<?php\nnamespace %s;\nclass %s { public static function %s() { return 1; } }\n' "$2" "$3" "$4" | put "$1" "$2/$3.php"; }

# 5a. a class outside the tree is not the namesake beside it; `Third` is never the answer to `Lib`
klass out Lib Real build; klass out Third Real build
put out use.php <<'EOF'
<?php
use Vendor\Pkg\Real as V;
use Lib\Real as L;
function viaVendor() { return V::build(); }
function viaLib() { return L::build(); }
EOF
want out viaVendor none 'a class outside the tree reaches no namesake'
want out viaLib Lib/Real.php:3 'Lib\Real, never Third\Real'

# 5b. one other `build` in the tree: the only candidate is still not the class the import names
klass one Other Decoy build
printf '<?php\nnamespace Lib;\nclass Real { public static function other() { return 1; } }\n' | put one Lib/Real.php
put one use.php <<'EOF'
<?php
use Vendor\Pkg\Real as V;
use Lib\Real as L;
function viaVendor() { return V::build(); }
function viaNoMethod() { return L::build(); }
function viaOther() { return L::other(); }
EOF
want one viaVendor none 'a class outside the tree does not bind the one `build` there is'
want one viaNoMethod none 'a class without the method does not bind the one `build` there is'
want one viaOther Lib/Real.php:3 'the method it does have still binds'

# 5b2. the class sits in a file that does not parse whole (its `namespace` has no closing brace), so no namespace is known for it:
#      the call answers as the name alone does, it is not refused
klass brk Other Decoy make
printf '<?php\nnamespace Lib {\n  class Real { public static function build() { return 1; } }\n' | put brk Lib/Real.php
printf '<?php\nuse Lib\\Real as R;\nfunction viaBroken() { return R::build(); }\n' | put brk use.php
want brk viaBroken Lib/Real.php:3 'a class whose file does not parse whole keeps the answer by name'
klass brk2 Other Decoy make; klass brk2 Lib Real other
printf '<?php\nnamespace Third {\n  class Loose { public static function build() { return 1; } }\n' | put brk2 Third/Loose.php
printf '<?php\nuse Lib\\Real as R;\nfunction viaWhole() { return R::build(); }\n' | put brk2 use.php
want brk2 viaWhole none 'a class of another name in such a file is still not the one the import names'

# 5b3. PHP reads class and namespace names without case; two classes that differ only in case leave the alias undecided
klass cas Lib Real build; klass cas Other Decoy build
printf '<?php\nuse lib\\real as R;\nfunction viaCase() { return R::build(); }\n' | put cas use.php
want cas viaCase Lib/Real.php:3 '`use lib\real as R` names Lib\Real'
klass cas2 Lib Real build; klass cas2 Lib2 Decoy build
printf '<?php\nnamespace LIB;\nclass REAL { public static function build() { return 1; } }\n' | put cas2 Upper/Real.php
printf '<?php\nuse lib\\real as R;\nfunction viaTwoCases() { return R::build(); }\n' | put cas2 use.php
want cas2 viaTwoCases none 'Lib\Real and LIB\REAL: declined'

# 5b4. what is no static method of the class: a function nested in a function of its name, and a constant of it
klass fun Other Decoy build
printf '<?php\nnamespace Lib;\nfunction Real() { function build() { return 1; } }\n' | put fun Lib/Real.php
printf '<?php\nuse Lib\\Real as R;\nfunction viaNested() { return R::build(); }\n' | put fun use.php
want fun viaNested none 'a function named Real is not the class'
klass con Other Decoy build
printf '<?php\nnamespace Lib;\nclass Real { const build = 1; }\n' | put con Lib/Real.php
printf '<?php\nuse Lib\\Real as R;\nfunction viaConstant() { return R::build(); }\n' | put con use.php
want con viaConstant none 'a constant named build is never the target'

# 5c. a method the class takes from elsewhere: no edge to the decoy, and none to the right one yet (KNOWN GAP: the alias pin reads the
#     class's own methods; an inherited or a trait's method stays declined as before)
klass inh Other Decoy build; klass inh Lib Base build
printf '<?php\nnamespace Lib;\nclass Real extends Base { }\n' | put inh Lib/Real.php
printf '<?php\nnamespace Lib;\ntrait Makes { public static function make() { return 1; } }\nclass Mixed { use Makes; }\n' | put inh Lib/Mixed.php
klass inh Other Maker make; klass inh Other Builder where
printf '<?php\nnamespace Lib;\nclass Facade { public static function __callStatic($name, $args) { return (new \\Other\\Builder)->$name(...$args); } }\n' | put inh Lib/Facade.php
put inh use.php <<'EOF'
<?php
use Lib\Real as R;
use Lib\Mixed as M;
use Lib\Facade as F;
function viaInherited() { return R::build(); }
function viaTrait() { return M::make(); }
function viaForwarded() { return F::where(); }
EOF
want inh viaForwarded Other/Builder.php:3 'a name `__callStatic` may forward stays as the name alone answers it'
want inh viaInherited none 'KNOWN GAP: an inherited method stays declined, never Other\Decoy'
want inh viaTrait none "KNOWN GAP: a trait's method stays declined, never Other\\Maker"
klass prx Other Finder find
printf '<?php\nnamespace Lib;\ntrait Forwards { public static function __callStatic($name, $args) { return (new \\Other\\Finder)->$name(...$args); } }\nclass Proxy { use Forwards; }\n' | put prx Lib/Proxy.php
printf '<?php\nuse Lib\\Proxy as P;\nfunction viaProxy() { return P::find(); }\n' | put prx use.php
want prx viaProxy Other/Finder.php:3 "a name a trait's \`__callStatic\` may forward stays as the name alone answers it"

# 5d. an alias is in force in the `namespace` part that writes it
klass two Lib Real build; klass two Other Decoy build
put two use.php <<'EOF'
<?php
namespace One;
use Lib\Real as R;
function inOne() { return R::build(); }
namespace Two;
function inTwo() { return R::build(); }
EOF
put two both.php <<'EOF'
<?php
namespace Three;
use Lib\Real as S;
function inThree() { return S::build(); }
namespace Four;
use Other\Decoy as S;
function inFour() { return S::build(); }
EOF
want two inOne Lib/Real.php:3 'the alias binds in its own namespace part'
want two inTwo none 'the next namespace part has no such alias'
want two inThree none 'KNOWN GAP: one alias, two targets in a file: declined'
want two inFour none 'KNOWN GAP: one alias, two targets in a file: declined, the other part'

# 5e. an enum's static method, a mixed group, a `use const` alias, a leading backslash, and a class declared in braces
klass mix Other Decoy build; klass mix Lib Real build
printf '<?php\nnamespace Lib;\nenum Suit { case Hearts; public static function build() { return 1; } }\n' | put mix Lib/Suit.php
printf '<?php\nnamespace Lib\\Sub {\n    class Deep { public static function build() { return 1; } }\n}\nnamespace {\n    class Deep { public static function build() { return 2; } }\n}\n' | put mix Lib/Deep.php
put mix use.php <<'EOF'
<?php
use Lib\Suit as S;
use Lib\{function helper as h, const LIMIT as K, Real as G, Sub\Deep as D};
use const Lib\Real as C;
use \Lib\Real as B;
function viaEnum() { return S::build(); }
function viaMixedGroup() { return G::build(); }
function viaDeep() { return D::build(); }
function viaFunctionName() { return h::build(); }
function viaConst() { return C::build(); }
function viaBackslash() { return B::build(); }
EOF
want mix viaEnum Lib/Suit.php:3 "an enum's static method"
want mix viaMixedGroup Lib/Real.php:3 'the class of a mixed group'
want mix viaDeep Lib/Deep.php:3 'a path below the group prefix, declared in a braced namespace; not the global Deep'
want mix viaFunctionName none 'a function alias names no class'
want mix viaConst none 'a const alias names no class'
want mix viaBackslash Lib/Real.php:3 'the leading backslash is dropped'

# 5f. calls through an instance or a written path read no alias, and the global-namespace class still takes them (KNOWN GAP, slice 6a)
klass zed Lib Real build
printf '<?php\nclass Zed { public static function build() { return 1; } }\n' | put zed zed.php
put zed use.php <<'EOF'
<?php
use Lib\Real as R;
use Lib\Real;
function viaAlias() { return R::build(); }
function viaPlain() { return Real::build(); }
function viaPath() { return \Lib\Real::build(); }
function viaUnknown() { return Nope::build(); }
EOF
want zed viaAlias Lib/Real.php:3 'the alias beats the global class'
want zed viaPlain zed.php:2 'KNOWN GAP (slice 6a): a plain `use` still binds the global class'
want zed viaPath zed.php:2 'KNOWN GAP (slice 6a): a written path still binds the global class'
want zed viaUnknown zed.php:2 'KNOWN GAP (slice 6a): an unknown class still binds the global class'
klass inst Lib Real build; klass inst Other Decoy build
put inst use.php <<'EOF'
<?php
use Lib\Real as R;
function viaInstance($R) { return $R->build(); }
function viaVariable($R) { return $R::build(); }
EOF
want inst viaInstance none '$R->build() reads no alias'
want inst viaVariable none '$R::build() reads no alias'

# ── 6. hygiene: determinism and warm == cold (every run's status is read: two failed runs are "equal") ──
rc=0
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callers=build ) >"$TMP/d1" 2>/dev/null || rc=1
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callers=build ) >"$TMP/d2" 2>/dev/null || rc=1
if [ "$rc" -eq 0 ] && [ -s "$TMP/d1" ] && cmp -s "$TMP/d1" "$TMP/d2"; then ok "deterministic"; else no "non-deterministic (or a run failed / answered nothing)"; fi
rc=0
( cd "$FIX" || exit 1; "$BIN" "$FIX" --cache="$TMP/c.bin" --callers=build ) >"$TMP/cold" 2>/dev/null || rc=1
( cd "$FIX" || exit 1; "$BIN" "$FIX" --cache="$TMP/c.bin" --callers=build ) >"$TMP/warm" 2>/dev/null || rc=1
if [ "$rc" -eq 0 ] && [ -s "$TMP/cold" ] && cmp -s "$TMP/cold" "$TMP/warm" && cmp -s "$TMP/cold" "$TMP/d1"; then ok "warm == cold == --no-cache"; else no "cache changes the answer (or a run failed / answered nothing)"; fi

[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }

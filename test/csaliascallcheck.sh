#!/usr/bin/env bash
# csaliascallcheck.sh — CS-USING-ALIAS-CALL (#488): a static call through a `using R = Lib.Real;` alias reaches Lib.Real's
# method, and the file's Include target is the aliased name, not the alias (CONTRIBUTING family 2, slice 2b).
#
# Before it the alias was dropped: R.Build() listed both Build methods by name (via="name"), --deps named the alias itself
# (<inc t="R"/>), and an alias spelled like another class of the tree (`using Decoy = Lib.Real;`) bound THAT class's method as a
# PROVEN edge.
#
# Fixture test/csaliascallfix (Types.cs: Lib.Real.Build on line 1, Other.Decoy.Build on line 2; Shapes.cs: five types, four Make methods):
#   POSITIVE (the aliased class's method alone, a proven edge)
#     Alias.cs     using R = Lib.Real;          R.Build()        the defect's own shape
#     SameName.cs  using Decoy = Lib.Real;      Decoy.Build()    the alias spells Other.Decoy: it used to bind Types.cs:2 proven
#     Nested.cs    using I = Lib.Outer.Inner;   I.Make()         a nested class, called from inside `namespace App`
#     Parts.cs     namespace One { using R = Lib.Real; ... }     R.Build() in One
#   INCLUDE TARGET (the maintainer's 2026-11-05 note on #488): the aliased name; a refused alias keeps its own name
#     Alias.cs, SameName.cs -> Lib.Real;  Missing.cs -> Lib.Absent;  Nested.cs -> Lib.Outer.Inner;  Global.cs -> G
#   NO EDGE (the alias says which class it is, and that class has no such method)
#     Missing.cs   using M = Lib.Absent;        M.Build()        not in the tree
#     None.cs      using D = Other.Decoy;       D.Make()         in the tree, no Make and no base to take one from
#   UNCHANGED (the exact rows the binary gave before; the #488 design refuses global aliases and `using static` must not move)
#     Global.cs    global using G = Lib.Real;   G.Build()        both Build rows, via="name"
#     Static.cs    using static Lib.Real;       Build()          both Build rows, via="name"
#     Plain.cs     using Lib;                   Real.Build()     Types.cs:1 proven
#     Inherit.cs   using C = Lib.Child;         C.Make()         Child takes Make from its base: every Make, via="name"
#     Parts.cs     R.Build() in namespace Two, where One's alias is not in force
#     Hidden.cs    using I = Lib.Outer.Inner;   I.Make()         where a field, a parameter or a nearer class is named I
#   SMALL TREES (section 4c)
#     a field named like the alias hides it in its class, in the other parts of it and in the classes that inherit it, and
#     not in another namespace's class of the same name
#     a `using` inside `namespace App`: `Lib.Real` is App.Lib.Real when the tree declares App.Lib, else Lib.Real
#
# Usage: bash test/csaliascallcheck.sh [BIN]     (default build/ripwire; exits non-zero on any failure)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/csaliascallfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
show(){ { perl -0pe 's/<!--.*?-->//gs' "$1"; echo; } | grep -v '^[[:space:]]*$' | sed 's/^/        | /'; }
rows(){ perl -0pe 's/<!--.*?-->//gs' "$1" | grep -o '<s [^>]*/>' | sort | paste -sd' ' -; }

[ -x "$BIN" ] || { echo "FAIL: no binary at $BIN"; exit 1; }
echo "csaliascallcheck: $( "$BIN" --version 2>/dev/null )"

# the query's own exit status is every arm's premise: a selector that is no longer indexed answers nonzero, and a
# near-miss arm that only looks for a forbidden path would pass on that
callees(){ ( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callees="$1" --legend=compact ) 2>/dev/null >"$TMP/$1"; local rc=$?
           [ "$rc" -eq 0 ] || { no "$1: the --callees query failed (rc=$rc), so its arm below proves nothing"; return 1; }
           grep -q "<callees [^>]*of=\"$1\" defs=\"1\"" "$TMP/$1" || { no "$1: not one indexed definition, so its arm proves nothing"; return 1; }; return 0; }

# ── 0. presence: every fixture file parses ──
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --skipped --legend=compact ) >"$TMP/skipped" 2>/dev/null
perl -0pe 's/<!--.*?-->//gs' "$TMP/skipped" >"$TMP/skipped.body"
if ! grep -q 'degraded_parse="0"' "$TMP/skipped.body" || ! grep -q 'indexed="13"' "$TMP/skipped.body" || grep -q '<f \|<h ' "$TMP/skipped.body"; then
    no "a fixture file was skipped or degraded"; show "$TMP/skipped" | head -5
else ok "every fixture file indexed with no parse degrade"; fi

# one arm: the callee rows of $1 are exactly $2 ("" = none)
is(){ callees "$1" || return; local got; got=$( rows "$TMP/$1" ); if [ "$got" = "$2" ]; then ok "$1: ${2:-no edge}"; else no "$1: expected ${2:-no row}, got: ${got:-<no row>}"; fi; }
row(){ printf '<s t="method" n="%s" p="%s"%s/>' "$1" "$2" "${3:+ via=\"$3\"}"; }

# ── 1. positive arms: the aliased class's method, proven, and nothing else ──
is RunAlias    "$( row Build Types.cs:1 )"
is RunSameName "$( row Build Types.cs:1 )"
is RunNested   "$( row Make Shapes.cs:1 )"
is RunOne      "$( row Build Types.cs:1 )"

# ── 2. Include target: the aliased name ──
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --deps --limit=1000 ) >"$TMP/deps" 2>/dev/null
perl -0pe 's/<!--.*?-->//gs' "$TMP/deps" | tr '>' '\n' >"$TMP/deps.rows"
inc(){ grep -A1 "^<f p=\"$1\"" "$TMP/deps.rows" | grep -qF "<inc t=\"$2\"/"; }
for a in "Alias.cs Lib.Real" "SameName.cs Lib.Real" "Nested.cs Lib.Outer.Inner" "Parts.cs Lib.Real" "Global.cs G" "Missing.cs Lib.Absent" "Static.cs Lib.Real" "Plain.cs Lib"; do
    set -- $a
    if inc "$1" "$2"; then ok "--deps: $1 includes $2"; else no "--deps: $1 does not include $2"; grep -A1 "^<f p=\"$1\"" "$TMP/deps.rows" | sed 's/^/        | /'; fi
done

# ── 3. the alias names a class that has no such method: no edge, where every Build or Make used to be listed ──
is RunMissing ""
is RunNone    ""

# ── 4. unchanged: the exact rows of the binary before #488 ──
builds="$( row Build Types.cs:1 name ) $( row Build Types.cs:2 name )"
is RunStatic  "$builds"
is RunGlobal  "$builds"
is RunTwo     "$builds"
is RunPlain   "$( row Build Types.cs:1 )"
is RunInherit "$( row Make Hidden.cs:4 name ) $( row Make Shapes.cs:1 name ) $( row Make Shapes.cs:2 name ) $( row Make Shapes.cs:3 name ) $( row Make Shapes.cs:4 name )"
is RunField   "$( row Make Shapes.cs:4 )"
is RunLocal   "$( row Make Shapes.cs:4 )"
is RunShade   "$( row Make Hidden.cs:4 )"

# ── 4b. unchanged too: the class sits in a file that does not parse whole (`#if` branches that each open a brace), so no namespace is
#      known for it and the call answers by name (Newtonsoft.Json's TestFixtureBase.cs is such a file, 11,615 calls go to its class) ──
mkdir -p "$TMP/brk"
printf 'using R = Lib.Real;\nclass App { static int RunBroken() { return R.Build(); } }\n' >"$TMP/brk/App.cs"
cat >"$TMP/brk/Real.cs" <<'EOF'
namespace Lib
{
    public class Real { public static int Build() { return 1; } }
    public class Tail
    {
        public static int T(int a)
        {
#if NET
            if (a > 0) {
                return 1;
#else
            {
                return 2;
#endif
            }
        }
    }
}
EOF
if "$BIN" "$TMP/brk" --no-cache --callees=RunBroken --legend=compact >"$TMP/broken" 2>/dev/null && [ "$( rows "$TMP/broken" )" = "$( row Build Real.cs:3 name )" ]; then
    ok "RunBroken: a class whose file does not parse whole keeps the answer by name"
else no "RunBroken: expected $( row Build Real.cs:3 name ), got: $( rows "$TMP/broken" )"; fi

# ── 4c. small trees of their own: $1 the caller, $2 the rows it must have ──
tree(){ rm -rf "$TMP/t"; mkdir -p "$TMP/t"; cat >"$TMP/t/App.cs"; }   # the next one adds a file to it
also(){ cat >"$TMP/t/$1"; }
isin(){ local got; if ! "$BIN" "$TMP/t" --no-cache --callees="$1" --legend=compact >"$TMP/in" 2>/dev/null || ! grep -q "<callees [^>]*of=\"$1\" defs=\"1\"" "$TMP/in"; then no "$1: the --callees query failed"; return; fi
        got="$( rows "$TMP/in" )"; if [ "$got" = "$2" ]; then ok "$1: ${2:-no edge}"; else no "$1: expected ${2:-no row}, got: ${got:-<no row>}"; fi; }
# a field takes the alias in its own class, in every part of it and in the classes that inherit it, and in no other class of the same name
tree <<'EOF'
using R = Lib.Real;
namespace Lib { public class Real { public static int Build() => 1; } }
namespace Oth { public class Tool { public int Build() => 2; } }
namespace A { class C { Oth.Tool R; int RunOwnField() { return R.Build(); } } }
namespace B { class C { int RunNamesake() { return R.Build(); } } }
namespace A { partial class P { Oth.Tool R; } }
namespace A { partial class P { int RunOtherPart() { return R.Build(); } } }
namespace A { class Holder { protected Oth.Tool R; } class D : Holder { int RunInherited() { return R.Build(); } } }
namespace B { class D { int RunNoBase() { return R.Build(); } } }
EOF
real="$( row Build App.cs:2 )"
for f in RunOwnField RunOtherPart RunInherited; do
    "$BIN" "$TMP/t" --no-cache --callees="$f" --legend=compact >"$TMP/in" 2>/dev/null || no "$f: the --callees query failed"
    if [ "$( rows "$TMP/in" )" = "$real" ]; then no "$f: the alias is pinned where a field of its name hides it"; else ok "$f: a field of the alias's name hides it"; fi
done
isin RunNamesake "$real"
isin RunNoBase   "$real"
# the first segment of the target is read from the namespace the `using` is in outwards
tree <<'EOF'
namespace Lib { public class Real { public static int Build() => 1; } }
namespace App.Lib { public class Real { public static int Build() => 2; } }
namespace App { using R = Lib.Real; class U { int RunNearest() { return R.Build(); } } }
EOF
also Web.cs <<'EOF'
namespace App.Web { using R = Lib.Real; class U { int RunAround() { return R.Build(); } } }
EOF
also Off.cs <<'EOF'
namespace Off { using R = Lib.Real; class U { int RunOuter() { return R.Build(); } } }
EOF
isin RunNearest "$( row Build App.cs:2 )"
isin RunAround  "$( row Build App.cs:2 )"
isin RunOuter   "$( row Build App.cs:1 )"
tree <<'EOF'
namespace App.Lib { public class Real { public static int Build() => 1; } }
namespace Oth { public class Decoy { public static int Build() => 2; } }
namespace App { using R = Lib.Real; class U { int RunOnlyNear() { return R.Build(); } } }
EOF
isin RunOnlyNear "$( row Build App.cs:1 )"
# App.Lib is what the alias names, and it holds no Real: the Real of the outer Lib is not it
tree <<'EOF'
namespace Lib { public class Real { public static int Build() => 1; } }
namespace App.Lib { public class Other { } }
namespace App { using R = Lib.Real; class U { int RunShadowed() { return R.Build(); } } }
EOF
isin RunShadowed ""

# ── 5. hygiene: determinism and warm == cold (every run's status is read: two failed runs are "equal") ──
rc=0
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callers=Build ) >"$TMP/d1" 2>/dev/null || rc=1
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callers=Build ) >"$TMP/d2" 2>/dev/null || rc=1
if [ "$rc" -eq 0 ] && [ -s "$TMP/d1" ] && cmp -s "$TMP/d1" "$TMP/d2"; then ok "deterministic"; else no "non-deterministic (or a run failed / answered nothing)"; fi
rc=0
( cd "$FIX" || exit 1; "$BIN" "$FIX" --cache="$TMP/c.bin" --callers=Build ) >"$TMP/cold" 2>/dev/null || rc=1
( cd "$FIX" || exit 1; "$BIN" "$FIX" --cache="$TMP/c.bin" --callers=Build ) >"$TMP/warm" 2>/dev/null || rc=1
if [ "$rc" -eq 0 ] && [ -s "$TMP/cold" ] && cmp -s "$TMP/cold" "$TMP/warm" && cmp -s "$TMP/cold" "$TMP/d1"; then ok "warm == cold == --no-cache"; else no "cache changes the answer (or a run failed / answered nothing)"; fi

[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }

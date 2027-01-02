#!/usr/bin/env bash
# ktaliascallcheck.sh — RENAMED-IMPORT-PIN (#487): a bare Kotlin call through a RENAMED import (`import a.build as make` then
# `make()`) reaches package a's `build`, decided by src/graph.h renamedImportPin from the TypeImport row captureJvmTypeImport
# writes (var "make", typeName "build", importedName "a.build") and the file's declared `package` (CallResultTypes::packageFiles).
#
# Before the fix the call kept only its local spelling: nothing in package a is named `make`, so the name ladder split it over the
# unrelated `make`s (X.kt, CLocal.kt) and a.build had no caller.
#
# Fixture test/ktaliascallfix (A.kt: package a, `build()` and an overload `build(x)`; sub/A3.kt: package a, a third overload in
# another directory; A2.kt: package a, a FUNCTION-LOCAL `build` inside `outer`; D.kt: package d, another `build()`; X.kt: package x,
# a decoy `make()` and a class `Thing`):
#   POSITIVE
#     B.kt          import a.build as make ; make()              a's three top-level builds (the overloads stay, the one in sub/
#                                                                too: the import, not the caller's directory, names the set),
#                                                                proven; never d's, never A2.kt's function-local build
#   NEAR MISSES (must not reach a.build through the rename)
#     COther.kt     make() in a file with no import               a rename binds only in its own file
#     CExtern.kt    import some.extern.Thing as T ; T()          the package is outside the tree: never an in-tree Thing
#     CLocal.kt     import a.build as make + its own `fun make`  the file's own definition wins
#     CLocalVar.kt  val make = { 5 } ; make()                    a local binds the call
#     CParam.kt     fun paramRun(make: () -> Int) = make()       a parameter binds the call
#     CDisagree.kt  a.build as mk + d.build as mk                two imports of one alias disagree: no decision
#     CMissing.kt   import a.nothere as nh                       package a declares no `nothere`: no decision
#     CRecv.kt      t.make() / t?.make()                         a call written on a receiver is a member call, never the import
#     CPkg.kt       fun W.pkgRun() = make()                      a same-package `fun W.make()` (CPkgExt.kt) is an extension on the
#                                                                implicit receiver W, which Kotlin binds before an import
#   BUILT IN $TMP (a fixture of its own, so the member there does not reach the arms above)
#     members/      class Child : Base() { make() }              an inherited member (Base.make, another file) and a `with( b )`
#                   with( b ) { make() }                         receiver's member take the call before the import
#     roots         rootA imports a.build as make; only rootB    name resolution never crosses workspace roots, so rootRun
#                   declares package a                           reaches nothing there (one root holding both files: it does)
#     java/         import a.jbuild as mk ; mk()  (a/J.java:      a Java method is never a package-level function: Java records no
#                   `class J { int jbuild() }`)                  definition scope, so its empty scope proves nothing (control:
#                                                                a Kotlin top-level a.kbuild in the same package pins)
#     conflict/     import a.build as make + import d.make       another explicit import binds the alias: no pin, ordinary
#                   (or + import d.make as make)                 resolution reaches d.make (control: the alias alone pins)
#   UNCHANGED (pinned at today's split edge over every build: plain imports stay on the ladder)
#     CPlain.kt     import a.build ; build()
#     CSame.kt      import a.build as build ; build()            alias equals the name
#     CStar.kt      import a.* ; build()
#
# Usage: bash test/ktaliascallcheck.sh [BIN]     (default build/ripwire; exits non-zero on any failure)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/ktaliascallfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "FAIL: no binary at $BIN"; exit 1; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" ktaliascallcheck   # a binary that cannot run fails every arm: stop before them
echo "ktaliascallcheck: $( "$BIN" --version 2>/dev/null )"

# the query's own exit status is the helper's result: a selector that is no longer indexed answers "not found" with a nonzero exit,
# and a near-miss arm that only looks for a forbidden row would pass on that
# rowsIn <dir> <symbol> [root…]: the same, over the workspace root(s) given (default: the one directory)
rowsIn(){ local dir="$1" sym="$2"; shift 2; [ "$#" -gt 0 ] || set -- "$dir"
          ( cd "$dir" || exit 1; "$BIN" "$@" --no-cache --callees="$sym" --legend=compact ) 2>/dev/null >"$TMP/$sym.raw"; local rc=$?
          [ "$rc" -eq 0 ] || { no "$sym: the --callees query failed (rc=$rc), so its arm below proves nothing"; return 1; }
          perl -pe 's/<!--.*?-->//g' "$TMP/$sym.raw" | grep -o '<s [^>]*>' >"$TMP/$sym"; return 0; }
rows(){ rowsIn "$FIX" "$1"; }
show(){ sed 's/^/        | /' "$TMP/$1"; }

# ── 0. presence: every fixture file parses (a fixture that fails to parse would pass the near misses inert) ──
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --skipped --legend=compact ) 2>/dev/null | perl -pe 's/<!--.*?-->//g' >"$TMP/skipped"
if grep -q 'degraded_parse="0"' "$TMP/skipped" && grep -q 'indexed="19"' "$TMP/skipped"; then ok "all 19 fixture files indexed with no parse degrade"
else no "a fixture file was skipped or degraded"; head -3 "$TMP/skipped" | sed 's/^/        | /'; fi

# ── 1. positive: run() reaches a.build and its overloads, proven (no split), and nothing else: not the overload in another
#       directory dropped by locality, not A2.kt's function-local build ──
if rows run; then
    if grep -q 'p="A.kt:3"' "$TMP/run" && grep -q 'p="A.kt:5"' "$TMP/run" && grep -q 'p="sub/A3.kt:3"' "$TMP/run" && [ "$( wc -l <"$TMP/run" )" -eq 3 ] \
       && ! grep -q 'prov="split"\|via=' "$TMP/run"; then
        ok "run binds a.build and its overloads (A.kt:3, A.kt:5, sub/A3.kt:3) as proven edges, and nothing else"
    else no "run: expected exactly A.kt:3, A.kt:5 and sub/A3.kt:3, proven"; show run; fi
fi
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callers=build --legend=compact ) 2>/dev/null | perl -pe 's/<!--.*?-->//g' >"$TMP/callers"
if grep -q 'n="run" p="B.kt:5"' "$TMP/callers"; then ok "--callers=build lists run"
else no "--callers=build does not list run"; grep -o '<s [^>]*>' "$TMP/callers" | sed 's/^/        | /'; fi

# ── 2. near misses: never a.build through the rename ──
for f in otherRun localRun localVarRun paramRun disagreeRun missingRun externRun recvRun safeRecvRun pkgRun; do
    rows "$f" || continue
    if grep -q 'p="A.kt:' "$TMP/$f"; then no "$f reaches a.build"; show "$f"; else ok "$f does not reach a.build"; fi
done
rows externRun && { if grep -q 'p="X.kt:5"' "$TMP/externRun"; then no "externRun binds the in-tree Thing"; show externRun; else ok "externRun binds no in-tree Thing"; fi; }
rows disagreeRun && { if [ -s "$TMP/disagreeRun" ]; then no "disagreeRun binds something"; show disagreeRun; else ok "disagreeRun binds nothing (two imports disagree)"; fi; }
rows localRun && { if grep -q 'p="CLocal.kt:5"' "$TMP/localRun" && [ "$( wc -l <"$TMP/localRun" )" -eq 1 ]; then ok "localRun binds the file's own make only"
                   else no "localRun: expected CLocal.kt:5 only"; show localRun; fi; }

# ── 3. unchanged: plain, same-name and star imports keep today's split edge over every build ──
for f in plainRun sameRun starRun; do
    rows "$f" || continue
    if grep -q 'p="A.kt:3" prov="split"' "$TMP/$f" && grep -q 'p="A.kt:5" prov="split"' "$TMP/$f" && grep -q 'p="D.kt:3" prov="split"' "$TMP/$f" && [ "$( wc -l <"$TMP/$f" )" -eq 3 ]; then
        ok "$f keeps today's split edge over A.kt:3, A.kt:5 and D.kt:3"
    else no "$f: expected the split edge over A.kt:3, A.kt:5, D.kt:3"; show "$f"; fi
done

# ── 4. an implicit receiver's member takes the call first: an inherited Base.make (another file) and a `with( b )` receiver's ──
MEM="$TMP/members"; mkdir -p "$MEM"
cp "$FIX/A.kt" "$MEM/A.kt"
printf 'package cinherit\n\nopen class Base {\n    fun make() = 8\n}\n' >"$MEM/CBase.kt"
printf 'package cinherit\n\nimport a.build as make\n\nclass Child : Base() {\n    fun inheritRun() = make()\n}\n' >"$MEM/CInherit.kt"
printf 'package cwith\n\nimport a.build as make\nimport cinherit.Base\n\nfun withRun(b: Base) = with(b) { make() }\n' >"$MEM/CWith.kt"
for f in inheritRun withRun; do
    rowsIn "$MEM" "$f" || continue
    if grep -q 'p="A.kt:' "$TMP/$f"; then no "$f reaches a.build past the implicit receiver's member"; show "$f"; else ok "$f does not reach a.build (a member of an implicit receiver binds first)"; fi
done

# ── 5. workspace roots: rootA imports a.build, only rootB declares package a. The control (both files in ONE root) must pin, or
#       the two-root arm proves nothing ──
RT="$TMP/roots"; mkdir -p "$RT/rootA" "$RT/rootB" "$RT/one"
printf 'package b\n\nimport a.build as make\n\nfun rootRun() = make()\n' >"$RT/rootA/B.kt"
printf 'package a\n\nfun build() = 1\n' >"$RT/rootB/A.kt"
cp "$RT/rootA/B.kt" "$RT/rootB/A.kt" "$RT/one/"
if rowsIn "$RT/one" rootRun; then
    if grep -q 'A.kt:3"' "$TMP/rootRun" && [ "$( wc -l <"$TMP/rootRun" )" -eq 1 ]; then ok "control: in one root, rootRun binds a.build"
    else no "control: in one root rootRun does not bind a.build, so the two-root arm below cannot tell"; show rootRun; fi
fi
if rowsIn "$RT" rootRun "$RT/rootA" "$RT/rootB"; then
    if grep -q 'A.kt:' "$TMP/rootRun"; then no "rootRun reaches a.build in another workspace root"; show rootRun
    else ok "rootRun does not reach a.build across workspace roots"; fi
fi

# ── 6. (#1063 CR) a Java method never satisfies the package-level pin: Java records no definition scope, so its methods' empty
#       Symbol::scope proves nothing, and Java has no package-level function. The control (a Kotlin top-level fun in the same
#       package, same tree) must pin, or the Java arm proves nothing ──
JV="$TMP/java"; mkdir -p "$JV/a"
printf 'package a;\n\npublic class J {\n    int jbuild() { return 1; }\n}\n' >"$JV/a/J.java"
printf 'package a\n\nfun kbuild() = 2\n' >"$JV/a/KA.kt"
printf 'package kj\n\nimport a.jbuild as mk\n\nfun javaRun() = mk()\n' >"$JV/KJ.kt"
printf 'package kk\n\nimport a.kbuild as mk2\n\nfun kotlinRun() = mk2()\n' >"$JV/KK.kt"
if rowsIn "$JV" kotlinRun; then
    if grep -q 'p="a/KA.kt:3"' "$TMP/kotlinRun" && [ "$( wc -l <"$TMP/kotlinRun" )" -eq 1 ] && ! grep -q 'prov="split"\|via=' "$TMP/kotlinRun"; then
        ok "control: kotlinRun binds the Kotlin top-level a.kbuild (a/KA.kt:3), proven"
    else no "control: kotlinRun does not bind a/KA.kt:3 alone, so the Java arm below cannot tell"; show kotlinRun; fi
fi
if rowsIn "$JV" javaRun; then
    if grep -q 'J.java:' "$TMP/javaRun"; then no "javaRun binds the Java instance method J.jbuild as a package-level function"; show javaRun
    else ok "javaRun does not bind the Java instance method J.jbuild (no package-level evidence)"; fi
fi

# ── 7. (#1063 CR) another explicit import of the alias name declines the pin: `import d.make` or `import d.make as make` beside
#       `import a.build as make` leaves the call to ordinary resolution (Kotlin may pick d.make). Control: the alias with no other
#       binding, in the same tree, still pins ──
CF="$TMP/conflict"; mkdir -p "$CF"
cp "$FIX/A.kt" "$CF/A.kt"
printf 'package d\n\nfun make() = 7\n' >"$CF/D2.kt"
printf 'package c1\n\nimport a.build as make\nimport d.make\n\nfun conflictRun() = make()\n' >"$CF/C1.kt"
printf 'package c2\n\nimport d.make as make\nimport a.build as make\n\nfun conflictAsRun() = make()\n' >"$CF/C2.kt"
printf 'package c3\n\nimport a.build as make\n\nfun keepRun() = make()\n' >"$CF/C3.kt"
if rowsIn "$CF" keepRun; then
    if grep -q 'p="A.kt:3"' "$TMP/keepRun" && grep -q 'p="A.kt:5"' "$TMP/keepRun" && [ "$( wc -l <"$TMP/keepRun" )" -eq 2 ] && ! grep -q 'prov="split"\|via=' "$TMP/keepRun"; then
        ok "control: keepRun (no other binding of make) binds a.build's overloads A.kt:3 and A.kt:5, proven"
    else no "control: keepRun does not pin a.build, so the conflict arms below cannot tell"; show keepRun; fi
fi
for f in conflictRun conflictAsRun; do
    rowsIn "$CF" "$f" || continue
    if grep -q 'p="A.kt:' "$TMP/$f"; then no "$f is pinned to a.build although another import binds make"; show "$f"
    elif grep -q 'p="D2.kt:3"' "$TMP/$f"; then ok "$f declines the pin and ordinary resolution reaches d.make (D2.kt:3)"
    else no "$f: expected ordinary resolution to reach D2.kt:3"; show "$f"; fi
done

[ "$fail" -eq 0 ] && echo "ktaliascallcheck: PASS" || echo "ktaliascallcheck: FAIL"
exit "$fail"

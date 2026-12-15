#!/usr/bin/env bash
# ktaliascallcheck.sh — RENAMED-IMPORT-PIN (#487): a bare Kotlin call through a RENAMED import (`import a.build as make` then
# `make()`) reaches package a's `build`, decided by src/graph.h renamedImportPin from the TypeImport row captureJvmTypeImport
# writes (var "make", typeName "build", importedName "a.build") and the file's declared `package` (CallResultTypes::packageFiles).
#
# Before the fix the call kept only its local spelling: nothing in package a is named `make`, so the name ladder split it over the
# unrelated `make`s (X.kt, CLocal.kt) and a.build had no caller.
#
# Fixture test/ktaliascallfix (A.kt: package a, `build()` and an overload `build(x)`; D.kt: package d, another `build()`;
# X.kt: package x, a decoy `make()` and a class `Thing`):
#   POSITIVE
#     B.kt          import a.build as make ; make()              both of a's builds (the overload pair stays), proven, never d's
#   NEAR MISSES (must not reach a.build through the rename)
#     COther.kt     make() in a file with no import               a rename binds only in its own file
#     CExtern.kt    import some.extern.Thing as T ; T()          the package is outside the tree: never an in-tree Thing
#     CLocal.kt     import a.build as make + its own `fun make`  the file's own definition wins
#     CLocalVar.kt  val make = { 5 } ; make()                    a local binds the call
#     CParam.kt     fun paramRun(make: () -> Int) = make()       a parameter binds the call
#     CDisagree.kt  a.build as mk + d.build as mk                two imports of one alias disagree: no decision
#     CMissing.kt   import a.nothere as nh                       package a declares no `nothere`: no decision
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
echo "ktaliascallcheck: $( "$BIN" --version 2>/dev/null )"

# the query's own exit status is the helper's result: a selector that is no longer indexed answers "not found" with a nonzero exit,
# and a near-miss arm that only looks for a forbidden row would pass on that
rows(){ ( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callees="$1" --legend=compact ) 2>/dev/null >"$TMP/$1.raw"; local rc=$?
        [ "$rc" -eq 0 ] || { no "$1: the --callees query failed (rc=$rc), so its arm below proves nothing"; return 1; }
        perl -pe 's/<!--.*?-->//g' "$TMP/$1.raw" | grep -o '<s [^>]*>' >"$TMP/$1"; return 0; }
show(){ sed 's/^/        | /' "$TMP/$1"; }

# ── 0. presence: every fixture file parses (a fixture that fails to parse would pass the near misses inert) ──
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --skipped --legend=compact ) 2>/dev/null | perl -pe 's/<!--.*?-->//g' >"$TMP/skipped"
if grep -q 'degraded_parse="0"' "$TMP/skipped" && grep -q 'indexed="14"' "$TMP/skipped"; then ok "all 14 fixture files indexed with no parse degrade"
else no "a fixture file was skipped or degraded"; head -3 "$TMP/skipped" | sed 's/^/        | /'; fi

# ── 1. positive: run() reaches a.build and its overload, proven (no split), and nothing else ──
if rows run; then
    if grep -q 'p="A.kt:3"' "$TMP/run" && grep -q 'p="A.kt:5"' "$TMP/run" && [ "$( wc -l <"$TMP/run" )" -eq 2 ] && ! grep -q 'prov="split"\|via=' "$TMP/run"; then
        ok "run binds a.build and its overload (A.kt:3, A.kt:5) as proven edges, and nothing else"
    else no "run: expected exactly A.kt:3 and A.kt:5, proven"; show run; fi
fi
( cd "$FIX" || exit 1; "$BIN" "$FIX" --no-cache --callers=build --legend=compact ) 2>/dev/null | perl -pe 's/<!--.*?-->//g' >"$TMP/callers"
if grep -q 'n="run" p="B.kt:5"' "$TMP/callers"; then ok "--callers=build lists run"
else no "--callers=build does not list run"; grep -o '<s [^>]*>' "$TMP/callers" | sed 's/^/        | /'; fi

# ── 2. near misses: never a.build through the rename ──
for f in otherRun localRun localVarRun paramRun disagreeRun missingRun externRun; do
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

[ "$fail" -eq 0 ] && echo "ktaliascallcheck: PASS" || echo "ktaliascallcheck: FAIL"
exit "$fail"

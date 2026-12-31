#!/usr/bin/env bash
# rsaliascallcheck.sh — RUST-USE-RENAME (#445): a bare Rust call through a renaming `use` (`use crate::real::build as make;` then
# `make()`) reaches the `build` of the module the path names, decided by src/graph.h renamedImportPin through CallResultTypes::
# rustRenamedUseFn (receiverevidence.h) from the TypeImport row captureRustUseTree writes and the crate's module layout.
#
# Before the fix the call kept only its local spelling: nothing in crate::real is named `make`, so it bound any `make` in the crate
# (decoy.rs) or nothing, and `build` had no caller.
#
# Fixture test/rsaliascallfix (real.rs: `build()`, `other()`; decoy.rs: another `build()` and a `make()`; deep/mod.rs: `assemble()`
# beside a `build()`; hop.rs: `pub use crate::deep::assemble as build;`; lib.rs: `pub use real::build;`):
#   POSITIVE (one proven edge, to the item the path names; each of them binds decoy.rs's make on cff13912c)
#     plain.rs      use crate::real::build as make ; make()          real.rs, never decoy.rs's build or make
#     group.rs      use crate::real::{build as make, other}          the same through a group; other() still binds other
#     relative.rs   use super::real::build as make                   a `super::` path read from where it is written
#     reexport.rs   use crate::build as make                         through lib.rs's `pub use real::build;`
#     block.rs      the `use` inside the fn body                     binds in that body only: outsideRun() does not reach real.rs
#     nestedblock.rs  { use … as make; make() }                      binds in that block only, each of two sibling blocks its own; after
#                                                                    the block the module's own make is called
#     modlevel.rs   mod inner { use … as make; run }                 a `use` of an inline mod binds in it, not in the file around it
#     inner.rs      a fn-local `use … as make` over the file's make  the block's `use` wins over the module's own item
#   NEAR MISSES (never real.rs's build through the rename)
#     nouse.rs      make() with no `use`                             a rename binds only where it is written
#     extern.rs     use other_crate::build as make                   a path outside the tree never names an in-tree build
#     missing.rs    use crate::real::nothere as make                 the module has no such item: no decision
#     shadowfn.rs   a fn-local `fn make` over the file's `use`       the local item wins
#     cfgpair.rs    #[cfg(a)] use … as make; #[cfg(not(a))] fn make  the module's own item may be the one compiled: no decision
#     cfguse.rs     two cfg'd uses of one alias, two targets         they disagree: no decision
#     cfghopuse.rs  a hop with two cfg'd re-exports, one in the tree  the other leads outside the tree: no decision, in either order
#     shadowvar.rs  let make = || 5; make() / a parameter make       a local binds the call (and `let make = make();` still the import)
#     method.rs     w.make()                                         a member call is never the import
#     renamehop.rs  use crate::hop::build as make                    hop's build is deep's `assemble` renamed: never deep's own build
#                                                                    (which item it is stays unread: a floor, not a guess)
#   FLOORS (the module layout does not read the path, renamed or not: no edge, never a wrong one)
#     relative.rs   use self::kid::build as grow                     a function of an inline `mod kid { .. }`
#     tests/it.rs   use aliasfix::real::build as make                the crate by its Cargo name, from an integration test
#   UNCHANGED      same.rs  use crate::real::build ; build()   and   use crate::real::build as build   still bind real.rs
#   BUILT IN $TMP  two workspace roots: rootA's `use rootb::build as make` never reaches rootB's file
#
# Usage: bash test/rsaliascallcheck.sh [BIN]     (default build/ripwire; exits non-zero on any failure)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/rsaliascallfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "FAIL: no binary at $BIN"; exit 1; }
echo "rsaliascallcheck: $( "$BIN" --version 2>/dev/null )"

# rowsIn <dir> <symbol> [root…]: the callee rows of <symbol>, one a line, in $TMP/<symbol>. The query's own exit status is the
# helper's result: a caller that is no longer indexed answers "not found", and a near miss would pass on that
rowsIn(){ local dir="$1" sym="$2"; shift 2; [ "$#" -gt 0 ] || set -- .
          ( cd "$dir" || exit 1; "$BIN" "$@" --no-cache --callees="$sym" --legend=compact ) 2>/dev/null >"$TMP/$sym.raw"; local rc=$?
          [ "$rc" -eq 0 ] || { no "$sym: the --callees query failed (rc=$rc), so its arm below proves nothing"; return 1; }
          perl -pe 's/<!--.*?-->//g' "$TMP/$sym.raw" | grep -o '<s [^>]*>' >"$TMP/$sym"; return 0; }
show(){ sed 's/^/        | /' "$TMP/$1"; }
# binds <symbol> <what> <path:line>…: exactly these rows, each a proven edge
binds(){ local sym="$1" what="$2" p miss=0; shift 2
         rowsIn "$FIX" "$sym" || return
         for p in "$@"; do grep -q "p=\"$p\"" "$TMP/$sym" || miss=1; done
         if [ "$miss" -eq 0 ] && [ "$( wc -l <"$TMP/$sym" )" -eq "$#" ] && ! grep -q 'prov="split"\|via=' "$TMP/$sym"; then ok "$sym: $what ($*)"
         else no "$sym: $what: expected exactly $*, proven"; show "$sym"; fi; }
# never <symbol> <what> [<path:line>]: no row in real.rs or deep/; with a third argument, that row and nothing else
never(){ local sym="$1" what="$2"
         rowsIn "$FIX" "$sym" || return
         if grep -q 'p="src/real.rs:\|p="src/deep/' "$TMP/$sym"; then no "$sym: $what, but it reaches an imported build"; show "$sym"; return; fi
         if [ "$#" -gt 2 ] && { ! grep -q "p=\"$3\"" "$TMP/$sym" || [ "$( wc -l <"$TMP/$sym" )" -ne 1 ]; }; then no "$sym: $what: expected $3 alone"; show "$sym"; return; fi
         ok "$sym: $what${3:+ ($3)}"; }

# floor <symbol> <what> <path:line>: no row at all, or that one alone
floor(){ local sym="$1" what="$2"
         rowsIn "$FIX" "$sym" || return
         if grep -qv "p=\"$3\"" "$TMP/$sym"; then no "$sym: $what: a row other than $3"; show "$sym"; return; fi
         ok "$sym: $what: $( [ -s "$TMP/$sym" ] && echo "binds $3" || echo "no edge (a floor)" )"; }

# ── 0. presence: every fixture file parses (a file that fails to parse would pass the near misses inert) ──
WANT="$( find "$FIX" -name '*.rs' | wc -l | tr -d ' ' )"
( cd "$FIX" || exit 1; "$BIN" . --no-cache --skipped --legend=compact ) 2>/dev/null | perl -pe 's/<!--.*?-->//g' >"$TMP/skipped"
if grep -q 'degraded_parse="0"' "$TMP/skipped" && [ "$WANT" -gt 0 ] && grep -q "indexed=\"$(( WANT + 1 ))\"" "$TMP/skipped"; then ok "all $WANT Rust files and Cargo.toml indexed with no parse degrade"
else no "a fixture file was skipped or degraded (want $WANT Rust files and Cargo.toml)"; head -3 "$TMP/skipped" | sed 's/^/        | /'; fi

# ── 1. positive: the item the written path names, and nothing else ──
binds plainRun     "an item rename binds the path's item"            src/real.rs:1
binds groupRun     "a rename inside a group"                         src/real.rs:1 src/real.rs:5
binds superRun     "a super:: path"                                  src/real.rs:1
binds reexportRun  "through lib.rs's pub use"                        src/real.rs:1
binds blockRun     "a use inside the fn body"                        src/real.rs:1
binds inBlockRun   "a use inside a nested block"                     src/real.rs:1
binds twoBlocksRun "two sibling blocks, each its own use"            src/real.rs:1 src/real.rs:5
binds modRun       "a use inside an inline mod"                      src/real.rs:1
binds innerUseRun  "a fn-local use wins over the module's own make"  src/real.rs:1
binds rebindRun    "let make = make() calls the import"              src/real.rs:1
( cd "$FIX" || exit 1; "$BIN" . --no-cache --callers=src/real.rs:build --legend=compact ) 2>/dev/null | perl -pe 's/<!--.*?-->//g' >"$TMP/callers"
if grep -q 'n="plainRun" p="src/plain.rs:' "$TMP/callers"; then ok "--callers=src/real.rs:build lists plainRun"
else no "--callers=src/real.rs:build does not list plainRun"; grep -o '<s [^>]*>' "$TMP/callers" | sed 's/^/        | /'; fi

# ── 2. near misses ──
never outsideRun    "a use in another fn's body is not in force here"
never modOuterRun   "a use in an inline mod is not in force around it"
never nouseRun      "no use in this file"
never externRun     "a path outside the tree"
never missingRun    "the module has no such item"
never shadowFnRun   "the fn's own item wins"                         src/shadowfn.rs:4
never cfgPairRun    "a cfg'd fn of the same module may be the one"   src/cfgpair.rs:4
never cfgUseRun     "two cfg'd uses disagree"
never afterBlockRun "a use of a nested block is over after it"       src/nestedblock.rs:1
never cfgHopRun     "a cfg'd re-export leads outside the tree"
never cfgHopOutRun  "the same, the outside one written first"
never localVarRun   "a local binds the call"
never paramRun      "a parameter binds the call"
never methodRun     "a member call is no import"
never renameHopRun  "a renaming re-export never binds its module's namesake"

# ── 3. floors: a path the module layout does not read. The right edge would be an improvement, any other row is wrong ──
floor selfRun      "an inline module's function"                     src/relative.rs:4
floor itRun        "the crate by its Cargo name, from tests/"        src/real.rs:1

# ── 4. unchanged: a plain `use`, and one renamed to itself ──
binds sameRun      "a plain use"                                     src/real.rs:1
binds sameAsRun    "an alias equal to the name"                      src/real.rs:1

# ── 5. workspace roots: name resolution never crosses them. The control (both crates in ONE root) must pin, or the arm proves nothing ──
RT="$TMP/roots"; mkdir -p "$RT/one"
crate(){ mkdir -p "$1/src"; printf '[package]\nname = "%s"\nversion = "0.1.0"\nedition = "2021"\n' "$2" >"$1/Cargo.toml"; printf '%b' "$3" >"$1/src/lib.rs"; }
for d in "$RT/one/" "$RT/"; do
    crate "${d}roota" roota 'use rootb::build as make;\npub fn rootRun() -> u32 {\n    make()\n}\n'
    crate "${d}rootb" rootb 'pub fn build() -> u32 {\n    1\n}\n'
done
if rowsIn "$RT/one" rootRun; then
    if grep -q 'rootb/src/lib.rs:1"' "$TMP/rootRun" && [ "$( wc -l <"$TMP/rootRun" )" -eq 1 ]; then ok "control: in one root, rootRun binds the sibling crate's build"
    else no "control: in one root rootRun does not bind rootb's build, so the two-root arm below cannot tell"; show rootRun; fi
fi
if rowsIn "$RT" rootRun roota rootb; then
    if grep -q 'rootb/' "$TMP/rootRun"; then no "rootRun reaches build in another workspace root"; show rootRun
    else ok "rootRun does not reach build across workspace roots"; fi
fi

[ "$fail" -eq 0 ] && echo "rsaliascallcheck: PASS" || echo "rsaliascallcheck: FAIL"
exit "$fail"

#!/usr/bin/env bash
# rsmodaliascheck.sh — RUST-MOD-ALIAS (#445): a Rust call qualified by a renamed module (`use crate::widget as w;` then `w::build()`)
# reaches the `build` of the module the `use` names, and never an item of a module that is merely spelled `w`. Decided by
# CallResultTypes::rustWrittenPathHolds (receiverevidence.h) for the scope guard (graph.h keepRustQualifiedCandidates) and for the
# canonical tier (resolveworker.h).
#
# Before the fix both read the alias as a name: no module file and no scope is spelled `w`, so the guard dropped the call as
# qualified_external and `build` had no caller; where some other file declares a `mod w`, the canonical tier bound that one.
#
# Fixture test/rsmodaliasfix (widget.rs: `build()`, `Widget::make()`; deep/mod.rs: another `build()`; deep/low.rs: `sink()`;
# stranger.rs: `mod w { build, lonely }` and `mod o { build }`, the modules spelled like two of the aliases):
#   POSITIVE (one proven edge)
#     plain.rs      use crate::widget as w ; w::build()              widget.rs, never stranger.rs's `mod w`
#     group.rs      use crate::{deep as g, ..}                       the same through a group
#     relative.rs   use super::widget as s                           a `super::` path read from where it is written
#     block.rs      the `use` inside the fn body                     binds in that body only: unscopedRun() reaches nothing
#     inline.rs     use self::kid as k ; mod kid { .. }              an inline module of the same file
#     nested.rs     use crate::deep as d ; d::low::sink()            the alias as the first segment of a longer path
#     hop.rs        use crate::deep as first ; use first::low as second   an alias of an alias
#     root.rs       use crate as top ; top::rootItem()               the crate root renamed
#   NEAR MISSES (no edge)
#     outside.rs    use other_crate as o ; o::build()                a path outside the tree never names stranger.rs's `mod o`
#     lonely.rs     use crate::widget as w ; w::lonely()             widget has no such item: never `mod w`'s
#     member.rs     use crate::widget as m ; m::make()               a type's method is no item of its module
#     cfguse.rs     two cfg'd uses of one alias, two modules         they disagree: no decision
#     localmod.rs   `mod q` inside the fn that calls q::build()      hides the file's `use crate::widget as q;` there, and only there
#   FLOOR (no edge, or the right one)
#     typeuse.rs    use crate::widget::Widget as T ; T::make()       a renamed TYPE is not read here
#   UNCHANGED      same.rs  a plain `use`, a module renamed to itself, and `mod w` called by its own name
#     facade.rs     use crate::facade as f ; f::build()              facade's `pub use crate::widget::build;`: the right row, hedged by
#                                                                  name as before, never dropped because facade declares no `build`
#     chain.rs      a re-export chain longer than the walk follows   decided by name as before, never dropped
#   BUILT IN $TMP  a workspace: an alias of a sibling crate and of its module, and a package whose main.rs and src/bin/ rename its
#                  library by crate name, straight or through a second alias: the library's item, never the same-named one of main.rs
#
# Usage: bash test/rsmodaliascheck.sh [BIN]     (default build/ripwire; exits non-zero on any failure)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/rsmodaliasfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "FAIL: no binary at $BIN"; exit 1; }
echo "rsmodaliascheck: $( "$BIN" --version 2>/dev/null )"

# rowsIn <dir> <symbol>: the callee rows of <symbol>, one a line, in $TMP/<symbol>. The query's own exit status is the helper's
# result, and the call must be seen (a --uses row from the caller): a near miss that is no longer parsed would pass inert
rowsIn(){ local dir="$1" sym="$2"
          ( cd "$dir" || exit 1; "$BIN" . --no-cache --callees="$sym" --legend=compact ) 2>/dev/null >"$TMP/$sym.raw"; local rc=$?
          [ "$rc" -eq 0 ] || { no "$sym: the --callees query failed (rc=$rc), so its arm below proves nothing"; return 1; }
          perl -pe 's/<!--.*?-->//g' "$TMP/$sym.raw" | grep -o '<s [^>]*>' >"$TMP/$sym"; return 0; }
seen(){ ( cd "$1" || exit 1; "$BIN" . --no-cache --uses="$3" --legend=compact ) 2>/dev/null | perl -pe 's/<!--.*?-->//g' | grep -q "in_id=\"[^\"]*$2\""; }
show(){ sed 's/^/        | /' "$TMP/$1"; }
# binds <dir> <symbol> <what> <path:line>: exactly this row, a proven edge
binds(){ rowsIn "$1" "$2" || return
         if grep -q "p=\"$4\"" "$TMP/$2" && [ "$( wc -l <"$TMP/$2" )" -eq 1 ] && ! grep -q 'prov="split"\|via=' "$TMP/$2"; then ok "$2: $3 ($4)"
         else no "$2: $3: expected exactly $4, proven"; show "$2"; fi; }
# none <symbol> <what> <callee>: the call is indexed and has no row
none(){ rowsIn "$FIX" "$1" || return
        if ! seen "$FIX" "$1" "$3"; then no "$1: its call of $3 is not indexed, so the arm proves nothing"; return; fi
        if [ -s "$TMP/$1" ]; then no "$1: $2, but it has an edge"; show "$1"; else ok "$1: $2"; fi; }
# floor <symbol> <what> <path:line>: no row at all, or that one alone
floor(){ rowsIn "$FIX" "$1" || return
         if grep -qv "p=\"$3\"" "$TMP/$1"; then no "$1: $2: a row other than $3"; show "$1"; return; fi
         ok "$1: $2: $( [ -s "$TMP/$1" ] && echo "binds $3" || echo "no edge (a floor)" )"; }

# keeps <symbol> <what> <path:line>: this row alone, still hedged by name
keeps(){ rowsIn "$FIX" "$1" || return
         if grep -q "p=\"$3\" via=\"name\"" "$TMP/$1" && [ "$( wc -l <"$TMP/$1" )" -eq 1 ]; then ok "$1: $2 ($3, by name)"
         else no "$1: $2: expected exactly $3, hedged by name"; show "$1"; fi; }

# ── 0. presence: every fixture file parses (a file that fails to parse would pass the near misses inert) ──
WANT="$( find "$FIX" -name '*.rs' | wc -l | tr -d ' ' )"
( cd "$FIX" || exit 1; "$BIN" . --no-cache --skipped --legend=compact ) 2>/dev/null | perl -pe 's/<!--.*?-->//g' >"$TMP/skipped"
if grep -q 'degraded_parse="0"' "$TMP/skipped" && [ "$WANT" -gt 0 ] && grep -q "indexed=\"$(( WANT + 1 ))\"" "$TMP/skipped"; then ok "all $WANT Rust files and Cargo.toml indexed with no parse degrade"
else no "a fixture file was skipped or degraded (want $WANT Rust files and Cargo.toml)"; head -3 "$TMP/skipped" | sed 's/^/        | /'; fi

# ── 1. positive: the item of the module the `use` names, and nothing else ──
binds "$FIX" plainRun   "a renamed module"                         src/widget.rs:1
binds "$FIX" groupRun   "a rename inside a group"                  src/deep/mod.rs:3
binds "$FIX" superRun   "a super:: path"                           src/widget.rs:1
binds "$FIX" blockRun   "a use inside the fn body"                 src/widget.rs:1
binds "$FIX" inlineRun  "an inline module of the same file"        src/inline.rs:4
binds "$FIX" nestedRun  "the alias starts a longer path"           src/deep/low.rs:1
binds "$FIX" hopRun     "an alias of an alias"                     src/deep/low.rs:1
binds "$FIX" topRun     "the crate root renamed"                   src/lib.rs:22
( cd "$FIX" || exit 1; "$BIN" . --no-cache --callers=src/widget.rs:build --legend=compact ) 2>/dev/null | perl -pe 's/<!--.*?-->//g' >"$TMP/callers"
if grep -q 'n="plainRun" p="src/plain.rs:' "$TMP/callers"; then ok "--callers=src/widget.rs:build lists plainRun"
else no "--callers=src/widget.rs:build does not list plainRun"; grep -o '<s [^>]*>' "$TMP/callers" | sed 's/^/        | /'; fi

# ── 2. near misses ──
none unscopedRun  "a use in another fn's body is not in force here"      build
none outsideRun   "an alias of an outside crate is no in-tree module"    build
none lonelyRun    "the named module has no such item"                    lonely
none memberRun    "a type's method is no item of its module"             make
none cfgRun       "two cfg'd uses disagree"                              build
binds "$FIX" localModRun    "a mod of the fn body hides the alias"      src/localmod.rs:5
binds "$FIX" besideLocalRun "and hides it in that fn only"              src/widget.rs:1

# ── 3. a floor: the right edge would be an improvement, any other row is wrong ──
floor typeRun     "a renamed type"                                 src/widget.rs:8

# ── 4. unchanged: a module called by its own name, and a re-exported item ──
binds "$FIX" sameRun     "a plain use"                             src/widget.rs:1
binds "$FIX" sameAsRun   "an alias equal to the name"              src/deep/mod.rs:3
binds "$FIX" ownNameRun  "a module that is really named w"         src/stranger.rs:2
keeps facadeRun          "an item the named module re-exports"     src/widget.rs:1
binds "$FIX" farRun      "a re-export chain the walk does not finish"  src/chain.rs:3

# ── 5. crates: an alias of a sibling crate, and of a package's own library from its other targets ──
WS="$TMP/ws"; mkdir -p "$WS/core_lib/src" "$WS/app/src/bin"
for c in core_lib app; do printf '[package]\nname = "%s"\nversion = "0.1.0"\nedition = "2021"\n' "$c" >"$WS/$c/Cargo.toml"; done
printf 'pub mod tools;\n\npub fn start() -> u32 {\n    1\n}\n'                          >"$WS/core_lib/src/lib.rs"
printf 'pub fn build() -> u32 {\n    2\n}\n'                                             >"$WS/core_lib/src/tools.rs"
printf 'pub mod kit;\n\npub fn start() -> u32 {\n    3\n}\n'                            >"$WS/app/src/lib.rs"
printf 'pub fn build() -> u32 {\n    4\n}\n'                                             >"$WS/app/src/kit.rs"
printf 'use app as first;\nuse app as own;\nuse core_lib as dep;\nuse core_lib::tools as t;\n\nfn start() -> u32 {\n    5\n}\n\nfn main() {\n    start();\n}\n\nfn mainOwnRun() -> u32 {\n    own::start()\n}\n\nuse first as second;\n\nfn mainChainRun() -> u32 {\n    second::start()\n}\n\nfn mainDepRun() -> u32 {\n    dep::start()\n}\n\nfn mainToolsRun() -> u32 {\n    t::build()\n}\n' >"$WS/app/src/main.rs"
printf 'use app::kit as k;\n\nfn main() {\n    binRun();\n}\n\nfn binRun() -> u32 {\n    k::build()\n}\n' >"$WS/app/src/bin/extra.rs"
binds "$WS" mainOwnRun    "the package's own library by its crate name"      app/src/lib.rs:3
binds "$WS" mainChainRun  "the same through a second alias"                 app/src/lib.rs:3
binds "$WS" mainDepRun    "a sibling crate renamed"                          core_lib/src/lib.rs:3
binds "$WS" mainToolsRun  "a sibling crate's module renamed"                 core_lib/src/tools.rs:1
binds "$WS" binRun        "a src/bin/ target renames a module of the library"  app/src/kit.rs:1

[ "$fail" -eq 0 ] && echo "rsmodaliascheck: PASS" || echo "rsmodaliascheck: FAIL"
exit "$fail"

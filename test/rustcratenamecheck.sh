#!/usr/bin/env bash
# rustcratenamecheck.sh — a Rust path names a crate by its library's own name (`[lib] name`, else `[package] name`, `-` read as `_`), not by the folder
# the crate sits in (receiverevidence.h buildRustLayout, resolve.h RustCrateRoots::libNames).
#
# WHAT WAS BROKEN. The module layout named every crate after its folder, so `use acme_core::Gear;` with acme-core in `crates/core` was read as a crate
# outside the tree and the call through it was dropped as `external`; and `use core::Gear;`, the standard library's crate, reached `crates/core`.
#
# ARMS. Each asks --callees of one caller and compares the whole list of callees with the definition a reader finds in the fixture; a decoy crate
# holds a second type and method of every name, so a name alone never decides.
#   (N)  the library's name: through a used type, a type path, a used module, `[lib] name`, and the package at the tree's root (its main.rs and its tests/)
#   (F)  the folder's name is kept where no Cargo.toml names the crate
#   (C)  controls that reach nothing: `core::` and `alloc::` beside folders of those names, the package name a `[lib] name` replaced, and a
#        dependency renamed in Cargo.toml (a floor: the rename is not read)
#   (T)  one name on two crates: a split between the two, never one of them
# RED-FIRST (measured 2027-01-01 on origin/main 20d77f9b1): used_type, type_path, used_module, lib_name, run_main and twin_name reach nothing,
# std_core reaches crates/core and std_alloc crates/alloc; the other four arms pass there.
# Every arm counts what it saw: a caller that --callees does not know FAILS, so a fixture the parser stops reading cannot pass.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "rustcratenamecheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

# crate DIR PACKAGE: a manifest
crate(){ mkdir -p "$1/src"; printf '[package]\nname = "%s"\nversion = "0.1.0"\nedition = "2021"\n' "$2" >"$1/Cargo.toml"; }
# type FILE TYPE METHOD: a type with one associated function, its definition on the third line added
type(){ printf 'pub struct %s;\nimpl %s {\n    pub fn %s() -> u32 { 1 }\n}\n' "$2" "$2" "$3" >>"$1"; }

WS="$WORK/ws"; mkdir -p "$WS/crates/plain/src"
printf '[workspace]\nmembers = ["crates/*"]\n' >"$WS/Cargo.toml"
crate "$WS/crates/core" acme-core; crate "$WS/crates/named" acme-named; crate "$WS/crates/app" acme-app; crate "$WS/crates/decoy" acme-decoy
crate "$WS/crates/alloc" acme-alloc; printf '\n[lib]\npath = "lib.rs"\n' >>"$WS/crates/alloc/Cargo.toml"; mkdir -p "$WS/crates/alloc/tests"
crate "$WS/crates/twin1" twin; crate "$WS/crates/twin2" twin
printf '\n[lib]\nname = "shortname"\n' >>"$WS/crates/named/Cargo.toml"
printf '\n[dependencies]\ngears = { package = "acme-core", path = "../core" }\n' >>"$WS/crates/app/Cargo.toml"
type "$WS/crates/core/src/lib.rs" Gear build; printf 'pub mod tools;\n' >>"$WS/crates/core/src/lib.rs"
type "$WS/crates/core/src/tools.rs" Saw cut
type "$WS/crates/named/src/lib.rs" Wheel turn
type "$WS/crates/plain/src/lib.rs" Rope pull
type "$WS/crates/alloc/lib.rs" Crane lift; printf '#[test]\nfn it_lifts() {}\n' >"$WS/crates/alloc/tests/it.rs"
type "$WS/crates/twin1/src/lib.rs" Pin hold; type "$WS/crates/twin2/src/lib.rs" Pin hold
for t in "Gear build" "Saw cut" "Wheel turn" "Rope pull" "Crane lift"; do type "$WS/crates/decoy/src/lib.rs" ${t% *} ${t#* }; done
cat >"$WS/crates/app/src/lib.rs" <<'EOF'
pub mod a { use acme_core::Gear; pub fn used_type() -> u32 { Gear::build() } }
pub mod b { pub fn type_path() -> u32 { acme_core::Gear::build() } }
pub mod c { use acme_core::tools; pub fn used_module() -> u32 { tools::Saw::cut() } }
pub mod d { use shortname::Wheel; pub fn lib_name() -> u32 { Wheel::turn() } }
pub mod e { use plain::Rope; pub fn folder_name() -> u32 { Rope::pull() } }
pub mod f { use core::Gear; pub fn std_core() -> u32 { Gear::build() } }
pub mod g { use acme_named::Wheel; pub fn package_name() -> u32 { Wheel::turn() } }
pub mod h { use twin::Pin; pub fn twin_name() -> u32 { Pin::hold() } }
pub mod i { use gears::Gear; pub fn renamed_dep() -> u32 { Gear::build() } }
pub mod j { use alloc::Crane; pub fn std_alloc() -> u32 { Crane::lift() } }
EOF

SOLO="$WORK/solo"; crate "$SOLO" solo-tool; crate "$SOLO/vendor/decoy" decoy; mkdir -p "$SOLO/tests"
type "$SOLO/src/lib.rs" Engine start; type "$SOLO/vendor/decoy/src/lib.rs" Engine start
printf 'use solo_tool::Engine;\nfn main() { run_main(); }\nfn run_main() -> u32 { Engine::start() }\n' >"$SOLO/src/main.rs"
printf 'use solo_tool::Engine;\n#[test]\nfn it_starts() { Engine::start(); }\n' >"$SOLO/tests/it.rs"

# callees TREE CALLER WANT PROSE: WANT is the whole callee list as `path:line`, "" for none
callees(){
    local raw out got rc
    raw="$( "$BIN" "$1" --no-cache "--callees=$2" 2>/dev/null )"; rc=$?
    if [ "$rc" != 0 ]; then no "$2: --callees exits $rc"; return 0; fi
    out="$( printf '%s' "$raw" | perl -0pe 's/<!--.*?-->//gs' )"
    case "$out" in
        *'<callees '*' of="'"$2"'"'*) ;;
        *) no "$2: --callees does not know the caller: $( printf '%s' "$out" | head -c 160 )"; return 0 ;;
    esac
    got="$( printf '%s' "$out" | grep -oE '<s [^>]*>' | sed -E 's/.* p="([^"]*)".*/\1/' | sort | paste -sd' ' - )"
    if [ "$got" = "$3" ]; then
        ok "$2 reaches '${3:-nothing}' — $4"
    else
        no "$2 reaches '${got:-nothing}', want '${3:-nothing}' — $4"
    fi
}
callees "$WS"   used_type    "crates/core/src/lib.rs:3"   "(N) use acme_core::Gear, package acme-core in crates/core"
callees "$WS"   type_path    "crates/core/src/lib.rs:3"   "(N) acme_core::Gear::build()"
callees "$WS"   used_module  "crates/core/src/tools.rs:3" "(N) use acme_core::tools, tools::Saw::cut()"
callees "$WS"   lib_name     "crates/named/src/lib.rs:3"  "(N) [lib] name = \"shortname\" over package acme-named"
callees "$SOLO" run_main     "src/lib.rs:3"               "(N) the root package's library, from its main.rs"
callees "$SOLO" it_starts    "src/lib.rs:3"               "(N) the root package's library, from tests/"
callees "$WS"   folder_name  "crates/plain/src/lib.rs:3"  "(F) crates/plain has no Cargo.toml, its folder names it"
callees "$WS"   std_core     ""                           "(C) core:: is the standard library's crate, not the folder crates/core"
callees "$WS"   std_alloc    ""                           "(C) alloc:: likewise, its library beside Cargo.toml and a tests/ folder"
callees "$WS"   package_name ""                           "(C) [lib] name replaced acme_named"
callees "$WS"   twin_name    "crates/twin1/src/lib.rs:3 crates/twin2/src/lib.rs:3" "(T) two packages named twin: both are listed, as a split"
callees "$WS"   renamed_dep  ""                           "(C) floor: gears = { package = \"acme-core\" } is not read"
[ "$fail" = 0 ] && echo "rustcratenamecheck: ALL PASS" || echo "rustcratenamecheck: FAILED"
exit "$fail"
